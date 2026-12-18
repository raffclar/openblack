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

/// In Creature Isle, the multiplier of the base influence of one town, which a land script gives. A town without it
/// has the multiplier 1.
struct TownInfluenceMultiplier
{
	float multiplier {1.0f};
};

} // namespace openblack::ecs::components
