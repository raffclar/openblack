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

/// In Creature Isle, a script can tell a creature to use only its right hand. The creature then reaches for a thing
/// with its right hand, also when the thing is on its left side. The tag goes when the script releases the creature.
struct CreatureRightHandOnly
{
};

} // namespace openblack::ecs::components
