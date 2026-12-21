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

/// In Creature Isle, the fight power of a creature as a script set it last. A new creature has full power, 1. In a fight,
/// the scripts read and set the stamina of the fight in its place.
struct CreatureFightPower
{
	float power {1.0f};
};

} // namespace openblack::ecs::components
