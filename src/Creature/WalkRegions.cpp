/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WalkRegions.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>
#include <vector>

using namespace openblack;
using namespace openblack::walk_regions;

namespace
{
/// The 15 cells of the island that the game cuts out of the regions, east of the town of the Greeks. The cut keeps two
/// areas of the island apart.
constexpr std::array<glm::ivec2, 15> k_IsleCut {
    glm::ivec2(328, 260), glm::ivec2(327, 261), glm::ivec2(327, 263), glm::ivec2(327, 262), glm::ivec2(328, 261),
    glm::ivec2(329, 260), glm::ivec2(326, 263), glm::ivec2(326, 264), glm::ivec2(326, 265), glm::ivec2(326, 266),
    glm::ivec2(326, 267), glm::ivec2(331, 255), glm::ivec2(332, 255), glm::ivec2(333, 255), glm::ivec2(334, 255),
};
constexpr std::string_view k_IsleName = "Isle01.";
/// The name starts this many letters before the end of the path
constexpr size_t k_IsleNameFromEnd = 10;

/// Gives the number to the region of the start cell
void Fill(std::span<uint8_t> regions, int32_t size, glm::ivec2 start, uint8_t number)
{
	const auto at = [&regions, size](glm::ivec2 cell) -> uint8_t& {
		return regions[(static_cast<size_t>(cell.y) * static_cast<size_t>(size)) + static_cast<size_t>(cell.x)];
	};
	at(start) = number;
	std::vector<glm::ivec2> waiting {start};
	while (!waiting.empty())
	{
		const auto from = waiting.back();
		waiting.pop_back();
		// A cell joins when it looks at this cell. A cell looks at its side towards the first row or column only when it
		// is not in the second row or column. It looks at its other sides only when it is not in the last row or column.
		const std::array<std::pair<glm::ivec2, bool>, 4> joiners {{
		    {from + glm::ivec2(0, 1), from.y + 1 > 1},
		    {from + glm::ivec2(1, 0), from.x + 1 > 1},
		    {from - glm::ivec2(0, 1), from.y - 1 < size - 1},
		    {from - glm::ivec2(1, 0), from.x - 1 < size - 1},
		}};
		for (const auto& [cell, looks] : joiners)
		{
			if (!looks || cell.x < 0 || cell.y < 0 || cell.x >= size || cell.y >= size || at(cell) != k_Unnumbered)
			{
				continue;
			}
			at(cell) = number;
			waiting.push_back(cell);
		}
	}
}
} // namespace

std::span<const glm::ivec2> walk_regions::CutCellsOf(std::string_view landscapePath)
{
	if (landscapePath.size() < k_IsleNameFromEnd ||
	    landscapePath.substr(landscapePath.size() - k_IsleNameFromEnd, k_IsleName.size()) != k_IsleName)
	{
		return {};
	}
	return k_IsleCut;
}

void walk_regions::Number(std::span<uint8_t> regions, int32_t cellsPerSide)
{
	for (uint8_t number = 1; number <= k_MostRegions; ++number)
	{
		const auto first = std::ranges::find(regions, k_Unnumbered);
		if (first == regions.end())
		{
			return;
		}
		const auto index = static_cast<int32_t>(std::distance(regions.begin(), first));
		Fill(regions, cellsPerSide, {index % cellsPerSide, index / cellsPerSide}, number);
	}
}
