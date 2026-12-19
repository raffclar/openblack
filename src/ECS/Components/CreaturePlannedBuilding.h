/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/entity.hpp>

namespace openblack::ecs::components
{

/// In Creature Isle, the building that a creature planned last for a town that it helps. The next steps of its agenda go
/// to the plan, cast it up, and make the town start it. The creature keeps the plan until it plans another building.
struct CreaturePlannedBuilding
{
	entt::entity plan {entt::null};
};

} // namespace openblack::ecs::components
