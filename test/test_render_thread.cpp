/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <atomic>
#include <chrono>
#include <thread>

#include <gtest/gtest.h>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "Graphics/RenderThread.h"

using openblack::graphics::RenderStep;
using openblack::graphics::RenderThread;
using openblack::thread_priority::Level;

namespace
{
// Waits until the condition is true, for one second at most
template <typename Condition>
bool WaitFor(Condition condition)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(1);
	while (!condition())
	{
		if (std::chrono::steady_clock::now() > end)
		{
			return false;
		}
		std::this_thread::yield();
	}
	return true;
}
} // namespace

TEST(RenderThread, DoesTheFirstStepBeforeTheConstructorReturns)
{
	std::atomic<bool> first {false};
	const RenderThread thread(
	    Level::Normal,
	    [&first] {
		    std::this_thread::sleep_for(std::chrono::milliseconds(20));
		    first.store(true);
		    return RenderStep::Continue;
	    },
	    [] { return RenderStep::Continue; });
	EXPECT_TRUE(first.load());
}

TEST(RenderThread, DoesStepsUntilTheRendererStops)
{
	std::atomic<int> steps {0};
	const RenderThread thread(
	    Level::Normal, [] { return RenderStep::Continue; },
	    [&steps] { return steps.fetch_add(1) + 1 >= 5 ? RenderStep::Stopped : RenderStep::Continue; });
	EXPECT_TRUE(WaitFor([&thread] { return thread.Stopped(); }));
	EXPECT_EQ(steps.load(), 5);
}

TEST(RenderThread, WaitsAndTriesAgainBeforeTheRendererStarts)
{
	std::atomic<int> steps {0};
	const RenderThread thread(
	    Level::Normal, [] { return RenderStep::Continue; },
	    [&steps] { return steps.fetch_add(1) + 1 < 3 ? RenderStep::NotStarted : RenderStep::Stopped; });
	EXPECT_TRUE(WaitFor([&thread] { return thread.Stopped(); }));
	EXPECT_EQ(steps.load(), 3);
}

TEST(RenderThread, DoesNoStepWhenTheFirstStepStops)
{
	std::atomic<int> steps {0};
	const RenderThread thread(
	    Level::Normal, [] { return RenderStep::Stopped; },
	    [&steps] {
		    steps.fetch_add(1);
		    return RenderStep::Continue;
	    });
	EXPECT_TRUE(thread.Stopped());
	EXPECT_EQ(steps.load(), 0);
}

TEST(RenderThread, TheDestructorStopsALoopThatContinues)
{
	std::atomic<int> steps {0};
	{
		const RenderThread thread(
		    Level::Normal, [] { return RenderStep::Continue; },
		    [&steps] {
			    steps.fetch_add(1);
			    std::this_thread::sleep_for(std::chrono::milliseconds(1));
			    return RenderStep::Continue;
		    });
		EXPECT_TRUE(WaitFor([&steps] { return steps.load() > 0; }));
		EXPECT_FALSE(thread.Stopped());
	}
	const int after = steps.load();
	std::this_thread::sleep_for(std::chrono::milliseconds(10));
	EXPECT_EQ(steps.load(), after);
}

#if defined(_WIN32)
TEST(RenderThread, RunsAtTheLevelThatItGets)
{
	std::atomic<int> priority {THREAD_PRIORITY_ERROR_RETURN};
	const RenderThread thread(
	    Level::AboveNormal,
	    [&priority] {
		    priority.store(GetThreadPriority(GetCurrentThread()));
		    return RenderStep::Stopped;
	    },
	    [] { return RenderStep::Stopped; });
	EXPECT_TRUE(thread.PriorityChanged());
	EXPECT_EQ(priority.load(), THREAD_PRIORITY_ABOVE_NORMAL);
}
#else
TEST(RenderThread, KeepsTheDefaultPriorityOnOtherSystems)
{
	const RenderThread thread(
	    Level::AboveNormal, [] { return RenderStep::Stopped; }, [] { return RenderStep::Stopped; });
	EXPECT_FALSE(thread.PriorityChanged());
}
#endif
