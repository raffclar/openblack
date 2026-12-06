/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TownStatsNow.h"

#include <algorithm>
#include <array>
#include <span>

#include "ECS/Components/Abode.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"
#include "ECS/StatisticsRules.h"
#include "ECS/TownCensus.h"
#include "ECS/TownHomes.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::components;

namespace
{
/// The info of a tribe's kind of abode, if it has one
const GAbodeInfo* FindAbodeInfo(Tribe tribe, AbodeNumber number)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& abodes = Locator::infoConstants::value().abode;
	const auto found = std::ranges::find_if(
	    abodes, [tribe, number](const GAbodeInfo& info) { return info.tribeType == tribe && info.abodeNumber == number; });
	return found != abodes.end() ? &*found : nullptr;
}

/// The info of the row that a villager uses, or none when the table has no such row
const GVillagerInfo* VillagerInfoOf(const Villager& villager)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& villagers = Locator::infoConstants::value().villager;
	const auto row = RowOf(villager, [&villagers](Tribe tribe, VillagerNumber number) {
		return GVillagerInfo::FindIn(villagers, tribe, number).value_or(VillagerInfo::None);
	});
	const auto index = static_cast<size_t>(row);
	return row != VillagerInfo::None && index < villagers.size() ? &villagers.at(index) : nullptr;
}

/// Count the town's people: each sex, the adults and the children, the disciples of each kind and the food that they
/// need for their dinner
void CountPeople(const openblack::ecs::Registry& registry, entt::entity town, TownStats& stats)
{
	for (const auto entity : openblack::ecs::town_census::PeopleOf(registry, town))
	{
		const auto& villager = registry.Get<const Villager>(entity);
		++(villager.sex == Villager::Sex::MALE ? stats.men : stats.women);
		if (villager.lifeStage == Villager::LifeStage::Child)
		{
			++stats.children;
		}
		else
		{
			++stats.adults;
		}
		if (const auto* disciple = registry.TryGet<const Disciple>(entity); disciple != nullptr)
		{
			++stats.disciples.at(static_cast<size_t>(disciple->type));
		}
		if (const auto* info = VillagerInfoOf(villager); info != nullptr)
		{
			stats.foodForDinner += static_cast<float>(info->foodReqiredForDinner);
		}
	}
}

/// Count the town's built abodes and miracle dispensers: the buildings of each number, the civic buildings, and the
/// places and the room in the homes
void CountBuildings(const openblack::ecs::Registry& registry, entt::entity town, const Town& data, Tribe tribe,
                    TownStats& stats)
{
	// The info of each kind of abode of the tribe. Each kind keeps the first row that matches, as a search of the table
	// gives.
	std::array<const GAbodeInfo*, static_cast<size_t>(AbodeNumber::_COUNT)> tribeAbodes {};
	std::span<const GAbodeInfo> rows;
	if (Locator::infoConstants::has_value())
	{
		rows = Locator::infoConstants::value().abode;
	}
	for (const auto& info : rows)
	{
		const auto number = static_cast<size_t>(info.abodeNumber);
		if (info.tribeType == tribe && number < tribeAbodes.size() && tribeAbodes.at(number) == nullptr)
		{
			tribeAbodes.at(number) = &info;
		}
	}
	for (const auto entity : openblack::ecs::town_census::AbodesOf(registry, data.id))
	{
		const auto& abode = registry.Get<const Abode>(entity);
		const auto index = static_cast<size_t>(abode.type);
		const auto* info = index < tribeAbodes.size() ? tribeAbodes.at(index) : FindAbodeInfo(tribe, abode.type);
		// A building counts among the town's buildings and their places once it is built
		const auto* progress = registry.TryGet<const BuildProgress>(entity);
		if (progress != nullptr && progress->built < 1.0f)
		{
			continue;
		}
		openblack::ecs::town_stats::CountBuilding(stats, abode.type, info != nullptr ? info->abodeType : AbodeType {});
		if (info != nullptr && info->maxVillagersInAbode + info->maxChildrenInAbode != 0)
		{
			++stats.abodesWithPlaces;
			stats.adultPlaces += info->maxVillagersInAbode;
			stats.childPlaces += info->maxChildrenInAbode;
			stats.totalPlaces += info->maxVillagersInAbode + info->maxChildrenInAbode;
			const auto household = openblack::ecs::town_homes::HouseholdOf(registry, entity);
			stats.adultRoom += static_cast<int32_t>(info->maxVillagersInAbode) - static_cast<int32_t>(household.adults);
			stats.childRoom += static_cast<int32_t>(info->maxChildrenInAbode) - static_cast<int32_t>(household.children);
		}
	}
	// A miracle dispenser is always built. It counts among the town's buildings, by its number, and among its civic
	// buildings.
	for (const auto entity : openblack::ecs::town_census::DispensersOf(registry, town))
	{
		const auto* info = openblack::ecs::world_objects::AbodeInfoOf(entity);
		openblack::ecs::town_stats::CountBuilding(stats, info != nullptr ? info->abodeNumber : AbodeNumber::SpellDispenser,
		                                          info != nullptr ? info->abodeType : AbodeType::SpellDispenser);
	}
}
} // namespace

void openblack::ecs::town_stats::CountBuilding(TownStats& stats, AbodeNumber number, AbodeType type)
{
	if (const auto index = static_cast<size_t>(number); index < stats.abodesByNumber.size())
	{
		++stats.abodesByNumber.at(index);
	}
	if (statistics::IsCivicBuilding(type))
	{
		++stats.civicBuildings;
	}
}

TownStats openblack::ecs::town_stats::Now(const Registry& registry, entt::entity town)
{
	TownStats stats;
	if (town == entt::null || !registry.Valid(town) || !registry.AllOf<Town, Tribe>(town))
	{
		return stats;
	}
	CountPeople(registry, town, stats);
	CountBuildings(registry, town, registry.Get<const Town>(town), registry.Get<const Tribe>(town), stats);
	// What its people carry and the wood at its sites, as the town keeps count
	if (const auto* tally = registry.TryGet<const TownResourceTally>(town))
	{
		stats.foodCarried = tally->foodCarried;
		stats.woodCarried = tally->woodCarried;
		stats.woodAtSites = tally->woodAtSites;
	}
	return stats;
}
