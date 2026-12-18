/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <numbers>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Common/IntegerSteps.h"
#include "Creature/CreatureRoute.h"

using namespace openblack;
using namespace openblack::creature_route;

namespace
{
constexpr float k_Tolerance = 1e-3f;
constexpr float k_Pi = std::numbers::pi_v<float>;

/// Flat land 5 units up, without water
float Flat(int32_t /*x*/, int32_t /*z*/)
{
	return 5.0f;
}
std::optional<bool> Dry(int32_t /*x*/, int32_t /*z*/)
{
	return false;
}

/// Flat land with a steep ridge across x = 2000 to 2020, from z = 1790 to 2210
WalkableLand LandWithCliff()
{
	return WalkableLand::Build([](int32_t x, int32_t z) { return (x == 201 && z >= 180 && z <= 220) ? 40.0f : 5.0f; }, Dry);
}

WalkableLand FlatLand()
{
	return WalkableLand::Build(Flat, Dry);
}

} // namespace

TEST(CreatureRoute, SortsTheLand)
{
	const auto land = WalkableLand::Build(
	    [](int32_t x, int32_t /*z*/) {
		    // Deep sea west of x = 100 and east of x = 420, and a steep wall along x = 300 between two stretches of land
		    if (x < 100 || x >= 420)
		    {
			    return 0.0f;
		    }
		    return x == 301 ? 60.0f : 5.0f;
	    },
	    [](int32_t x, int32_t z) -> std::optional<bool> {
		    if (z == 0)
		    {
			    return std::nullopt;
		    }
		    return x >= 350 && x < 360;
	    });
	// The walk starts at the end of the last run in a row that a blocked cell ends: the stretch east of the wall, which
	// is the smaller stretch
	EXPECT_EQ(land.At(380, 50), Ground::Open);
	EXPECT_EQ(land.At(355, 50), Ground::Water);
	// No cell at all counts as water
	EXPECT_EQ(land.At(380, 0), Ground::Water);
	EXPECT_EQ(land.At(200, 50), Ground::CutOff);
	// Blocked cells at the side of the land stay blocked; the others are cut off
	EXPECT_EQ(land.At(301, 50), Ground::Blocked);
	EXPECT_EQ(land.At(420, 50), Ground::Blocked);
	EXPECT_EQ(land.At(300, 50), Ground::CutOff);
	EXPECT_EQ(land.At(50, 50), Ground::CutOff);
	EXPECT_EQ(land.At(-1, 50), Ground::Blocked);
	EXPECT_EQ(land.AtPoint({3805.0f, 505.0f}), Ground::Open);
}

TEST(CreatureRoute, NoWalkStartsFromABlockedCell)
{
	// Only the first column is deep sea, so no blocked cell ends a run and the walk would start at the blocked corner cell
	const auto land = WalkableLand::Build([](int32_t x, int32_t /*z*/) { return x <= 1 ? 0.0f : 5.0f; }, Dry);
	EXPECT_EQ(land.At(0, 50), Ground::Blocked);
	EXPECT_EQ(land.At(200, 50), Ground::CutOff);
}

TEST(CreatureRoute, CreaturesStandClearOfBlockedCells)
{
	const auto land = LandWithCliff();
	EXPECT_TRUE(land.IsValid({1000.0f, 1000.0f}, k_Clearance));
	// The ridge's cells are 200 and 201, either side of its high corners; standing in them is not allowed
	EXPECT_FALSE(land.IsValid({2005.0f, 2000.0f}, k_Clearance));
	// Within 7.05 of a blocked cell's centre is not allowed either
	EXPECT_FALSE(land.IsValid({1999.0f, 2005.0f}, k_Clearance));
	EXPECT_TRUE(land.IsValid({1990.0f, 2005.0f}, k_Clearance));
	const auto nearest = land.NearestStandable({2005.0f, 2005.0f});
	ASSERT_TRUE(nearest.has_value());
	EXPECT_TRUE(land.IsValid(*nearest, k_DestinationClearance));
	EXPECT_LT(glm::distance(*nearest, glm::vec2(2005.0f, 2005.0f)), 20.0f);
}

TEST(CreatureRoute, FollowsTheRoute)
{
	Route route {.legs = {{.from = {0, 0}, .to = {0, 10}}, {.from = {0, 10}, .to = {10, 10}}}, .segment = 0, .travelled = 0.0f};
	EXPECT_NEAR(route.RemainingTotal(), 20.0f, k_Tolerance);
	EXPECT_NEAR(std::abs(route.TurnAtEnd()), k_Pi / 2.0f, k_Tolerance);
	auto advanced = Advance(route, 4.0f);
	EXPECT_FALSE(advanced.segmentChanged);
	EXPECT_NEAR(advanced.position.y, 4.0f, k_Tolerance);
	// Heading along +z
	EXPECT_NEAR(std::abs(advanced.heading.Radians()), k_Pi, k_Tolerance);
	advanced = Advance(route, 8.0f);
	EXPECT_TRUE(advanced.segmentChanged);
	EXPECT_NEAR(advanced.position.x, 2.0f, k_Tolerance);
	EXPECT_TRUE(route.OnLastSegment());
	advanced = Advance(route, 100.0f);
	EXPECT_TRUE(advanced.finished);
	EXPECT_EQ(advanced.position, glm::vec2(10, 10));
}

TEST(CreatureRoute, FollowsAnArcRoundItsCircle)
{
	// A quarter of the way round a circle of 10 about the middle, anticlockwise from +x to +y
	const Leg arc {.from = {10, 0},
	               .to = {0, 10},
	               .arc = true,
	               .round = Circle {.centre = {0, 0}, .radius = 10.0f},
	               .roundWay = Way::Anticlockwise};
	EXPECT_NEAR(LengthOf(arc), 5.0f * k_Pi, k_Tolerance);
	const auto halfway = PointAlong(arc, 2.5f * k_Pi);
	EXPECT_NEAR(glm::length(halfway), 10.0f, k_Tolerance);
	EXPECT_NEAR(halfway.x, halfway.y, k_Tolerance);
	// Clockwise, the same points are three quarters of the way round
	auto clockwise = arc;
	clockwise.roundWay = Way::Clockwise;
	EXPECT_NEAR(LengthOf(clockwise), 15.0f * k_Pi, k_Tolerance);
	// Leaving the arc along a tangent doesn't turn
	const Route route {.legs = {arc, {.from = {0, 10}, .to = {-20, 10}}}, .segment = 0, .travelled = 0.0f};
	EXPECT_NEAR(route.TurnAtEnd(), 0.0f, k_Tolerance);
	const auto points = route.Points(k_Pi / 18.0f);
	ASSERT_GE(points.size(), 10u);
	for (size_t i = 0; i + 1 < points.size(); ++i)
	{
		EXPECT_GE(glm::length(points[i]), 10.0f - k_Tolerance);
	}
}

TEST(CreatureRoute, ACatchStepIsCheckedAgainstTheBlockOfItsHeight)
{
	EXPECT_EQ(StepBlock({100.0f, 30.0f, 3000.0f}), glm::ivec2(1, 0));
	EXPECT_EQ(StepBlock({100.0f, 85.0f, 3000.0f}), glm::ivec2(1, 1));
	EXPECT_EQ(StepBlock({100.0f, -30.0f, 3000.0f}), glm::ivec2(1, 0));
}

TEST(CreatureRoute, AStepBlocksCellsReadARowOn)
{
	// Deep sea along the first three rows of cells, and in the last column, where the walk over the land starts
	const auto land = WalkableLand::Build([](int32_t x, int32_t z) { return z <= 3 || x >= 511 ? 0.0f : 5.0f; }, Dry);
	ASSERT_EQ(land.At(3, 2), Ground::Blocked);
	ASSERT_EQ(land.At(3, 3), Ground::Open);
	const glm::vec2 far {3000.0f, 3000.0f};
	const auto circles = StepBlockCircles(land, {0, 0}, far);
	// Each circle's cell is judged by the one a row further on, so the last blocked row has none of its own
	EXPECT_TRUE(InsideAny({35.0f, 20.0f}, circles));
	EXPECT_FALSE(InsideAny({35.0f, 25.0f}, circles));
	EXPECT_FALSE(InsideAny({35.0f, 40.0f}, circles));
	// The circles give way to where the creature stands
	const auto nearby = StepBlockCircles(land, {0, 0}, {35.0f, 18.0f});
	EXPECT_FALSE(InsideAny({35.0f, 20.0f}, nearby));
	EXPECT_TRUE(InsideAny({35.0f, 15.5f}, nearby));
}

TEST(CreatureRoute, AStepIgnoresCellsReachingOffTheLand)
{
	// Deep sea in the last column of cells only
	const auto land = WalkableLand::Build([](int32_t x, int32_t /*z*/) { return x >= k_CellsPerSide - 1 ? 0.0f : 5.0f; }, Dry);
	ASSERT_EQ(land.At(k_CellsPerSide - 1, 20), Ground::Blocked);
	EXPECT_TRUE(StepBlockCircles(land, {63, 1}, {0.0f, 0.0f}).empty());
}

TEST(CreatureRoute, AStepKeepsOutOfTheThingsInTheBlock)
{
	const auto land = WalkableLand::Build([](int32_t /*x*/, int32_t /*z*/) { return 5.0f; }, Dry);
	// A thing that the creature walks round stands in one cell of the block, and another stands outside the block
	const ThingCircles things = [](glm::ivec2 cell) {
		if (cell == glm::ivec2(2, 3))
		{
			return std::vector<Circle> {{.centre = {25.0f, 35.0f}, .radius = 6.0f}};
		}
		if (cell == glm::ivec2(9, 3))
		{
			return std::vector<Circle> {{.centre = {95.0f, 35.0f}, .radius = 6.0f}};
		}
		return std::vector<Circle> {};
	};
	const auto circles = StepBlockCircles(land, {0, 0}, {3000.0f, 3000.0f}, things);
	EXPECT_TRUE(InsideAny({27.0f, 35.0f}, circles));
	EXPECT_FALSE(InsideAny({95.0f, 35.0f}, circles));
	// A thing's circle gives way to where the creature stands, as the land's do
	const auto nearby = StepBlockCircles(land, {0, 0}, {28.0f, 35.0f}, things);
	EXPECT_FALSE(InsideAny({28.5f, 35.0f}, nearby));
	EXPECT_TRUE(InsideAny({23.0f, 35.0f}, nearby));
}

TEST(CreatureRoute, EachCornerOfTheLandIsReadOneTime)
{
	constexpr int32_t k_Corners = k_CellsPerSide + 1;
	std::vector<int> reads(static_cast<size_t>(k_Corners * k_Corners), 0);
	const auto land = WalkableLand::Build(
	    [&reads](int32_t x, int32_t z) {
		    ++reads.at(ToIndex((z * k_Corners) + x));
		    return 5.0f;
	    },
	    Dry);
	EXPECT_TRUE(std::ranges::all_of(reads, [](int count) { return count == 1; }));
	EXPECT_EQ(land.At(k_CellsPerSide - 1, k_CellsPerSide - 1), Ground::Open);
}

namespace
{
/// Two islands 5 units up in deep sea: one west of the middle, and one east of it on the later rows
float TwoIslands(int32_t x, int32_t z)
{
	const bool west = x >= 100 && x <= 110 && z >= 100 && z <= 110;
	const bool east = x >= 300 && x <= 310 && z >= 300 && z <= 310;
	return west || east ? 5.0f : 0.0f;
}
} // namespace

TEST(CreatureRoute, TheBaseGameCutsOffTheIslandThatTheWalkDoesNotGetTo)
{
	const auto land = WalkableLand::Build(TwoIslands, Dry);
	// The walk starts on the island of the later rows
	EXPECT_EQ(land.At(305, 305), Ground::Open);
	EXPECT_EQ(land.At(105, 105), Ground::CutOff);
	// The base game has no regions
	EXPECT_EQ(land.RegionAt(305, 305), 0);
	EXPECT_EQ(land.RegionAt(105, 105), 0);
}

TEST(CreatureRoute, CreatureIsleKeepsEachIslandOpenInItsOwnRegion)
{
	const auto rules = WalkMapRulesOf(edition::Edition::CreatureIsle);
	const auto land = WalkableLand::Build(TwoIslands, Dry, rules);
	EXPECT_EQ(land.At(305, 305), Ground::Open);
	EXPECT_EQ(land.At(105, 105), Ground::Open);
	// The deep sea round the islands stays blocked next to the islands, at a side or at a corner
	EXPECT_EQ(land.At(98, 105), Ground::Blocked);
	EXPECT_EQ(land.At(98, 98), Ground::Blocked);
	EXPECT_EQ(land.At(50, 50), Ground::CutOff);
	// The cells with a corner on an island have the region of the island. The first island in the order of the rows is
	// region 1.
	EXPECT_EQ(land.RegionAt(105, 105), 1);
	EXPECT_EQ(land.RegionAt(99, 99), 1);
	EXPECT_EQ(land.RegionAt(305, 305), 2);
	EXPECT_EQ(land.RegionAt(50, 50), 0);
	EXPECT_EQ(land.RegionAt(-1, 0), 0);
}

TEST(CreatureRoute, TheCutCellsHaveNoRegionAndCanSplitAnIsland)
{
	// A cut across the west island, along the row z = 105
	std::vector<glm::ivec2> cut;
	for (int32_t x = 99; x <= 110; ++x)
	{
		cut.emplace_back(x, 105);
	}
	const auto land = WalkableLand::Build(TwoIslands, Dry, WalkMapRulesOf(edition::Edition::CreatureIsle), cut);
	EXPECT_EQ(land.RegionAt(105, 105), 0);
	// The cut cells stay open
	EXPECT_EQ(land.At(105, 105), Ground::Open);
	EXPECT_EQ(land.RegionAt(105, 101), 1);
	EXPECT_EQ(land.RegionAt(105, 108), 2);
	EXPECT_EQ(land.RegionAt(305, 305), 3);
}

TEST(CreatureRoute, TheBaseRulesAreTheRulesOfTheBaseGame)
{
	EXPECT_EQ(WalkMapRulesOf(edition::Edition::Base), WalkMapRules {});
	EXPECT_FALSE(WalkMapRulesOf(edition::Edition::Base).regions);
	EXPECT_TRUE(WalkMapRulesOf(edition::Edition::CreatureIsle).regions);
}
