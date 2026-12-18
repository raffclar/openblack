/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/WalkRegions.h"

using namespace openblack;
using namespace openblack::walk_regions;

namespace
{
constexpr int32_t k_Side = 8;

/// A map with the cells of the text: "#" can have a region, "." is deep sea. One line for each row.
std::vector<uint8_t> MapOf(const std::vector<std::string_view>& rows)
{
	std::vector<uint8_t> cells;
	for (const auto row : rows)
	{
		for (const auto cell : row)
		{
			cells.push_back(cell == '#' ? k_Unnumbered : k_NoRegion);
		}
	}
	return cells;
}

uint8_t At(const std::vector<uint8_t>& cells, int32_t x, int32_t z)
{
	return cells.at((static_cast<size_t>(z) * static_cast<size_t>(k_Side)) + static_cast<size_t>(x));
}
} // namespace

TEST(WalkRegions, NumbersTheAreasInTheOrderOfTheRows)
{
	auto cells = MapOf({
	    "........",
	    ".##.....",
	    ".##..##.",
	    ".....##.",
	    "........",
	    ".#......",
	    "........",
	    "........",
	});
	Number(cells, k_Side);
	EXPECT_EQ(At(cells, 1, 1), 1);
	EXPECT_EQ(At(cells, 2, 2), 1);
	EXPECT_EQ(At(cells, 5, 2), 2);
	EXPECT_EQ(At(cells, 6, 3), 2);
	EXPECT_EQ(At(cells, 1, 5), 3);
	EXPECT_EQ(At(cells, 0, 0), k_NoRegion);
	EXPECT_EQ(At(cells, 3, 2), k_NoRegion);
}

TEST(WalkRegions, CellsThatTouchOnlyAtACornerAreSeparate)
{
	auto cells = MapOf({
	    "........",
	    ".#......",
	    "..#.....",
	    "........",
	    "........",
	    "........",
	    "........",
	    "........",
	});
	Number(cells, k_Side);
	EXPECT_EQ(At(cells, 1, 1), 1);
	EXPECT_EQ(At(cells, 2, 2), 2);
}

TEST(WalkRegions, ACellInTheSecondRowOrColumnDoesNotLookAtTheFirst)
{
	// A cell in the second row does not look up, and a cell in the second column does not look left. Thus the four
	// cells in the corner of the map are four regions.
	auto cells = MapOf({
	    "##......",
	    "##......",
	    "........",
	    "........",
	    "........",
	    "........",
	    "........",
	    "........",
	});
	Number(cells, k_Side);
	EXPECT_EQ(At(cells, 0, 0), 1);
	EXPECT_EQ(At(cells, 1, 0), 2);
	EXPECT_EQ(At(cells, 0, 1), 3);
	EXPECT_EQ(At(cells, 1, 1), 4);
}

TEST(WalkRegions, AwayFromTheFirstRowsTheCellsJoin)
{
	auto cells = MapOf({
	    "........",
	    "........",
	    "..##....",
	    "..##....",
	    "........",
	    "........",
	    "........",
	    "........",
	});
	Number(cells, k_Side);
	EXPECT_EQ(At(cells, 2, 2), 1);
	EXPECT_EQ(At(cells, 3, 2), 1);
	EXPECT_EQ(At(cells, 2, 3), 1);
	EXPECT_EQ(At(cells, 3, 3), 1);
}

TEST(WalkRegions, TheGameNumbersTwentyFiveRegionsAtMost)
{
	constexpr int32_t k_Large = 16;
	// 32 separate cells, one at each second cell of the even rows
	std::vector<uint8_t> cells(static_cast<size_t>(k_Large * k_Large), k_NoRegion);
	for (int32_t z = 0; z < k_Large; z += 2)
	{
		for (int32_t x = 1; x < k_Large; x += 4)
		{
			cells.at((static_cast<size_t>(z) * static_cast<size_t>(k_Large)) + static_cast<size_t>(x)) = k_Unnumbered;
		}
	}
	Number(cells, k_Large);
	EXPECT_EQ(cells.at(1), 1);
	EXPECT_EQ(std::ranges::count(cells, k_Unnumbered), 32 - k_MostRegions);
	EXPECT_EQ(std::ranges::max(cells), k_Unnumbered);
	EXPECT_EQ(std::ranges::count(cells, k_MostRegions), 1);
}

TEST(WalkRegions, OnlyTheIslandOfCreatureIsleHasCutCells)
{
	EXPECT_EQ(CutCellsOf(R"(.\Data\Landscape\CreatureIsles\Isle01.lnd)").size(), 15U);
	EXPECT_EQ(CutCellsOf("Data/Landscape/CreatureIsles/Isle01.lnd").size(), 15U);
	EXPECT_EQ(CutCellsOf("Isle01.lnd").size(), 15U);
	// The game compares the letter case
	EXPECT_TRUE(CutCellsOf("Data/Landscape/CreatureIsles/isle01.lnd").empty());
	EXPECT_TRUE(CutCellsOf("Data/Landscape/Land1.lnd").empty());
	EXPECT_TRUE(CutCellsOf("Isle01.lnd2").empty());
	EXPECT_TRUE(CutCellsOf("").empty());
	EXPECT_EQ(CutCellsOf("Isle01.lnd").front(), glm::ivec2(328, 260));
}
