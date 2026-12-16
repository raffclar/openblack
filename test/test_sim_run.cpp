/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <chrono>
#include <optional>
#include <thread>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "Debug/SimRun.h"
#include "Debug/ThreadCpuTime.h"

using namespace openblack::sim_run;
using namespace std::chrono_literals;

TEST(SimRun, TheUsualGameDrawsEveryFrame)
{
	const Settings settings {};
	EXPECT_TRUE(DrawsFrame(settings, 0));
	EXPECT_TRUE(DrawsFrame(settings, 7));
}

TEST(SimRun, FastModeDrawsNoFrameByDefault)
{
	const Settings settings {.fast = true};
	EXPECT_FALSE(DrawsFrame(settings, 0));
	EXPECT_FALSE(DrawsFrame(settings, 100));
}

TEST(SimRun, FastModeDrawsOneFrameInSome)
{
	const Settings settings {.fast = true, .drawEvery = 10};
	EXPECT_TRUE(DrawsFrame(settings, 0));
	EXPECT_FALSE(DrawsFrame(settings, 5));
	EXPECT_TRUE(DrawsFrame(settings, 20));
}

TEST(SimRun, FastModeDrawsTheFrameOfAPicture)
{
	const Settings none {.fast = true};
	EXPECT_TRUE(DrawsFrame(none, 3, true));
	EXPECT_FALSE(DrawsFrame(none, 4, false));
	const Settings some {.fast = true, .drawEvery = 10};
	EXPECT_TRUE(DrawsFrame(some, 5, true));
	EXPECT_FALSE(DrawsFrame(some, 6));
}

TEST(SimRun, TheRunEndsAtItsLastTurn)
{
	EXPECT_FALSE(Finished(Settings {}, 1000000));
	const Settings settings {.untilTurn = 50};
	EXPECT_FALSE(Finished(settings, 49));
	EXPECT_TRUE(Finished(settings, 50));
	EXPECT_TRUE(Finished(settings, 51));
}

TEST(SimRun, ATurnLimitedRunEndsWhenTheTempleHoldsTheWorldAfterTheLastScenarioCommand)
{
	const Settings settings {.untilTurn = 300};
	EXPECT_TRUE(EndsHeldInTemple(settings, true, false, true));
	// A run with no last turn continues to its last frame
	EXPECT_FALSE(EndsHeldInTemple(Settings {}, true, false, true));
	// The world turns, or a network game turns in the temple too
	EXPECT_FALSE(EndsHeldInTemple(settings, false, false, true));
	EXPECT_FALSE(EndsHeldInTemple(settings, true, true, true));
	// A scenario command can still take the player out of the temple, or the run has no scenario
	EXPECT_FALSE(EndsHeldInTemple(settings, true, false, false));
}

TEST(SimRun, TheInputOfTheToolIsDoneAfterItsScenarioOrItsFiles)
{
	EXPECT_TRUE(ToolInputDone(true, false, false, false));
	// The run plays a file of commands or a file of recorded input, and no event of recorded input waits
	EXPECT_TRUE(ToolInputDone(false, true, false, false));
	// An event of the recorded input waits, and it can take the player out of the temple
	EXPECT_FALSE(ToolInputDone(false, true, true, false));
	// A run with no scenario and no recorded input can get input from a tool through the inspector
	EXPECT_FALSE(ToolInputDone(false, false, false, false));
	// A tool that steps the run holds it, and it can take the player out of the temple
	EXPECT_FALSE(ToolInputDone(true, false, false, true));
	EXPECT_FALSE(ToolInputDone(false, true, false, true));
}

TEST(SimRun, ATurnLimitedRunEndsWhenTheGameIsOverInTheTemple)
{
	const Settings settings {.untilTurn = 100000};
	EXPECT_TRUE(EndsAtGameOver(settings, true, true));
	// A run with no last turn continues to its last frame
	EXPECT_FALSE(EndsAtGameOver(Settings {}, true, true));
	// The script of the game's end still plays its turns before the temple holds the world
	EXPECT_FALSE(EndsAtGameOver(settings, false, true));
	// A player in the temple of a game that is not over can go out again
	EXPECT_FALSE(EndsAtGameOver(settings, true, false));
}

TEST(SimRun, AHeldRunThatAToolStepsSkipsItsFrames)
{
	EXPECT_TRUE(SkipsHeldFrame(true, true, false));
	// The game runs, or the tool does not step the run: each frame plays
	EXPECT_FALSE(SkipsHeldFrame(true, false, false));
	EXPECT_FALSE(SkipsHeldFrame(false, true, false));
	// The tool waits for the work of a frame, for example a scenario to lay out
	EXPECT_FALSE(SkipsHeldFrame(true, true, true));
}

TEST(SimRun, AFrameHeldAfterAFixedStepOnlyDraws)
{
	EXPECT_TRUE(OnlyDrawsHeldFrame(true, false));
	// A scenario that waits to be laid out plays its frame
	EXPECT_FALSE(OnlyDrawsHeldFrame(true, true));
	EXPECT_FALSE(OnlyDrawsHeldFrame(false, false));
}

TEST(SimRun, AHeldFrameWithANewCameraMakesTheThingsInViewReadyAgain)
{
	const glm::mat4 stepped(1.0f);
	const glm::mat4 picture = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f));
	// The camera of a picture is not the camera of the last stepped frame
	EXPECT_TRUE(RefreshesHeldView(true, true, stepped, picture, false));
	// The camera of the last stepped frame already made the things ready
	EXPECT_FALSE(RefreshesHeldView(true, true, stepped, stepped, false));
	// No frame made the things ready yet
	EXPECT_TRUE(RefreshesHeldView(true, true, std::nullopt, stepped, false));
	// A frame that plays makes the things ready in its own steps
	EXPECT_FALSE(RefreshesHeldView(false, true, stepped, picture, false));
	// A frame that does not draw the things does not make them ready
	EXPECT_FALSE(RefreshesHeldView(true, false, stepped, picture, false));
}

TEST(SimRun, AHeldFrameAfterAToolChangedTheWorldMakesTheThingsInViewReadyAgain)
{
	const glm::mat4 stepped(1.0f);
	// A tool made or moved a thing while the run held: the same camera makes the things ready again
	EXPECT_TRUE(RefreshesHeldView(true, true, stepped, stepped, true));
	// A frame that plays makes the things ready in its own steps
	EXPECT_FALSE(RefreshesHeldView(false, true, stepped, stepped, true));
	// A frame that does not draw the things does not make them ready
	EXPECT_FALSE(RefreshesHeldView(true, false, stepped, stepped, true));
}

TEST(SimRun, AFrameInPlayMakesTheThingsInViewReadyAgainAfterALoadInTheMiddleOfTheFrame)
{
	const glm::mat4 camera(1.0f);
	// A world that loads after the things were made ready leaves nothing ready, so the draw must not use the old lists
	EXPECT_TRUE(RefreshesHeldView(false, true, std::nullopt, camera, false));
	// A frame that does not draw the things does not make them ready
	EXPECT_FALSE(RefreshesHeldView(false, false, std::nullopt, camera, false));
}

TEST(SimRun, AFrameAfterHeldFramesTakesTheTimeOfTheLastFrameThatPlayed)
{
	// The wall clock measured the time over the held frames, which did not play
	EXPECT_EQ(FrameDeltaTime(3000000us, 16000us, true, std::nullopt), 16000us);
	EXPECT_EQ(FrameDeltaTime(9000us, 16000us, false, std::nullopt), 9000us);
	// A fixed frame time wins in all cases
	EXPECT_EQ(FrameDeltaTime(3000000us, 9000us, true, 20000us), 20000us);
	EXPECT_EQ(FrameDeltaTime(400us, 9000us, false, 16000us), 16000us);
}

TEST(SimRun, ThePacedRunWaitsForTheRestOfTheFrame)
{
	const Settings paced {.paceToWallClock = true};
	EXPECT_EQ(PaceWait(paced, 20ms, 5ms), 15ms);
	EXPECT_EQ(PaceWait(paced, 20ms, 25ms), 0ms);
	EXPECT_EQ(PaceWait(paced, std::nullopt, 5ms), 0ms);
}

TEST(SimRun, FastAndUnpacedRunsDoNotWait)
{
	EXPECT_TRUE(Paces(Settings {.paceToWallClock = true}, 20ms));
	EXPECT_FALSE(Paces(Settings {.paceToWallClock = true}, std::nullopt));
	EXPECT_FALSE(Paces(Settings {.fast = true, .paceToWallClock = true}, 20ms));
	EXPECT_FALSE(Paces(Settings {}, 20ms));
	EXPECT_EQ(PaceWait(Settings {.fast = true, .paceToWallClock = true}, 20ms, 1ms), 0ms);
	EXPECT_EQ(PaceWait(Settings {}, 20ms, 1ms), 0ms);
}

TEST(SimRun, TimingsGiveAveragesAndTheLongest)
{
	Timings timings;
	EXPECT_EQ(timings.TurnAverageMs(), 0.0f);
	timings.AddTurn(2.0f);
	timings.AddTurn(4.0f);
	timings.AddFrame(1.0f);
	EXPECT_EQ(timings.turns, 2u);
	EXPECT_FLOAT_EQ(timings.TurnAverageMs(), 3.0f);
	EXPECT_FLOAT_EQ(timings.turnLongestMs, 4.0f);
	EXPECT_FLOAT_EQ(timings.FrameAverageMs(), 1.0f);
}

TEST(SimRun, TheTurnTimeDoesNotIncludeTheRecordTime)
{
	Timings timings;
	// The record step of a turn ends before the time of the turn comes
	timings.AddRecord(2.0f);
	timings.AddTurn(5.0f);
	timings.AddTurn(4.0f);
	timings.AddRecord(1.0f);
	timings.AddRecord(0.5f);
	timings.AddTurn(1.0f);
	EXPECT_EQ(timings.turns, 3u);
	EXPECT_FLOAT_EQ(timings.turnLongestMs, 4.0f);
	EXPECT_FLOAT_EQ(timings.TurnAverageMs(), 7.0f / 3.0f);
	EXPECT_EQ(timings.records, 3u);
	EXPECT_FLOAT_EQ(timings.recordLongestMs, 2.0f);
	EXPECT_FLOAT_EQ(timings.RecordAverageMs(), 3.5f / 3.0f);
	EXPECT_FLOAT_EQ(timings.recordSinceTurnMs, 0.0f);
}

TEST(SimRun, TimingsGiveTheProcessorTimeOfTheTurnsWithoutTheRecords)
{
	Timings timings;
	EXPECT_FALSE(timings.TurnCpuAverageMs().has_value());
	// The record step of a turn ends before the time of the turn comes
	timings.AddRecord(2.0f, 1.5f);
	timings.AddTurn(9.0f, 4.5f);
	timings.AddTurn(3.0f, 2.5f);
	ASSERT_TRUE(timings.TurnCpuAverageMs().has_value());
	EXPECT_FLOAT_EQ(*timings.TurnCpuAverageMs(), 2.75f);
	EXPECT_FLOAT_EQ(timings.TurnAverageMs(), 5.0f);
	EXPECT_FLOAT_EQ(timings.recordCpuSinceTurnMs, 0.0f);
}

TEST(SimRun, TheProcessorTimeIsUnknownWhenATurnDidNotGiveIt)
{
	Timings timings;
	timings.AddTurn(2.0f, 1.0f);
	timings.AddTurn(2.0f);
	EXPECT_FALSE(timings.TurnCpuAverageMs().has_value());
	EXPECT_FLOAT_EQ(timings.TurnAverageMs(), 2.0f);
}

TEST(SimRun, TheProcessorTimeOfATurnIsNotLessThanZero)
{
	Timings timings;
	timings.AddRecord(1.0f, 3.0f);
	timings.AddTurn(4.0f, 2.0f);
	ASSERT_TRUE(timings.TurnCpuAverageMs().has_value());
	EXPECT_FLOAT_EQ(*timings.TurnCpuAverageMs(), 0.0f);
}

TEST(SimRun, TheProcessorTimeBetweenTwoReadingsNeedsBoth)
{
	using openblack::debug::CpuMillisecondsBetween;
	EXPECT_FALSE(CpuMillisecondsBetween(std::nullopt, 2.0).has_value());
	EXPECT_FALSE(CpuMillisecondsBetween(2.0, std::nullopt).has_value());
	ASSERT_TRUE(CpuMillisecondsBetween(2.0, 5.5).has_value());
	EXPECT_FLOAT_EQ(*CpuMillisecondsBetween(2.0, 5.5), 3.5f);
}

TEST(SimRun, AThreadThatWaitsUsesLittleProcessorTime)
{
	const auto start = openblack::debug::ThreadCpuMilliseconds();
	std::this_thread::sleep_for(50ms);
	const auto took = openblack::debug::CpuMillisecondsBetween(start, openblack::debug::ThreadCpuMilliseconds());
	ASSERT_TRUE(took.has_value());
	EXPECT_GE(*took, 0.0f);
	EXPECT_LT(*took, 25.0f);
}

TEST(SimRun, TimingsAddTheStagesOfEachFrame)
{
	Timings timings;
	const std::array<float, 3> first {1.0f, 0.0f, 2.0f};
	const std::array<float, 2> second {0.5f, 1.5f};
	timings.AddStages(first);
	timings.AddStages(second);
	ASSERT_EQ(timings.stageTotalMs.size(), 3u);
	EXPECT_FLOAT_EQ(timings.stageTotalMs[0], 1.5f);
	EXPECT_FLOAT_EQ(timings.stageTotalMs[1], 1.5f);
	EXPECT_FLOAT_EQ(timings.stageTotalMs[2], 2.0f);
}

TEST(SimRun, AFrameTimeCanHaveAPartOfAMillisecond)
{
	EXPECT_EQ(FrameTimeFromMs(16.7), std::optional(std::chrono::microseconds(16700)));
	EXPECT_EQ(FrameTimeFromMs(20.0), std::optional(std::chrono::microseconds(20000)));
	EXPECT_FALSE(FrameTimeFromMs(0.5).has_value());
	EXPECT_FALSE(FrameTimeFromMs(1000.5).has_value());
}

TEST(SimRun, TheConditionsSwitchReadsNamesNumbersAndALand)
{
	using openblack::game_end::Condition;
	using openblack::game_end::SwitchedCondition;
	const auto named = ParseConditions("WC_HOUSES_BUILT=3,WC_GROW_TREES=5");
	ASSERT_TRUE(named.has_value());
	EXPECT_TRUE(named->limitsLand.empty());
	ASSERT_EQ(named->conditions.size(), 2u);
	EXPECT_EQ(named->conditions[0], (SwitchedCondition {.condition = Condition::HousesBuilt, .value = 3}));
	EXPECT_EQ(named->conditions[1].condition, Condition::TreesGrown);
	const auto numbered = ParseConditions("mpm_2p_1:0=1,14=7");
	ASSERT_TRUE(numbered.has_value());
	EXPECT_EQ(numbered->limitsLand, "mpm_2p_1");
	EXPECT_EQ(numbered->conditions[0].condition, Condition::VillagersKilled);
	EXPECT_EQ(numbered->conditions[1].value, std::optional<int32_t>(7));
	// An empty text, an empty value, an unknown name, a number past the last condition or a condition two times does not
	// read
	EXPECT_FALSE(ParseConditions("").has_value());
	EXPECT_FALSE(ParseConditions("WC_HOUSES_BUILT=").has_value());
	EXPECT_FALSE(ParseConditions("WC_NOTHING=1").has_value());
	EXPECT_FALSE(ParseConditions("WC_NOTHING").has_value());
	EXPECT_FALSE(ParseConditions("15=1").has_value());
	EXPECT_FALSE(ParseConditions("15").has_value());
	EXPECT_FALSE(ParseConditions("3=x").has_value());
	EXPECT_FALSE(ParseConditions("3=1,WC_HOUSES_BUILT=2").has_value());
	EXPECT_FALSE(ParseConditions("3,WC_HOUSES_BUILT").has_value());
}

TEST(SimRun, ATempleLossNamesOnePlayerOrARangeOfPlayers)
{
	const auto one = ParseTempleLoss("1:300");
	ASSERT_TRUE(one.has_value());
	EXPECT_EQ(one->player, 1u);
	EXPECT_EQ(one->lastPlayer, 1u);
	EXPECT_EQ(one->turn, 300u);
	const auto range = ParseTempleLoss("4-32:500");
	ASSERT_TRUE(range.has_value());
	EXPECT_EQ(range->player, 4u);
	EXPECT_EQ(range->lastPlayer, 32u);
	EXPECT_EQ(range->turn, 500u);
	// A player after the god of the observers of a game of 32 gods, a range that goes down, or a part with no number does
	// not read
	EXPECT_FALSE(ParseTempleLoss("34:10").has_value());
	EXPECT_FALSE(ParseTempleLoss("5-4:10").has_value());
	EXPECT_FALSE(ParseTempleLoss("-4:10").has_value());
	EXPECT_FALSE(ParseTempleLoss("4-:10").has_value());
	EXPECT_FALSE(ParseTempleLoss("4:").has_value());
	EXPECT_FALSE(ParseTempleLoss("4").has_value());
}

TEST(SimRun, AConditionWithNoValueKeepsTheFirstValueOfTheLand)
{
	using openblack::game_end::Condition;
	using openblack::game_end::ConditionPick;
	const auto request = ParseConditions("mpm_2p_1:WC_FOOD_IN_PITS,WC_HOUSES_BUILT=3");
	ASSERT_TRUE(request.has_value());
	ASSERT_EQ(request->conditions.size(), 2u);
	EXPECT_EQ(request->conditions[0].condition, Condition::FoodInStores);
	EXPECT_FALSE(request->conditions[0].value.has_value());
	// Only the limits of a land give that value, so a run with no land gets no picks
	EXPECT_FALSE(PicksWithValues(*request).has_value());
	const auto all = ParseConditions("WC_FOOD_IN_PITS=9000,WC_HOUSES_BUILT=3");
	ASSERT_TRUE(all.has_value());
	EXPECT_EQ(PicksWithValues(*all), (std::optional(std::vector<ConditionPick> {
	                                     {.condition = Condition::FoodInStores, .value = 9000},
	                                     {.condition = Condition::HousesBuilt, .value = 3},
	                                 })));
}
