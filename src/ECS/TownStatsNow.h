/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/fwd.hpp>

#include "ECS/Components/TownDesire.h"
#include "Enums.h"

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::town_stats
{

/// Add one built building to the counts of the buildings of each number and of the civic buildings
void CountBuilding(components::TownStats& stats, AbodeNumber number, AbodeType type);

/// The figures of a town's people and buildings now. The game changes these figures at each change: a villager that
/// joins, leaves or moves home, and a building that starts to work or goes. The town desire turn counts the same
/// figures, so a rule that reads them between two turns must use this count. A thing that is not a town has no figures.
[[nodiscard]] components::TownStats Now(const Registry& registry, entt::entity town);

} // namespace openblack::ecs::town_stats
