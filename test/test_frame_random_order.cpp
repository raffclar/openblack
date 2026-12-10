/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>

#include <algorithm>
#include <iterator>

#include <gtest/gtest.h>

#include "Simulation/FrameRandomOrder.h"

using namespace openblack::simulation::frame_random_order;

namespace
{
[[nodiscard]] std::ptrdiff_t PlaceOf(Effect effect)
{
	return std::distance(k_Effects.begin(), std::ranges::find(k_Effects, effect));
}
} // namespace

TEST(FrameRandomOrder, TheFrameStepsEachEffectOnce)
{
	for (const auto effect : {Effect::Rain, Effect::Snow, Effect::TreeSway, Effect::StormClouds, Effect::VillageLightFlicker})
	{
		EXPECT_EQ(std::ranges::count(k_Effects, effect), 1);
	}
}

TEST(FrameRandomOrder, TheSnowFollowsTheRain)
{
	EXPECT_EQ(PlaceOf(Effect::Snow), PlaceOf(Effect::Rain) + 1);
}

TEST(FrameRandomOrder, TheTreesSwayAfterTheWeatherAndBeforeTheStormClouds)
{
	EXPECT_EQ(PlaceOf(Effect::TreeSway), PlaceOf(Effect::Snow) + 1);
	EXPECT_EQ(PlaceOf(Effect::StormClouds), PlaceOf(Effect::TreeSway) + 1);
}

TEST(FrameRandomOrder, TheVillageLightsFlickerAfterTheStormClouds)
{
	EXPECT_EQ(PlaceOf(Effect::VillageLightFlicker), PlaceOf(Effect::StormClouds) + 1);
}

TEST(FrameRandomOrder, NoOtherEffectTakesTheNumbersBetweenTheRainAndTheVillageLights)
{
	EXPECT_EQ(PlaceOf(Effect::Rain), 0);
	EXPECT_EQ(k_Effects.size(), 5u);
}
