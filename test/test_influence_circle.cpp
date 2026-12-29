/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <limits>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "3D/InfluenceCircle.h"

using namespace openblack;

namespace
{
influence::Ground Flat(float height)
{
	return [height](glm::vec2) { return height; };
}
} // namespace

TEST(InfluenceCircle, CurtainSteps)
{
	// 2 pi 100 x 0.05 = 31 steps, a column each and one closing the ring, three rows each
	const auto curtain = influence::MakeCurtain(Flat(10.0f), {0.0f, 0.0f, 0.0f}, 100.0f);
	ASSERT_EQ(curtain.positions.size(), 32u * 3u);
	EXPECT_EQ(curtain.indices.size(), 31u * 12u);
	// The first column at angle 0, on the ground, 20 and 40 over it
	EXPECT_FLOAT_EQ(curtain.positions[0].x, 100.0f);
	EXPECT_FLOAT_EQ(curtain.positions[0].y, 10.0f);
	EXPECT_FLOAT_EQ(curtain.positions[1].y, 30.0f);
	EXPECT_FLOAT_EQ(curtain.positions[2].y, 50.0f);
	// The texture's rows
	EXPECT_FLOAT_EQ(curtain.uvs[1].y - curtain.uvs[0].y, 0.2f);
	EXPECT_FLOAT_EQ(curtain.uvs[2].y - curtain.uvs[0].y, 0.4f);
	// The ring closes where it started
	EXPECT_FLOAT_EQ(curtain.positions[31 * 3].x, 100.0f);
	EXPECT_FLOAT_EQ(curtain.positions[31 * 3].z, 0.0f);
}

TEST(InfluenceCircle, SmallAndLargeCircles)
{
	EXPECT_EQ(influence::MakeCurtain(Flat(0.0f), {}, 5.0f).positions.size(), 9u * 3u);
	EXPECT_EQ(influence::MakeCurtain(Flat(0.0f), {}, 5000.0f).positions.size(), 251u * 3u);
}

TEST(InfluenceCircle, CurtainFollowsTheLand)
{
	const auto curtain = influence::MakeCurtain([](glm::vec2 p) { return p.x * 0.1f; }, {0.0f, 0.0f, 0.0f}, 100.0f);
	// 10 higher at x = 100 than at the centre
	EXPECT_FLOAT_EQ(curtain.positions[0].y, 10.0f);
}

TEST(InfluenceCircle, CirclesInsideOthersGo)
{
	std::vector<influence::Circle> circles;
	influence::AddCircle(circles, PlayerNames::PLAYER_ONE, {0.0f, 0.0f, 0.0f}, 300.0f, Flat(0.0f));
	influence::AddCircle(circles, PlayerNames::PLAYER_ONE, {50.0f, 0.0f, 0.0f}, 100.0f, Flat(0.0f));
	ASSERT_EQ(circles.size(), 1u);
	EXPECT_FLOAT_EQ(circles[0].radius, 300.0f);
	// Another player's circle stays
	influence::AddCircle(circles, PlayerNames::PLAYER_TWO, {50.0f, 0.0f, 0.0f}, 100.0f, Flat(0.0f));
	EXPECT_EQ(circles.size(), 2u);
}

TEST(InfluenceCircle, OverlappingCirclesHideTheirInsides)
{
	std::vector<influence::Circle> circles;
	influence::AddCircle(circles, PlayerNames::PLAYER_ONE, {0.0f, 0.0f, 0.0f}, 100.0f, Flat(0.0f));
	influence::AddCircle(circles, PlayerNames::PLAYER_ONE, {150.0f, 0.0f, 0.0f}, 100.0f, Flat(0.0f));
	ASSERT_EQ(circles.size(), 2u);
	// The newer circle's column at angle pi, x = 50, lies inside the older one; its column at angle 0 doesn't
	const auto& newer = circles[0];
	EXPECT_FALSE(newer.hidden.front());
	const auto half = (newer.Columns() - 1) / 2;
	EXPECT_LT(newer.curtain.positions[3 * half].x, 100.0f);
	EXPECT_TRUE(newer.hidden.at(half));
	// The older one's column at angle 0, x = 100, lies inside the newer
	EXPECT_TRUE(circles[1].hidden.front());
}

TEST(InfluenceCircle, ShowsFromHighEnough)
{
	EXPECT_FALSE(influence::CurtainAlpha(100.0f).has_value());
	EXPECT_EQ(influence::CurtainAlpha(150.0f), 60);
	EXPECT_EQ(influence::CurtainAlpha(200.0f), 120);
	EXPECT_EQ(influence::CurtainAlpha(5000.0f), 120);
}

TEST(InfluenceCircle, Scrolls)
{
	const auto offset = influence::ScrollOffset(5000);
	EXPECT_FLOAT_EQ(offset.x, 0.5f);
	EXPECT_FLOAT_EQ(offset.y, -1.0f);
	EXPECT_EQ(influence::ScrollOffset(15000), influence::ScrollOffset(5000));
}

TEST(InfluenceCircle, InfluenceFallsWithDistance)
{
	EXPECT_FLOAT_EQ(influence::OnRange(30.0f, 100.0f, 0.4f, 0.2f, 0.2f), 1.0f);
	// Halfway down the falling part: half of 0.8
	EXPECT_FLOAT_EQ(influence::OnRange(50.0f, 100.0f, 0.4f, 0.2f, 0.2f), 0.4f);
	// Halfway out over the last part: half of 0.2
	EXPECT_FLOAT_EQ(influence::OnRange(80.0f, 100.0f, 0.4f, 0.2f, 0.2f), 0.1f);
	EXPECT_FLOAT_EQ(influence::OnRange(100.0f, 100.0f, 0.4f, 0.2f, 0.2f), 0.0f);
}

TEST(InfluenceCircle, CrossingPointLiesOnTheEdge)
{
	const auto point = influence::CrossingPoint({0.0f, 0.0f, 0.0f}, 100.0f, {50.0f, 0.0f, 0.0f}, {150.0f, 0.0f, 0.0f});
	EXPECT_NEAR(point.x, 100.0f, 1.0f);
	EXPECT_FLOAT_EQ(point.z, 0.0f);
}

// The search for the edge ends also when the hand has a place that is not made of numbers
TEST(InfluenceCircle, CrossingPointEndsForAPlaceThatIsNotANumber)
{
	const glm::vec3 broken(std::numeric_limits<float>::quiet_NaN());
	const auto point = influence::CrossingPoint({0.0f, 0.0f, 0.0f}, 100.0f, {50.0f, 0.0f, 0.0f}, broken);
	EXPECT_TRUE(std::isnan(point.x));
}

TEST(InfluenceCircle, CrossingPointEndsForAHandFarFromTheMap)
{
	// Far from the map, the floats cannot halve the gap below 1. The search still ends near the edge.
	const auto point =
	    influence::CrossingPoint({3.0e8f, 0.0f, 0.0f}, 100.0f, {3.0e8f, 0.0f, 0.0f}, {3.0e8f + 1000.0f, 0.0f, 0.0f});
	EXPECT_NEAR(point.x, 3.0e8f + 100.0f, 64.0f);
}

TEST(InfluenceCircle, RippleWhereTheHandCrossed)
{
	std::vector<influence::Circle> circles;
	influence::AddCircle(circles, PlayerNames::PLAYER_TWO, {0.0f, 0.0f, 0.0f}, 100.0f, Flat(0.0f));
	const auto ripple = influence::MakeRipple(
	    circles[0], {90.0f, 0.0f, 0.0f}, {110.0f, 5.0f, 0.0f}, Flat(20.0f), [](float, float) { return 1.0f; }, 0);
	EXPECT_NEAR(ripple.point.x, 100.0f, 1.0f);
	// On the land, which is higher than the hand
	EXPECT_FLOAT_EQ(ripple.point.y, 20.0f);
	EXPECT_EQ(ripple.rgb, influence::k_PlayerColours[1]);
	// The second land shows the second player in the colour of the fifth player
	const auto onSecondLand = influence::MakeRipple(
	    circles[0], {90.0f, 0.0f, 0.0f}, {110.0f, 5.0f, 0.0f}, Flat(20.0f), [](float, float) { return 1.0f; }, 2);
	EXPECT_EQ(onSecondLand.rgb, influence::k_PlayerColours[4]);
	// Upright along the border, square to the line from the centre
	EXPECT_NEAR(ripple.along.x, 0.0f, 1e-5f);
	EXPECT_NEAR(std::abs(ripple.along.z), 1.0f, 1e-5f);
	// Its puffs start 2 apart
	EXPECT_FLOAT_EQ(ripple.sizes[3], 6.0f);
	EXPECT_FLOAT_EQ(ripple.angles[3], 1.0f);
}

TEST(InfluenceCircle, RipplesGrowFadeAndGo)
{
	influence::Ripple ripple;
	ripple.sizes = {0.0001f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f};
	// Half a second: each grows by 5, the last wraps past 14
	ASSERT_TRUE(influence::AdvanceRipple(ripple, 500.0f));
	EXPECT_NEAR(ripple.sizes[1], 7.0f, 1e-4f);
	EXPECT_NEAR(ripple.sizes[6], 3.0f, 1e-4f);
	EXPECT_EQ(ripple.alphas[1], static_cast<uint8_t>((1.0f - 7.0f / 14.0f) * 255.0f));
	// In its last second it fades
	ASSERT_TRUE(influence::AdvanceRipple(ripple, 1000.0f));
	EXPECT_LT(ripple.alphas[0], 255);
	EXPECT_FALSE(influence::AdvanceRipple(ripple, 600.0f));
}

TEST(InfluenceCircle, PuffAlphaMultipliesByAFourteenth)
{
	influence::Ripple ripple;
	ripple.sizes = {0.0001f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f};
	// A step of 40 ms takes the fifth puff to 8.4. The float of a fourteenth gives 101, a division by fourteen gives 102.
	ASSERT_TRUE(influence::AdvanceRipple(ripple, 40.0f));
	EXPECT_EQ(ripple.alphas[4], 101);
}

TEST(InfluenceCircle, CircleInsideTestAddsTheSquaresInTheGamesOrder)
{
	// The game adds the squares from the last axis to the first. For this gap, that sum puts the new circle just inside
	// the older circle, and the sum from the first axis puts it on the edge.
	std::vector<influence::Circle> circles;
	influence::AddCircle(circles, PlayerNames::PLAYER_ONE, {0.0f, 0.0f, 0.0f}, 0x1.9e6064p+7f, Flat(0.0f));
	influence::AddCircle(circles, PlayerNames::PLAYER_ONE, {0x1.893e3cp+7f, -0x1.b3d81ap+5f, 0x1.dc1972p+4f}, 1.0f, Flat(0.0f));
	ASSERT_EQ(circles.size(), 1);
	EXPECT_EQ(circles[0].radius, 0x1.9e6064p+7f);
}

TEST(InfluenceCircle, PuffsLieInTheBordersPlane)
{
	influence::Ripple ripple;
	ripple.point = {10.0f, 5.0f, 0.0f};
	ripple.along = {0.0f, 0.0f, 1.0f};
	ripple.sizes[0] = 2.0f;
	const auto corners = influence::PuffCorners(ripple, 0);
	for (const auto& corner : corners)
	{
		EXPECT_FLOAT_EQ(corner.x, 10.0f);
	}
	EXPECT_FLOAT_EQ(corners[0].y, 3.0f);
	EXPECT_FLOAT_EQ(corners[2].y, 7.0f);
	EXPECT_FLOAT_EQ(corners[0].z, -2.0f);
	EXPECT_FLOAT_EQ(corners[2].z, 2.0f);
}

TEST(InfluenceCircle, BorderHiddenWithoutATemple)
{
	// No temple, or only a planned one: nothing to show the border from
	EXPECT_FALSE(influence::BorderShows(false, std::nullopt));
}

TEST(InfluenceCircle, BorderHiddenWhileTheTempleGoesUp)
{
	EXPECT_FALSE(influence::BorderShows(false, 0.0f));
	EXPECT_FALSE(influence::BorderShows(false, 0.375f));
	EXPECT_FALSE(influence::BorderShows(false, 0.9999f));
}

TEST(InfluenceCircle, BorderShowsOnceTheTempleStandsBuilt)
{
	// Made built, or finished being built
	EXPECT_TRUE(influence::BorderShows(false, 1.0f));
	EXPECT_TRUE(influence::BorderShows(false, 1.5f));
}

TEST(InfluenceCircle, BorderStaysForTheRestOfTheLand)
{
	// The temple destroyed, or another going up after it: the border keeps showing
	EXPECT_TRUE(influence::BorderShows(true, std::nullopt));
	EXPECT_TRUE(influence::BorderShows(true, 0.2f));
}

TEST(InfluenceCircle, ScrollsOnlyWhileTheBorderIsDrawn)
{
	// Outside, the texture scrolls only above the height where the border shows
	EXPECT_FALSE(influence::CurtainScrolls(false, false, 100.0f));
	EXPECT_TRUE(influence::CurtainScrolls(false, false, 100.5f));
	// In the temple, only while the map shows the influence, whatever the camera's height
	EXPECT_FALSE(influence::CurtainScrolls(true, false, 5000.0f));
	EXPECT_TRUE(influence::CurtainScrolls(true, true, 0.0f));
}
