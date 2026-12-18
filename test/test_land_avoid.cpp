/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <vector>

#include <gtest/gtest.h>

#include "3D/LandAvoid.h"
#include "Common/IntegerSteps.h"

using namespace openblack;
using namespace openblack::land_avoid;

namespace
{
constexpr int32_t k_Side = 8;
} // namespace

TEST(LandAvoid, AnIslandIsReachedAndTheSeaAroundItAvoided)
{
	// An island of corners 2..5 at altitude 10 in a sea of altitude 0
	const auto altitude = [](glm::ivec2 corner) -> uint8_t {
		return corner.x >= 2 && corner.x <= 5 && corner.y >= 2 && corner.y <= 5 ? 10 : 0;
	};
	const auto map = Build(k_Side, altitude, [](glm::ivec2) { return false; });
	// Cells with any corner on the island are walkable (a rise of 6.7 is not too steep) and reached
	EXPECT_EQ(map.At({1, 1}), k_Land);
	EXPECT_EQ(map.At({3, 3}), k_Land);
	EXPECT_EQ(map.At({5, 5}), k_Land);
	// Cells with all four corners at sea level next to it are avoided, those further away out of reach
	EXPECT_EQ(map.At({0, 3}), k_Avoid);
	EXPECT_EQ(map.At({6, 3}), k_Avoid);
	EXPECT_EQ(map.At({7, 7}), k_Unreachable);
	EXPECT_EQ(map.At({0, 0}), k_Unreachable);
	// Off the map is out of reach
	EXPECT_EQ(map.At({-1, 0}), k_Unreachable);
	EXPECT_EQ(map.At({0, k_Side}), k_Unreachable);
}

TEST(LandAvoid, SteepCellsBlock)
{
	// Flat land at 20 with a cliff: corners from x = 4 on are at 40, a rise of 13.4 across cell 3. Off the map the
	// corners are at 0, so the last column and row are too steep as well.
	const auto altitude = [](glm::ivec2 corner) -> uint8_t { return corner.x >= 4 ? 40 : 20; };
	const auto map = Build(k_Side, altitude, [](glm::ivec2) { return false; });
	EXPECT_EQ(map.At({3, 0}), k_Avoid);
	EXPECT_EQ(map.At({3, 5}), k_Avoid);
	// The walk starts from the end of the last run a blocked cell ends: the east side, before the last column, in the
	// last row that has land
	EXPECT_EQ(map.Seed(), glm::ivec2(k_Side - 2, k_Side - 2));
	EXPECT_EQ(map.At({5, 4}), k_Land);
	EXPECT_EQ(map.At({4, 0}), k_Land);
	EXPECT_EQ(map.At({k_Side - 1, 3}), k_Avoid);
	// The west side is flat but not reached from the east
	EXPECT_EQ(map.At({0, 0}), k_Unreachable);
	EXPECT_EQ(map.At({2, 4}), k_Unreachable);
}

TEST(LandAvoid, ReachedWaterIsWater)
{
	const auto altitude = [](glm::ivec2) -> uint8_t { return 20; };
	const auto water = [](glm::ivec2 cell) { return cell.x == 1 && cell.y == 1; };
	const auto map = Build(k_Side, altitude, water);
	EXPECT_EQ(map.Seed(), glm::ivec2(k_Side - 2, k_Side - 2));
	EXPECT_EQ(map.At({1, 1}), k_Water);
	EXPECT_EQ(map.At({2, 1}), k_Land);
}

TEST(LandAvoid, EachCornerOfTheMapIsReadOneTime)
{
	// The corners off the map have no altitude, so the map reads only the corners of its own cells
	std::vector<int> reads(static_cast<size_t>(k_Side * k_Side), 0);
	const auto altitude = [&reads](glm::ivec2 corner) -> uint8_t {
		EXPECT_TRUE(corner.x >= 0 && corner.y >= 0 && corner.x < k_Side && corner.y < k_Side);
		++reads.at(ToIndex((corner.y * k_Side) + corner.x));
		return 10;
	};
	const auto map = Build(k_Side, altitude, [](glm::ivec2) { return false; });
	EXPECT_TRUE(std::ranges::all_of(reads, [](int count) { return count == 1; }));
	// The last row and column of cells have corners off the map at altitude 0: a rise of 6.7 is not too steep
	EXPECT_EQ(map.At({k_Side - 1, k_Side - 1}), k_Land);
}

TEST(LandAvoid, CreatureIsleKeepsTheLandOutOfReachAsLand)
{
	constexpr int32_t k_Large = 16;
	// Two islands: corners 3..5 and corners 9..12, on the rows from 9. The walk starts on the second island.
	const auto altitude = [](glm::ivec2 corner) -> uint16_t {
		const bool first = corner.x >= 3 && corner.x <= 5 && corner.y >= 3 && corner.y <= 5;
		const bool second = corner.x >= 9 && corner.x <= 12 && corner.y >= 9 && corner.y <= 12;
		return first || second ? 10 : 0;
	};
	const auto dry = [](glm::ivec2) { return false; };
	const auto base = Build(k_Large, altitude, dry);
	EXPECT_EQ(base.At({10, 10}), k_Land);
	EXPECT_EQ(base.At({3, 3}), k_Unreachable);
	EXPECT_EQ(base.At({0, 3}), k_Unreachable);
	// A cell of sea that touches the reached land only at a corner is out of reach
	EXPECT_EQ(base.At({7, 7}), k_Unreachable);

	const auto isle = Build(k_Large, altitude, dry, {.openAllWalkable = true});
	EXPECT_EQ(isle.At({10, 10}), k_Land);
	EXPECT_EQ(isle.At({3, 3}), k_Land);
	// The sea next to any land, also at a corner, is to be avoided. The edge of the map does not change.
	EXPECT_EQ(isle.At({0, 3}), k_Unreachable);
	EXPECT_EQ(isle.At({1, 3}), k_Avoid);
	EXPECT_EQ(isle.At({0, 0}), k_Unreachable);
	EXPECT_EQ(isle.At({7, 7}), k_Avoid);
	EXPECT_EQ(isle.At({14, 14}), k_Unreachable);
}
