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

#include <span>
#include <string_view>

#include <glm/vec2.hpp>

/// In Creature Isle, the walk map of the creatures gives a region number to each separate area of the land. The deep
/// sea has no region. A tyke walks home only in the region of its home. Pure rules, tested on their own.
namespace openblack::walk_regions
{

/// The region of a cell of the deep sea, and of a cell that the land cuts out of the regions
constexpr uint8_t k_NoRegion = 0;
/// The value of a cell that can have a region but has no number. A cell keeps this value when the land has more areas
/// than the game numbers.
constexpr uint8_t k_Unnumbered = 31;
/// The game numbers 25 regions at most
constexpr uint8_t k_MostRegions = 25;

/// The cells, as x and z, that a land cuts out of the regions before the game numbers them. Only the island of Creature
/// Isle has such cells. The game finds the island by the name of its landscape file: the seven letters "Isle01." start
/// ten letters before the end of the path, in this letter case. Other paths give no cells.
[[nodiscard]] std::span<const glm::ivec2> CutCellsOf(std::string_view landscapePath);

/// Gives the region numbers to the cells, one value for each cell, by rows of z. Before the call, a cell is k_NoRegion
/// or k_Unnumbered. The game does these steps:
/// 1. Find the first unnumbered cell in the order of the rows. It starts the next region.
/// 2. Give the number to each unnumbered cell that touches the region at a side, again and again, until no cell
///    changes. A cell in the second row or column does not look at its side on the first row or column.
/// 3. Do the steps again for the next number, until no unnumbered cell is left or the region has number 25.
void Number(std::span<uint8_t> regions, int32_t cellsPerSide);

} // namespace openblack::walk_regions
