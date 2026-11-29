/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <thread>

#include <gtest/gtest.h>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "Common/ThreadPriority.h"

using openblack::thread_priority::Level;
using openblack::thread_priority::Scope;

// Each test runs on a new thread, so that a fault does not change the priority of the thread of the test runner
template <typename Body>
void OnNewThread(Body body)
{
	std::thread thread(body);
	thread.join();
}

TEST(ThreadPriority, NormalDoesNotChangeTheThread)
{
	OnNewThread([] {
		const Scope scope(Level::Normal);
		EXPECT_FALSE(scope.Changed());
#if defined(_WIN32)
		EXPECT_EQ(GetThreadPriority(GetCurrentThread()), THREAD_PRIORITY_NORMAL);
#endif
	});
}

#if defined(_WIN32)
TEST(ThreadPriority, GivesTheLevelAndThenThePreviousPriority)
{
	OnNewThread([] {
		{
			const Scope scope(Level::AboveNormal);
			EXPECT_TRUE(scope.Changed());
			EXPECT_EQ(GetThreadPriority(GetCurrentThread()), THREAD_PRIORITY_ABOVE_NORMAL);
		}
		EXPECT_EQ(GetThreadPriority(GetCurrentThread()), THREAD_PRIORITY_NORMAL);
	});
}

TEST(ThreadPriority, ChangesOnlyTheThreadThatMakesTheScope)
{
	const Scope scope(Level::AboveNormal);
	OnNewThread([] { EXPECT_EQ(GetThreadPriority(GetCurrentThread()), THREAD_PRIORITY_NORMAL); });
}
#else
TEST(ThreadPriority, DoesNothingOnOtherSystems)
{
	OnNewThread([] {
		const Scope scope(Level::AboveNormal);
		EXPECT_FALSE(scope.Changed());
	});
}
#endif
