/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Graveyards.h"

#include <mutex>
#include <vector>

#include <spdlog/spdlog.h>

#include "ECS/Components/Abode.h"
#include "ECS/Components/Graveyard.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Workshop.h"
#include "ECS/GraveyardRules.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"

namespace openblack::graveyards
{
namespace
{
using ecs::components::Abode;
using ecs::components::Graveyard;
using ecs::components::SpellDispenser;
using ecs::components::StandInGraves;
using ecs::components::Town;
using ecs::components::Workshop;

ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

/// The town a building belongs to, none when its town is gone
entt::entity TownOfBuilding(entt::entity building)
{
	const auto& registry = Entities();
	const auto* abode = registry.TryGet<const Abode>(building);
	if (abode == nullptr)
	{
		return entt::null;
	}
	const auto& towns = registry.Context().towns;
	const auto found = towns.find(abode->townId);
	return found != towns.end() && registry.Valid(found->second) ? found->second : entt::null;
}

/// Whether the building working as a town's graveyard works. It is usually a graveyard, but may be another civic
/// building that took over from one
bool Works(entt::entity building)
{
	return building != entt::null && Entities().Valid(building) && ecs::villager_home::IsFunctional(building);
}

/// Whether the building takes over as its town's graveyard when the graveyard goes
bool TakesOver(entt::entity building)
{
	const auto* info = ecs::world_objects::AbodeInfoOf(building);
	return info != nullptr && graveyard::TakesOverAsGraveyard(info->abodeType);
}

/// A burial on another civic building standing in as the town's graveyard. This is the original game's behaviour: the
/// burial is counted as if the building were a graveyard, on a value of the building's own, and the building's model
/// shows its scaffold over its finished model from then on.
void CountBurialOnStandIn(entt::entity building)
{
	auto& registry = Entities();
	const auto* info = ecs::world_objects::AbodeInfoOf(building);
	if (info == nullptr)
	{
		return;
	}
	auto* dispenser = registry.TryGet<SpellDispenser>(building);
	const auto* kept = registry.TryGet<const StandInGraves>(building);
	auto* workshop = registry.TryGet<Workshop>(building);
	uint32_t count = 0;
	switch (graveyard::StandInCountOf(info->abodeType))
	{
	case graveyard::StandInCount::None:
		return;
	case graveyard::StandInCount::ScaffoldTurns:
		// The count is the turns until the workshop finishes its scaffold. Thus a burial on a workshop that makes no
		// scaffold puts it one turn from a scaffold, which it then makes with no wood. A burial on a workshop that makes a
		// scaffold delays that scaffold by one turn.
		if (workshop == nullptr)
		{
			return;
		}
		count = static_cast<uint32_t>(workshop->makingTurns);
		break;
	case graveyard::StandInCount::Kept:
		// TODO(totems): the hand letting go of a totem it slid sets this count to where it was let go
		count = kept != nullptr ? kept->count : 0;
		break;
	case graveyard::StandInCount::DispenserTurns:
		if (dispenser == nullptr)
		{
			return;
		}
		count = dispenser->timer.tick;
		break;
	}
	const auto burial = graveyard::BurialOnStandIn(count);
	if (!burial.has_value())
	{
		return;
	}
	if (dispenser != nullptr)
	{
		dispenser->timer.tick = burial->count;
	}
	if (workshop != nullptr)
	{
		workshop->makingTurns = static_cast<int32_t>(burial->count);
	}
	registry.AssignOrReplace<StandInGraves>(building, StandInGraves {.count = burial->count, .partsShown = burial->partsShown});
	registry.SetDirty();
}

/// The graveyard counts one more burial, if it has a town and works, until it is full; its graves follow
void CountBurial(entt::entity graveyard)
{
	auto& registry = Entities();
	if (TownOfBuilding(graveyard) == entt::null || !ecs::villager_home::IsFunctional(graveyard))
	{
		return;
	}
	auto* yard = registry.TryGet<Graveyard>(graveyard);
	if (yard == nullptr)
	{
		CountBurialOnStandIn(graveyard);
		return;
	}
	const auto burials = graveyard::BurialsAfterDeath(yard->burials);
	if (burials != yard->burials)
	{
		yard->burials = burials;
		registry.SetDirty();
	}
}
} // namespace

void Made(entt::entity graveyard)
{
	auto& registry = Entities();
	if (!registry.Valid(graveyard))
	{
		return;
	}
	registry.AssignOrReplace<Graveyard>(graveyard);
	if (ecs::villager_home::IsFunctional(graveyard))
	{
		StartsWorking(graveyard);
	}
}

void StartsWorking(entt::entity graveyard)
{
	auto& registry = Entities();
	if (!registry.AllOf<Graveyard>(graveyard))
	{
		return;
	}
	if (const auto town = TownOfBuilding(graveyard); town != entt::null)
	{
		auto& data = registry.Get<Town>(town);
		const bool holds = data.graveyard != entt::null && registry.Valid(data.graveyard);
		if (graveyard::TakesNewGraveyard(holds, data.graveyardGone))
		{
			data.graveyard = graveyard;
		}
	}
	CountBurial(graveyard);
}

void TownPersonDied(entt::entity town)
{
	if (const auto graveyard = GraveyardOf(town); graveyard != entt::null)
	{
		CountBurial(graveyard);
	}
}

void Lost(entt::entity graveyard)
{
	auto& registry = Entities();
	const auto town = TownOfBuilding(graveyard);
	if (town == entt::null)
	{
		return;
	}
	auto& data = registry.Get<Town>(town);
	if (!registry.AllOf<Graveyard>(graveyard))
	{
		// A building that worked as the town's graveyard goes. The town continues to hold it, thus it wants no new graveyard.
		data.graveyardGone = graveyard::HoldsGoneGraveyard(false, data.graveyard == graveyard, data.graveyardGone);
		if (data.graveyard == graveyard)
		{
			data.graveyard = entt::null;
		}
		return;
	}
	data.graveyardGone = graveyard::HoldsGoneGraveyard(true, data.graveyard == graveyard, data.graveyardGone);
	std::vector<entt::entity> others;
	std::vector<graveyard::OtherBuilding> facts;
	for (const auto building : data.abodes)
	{
		if (building != graveyard && registry.Valid(building))
		{
			others.push_back(building);
			facts.push_back({.working = Works(building), .takesOver = TakesOver(building)});
		}
	}
	const auto takesOver = graveyard::GraveyardAfterLoss(data.graveyard == graveyard, facts);
	data.graveyard = takesOver.has_value() ? others.at(*takesOver) : entt::null;
}

bool HasWorkingGraveyard(entt::entity town)
{
	return Works(GraveyardOf(town));
}

entt::entity GraveyardOf(entt::entity town)
{
	const auto& registry = Entities();
	if (!registry.Valid(town))
	{
		return entt::null;
	}
	const auto* data = registry.TryGet<const Town>(town);
	if (data != nullptr && data->graveyardGone)
	{
		// The original game reads the building that went here. The town has no graveyard to use.
		static std::once_flag s_Logged;
		std::call_once(s_Logged, [] {
			SPDLOG_LOGGER_WARN(spdlog::get("game"),
			                   "A town uses a graveyard that went: the original game reads a building that is gone here");
		});
		return entt::null;
	}
	return data != nullptr && registry.Valid(data->graveyard) ? data->graveyard : entt::null;
}

uint32_t GravesShown(entt::entity graveyard)
{
	const auto* yard = Entities().TryGet<const Graveyard>(graveyard);
	return yard != nullptr ? graveyard::GravesShown(yard->burials) : 0;
}

} // namespace openblack::graveyards
