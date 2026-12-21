/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Animals/ScriptDolphin.h"

namespace dolphin = openblack::animals::script_dolphin;
using openblack::animals::dolphin_moves::Move;

TEST(ScriptDolphin, ATripPicksTheSwimOneTimeInFourAndTheTailThreeTimesInFour)
{
	EXPECT_EQ(dolphin::MoveWeightSum(), 4u);
	EXPECT_EQ(dolphin::PickMove(0), Move::Swim);
	EXPECT_EQ(dolphin::PickMove(1), Move::OnTail);
	EXPECT_EQ(dolphin::PickMove(2), Move::OnTail);
	EXPECT_EQ(dolphin::PickMove(3), Move::OnTail);
	// A number past the weights picks the swim
	EXPECT_EQ(dolphin::PickMove(4), Move::Swim);
}

TEST(ScriptDolphin, TheWaitIsFromFiftyToTwoHundredAndTwentyNineTurns)
{
	EXPECT_EQ(dolphin::WaitTurns(0.0f, 1.0f), 50);
	EXPECT_EQ(dolphin::WaitTurns(0.5f, 1.0f), 95);
	EXPECT_EQ(dolphin::WaitTurns(65534.0f / 65535.0f, 1.0f), 229);
	EXPECT_EQ(dolphin::WaitTurns(0.5f, 2.0f), 190);
}

TEST(ScriptDolphin, TheSpeedOfATripIsFromSixteenThousandToThirtyTwoThousand)
{
	EXPECT_EQ(dolphin::TripSpeed(0.0f, 1.0f), 16000);
	EXPECT_EQ(dolphin::TripSpeed(0.25f, 1.0f), 20000);
	EXPECT_EQ(dolphin::TripSpeed(65534.0f / 65535.0f, 1.0f), 31999);
	EXPECT_EQ(dolphin::TripSpeed(0.0f, 0.5f), 8000);
}

TEST(ScriptDolphin, TheDolphinArrivesWhenItIsNearerThanItsSpeed)
{
	EXPECT_TRUE(dolphin::Arrived({0, 0}, {17999, 0}, 18000));
	EXPECT_FALSE(dolphin::Arrived({0, 0}, {18000, 0}, 18000));
	EXPECT_TRUE(dolphin::Arrived({100, 100}, {100 + 12000, 100 + 12000}, 18000));
	EXPECT_FALSE(dolphin::Arrived({100, 100}, {100 + 13000, 100 + 13000}, 18000));
}

TEST(ScriptDolphin, AStepGoesTheSpeedTowardsTheDestination)
{
	// Along x the whole speed goes into x
	const auto east = dolphin::StepTowards({0, 0}, {1000000, 0}, 18000);
	EXPECT_FALSE(east.arrived);
	EXPECT_EQ(east.position.x, 18000);
	EXPECT_EQ(east.position.y, 0);
	const auto north = dolphin::StepTowards({0, 0}, {0, 1000000}, 18000);
	EXPECT_EQ(north.position.x, 0);
	EXPECT_EQ(north.position.y, 18000);
	// Each sixteenth of the speed is cut before the step
	const auto odd = dolphin::StepTowards({0, 0}, {1000000, 0}, 18015);
	EXPECT_EQ(odd.position.x, 18000);
}

TEST(ScriptDolphin, AStepNearTheDestinationEndsOnIt)
{
	const auto step = dolphin::StepTowards({0, 0}, {10000, 5000}, 18000);
	EXPECT_TRUE(step.arrived);
	EXPECT_EQ(step.position, glm::ivec2(10000, 5000));
}

TEST(ScriptDolphin, OnItsTailTheDolphinFacesAwayFromThePlace)
{
	const float swim = dolphin::Facing({0, 0}, {0, 100000}, Move::Swim);
	const float tail = dolphin::Facing({0, 0}, {0, 100000}, Move::OnTail);
	EXPECT_NEAR(tail - swim, 3.14159274f, 1e-6f);
	EXPECT_NEAR(dolphin::DrawnAngle(swim) - swim, 1.57079637f, 1e-6f);
}

TEST(ScriptDolphin, TheClipsOfTheHeadBobAndTheTurnPlayByTheClock)
{
	EXPECT_FALSE(dolphin::PlaysBySpeed(Move::HeadBob));
	EXPECT_FALSE(dolphin::PlaysBySpeed(Move::TurnRound));
	EXPECT_TRUE(dolphin::PlaysBySpeed(Move::Swim));
	EXPECT_TRUE(dolphin::PlaysBySpeed(Move::Glide));
	EXPECT_TRUE(dolphin::PlaysBySpeed(Move::OnTail));
	EXPECT_TRUE(dolphin::PlaysBySpeed(Move::Somersault));
	EXPECT_TRUE(dolphin::Travels(Move::Somersault));
	EXPECT_FALSE(dolphin::Travels(Move::Glide));
}

TEST(ScriptDolphin, InWhiteLightTheModelShowsItsOwnGrey)
{
	constexpr uint32_t k_White = 255;
	constexpr uint32_t k_ModelGrey = 0x7F;
	for (const uint32_t shift : {0u, 8u, 16u})
	{
		EXPECT_EQ((k_White * ((dolphin::k_DrawnColour >> shift) & 0xFFu)) / 256u, k_ModelGrey);
	}
}
