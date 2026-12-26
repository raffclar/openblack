/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <string_view>

#include <gtest/gtest.h>

#include "Creature/CreaturePlanActions.h"

using namespace openblack;

namespace
{
// The dance actions that the dance skill lets a creature do
constexpr std::array<std::string_view, 10> k_DanceActions {
    "DanceWithVillagers",
    "PracticeDance",
    "DanceOutsideWorshipSite",
    "DanceAroundArtefact",
    "PlayGameWithVillagers",
    "DanceOnYourOwnByTheSea",
    "DancePlayfullyWithVillagersWatch",
    "DancePlayfullyWithVillagersParti",
    "TellVillagersAStory",
    "DanceAmorouslyWithVillagers",
};

// The fish actions that the fishing skill lets a creature do
constexpr std::array<std::string_view, 4> k_FishActions {
    "FishAndEat",
    "GiveFishToStoragePit",
    "TakeFishHome",
    "PutFishByWorshipSite",
};

// The actions that the scripts of the game force a creature to do
constexpr std::array<std::string_view, 28> k_ScriptActions {
    "LookAtHand",
    "EatAlive",
    "StompAndEat",
    "Hurl",
    "SleepAtHome",
    "ExamineByLooking",
    "Fight",
    "RaiseTotemPole",
    "SmileAtFriend",
    "PutDown",
    "SleepByObject",
    "SitDown",
    "LookAtCamera",
    "WaveAtPlayer",
    "WaveAtObject",
    "CastFireballPU1",
    "CastLightningBoltPU1",
    "CastHealSpellPU1",
    "CastMakeCreatureItchy",
    "EatFromFoodPile",
    "BeIdle",
    "PointAtObject",
    "PointAtCamera",
    "BeFrightenedOnTheSpot",
    "Fart",
    "LookButDontApproach",
    "LookForever",
    "DiePermanently",
};

// The actions that nothing in the game starts: no desire list, no copy of a deed, no script and no part of the game
// itself. The creature must not do them. In Creature Isle the scripts and the towns start HelpBuildHouse. Its agenda of
// the base game has no steps (test_creature_build_help). In Creature Isle the scripts also start HurlObjectInHand.
constexpr std::array<std::string_view, 14> k_ActionsThatNeverStart {
    "PutOutFire", "DestroyAggressor", "SleepAtPos",    "RunToObject", "BuildHome",     "RunAwayFromPos", "WatchTelly",
    "StealSpell", "StealScaffolding", "SteaSpellSeed", "StealAnimal", "StealVillager", "CastTeleport",   "CastTeleportAndUseIt",
};

// The actions of the hand on the held thing that the scripts of Creature Isle force
constexpr std::array<std::string_view, 3> k_HeldThingActions {
    "ExamineObjectInHand",
    "StrokeObjectInHand",
    "HurlObjectInHand",
};

// The gesture actions. No desire and no shipped script starts them, but a script that forces one gets the drawing of
// the circle.
constexpr std::array<std::string_view, 12> k_GestureActions {
    "GestureFullCircle", "GestureStar",    "GestureSpiral", "GestureSquareWave", "GestureScribble", "GestureSquare",
    "GestureTriangle",   "GestureS-Shape", "GestureV-Ball", "GestureMoon",       "GestureHeart",    "GestureBowTie",
};
} // namespace

TEST(CreatureActionCoverage, EveryDanceAndFishActionHasSteps)
{
	for (const auto action : k_DanceActions)
	{
		EXPECT_NE(creature_plan_actions::For(action), nullptr) << action;
	}
	for (const auto action : k_FishActions)
	{
		EXPECT_NE(creature_plan_actions::For(action), nullptr) << action;
	}
}

TEST(CreatureActionCoverage, EveryActionThatAScriptForcesHasSteps)
{
	for (const auto action : k_ScriptActions)
	{
		EXPECT_NE(creature_plan_actions::For(action), nullptr) << action;
	}
	EXPECT_NE(creature_plan_actions::For("DeadForever"), nullptr);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureActionCoverage, TheTwoCastsOfCreatureIsleAreCastsOnACreature)
{
	for (const std::string_view action : {"CastAntiSpell", "CastFastSpell"})
	{
		const auto* executor = creature_plan_actions::For(action);
		ASSERT_NE(executor, nullptr) << action;
		EXPECT_EQ(executor->target, creature_plan_actions::Target::Creature) << action;
		EXPECT_EQ(executor->build, creature_plan_actions::Build::CastPlayful) << action;
		EXPECT_TRUE(creature_plan_actions::IsCast(*executor)) << action;
	}
}

TEST(CreatureActionCoverage, EachActionOnTheHeldThingThatAScriptForcesHasSteps)
{
	for (const auto action : k_HeldThingActions)
	{
		EXPECT_NE(creature_plan_actions::For(action), nullptr) << action;
	}
}

TEST(CreatureActionCoverage, ActionsThatNothingStartsHaveNoSteps)
{
	for (const auto action : k_ActionsThatNeverStart)
	{
		EXPECT_EQ(creature_plan_actions::For(action), nullptr) << action;
	}
}

// The casts that only Creature Isle has have the steps of the casts of the other creature spells. They take any creature,
// also a creature in a fight.
TEST(CreatureActionCoverage, TheCastsOfCreatureIsleAreAsTheOtherCastsOnACreature)
{
	const auto* freeze = creature_plan_actions::For("CastMakeCreatureFreeze");
	ASSERT_NE(freeze, nullptr);
	for (const auto* const action : {"CastAntiSpell", "CastFastSpell"})
	{
		const auto* executor = creature_plan_actions::For(action);
		ASSERT_NE(executor, nullptr) << action;
		EXPECT_EQ(executor->build, freeze->build) << action;
		EXPECT_EQ(executor->target, creature_plan_actions::Target::Creature) << action;
	}
}

TEST(CreatureActionCoverage, EveryGestureActionHasTheStepsOfTheCircle)
{
	for (const auto action : k_GestureActions)
	{
		const auto* executor = creature_plan_actions::For(action);
		ASSERT_NE(executor, nullptr) << action;
		EXPECT_EQ(executor->build, creature_plan_actions::Build::Gesture) << action;
		EXPECT_EQ(executor->target, creature_plan_actions::Target::None) << action;
	}
}
