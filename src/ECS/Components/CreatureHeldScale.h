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

/// In Creature Isle, a script that sets the scale of a creature holds the creature at that scale. While the creature has
/// this component:
/// - its body stays at the scale, and its growth, its pen, a new height and a new size do not change its body;
/// - the radius that it keeps from things on its walks follows the scale, not its own size;
/// - a script that gets its scale gets this scale.
/// The component goes when the script releases the creature. The base game never adds it.
struct CreatureHeldScale
{
	/// The scale that the script gave, always above 0
	float scale {1.0f};
};

} // namespace openblack::ecs::components
