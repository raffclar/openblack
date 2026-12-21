/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ScriptHeaders/IsleNativeRules.h"

using namespace openblack::script::isle_native_rules;

TEST(IsleNativeRules, AScoreboardKeepsTheWholePartOfTheScore)
{
	EXPECT_EQ(ScoreboardScore(0.0f), 0);
	EXPECT_EQ(ScoreboardScore(150.0f), 150);
	EXPECT_EQ(ScoreboardScore(899.9f), 899);
}

TEST(IsleNativeRules, AScoreboardScoreIsNeverBelowMinusOne)
{
	EXPECT_EQ(ScoreboardScore(-1.0f), -1);
	EXPECT_EQ(ScoreboardScore(-0.5f), 0);
	EXPECT_EQ(ScoreboardScore(-20.0f), k_LowestScore);
}

TEST(IsleNativeRules, TheFireRadiusIsMeasuredAcrossTheGround)
{
	const glm::vec3 point {10.0f, 0.0f, 10.0f};
	// The height does not count
	EXPECT_TRUE(InFireRadius(point, {10.0f, 500.0f, 15.0f}, 10.0f));
	EXPECT_TRUE(InFireRadius(point, {13.0f, 0.0f, 14.0f}, 5.1f));
	EXPECT_FALSE(InFireRadius(point, {13.0f, 0.0f, 14.0f}, 4.9f));
	EXPECT_FALSE(InFireRadius(point, {30.0f, 0.0f, 10.0f}, 10.0f));
}

TEST(IsleNativeRules, TheFragmentRadiusIsASphere)
{
	const glm::vec3 point {10.0f, 0.0f, 10.0f};
	// The height counts
	EXPECT_FALSE(InFragmentRadius(point, {10.0f, 500.0f, 15.0f}, 10.0f));
	EXPECT_TRUE(InFragmentRadius(point, {10.0f, 6.0f, 10.0f}, 10.0f));
	// A piece at exactly the radius is in it
	EXPECT_TRUE(InFragmentRadius(point, {13.0f, 0.0f, 14.0f}, 5.0f));
	EXPECT_FALSE(InFragmentRadius(point, {13.0f, 0.0f, 14.0f}, 4.9f));
}
