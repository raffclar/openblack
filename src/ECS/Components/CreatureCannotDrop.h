/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

namespace openblack::ecs::components
{

/// In Creature Isle, a script stopped the creature from dropping what it holds when the player directs it. A creature
/// without this component can drop things.
struct CreatureCannotDrop
{
};

} // namespace openblack::ecs::components
