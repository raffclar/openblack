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

using openblack::thread_priority::ProcessLevel;
using openblack::thread_priority::ProcessScope;
using openblack::thread_priority::Program;
using openblack::thread_priority::System;

TEST(ThreadPriority, OnlyTheWindowsDesktopGameRaisesTheProcess)
{
	EXPECT_EQ(ProcessLevel(System::Windows, Program::DesktopGame), Level::AboveNormal);
	EXPECT_EQ(ProcessLevel(System::Windows, Program::DedicatedServer), Level::Normal);
	EXPECT_EQ(ProcessLevel(System::Windows, Program::Other), Level::Normal);
	for (const auto system : {System::Linux, System::MacOS, System::Web})
	{
		for (const auto program : {Program::DesktopGame, Program::DedicatedServer, Program::Other})
		{
			EXPECT_EQ(ProcessLevel(system, program), Level::Normal);
		}
	}
}

TEST(ThreadPriority, NormalDoesNotChangeTheProcess)
{
#if defined(_WIN32)
	const DWORD before = GetPriorityClass(GetCurrentProcess());
#endif
	const ProcessScope scope(Level::Normal);
	EXPECT_FALSE(scope.Changed());
#if defined(_WIN32)
	EXPECT_EQ(GetPriorityClass(GetCurrentProcess()), before);
#endif
}

#if defined(_WIN32)
TEST(ThreadPriority, GivesTheProcessTheClassAndThenThePreviousClass)
{
	const DWORD before = GetPriorityClass(GetCurrentProcess());
	{
		const ProcessScope scope(Level::AboveNormal);
		EXPECT_TRUE(scope.Changed());
		EXPECT_EQ(GetPriorityClass(GetCurrentProcess()), static_cast<DWORD>(ABOVE_NORMAL_PRIORITY_CLASS));
	}
	EXPECT_EQ(GetPriorityClass(GetCurrentProcess()), before);
}
#else
TEST(ThreadPriority, ProcessScopeDoesNothingOnOtherSystems)
{
	const ProcessScope scope(Level::AboveNormal);
	EXPECT_FALSE(scope.Changed());
}
#endif
