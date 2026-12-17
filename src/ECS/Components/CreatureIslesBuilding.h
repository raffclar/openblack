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

/// In Creature Isle, a building of the table of the island's buildings, such as the Creature Dojo or the Creature
/// Stadium. The building is a fixed thing with the model of its row.
struct CreatureIslesBuilding
{
	/// The row of the building in the table of the island's buildings
	uint32_t row {0};
};

} // namespace openblack::ecs::components
