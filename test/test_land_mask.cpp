/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <filesystem>
#include <vector>

#include <gtest/gtest.h>

#include "3D/LandData.h"
#include "3D/LandMask.h"

using namespace openblack;

namespace
{
constexpr size_t k_Bytes = land_mask::k_CellsPerSide * land_mask::k_CellsPerSide;

size_t PlaceOf(size_t x, size_t z)
{
	return (x * land_mask::k_CellsPerSide) + z;
}

/// A land of one block, at block 2 along x and block 5 along z
LandData OneBlock()
{
	LandData land;
	land.blocks.resize(1);
	land.blockIndexLookup.at((2 * LandData::k_BlocksPerSide) + 5) = 1;
	return land;
}
} // namespace

TEST(LandMask, OnlyAFileWithOneByteForEachCellIsAMask)
{
	EXPECT_TRUE(land_mask::Parse(std::vector<uint8_t>(k_Bytes)).has_value());
	EXPECT_FALSE(land_mask::Parse(std::vector<uint8_t>(k_Bytes - 1)).has_value());
	EXPECT_FALSE(land_mask::Parse(std::vector<uint8_t>(k_Bytes + 1)).has_value());
	EXPECT_FALSE(land_mask::Parse({}).has_value());
}

TEST(LandMask, OnlyCreatureIsleHasAMaskBesideTheLandscapeFile)
{
	const std::filesystem::path land = "Data/Landscape/CreatureIsles/Isle01.lnd";
	EXPECT_FALSE(land_mask::FileOf(edition::Edition::Base, land).has_value());
	EXPECT_EQ(land_mask::FileOf(edition::Edition::CreatureIsle, land),
	          std::filesystem::path("Data/Landscape/CreatureIsles/Isle01.raw"));
	// With no file, there is no mask
	EXPECT_EQ(land_mask::Load(std::nullopt), nullptr);
}

TEST(LandMask, AByteOfMoreThanSeventyKeepsBuildingsOffItsCell)
{
	std::vector<uint8_t> bytes(k_Bytes);
	// Cell (3, 7) of the block, one step of the free bytes, and a cell where the land has no block
	bytes.at(PlaceOf(32 + 3, 80 + 7)) = 71;
	bytes.at(PlaceOf(32 + 3, 80 + 8)) = 70;
	bytes.at(PlaceOf(0, 0)) = 255;
	// This cell has the mark already
	bytes.at(PlaceOf(32 + 15, 80 + 15)) = 255;
	auto land = OneBlock();
	auto& cells = land.blocks.at(0).cells;
	cells.at((15 * 17) + 15).flags = lnd::LNDCell::k_NoBuildingFlag;
	cells.at((3 * 17) + 7).flags = 0x06;

	EXPECT_EQ(land_mask::Apply(*land_mask::Parse(bytes), land), 1u);
	// The other bits of the cell stay
	EXPECT_EQ(cells.at((3 * 17) + 7).flags, 0x06 | lnd::LNDCell::k_NoBuildingFlag);
	EXPECT_EQ(cells.at((3 * 17) + 8).flags, 0);
	EXPECT_EQ(cells.at((15 * 17) + 15).flags, lnd::LNDCell::k_NoBuildingFlag);
	EXPECT_EQ(cells.at((7 * 17) + 3).flags, 0);
}
