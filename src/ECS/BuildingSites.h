/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"

namespace openblack::ecs::components
{
struct BuildingSite;
} // namespace openblack::ecs::components

/// A town's building sites as its villagers see them: which sites a town has, whether one is still worth working at, how
/// many builders it wants and how much, the wood at it and its worth, and its builders coming and going. A building has
/// a site for each town building it, so a site is named by its town and its building.
namespace openblack::ecs::construction
{

/// The buildings at which a town has a site
[[nodiscard]] std::vector<entt::entity> SitesOfTown(entt::entity town);
/// The buildings at which a town has a site, in the order of the town's list: the newest site first
[[nodiscard]] std::vector<entt::entity> SitesOfTownNewestFirst(entt::entity town);

/// The town a building going up was planned by, none if none
[[nodiscard]] entt::entity TownOfSite(entt::entity building);

/// A town's site at a building, none if it has none there
[[nodiscard]] components::BuildingSite* SiteOf(entt::entity town, entt::entity building);
/// The site of a building that wood brought by a hand or a creature goes onto, none if none takes it
[[nodiscard]] components::BuildingSite* BroughtWoodSite(entt::entity building);
/// Whether a thing is a building that goes up: anything built that is still short of fully built (a building, a worship
/// site, the temple), or a building that its town mends while it is below its full life
[[nodiscard]] bool IsBeingBuilt(entt::entity thing);

/// Whether a thing stands whole, so that no builder works at it: built, and its life full. The game always counts a rock,
/// a dead tree and the other such things with the fixed mark as whole.
[[nodiscard]] bool IsBuiltAndRepaired(entt::entity building);
/// Whether the town has a site at the building and the building still wants building or mending
[[nodiscard]] bool IsSiteValid(entt::entity town, entt::entity building);

/// The most builders the building takes
[[nodiscard]] int32_t MaxBuilders(entt::entity building);
/// The builders the town's site still wants, below none when more work at it than the building takes
[[nodiscard]] int32_t BuildersNeeded(entt::entity town, entt::entity building);
/// How much the town's site wants villagers, 0 to 1
[[nodiscard]] float DesireForVillagers(entt::entity town, entt::entity building);

/// What the sites of a town ask of its villagers. Each list has one entry for each site, in the order of the town's
/// list: the newest site first. The town adds up the entries in this order.
struct SiteNeeds
{
	/// How much each site wants villagers
	std::vector<float> desires;
	/// The builders at each site
	std::vector<uint32_t> builders;
	/// The most builders that each site takes
	std::vector<int32_t> places;
};
[[nodiscard]] SiteNeeds SiteNeedsOfTown(entt::entity town);

/// How much a built building wants mending, 0 to 1: an abode of a town only once it is worn down to its town's mark and,
/// where people live, while someone lives there; nothing else is mended by builders
[[nodiscard]] float DesireToBeRepaired(entt::entity building);
/// Whether the town's site was opened to mend a building already built
[[nodiscard]] bool IsRepairSite(entt::entity town, entt::entity building);
/// How much the town's mending site wants its builders: its want of villagers by its building's want of mending
[[nodiscard]] float SiteDesireToBeRepaired(entt::entity town, entt::entity building);

/// The wood lying at a site
[[nodiscard]] uint32_t WoodAt(const components::BuildingSite& site);
/// The wood lying at the town's site
[[nodiscard]] uint32_t WoodAtSite(entt::entity town, entt::entity building);
/// The wood pile of the newest site at an abode, none if the abode has no site or the site has no pile yet. The site of
/// a workshop keeps its wood on the wood pile of the workshop. A building that is not an abode gives none.
[[nodiscard]] entt::entity WoodPileOfAbodeSite(entt::entity building);
/// What a site counts the building worth in wood
[[nodiscard]] float SiteWoodValue(entt::entity building);
/// The wood the town's site still wants to build it
[[nodiscard]] float WoodNeededToBuild(entt::entity town, entt::entity building);

/// The building's reach across the ground, and the map position of its edge nearest a place (see
/// building_site::OutFrom). The point of a food pile is as far out as the pile is raised by what it holds.
[[nodiscard]] float BuildingRadius(entt::entity building);
[[nodiscard]] map_coords::MapCoords NearestEdgeToPos(entt::entity building, const map_coords::MapCoords& place);

/// A villager sets to work at its town's site, counted again each time; and is let go of it, every time it was counted
/// gone
void AddWorker(entt::entity town, entt::entity building, entt::entity villager);
void RemoveWorker(entt::entity town, entt::entity building, entt::entity villager);

/// The town's main storage pit, if it has one: the pit that last started to work
[[nodiscard]] std::optional<entt::entity> StoragePitOf(entt::entity town);

/// The main storage pit of each town, by the id of the town, as StoragePitOf finds it. A step that wants the pits of
/// many towns makes this list one time.
[[nodiscard]] std::vector<std::pair<uint32_t, entt::entity>> MainStoragePits();

} // namespace openblack::ecs::construction
