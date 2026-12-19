/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <numbers>

#include <gtest/gtest.h>

#include "ECS/DojoPlinthRules.h"

using namespace openblack::dojo_plinths;

TEST(DojoPlinths, APlinthNumberStaysInTheRangeOfTheEighteenPlinths)
{
	EXPECT_EQ(PlinthOf(-3), 0u);
	EXPECT_EQ(PlinthOf(0), 0u);
	EXPECT_EQ(PlinthOf(7), 7u);
	EXPECT_EQ(PlinthOf(17), 17u);
	EXPECT_EQ(PlinthOf(40), 17u);
}

TEST(DojoPlinths, EachPlinthHasItsOwnModel)
{
	EXPECT_EQ(k_PackModels.size(), k_PlinthCount);
	EXPECT_EQ(k_PackModels[0], 13u);
	EXPECT_EQ(k_PackModels[7], 9u);
	EXPECT_EQ(k_PackModels[17], 16u);
}

TEST(DojoPlinths, APlinthThatDoesNotRiseStaysDown)
{
	EXPECT_EQ(Rise(0.0f, 1000), 0.0f);
}

TEST(DojoPlinths, APlinthRisesInThreeSecondsOfGameTime)
{
	float rise = k_StartRise;
	rise = Rise(rise, 1500);
	EXPECT_NEAR(rise, 0.5f, 0.001f);
	rise = Rise(rise, 1500);
	EXPECT_EQ(rise, 1.0f);
	EXPECT_EQ(Rise(rise, 100), 1.0f);
}

TEST(DojoPlinths, APausedGameDoesNotMoveThePlinth)
{
	EXPECT_EQ(Rise(0.25f, 0), 0.25f);
}

TEST(DojoPlinths, APlinthGoesUpFromBelowTheGround)
{
	EXPECT_FLOAT_EQ(HeightOf(0.0f, 1.0f), -7.0f);
	EXPECT_FLOAT_EQ(HeightOf(1.0f, 1.0f), 4.0f);
	EXPECT_FLOAT_EQ(HeightOf(1.0f, 2.0f), 8.0f);
}

TEST(DojoPlinths, ThePlinthsMakeACircleAroundTheDojo)
{
	EXPECT_FLOAT_EQ(AngleOf(0), 0.0f);
	EXPECT_NEAR(AngleOf(9), std::numbers::pi_v<float>, 0.0001f);
	EXPECT_NEAR(HeadingOf(1.0f, 0), 1.0f - (std::numbers::pi_v<float> / 2.0f), 0.0001f);
}
