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

/// In Creature Isle, the distance from its home that a script gives to a creature
struct DistanceFromHome
{
	/// The distance, a whole number of metres
	float distance {0.0f};
};

} // namespace openblack::ecs::components
