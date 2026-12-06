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

#include "ScriptHeaders/ScriptTimers.h"

using namespace openblack::script::timers;

TEST(ScriptTimers, ATimerRunsForWholeTurns)
{
	// Ten turns a second, cut down
	EXPECT_EQ(TurnsFor(3.0f), 30);
	EXPECT_EQ(TurnsFor(1.25f), 12);
	EXPECT_EQ(TurnsFor(0.05f), 0);
	EXPECT_EQ(TurnsFor(-1.0f), -10);
	// The turns are a float product: 0.7 as a float is a little under, but ten times it rounds to 7
	EXPECT_EQ(TurnsFor(0.7f), 7);
}

TEST(ScriptTimers, ATimeOutOfRangeGivesTheSameTurnsOnEachTarget)
{
	// The game keeps the low 32 bits of the whole number
	EXPECT_EQ(TurnsFor(429496729.6f), 0);
	EXPECT_EQ(TurnsFor(214748364.8f), static_cast<int32_t>(0x80000000u));
	// A value past the 64-bit range, and a value that is not a number, give 0
	EXPECT_EQ(TurnsFor(1.0e30f), 0);
	EXPECT_EQ(TurnsFor(std::numeric_limits<float>::quiet_NaN()), 0);
	EXPECT_EQ(TurnsFor(std::numeric_limits<float>::infinity()), 0);
}

TEST(ScriptTimers, AZeroTimeLeavesADispenserAsItWas)
{
	// The quest rewards give a time of 0 seconds, so the dispenser keeps the turns from its data
	EXPECT_FALSE(DispenserTurns(0.0f).has_value());
	EXPECT_FALSE(DispenserTurns(0.05f).has_value());
	EXPECT_EQ(DispenserTurns(30.0f), 300u);
	// A time before now wraps to so many turns that the dispenser never makes another bubble
	EXPECT_EQ(DispenserTurns(-1.0f), static_cast<uint32_t>(-10));
}

TEST(ScriptTimers, TimeRemainingRunsDownToNothing)
{
	const auto timer = Set(100, 2.0f);
	EXPECT_FLOAT_EQ(SecondsRemaining(timer, 100), 2.0f);
	EXPECT_FLOAT_EQ(SecondsRemaining(timer, 105), 1.5f);
	EXPECT_FLOAT_EQ(SecondsRemaining(timer, 120), 0.0f);
	// Never below nothing
	EXPECT_FLOAT_EQ(SecondsRemaining(timer, 200), 0.0f);
}

TEST(ScriptTimers, TimeSinceSetCountsOnPastTheEnd)
{
	const auto timer = Set(100, 2.0f);
	EXPECT_FLOAT_EQ(SecondsSinceSet(timer, 100), 0.0f);
	EXPECT_FLOAT_EQ(SecondsSinceSet(timer, 135), 3.5f);
}
