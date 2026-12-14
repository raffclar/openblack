/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <chrono>
#include <vector>

#include <gtest/gtest.h>

#include "3D/SnowCover.h"
#include "Common/FramePace.h"
// The test makes its own clock with a fake tick count
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/TimeSystem.h"

using namespace openblack;
using std::chrono::milliseconds;

TEST(FramePace, FastFramesStepSixtyTimesASecondWithAllTheirGameTime)
{
	frame_pace::Pace pace;
	int steps = 0;
	milliseconds moved {0};
	// A second of 1 ms frames
	for (int frame = 0; frame < 1000; ++frame)
	{
		const auto step = frame_pace::Step(pace, milliseconds(1), milliseconds(1));
		if (step.count() != 0)
		{
			++steps;
			moved += step;
			EXPECT_TRUE(step == milliseconds(16) || step == milliseconds(17));
		}
	}
	EXPECT_EQ(steps, 60);
	EXPECT_EQ(moved + pace.gameSinceStep, milliseconds(1000));
}

TEST(FramePace, SlowFramesStepOnceEachAndALongFrameLeavesNoStepsOwed)
{
	frame_pace::Pace pace;
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(33), milliseconds(33)), milliseconds(33));
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(40), milliseconds(80)), milliseconds(80));
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(500), milliseconds(500)), milliseconds(500));
	EXPECT_LT(pace.sinceStep, frame_pace::Pace::k_StepInterval);
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(1), milliseconds(1)), milliseconds(0));
	// The next step takes the game time owed; while the game is paused the frames bring none
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(50), milliseconds(0)), milliseconds(1));
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(50), milliseconds(0)), milliseconds(0));
}

TEST(FramePace, AnEffectThatIgnoresTheGameTimeIsDueSixtyTimesASecond)
{
	frame_pace::Pace pace;
	int32_t due = 0;
	for (int32_t frame = 0; frame < 999; ++frame)
	{
		due += frame_pace::Due(pace, milliseconds(1)) ? 1 : 0;
	}
	// The first step comes half a refresh early, at 9 ms, then one comes each 1000/60 ms
	EXPECT_EQ(due, 60);
	// A slow frame is due once, and leaves no steps owed
	frame_pace::Pace slow;
	EXPECT_TRUE(frame_pace::Due(slow, milliseconds(500)));
	EXPECT_FALSE(frame_pace::Due(slow, milliseconds(1)));
}

namespace
{
/// The result of ten seconds of frames at one frame rate on a fake clock
struct PacedRun
{
	int32_t steps = 0;
	std::chrono::milliseconds stepped {0};
	std::vector<std::chrono::milliseconds> stepTimes;
	/// Whether the time that the paces count was the frame's real time in each frame
	bool paceTimeWasRealTime = true;
	/// Whether the frame's real time was at least 1 ms in each frame
	bool realTimeAtLeastOne = true;
	/// The level of snow on a thing that eases from none to a target that it does not reach
	int32_t snowLevel = 0;
};

/// Draws frames at `framesPerSecond` for eleven seconds on a clock of microseconds, and gives the last ten seconds. The
/// first second lets the frame clock move past the start of the game clock. The tick count is the whole milliseconds of
/// that clock, as the machine's millisecond count is.
PacedRun RunFrames(int64_t framesPerSecond)
{
	constexpr int64_t k_Seconds = 10;
	constexpr int64_t k_MicrosecondsPerSecond = 1'000'000;
	constexpr int64_t k_StartMicroseconds = 1'000'000;
	constexpr int32_t k_FarTarget = 1'000'000;
	int64_t now = k_StartMicroseconds;
	ecs::systems::TimeSystem time {[&now] { return static_cast<uint32_t>(now / 1000); }};
	time.StartGameClock(false);
	time.Update();
	time.StartDraw();
	frame_pace::Pace pace;
	PacedRun run;
	for (int64_t frame = 1; frame <= (k_Seconds + 1) * framesPerSecond; ++frame)
	{
		now = k_StartMicroseconds + (frame * k_MicrosecondsPerSecond / framesPerSecond);
		time.Update();
		time.StartDraw();
		if (time.IsTurnDue())
		{
			time.StartTurn();
		}
		time.UpdateFrame();
		run.paceTimeWasRealTime = run.paceTimeWasRealTime && time.GetFramePaceTime() == time.GetFrameRealTime();
		run.realTimeAtLeastOne = run.realTimeAtLeastOne && time.GetFrameRealTime() >= milliseconds(1);
		const auto step = frame_pace::Step(pace, time.GetFramePaceTime(), time.GetFrameGameTime());
		if (step.count() == 0 || frame <= framesPerSecond)
		{
			continue;
		}
		++run.steps;
		run.stepped += step;
		run.stepTimes.push_back(step);
		run.snowLevel =
		    snow_cover::EaseLevel(run.snowLevel, k_FarTarget, snow_cover::LevelStep(static_cast<int32_t>(step.count())));
	}
	return run;
}
} // namespace

TEST(FramePace, FramesAtSixtyAndAHundredASecondPaceByTheirRealTime)
{
	// At these frame rates each frame takes whole milliseconds, so the paces count the frame's real time as before
	for (const int64_t rate : {60, 100})
	{
		EXPECT_TRUE(RunFrames(rate).paceTimeWasRealTime) << rate;
	}
}

TEST(FramePace, FramesShorterThanAMillisecondStepSixtyTimesASecond)
{
	for (const int64_t rate : {1000, 1600, 2000})
	{
		const auto run = RunFrames(rate);
		// The frame's real time stays at least 1 ms, as the game has it
		EXPECT_TRUE(run.realTimeAtLeastOne) << rate;
		EXPECT_NEAR(run.steps, 600, 1) << rate;
		// Each step takes the game time of a step at 60 steps a second
		for (const auto step : run.stepTimes)
		{
			EXPECT_TRUE(step == milliseconds(16) || step == milliseconds(17)) << rate << " " << step.count();
		}
	}
}

TEST(FramePace, AnEffectMovesAtTheSameSpeedAtAllFrameRatesFromSixty)
{
	// All the game time goes through the steps, and the snow on a thing eases at one speed
	const auto atSixty = RunFrames(60);
	EXPECT_EQ(atSixty.snowLevel, 600);
	for (const int64_t rate : {60, 75, 100, 120, 144, 240, 1000, 1600, 2000})
	{
		const auto run = RunFrames(rate);
		EXPECT_NEAR(static_cast<double>(run.stepped.count()), 10'000.0, 34.0) << rate;
		EXPECT_EQ(run.snowLevel, atSixty.snowLevel) << rate;
	}
}

TEST(FramePace, EachFrameStepsAtASixtyHertzScreen)
{
	// The frames take 16, 17 and 17 whole milliseconds, and each frame steps with the game time of its frame
	const auto run = RunFrames(60);
	EXPECT_EQ(run.steps, 600);
	EXPECT_EQ(run.stepped, milliseconds(10'000));
	for (const auto step : run.stepTimes)
	{
		EXPECT_TRUE(step == milliseconds(16) || step == milliseconds(17)) << step.count();
	}
}

TEST(FramePace, FastFramesStepSixtyTimesASecondWithTheGameTimeOfARefresh)
{
	for (const int64_t rate : {75, 100, 120, 144, 240})
	{
		const auto run = RunFrames(rate);
		EXPECT_NEAR(run.steps, 600, 1) << rate;
		for (const auto step : run.stepTimes)
		{
			EXPECT_TRUE(step == milliseconds(16) || step == milliseconds(17)) << rate << " " << step.count();
		}
	}
}

namespace
{
/// The steps of a pace over frames of these real times, with the game time equal to the real time
struct ListRun
{
	int32_t steps = 0;
	int32_t framesWithNoStep = 0;
	milliseconds stepped {0};
	std::vector<milliseconds> stepTimes;
};

ListRun RunList(const std::vector<int32_t>& frameMs, int32_t repeats)
{
	frame_pace::Pace pace;
	ListRun run;
	for (int32_t repeat = 0; repeat < repeats; ++repeat)
	{
		for (const int32_t ms : frameMs)
		{
			const auto step = frame_pace::Step(pace, milliseconds(ms), milliseconds(ms));
			if (step.count() == 0)
			{
				++run.framesWithNoStep;
				continue;
			}
			++run.steps;
			run.stepped += step;
			run.stepTimes.push_back(step);
		}
	}
	run.stepped += pace.gameSinceStep;
	return run;
}
} // namespace

TEST(FramePace, UnevenFramesAtASixtyHertzScreenStepEachFrame)
{
	// The clock of the machine reads a frame up to two milliseconds early or late. Each 6 frames take 100 ms.
	const auto run = RunList({15, 18, 17, 16, 19, 15}, 100);
	EXPECT_EQ(run.framesWithNoStep, 0);
	EXPECT_EQ(run.stepped, milliseconds(10'000));
}

TEST(FramePace, UnevenFastFramesStepSixtyTimesASecond)
{
	// Frames near 100 a second, with a slow frame now and then. Each 10 frames take 100 ms.
	const auto run = RunList({9, 11, 10, 8, 12, 10, 10, 9, 11, 10}, 100);
	EXPECT_NEAR(run.steps, 600, 1);
	EXPECT_EQ(run.stepped, milliseconds(10'000));
	for (const auto step : run.stepTimes)
	{
		EXPECT_GE(step, milliseconds(15));
		EXPECT_LE(step, milliseconds(18));
	}
	// A slow frame among them steps with its own time and the time that the steps did not take
	const auto hitch = RunList({10, 10, 10, 10, 10, 10, 10, 10, 10, 40}, 100);
	EXPECT_EQ(hitch.stepped, milliseconds(13'000));
	EXPECT_LE(hitch.steps, 780);
}

TEST(FramePace, FramesBelowSixtyASecondStepOnceEachWithTheirOwnGameTime)
{
	for (const int32_t ms : {17, 20, 25, 33, 50})
	{
		const auto run = RunList({ms}, 100);
		EXPECT_EQ(run.steps, 100) << ms;
		for (const auto step : run.stepTimes)
		{
			EXPECT_EQ(step, milliseconds(ms)) << ms;
		}
	}
}

TEST(FramePace, AStepThatComesEarlyTakesTheGameTimeToItsRefreshAtTheGamesSpeed)
{
	frame_pace::Pace pace;
	// Half a refresh of real time at twice the game's speed: the step takes twice the time to the refresh
	EXPECT_EQ(frame_pace::Step(pace, milliseconds(10), milliseconds(20)), milliseconds(33));
	EXPECT_EQ(pace.gameSinceStep, milliseconds(-13));
	// While the game is paused the steps take no game time
	frame_pace::Pace paused;
	EXPECT_EQ(frame_pace::Step(paused, milliseconds(10), milliseconds(0)), milliseconds(0));
	EXPECT_EQ(paused.gameSinceStep, milliseconds(0));
}
