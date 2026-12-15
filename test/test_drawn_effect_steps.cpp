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
#include <chrono>
#include <vector>

#include <gtest/gtest.h>

#include "Common/FramePace.h"
#include "Particles/DrawnEffectSteps.h"

using namespace openblack;
using std::chrono::milliseconds;

TEST(DrawnEffectSteps, FastFramesStepSixtyTimesASecondWithAllTheirGameTime)
{
	frame_pace::Pace pace;
	int steps = 0;
	float moved = 0.0f;
	// A second of 1 ms frames, as at a thousand frames a second
	for (int frame = 0; frame < 1000; ++frame)
	{
		if (const auto seconds = particles::drawn_steps::StepSeconds(pace, milliseconds(1), milliseconds(1), true))
		{
			++steps;
			moved += *seconds;
			EXPECT_TRUE(*seconds == 0.016f || *seconds == 0.017f);
		}
	}
	EXPECT_EQ(steps, 60);
	EXPECT_NEAR(moved + static_cast<float>(pace.gameSinceStep.count()) * 0.001f, 1.0f, 1e-4f);
}

TEST(DrawnEffectSteps, SlowFramesStepOnceEachByTheirGameTime)
{
	frame_pace::Pace pace;
	for (int frame = 0; frame < 10; ++frame)
	{
		const auto seconds = particles::drawn_steps::StepSeconds(pace, milliseconds(40), milliseconds(40), true);
		ASSERT_TRUE(seconds.has_value());
		EXPECT_FLOAT_EQ(*seconds, 0.04f);
	}
}

TEST(DrawnEffectSteps, APausedGameStillStepsByNoTime)
{
	frame_pace::Pace pace;
	const auto seconds = particles::drawn_steps::StepSeconds(pace, milliseconds(20), milliseconds(0), true);
	ASSERT_TRUE(seconds.has_value());
	EXPECT_EQ(*seconds, 0.0f);
}

TEST(DrawnEffectSteps, AStepInAFrameThatDoesNotDrawTheLandLosesItsGameTime)
{
	frame_pace::Pace pace;
	EXPECT_FALSE(particles::drawn_steps::StepSeconds(pace, milliseconds(20), milliseconds(20), false).has_value());
	// The next drawn frame steps only by its own game time
	const auto seconds = particles::drawn_steps::StepSeconds(pace, milliseconds(20), milliseconds(20), true);
	ASSERT_TRUE(seconds.has_value());
	EXPECT_FLOAT_EQ(*seconds, 0.02f);
}

TEST(DrawnEffectSteps, AFrameBeforeTheStepIsDueDoesNotStep)
{
	frame_pace::Pace pace;
	EXPECT_FALSE(particles::drawn_steps::StepSeconds(pace, milliseconds(5), milliseconds(5), true).has_value());
	// The step comes up to half a refresh early, with the game time to its refresh
	const auto seconds = particles::drawn_steps::StepSeconds(pace, milliseconds(5), milliseconds(5), true);
	ASSERT_TRUE(seconds.has_value());
	EXPECT_FLOAT_EQ(*seconds, 0.016f);
	EXPECT_FALSE(particles::drawn_steps::StepSeconds(pace, milliseconds(5), milliseconds(5), true).has_value());
}

TEST(DrawnEffectSteps, StepTimeGivesTheWholeMillisecondsToTheRefresh)
{
	frame_pace::Pace pace;
	EXPECT_FALSE(particles::drawn_steps::StepTime(pace, milliseconds(4), milliseconds(4), true).has_value());
	// At 9 ms the step is due; it takes the game time to its refresh at 16.67 ms, in whole milliseconds
	const auto step = particles::drawn_steps::StepTime(pace, milliseconds(5), milliseconds(5), true);
	ASSERT_TRUE(step.has_value());
	EXPECT_EQ(*step, milliseconds(16));
}

TEST(DrawnEffectSteps, TurnStepsTakeAWholeTurnSixtyTimesASecondAlsoWhenPaused)
{
	frame_pace::Pace pace;
	int steps = 0;
	// A second of 2 ms frames; the step does not depend on the game time, so a paused game steps too
	for (int frame = 0; frame < 500; ++frame)
	{
		if (const auto seconds = particles::drawn_steps::TurnStepSeconds(pace, milliseconds(2), milliseconds(100), true))
		{
			++steps;
			EXPECT_EQ(*seconds, 100.0f * 0.001f);
		}
	}
	EXPECT_EQ(steps, 60);
}

TEST(DrawnEffectSteps, TurnStepsDoNotOccurInAFrameThatDoesNotDrawTheLand)
{
	frame_pace::Pace pace;
	EXPECT_FALSE(particles::drawn_steps::TurnStepSeconds(pace, milliseconds(20), milliseconds(100), false).has_value());
	EXPECT_TRUE(particles::drawn_steps::TurnStepSeconds(pace, milliseconds(20), milliseconds(100), true).has_value());
}

namespace
{
constexpr auto k_A = entt::entity {1};
constexpr auto k_B = entt::entity {2};
constexpr auto k_C = entt::entity {3};
constexpr auto k_D = entt::entity {4};
constexpr auto k_Other = entt::entity {9};
} // namespace

TEST(DrawnEffectSteps, TheListedThingsComeInTheListsOrderThenTheThingsOffTheBlocks)
{
	// The list holds C and A of these things and another thing; D is not on the land's blocks; B is on them, not listed
	const std::vector list {k_C, k_Other, k_A};
	const std::vector things {k_A, k_B, k_C, k_D};
	const auto order = particles::drawn_steps::DrawOrder(list, things, true, [](entt::entity thing) { return thing != k_D; });
	EXPECT_EQ(order, (std::vector {k_C, k_A, k_D}));
}

TEST(DrawnEffectSteps, TheOrderOfTheGivenThingsDoesNotChangeTheDrawOrder)
{
	const std::vector list {k_A, k_Other, k_C, k_B};
	const std::vector things {k_D, k_C, k_A};
	const auto order = particles::drawn_steps::DrawOrder(list, things, true, [](entt::entity thing) { return thing != k_D; });
	EXPECT_EQ(order, (std::vector {k_A, k_C, k_D}));
}

TEST(DrawnEffectSteps, WithoutACameraOrALandEveryThingComesInItsOwnOrder)
{
	const std::vector<entt::entity> list;
	const std::vector things {k_B, k_A};
	const auto order = particles::drawn_steps::DrawOrder(list, things, false, [](entt::entity) { return true; });
	EXPECT_EQ(order, things);
}

TEST(DrawnEffectSteps, AnEffectDrawnAtItsLastStepIgnoresTheShareOfTheTurn)
{
	// The seed over an icon shows its effect as the last frame step left it, at any time in the turn
	EXPECT_FLOAT_EQ(particles::drawn_steps::DrawFraction(true, 0.0f), 1.0f);
	EXPECT_FLOAT_EQ(particles::drawn_steps::DrawFraction(true, 0.37f), 1.0f);
	// The other effects show the share of the turn that the frame is at
	EXPECT_FLOAT_EQ(particles::drawn_steps::DrawFraction(false, 0.37f), 0.37f);
	EXPECT_FLOAT_EQ(particles::drawn_steps::DrawFraction(false, 0.0f), 0.0f);
}

TEST(DrawnEffectSteps, TheThingsOffTheDrawOrderAreLeftOut)
{
	// B is on the land's blocks but not on the list, so the frame does not draw it, and its effects do not show
	const std::vector list {k_C, k_Other, k_A};
	const std::vector things {k_A, k_B, k_C, k_D};
	const auto order = particles::drawn_steps::DrawOrder(list, things, true, [](entt::entity thing) { return thing != k_D; });
	EXPECT_EQ(particles::drawn_steps::LeftOut(things, order), (std::vector {k_B}));
	EXPECT_TRUE(particles::drawn_steps::LeftOut(things, things).empty());
}

TEST(DrawnEffectSteps, TheGameTimeOfAFrameIsTheMillisecondsTimesAThousandth)
{
	using FloatMilliseconds = std::chrono::duration<float, std::milli>;
	// The product rounds to other bits than the division for many frames, such as a frame of 10 ms at 100 frames a second
	EXPECT_EQ(std::bit_cast<uint32_t>(particles::drawn_steps::FrameSeconds(FloatMilliseconds(10.0f))),
	          std::bit_cast<uint32_t>(10.0f * 0.001f));
	EXPECT_NE(std::bit_cast<uint32_t>(particles::drawn_steps::FrameSeconds(FloatMilliseconds(10.0f))),
	          std::bit_cast<uint32_t>(10.0f / 1000.0f));
	EXPECT_EQ(particles::drawn_steps::FrameSeconds(FloatMilliseconds(0.0f)), 0.0f);
}

TEST(DrawnEffectSteps, AStepInSecondsIsTheMillisecondsTimesAThousandth)
{
	frame_pace::Pace pace;
	// A step of 10 ms gives other bits as a product than as a division
	const auto seconds = particles::drawn_steps::StepSeconds(pace, milliseconds(20), milliseconds(10), true);
	ASSERT_TRUE(seconds.has_value());
	EXPECT_EQ(std::bit_cast<uint32_t>(*seconds), std::bit_cast<uint32_t>(10.0f * 0.001f));
	EXPECT_NE(std::bit_cast<uint32_t>(*seconds), std::bit_cast<uint32_t>(10.0f / 1000.0f));
}

TEST(FramePace, SecondsAreTheMillisecondsTimesAThousandth)
{
	using FloatMilliseconds = std::chrono::duration<float, std::milli>;
	// The leash, the hand effects, the piles, the fields, the fires and the flags use this conversion
	for (int ms = 0; ms <= 1000; ++ms)
	{
		const auto value = static_cast<float>(ms);
		EXPECT_EQ(std::bit_cast<uint32_t>(frame_pace::Seconds(FloatMilliseconds(value))),
		          std::bit_cast<uint32_t>(value * 0.001f));
	}
	static_assert(frame_pace::Seconds(FloatMilliseconds(0.0f)) == 0.0f);
}
