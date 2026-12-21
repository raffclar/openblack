/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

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

TEST(IsleNativeRules, MouseDownGivesTwoForTheRightButton)
{

	EXPECT_EQ(MouseDownValue(1U, true), 1U);
	EXPECT_EQ(MouseDownValue(4U, true), 0U);
	EXPECT_EQ(MouseDownValue(4U, false), 2U);
	EXPECT_EQ(MouseDownValue(1U, false), 0U);
	// The middle button counts for neither
	EXPECT_EQ(MouseDownValue(2U, true), 0U);
	EXPECT_EQ(MouseDownValue(2U, false), 0U);
}

TEST(IsleNativeRules, TheCursorGivesItsPlaceOverTheSizeOfTheWindow)
{
	EXPECT_FLOAT_EQ(PointerShare(0, 800), 0.0f);
	EXPECT_FLOAT_EQ(PointerShare(400, 800), 0.5f);
	EXPECT_FLOAT_EQ(PointerShare(800, 800), 1.0f);
	EXPECT_FLOAT_EQ(PointerShare(150, 600), 0.25f);
	// A window of no size gives 0
	EXPECT_FLOAT_EQ(PointerShare(10, 0), 0.0f);
}

TEST(IsleNativeRules, AGrownCreatureNeedsTheTimesOfItsSpeciesRoundedDown)
{

	EXPECT_FLOAT_EQ(IsleMiracleSightingsNeeded({.miracle = 1, .timesToSee = 10, .speciesMultiplier = 0.75f}), 7.0f);
	EXPECT_FLOAT_EQ(IsleMiracleSightingsNeeded({.miracle = 1, .timesToSee = 10, .speciesMultiplier = 1.5f}), 15.0f);
}

TEST(IsleNativeRules, ATykeNeedsThirtyPercentOfAMiracleWithNoMiracleBeforeIt)
{

	// The species does not count for a tyke
	EXPECT_FLOAT_EQ(IsleMiracleSightingsNeeded({.miracle = 1, .timesToSee = 25, .speciesMultiplier = 2.0f, .tyke = true}),
	                7.0f);
	// A power-up needs all of the times to see
	EXPECT_FLOAT_EQ(IsleMiracleSightingsNeeded(
	                    {.miracle = 2, .timesToSee = 25, .speciesMultiplier = 2.0f, .tyke = true, .needsAnotherMiracle = true}),
	                25.0f);
}

TEST(IsleNativeRules, AMiraclePastTheTableNeedsNoSightings)
{

	EXPECT_FLOAT_EQ(IsleMiracleSightingsNeeded({.miracle = 44, .timesToSee = 10}), 0.0f);
	EXPECT_FLOAT_EQ(IsleMiracleSightingsNeeded({.miracle = 43, .timesToSee = 10}), 10.0f);
}

TEST(IsleNativeRules, TheSpellSkillIsTheShareOfTheSightingsAtMostOne)
{

	EXPECT_FLOAT_EQ(SpellSkill(3, 12.0f), 0.25f);
	EXPECT_FLOAT_EQ(SpellSkill(30, 12.0f), 1.0f);
	EXPECT_FLOAT_EQ(SpellSkill(0, 12.0f), 0.0f);
	// No sightings needed: a sighting gives 1, and none gives the result of zero over zero
	EXPECT_FLOAT_EQ(SpellSkill(2, 0.0f), 1.0f);
	EXPECT_TRUE(std::isnan(SpellSkill(0, 0.0f)));
}

TEST(IsleNativeRules, TheLightbulbShowsOnlyAfterMoreThanAHundredTurns)
{

	EXPECT_FALSE(LightbulbShows(100, 0));
	EXPECT_TRUE(LightbulbShows(101, 0));
	EXPECT_FALSE(LightbulbShows(250, 150));
	// A turn before the last one counts as a long time after it
	EXPECT_TRUE(LightbulbShows(10, 20));
}

TEST(IsleNativeRules, TheLightbulbTextIsAPercentWithNoFraction)
{

	EXPECT_EQ(LightbulbText(0.25f), "25%");
	EXPECT_EQ(LightbulbText(1.0f), "100%");
	EXPECT_EQ(LightbulbText(0.0f), "0%");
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
