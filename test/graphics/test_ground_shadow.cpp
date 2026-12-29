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
#include <array>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Graphics/GroundShadow.h"

using namespace openblack::graphics;

namespace
{
/// A villager's cast: from the fixed far sun, flattened onto its feet, laid on the ground beneath it
GroundShadow::Cast VillagerCast(float feet, float ground)
{
	return {.light = GroundShadow::k_Sun, .level = feet, .ground = ground};
}

GroundShadow::Point Rigid(const glm::vec3& position)
{
	return {.position = position, .keptAboveLevel = true};
}

glm::vec2 Receive(const glm::vec4& receiver, const glm::vec3& point)
{
	return {(point.x * receiver.x) + receiver.y, (point.z * receiver.z) + receiver.w};
}
} // namespace

TEST(GroundShadow, FadesBetween50And80Radii)
{
	EXPECT_EQ(GroundShadow::Alpha(10.0f, 1.0f), 255);
	EXPECT_EQ(GroundShadow::Alpha(49.9f, 1.0f), 255);
	EXPECT_EQ(GroundShadow::Alpha(65.0f, 1.0f), 127);
	EXPECT_EQ(GroundShadow::Alpha(80.0f, 1.0f), 0);
	EXPECT_EQ(GroundShadow::Alpha(81.0f, 1.0f), 0);
	EXPECT_EQ(GroundShadow::Alpha(10.0f, 0.0f), 0);
	// In radii of the body
	EXPECT_EQ(GroundShadow::Alpha(650.0f, 10.0f), 127);
}

// With the "maximum detail" option, a creature's or the hand's shadow does not fade with the distance
TEST(GroundShadow, MaximumDetailKeepsTheCreaturesShadowAtAllDistances)
{
	EXPECT_EQ(GroundShadow::CreatureFade(65.0f, 1.0f, false), GroundShadow::Fade(65.0f, 1.0f));
	EXPECT_EQ(GroundShadow::CreatureFade(65.0f, 1.0f, true), 255.0f);
	EXPECT_EQ(GroundShadow::CreatureFade(5000.0f, 1.0f, true), 255.0f);
	EXPECT_EQ(GroundShadow::CreatureFade(10.0f, 0.0f, true), 0.0f);
	EXPECT_EQ(GroundShadow::CreatureBlockRange(false), GroundShadow::k_BlockRange);
	EXPECT_TRUE(std::isinf(GroundShadow::CreatureBlockRange(true)));
}

TEST(GroundShadow, ACreaturesOpacityIsTheFadeIn255ths)
{
	EXPECT_EQ(GroundShadow::ScaledAlpha(255.0f), 255);
	EXPECT_EQ(GroundShadow::ScaledAlpha(300.0f), 255);
	EXPECT_EQ(GroundShadow::ScaledAlpha(127.5f), 127);
	EXPECT_EQ(GroundShadow::ScaledAlpha(0.0f), 0);
	// Whole fades are kept whole, rounded down otherwise
	EXPECT_EQ(GroundShadow::ScaledAlpha(100.0f), 100);
	EXPECT_EQ(GroundShadow::ScaledAlpha(99.9f), 99);
}

TEST(GroundShadow, ACreaturesLightIsKeptAtLeast45DegreesUp)
{
	const glm::vec3 standsAt {100.0f, 10.0f, 100.0f};
	// A low sun far away, 10 degrees up
	const auto low = GroundShadow::CreatureLight(standsAt + glm::vec3(1000.0f, 176.3f, 0.0f), standsAt, 2.0f);
	EXPECT_NEAR(low.y - standsAt.y, 1000.0f, 1e-2f);
	EXPECT_NEAR(low.x - standsAt.x, 1000.0f, 1e-2f);
	// A high one is left as it is
	const auto high = GroundShadow::CreatureLight(standsAt + glm::vec3(10.0f, 500.0f, 0.0f), standsAt, 2.0f);
	EXPECT_NEAR(high.y - standsAt.y, 500.0f, 1e-3f);
}

TEST(GroundShadow, ANearCreatureLightIsPushedOutToThreeRadii)
{
	const glm::vec3 standsAt {0.0f, 0.0f, 0.0f};
	const auto pushed = GroundShadow::CreatureLight(glm::vec3(1.0f, 0.5f, 0.0f), standsAt, 2.0f);
	const auto across = std::sqrt((pushed.x * pushed.x) + (pushed.z * pushed.z));
	// Out to 6 units along the way to it, its height too, then raised to 45 degrees
	EXPECT_GT(across, 5.0f);
	EXPECT_NEAR(pushed.y, across, 1e-4f);
	// Straight overhead, it is nudged to a side first
	const auto overhead = GroundShadow::CreatureLight(glm::vec3(0.0f, 1.0f, 0.0f), standsAt, 2.0f);
	EXPECT_GT(overhead.x, 0.0f);
	EXPECT_GT(overhead.z, 0.0f);
	// Only within a tenth of a unit across: one a fifth of a unit away keeps its side
	const auto aside = GroundShadow::CreatureLight(glm::vec3(0.2f, 1.0f, 0.0f), standsAt, 2.0f);
	EXPECT_NEAR(aside.z, 0.0f, 1e-6f);
}

TEST(GroundShadow, TheBodyIsFlattenedAwayFromTheSunOntoItsFeet)
{
	const auto cast = VillagerCast(20.0f, 20.0f);
	// The feet stay where they are
	const auto feet = GroundShadow::OnLevel(Rigid({1000.0f, 20.0f, 2000.0f}), cast);
	EXPECT_NEAR(feet.x, 1000.0f, 1e-3f);
	EXPECT_NEAR(feet.y, 2000.0f, 1e-3f);
	// A head 2 up falls about 2 further along x and z, away from the sun, a little more the further from it. The game
	// works from the far sun in float, so the shadow falls on steps of a 32nd of a unit
	const auto head = GroundShadow::OnLevel(Rigid({1000.0f, 22.0f, 2000.0f}), cast);
	EXPECT_NEAR(head.x - 1000.0f, 2.0f * 501000.0f / 500000.0f, 1.0f / 32.0f);
	EXPECT_NEAR(head.y - 2000.0f, 2.0f * 502000.0f / 500000.0f, 1.0f / 32.0f);
	// Nothing moved with the body whole is lower than the feet
	const auto below = GroundShadow::OnLevel(Rigid({1000.0f, 18.0f, 2000.0f}), cast);
	EXPECT_NEAR(below.x, 1000.0f, 1e-3f);
	// A part moved by bones may be, and falls back towards the sun
	const auto boned = GroundShadow::OnLevel({.position = {1000.0f, 18.0f, 2000.0f}, .keptAboveLevel = false}, cast);
	EXPECT_LT(boned.x, 1000.0f - 1.0f);
}

TEST(GroundShadow, TheLightsHeightIsTakenAsItIs)
{
	// A creature at 100 with its light 30 above it: the light's height is taken as 130, not 30
	const GroundShadow::Cast cast {.light = {0.0f, 130.0f, 0.0f}, .level = 100.0f, .ground = 100.0f};
	const auto head = GroundShadow::OnLevel(Rigid({10.0f, 113.0f, 0.0f}), cast);
	EXPECT_NEAR(head.x, 10.0f * 130.0f / 117.0f, 1e-4f);
}

TEST(GroundShadow, TheFootprintSpansTheFlattenedBody)
{
	const glm::vec3 standsAt {100.0f, 5.0f, 100.0f};
	const auto cast = VillagerCast(standsAt.y, standsAt.y);
	const std::array points {Rigid({99.0f, 5.0f, 100.0f}), Rigid({101.0f, 5.0f, 100.0f}), Rigid({100.0f, 7.0f, 100.0f})};
	const auto footprint = GroundShadow::Measure(points, standsAt, cast);
	ASSERT_TRUE(footprint.has_value());
	EXPECT_NEAR(footprint->low.x, 99.0f, 1e-3f);
	// The head, 2 up, reaches furthest, on the steps of a 32nd of a unit that the far sun gives in float
	EXPECT_NEAR(footprint->high.x, 102.0f, 1.0f / 32.0f);
	EXPECT_NEAR(footprint->low.y, 100.0f, 1e-3f);
	EXPECT_NEAR(footprint->high.y, 102.0f, 1.0f / 32.0f);
	// The nearest point to the sun across the ground is the one at the lowest x and z
	EXPECT_NEAR(footprint->nearest, GroundShadow::Reach(points[0].position, standsAt, cast.light), 1e-3f);
	// No points, no shadow; nor for a body with no extent across the ground
	EXPECT_FALSE(GroundShadow::Measure(std::vector<GroundShadow::Point> {}, standsAt, cast).has_value());
	EXPECT_FALSE(GroundShadow::Measure(std::array {Rigid(standsAt)}, standsAt, cast).has_value());
}

TEST(GroundShadow, SamplesAreClampedIntoTheGridAndRowsRoundedDown)
{
	const GroundShadow::Footprint footprint {.low = glm::vec2(0.0f), .high = glm::vec2(128.0f, 64.0f), .nearest = 0.0f};
	const auto inside = GroundShadow::Sample({10.25f, 20.75f}, footprint);
	EXPECT_FLOAT_EQ(inside.x, 10.25f);
	EXPECT_FLOAT_EQ(inside.y, 20.0f);
	// The far edges are pulled in to the last sample and row
	const auto far = GroundShadow::Sample({128.0f, 64.0f}, footprint);
	EXPECT_FLOAT_EQ(far.x, 127.0f);
	EXPECT_FLOAT_EQ(far.y, 63.0f);
	const auto before = GroundShadow::Sample({-3.0f, -3.0f}, footprint);
	EXPECT_FLOAT_EQ(before.x, 0.0f);
	EXPECT_FLOAT_EQ(before.y, 0.0f);
}

TEST(GroundShadow, TheSamplesOfManyPointsAreTheSampleOfEachPoint)
{
	const GroundShadow::Footprint footprint {.low = glm::vec2(-13.7f, 4.1f), .high = glm::vec2(29.3f, 17.9f), .nearest = 0.0f};
	std::mt19937 random(7);
	std::uniform_real_distribution<float> across(-20.0f, 40.0f);
	std::vector<glm::vec2> flattened(500);
	std::ranges::generate(flattened, [&] { return glm::vec2(across(random), across(random)); });
	std::vector<glm::vec2> samples(flattened.size());
	GroundShadow::Samples(flattened, footprint, samples);
	for (size_t i = 0; i < flattened.size(); ++i)
	{
		const auto one = GroundShadow::Sample(flattened[i], footprint);
		// The same bits, not only near values
		EXPECT_EQ(samples[i].x, one.x);
		EXPECT_EQ(samples[i].y, one.y);
	}
}

TEST(GroundShadow, ATriangleOnOneRowChangesNothing)
{
	GroundShadow::Coverage coverage;
	GroundShadow::Cover(coverage, {glm::vec2(2.0f, 3.0f), glm::vec2(30.0f, 9.0f), glm::vec2(5.0f, 9.0f)}, true, false);
	const auto before = coverage;
	// Both ways round and both sides: the edges cross no row, thus the rows and the edges of the last triangle stay
	GroundShadow::Cover(coverage, {glm::vec2(1.0f, 5.0f), glm::vec2(90.0f, 5.0f), glm::vec2(40.0f, 5.0f)}, true, false);
	GroundShadow::Cover(coverage, {glm::vec2(1.0f, 5.0f), glm::vec2(40.0f, 5.0f), glm::vec2(90.0f, 5.0f)}, false, false);
	EXPECT_EQ(coverage.starts, before.starts);
	EXPECT_EQ(coverage.ends, before.ends);
	for (size_t row = 0; row < coverage.rows.size(); ++row)
	{
		EXPECT_EQ(coverage.rows[row].words, before.rows[row].words) << row;
	}
}

TEST(GroundShadow, AListOfTrianglesCoversAsEachTriangleInTurn)
{
	std::mt19937 random(11);
	std::uniform_real_distribution<float> across(-10.0f, 140.0f);
	std::uniform_real_distribution<float> down(-5.0f, 70.0f);
	const GroundShadow::Footprint footprint {.low = glm::vec2(0.0f), .high = glm::vec2(128.0f, 64.0f), .nearest = 0.0f};
	std::vector<glm::vec2> samples(40);
	std::ranges::generate(samples, [&] { return GroundShadow::Sample({across(random), down(random)}, footprint); });
	std::uniform_int_distribution<uint16_t> corner(0, 37);
	std::vector<uint16_t> indices(300);
	std::ranges::generate(indices, [&] { return corner(random); });
	// One corner past the samples: that triangle covers nothing
	indices[31] = 39;
	for (const bool twoSided : {false, true})
	{
		for (const bool secondRowsOnly : {false, true})
		{
			GroundShadow::Coverage list;
			GroundShadow::CoverTriangles(list, samples, indices, 2, twoSided, secondRowsOnly);
			GroundShadow::Coverage each;
			for (size_t i = 0; i + 2 < indices.size(); i += 3)
			{
				const std::array<size_t, 3> corners {2U + indices[i], 2U + indices[i + 1], 2U + indices[i + 2]};
				if (std::ranges::any_of(corners, [&samples](size_t at) { return at >= samples.size(); }))
				{
					continue;
				}
				GroundShadow::Cover(each, {samples[corners[0]], samples[corners[1]], samples[corners[2]]}, twoSided,
				                    secondRowsOnly);
			}
			for (size_t row = 0; row < each.rows.size(); ++row)
			{
				EXPECT_EQ(list.rows[row].words, each.rows[row].words) << row;
			}
			EXPECT_EQ(list.starts, each.starts);
			EXPECT_EQ(list.ends, each.ends);
		}
	}
}

TEST(GroundShadow, OnlyTrianglesFacingOneWayAreCounted)
{
	const std::array<glm::vec2, 3> one {glm::vec2(0.0f, 0.0f), glm::vec2(10.0f, 0.0f), glm::vec2(0.0f, 10.0f)};
	const std::array<glm::vec2, 3> other {one[0], one[2], one[1]};
	EXPECT_NE(GroundShadow::Counted(one), GroundShadow::Counted(other));
	// A triangle with no area is counted
	EXPECT_TRUE(GroundShadow::Counted({glm::vec2(0.0f), glm::vec2(1.0f, 1.0f), glm::vec2(2.0f, 2.0f)}));
}

TEST(GroundShadow, ATexelReachesEightOfFifteenLevelsCutBackByTheFade)
{
	EXPECT_EQ(GroundShadow::Level(8, 255), 8);
	EXPECT_EQ(GroundShadow::Level(3, 255), 3);
	EXPECT_EQ(GroundShadow::Level(8, 128), 4);
	EXPECT_EQ(GroundShadow::Level(8, 127), 3);
	EXPECT_EQ(GroundShadow::Level(1, 254), 0);
	EXPECT_EQ(GroundShadow::Level(0, 255), 0);
}

TEST(GroundShadow, ATriangleCoversTheSamplesBetweenItsEdgesRowByRow)
{
	GroundShadow::Coverage coverage;
	// Corners on rows 0 and 4, counted the one way round: rows 0 to 3, from x 0 to where the slanted edge crosses
	const std::array<glm::vec2, 3> corners {glm::vec2(0.0f, 0.0f), glm::vec2(8.0f, 4.0f), glm::vec2(0.0f, 4.0f)};
	ASSERT_TRUE(GroundShadow::Counted(corners) || GroundShadow::Counted({corners[0], corners[2], corners[1]}));
	GroundShadow::Cover(coverage, corners, true, false);
	EXPECT_EQ(coverage.rows[0].Count(), 0); // the slanted edge starts at x 0 on row 0
	EXPECT_EQ(coverage.rows[1].Count(), 2);
	EXPECT_EQ(coverage.rows[3].Count(), 6);
	EXPECT_TRUE(coverage.rows[3].Test(0));
	EXPECT_FALSE(coverage.rows[3].Test(6));
	EXPECT_EQ(coverage.rows[4].Count(), 0); // the bottom row is not drawn
}

TEST(GroundShadow, AOneSidedTriangleCountsOnlyFacingOneWay)
{
	const std::array<glm::vec2, 3> corners {glm::vec2(0.0f, 0.0f), glm::vec2(8.0f, 4.0f), glm::vec2(0.0f, 4.0f)};
	const std::array<glm::vec2, 3> turned {corners[0], corners[2], corners[1]};
	GroundShadow::Coverage one;
	GroundShadow::Cover(one, corners, false, false);
	GroundShadow::Coverage other;
	GroundShadow::Cover(other, turned, false, false);
	EXPECT_NE(one.rows[3].Count(), other.rows[3].Count());
	// Drawn from both sides, both count the same
	GroundShadow::Coverage both;
	GroundShadow::Cover(both, turned, true, false);
	EXPECT_EQ(both.rows[3].Count(), 6);
}

TEST(GroundShadow, TheHandCoversOnlyTheSecondRowOfEachPair)
{
	GroundShadow::Coverage coverage;
	const std::array<glm::vec2, 3> square {glm::vec2(4.0f, 2.0f), glm::vec2(8.0f, 4.0f), glm::vec2(4.0f, 4.0f)};
	GroundShadow::Cover(coverage, square, true, true);
	GroundShadow::Cover(coverage, {glm::vec2(4.0f, 2.0f), glm::vec2(8.0f, 2.0f), glm::vec2(8.0f, 4.0f)}, true, true);
	EXPECT_EQ(coverage.rows[2].Count(), 0);
	EXPECT_EQ(coverage.rows[3].Count(), 4);
	// So a texel it fully covers reaches 4 of 15 levels, what it holds 8
	EXPECT_EQ(GroundShadow::Levels(coverage, 255)[(1 * GroundShadow::k_Texels) + 1], 4);
	GroundShadow::Cover(coverage, square, true, false);
	GroundShadow::Cover(coverage, {glm::vec2(4.0f, 2.0f), glm::vec2(8.0f, 2.0f), glm::vec2(8.0f, 4.0f)}, true, false);
	EXPECT_EQ(GroundShadow::Levels(coverage, 255)[(1 * GroundShadow::k_Texels) + 1], 8);
	// Cut back by the fade
	EXPECT_EQ(GroundShadow::Levels(coverage, 128)[(1 * GroundShadow::k_Texels) + 1], 4);
}

TEST(GroundShadow, TheTexturesRingStaysClear)
{
	GroundShadow::Coverage coverage;
	for (auto& row : coverage.rows)
	{
		row.Set();
	}
	const auto levels = GroundShadow::Levels(coverage, 255);
	EXPECT_EQ(levels[0], 0);
	EXPECT_EQ(levels[GroundShadow::k_Texels - 1], 0);
	EXPECT_EQ(levels[(GroundShadow::k_Texels * GroundShadow::k_Texels) - 1], 0);
	EXPECT_EQ(levels[GroundShadow::k_Texels + 1], 8);
}

TEST(GroundShadow, TheOuterRingOfTexelsIsClear)
{
	EXPECT_TRUE(GroundShadow::OnBorder(0, 10));
	EXPECT_TRUE(GroundShadow::OnBorder(10, 31));
	EXPECT_TRUE(GroundShadow::OnBorder(31, 10));
	EXPECT_FALSE(GroundShadow::OnBorder(1, 1));
	EXPECT_FALSE(GroundShadow::OnBorder(30, 30));
}

TEST(GroundShadow, TheLandTakesTheTextureStraightDownFromTheFeet)
{
	const glm::vec3 standsAt {100.0f, 5.0f, 100.0f};
	const GroundShadow::Footprint footprint {
	    .low = glm::vec2(99.0f, 99.0f), .high = glm::vec2(103.0f, 103.0f), .nearest = 0.0f};
	const auto receiver = GroundShadow::Receiver(footprint, VillagerCast(5.0f, 5.0f));
	// Where the villager stands
	const auto under = Receive(receiver, standsAt);
	EXPECT_NEAR(under.x, 0.25f, 1e-4f);
	EXPECT_NEAR(under.y, 0.25f, 1e-4f);
	// The land's own height doesn't move it
	const auto raised = Receive(receiver, standsAt + glm::vec3(0.0f, 30.0f, 0.0f));
	EXPECT_NEAR(raised.x, under.x, 1e-6f);
	EXPECT_NEAR(raised.y, under.y, 1e-6f);
	// Further along the sun's way across the ground reaches further
	EXPECT_GT(GroundShadow::Reach(standsAt + glm::vec3(1.0f, 0.0f, 1.0f), standsAt, GroundShadow::k_Sun),
	          GroundShadow::Reach(standsAt, standsAt, GroundShadow::k_Sun));
}

TEST(GroundShadow, ABodyAboveTheGroundCastsItsShadowAwayFromTheSun)
{
	// Held 10 above the ground, the feet's shadow falls about 10 further along x and z
	const GroundShadow::Footprint footprint {
	    .low = glm::vec2(99.0f, 99.0f), .high = glm::vec2(103.0f, 103.0f), .nearest = 0.0f};
	const auto receiver = GroundShadow::Receiver(footprint, VillagerCast(15.0f, 5.0f));
	const auto shadowed = Receive(receiver, {110.0f, 5.0f, 110.0f});
	EXPECT_NEAR(shadowed.x, 0.25f, 1e-2f);
	EXPECT_NEAR(shadowed.y, 0.25f, 1e-2f);
}

TEST(GroundShadow, ACreaturesShadowFallsStraightDownFromItsLevel)
{
	// Laid at the creature's own level, the texture falls on the land straight below its extent, whatever the light
	const GroundShadow::Footprint footprint {.low = glm::vec2(0.0f, 0.0f), .high = glm::vec2(10.0f, 20.0f), .nearest = 0.0f};
	const GroundShadow::Cast cast {.light = {-30.0f, 80.0f, -30.0f}, .level = 50.0f, .ground = 50.0f};
	const auto receiver = GroundShadow::Receiver(footprint, cast);
	EXPECT_NEAR(Receive(receiver, {5.0f, 0.0f, 5.0f}).x, 0.5f, 1e-6f);
	EXPECT_NEAR(Receive(receiver, {5.0f, 0.0f, 5.0f}).y, 0.25f, 1e-6f);
}

TEST(GroundShadow, ALandBlockTakesTheShadowsItsExtentReaches)
{
	const GroundShadow::Footprint footprint {
	    .low = glm::vec2(150.0f, 10.0f), .high = glm::vec2(170.0f, 20.0f), .nearest = 0.0f};
	EXPECT_TRUE(GroundShadow::ReachesBlock(footprint, {0.0f, 0.0f}));
	EXPECT_TRUE(GroundShadow::ReachesBlock(footprint, {160.0f, 0.0f}));
	EXPECT_FALSE(GroundShadow::ReachesBlock(footprint, {320.0f, 0.0f}));
	EXPECT_FALSE(GroundShadow::ReachesBlock(footprint, {0.0f, 160.0f}));
}

namespace
{
/// The lists of the shadows of each block, from a test of each shadow against each block
void TestAllBlocks(std::span<const GroundShadow::Footprint> footprints, std::span<const glm::vec2> blocks,
                   std::vector<uint32_t>& firsts, std::vector<uint32_t>& shadows)
{
	firsts.assign(blocks.size() + 1, 0);
	shadows.clear();
	for (size_t block = 0; block < blocks.size(); ++block)
	{
		firsts[block] = static_cast<uint32_t>(shadows.size());
		for (size_t shadow = 0; shadow < footprints.size(); ++shadow)
		{
			if (GroundShadow::ReachesBlock(footprints[shadow], blocks[block]))
			{
				shadows.push_back(static_cast<uint32_t>(shadow));
			}
		}
	}
	firsts[blocks.size()] = static_cast<uint32_t>(shadows.size());
}

void ExpectSameLists(std::span<const GroundShadow::Footprint> footprints, std::span<const glm::vec2> blocks)
{
	std::vector<uint32_t> firsts;
	std::vector<uint32_t> shadows;
	std::vector<uint32_t> allFirsts;
	std::vector<uint32_t> allShadows;
	GroundShadow::ShadowsOfBlocks(footprints, blocks, firsts, shadows);
	TestAllBlocks(footprints, blocks, allFirsts, allShadows);
	EXPECT_EQ(firsts, allFirsts);
	EXPECT_EQ(shadows, allShadows);
}
} // namespace

TEST(GroundShadow, TheListsOfTheBlocksAreThoseOfATestOfAllBlocks)
{
	std::mt19937 random(7);
	std::uniform_real_distribution<float> place(-200.0f, 2800.0f);
	std::uniform_real_distribution<float> extent(0.0f, 400.0f);
	// Blocks of a land in a shuffled order, with gaps
	std::vector<glm::vec2> blocks;
	for (int z = 0; z < 16; ++z)
	{
		for (int x = 0; x < 16; ++x)
		{
			if ((x * 7 + z * 3) % 5 != 0)
			{
				blocks.emplace_back(static_cast<float>(x) * GroundShadow::k_BlockSize,
				                    static_cast<float>(z) * GroundShadow::k_BlockSize);
			}
		}
	}
	std::ranges::shuffle(blocks, random);
	for (int round = 0; round < 20; ++round)
	{
		std::vector<GroundShadow::Footprint> footprints;
		for (int shadow = 0; shadow < 60; ++shadow)
		{
			const glm::vec2 low {place(random), place(random)};
			footprints.push_back({.low = low, .high = low + glm::vec2(extent(random), extent(random)), .nearest = 0.0f});
		}
		// Extents on the edges of the blocks
		footprints.push_back({.low = {160.0f, 320.0f}, .high = {160.0f, 320.0f}, .nearest = 0.0f});
		footprints.push_back({.low = {-0.0f, 0.0f}, .high = {0.0f, 2400.0f}, .nearest = 0.0f});
		ExpectSameLists(footprints, blocks);
	}
}

TEST(GroundShadow, TheListsOfTheBlocksKeepExtentsThatAreNotFinite)
{
	const std::vector<glm::vec2> blocks {{0.0f, 0.0f}, {160.0f, 0.0f}, {0.0f, 160.0f}, {160.0f, 160.0f}};
	constexpr float k_Infinity = std::numeric_limits<float>::infinity();
	const std::vector<GroundShadow::Footprint> footprints {
	    {.low = {-k_Infinity, -k_Infinity}, .high = {k_Infinity, k_Infinity}, .nearest = 0.0f},
	    {.low = {std::nanf(""), 0.0f}, .high = {10.0f, 10.0f}, .nearest = 0.0f},
	    {.low = {10.0f, 10.0f}, .high = {20.0f, 20.0f}, .nearest = 0.0f},
	};
	ExpectSameLists(footprints, blocks);
}

TEST(GroundShadow, TheListsOfTheBlocksKeepBlocksOffTheGrid)
{
	// Two blocks in one cell of the grid, and a block at a place that is not finite
	const std::vector<glm::vec2> twoInACell {{0.0f, 0.0f}, {80.0f, 0.0f}, {160.0f, 0.0f}};
	const std::vector<glm::vec2> notFinite {{0.0f, 0.0f}, {std::numeric_limits<float>::infinity(), 0.0f}};
	const std::vector<GroundShadow::Footprint> footprints {
	    {.low = {10.0f, 10.0f}, .high = {100.0f, 20.0f}, .nearest = 0.0f},
	    {.low = {170.0f, 10.0f}, .high = {180.0f, 20.0f}, .nearest = 0.0f},
	};
	ExpectSameLists(footprints, twoInACell);
	ExpectSameLists(footprints, notFinite);
}

TEST(GroundShadow, AHeldTreeJoinsTheHandsShadowByTheBitsOfBothLevels)
{
	// The hand covers four samples of a texel and the held tree fills level 7 there: the bits together give 7. Where
	// only one part lies, its own level stays.
	std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels> covered {};
	std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels> filled {};
	covered.at(33) = 4;
	filled.at(33) = 7;
	covered.at(34) = 4;
	filled.at(35) = 3;
	covered.at(36) = 2;
	filled.at(36) = 1;
	const auto opaque = GroundShadow::Joined(covered, filled, GroundShadow::k_Opaque);
	EXPECT_EQ(opaque.at(33), 7);
	EXPECT_EQ(opaque.at(34), 4);
	EXPECT_EQ(opaque.at(35), 3);
	EXPECT_EQ(opaque.at(36), 3);
	EXPECT_EQ(opaque.at(37), 0);

	// The opacity cuts back the joined level, not each part on its own
	const auto faded = GroundShadow::Joined(covered, filled, 128);
	EXPECT_EQ(faded.at(33), GroundShadow::Level(7, 128));
	EXPECT_EQ(faded.at(36), GroundShadow::Level(3, 128));
}

namespace
{
/// A land where every block is present, in view and near
GroundShadow::BlockSights AllShown()
{
	GroundShadow::BlockSights sights {};
	sights.fill({.present = true, .inView = true, .distance = 100.0f});
	return sights;
}

GroundShadow::BlockSight& SightOf(GroundShadow::BlockSights& sights, int x, int z)
{
	// NOLINTNEXTLINE(bugprone-misplaced-widening-cast): x and z are small and not negative
	return sights.at(static_cast<size_t>((x * GroundShadow::k_BlocksPerSide) + z));
}
} // namespace

TEST(GroundShadow, AShadowShowsOverANearBlockInView)
{
	const auto sights = AllShown();
	EXPECT_TRUE(GroundShadow::NearBlockShows({800.0f, 30.0f, 800.0f}, sights));
}

TEST(GroundShadow, AShadowOverAFarBlockDoesNotShowWhateverTheBlocksRoundIt)
{
	auto sights = AllShown();
	// The place (800, 800) is in block (5, 5)
	SightOf(sights, 5, 5).distance = GroundShadow::k_BlockRange;
	EXPECT_FALSE(GroundShadow::NearBlockShows({800.0f, 0.0f, 800.0f}, sights));
	SightOf(sights, 5, 5).distance = std::nextafter(GroundShadow::k_BlockRange, 0.0f);
	EXPECT_TRUE(GroundShadow::NearBlockShows({800.0f, 0.0f, 800.0f}, sights));
}

// With the "maximum detail" option, a creature's shadow shows over a block in view at any distance
TEST(GroundShadow, MaximumDetailLetsAFarBlockInViewShowTheShadow)
{
	auto sights = AllShown();
	SightOf(sights, 5, 5).distance = 5000.0f;
	EXPECT_FALSE(GroundShadow::NearBlockShows({800.0f, 0.0f, 800.0f}, sights, GroundShadow::CreatureBlockRange(false)));
	EXPECT_TRUE(GroundShadow::NearBlockShows({800.0f, 0.0f, 800.0f}, sights, GroundShadow::CreatureBlockRange(true)));
}

TEST(GroundShadow, ANearBlockOutOfViewNeedsABlockInViewWithin60Units)
{
	auto sights = AllShown();
	for (auto& sight : sights)
	{
		sight.inView = false;
	}
	// The place (810, 810) is in block (5, 5)
	EXPECT_FALSE(GroundShadow::NearBlockShows({810.0f, 0.0f, 810.0f}, sights));
	// The point 60 units on x and z, (870, 870), is also in block (5, 5), thus the game does not look at block (6, 6)
	SightOf(sights, 6, 6).inView = true;
	EXPECT_FALSE(GroundShadow::NearBlockShows({810.0f, 0.0f, 810.0f}, sights));
	// Block (4, 4) holds the point (750, 750)
	SightOf(sights, 4, 4).inView = true;
	EXPECT_TRUE(GroundShadow::NearBlockShows({810.0f, 0.0f, 810.0f}, sights));
}

TEST(GroundShadow, ABlockInViewMustAlsoBeNearAndPresent)
{
	auto sights = AllShown();
	for (auto& sight : sights)
	{
		sight.inView = false;
	}
	// The place (900, 900) is near the corner of block (5, 5): (960, 960) is in block (6, 6)
	SightOf(sights, 6, 6) = {.present = true, .inView = true, .distance = 800.0f};
	EXPECT_FALSE(GroundShadow::NearBlockShows({900.0f, 0.0f, 900.0f}, sights));
	SightOf(sights, 6, 6) = {.present = false, .inView = true, .distance = 100.0f};
	EXPECT_FALSE(GroundShadow::NearBlockShows({900.0f, 0.0f, 900.0f}, sights));
	SightOf(sights, 6, 6) = {.present = true, .inView = true, .distance = 100.0f};
	EXPECT_TRUE(GroundShadow::NearBlockShows({900.0f, 0.0f, 900.0f}, sights));
}

TEST(GroundShadow, AShadowOverNoBlockShowsWhenABlockRoundItShows)
{
	GroundShadow::BlockSights sights {};
	// No block under the place (800, 800), but the point (740, 740) is in block (4, 4)
	SightOf(sights, 4, 4) = {.present = true, .inView = true, .distance = 100.0f};
	EXPECT_TRUE(GroundShadow::NearBlockShows({800.0f, 0.0f, 800.0f}, sights));
	// Off the map, the points round the place still find a block
	SightOf(sights, 0, 0) = {.present = true, .inView = true, .distance = 100.0f};
	EXPECT_TRUE(GroundShadow::NearBlockShows({-50.0f, 0.0f, -50.0f}, sights));
	// Every point is off the map
	EXPECT_FALSE(GroundShadow::NearBlockShows({-70.0f, 0.0f, -70.0f}, sights));
}

TEST(GroundShadow, TheCellOfAPointIsTruncatedTowardsZero)
{
	GroundShadow::BlockSights sights {};
	SightOf(sights, 0, 0) = {.present = true, .inView = true, .distance = GroundShadow::k_BlockRange};
	SightOf(sights, 0, 1) = {.present = true, .inView = true, .distance = 100.0f};
	// The place is a little below 0 on x, but its cell is 0, thus the far block (0, 0) is the block of the place
	EXPECT_FALSE(GroundShadow::NearBlockShows({-5.0f, 0.0f, 155.0f}, sights));
	// On the map, the point 60 units on z finds the near block (0, 1)
	EXPECT_TRUE(GroundShadow::NearBlockShows({5.0f, 0.0f, 165.0f}, sights));
}

// The thing in the hand takes no moving shadow, so it has a draw of its own between the instances before and after it
TEST(GroundShadow, TheThingInTheHandHasADrawOfItsOwn)
{
	using Runs = std::vector<std::pair<uint32_t, uint32_t>>;
	const auto runsOf = [](uint32_t first, uint32_t count, std::optional<uint32_t> held) {
		Runs runs;
		GroundShadow::ForEachRunAround(first, count, held,
		                               [&runs](uint32_t from, uint32_t length) { runs.emplace_back(from, length); });
		return runs;
	};
	EXPECT_EQ(runsOf(10, 5, 12), (Runs {{10, 2}, {12, 1}, {13, 2}}));
	EXPECT_EQ(runsOf(10, 5, 10), (Runs {{10, 1}, {11, 4}}));
	EXPECT_EQ(runsOf(10, 5, 14), (Runs {{10, 4}, {14, 1}}));
	EXPECT_EQ(runsOf(10, 1, 10), (Runs {{10, 1}}));
	// With an empty hand, or with a thing of another mesh in it, one draw is enough
	EXPECT_EQ(runsOf(10, 5, std::nullopt), (Runs {{10, 5}}));
	EXPECT_EQ(runsOf(10, 5, 9), (Runs {{10, 5}}));
	EXPECT_EQ(runsOf(10, 5, 15), (Runs {{10, 5}}));
}
