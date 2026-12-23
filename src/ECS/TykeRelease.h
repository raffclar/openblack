/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/fwd.hpp>

namespace openblack::ecs
{
class Registry;
}

/// In Creature Isle, what happens to the tykes of a creature that goes from the game
namespace openblack::ecs::tyke_release
{

/// Each tyke of the master that goes is no longer a tyke. It loses its master, and the place of its master becomes -1.
/// It keeps whether it followed its master. The function makes no store of components, so it can run while the registry
/// removes components.
void ReleaseTykesOf(Registry& registry, entt::entity master);

} // namespace openblack::ecs::tyke_release
