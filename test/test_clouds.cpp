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

#include <gtest/gtest.h>

#include "3D/Clouds.h"

namespace clouds = openblack::clouds;

TEST(Clouds, LayoutPinsTwoAtTheEnds)
{
	// A fake random picks the low end every time
	const auto layout = clouds::MakeLayout([](float low, float /*high*/) { return low; });
	ASSERT_EQ(layout.size(), clouds::k_Count);
	EXPECT_TRUE(layout[0].pinned);
	EXPECT_EQ(layout[0].track, glm::vec3(8000.0f, 500.0f, 0.0f));
	EXPECT_EQ(layout[1].track, glm::vec3(-8000.0f, 500.0f, 0.0f));
	EXPECT_FLOAT_EQ(layout[1].size, 300.0f);
	EXPECT_FALSE(layout[2].pinned);
	EXPECT_EQ(layout[2].track, glm::vec3(-8000.0f, 300.0f, -5000.0f));
	EXPECT_FLOAT_EQ(layout[2].size, 13.0f);
	EXPECT_FLOAT_EQ(layout[2].edgeShrink, 2.5f);
}

TEST(Clouds, LayoutDrawsTheAnimationStartAfterThePlace)
{
	// A fake random gives 1, 2, 3 and so on, so each number shows where it went
	float next = 0.0f;
	const auto layout = clouds::MakeLayout([&next](float /*low*/, float /*high*/) { return next += 1.0f; });
	ASSERT_EQ(layout.size(), clouds::k_Count);
	// Six numbers for each cloud: x, height, z, the animation start, the size and the edge shrink
	const auto& third = layout[2];
	EXPECT_EQ(third.track, glm::vec3(13.0f, 14.0f, 15.0f));
	EXPECT_EQ(third.counter, 16 & 15);
	EXPECT_FLOAT_EQ(third.size, 17.0f);
	EXPECT_FLOAT_EQ(third.edgeShrink, 18.0f);
	// A pinned cloud keeps the animation start that it drew
	EXPECT_EQ(layout[1].counter, 10 & 15);
	EXPECT_EQ(layout[0].counter, 4);
	EXPECT_EQ(layout.back().counter, static_cast<int>((6 * (clouds::k_Count - 1)) + 4) & 15);
}

TEST(Clouds, DriftAlongTheTrack)
{
	// 70 units a second
	EXPECT_FLOAT_EQ(clouds::Move({0.0f, 400.0f, 10.0f}, false, 1000.0f).x, 70.0f);
	EXPECT_EQ(clouds::Move({0.0f, 400.0f, 10.0f}, true, 1000.0f), glm::vec3(0.0f, 400.0f, 10.0f));
	// Past the end, back to the start
	EXPECT_NEAR(clouds::Move({7990.0f, 400.0f, 0.0f}, false, 1000.0f).x, -7940.0f, 1e-2f);
}

TEST(Clouds, FadeAtTheTracksEnds)
{
	EXPECT_EQ(clouds::EdgeAlpha({0.0f, 0.0f, 0.0f}, false), 255);
	EXPECT_EQ(clouds::EdgeAlpha({7000.0f, 0.0f, 0.0f}, false), 128);
	EXPECT_EQ(clouds::EdgeAlpha({-8000.0f, 0.0f, 0.0f}, false), 0);
	EXPECT_EQ(clouds::EdgeAlpha({8000.0f, 0.0f, 0.0f}, true), 192);
}

TEST(Clouds, TurnWithTheWindAboutTheMiddle)
{
	const auto middle = clouds::WorldPosition({0.0f, 400.0f, 0.0f});
	EXPECT_EQ(middle, glm::vec3(1280.0f, 400.0f, 1280.0f));
	const auto along = clouds::WorldPosition({1000.0f, 0.0f, 0.0f});
	EXPECT_NEAR(along.x, 1280.0f - 707.10678f, 1e-2f);
	EXPECT_NEAR(along.z, 1280.0f + 707.10678f, 1e-2f);
	// The game's cosine and sine of the angle, and its order of the sums
	const auto exact = clouds::WorldPosition({3000.0f, 0.0f, 1234.0f});
	EXPECT_EQ(std::bit_cast<uint32_t>(exact.x), 0xC4D63C7Du);
	EXPECT_EQ(std::bit_cast<uint32_t>(exact.z), 0x451E0C01u);
}

TEST(Clouds, ColourFollowsTheValueOfTheSky)
{
	// Good, 0: clear white, drawn a little towards 35
	EXPECT_EQ(clouds::Colour(0.0f, 0xFFFFFF), 0x00DBDBDBu);
	// Neutral, 1: half opaque
	EXPECT_EQ(clouds::Colour(1.0f, 0xFFFFFF) >> 24, 0xC8u);
	// Evil, 2: opaque, dark orange
	EXPECT_EQ(clouds::Colour(2.0f, 0xFFFFFF) >> 24, 0xFFu);
	// In no light, only the pull towards 35 is left
	EXPECT_EQ(clouds::Colour(0.0f, 0x000000) & 0xFFFFFFu, 0x00232323u);
}

TEST(Clouds, ACloudOfAGoodSkyHasNoAlpha)
{
	// A good sky has clear clouds, so the frame does not draw them
	EXPECT_EQ(clouds::DrawnAlpha(255, 0.0f), 0u);
	// A neutral sky gives its clouds 200 of 255, times the alpha at the place on the track, cut to a whole number
	EXPECT_EQ(clouds::DrawnAlpha(255, 1.0f), 200u);
	EXPECT_EQ(clouds::DrawnAlpha(192, 1.0f), (192u * 200u) / 255u);
	// A cloud at the end of its track has no alpha in any sky
	EXPECT_EQ(clouds::DrawnAlpha(0, 2.0f), 0u);
	// An evil sky gives its clouds the full alpha
	EXPECT_EQ(clouds::DrawnAlpha(255, 2.0f), 255u);
	// A sky a little towards neutral from good: the alpha of the colour rounds down, to 0 and then to 1
	EXPECT_EQ(clouds::DrawnAlpha(255, 0.006f), 0u);
	EXPECT_EQ(clouds::DrawnAlpha(255, 0.01f), 1u);
	EXPECT_EQ(clouds::DrawnAlpha(254, 0.01f), 0u);
}
