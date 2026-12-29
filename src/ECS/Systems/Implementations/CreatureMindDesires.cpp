/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// What a creature wants: how the desires of a species start, how their sources and values change each turn, and how
// an action that a creature does satisfies a desire

#define LOCATOR_IMPLEMENTATIONS 1

#include <cmath>
#include <cstring>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <iterator>
#include <limits>
#include <random>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/DayNightClock.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Camera/Camera.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureActionAgendas.h"
#include "Creature/CreatureAnimation.h"
#include "Creature/CreatureAttention.h"
#include "Creature/CreatureDesireSources.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureDevelopment.h"
#include "Creature/CreatureEmergencies.h"
#include "Creature/CreatureFace.h"
#include "Creature/CreatureFeedback.h"
#include "Creature/CreatureFriendAgendas.h"
#include "Creature/CreatureFriendship.h"
#include "Creature/CreatureGiving.h"
#include "Creature/CreatureHelp.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureKindAgendas.h"
#include "Creature/CreatureKiss.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureLocomotion.h"
#include "Creature/CreatureLook.h"
#include "Creature/CreatureLostThing.h"
#include "Creature/CreatureMeals.h"
#include "Creature/CreatureMode.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureOddAgendas.h"
#include "Creature/CreaturePhysiology.h"
#include "Creature/CreaturePlanner.h"
#include "Creature/CreaturePlayerAttention.h"
#include "Creature/CreatureReach.h"
#include "Creature/CreatureRestAndHome.h"
#include "Creature/CreatureRoute.h"
#include "Creature/CreatureScriptAgendas.h"
#include "Creature/CreatureThrow.h"
#include "Creature/CreatureTownHelp.h"
#include "Creature/CreatureTurnOrder.h"
#include "CreatureMindSystem.h"
#include "CreatureMindSystemDetail.h"
#include "CreatureMindTownHelp.h"
#include "ECS/Archetypes/PotArchetype.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureGestureDrawing.h"
#include "ECS/Components/CreatureHelp.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/CreaturePartner.h"
#include "ECS/Components/DumbCreature.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WallHug.h"
#include "ECS/CreatureCarried.h"
#include "ECS/CreatureExplorationLand.h"
#include "ECS/CreatureHome.h"
#include "ECS/LearningMarker.h"
#include "ECS/Map.h"
#include "ECS/ObjectPhysics.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ReportedCamera.h"
#include "ECS/ShownCreatureFaces.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureAnimationLogSystemInterface.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/CreaturePhysiologySystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PlaygroundTripSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/ResourceStoreSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicWorldInterface.h"
#include "MagicLiving.h"
#include "ObjectMeasures.h"
#include "Physics/Body.h"
#include "Physics/LivingRules.h"
#include "VillagerFire.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// The player's hand holds the creature
bool HeldByHand(entt::entity creature)
{
	return openblack::Locator::creatureHandSystem::has_value() &&
	       openblack::Locator::creatureHandSystem::value().IsLocked(creature);
}
} // namespace

using creature_desires::Desire;

namespace openblack::ecs::systems::mind_detail
{
constexpr float k_TurnSeconds = std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
constexpr float k_TurnsPerSecond = 1.0f / k_TurnSeconds;
// The contexts count their window in whole seconds of game turns
static_assert(TimeSystemInterface::k_TurnDuration * creature_learning::k_ContextTurnsPerSecond == std::chrono::seconds(1));
/// The whole game turns in a second, as the game counts them
constexpr auto k_WholeTurnsPerSecond = static_cast<uint32_t>(1000 / TimeSystemInterface::k_TurnDuration.count());
/// A creature just put in the world takes its first few turns to stand up before it can pass out
constexpr uint32_t k_TurnsBeforePassingOut = 2;

float Clamp01(float value)
{
	return std::clamp(value, 0.0f, 1.0f);
}

/// The 17 per species values of a creature table row
template <typename Row>
float PerSpecies(const Row& row, size_t species)
{
	static_assert(sizeof(Row) == 17 * sizeof(float));
	std::array<float, 17> values {};
	std::memcpy(values.data(), &row, sizeof(values));
	return values.at(std::min(species, values.size() - 1));
}

/// How a species' desires start, from the game's creature tables
std::array<creature_desires::DesireSetup, creature_desires::k_DesireCount> SetupFor(CreatureType species)
{
	std::array<creature_desires::DesireSetup, creature_desires::k_DesireCount> setup {};
	if (!Locator::infoConstants::has_value())
	{
		return setup;
	}
	const auto& info = Locator::infoConstants::value();
	const auto row = creature::InfoRow(species);
	for (size_t d = 0; d < setup.size(); ++d)
	{
		const auto& initial = info.creatureInitialDesire.at(d);
		auto& desire = setup.at(d);
		desire.max = initial.initialMax;
		desire.decayMin = initial.decayMin;
		desire.decayMax = initial.decayMax;
		desire.increaseSeconds = PerSpecies(info.creatureDesireForType.at(d), row);
		desire.weight = initial.initialWeight;
		static_assert(std::tuple_size_v<decltype(initial.sources)> == creature_desires::k_MaxSources);
		for (const auto type : initial.sources)
		{
			if (type >= creature_desires::k_NoSource)
			{
				continue;
			}
			const auto& table = info.desireSourceTable.at(type);
			desire.sources.push_back({
			    .type = type,
			    .value = PerSpecies(info.creatureInitialSource1.at(type), row),
			    .threshold = PerSpecies(info.creatureInitialSource2.at(type), row),
			    .multiplier = table.multiplier,
			    .clearedWhenSatisfied = table.clearedWhenSatisfied != 0,
			});
			desire.spreads.push_back({.value = table.valueSpread, .threshold = table.thresholdSpread});
		}
	}
	return setup;
}

creature_desires::DesireSetup::Spread SourceSpreadOf(uint32_t type)
{
	if (!Locator::infoConstants::has_value())
	{
		return {};
	}
	const auto& table = Locator::infoConstants::value().desireSourceTable;
	if (type >= table.size())
	{
		return {};
	}
	return {.value = table.at(type).valueSpread, .threshold = table.at(type).thresholdSpread};
}

std::array<bool, creature_desires::k_DesireCount> BodyDesires()
{
	std::array<bool, creature_desires::k_DesireCount> body {};
	if (!Locator::infoConstants::has_value())
	{
		return body;
	}
	const auto& info = Locator::infoConstants::value();
	for (size_t d = 0; d < body.size(); ++d)
	{
		body.at(d) = info.creatureInitialDesire.at(d).bodyDesire != 0;
	}
	return body;
}

creature_desire_sources::InnateTraits InnateTraitsOf(CreatureType species)
{
	if (!Locator::infoConstants::has_value())
	{
		return {};
	}
	const auto* row = LoadedCreatureRow(creature::InfoRow(species));
	if (row == nullptr)
	{
		return {};
	}
	const auto& info = *row;
	const auto& traits = info.innateTraits;
	return {
	    .kindness = traits.at(0),
	    .aggression = traits.at(1),
	    .lethargy = traits.at(2),
	    .friendliness = traits.at(3),
	    .communicativeness = traits.at(4),
	    .sixth = traits.at(5),
	    .objectsLookWeight = info.lookAtObjectsWeight,
	    .mountainsLookWeight = info.lookAtMountainsWeight,
	    .waterLookWeight = info.lookAtWaterWeight,
	};
}

std::vector<creature_desires::PhaseDesires> Phases()
{
	std::vector<creature_desires::PhaseDesires> phases;
	if (!Locator::infoConstants::has_value())
	{
		return phases;
	}
	const auto valid = [](uint32_t desire) { return desire < creature_desires::k_DesireCount; };
	for (const auto& entry : Locator::infoConstants::value().creatureDevelopmentPhaseEntry)
	{
		auto& phase = phases.emplace_back();
		for (const auto desire : entry.desiresOn | std::views::filter(valid))
		{
			phase.add.push_back(static_cast<Desire>(desire));
		}
		for (const auto desire : entry.desiresOff | std::views::filter(valid))
		{
			phase.remove.push_back(static_cast<Desire>(desire));
		}
	}
	return phases;
}

/// How interesting the creature finds its player this turn: the hand of the player that owns the creature, where the
/// reports of that player put it. A creature of a player with no hand, or of no player, finds nothing of interest here.
float PlayerInterestNow(const Creature& creature, CreatureMindState& mind)
{
	// A creature with no player has no hand to read. Every god has a hand (see ecs::PlayerHandsOf).
	if (creature.owner == PlayerNames::NEUTRAL)
	{
		return creature_desire_sources::InterestNow(mind.playerInterest, std::nullopt, std::nullopt);
	}
	const auto& registry = Locator::entitiesRegistry::value();
	constexpr auto k_Hand = static_cast<size_t>(HandSystemInterface::Side::Left);
	const auto hands =
	    Locator::handSystem::has_value() ? Locator::handSystem::value().GetHandsOf(creature.owner) : std::nullopt;
	const auto handEntity = hands.has_value() ? hands->at(k_Hand) : entt::null;
	// Off the land the reported hand has no place: it counts as where it last was
	auto hand = openblack::ecs::PlayerHandsOf(creature.owner).at(k_Hand);
	if (!hand.has_value())
	{
		hand = mind.playerInterest.lastHand;
	}
	std::optional<float> heldRadius;
	if (const auto* grab = registry.Valid(handEntity) ? registry.TryGet<const HandGrab>(handEntity) : nullptr;
	    grab != nullptr && registry.Valid(grab->object) &&
	    (grab->state == HandGrab::State::Holding || grab->state == HandGrab::State::ReadyToThrow ||
	     grab->state == HandGrab::State::LettingGo))
	{
		heldRadius = object_measures::TwoDRadius(registry, grab->object);
	}
	if (!hand.has_value())
	{
		return 0.0f;
	}
	return creature_desire_sources::InterestNow(mind.playerInterest, hand, heldRadius);
}

/// What scripts set the creature's sources to since its last turn: the trait or count behind each source follows
void TakeWrittenSources(entt::entity entity, CreatureMindState& mind)
{
	if (!mind.desires.has_value() || mind.desires->written.empty())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto* body = registry.TryGet<Creature>(entity);
	auto* needs = registry.TryGet<CreatureNeeds>(entity);
	const creature_desire_sources::Written written {
	    .innate = &mind.innate,
	    .attention = &mind.attention,
	    .interest = &mind.playerInterest,
	    .mushroomsEaten = body != nullptr ? &body->magicMushroomsEaten : nullptr,
	    .needs = needs != nullptr ? &needs->needs : nullptr,
	    .turnsPerSecond = k_WholeTurnsPerSecond,
	};
	for (const auto& [type, value] : std::exchange(mind.desires->written, {}))
	{
		creature_desire_sources::Write(type, value, written);
	}
}

/// What the sources that follow the creature's personality, attention, home and meals read
creature_desire_sources::State SourceStateOf(entt::entity entity, const Creature& creature, const CreatureMindState& mind,
                                             uint32_t age)
{
	const auto& registry = Locator::entitiesRegistry::value();
	creature_desire_sources::State state {
	    .innate = &mind.innate,
	    .attention = &mind.attention,
	    .interest = mind.playerInterest.value,
	    .turnsPerSecond = k_WholeTurnsPerSecond,
	    .computerPlayer = Locator::playerSystem::has_value() && Locator::playerSystem::value().IsComputerPlayer(creature.owner),
	    .age = age,
	    .mushroomsEaten = creature.magicMushroomsEaten,
	    .impressFromSeeing = mind.impressFromSeeing,
	};
	const auto* transform = registry.TryGet<const Transform>(entity);
	// Each creature gets a home when it is made: the pen of its temple, or the place where it was made. A creature
	// that has no home keeps the values of its sources of going home.
	if (const auto home = ecs::creature_home::HomeOf(registry, entity); home.has_value() && transform != nullptr)
	{
		state.homeDistance = gutils::GetDistanceInMetres(glm::xz(transform->position), glm::xz(*home));
	}
	if (Locator::infoConstants::has_value())
	{
		const auto& phases = Locator::infoConstants::value().creatureDevelopmentPhaseEntry;
		state.goHomeDistance = phases.at(std::min<size_t>(mind.developmentPhase, phases.size() - 1)).goHomeDistance;
	}
	return state;
}

/// The sources that follow the creature's state: its body's, and its mind's own
std::optional<float> ReadSource(uint32_t type, const creature_desires::Desires& desires, const CreatureMindState& mind,
                                const creature_physiology::Needs& needs, bool night,
                                const creature_desire_sources::State& state, const std::function<bool(uint32_t)>& seesFriend)
{
	namespace sources = creature_desires::sources;
	if (const auto value = creature_physiology::SourceValue(type, needs, night))
	{
		return value;
	}
	if (const auto value = creature_desire_sources::Read(type, state))
	{
		return value;
	}
	switch (type)
	{
	case sources::k_ManifestState:
		return creature_desire_sources::ManifestState(desires.sum);
	case sources::k_RunAwayFromPlayer:
		return Clamp01(-mind.attitudeToPlayer);
	case sources::k_AngerFromSadness:
	case sources::k_HungerFromSadness:
	case sources::k_TirednessFromSadness:
		return creature_desires::SourceValue(desires[Desire::Sadness], sources::k_Sadness).value_or(0.0f);
	case sources::k_MissedFriends:
		return mind.learnt.has_value() ? creature_friendship::MissedFriends(mind.learnt->creatures, seesFriend) : 0.0f;
	default:
		return std::nullopt;
	}
}

bool IsNight()
{
	return Locator::skyClockSystem::has_value() && Locator::skyClockSystem::value().GetClock().IsVisualNight();
}

/// The least a creature's desires are lessened to by its actions, by its species
float DesireFloorOf(entt::entity creature)
{
	const auto* body = Locator::entitiesRegistry::value().TryGet<const Creature>(creature);
	if (body == nullptr || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	const auto* info = LoadedCreatureRow(creature::InfoRow(body->species));
	return info != nullptr ? info->desireFloor : 0.0f;
}

std::optional<creature_desires::ActionLessening> LesseningOf(std::string_view action)
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	// The actions of the loaded info, and the actions that only Creature Isle has after them
	const auto* found = LoadedCreatureAction(action);
	if (found == nullptr || found->desire >= creature_desires::k_DesireCount)
	{
		return std::nullopt;
	}
	return creature_desires::ActionLessening {
	    .desire = static_cast<Desire>(found->desire),
	    .multiplier = found->desireMultiplier,
	    .always = found->alwaysApplies != 0,
	};
}

/// Having done an action, the desire it satisfies is less, by the game's action table
void Lessen(entt::entity creature, creature_desires::Desires& desires, std::string_view action)
{
	if (const auto lessening = LesseningOf(action); lessening.has_value())
	{
		creature_desires::LessenAfterAction(desires, lessening->desire, lessening->multiplier, DesireFloorOf(creature));
	}
}

/// Having done an action, its body pays for it
void BodyPaysFor(entt::entity creature, std::string_view action)
{
	if (Locator::creaturePhysiologySystem::has_value())
	{
		Locator::creaturePhysiologySystem::value().FinishAction(creature, action);
	}
}

void Satisfied(entt::entity creature, creature_desires::Desires& desires, std::string_view action)
{
	Lessen(creature, desires, action);
	BodyPaysFor(creature, action);
}
} // namespace openblack::ecs::systems::mind_detail

using namespace openblack::ecs::systems::mind_detail;

void CreatureMindSystem::MindTurnStart(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!Thinks(registry, entity))
	{
		return;
	}
	const auto& creature = registry.Get<const Creature>(entity);
	auto& mind = registry.Get<CreatureMindState>(entity);
	SetUpMind(entity, creature, mind);
	if (mind.pendingFile != nullptr)
	{
		TakeUpFile(entity, mind);
	}
	for (const auto& teaching : std::exchange(mind.pendingTeaching, {}))
	{
		if (teaching.distinction)
		{
			LearnDistinction(entity, teaching.desire, teaching.attribute, teaching.value);
			continue;
		}
		if (teaching.everything)
		{
			// A value of 2 omits nothing, 0 omits the skills and 1 omits the miracles
			const uint32_t excluded = !teaching.everySkill ? 0u : !teaching.everyMiracle ? 1u : 2u;
			LearnEverythingExcluding(entity, excluded);
			continue;
		}
		SetKnowsActionWithShare(entity, teaching.type, teaching.action, teaching.knows, teaching.share);
	}
	++mind.turn;
	// What scripts set its sources to since the last turn lasts: what each source follows takes the value
	mind_detail::TakeWrittenSources(entity, mind);
	// How interesting it finds its player follows the hand, also while the hand holds it
	creature_desire_sources::UpdateInterest(mind.playerInterest, PlayerInterestNow(creature, mind));
	if (mind.learnt.has_value())
	{
		creature_learning::Age(mind.learnt->contexts, 1);
	}
	if (mind.desiresPhase != mind.developmentPhase)
	{
		creature_desires::ActivateForPhase(*mind.desires, Phases(), mind.developmentPhase);
		mind.desiresPhase = mind.developmentPhase;
	}
	// While the flag of influence everywhere is set, every desire counts as activated. Only the Gods' Playground sets
	// the flag in the game as it ships.
	mind.desires->everyDesireActivated =
	    Locator::playgroundTripSystem::has_value() && Locator::playgroundTripSystem::value().InfluenceEverywhere();
	// What it believed about things now gone is forgotten
	ForgetGoneThings(entity, mind);
	// As its turn moves its map position, the mountains and the water that it finds on its map can catch its eye, and
	// it looks far about. It sees from the map position before the move. A body off the map, or a body that the hand
	// holds, does not look. The looks come before the body grows in this turn, so the size of the last turn sets the
	// range of the looks.
	if (HeldByHand(entity))
	{
		return;
	}
	if (const auto from = ecs::thing_map_place::TurnLooksFrom(registry, entity); from.has_value())
	{
		LookAtLand(entity, creature, mind, *from);
		LookFarAbout(entity, mind, *from);
	}
}

void CreatureMindSystem::MindTurn(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	std::erase(_thinking, entity);
	if (!Thinks(registry, entity))
	{
		return;
	}
	const auto& creature = registry.Get<const Creature>(entity);
	auto& mind = registry.Get<CreatureMindState>(entity);
	auto& animation = registry.Get<CreatureAnimation>(entity);
	const auto& transform = registry.Get<const Transform>(entity);
	// Where the camera of the creature's own player is and looks, which tells whether that player looks at it
	struct View
	{
		glm::vec3 origin;
		glm::vec3 focus;
	};
	const auto reported = openblack::ecs::ReportedCameraOfItsPlayer(entity);
	const auto view =
	    reported.has_value() ? std::optional(View {.origin = reported->origin, .focus = reported->focus}) : std::nullopt;
	const bool held = HeldByHand(entity);
	// Only a creature's own player pays it attention, and not while the hand holds it; nor do its eyes sweep about
	// it then
	if (!held)
	{
		// It notes the region of the land where it stands, for its map of the places it went to
		ecs::creature_exploration_land::Visit(entity, {transform.position.x, transform.position.z});
		const bool lookedAt =
		    view.has_value() && creature_attention::IsLookingAt(view->origin, view->focus, transform.position);
		creature_desire_sources::CountTurn(mind.attention, lookedAt);
		if (lookedAt)
		{
			++mind.turnsLookedAt;
		}
		// What it thinks its player wants fades, but not while the hand holds it
		creature_perceived_desires::Fade(mind.perceivedDesires);
		// An action can stop the sweep of its eyes until the creature stops what it does. In Creature Isle, a dumb creature
		// looks at nothing for itself.
		if (mind.eyesSweep && !registry.AllOf<DumbCreature>(entity))
		{
			SweepEyes(entity, creature, mind, animation, transform);
		}
	}
	if (mind.feedbackSeconds.has_value())
	{
		*mind.feedbackSeconds += k_TurnSeconds;
	}
	// Held by the player's hand its mind stands still, but for showing what it wants once it has turned to the
	// player
	if (const auto heldTurn = creature_turn_order::WhileHeld(held, mind.showDesireOnHold);
	    heldTurn != creature_turn_order::HeldTurn::Think)
	{
		mind.heldSinceRestart = true;
		if (heldTurn == creature_turn_order::HeldTurn::ShowDesire)
		{
			ShowDesireOnHold(entity, mind, animation);
		}
		return;
	}
	// Under a script's control its desires stand still and it chooses nothing for itself: it only carries out
	// what it is given, and stands about once that is done
	const bool scripted = registry.AllOf<ScriptControlled>(entity);
	TurnBeforeDecision(entity, creature, mind, scripted);
	StepEmergencies(entity, creature, mind, scripted);
	// The head takes its look for the turn here: after the emergencies, but before the creature decides and before the
	// step of the turn runs
	mind.turnLook = creature_mind::TurnLook(mind.idle);
	// In Creature Isle, a tyke looks at its master in place of each other look
	if (!MasterLook(registry, entity).has_value())
	{
		// The look of the step also changes the eyes, but a script's focus takes the place of the look
		if (!mind.scriptFocus.has_value())
		{
			ApplyLookEyes(registry.TryGet<CreatureEyes>(entity), creature_mind::TurnLookEyes(mind.idle));
		}
		DrawDependentLook(entity, mind);
	}
	_thinking.push_back(entity);
}

void CreatureMindSystem::DesiresTurn(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	std::erase(_acting, entity);
	// A mind that the hand holds, or that does not think, stands still
	if (std::erase(_thinking, entity) == 0 || !Thinks(registry, entity))
	{
		return;
	}
	const auto& creature = registry.Get<const Creature>(entity);
	auto& mind = registry.Get<CreatureMindState>(entity);
	auto& animation = registry.Get<CreatureAnimation>(entity);
	const auto& transform = registry.Get<const Transform>(entity);
	// In Creature Isle, the night does not make a tyke tired
	const bool night = IsNight() && !registry.AllOf<Tyke>(entity);
	auto* needs = registry.TryGet<CreatureNeeds>(entity);
	const bool scripted = registry.AllOf<ScriptControlled>(entity);
	// The asker of a joint action can make its mind stand still: its desires and its feelings for other
	// creatures stand still, and it chooses nothing, but it carries out the orders of the asker
	const bool demobilised = registry.AllOf<CreatureDemobilised>(entity);
	// The other creature in a fight obeys the creature that started it: its desires stand still from the order to stand
	// still until the fight is over, or until it wins by a knock-out
	const auto* fighting = registry.TryGet<const CreatureFighting>(entity);
	const bool obeysInFight = creature_fight::ObeysInFight({
	    .fighting = fighting != nullptr,
	    // A stop does not change which creature started the fight. Only the other creature stands still.
	    .startedIt = fighting != nullptr && fighting->madeArena,
	    .won = fighting != nullptr && fighting->stage == CreatureFighting::Stage::Celebrate,
	    .onlyAsked = fighting != nullptr && fighting->part == CreatureFighting::Part::Asked,
	    .mindFree = fighting != nullptr && fighting->mindFree,
	});
	// How impressive it finds the other creatures, and the attention they gave it, fade each turn it thinks. They stand
	// still when its desires stand still.
	if (!scripted && !obeysInFight && !demobilised && mind.learnt.has_value())
	{
		creature_friendship::Fade(mind.learnt->creatures);
	}
	if (!scripted && !obeysInFight && !demobilised)
	{
		const auto body = needs != nullptr ? needs->needs : creature_physiology::Needs {};
		const auto state = SourceStateOf(entity, creature, mind, body.age);
		std::function<bool(uint32_t)> seesFriend;
		if (_friends.seenIsNotMissed)
		{
			seesFriend = [&registry, &transform](uint32_t other) {
				const auto friendly = static_cast<entt::entity>(other);
				const auto at = object_measures::PositionOf(registry, friendly);
				return at.has_value() &&
				       creature_mind::CanSeeObject(transform.position, *at, object_measures::Height(registry, friendly));
			};
		}
		creature_desires::UpdateSources(*mind.desires, [&](uint32_t type, const creature_desires::Desires& desires) {
			return ReadSource(type, desires, mind, body, night, state, seesFriend);
		});
		// What it saw to impress becomes less after the sources read it
		mind.impressFromSeeing = creature_desire_sources::ImpressAfterTurn(mind.impressFromSeeing);
		creature_desires::UpdateDesires(*mind.desires, k_TurnsPerSecond, DesireFloorOf(entity));
	}

	// After a knock-out, it takes up reactions again once it lies out cold no more and the agenda it had at the
	// knock-out is over
	if (const auto* after = registry.TryGet<const CreatureAfterFight>(entity);
	    after != nullptr && !registry.AllOf<CreatureKnockedOut>(entity) &&
	    (mind.idle.serial != after->agenda || mind.idle.step >= mind.idle.agenda.size()))
	{
		registry.Remove<CreatureAfterFight>(entity);
	}
	auto* eyes = registry.TryGet<CreatureEyes>(entity);
	// A creature that fainted, and since then did not come back to life and did not have a turn with no plan, does not
	// faint again. In Creature Isle, a creature that takes a thing from the hand does not faint. The advisor still tells
	// of it.
	if (needs != nullptr && needs->faint.has_value() && (needs->fainted || TakeStopsFaint(entity)))
	{
		TellFainting(entity);
		needs->faint.reset();
	}
	// Exhausted, starved or out of life while it is in a fight, it passes out: its fight is called off for both, and
	// nobody wins
	if (!mind.paused && Locator::creatureFightSystem::has_value() && fighting != nullptr && needs != nullptr &&
	    needs->faint.has_value() && mind.turn > k_TurnsBeforePassingOut)
	{
		TellFainting(entity);
		needs->faint.reset();
		Locator::creatureFightSystem::value().CallOffForPlan(entity);
		Locator::creatureFightSystem::value().KnockOut(entity);
		return;
	}
	// Paused, fighting or knocked out, the mind leaves the body alone. In a fight, the steps of the fight
	// choose the point that the head looks at. The other creature of a fight continues with what it did until the
	// first creature tells it to obey.
	const bool fightMovesBody = fighting != nullptr && fighting->part == CreatureFighting::Part::Obeys;
	if (mind.paused || fightMovesBody || registry.AllOf<CreatureKnockedOut>(entity))
	{
		// In Creature Isle, the fight step stops a fight between two creatures that are too different in size
		if (!mind.paused && fightMovesBody && FailUnequalFightStep(entity))
		{
			return;
		}
		// A paused body still draws a gesture that it was told to draw
		if (const auto* drawing = registry.TryGet<const CreatureGestureDrawing>(entity);
		    mind.paused && drawing != nullptr && !drawing->inDance)
		{
			StepGesture(entity);
		}
		if (!mind.paused)
		{
			animation.lookAt = FightLook(registry, entity, transform, mind);
			if (eyes != nullptr)
			{
				eyes->lookAt = animation.lookAt;
			}
		}
		return;
	}
	// Exhausted, starved or out of life, it passes out as a fight's loser does: it lies where it fell, then a
	// player's creature is carried to its pen to come round. A creature just put in the world stands up first.
	const bool fainting = needs != nullptr && needs->faint.has_value();
	if (fainting && Locator::creatureFightSystem::has_value())
	{
		if (mind.turn > k_TurnsBeforePassingOut)
		{
			TellFainting(entity);
			needs->faint.reset();
			Locator::creatureFightSystem::value().KnockOut(entity);
		}
		return;
	}
	// Without the fights' knock-outs, it drops where it stands and comes round there
	if (fainting && !creature_mind::IsUnconscious(mind.idle))
	{
		if (Locator::creatureLocomotionSystem::has_value())
		{
			Locator::creatureLocomotionSystem::value().Stop(entity);
		}
		// As with any change of plan, a pose ends and an action plays out before it drops
		animation.body = creature_layers::EndDance(creature_layers::EndLoop(animation.body));
		TellFainting(entity);
		creature_mind::Plan(mind.idle, creature_mind::Activity::Faint, creature_mind::Faint(ShownSize(creature)));
		needs->faint.reset();
	}
	// When the creature is free to choose, it plans the desires of the round for this turn. When no plan is ready, it
	// does nothing.
	if (!scripted && !demobilised && !mind.planActive && creature_mind::AgendaOver(mind.idle) &&
	    (needs == nullptr || !needs->faint.has_value()))
	{
		PlanCreature(entity, mind);
		// It counts the times it thinks and still has no plan, from the start of its last agenda
		if (mind.thinksWithoutPlanSerial != mind.idle.serial)
		{
			mind.thinksWithoutPlanSerial = mind.idle.serial;
			mind.thinksWithoutPlan = 0;
		}
		if (!mind.planActive && creature_mind::AgendaOver(mind.idle))
		{
			// The plan that it keeps has priority 0 from now, so the next choice can take any plan
			creature_planner::NoPlanRuns(mind.planner);
			// With no plan, the leash does not lead the creature
			mind.leashLead = creature_leash::Lead::None;
			++mind.thinksWithoutPlan;
			// A turn with no plan lets it faint again
			if (needs != nullptr)
			{
				needs->fainted = false;
			}
		}
	}
	_acting.push_back(entity);
}

void CreatureMindSystem::TakeWrittenSources(entt::entity creature)
{
	auto* mind = Locator::entitiesRegistry::value().TryGet<CreatureMindState>(creature);
	if (mind != nullptr)
	{
		mind_detail::TakeWrittenSources(creature, *mind);
	}
}

void CreatureMindSystem::ChangeDesireSource(entt::entity creature, uint32_t type, float amount)
{
	auto* mind = Locator::entitiesRegistry::value().TryGet<CreatureMindState>(creature);
	if (mind != nullptr && mind->desires.has_value())
	{
		creature_desires::ChangeSource(*mind->desires, type, amount);
	}
}

bool CreatureMindSystem::ForceDesireOn(entt::entity creature, creature_desires::Desire desire, entt::entity thing)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* mind = registry.Valid(creature) ? registry.TryGet<CreatureMindState>(creature) : nullptr;
	return mind != nullptr && registry.Valid(thing) && ForceDesireAbout(creature, *mind, desire, thing);
}

void CreatureMindSystem::ChangeDesires(entt::entity creature, const std::function<void(creature_desires::Desires&)>& change)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* mind = registry.Valid(creature) ? registry.TryGet<CreatureMindState>(creature) : nullptr;
	const auto* body = mind != nullptr ? registry.TryGet<const Creature>(creature) : nullptr;
	if (body == nullptr)
	{
		return;
	}
	SetUpMind(creature, *body, *mind);
	if (!mind->desires.has_value())
	{
		return;
	}
	// Its stage of growing up decides which desires are active before the script has its say, not after
	if (mind->desiresPhase != mind->developmentPhase)
	{
		creature_desires::ActivateForPhase(*mind->desires, Phases(), mind->developmentPhase);
		mind->desiresPhase = mind->developmentPhase;
	}
	change(*mind->desires);
	mind_detail::TakeWrittenSources(creature, *mind);
}
