/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <optional>
#include <random>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include "Graphics/InstanceRanges.h"

using openblack::graphics::instance_ranges::Index;

namespace
{

/// The value of the first run that holds the instance, by a walk of all runs in the order added
std::optional<int> WalkOf(const std::vector<std::tuple<uint32_t, uint32_t, int>>& runs, uint32_t instance)
{
	for (const auto& [first, count, value] : runs)
	{
		if (instance >= first && instance < first + count)
		{
			return value;
		}
	}
	return std::nullopt;
}

} // namespace

TEST(InstanceRanges, AnInstanceFindsTheRunThatHoldsIt)
{
	Index<int> index;
	index.Add(10, 5, 1);
	index.Add(0, 10, 2);
	index.Add(20, 1, 3);
	index.Finish();
	EXPECT_EQ(index.Of(0), 2);
	EXPECT_EQ(index.Of(9), 2);
	EXPECT_EQ(index.Of(10), 1);
	EXPECT_EQ(index.Of(14), 1);
	EXPECT_EQ(index.Of(15), std::nullopt);
	EXPECT_EQ(index.Of(20), 3);
	EXPECT_EQ(index.Of(21), std::nullopt);
}

TEST(InstanceRanges, AnEmptyRunHoldsNoInstance)
{
	Index<int> index;
	index.Add(4, 0, 1);
	index.Add(4, 2, 2);
	index.Finish();
	EXPECT_EQ(index.Of(4), 2);
	Index<int> none;
	none.Finish();
	EXPECT_EQ(none.Of(0), std::nullopt);
}

TEST(InstanceRanges, OfTwoRunsThatShareAnInstanceTheFirstAddedHoldsIt)
{
	Index<int> index;
	index.Add(5, 10, 1);
	index.Add(0, 8, 2);
	index.Finish();
	EXPECT_EQ(index.Of(3), 2);
	EXPECT_EQ(index.Of(6), 1);
	EXPECT_EQ(index.Of(14), 1);
	EXPECT_EQ(index.Of(15), std::nullopt);
}

TEST(InstanceRanges, TheFindGivesTheSameRunAsAWalkOfAllRuns)
{
	std::mt19937 random(7);
	for (int round = 0; round < 200; ++round)
	{
		std::vector<std::tuple<uint32_t, uint32_t, int>> runs;
		Index<int> index;
		// Half of the rounds have runs side by side with no shared instance, the other half have runs anywhere
		const bool sideBySide = round % 2 == 0;
		uint32_t next = 0;
		const int count = static_cast<int>(random() % 12);
		for (int i = 0; i < count; ++i)
		{
			const uint32_t length = random() % 6;
			const uint32_t first = sideBySide ? next + random() % 3 : random() % 40;
			next = first + length;
			runs.emplace_back(first, length, i);
		}
		if (sideBySide)
		{
			std::shuffle(runs.begin(), runs.end(), random);
		}
		for (const auto& [first, length, value] : runs)
		{
			index.Add(first, length, value);
		}
		index.Finish();
		for (uint32_t instance = 0; instance < 60; ++instance)
		{
			EXPECT_EQ(index.Of(instance), WalkOf(runs, instance)) << "round " << round << " instance " << instance;
		}
	}
}
