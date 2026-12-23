/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <array>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/GlowRings.h"
#include "3D/TrackRibbon.h"

using namespace openblack;

namespace
{
float FlatLand(glm::vec2 /*place*/)
{
	return 7.0f;
}
} // namespace

TEST(GlowRings, AtTheStartOfTheClockTheFirstRingIsOnThePoint)
{
	const auto rings = glow_rings::RingsAt({}, 0);
	ASSERT_EQ(rings.size(), 10u);
	EXPECT_FLOAT_EQ(rings[0].height, 0.0f);
	EXPECT_FLOAT_EQ(rings[0].halfSize, 10.0f);
	EXPECT_EQ(rings[0].alpha, 0);
	// The second ring is a tenth of the way up
	EXPECT_FLOAT_EQ(rings[1].height, 2.0f);
	EXPECT_NEAR(rings[1].halfSize, (0.25f * std::sin(0.7f) + 1.1f) * 10.0f, 1e-4f);
	EXPECT_EQ(rings[1].alpha, 102);
}

TEST(GlowRings, ARingShowsWhollyInTheSecondQuarterAndFadesInTheTopHalf)
{
	const auto rings = glow_rings::RingsAt({.riseHeight = 20.0f, .ringSize = 10.0f, .count = 4}, 0);
	ASSERT_EQ(rings.size(), 4u);
	EXPECT_EQ(rings[1].alpha, 255);
	EXPECT_EQ(rings[2].alpha, 255);
	EXPECT_EQ(rings[3].alpha, 127);
}

TEST(GlowRings, ARingStartsAgainAtTheTop)
{
	// Three quarters of a rise later, the second of the four rings is at the top
	const auto rings = glow_rings::RingsAt({.riseHeight = 8.0f, .ringSize = 1.0f, .count = 4}, 4096 / 4 * 3 + 512);
	ASSERT_EQ(rings.size(), 4u);
	EXPECT_FLOAT_EQ(rings[0].height, 7.0f);
	EXPECT_FLOAT_EQ(rings[1].height, 1.0f);
}

TEST(GlowRings, AGlowWithNoRingsShowsNothing)
{
	EXPECT_TRUE(glow_rings::RingsAt({.count = 0}, 100).empty());
	EXPECT_TRUE(glow_rings::RingsAt({.count = -3}, 100).empty());
}

TEST(GlowRings, TheScriptsColourIsSolidAndCutToWholeNumbers)
{
	EXPECT_EQ(glow_rings::ScriptColour(10.9f, 100.0f, 255.0f), 0xFF0A64FFu);
}

// The zebra trial sets the density of a herb glow to 5 and to 25: the glow then has that many rings
TEST(GlowRings, TheDensityOfAScriptIsTheCountOfRingsCutToAWholeNumber)
{
	EXPECT_EQ(glow_rings::ScriptCount(5.0f), 5);
	EXPECT_EQ(glow_rings::ScriptCount(25.9f), 25);
	EXPECT_EQ(glow_rings::ScriptCount(-2.5f), -2);
	EXPECT_EQ(glow_rings::ScriptDensity({.count = 25}), 25.0f);
	// The size of the rings stays as it was
	EXPECT_EQ(ecs::components::GlowRings {}.ringSize, 10.0f);
}

TEST(TrackRibbon, TheBandLeavesTheLongestGapOpenAndLiesOnTheLand)
{
	const std::array loop = {glm::vec3(0.0f, 50.0f, 0.0f), glm::vec3(10.0f, 50.0f, 0.0f), glm::vec3(10.0f, 50.0f, 90.0f),
	                         glm::vec3(0.0f, 50.0f, 90.0f), glm::vec3(0.0f, 50.0f, 45.0f)};
	const auto points = track_ribbon::Lay(loop, FlatLand);
	ASSERT_EQ(points.size(), 4u);
	EXPECT_EQ(points[0], glm::vec3(10.0f, 7.0f, 90.0f));
	EXPECT_EQ(points[1], glm::vec3(0.0f, 7.0f, 90.0f));
	EXPECT_EQ(points[2], glm::vec3(0.0f, 7.0f, 45.0f));
	EXPECT_EQ(points[3], glm::vec3(0.0f, 7.0f, 0.0f));
}

TEST(TrackRibbon, ATrackWithNoPointsHasNoBand)
{
	EXPECT_TRUE(track_ribbon::Lay({}, FlatLand).empty());
	EXPECT_TRUE(track_ribbon::StripsAt({}, 3.0f, 0).empty());
	const std::array one = {glm::vec3(1.0f)};
	EXPECT_TRUE(track_ribbon::Lay(one, FlatLand).empty());
	EXPECT_TRUE(track_ribbon::StripsAt(one, 3.0f, 0).empty());
}

TEST(TrackRibbon, TheEdgesAreLevelAtTheSidesAndTheBandIsOverTheLand)
{
	const std::array points = {glm::vec3(0.0f), glm::vec3(20.0f, 0.0f, 0.0f)};
	const auto strips = track_ribbon::StripsAt(points, 3.0f, 0);
	ASSERT_EQ(strips.size(), 1u);
	ASSERT_EQ(strips[0].size(), 4u);
	EXPECT_EQ(strips[0][0].position, glm::vec3(0.0f, 3.0f, 3.0f));
	EXPECT_EQ(strips[0][1].position, glm::vec3(0.0f, 3.0f, -3.0f));
	EXPECT_EQ(strips[0][2].position, glm::vec3(20.0f, 3.0f, 3.0f));
	EXPECT_FLOAT_EQ(strips[0][0].uv.x, 1.0f);
	EXPECT_FLOAT_EQ(strips[0][0].uv.y, 0.0f);
	EXPECT_FLOAT_EQ(strips[0][1].uv.y, 0.125f);
	EXPECT_FLOAT_EQ(strips[0][2].uv.x, 1.2f);
}

TEST(TrackRibbon, TheChevronsRunBackAlongThePictureWithTheClock)
{
	const std::array points = {glm::vec3(0.0f), glm::vec3(20.0f, 0.0f, 0.0f)};
	const auto strips = track_ribbon::StripsAt(points, 3.0f, 1024);
	ASSERT_EQ(strips.size(), 1u);
	EXPECT_NEAR(strips[0][0].uv.x, 0.8f, 1e-5f);
}

TEST(TrackRibbon, ALongWayHasMorePieces)
{
	const std::array points = {glm::vec3(0.0f), glm::vec3(100.0f, 0.0f, 0.0f)};
	const auto strips = track_ribbon::StripsAt(points, 3.0f, 0);
	ASSERT_EQ(strips.size(), 1u);
	// Three pieces from each point. The pieces of the last point are all at that point.
	ASSERT_EQ(strips[0].size(), 12u);
	EXPECT_NEAR(strips[0][2].position.x, 100.0f / 3.0f, 1e-3f);
	EXPECT_FLOAT_EQ(strips[0][10].position.x, 100.0f);
}

TEST(TrackRibbon, ALongTrackHasMoreThanOneStrip)
{
	std::vector<glm::vec3> points;
	points.reserve(128);
	for (int i = 0; i < 128; ++i)
	{
		points.emplace_back(static_cast<float>(i) * 10.0f, 0.0f, 0.0f);
	}
	const auto strips = track_ribbon::StripsAt(points, 3.0f, 0);
	ASSERT_EQ(strips.size(), 2u);
	EXPECT_EQ(strips[0].size(), 240u);
	// The second strip starts at the last point of the first strip
	EXPECT_EQ(strips[1][0].position, strips[0][238].position);
	EXPECT_FLOAT_EQ(strips[1][0].uv.x, 1.0f);
	EXPECT_FLOAT_EQ(strips[1].back().position.x, 1270.0f);
}
