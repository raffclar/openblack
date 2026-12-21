/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <sstream>

#include <gtest/gtest.h>

#include "ScriptHeaders/ScriptLineRecord.h"

using openblack::script::ScriptLineRecord;

TEST(ScriptLineRecord, EachLineAndNativeIsCountedApart)
{
	ScriptLineRecord record;
	record.Record("Intro.txt", 12, 5, "WAIT", 3);
	record.Record("Intro.txt", 12, 5, "WAIT", 4);
	record.Record("Intro.txt", 12, 7, "RUN_TEXT", 4);
	record.Record("Alpha.txt", 40, 5, "WAIT", 9);
	const auto entries = record.Entries();
	ASSERT_EQ(entries.size(), 3u);
	EXPECT_EQ(entries[0].file, "Alpha.txt");
	EXPECT_EQ(entries[1].file, "Intro.txt");
	EXPECT_EQ(entries[1].native, 5u);
	EXPECT_EQ(entries[1].calls, 2u);
	EXPECT_EQ(entries[1].firstTurn, 3u);
	EXPECT_EQ(entries[2].nativeName, "RUN_TEXT");
	EXPECT_EQ(entries[2].calls, 1u);
}

TEST(ScriptLineRecord, AStubCallMarksTheLastCall)
{
	ScriptLineRecord record;
	record.MarkLastAsStub();
	record.Record("Intro.txt", 12, 5, "WAIT", 3);
	record.Record("Intro.txt", 13, 9, "THING_PLAY_ANIM", 3);
	record.MarkLastAsStub();
	record.Record("Intro.txt", 12, 5, "WAIT", 4);
	const auto entries = record.Entries();
	ASSERT_EQ(entries.size(), 2u);
	EXPECT_EQ(entries[0].stubCalls, 0u);
	EXPECT_EQ(entries[1].stubCalls, 1u);
}

TEST(ScriptLineRecord, TheTableHasOneRowForEachEntry)
{
	ScriptLineRecord record;
	record.Record("Intro.txt", 12, 5, "WAIT", 3);
	std::ostringstream out;
	record.WriteTable(out);
	EXPECT_EQ(out.str(), "file\tline\tnative\tname\tcalls\tstub_calls\tfirst_turn\nIntro.txt\t12\t5\tWAIT\t1\t0\t3\n");
	record.Clear();
	EXPECT_TRUE(record.Entries().empty());
}
