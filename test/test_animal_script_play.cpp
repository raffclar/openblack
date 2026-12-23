/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <limits>

#include <gtest/gtest.h>

#include "Animals/AnimalScriptPlay.h"
#include "ECS/VillagerScriptRules.h"

using namespace openblack;
namespace play = openblack::animals::script_play;
namespace villager_rules = openblack::ecs::villager_script_rules;

TEST(AnimalScriptPlay, EachTurnOfTheStateCountsOnePlay)
{
	const auto first = play::StepPlay(3);
	EXPECT_EQ(first.playsLeft, 2U);
	EXPECT_EQ(first.then, play::Next::PlayAgain);
	const auto last = play::StepPlay(1);
	EXPECT_EQ(last.playsLeft, 0U);
	EXPECT_EQ(last.then, play::Next::InScript);
}

TEST(AnimalScriptPlay, NoPlaysLeftDoesNothing)
{
	const auto step = play::StepPlay(0);
	EXPECT_EQ(step.playsLeft, 0U);
	EXPECT_FALSE(step.then.has_value());
}

TEST(AnimalScriptPlay, MinusOnePlaysDoesNotEnd)
{
	// The script gives -1, which becomes the largest count
	const auto step = play::StepPlay(std::numeric_limits<uint32_t>::max());
	EXPECT_EQ(step.then, play::Next::PlayAgain);
}

TEST(AnimalScriptPlay, AClipThatDoesNotLoopStartsAgain)
{
	EXPECT_TRUE(play::RestartsClip(false, 1));
	EXPECT_FALSE(play::RestartsClip(false, 0));
	EXPECT_FALSE(play::RestartsClip(true, 5));
}

TEST(AnimalScriptPlay, TheBaseGameAsksForTheScriptsHands)
{
	const auto rule = play::PlayedRuleOf(edition::Edition::Base);
	EXPECT_TRUE(play::HasPlayed(rule, {.endsInScript = true}));
	EXPECT_FALSE(play::HasPlayed(rule, {}));
	// A wait for a clip into the script's hands does not matter
	EXPECT_TRUE(play::HasPlayed(rule, {.waitsForClip = true, .endsInScript = true}));
}

TEST(AnimalScriptPlay, CreatureIsleAsksForTheEndOfTheClip)
{
	const auto rule = play::PlayedRuleOf(edition::Edition::CreatureIsle);
	EXPECT_FALSE(play::HasPlayed(rule, {.waitsForClip = true, .endsInScript = true}));
	EXPECT_FALSE(play::HasPlayed(rule, {.playsForScript = true, .playsLeft = 2}));
	EXPECT_TRUE(play::HasPlayed(rule, {.playsForScript = true, .playsLeft = 0}));
	// An animal in another state has played, also when it is not in the script's hands
	EXPECT_TRUE(play::HasPlayed(rule, {}));
}

TEST(VillagerScriptEditionRules, TheBaseGameKeepsItsRules)
{
	const auto rules = villager_rules::EditionRulesOf(edition::Edition::Base);
	EXPECT_FALSE(rules.keepsWorkOnScriptChange);
	EXPECT_FALSE(villager_rules::RestartsClipForPlay(rules, false, 3));
}

TEST(VillagerScriptEditionRules, CreatureIsleStartsAClipAgainForEachPlay)
{
	const auto rules = villager_rules::EditionRulesOf(edition::Edition::CreatureIsle);
	EXPECT_TRUE(rules.keepsWorkOnScriptChange);
	EXPECT_TRUE(villager_rules::RestartsClipForPlay(rules, false, 1));
	EXPECT_FALSE(villager_rules::RestartsClipForPlay(rules, false, 0));
	EXPECT_FALSE(villager_rules::RestartsClipForPlay(rules, true, 1));
}

TEST(AnimalScriptPlay, InCreatureIsleAnAnimalThatAScriptControlsHasNoNeedsTurn)
{
	using namespace openblack::animals::script_play;
	EXPECT_TRUE(SeesToNeeds(NeedsRuleOf(openblack::edition::Edition::Base), true));
	EXPECT_TRUE(SeesToNeeds(NeedsRuleOf(openblack::edition::Edition::Base), false));
	EXPECT_FALSE(SeesToNeeds(NeedsRuleOf(openblack::edition::Edition::CreatureIsle), true));
	EXPECT_TRUE(SeesToNeeds(NeedsRuleOf(openblack::edition::Edition::CreatureIsle), false));
}
