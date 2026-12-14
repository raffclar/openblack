/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <gtest/gtest.h>

#include "Online/CompareLogRule.h"

using namespace openblack::online::compare_log;

TEST(CompareLogRule, EachTurnChecksWriteTheCountsAtEachHundredCompares)
{
	uint32_t last = 0;
	uint32_t lines = 0;
	for (uint32_t turn = 1; turn <= 300; ++turn)
	{
		if (ShouldWrite(turn, turn, last))
		{
			last = turn;
			++lines;
		}
	}
	EXPECT_EQ(lines, 3u);
	EXPECT_EQ(last, 300u);
}

TEST(CompareLogRule, ACheckEachTenTurnsStillWritesTheCountsEachHundredTurns)
{
	uint32_t last = 0;
	uint32_t compared = 0;
	uint32_t lines = 0;
	for (uint32_t turn = 10; turn <= 300; turn += 10)
	{
		++compared;
		if (ShouldWrite(compared, turn, last))
		{
			last = turn;
			++lines;
		}
	}
	EXPECT_EQ(lines, 3u);
	EXPECT_EQ(last, 300u);
}

TEST(CompareLogRule, ATurnThatSkipsAHundredBlockStillWrites)
{
	EXPECT_TRUE(ShouldWrite(7, 250, 90));
	EXPECT_FALSE(ShouldWrite(7, 150, 110));
}

TEST(CompareLogRule, ATurnBeforeTheLastLineWritesAgainForANewLand)
{
	EXPECT_TRUE(ShouldWrite(3, 10, 4000));
}
