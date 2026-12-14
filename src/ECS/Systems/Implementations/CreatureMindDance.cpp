/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// A creature's dance with the villagers of a town: the world's side of each stage that its mind orders, and what its
// mind sees of the dance

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <bit>
#include <optional>
#include <utility>

#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Creature/CreatureDance.h"
#include "CreatureMindSystem.h"
#include "CreatureMindSystemDetail.h"
#include "ECS/Components/CreatureDance.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/DanceMoves.h"
#include "ECS/Dances.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/TownCensus.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "ObjectMeasures.h"
#include "VillagerCreatureDance.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_mind::DanceOrder;

namespace
{
ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

/// The creature's dance record, made the first time it needs one
CreatureDance& DanceRecordOf(entt::entity creature)
{
	auto& registry = Entities();
	if (auto* record = registry.TryGet<CreatureDance>(creature))
	{
		return *record;
	}
	return registry.Assign<CreatureDance>(creature);
}

/// The creature's dance, while it is there
entt::entity DanceOf(const CreatureDance& record)
{
	return ecs::dances::IsDance(Entities(), record.dance) ? record.dance : entt::null;
}

uint32_t Turn()
{
	return Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
}

/// The villagers that the creature called leave its list. One in the hand, dancing for it or under its control stops
/// its dance and decides what to do.
void ReleaseDancers(CreatureDance& record)
{
	auto& registry = Entities();
	for (const auto villager : std::exchange(record.dancers, {}))
	{
		auto* action = registry.Valid(villager) ? registry.TryGet<LivingAction>(villager) : nullptr;
		if (action == nullptr || !Locator::livingActionSystem::has_value())
		{
			continue;
		}
		auto& living = Locator::livingActionSystem::value();
		if (!creature_dance::DecidesWhenReleased(living.VillagerGetState(*action, LivingAction::Index::Top)))
		{
			continue;
		}
		if (ecs::dances::DanceOf(registry, villager) != entt::null)
		{
			ecs::dances::RemoveDancer(registry, villager);
		}
		static_cast<void>(living.VillagerChangeTopState(*action, VillagerStates::DecideWhatToDo));
	}
	record.calledBy.reset();
}

/// The dance goes, and its dancers decide what to do
void ClearDance(CreatureDance& record)
{
	const auto dance = DanceOf(record);
	if (dance != entt::null && Locator::danceSystem::has_value())
	{
		Locator::danceSystem::value().Destroy(dance);
	}
	record.dance = entt::null;
	record.lastPlaces.clear();
}

/// Calls the free grown up people of a villager's town to the dance; whether enough came
bool Summon([[maybe_unused]] entt::entity creature, CreatureDance& record, std::optional<uint32_t> villager, uint32_t fewest)
{
	auto& registry = Entities();
	const auto person = villager.has_value() ? static_cast<entt::entity>(*villager) : entt::null;
	if (person == entt::null || !registry.Valid(person) || !registry.AllOf<Villager>(person))
	{
		return false;
	}
	const auto town = registry.Get<const Villager>(person).town;
	if (town == entt::null || !registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return false;
	}
	const auto order = ecs::villager_creature_dance::SummonOrder(town);
	std::vector<uint32_t> free;
	free.reserve(order.size());
	std::ranges::transform(order, std::back_inserter(free), [](entt::entity entity) { return entt::to_integral(entity); });
	// The adults of the town now, as the game counts each villager that joins or leaves the town
	const auto adults = ecs::town_census::CountOf(registry, town).adults;
	const auto dance = DanceOf(record);
	const auto joined = creature_dance::Summon(free, fewest, adults, [dance](uint32_t id) {
		return dance != entt::null &&
		       ecs::villager_creature_dance::StartWorshippingCreature(static_cast<entt::entity>(id), dance);
	});
	if (!joined.has_value())
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Creature {} stops its dance: too few villagers to dance with",
		                    entt::to_integral(creature));
		return false;
	}
	// The list holds the last called first
	for (const auto id : *joined)
	{
		record.dancers.insert(record.dancers.begin(), static_cast<entt::entity>(id));
	}
	return true;
}

/// Sends each called villager to its place; whether it sent any
bool SendToPlaces(CreatureDance& record)
{
	const auto dance = DanceOf(record);
	bool sent = false;
	for (const auto villager : record.dancers)
	{
		if (Entities().Valid(villager) && ecs::villager_creature_dance::SendToPlace(villager, dance))
		{
			sent = true;
		}
	}
	return sent;
}
} // namespace

std::optional<glm::vec2> CreatureMindSystem::DanceAreaFor(entt::entity creature, glm::vec2 villager)
{
	const auto& registry = Entities();
	const auto width = creature_dance::AreaWidth(object_measures::TwoDRadius(registry, creature));
	return mind_detail::ClearAreaFor(registry, creature, villager, width, false);
}

void CreatureMindSystem::SituateDance(entt::entity creature, const creature_plan_actions::Executor& executor,
                                      glm::vec2 villager, creature_plan_actions::Situation& situation)
{
	// The creature notes some dances as it starts to plan them, whether or not it finds a place for them
	if (creature_dance::TurnsBetween(executor.danceType).has_value())
	{
		NoteImpressiveDance(creature, executor.danceType);
	}
	situation.danceArea = DanceAreaFor(creature, villager);
	if (Locator::infoConstants::has_value() && executor.danceType < Locator::infoConstants::value().dance.size())
	{
		const auto& row = Locator::infoConstants::value().dance.at(executor.danceType);
		situation.fewestDancers = row.minimumDancers;
		situation.danceBeats = row.totalNumBeats;
	}
}

void CreatureMindSystem::NoteImpressiveDance(entt::entity creature, uint32_t type)
{
	auto& record = DanceRecordOf(creature);
	record.lastImpressiveTurn = Turn();
	record.lastImpressiveType = type;
}

bool CreatureMindSystem::MayDanceAgain(entt::entity creature, uint32_t type)
{
	const auto* record = Entities().TryGet<const CreatureDance>(creature);
	return creature_dance::MayDanceAgain(type, record != nullptr ? record->lastImpressiveType : 0,
	                                     record != nullptr ? record->lastImpressiveTurn : 0, Turn());
}

std::optional<creature_mind::Senses::DanceView> CreatureMindSystem::DanceViewOf(entt::entity creature,
                                                                                const creature_mind::IdleMind& idle)
{
	if (idle.step >= idle.agenda.size() || idle.agenda[idle.step].kind != creature_mind::Step::Kind::Dance)
	{
		return std::nullopt;
	}
	auto& registry = Entities();
	auto* record = registry.TryGet<CreatureDance>(creature);
	creature_mind::Senses::DanceView view;
	const auto dance = record != nullptr ? DanceOf(*record) : entt::null;
	if (dance == entt::null)
	{
		return view;
	}
	view.exists = true;
	// A dancer that stands somewhere other than in the last turn moves
	std::vector<CreatureDance::Place> places;
	for (const auto dancer : ecs::dances::Dancers(registry, dance))
	{
		const auto* at = registry.TryGet<const Transform>(dancer);
		if (at == nullptr)
		{
			continue;
		}
		const auto last = std::ranges::find(record->lastPlaces, dancer, &CreatureDance::Place::dancer);
		if (last != record->lastPlaces.end() && glm::xz(last->position) != glm::xz(at->position))
		{
			view.dancersMoving = true;
		}
		places.push_back({.dancer = dancer, .position = at->position});
	}
	record->lastPlaces = std::move(places);
	const auto* dancer = registry.TryGet<const Dancer>(creature);
	const auto& data = registry.Get<const Dance>(dance);
	if (dancer == nullptr || dancer->dance != dance || dancer->group >= data.groups.all.size() ||
	    !Locator::danceSystem::has_value())
	{
		return view;
	}
	const auto& group = data.groups.all[dancer->group];
	const auto found = std::ranges::find(group.dancers, creature);
	if (found == group.dancers.end())
	{
		return view;
	}
	const auto slot = static_cast<std::size_t>(found - group.dancers.begin());
	const auto position = glm::xz(registry.Get<const Transform>(creature).position);
	view.inGroup = true;
	view.action = group.move.action;
	view.first = group.move.first;
	view.second = std::bit_cast<float>(group.move.second);
	view.danceAngle = data.angle;
	view.danceRate = data.rate;
	view.groupCentre = map_coords::ToMetres(ecs::dance_moves::GroupCentre(data, dancer->group));
	const auto slotAt = ecs::dance_moves::SlotPosition(data, dancer->group, slot, Locator::danceSystem::value().Shapes());
	view.place = map_coords::ToMetres(slotAt);
	view.placeDistance = gutils::GetDistanceInMetres(map_coords::FromMetres(position), slotAt);
	if (const auto* locomotion = registry.TryGet<const CreatureLocomotion>(creature))
	{
		view.heading = locomotion->heading;
	}
	return view;
}

void CreatureMindSystem::CarryOutDance(entt::entity creature, creature_mind::IdleMind& idle, const DanceOrder& order)
{
	auto& registry = Entities();
	auto& record = DanceRecordOf(creature);
	switch (order.kind)
	{
	case DanceOrder::Kind::Clear:
		ClearDance(record);
		break;
	case DanceOrder::Kind::Set:
	{
		const bool known = Locator::infoConstants::has_value() && order.type < Locator::infoConstants::value().dance.size();
		if (known && Locator::danceSystem::has_value())
		{
			const auto height = registry.Get<const Transform>(creature).position.y;
			record.dance = Locator::danceSystem::value().Create(static_cast<DanceInfo>(order.type),
			                                                    glm::vec3(order.point.x, height, order.point.y), creature, 0,
			                                                    false, entt::null);
		}
		creature_mind::DanceOrderDone(idle, known);
		break;
	}
	case DanceOrder::Kind::Summon:
		record.calledBy = idle.serial;
		creature_mind::DanceOrderDone(idle, Summon(creature, record, order.villager, order.count));
		break;
	case DanceOrder::Kind::StopLooking:
		// Its eyes stop the sweep of the cells about it until it stops what it does. The head still turns.
		if (auto* mind = registry.TryGet<CreatureMindState>(creature))
		{
			mind->eyesSweep = false;
		}
		creature_mind::DanceOrderDone(idle, true);
		break;
	case DanceOrder::Kind::SendToPlaces:
		creature_mind::DanceOrderDone(idle, SendToPlaces(record));
		break;
	case DanceOrder::Kind::Start:
		if (const auto dance = DanceOf(record); dance != entt::null)
		{
			auto& data = registry.Get<Dance>(dance);
			data.state = Dance::State::Dancing;
			data.startTurn = Turn();
			data.clock = 0.0f;
			record.startedBy = idle.serial;
		}
		creature_mind::DanceOrderDone(idle, true);
		break;
	case DanceOrder::Kind::TellToDance:
	{
		const auto villager = order.villager.has_value() ? static_cast<entt::entity>(*order.villager) : entt::null;
		if (villager == entt::null || !registry.Valid(villager) || !registry.AllOf<Villager>(villager))
		{
			creature_mind::DanceOrderDone(idle, false);
			break;
		}
		for (const auto dancer : record.dancers)
		{
			if (registry.Valid(dancer))
			{
				ecs::villager_creature_dance::TellToDance(dancer);
			}
		}
		creature_mind::DanceOrderDone(idle, true);
		break;
	}
	case DanceOrder::Kind::Dance:
		// The creature joins its own dance, in a group that takes a creature
		if (const auto dance = DanceOf(record); dance != entt::null && !registry.AllOf<Dancer>(creature))
		{
			static_cast<void>(
			    ecs::dances::AddDancer(registry, dance, creature, DanceGroup::k_AnySex, creature_dance::k_CreatureDanceType));
		}
		break;
	case DanceOrder::Kind::Stop:
		if (const auto dance = DanceOf(record); dance != entt::null)
		{
			registry.Get<Dance>(dance).state = Dance::State::Stopped;
		}
		break;
	case DanceOrder::Kind::WaitUntilStill:
		break;
	}
}

void CreatureMindSystem::KeepDanceWithAgenda(entt::entity creature, const creature_mind::IdleMind& idle)
{
	auto& registry = Entities();
	auto* record = registry.TryGet<CreatureDance>(creature);
	// The creature stopped the agenda that called its dancers: they leave its list
	if (record != nullptr && !record->dancers.empty() &&
	    !creature_dance::DanceGoesOn(record->calledBy, idle.serial, idle.step < idle.agenda.size()))
	{
		ReleaseDancers(*record);
	}
	const auto dance = record != nullptr ? DanceOf(*record) : entt::null;
	if (dance == entt::null || registry.Get<const Dance>(dance).state != Dance::State::Dancing)
	{
		return;
	}
	// The dance continues through all the steps of the agenda that started it, also the steps between the start and the
	// dance, such as the turn to the temple. It stops when that agenda ends or another replaces it.
	if (!creature_dance::DanceGoesOn(record->startedBy, idle.serial, idle.step < idle.agenda.size()))
	{
		registry.Get<Dance>(dance).state = Dance::State::Stopped;
	}
}

void CreatureMindSystem::DrawDependentLook(entt::entity creature, CreatureMindState& mind)
{
	mind.dependentLook.reset();
	// A script's focus holds the head, and then the step's look draws nothing. The look of the turn comes from the step
	// that the last turn left, so a look that holds for one more turn draws again.
	const auto& gaze = mind.turnLook;
	if (mind.scriptFocus.has_value() || !gaze.has_value() || !gaze->dependents)
	{
		return;
	}
	const auto* record = Entities().TryGet<const CreatureDance>(creature);
	const auto called = record != nullptr ? record->dancers.size() : 0;
	const auto pick = creature_dance::DependentToLookAt(called, [this](uint32_t range) { return _random.GameRand(range); });
	if (pick.has_value())
	{
		mind.dependentLook = entt::to_integral(record->dancers[*pick]);
	}
}
