/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Sound/SoundStartLog.h"

using openblack::audio::SoundStartLog;

TEST(SoundStartLog, KeepsTheRequestsInTheirOrder)
{
	SoundStartLog log;
	log.Record(3, 11, glm::vec3(1.0f, 2.0f, 3.0f), {});
	log.Record(4, 12, std::nullopt, "too far");
	const auto all = log.After(0);
	ASSERT_EQ(all.size(), 2);
	EXPECT_EQ(all[0].serial, 1);
	EXPECT_EQ(all[0].turn, 3);
	EXPECT_EQ(all[0].sound, 11);
	ASSERT_TRUE(all[0].position.has_value());
	EXPECT_EQ(all[0].position->z, 3.0f);
	EXPECT_TRUE(all[0].notStarted.empty());
	EXPECT_EQ(all[1].serial, 2);
	EXPECT_FALSE(all[1].position.has_value());
	EXPECT_EQ(all[1].notStarted, "too far");
}

TEST(SoundStartLog, GivesOnlyTheNewerRequests)
{
	SoundStartLog log;
	log.Record(1, 1, std::nullopt, {});
	log.Record(1, 2, std::nullopt, {});
	log.Record(2, 3, std::nullopt, {});
	const auto newer = log.After(2);
	ASSERT_EQ(newer.size(), 1);
	EXPECT_EQ(newer[0].sound, 3);
	EXPECT_TRUE(log.After(3).empty());
	EXPECT_EQ(log.NextSerial(), 4);
}

TEST(SoundStartLog, ForgetsTheOldestRequestWhenFull)
{
	SoundStartLog log;
	for (uint32_t i = 0; i < SoundStartLog::k_Capacity + 2; ++i)
	{
		log.Record(i, i, std::nullopt, {});
	}
	const auto all = log.After(0);
	ASSERT_EQ(all.size(), SoundStartLog::k_Capacity);
	EXPECT_EQ(all.front().serial, 3);
	EXPECT_EQ(all.back().serial, SoundStartLog::k_Capacity + 2);
}
