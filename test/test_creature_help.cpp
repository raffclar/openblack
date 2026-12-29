/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <gtest/gtest.h>

#include "Creature/CreatureHelp.h"

using namespace openblack::creature_help;
using openblack::creature_desires::Desire;

namespace
{
constexpr uint32_t k_Tps = 10;

Message Of(Kind kind, uint32_t parameter = 0, bool forced = false)
{
	return {.kind = kind, .parameter = parameter, .forced = forced};
}
} // namespace

TEST(CreatureHelp, TextsAreTheGamesOwnNumbers)
{
	EXPECT_EQ(Text(Kind::PhysicalProblem, 0), 868u);
	EXPECT_EQ(Text(Kind::PhysicalProblem, 7), 875u);
	EXPECT_EQ(Text(Kind::LessonIncreaseSource, 0), 462u);
	EXPECT_EQ(Text(Kind::CurrentDesire, 1), 625u);
	EXPECT_EQ(Text(Kind::Tutorial, 11), 1095u);
	EXPECT_EQ(Text(Kind::FailureExplanation, k_PulledAway), 1103u);
	EXPECT_EQ(Text(Kind::FailureExplanation, k_Inaccessible), 1099u);
	EXPECT_EQ(Text(Kind::MiscellaneousStacked, 3), 1108u);
	// The thing too big to handle has a text of its own
	EXPECT_EQ(Text(Kind::MiscellaneousStacked, k_TooBigToHandle), k_TooBigToHandleText);
	// Skill 0 isn't told of, and a miracle has its own texts
	EXPECT_FALSE(Text(Kind::LessonNormalAction, 0).has_value());
	EXPECT_EQ(Text(Kind::LessonNormalAction, 4), 880u);
	EXPECT_FALSE(Text(Kind::LessonMagicAction, 3).has_value());
	EXPECT_EQ(Text(Kind::LessonMagicAction, 3, 905u), 905u);
	EXPECT_FALSE(Text(Kind::StageLearnToEat, 0).has_value());
}

TEST(CreatureHelp, StageMessagesStartTheirLessons)
{
	EXPECT_FALSE(StageScript(Kind::StageInitial, 1).has_value());
	EXPECT_EQ(StageScript(Kind::StageLearnToEat, 1), "CreatureDevLearnToEat");
	EXPECT_EQ(StageScript(Kind::StageLeashGoodAndEvil, 2), "CreatureDevLeashGoodAndEvil");
	EXPECT_EQ(StageScript(Kind::StageFullyMature, 1), "TheStorm");
	EXPECT_FALSE(StageScript(Kind::StageFullyMature, 2).has_value());
	EXPECT_FALSE(StageScript(Kind::CurrentDesire, 1).has_value());
}

TEST(CreatureHelp, EachStageHasItsMessage)
{
	EXPECT_EQ(StageMessage(0), Kind::StageInitial);
	EXPECT_EQ(StageMessage(1), Kind::StageLearnToEat);
	EXPECT_EQ(StageMessage(12), Kind::StageLeashGoodAndEvil);
	EXPECT_EQ(StageMessage(13), Kind::StageFullyMature);
	EXPECT_EQ(StageMessage(20), Kind::StageFullyMature);
}

TEST(CreatureHelp, OnlyAGrownUpCreatureOfThePlayersGivesHelp)
{
	Situation situation;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Tell);
	situation.stage = 12;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Drop);
	// The stage messages don't wait for it to grow up
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), situation, false), Outcome::Tell);
	situation.stage = k_HelpStage;
	situation.playersCreature = false;
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), situation, false), Outcome::Drop);
	situation.playersCreature = true;
	situation.insideTemple = true;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Drop);
}

TEST(CreatureHelp, TheOptionTurnsAllButTheStagesOff)
{
	Situation situation;
	situation.helpOn = false;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::StagePunishment), situation, false), Outcome::Tell);
}

TEST(CreatureHelp, HeldBackMessagesWaitIfTheirKindStacks)
{
	Situation situation;
	situation.dialogueTaken = true;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Stack);
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire), situation, false), Outcome::Drop);
	situation.dialogueTaken = false;
	situation.inDevelopmentScript = true;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Stack);
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), situation, false), Outcome::Tell);
	situation.inDevelopmentScript = false;
	situation.raisedThisTurn = true;
	EXPECT_EQ(Decide(Of(Kind::MessedUpAction), situation, false), Outcome::Stack);
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), situation, false), Outcome::Tell);
	situation.raisedThisTurn = false;
	situation.handOnCreature = true;
	EXPECT_EQ(Decide(Of(Kind::Tutorial), situation, false), Outcome::Stack);
	// Forced, the hand on it doesn't hold it back
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire, 0, true), situation, false), Outcome::Tell);
}

TEST(CreatureHelp, AsleepOrDyingNothingButForcedHelp)
{
	Situation situation;
	situation.outOrAsleep = true;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire, 0, true), situation, false), Outcome::Tell);
	// A stage message is not held back
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), situation, false), Outcome::Tell);
}

TEST(CreatureHelp, OnlyThePlansToDieAndToSleepHoldBackHelp)
{
	EXPECT_TRUE(PlanHoldsBackHelp("Die"));
	EXPECT_TRUE(PlanHoldsBackHelp("SleepAtHome"));
	EXPECT_TRUE(PlanHoldsBackHelp("SleepByObject"));
	EXPECT_TRUE(PlanHoldsBackHelp("SleepAtPos"));
	// The creature that sleeps on the spot, or with a friend, still gets help
	EXPECT_FALSE(PlanHoldsBackHelp("SleepOnTheSpot"));
	EXPECT_FALSE(PlanHoldsBackHelp("SleepWithFriend"));
	EXPECT_FALSE(PlanHoldsBackHelp("DeadForever"));
	EXPECT_FALSE(PlanHoldsBackHelp("MoveToPos"));
}

TEST(CreatureHelp, SomeKindsOnlyWithTheCreatureInView)
{
	Situation situation;
	situation.inView = false;
	EXPECT_EQ(Decide(Of(Kind::FailureExplanation, k_Inaccessible), situation, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::Tutorial), situation, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, false), Outcome::Tell);
}

TEST(CreatureHelp, ToldLatelyWaitsOrGoes)
{
	const Situation situation;
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), situation, true), Outcome::Stack);
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire), situation, true), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire, 0, true), situation, true), Outcome::Tell);
}

TEST(CreatureHelp, AMessageIsToldAgainAfterAMinute)
{
	Memory memory;
	EXPECT_FALSE(ToldLately(memory, Kind::PhysicalProblem, 2, 1000, k_Tps));
	MarkTold(memory, Kind::PhysicalProblem, 2, 1000);
	EXPECT_TRUE(ToldLately(memory, Kind::PhysicalProblem, 2, 1599, k_Tps));
	EXPECT_FALSE(ToldLately(memory, Kind::PhysicalProblem, 2, 1600, k_Tps));
	// Another parameter is another message
	EXPECT_FALSE(ToldLately(memory, Kind::PhysicalProblem, 4, 1001, k_Tps));
}

TEST(CreatureHelp, WhatItWantsIsToldAgainAfterFiveSeconds)
{
	Memory memory;
	MarkTold(memory, Kind::CurrentDesire, 4, 500);
	EXPECT_TRUE(ToldLately(memory, Kind::CurrentDesire, 4, 549, k_Tps));
	EXPECT_FALSE(ToldLately(memory, Kind::CurrentDesire, 4, 550, k_Tps));
}

TEST(CreatureHelp, TheStackTellsInKindOrderAndForgetsWhatItRaised)
{
	Memory memory;
	Stack(memory, Of(Kind::MessedUpAction, 1), 100, k_Tps);
	Stack(memory, Of(Kind::PhysicalProblem, 4), 100, k_Tps);
	Stack(memory, Of(Kind::PhysicalProblem, 6), 100, k_Tps);
	auto first = FirstWaiting(memory);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(first->kind, Kind::PhysicalProblem);
	EXPECT_EQ(memory.entries.at(static_cast<size_t>(first->kind)).at(first->index).parameter, 4u);
	Settle(memory, *first, 101);
	first = FirstWaiting(memory);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(memory.entries.at(static_cast<size_t>(first->kind)).at(first->index).parameter, 6u);
	Settle(memory, *first, 102);
	first = FirstWaiting(memory);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(first->kind, Kind::MessedUpAction);
	Settle(memory, *first, 103);
	EXPECT_FALSE(FirstWaiting(memory).has_value());
	// A settled message counts as told
	EXPECT_TRUE(ToldLately(memory, Kind::PhysicalProblem, 4, 200, k_Tps));
}

TEST(CreatureHelp, ARecentMessageDoesNotStackAgain)
{
	Memory memory;
	MarkTold(memory, Kind::PhysicalProblem, 4, 1000);
	Stack(memory, Of(Kind::PhysicalProblem, 4), 1600, k_Tps);
	EXPECT_FALSE(FirstWaiting(memory).has_value());
	Stack(memory, Of(Kind::PhysicalProblem, 4), 1610, k_Tps);
	EXPECT_TRUE(FirstWaiting(memory).has_value());
}

TEST(CreatureHelp, BodyProblemsEveryTwoMinutesInTheirOrder)
{
	const BodyThresholds thresholds;
	EXPECT_FALSE(BodyProblemNow({.energy = 0.1f}, thresholds, 120).has_value());
	EXPECT_EQ(BodyProblemNow({.energy = 0.1f}, thresholds, 121), BodyProblem::LowEnergy);
	EXPECT_EQ(BodyProblemNow({.life = 0.4f}, thresholds, 121), BodyProblem::Hurt);
	EXPECT_EQ(BodyProblemNow({.exhaustion = 0.9f}, thresholds, 121), BodyProblem::Tired);
	EXPECT_EQ(BodyProblemNow({.dehydration = 0.6f}, thresholds, 121), BodyProblem::Thirsty);
	EXPECT_EQ(BodyProblemNow({.energy = 0.4f, .life = 0.1f}, thresholds, 121), BodyProblem::LowEnergy);
	EXPECT_FALSE(BodyProblemNow({}, thresholds, 121).has_value());
}

TEST(CreatureHelp, FaintingSaysWhy)
{
	EXPECT_EQ(FaintingProblem({.life = 0.0f}), BodyProblem::BadlyHurt);
	EXPECT_EQ(FaintingProblem({.energy = 0.0f}), BodyProblem::VeryLowEnergy);
	EXPECT_EQ(FaintingProblem({.exhaustion = 1.0f}), BodyProblem::VeryTired);
	EXPECT_FALSE(FaintingProblem({}).has_value());
}

TEST(CreatureHelp, TheHandOverItBuildsUpSlowly)
{
	float handOver = 0.0f;
	int turns = 0;
	while (handOver < k_HandOverToTell)
	{
		handOver = NextHandOver(handOver, true);
		++turns;
	}
	// 1 - 0.9^n reaches a quarter on the third turn
	EXPECT_EQ(turns, 3);
	EXPECT_LT(NextHandOver(handOver, false), handOver);
}

TEST(CreatureHelp, PromptsTakeTurnsOldestFirst)
{
	Memory memory;
	const auto applies = TutorialApplies({.stage = 13});
	EXPECT_TRUE(applies.at(0));
	EXPECT_FALSE(applies.at(static_cast<size_t>(Prompt::Unleash)));
	EXPECT_FALSE(applies.at(static_cast<size_t>(Prompt::DropAtFeet)));
	// Two minutes must pass since the last prompt
	EXPECT_FALSE(TutorialNow(memory, applies, 1200, k_Tps, 120.0f).has_value());
	EXPECT_EQ(TutorialNow(memory, applies, 1210, k_Tps, 120.0f), 0u);
	memory.tutorialTurn = 1210;
	memory.tutorialToldTurn.at(0) = 1210;
	// Next, the first never told
	EXPECT_EQ(TutorialNow(memory, applies, 2420, k_Tps, 120.0f), 1u);
	memory.tutorialDone.at(1) = true;
	EXPECT_EQ(TutorialNow(memory, applies, 2420, k_Tps, 120.0f), 2u);
}

TEST(CreatureHelp, PromptConditions)
{
	const auto young = TutorialApplies({.stage = 2});
	EXPECT_FALSE(young.at(static_cast<size_t>(Prompt::Run)));
	const auto busy = TutorialApplies({.stage = 13, .wantsToBuildHome = true, .carrying = true});
	EXPECT_TRUE(busy.at(static_cast<size_t>(Prompt::MoreRocks)));
	EXPECT_TRUE(busy.at(static_cast<size_t>(Prompt::DropRocksAtHome)));
	EXPECT_TRUE(busy.at(static_cast<size_t>(Prompt::DropAtFeet)));
	EXPECT_TRUE(busy.at(static_cast<size_t>(Prompt::StrokeToEat)));
	EXPECT_FALSE(busy.at(static_cast<size_t>(Prompt::Drink)));
}

TEST(CreatureHelp, TheCameraMustLookAtTheCreature)
{
	const glm::vec3 origin {0.0f, 0.0f, 0.0f};
	const glm::vec3 focus {0.0f, 0.0f, 100.0f};
	EXPECT_TRUE(LooksAt(origin, focus, {0.0f, 0.0f, 50.0f}));
	EXPECT_FALSE(LooksAt(origin, focus, {0.0f, 0.0f, 400.0f}));
	// About 46.7 degrees off the view either way
	EXPECT_TRUE(LooksAt(origin, focus, {std::tan(0.80f) * 50.0f, 0.0f, 50.0f}));
	EXPECT_FALSE(LooksAt(origin, focus, {std::tan(0.83f) * 50.0f, 0.0f, 50.0f}));
	EXPECT_FALSE(LooksAt(origin, focus, {0.0f, 0.0f, -50.0f}));
}

TEST(CreatureHelp, TheDominantDesireIsTheFirstGreatestActive)
{
	const std::array values {0.2f, 0.7f, 0.7f, 0.9f};
	const std::array active {true, true, true, false};
	EXPECT_EQ(DominantDesire(values, active), 1u);
	const std::array none {0.0f, 0.0f};
	const std::array on {true, true};
	EXPECT_EQ(DominantDesire(none, on), 0u);
}

TEST(CreatureHelp, TheHandsHoldShowsTheCreditedDesireElseThePlans)
{
	// What it did lately comes first
	EXPECT_EQ(DesireShownOnHold(Desire::Hunger, Desire::Poo), Desire::Hunger);
	// Else what its plan serves
	EXPECT_EQ(DesireShownOnHold(std::nullopt, Desire::Poo), Desire::Poo);
	// A desire with no way of being shown is neither shown nor told of, even with a plan's that could be
	EXPECT_FALSE(DesireShownOnHold(Desire::BuildHome, Desire::Poo).has_value());
	EXPECT_FALSE(DesireShownOnHold(std::nullopt, std::nullopt).has_value());
}

TEST(CreatureHelp, TellingWhatItWantsMarksTheMind)
{
	// What it wants: the newest action is seen, and it shows its desire, but not in a network game
	EXPECT_TRUE(MarksOfTelling(Kind::CurrentDesire, false).newestSeen);
	EXPECT_TRUE(MarksOfTelling(Kind::CurrentDesire, false).showsDesire);
	EXPECT_TRUE(MarksOfTelling(Kind::CurrentDesire, true).newestSeen);
	EXPECT_FALSE(MarksOfTelling(Kind::CurrentDesire, true).showsDesire);
	// The message about something off the screen is told in the same way
	EXPECT_TRUE(MarksOfTelling(Kind::SomethingInterestingOffScreen, false).newestSeen);
	EXPECT_TRUE(MarksOfTelling(Kind::SomethingInterestingOffScreen, false).showsDesire);
	// Why it acts: it shows its desire, but the newest action is not marked
	EXPECT_FALSE(MarksOfTelling(Kind::CurrentSource, false).newestSeen);
	EXPECT_TRUE(MarksOfTelling(Kind::CurrentSource, false).showsDesire);
	EXPECT_FALSE(MarksOfTelling(Kind::CurrentSource, true).showsDesire);
	// The other messages do not mark the mind
	EXPECT_FALSE(MarksOfTelling(Kind::Tutorial, false).newestSeen);
	EXPECT_FALSE(MarksOfTelling(Kind::Tutorial, false).showsDesire);
	EXPECT_FALSE(MarksOfTelling(Kind::PhysicalProblem, false).showsDesire);
}

TEST(CreatureHelp, FeedbackTooYoungToLearnFrom)
{
	EXPECT_EQ(TooYoungToLearn(0.5f).kind, Kind::MiscellaneousStacked);
	EXPECT_EQ(TooYoungToLearn(0.5f).parameter, k_StrokedTooYoung);
	EXPECT_EQ(TooYoungToLearn(-0.5f).parameter, k_SlappedTooYoung);
	EXPECT_EQ(Text(Kind::MiscellaneousStacked, k_StrokedTooYoung), 1109u);
}

TEST(CreatureHelp, FeedbackLessonsTellOfTheOpinionOrTheSource)
{
	auto lesson = FeedbackLesson(0.4f, true, Desire::Hunger, 12);
	EXPECT_EQ(lesson.kind, Kind::LessonIncreaseOpinion);
	EXPECT_EQ(lesson.parameter, static_cast<uint32_t>(Desire::Hunger));
	lesson = FeedbackLesson(-0.4f, true, Desire::Hunger, 12);
	EXPECT_EQ(lesson.kind, Kind::LessonDecreaseOpinion);
	lesson = FeedbackLesson(0.4f, false, Desire::Hunger, 12);
	EXPECT_EQ(lesson.kind, Kind::LessonIncreaseSource);
	EXPECT_EQ(lesson.parameter, 12u);
	EXPECT_EQ(FeedbackLesson(-0.4f, false, Desire::Hunger, 12).kind, Kind::LessonDecreaseSource);
	EXPECT_EQ(Text(Kind::LessonDecreaseSource, 12), 535u);
	EXPECT_TRUE(IsFeedbackLesson(FeedbackLesson(-0.4f, true, Desire::Hunger, 12).kind));
	EXPECT_FALSE(IsFeedbackLesson(Kind::LessonNormalAction));
}

TEST(CreatureHelp, AMoveToAStageClearsTheValueThatTheHelpKeepsForIt)
{
	Memory memory;
	EXPECT_EQ(memory.clearedAtStage, 0u);
	memory.clearedAtStage = 7;
	memory.handOver = 0.5f;
	MovedToStage(memory);
	EXPECT_EQ(memory.clearedAtStage, 0u);
	// Nothing else changes
	EXPECT_EQ(memory.handOver, 0.5f);
}

TEST(CreatureHelp, AScriptMakesTheHelpForgetEveryMessageWaitingOrTold)
{
	Memory memory;
	MarkTold(memory, Kind::PhysicalProblem, 2, 100);
	Stack(memory, Of(Kind::CurrentDesire, 1), 100, k_Tps);
	memory.tutorialDone[3] = true;
	memory.tutorialToldTurn[3] = 90;
	memory.physicalProblemTurn = 100;
	memory.handOver = 0.5f;
	ASSERT_TRUE(ToldLately(memory, Kind::PhysicalProblem, 2, 110, k_Tps));
	ASSERT_TRUE(FirstWaiting(memory).has_value());
	ForgetMessages(memory);
	for (const auto& entries : memory.entries)
	{
		EXPECT_TRUE(entries.empty());
	}
	EXPECT_FALSE(FirstWaiting(memory).has_value());
	// A message told a short time ago can be told again
	EXPECT_FALSE(ToldLately(memory, Kind::PhysicalProblem, 2, 110, k_Tps));
	// The prompts, the time of the last body message and the hand watch stay
	EXPECT_TRUE(memory.tutorialDone[3]);
	EXPECT_EQ(memory.tutorialToldTurn[3], 90u);
	EXPECT_EQ(memory.physicalProblemTurn, 100u);
	EXPECT_EQ(memory.handOver, 0.5f);
}

TEST(CreatureHelp, TheLessonOfAStrokeWaitsUntilTheHandLetsGo)
{
	// The lesson arrives while the lock of the hand stays on the creature after the release, so it goes on the stack
	Memory memory;
	const auto lesson = Of(Kind::LessonIncreaseSource, 12);
	const Situation held {.handOnCreature = true};
	ASSERT_EQ(Decide(lesson, held, ToldLately(memory, lesson.kind, lesson.parameter, 100, k_Tps)), Outcome::Stack);
	Stack(memory, lesson, 100, k_Tps);

	// The turns of the hold do not raise it again, so it does not settle as told while nobody can hear it
	for (uint32_t turn = 101; turn < 120; ++turn)
	{
		EXPECT_FALSE(WaitingToRaise(memory, true, false).has_value());
	}
	EXPECT_FALSE(WaitingToRaise(memory, false, true).has_value());

	// When the lock ends, the next turn tells it
	const auto waiting = WaitingToRaise(memory, false, false);
	ASSERT_TRUE(waiting.has_value());
	EXPECT_EQ(waiting->kind, Kind::LessonIncreaseSource);
	const auto& entry = memory.entries.at(static_cast<size_t>(waiting->kind)).at(waiting->index);
	EXPECT_EQ(entry.parameter, 12u);
	EXPECT_EQ(Decide(Of(waiting->kind, entry.parameter), Situation {}, ToldLately(memory, waiting->kind, 12, 120, k_Tps)),
	          Outcome::Tell);
}

TEST(CreatureHelp, OnlyCreatureIsleHasQuietRules)
{
	EXPECT_EQ(QuietRulesOf(openblack::edition::Edition::Base), QuietRules {});
	EXPECT_EQ(QuietRulesOf(openblack::edition::Edition::CreatureIsle),
	          (QuietRules {.followsHelpLevel = true, .followsPlan = true, .silentMessages = true}));
}

// In Creature Isle, a player that turns the help off gets no message, also no lesson of a stage and no forced message
TEST(CreatureHelp, ThePlayersHelpLevelStopsEveryMessage)
{
	const Situation off {.playersHelpOff = true};
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), off, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::MiscellaneousStacked, 0, true), off, false), Outcome::Drop);
	// A message that could wait does not wait
	EXPECT_EQ(Decide(Of(Kind::Tutorial), {.playersHelpOff = true, .dialogueTaken = true}, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::StageLearnToEat), {}, false), Outcome::Tell);
}

TEST(CreatureHelp, AForcedMealDoesNotTellWhatTheCreatureWants)
{
	EXPECT_TRUE(IsQuietMeal("EatAlive"));
	EXPECT_TRUE(IsQuietMeal("EatObjectInHand"));
	EXPECT_FALSE(IsQuietMeal("EatFromContainer"));
	EXPECT_FALSE(IsQuietMeal(""));
	const Situation meal {.quietMeal = true};
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire, 4), meal, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire, 4, true), meal, false), Outcome::Drop);
	// The other messages come as usual
	EXPECT_EQ(Decide(Of(Kind::SomethingInterestingOffScreen, 4), meal, false), Outcome::Tell);
	EXPECT_EQ(Decide(Of(Kind::PhysicalProblem), meal, false), Outcome::Tell);
}

TEST(CreatureHelp, AMasterThatIsAngryWithItsTykeGivesNoMessage)
{
	EXPECT_TRUE(IsScold("ShowCreatureYouHateHim"));
	EXPECT_FALSE(IsScold("ShowCreatureYouLikeHim"));
	const Situation scolds {.scoldsTyke = true};
	EXPECT_EQ(Decide(Of(Kind::CurrentDesire, 6), scolds, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::StageLearnToFight), scolds, false), Outcome::Drop);
	EXPECT_EQ(Decide(Of(Kind::MiscellaneousStacked, 0, true), scolds, false), Outcome::Drop);
}

TEST(CreatureHelp, TheMessagesAboutThirstSayNothingInCreatureIsle)
{
	constexpr auto k_Isle = QuietRulesOf(openblack::edition::Edition::CreatureIsle);
	constexpr auto k_Thirst = static_cast<uint32_t>(Desire::Water);
	constexpr auto k_Obey = static_cast<uint32_t>(Desire::ObeyCreature);
	constexpr auto k_ThirstSource = openblack::creature_desires::sources::k_WaterFromDehydration;
	for (const auto kind : {Kind::LessonIncreaseSource, Kind::LessonDecreaseSource})
	{
		EXPECT_TRUE(SaysNothing(kind, k_ThirstSource, k_Isle));
		EXPECT_FALSE(SaysNothing(kind, k_Thirst, k_Isle));
		EXPECT_FALSE(SaysNothing(kind, k_ThirstSource, {}));
	}
	for (const auto kind :
	     {Kind::LessonIncreaseDesire, Kind::LessonDecreaseDesire, Kind::LessonIncreaseOpinion, Kind::LessonDecreaseOpinion})
	{
		EXPECT_TRUE(SaysNothing(kind, k_Thirst, k_Isle));
		EXPECT_FALSE(SaysNothing(kind, k_Obey, k_Isle));
		EXPECT_FALSE(SaysNothing(kind, k_Thirst, {}));
	}
	// The desire to obey a different creature is quiet only as the desire of the plan
	EXPECT_TRUE(SaysNothing(Kind::CurrentDesire, k_Thirst, k_Isle));
	EXPECT_TRUE(SaysNothing(Kind::CurrentDesire, k_Obey, k_Isle));
	EXPECT_FALSE(SaysNothing(Kind::CurrentDesire, static_cast<uint32_t>(Desire::Hunger), k_Isle));
	EXPECT_FALSE(SaysNothing(Kind::CurrentDesire, k_Thirst, {}));
	// The body problem of thirst has its text in both games
	EXPECT_FALSE(SaysNothing(Kind::PhysicalProblem, static_cast<uint32_t>(BodyProblem::Thirsty), k_Isle));
}

TEST(CreatureHelp, TheHandOverTheCreatureDoesNotTellAForcedMealInCreatureIsle)
{
	constexpr auto k_Isle = QuietRulesOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_EQ(TellingOfHandOver(Desire::Hunger, true, k_Isle), HandOverTelling::Skip);
	EXPECT_EQ(TellingOfHandOver(Desire::Hunger, false, k_Isle), HandOverTelling::Tell);
	EXPECT_EQ(TellingOfHandOver(Desire::Water, false, k_Isle), HandOverTelling::Nothing);
	EXPECT_EQ(TellingOfHandOver(Desire::Play, true, k_Isle), HandOverTelling::Tell);
	EXPECT_EQ(TellingOfHandOver(Desire::Hunger, true, {}), HandOverTelling::Tell);
	EXPECT_EQ(TellingOfHandOver(Desire::Water, false, {}), HandOverTelling::Tell);
}

TEST(CreatureHelp, TheTykeThatCannotCopyHasATextOfItsOwn)
{
	const auto numbers = openblack::help_numbers::NumbersOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_EQ(Text(Kind::MiscellaneousStacked, k_TykeNotYetAble, std::nullopt, numbers), k_TykeNotYetAbleText);
}
