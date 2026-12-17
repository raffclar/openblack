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

namespace openblack::ecs::components
{

/// In Creature Isle, a base that a land script makes with an angle. The base shows only as a print of its model on the
/// land, with the turn and the size of the thing. The base is not in the cells of the map.
struct BaseOnly
{
	/// The row of the base in the table of the movable objects
	uint32_t row {0};
};

} // namespace openblack::ecs::components
