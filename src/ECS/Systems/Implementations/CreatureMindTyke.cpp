/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Creature/CreatureActionAgendas.h"
#include "Creature/CreatureFriendAgendas.h"
#include "Creature/CreatureMiracleReactions.h"
#include "Creature/CreatureMode.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/CreatureWatching.h"
#include "Creature/TykeFollow.h"
#include "Creature/TykeLearning.h"
#include "CreatureMindSystem.h"
#include "CreatureMindSystemDetail.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/CreatureSight.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "Locator.h"
#include "ObjectMeasures.h"
#include "ScriptHeaders/IsleNativeRules.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
using creature_desires::Desire;

namespace
{
constexpr std::string_view k_ExaminePlaceAction = "ExaminePos";
constexpr std::string_view k_LookForeverAction = "LookForever";
constexpr std::string_view k_FieldMealAction = "EatFromContainer";
constexpr std::string_view k_HealAction = "CastHealSpell";
constexpr std::string_view k_FoodMiracleAction = "CastMagicFood";
constexpr std::string_view k_GiveFoodAction = "GiveFoodToCreature";
constexpr std::string_view k_EatAliveAction = "EatAlive";
constexpr std::string_view k_SleepTogetherAction = "SleepWithFriend";
constexpr std::string_view k_PraiseAction = "NoticeHelpfulAction";
constexpr std::string_view k_ScoldAction = "ShowCreatureYouHateHim";
/// The skill to use a field, by its row in the list of skills
constexpr size_t k_FieldSkill = 1;
constexpr uint32_t k_HealMiracle = 10;
constexpr uint32_t k_FoodMiracle = 14;

uint32_t GameTurn()
{
	return Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
}

std::optional<entt::entity> ThingOf(std::optional<uint32_t> thing)
{
	return thing.has_value() ? std::optional(static_cast<entt::entity>(*thing)) : std::nullopt;
}

/// Whether a creature looks at another creature, within a quarter of a turn
bool WatchesCreature(const ecs::Registry& registry, entt::entity creature, entt::entity other)
{
	const auto from = ecs::thing_map_place::Of(registry, creature);
	const auto to = ecs::thing_map_place::Of(registry, other);
	return creature_tyke::Watches(ecs::creature_sight::LookHeading(registry, creature).GameAngle(),
	                              gutils::GetAngleFromXZ(from, to), map_coords::Cell(from) == map_coords::Cell(to));
}

bool IsTied(const ecs::Registry& registry, entt::entity creature)
{
	const auto* leash = registry.TryGet<const CreatureLeash>(creature);
	return leash != nullptr && leash->worn.has_value() && leash->worn->tiedTo.has_value();
}

std::string_view ActionInViewOf(const creature_mind_tables::Tables& tables, const CreatureMindState& mind)
{
	const auto action = creature_planner::ActionInView(mind.planner);
	if (action >= tables.actions.size())
	{
		return {};
	}
	return tables.actions[action].name;
}

/// The tykes of a master, in the order of their links. The tyke that a script linked first is the first tyke.
std::vector<entt::entity> TykesOf(entt::entity master)
{
	std::vector<std::pair<uint32_t, entt::entity>> links;
	Locator::entitiesRegistry::value().Each<const TykeMaster>([&](entt::entity tyke, const TykeMaster& link) {
		if (link.master == master)
		{
			links.emplace_back(link.order, tyke);
		}
	});
	std::ranges::sort(links, {}, [](const auto& link) { return std::pair(link.first, entt::to_integral(link.second)); });
	std::vector<entt::entity> tykes;
	tykes.reserve(links.size());
	std::ranges::transform(links, std::back_inserter(tykes), [](const auto& link) { return link.second; });
	return tykes;
}
} // namespace

creature_watching::SightingsNeeded CreatureMindSystem::SightingsNeededOf(entt::entity creature, size_t miracle)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* tables = GetTables();
	const auto* body = registry.TryGet<const Creature>(creature);
	if (tables == nullptr || body == nullptr || miracle >= tables->miracles.size())
	{
		return {};
	}
	const auto multiplier = creature_mind_tables::MiracleMultiplier(creature::InfoRow(body->species));
	const auto times = tables->miracles[miracle].timesToSee;
	if (!_sightings.wholeSightings)
	{
		return {.count = creature_watching::TimesNeeded(times, multiplier)};
	}
	const auto prerequisite = creature_watching::MiraclePrerequisite(miracle);
	return {.count = script::isle_native_rules::IsleMiracleSightingsNeeded({
	            .miracle = static_cast<uint32_t>(miracle),
	            .timesToSee = times,
	            .speciesMultiplier = multiplier,
	            .tyke = registry.AllOf<Tyke>(creature),
	            .needsAnotherMiracle =
	                prerequisite.has_value() && prerequisite->kind == creature_watching::Prerequisite::Kind::Miracle,
	        })};
}

std::optional<entt::entity> CreatureMindSystem::FirstTykeOf(entt::entity creature)
{
	const auto tykes = TykesOf(creature);
	return tykes.empty() ? std::nullopt : std::optional(tykes.front());
}

void CreatureMindSystem::MoveTykes(entt::entity from, entt::entity to)
{
	const auto moved = TykesOf(from);
	if (moved.empty())
	{
		return;
	}
	const auto kept = TykesOf(to);
	auto& registry = Locator::entitiesRegistry::value();
	uint32_t place = 0;
	for (const auto tyke : creature_tyke::TykesAfterSwap<entt::entity>(moved, kept))
	{
		auto& link = registry.Get<TykeMaster>(tyke);
		link.master = to;
		link.order = place++;
	}
}

std::optional<creature_planner::Plan> CreatureMindSystem::PlanFor(entt::entity creature, Desire desire)
{
	const auto* mind = Locator::entitiesRegistry::value().TryGet<const CreatureMindState>(creature);
	if (mind == nullptr || !mind->desires.has_value() || !mind->learnt.has_value())
	{
		return std::nullopt;
	}
	// It looks for the plan in a copy of its mind. Thus the plan that it does now does not change.
	auto trial = *mind;
	trial.plannedTurn = trial.turn + 1;
	PlanCreature(creature, trial, desire, false);
	return trial.planner.best.at(static_cast<size_t>(desire));
}

std::optional<entt::entity> CreatureMindSystem::TykeThatSeesToo(entt::entity creature)
{
	const auto tyke = FirstTykeOf(creature);
	auto& registry = Locator::entitiesRegistry::value();
	if (!tyke.has_value() || registry.AllOf<ScriptControlled>(*tyke) || !WatchesCreature(registry, *tyke, creature) ||
	    !Locator::reactionSystem::has_value())
	{
		return std::nullopt;
	}
	const auto* reaction = registry.TryGet<const LivingReaction>(creature);
	const auto active = reaction != nullptr && reaction->reaction != 0
	                        ? Locator::reactionSystem::value().Find(reaction->reaction)
	                        : std::nullopt;
	const auto* body = registry.TryGet<const Creature>(*tyke);
	if (!active.has_value() || body == nullptr)
	{
		return std::nullopt;
	}
	// The tyke goes to look at the place of the thing that its master reacts to
	const auto random = [this](uint32_t range) { return Random(range); };
	const auto height = creature_mode::k_HeightPerSize * ShownSize(*body);
	static_cast<void>(
	    ForcePlan(*tyke, {.desire = Desire::Curiosity,
	                      .action = k_ExaminePlaceAction,
	                      .object = *tyke,
	                      .agenda = creature_mind::ExamineMiracle(glm::xz(active->source.position), height, random),
	                      .activity = creature_mind::Activity::Planned,
	                      .forced = false,
	                      .fightBodyEndsAgain = true}));
	return tyke;
}

void CreatureMindSystem::TeachTykes(entt::entity master, const creature_planner::Plan& plan)
{
	const auto* tables = GetTables();
	for (const auto tyke : TykesOf(master))
	{
		// The original Creature Isle writes this to its debug log only
		const auto* mind = Locator::entitiesRegistry::value().TryGet<const CreatureMindState>(tyke);
		if (tables != nullptr && mind != nullptr && mind->planActive && ActionInViewOf(*tables, *mind) == k_LookForeverAction)
		{
			SPDLOG_LOGGER_DEBUG(spdlog::get("game"),
			                    "Tyke {}: its master {} completed an action, and the tyke looks at it still",
			                    entt::to_integral(tyke), entt::to_integral(master));
		}
		TeachTyke(tyke, master, plan);
	}
}

bool CreatureMindSystem::HasPlayedInIsle(entt::entity creature)
{
	if (HasPlayed(creature))
	{
		return true;
	}
	const auto* tables = GetTables();
	const auto* mind = Locator::entitiesRegistry::value().TryGet<const CreatureMindState>(creature);
	return tables != nullptr && mind != nullptr && mind->planActive && ActionInViewOf(*tables, *mind) == k_LookForeverAction;
}

void CreatureMindSystem::EndLongLookOfTyke(entt::entity master)
{
	const auto tyke = FirstTykeOf(master);
	const auto* tables = GetTables();
	if (!tyke.has_value() || tables == nullptr)
	{
		return;
	}
	const auto* mind = Locator::entitiesRegistry::value().TryGet<const CreatureMindState>(*tyke);
	if (mind == nullptr || !mind->planActive || ActionInViewOf(*tables, *mind) != k_LookForeverAction)
	{
		return;
	}
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Tyke {} stops its long look, because its master {} stopped its action",
	                    entt::to_integral(*tyke), entt::to_integral(master));
	FailAction(*tyke);
}

void CreatureMindSystem::TeachTyke(entt::entity tyke, entt::entity master, const creature_planner::Plan& plan)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* tables = GetTables();
	auto* mind = registry.TryGet<CreatureMindState>(tyke);
	if (tables == nullptr || mind == nullptr || plan.action >= tables->actions.size() || !registry.AllOf<Transform>(master))
	{
		return;
	}
	const auto& action = tables->actions[plan.action];
	const auto at = ecs::thing_map_place::Of(registry, tyke);
	const auto masterAt = ecs::thing_map_place::Of(registry, master);
	if (!creature_tyke::LearnsFromAction({
	        .action = action.name,
	        .scriptControlled = registry.AllOf<ScriptControlled>(tyke),
	        .watches = WatchesCreature(registry, tyke, master),
	        .distance = gutils::GetDistanceInMetres(at, masterAt),
	        .bodyProblem = creature_tyke::HasBodyProblem(mind_detail::BodyOf(registry, tyke)),
	        .planForced = mind->planForced,
	    }))
	{
		return;
	}
	if (action.name == k_FieldMealAction)
	{
		WatchSkill(tyke, k_FieldSkill);
	}
	const auto log = [&](std::string_view how) {
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Tyke {} learns from {} of its master {}: {}", entt::to_integral(tyke),
		                   action.name, entt::to_integral(master), how);
	};
	const auto mark = [&]() { registry.Get<TykeMaster>(tyke).copiesMaster = true; };
	const auto object = ThingOf(plan.object);
	if (action.deed < tables->mimics.size())
	{
		if (!mind->learnt.has_value())
		{
			return;
		}
		const auto& mimicry = mind->learnt->mimicry;
		const bool copying = mimicry.has_value() && mimicry->rule < tables->mimics.size();
		if (creature_tyke::CopiesDeed({
		        .chance = tables->mimics[action.deed].chance,
		        .copying = copying,
		        .currentChance = copying ? tables->mimics[mimicry->rule].chance : 0.0f,
		        .copiesDesire = copying && mimicry->stage == creature_watching::MimicStage::CopyDesire,
		        .sameDeed = copying && mimicry->rule == action.deed,
		    }))
		{
			log("copies the deed");
			CopyDeed(tyke, action.deed, object, static_cast<uint32_t>(action.needs.miracle.value_or(0)));
			mark();
		}
		return;
	}
	using creature_tyke::Lesson;
	// A teleport needs no random number
	auto lesson = creature_tyke::LessonOf(action.name, plan.desire, 0);
	if (lesson != Lesson::Teleport)
	{
		lesson = creature_tyke::LessonOf(action.name, plan.desire, Random(creature_tyke::k_LessonRange));
	}
	switch (lesson)
	{
	case Lesson::Teleport:
		if (object.has_value() && registry.Valid(*object) && Locator::teleportSystem::has_value())
		{
			log("uses the same teleport stone");
			Locator::teleportSystem::value().SetupReactTowards(*object, tyke, ecs::thing_map_place::PointOf(registry, master));
			mark();
		}
		return;
	case Lesson::Desire:
		log("takes the desire");
		MakeDesireDominant(tyke, static_cast<Desire>(action.desire), creature_tyke::k_TakenDesireSeconds, true);
		if (auto* needs = registry.TryGet<CreatureNeeds>(tyke))
		{
			needs->needs.energy = creature_tyke::KeptEnergy(needs->needs.energy);
		}
		mark();
		return;
	case Lesson::Plan:
		if (creature_plan_actions::For(action.name) == nullptr)
		{
			return;
		}
		log("takes the plan");
		static_cast<void>(
		    ForceActivity(tyke, {.desire = plan.desire,
		                         .activityObject = ThingOf(plan.activityObject.has_value() ? plan.activityObject : plan.about),
		                         .action = action.name,
		                         .actionObject = object.value_or(entt::null),
		                         .instrument = ThingOf(plan.instrument),
		                         .ordered = true,
		                         .comeAcross = true,
		                         .fightBodyEndsAgain = true}));
		mark();
		return;
	case Lesson::None:
		return;
	}
}

bool CreatureMindSystem::ScoldTyke(entt::entity tyke, CreatureMindState& mind, const creature_planner::Plan& plan)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* link = registry.TryGet<const TykeMaster>(tyke);
	if (link == nullptr || link->master == entt::null || !registry.Valid(link->master) || !mind.learnt.has_value())
	{
		return false;
	}
	const auto master = link->master;
	const auto* masterMind = registry.TryGet<const CreatureMindState>(master);
	const auto object = ThingOf(plan.object);
	if (masterMind == nullptr || !masterMind->learnt.has_value() || !object.has_value() || !registry.Valid(*object))
	{
		return false;
	}
	const auto& tykeAt = registry.Get<const Transform>(tyke).position;
	const auto& masterAt = registry.Get<const Transform>(master).position;
	const bool sees = creature_mind::CanSeeObject(masterAt, tykeAt, object_measures::Height(registry, tyke)) &&
	                  ecs::creature_sight::CanSeePos(registry, master, glm::xz(tykeAt));
	creature_tyke::Scold scold {
	    .masterScriptControlled = registry.AllOf<ScriptControlled>(master),
	    .tykeFights = registry.AllOf<CreatureFighting>(tyke),
	    .tykeTied = IsTied(registry, tyke),
	    .masterSees = sees,
	    .masterCopiesPlayer = masterMind->learnt->mimicry.has_value(),
	    .tykeSort = mind_detail::ObjectSortOf(registry, *object),
	    .masterSort = std::nullopt,
	    .desire = plan.desire,
	};
	if (!scold.masterSees || scold.masterScriptControlled || !scold.tykeSort.has_value())
	{
		return false;
	}
	// The master looks for what it would do for the same desire
	const auto wanted = PlanFor(master, plan.desire);
	const auto wantedThing = wanted.has_value() ? ThingOf(wanted->object) : std::nullopt;
	if (wantedThing.has_value() && registry.Valid(*wantedThing))
	{
		scold.masterSort = mind_detail::ObjectSortOf(registry, *wantedThing);
	}
	if (!creature_tyke::ScoldsTyke(scold))
	{
		return false;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} scolds its tyke {} for the thing {}: it would use the thing {}",
	                   entt::to_integral(master), entt::to_integral(tyke), entt::to_integral(*object),
	                   entt::to_integral(*wantedThing));
	static_cast<void>(ForceActivity(master, {.desire = Desire::BeFriends,
	                                         .activityObject = tyke,
	                                         .action = k_ScoldAction,
	                                         .actionObject = tyke,
	                                         .ordered = true,
	                                         .comeAcross = true,
	                                         .fightBodyEndsAgain = true}));
	ReceiveFeedback(tyke, creature_tyke::k_ScoldFeedback);
	return true;
}

void CreatureMindSystem::CareForTyke(entt::entity master, CreatureMindState& mind)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto first = FirstTykeOf(master);
	const auto* tables = GetTables();
	if (!first.has_value() || tables == nullptr || !mind.learnt.has_value() || IsTied(registry, master) ||
	    registry.AllOf<ScriptControlled>(master) || registry.AllOf<CreatureFighting>(master) ||
	    creature_tyke::HasBodyProblem(mind_detail::BodyOf(registry, master)))
	{
		return;
	}
	const auto tyke = *first;
	const auto* tykeMind = registry.TryGet<const CreatureMindState>(tyke);
	if (tykeMind == nullptr)
	{
		return;
	}
	if (!registry.AllOf<TykeCare>(master))
	{
		registry.Assign<TykeCare>(master);
	}
	auto& last = registry.Get<TykeCare>(master);
	const auto turn = GameTurn();
	const auto care = creature_tyke::CareFor({
	    .body = mind_detail::BodyOf(registry, tyke),
	    .healDue = creature_tyke::CareIsDue(turn, last.healed),
	    .feedDue = creature_tyke::CareIsDue(turn, last.fed),
	    .restDue = creature_tyke::CareIsDue(turn, last.rested),
	});
	const auto knows = [&mind](uint32_t miracle) {
		return creature_watching::IsKnown(mind.learnt->knowledge, creature_watching::KnownList::Miracle, miracle);
	};
	const auto force = [&](Desire desire, std::string_view action) {
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} sees to its tyke {}: {}", entt::to_integral(master),
		                   entt::to_integral(tyke), action);
		static_cast<void>(ForceActivity(master, {.desire = desire,
		                                         .activityObject = tyke,
		                                         .action = action,
		                                         .actionObject = tyke,
		                                         .ordered = true,
		                                         .comeAcross = true,
		                                         .fightBodyEndsAgain = true}));
	};
	// The tyke waits and looks at its master until the action of the master ends
	const auto tykeWaits = [&]() {
		static_cast<void>(ForceActivity(tyke, {.desire = Desire::Curiosity,
		                                       .activityObject = master,
		                                       .action = k_LookForeverAction,
		                                       .actionObject = master,
		                                       .ordered = true,
		                                       .comeAcross = true,
		                                       .fightBodyEndsAgain = true}));
	};
	using creature_tyke::Care;
	switch (care)
	{
	case Care::Heal:
		if (knows(k_HealMiracle))
		{
			last.healed = turn;
			force(Desire::Compassion, k_HealAction);
			return;
		}
		break;
	case Care::Feed:
	{
		if (knows(k_FoodMiracle))
		{
			last.fed = turn;
			force(Desire::Compassion, k_FoodMiracleAction);
			tykeWaits();
			return;
		}
		// With no miracle, the master gives the thing that the tyke would eat alive
		const auto meal = PlanFor(tyke, Desire::Hunger);
		const auto food =
		    meal.has_value() && meal->action < tables->actions.size() && tables->actions[meal->action].name == k_EatAliveAction
		        ? ThingOf(meal->object)
		        : std::nullopt;
		if (food.has_value() && registry.Valid(*food))
		{
			last.fed = turn;
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} gives the food {} to its tyke {}", entt::to_integral(master),
			                   entt::to_integral(*food), entt::to_integral(tyke));
			const bool handFull = Locator::creatureObjectActionSystem::has_value() &&
			                      Locator::creatureObjectActionSystem::value().GetHeld(master).has_value();
			static_cast<void>(
			    ForcePlan(master, {.desire = Desire::Compassion,
			                       .action = k_GiveFoodAction,
			                       .object = tyke,
			                       .agenda = creature_mind::GiveFriendToy(entt::to_integral(master), entt::to_integral(tyke),
			                                                              entt::to_integral(*food), handFull, 0.0f,
			                                                              [this](uint32_t range) { return Random(range); }),
			                       .instrument = *food,
			                       .activityObject = tyke,
			                       .ordered = true,
			                       .fightBodyEndsAgain = true}));
			tykeWaits();
			return;
		}
		break;
	}
	case Care::Rest:
		last.rested = turn;
		// The tyke looks first. The forced plan of the master then stops this look at once, as in the original
		// Creature Isle.
		tykeWaits();
		force(Desire::Compassion, k_SleepTogetherAction);
		return;
	case Care::None:
		break;
	}
	if (!tykeMind->planner.current.has_value() || !mind.planner.current.has_value() ||
	    !creature_tyke::PraisesTyke({
	        .tykeCopies = registry.Get<const TykeMaster>(tyke).copiesMaster,
	        .masterCopiesPlayer = mind.learnt->mimicry.has_value(),
	        .masterPlanForced = mind.planForced,
	        .masterAction = ActionInViewOf(*tables, mind),
	        .masterDesire = mind.planner.current->desire,
	        .tykeDesire = tykeMind->planner.current->desire,
	    }))
	{
		return;
	}
	force(Desire::Curiosity, k_PraiseAction);
}

void CreatureMindSystem::LearnFromMaster(entt::entity tyke, entt::entity master)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* tables = GetTables();
	auto* mind = registry.TryGet<CreatureMindState>(tyke);
	auto* masterMind = registry.TryGet<CreatureMindState>(master);
	const auto* body = registry.TryGet<const Creature>(tyke);
	const auto* masterBody = registry.TryGet<const Creature>(master);
	if (tables == nullptr || mind == nullptr || masterMind == nullptr || body == nullptr || masterBody == nullptr)
	{
		return;
	}
	// A creature told before it has first thought has its mind set up for it
	SetUpMind(tyke, *body, *mind);
	SetUpMind(master, *masterBody, *masterMind);
	if (!mind->learnt.has_value() || !masterMind->learnt.has_value())
	{
		return;
	}
	creature_mind_model::TakeLessonsOf(*mind->learnt, *masterMind->learnt, tables->attributes, tables->attributeRules.ranges);
	mind->refusedFoodSorts = masterMind->refusedFoodSorts;
}
