/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <optional>

#include <gtest/gtest.h>

#include "ECS/LandForests.h"

using namespace openblack::ecs::land_forests;

TEST(LandForests, AnyForestFurtherThanAFewCentimetresScoresTheSameAsALair)
{
	// Its distance in whole units over 1000, below -1 for anything past about 15 cm, sits in the sigmoid's 19th step
	EXPECT_NEAR(LairScore(1000), 0.114437282f, 1e-7f);
	EXPECT_NEAR(LairScore(6553600), 0.114437282f, 1e-7f);
	EXPECT_GT(LairScore(0), LairScore(1000));
}

TEST(LandForests, TheSecondForestMetIsTheLairWhenAllScoreAlike)
{
	const std::array<float, 4> alike {0.11f, 0.11f, 0.11f, 0.11f};
	EXPECT_EQ(LairForest(alike), 1u);
	const std::array<float, 1> one {0.11f};
	EXPECT_EQ(LairForest(one), 0u);
	EXPECT_FALSE(LairForest({}).has_value());
	// The first is taken without a score; a later one must beat the best score so far
	const std::array<float, 3> rising {0.9f, 0.2f, 0.5f};
	EXPECT_EQ(LairForest(rising), 2u);
}

TEST(LandForests, ATigerWithNoWaterNearStopsAtTheFirstForestThatReplacesAnother)
{
	// The second forest beats the score of 0 that the search starts with, so the search stops there
	const std::array<float, 3> rising {0.9f, 0.2f, 0.5f};
	EXPECT_EQ(LairForest(rising, true), 1u);
	// A forest that scores 0 replaces nothing, so the search continues to the next forest
	const std::array<float, 4> late {0.9f, 0.0f, 0.3f, 0.5f};
	EXPECT_EQ(LairForest(late, true), 2u);
	EXPECT_EQ(LairForest(late, false), 3u);
	const std::array<float, 1> one {0.11f};
	EXPECT_EQ(LairForest(one, true), 0u);
}

TEST(LandForests, TheNearestKeepsTheFirstOfEquals)
{
	const std::array<int32_t, 4> distances {30, 10, 10, 20};
	EXPECT_EQ(Nearest(distances), 1u);
	EXPECT_FALSE(Nearest({}).has_value());
}

TEST(LandForests, ATownTakesForestsStrictlyWithinReachThatHoldWood)
{
	EXPECT_TRUE(NearTown(49.0f, 50.0f, 10.0f));
	EXPECT_FALSE(NearTown(50.0f, 50.0f, 10.0f));
	EXPECT_FALSE(NearTown(10.0f, 50.0f, 0.0f));
}

TEST(LandForests, ANumberGivenMovesTheCountOnlyWhenBeyondIt)
{
	// Beyond the count: past the number
	EXPECT_EQ(CountAfter(3u, 7u), 8u);
	// Equal to the count: the count stays, so the next forest without a number shares it
	EXPECT_EQ(CountAfter(3u, 3u), 3u);
	// Below the count: the count stays
	EXPECT_EQ(CountAfter(3u, 1u), 3u);
}

TEST(LandForests, TheEdgeOfABigForestIsInWholeMapUnits)
{
	// Ten metres along the x axis is 65536 whole units from the centre
	const openblack::map_coords::MapCoords centre {.x = 1000000, .z = 2000000, .altitude = 0.0f};
	const openblack::map_coords::MapCoords place {.x = 6000000, .z = 2000000, .altitude = 0.0f};
	const auto edge = EdgeTowards(centre, 10.0f, place);
	EXPECT_EQ(edge.x, 1065536);
	EXPECT_EQ(edge.z, 2000000);
}

TEST(LandForests, ATownListsItsNearForestsOldestFirst)
{
	// The land's forests come newest first; the town puts each near one at the front of its list
	const std::array<TownMeasure, 4> forests {{
	    {.distance = 10.0f, .wood = 5.0f},
	    {.distance = 90.0f, .wood = 5.0f},
	    {.distance = 20.0f, .wood = 5.0f},
	    {.distance = 30.0f, .wood = 0.0f},
	}};
	const auto listed = TownList(forests, 50.0f);
	ASSERT_EQ(listed.size(), 2u);
	EXPECT_EQ(listed[0], 2u);
	EXPECT_EQ(listed[1], 0u);
	EXPECT_TRUE(TownList({}, 50.0f).empty());
}

TEST(LandForests, ASearchNearAPlaceFindsTheNearestForestThatFitsStrictlyWithinTheReach)
{
	// The nearest forest does not fit, two forests that fit are as near, and one is at the reach exactly
	const std::array<ReachMeasure, 5> forests {{
	    {.distance = 5.0f, .fits = false},
	    {.distance = 50.0f, .fits = true},
	    {.distance = 20.0f, .fits = true},
	    {.distance = 20.0f, .fits = true},
	    {.distance = 10.0f, .fits = false},
	}};
	EXPECT_EQ(NearestWithin(forests, 100.0f), std::optional<size_t>(2));
	// A forest at the reach is not within it
	EXPECT_EQ(NearestWithin(forests, 20.0f), std::nullopt);
	EXPECT_EQ(NearestWithin(forests, 20.5f), std::optional<size_t>(2));
	EXPECT_EQ(NearestWithin({}, 100.0f), std::nullopt);
}
