/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <optional>

#include <gtest/gtest.h>

#include "Common/ChecksumInterval.h"

using namespace openblack::checksum_interval;

TEST(ChecksumInterval, ABuildForPlayersChecksEachTenTurnsAndADeveloperBuildEachTurn)
{
	EXPECT_EQ(k_PlayerBuild, 10u);
	EXPECT_EQ(k_DeveloperBuild, 1u);
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	EXPECT_EQ(k_Default, k_DeveloperBuild);
#else
	EXPECT_EQ(k_Default, k_PlayerBuild);
#endif
}

TEST(ChecksumInterval, OnlyTheMultiplesOfTheIntervalAreChecked)
{
	for (uint32_t turn = 0; turn < 30; ++turn)
	{
		EXPECT_TRUE(IsChecked(turn, 1)) << turn;
		EXPECT_EQ(IsChecked(turn, 10), turn % 10 == 0) << turn;
	}
	// An interval of 0 is a check each turn
	EXPECT_TRUE(IsChecked(7, 0));
}

TEST(ChecksumInterval, AStartWithNoIntervalOrABadIntervalChecksEachTurn)
{
	EXPECT_EQ(OfStart(std::nullopt), 1u);
	EXPECT_EQ(OfStart(0u), 1u);
	EXPECT_EQ(OfStart(k_Most + 1), 1u);
	EXPECT_EQ(OfStart(10u), 10u);
	EXPECT_EQ(OfStart(k_Most), k_Most);
	EXPECT_FALSE(IsValid(0));
	EXPECT_TRUE(IsValid(1));
	EXPECT_TRUE(IsValid(k_Most));
	EXPECT_FALSE(IsValid(k_Most + 1));
}

// A desync shows at the first checked turn after the worlds part: never more than the interval later
TEST(ChecksumInterval, APartShowsWithinTheInterval)
{
	constexpr uint32_t k_Every = 10;
	for (uint32_t part = 1; part < 100; ++part)
	{
		uint32_t found = part;
		while (!IsChecked(found, k_Every))
		{
			++found;
		}
		EXPECT_LT(found - part, k_Every) << part;
	}
}
