/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <bit>
#include <vector>

#include <3D/MapCoords.h>
#include <gtest/gtest.h>

namespace map_coords = openblack::map_coords;
using map_coords::JustMapXZ;
using map_coords::MapCoords;

TEST(MapCoords, MetresBecomeFixedWithAFloatProduct)
{
	EXPECT_EQ(map_coords::ToFixed(5.0f), 0x8000);
	EXPECT_EQ(map_coords::ToFixed(-5.0f), -0x8000);
	EXPECT_EQ(map_coords::ToFixed(123.456f), 809081);
	// The product rounds to a float before it is truncated, as with the game's FPU at 24 bits; in double it is 17173883
	EXPECT_EQ(map_coords::ToFixed(2620.5266f), 17173884);
}

TEST(MapCoords, ARoundTripCanLoseAUnit)
{
	EXPECT_EQ(map_coords::ToMetres(0x10000), 10.0f);
	EXPECT_EQ(map_coords::ToFixed(map_coords::ToMetres(8090858)), 8090857);
}

TEST(MapCoords, CellsAreTheHighWords)
{
	const MapCoords coords {0x00050000 + 0x1234, 0x01FF0000, 0.0f};
	EXPECT_EQ(map_coords::Cell(coords), glm::ivec2(5, 511));
	EXPECT_EQ(map_coords::CellIndex(coords), 5 * 512 + 511);
	EXPECT_EQ(map_coords::CellIndex(coords, 256), -1);
	// a negative position is cell 0xFFFF, off the map
	EXPECT_FALSE(map_coords::InBounds(MapCoords {-1, 0, 0.0f}));
	EXPECT_EQ(map_coords::SignedCellOf(-1), -1);
}

TEST(MapCoords, AddingCellsKeepsTheFraction)
{
	MapCoords coords {0x00050123, 0x00000456, 0.0f};
	map_coords::AddCells(coords, {-1, 2});
	EXPECT_EQ(coords.x, 0x00040123);
	EXPECT_EQ(coords.z, 0x00020456);
}

TEST(MapCoords, TheSpiralGrowsASquare)
{
	map_coords::Spiral spiral;
	std::vector<JustMapXZ> steps;
	steps.reserve(9);
	for (int i = 0; i < 9; ++i)
	{
		steps.push_back(spiral.Next());
	}
	const std::vector<JustMapXZ> expected {{-1, 0}, {0, -1}, {1, 0}, {1, 0}, {0, 1}, {0, 1}, {-1, 0}, {-1, 0}, {-1, 0}};
	EXPECT_EQ(steps, expected);
}

TEST(MapCoords, SpiralSizes)
{
	EXPECT_EQ(map_coords::CellSpiralSize(0.0f), 1);
	EXPECT_EQ(map_coords::CellSpiralSize(15.0f), 9);
	EXPECT_EQ(map_coords::IncrementSpiralSize(10.0f, 5.0f), 25);
}

TEST(MapCoords, AHeldThingHasTheHeightOfTheHandAboveTheGround)
{
	MapCoords asked {};
	const auto place = map_coords::HeldPlace({12.5f, 30.0f, 7.25f}, [&asked](const MapCoords& coords) {
		asked = coords;
		return 4.0f;
	});
	EXPECT_EQ(place.x, map_coords::ToFixed(12.5f));
	EXPECT_EQ(place.z, map_coords::ToFixed(7.25f));
	EXPECT_EQ(place.altitude, 26.0f);
	// The ground comes from the same map position
	EXPECT_EQ(asked.x, place.x);
	EXPECT_EQ(asked.z, place.z);
}

TEST(MapCoords, AHeldThingAtTheGroundHasAPositiveZeroHeight)
{
	const auto place = map_coords::HeldPlace({1.0f, -0.0f, 1.0f}, [](const MapCoords&) { return 0.0f; });
	EXPECT_EQ(std::bit_cast<uint32_t>(place.altitude), 0u);
}

// The game reads the land under a hand at x times 65536 times 0.1, truncated. The product of 65536 and the float 0.1 is
// the float 6553.6 with no rounding, thus the result is ToFixed of x for every x on the map.
TEST(MapCoords, TheLandUnderTheHandIsReadAtTheMapPositionOfToFixed)
{
	const auto gameRead = [](float x) { return map_coords::FtoL((x * 65536.0f) * 0.1f); };
	const auto limit = std::bit_cast<uint32_t>(5120.0f);
	for (uint32_t bits = 0; bits <= limit; bits += 997)
	{
		const auto x = std::bit_cast<float>(bits);
		ASSERT_EQ(gameRead(x), map_coords::ToFixed(x)) << x;
		ASSERT_EQ(gameRead(-x), map_coords::ToFixed(-x)) << x;
	}
	EXPECT_EQ(gameRead(2620.5266f), map_coords::ToFixed(2620.5266f));
}

TEST(MapCoords, APointOffTheMapComesToTheCellAtTheEdge)
{
	constexpr int32_t k_LastCell = 511 << 16;
	const auto held = map_coords::HeldOnMap({.x = (600 << 16) | 0x1234, .z = -0x10000 | 0x42, .altitude = 2.0f});
	EXPECT_EQ(held.x, k_LastCell | 0x1234);
	EXPECT_EQ(held.z, 0x42);
	EXPECT_EQ(held.altitude, 2.0f);
	const map_coords::MapCoords inside {.x = (300 << 16) | 7, .z = 9, .altitude = 0.0f};
	EXPECT_EQ(map_coords::HeldOnMap(inside), inside);
}

// The start of a network game or of a skirmish sends only the cell of a creature home. The creature then comes in the
// middle of the cell, on the ground.
TEST(MapCoords, TheMiddleOfTheCellOfAPlace)
{
	const auto middle =
	    map_coords::MiddleOfCell({.x = map_coords::ToFixed(2008.7f), .z = map_coords::ToFixed(2358.2f), .altitude = 3.0f});
	EXPECT_EQ(map_coords::ToMetres(middle.x), 2005.0f);
	EXPECT_EQ(map_coords::ToMetres(middle.z), 2355.0f);
	EXPECT_EQ(middle.altitude, 0.0f);
	// A place in the middle of its cell stays there
	const auto again = map_coords::MiddleOfCell(middle);
	EXPECT_EQ(again.x, middle.x);
	EXPECT_EQ(again.z, middle.z);
}
