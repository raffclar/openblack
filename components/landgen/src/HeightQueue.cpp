/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/HeightQueue.h"

#include <algorithm>
#include <vector>

void openblack::landgen::FillToSpill(Grid<float>& heights, std::span<const uint8_t> mask, float seaLevel)
{
	const int side = heights.side;
	RisingQueue open;
	std::vector<uint8_t> reached(heights.values.size(), 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = heights.Index(x, z);
			if (heights.values[index] <= seaLevel || x == 0 || z == 0 || x == side - 1 || z == side - 1)
			{
				reached[index] = 1;
				open.Push(heights.values[index], static_cast<uint32_t>(index));
			}
		}
	}
	while (!open.Empty())
	{
		const auto [level, index] = open.Pop();
		const int x = heights.XOf(index);
		const int z = heights.ZOf(index);
		for (const auto& neighbour : k_Neighbours)
		{
			if (!heights.Contains(x + neighbour.dx, z + neighbour.dz))
			{
				continue;
			}
			const auto other = heights.Index(x + neighbour.dx, z + neighbour.dz);
			if (reached[other] != 0)
			{
				continue;
			}
			reached[other] = 1;
			auto& height = heights.values[other];
			if (mask[other] != 0)
			{
				height = std::max(height, level);
			}
			open.Push(std::max(height, level), static_cast<uint32_t>(other));
		}
	}
}
