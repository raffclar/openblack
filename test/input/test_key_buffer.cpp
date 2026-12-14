/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Input/KeyBuffer.h"

using namespace openblack::input::key_buffer;

namespace
{
constexpr uint32_t k_KeyP = 19;
constexpr uint32_t k_KeyM = 16;
} // namespace

TEST(KeyBuffer, TheSecondDownOfAKeyInOneFrameDoesNothing)
{
	Buffer buffer;
	buffer.StartFrame();
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
	// A repeat of the held key, or a second press after a key up in the same frame
	EXPECT_FALSE(buffer.Add({.key = k_KeyP}));
	EXPECT_FALSE(buffer.Add({.key = k_KeyP}));
	EXPECT_EQ(buffer.Count(), 1U);
}

TEST(KeyBuffer, TheSameKeyWithOtherModifiersActs)
{
	Buffer buffer;
	buffer.StartFrame();
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
	EXPECT_TRUE(buffer.Add({.key = k_KeyP, .modifiers = modifier::k_Shift}));
	EXPECT_FALSE(buffer.Add({.key = k_KeyP, .modifiers = modifier::k_Shift}));
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
}

TEST(KeyBuffer, AnotherKeyBetweenLetsTheSecondDownAct)
{
	Buffer buffer;
	buffer.StartFrame();
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
	EXPECT_TRUE(buffer.Add({.key = k_KeyM}));
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
	EXPECT_EQ(buffer.Count(), 3U);
}

TEST(KeyBuffer, ANewFrameForgetsTheLastKey)
{
	Buffer buffer;
	buffer.StartFrame();
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
	buffer.StartFrame();
	EXPECT_EQ(buffer.Count(), 0U);
	// The repeats of a held key act one time in each frame
	EXPECT_TRUE(buffer.Add({.key = k_KeyP}));
	EXPECT_FALSE(buffer.Add({.key = k_KeyP}));
}

TEST(KeyBuffer, AFullFrameKeepsNoMoreKeyDowns)
{
	Buffer buffer;
	buffer.StartFrame();
	for (size_t i = 0; i < k_Capacity; ++i)
	{
		EXPECT_TRUE(buffer.Add({.key = (i % 2 == 0) ? k_KeyP : k_KeyM}));
	}
	EXPECT_FALSE(buffer.Add({.key = 30}));
	EXPECT_EQ(buffer.Count(), k_Capacity);
	buffer.StartFrame();
	EXPECT_TRUE(buffer.Add({.key = 30}));
}

TEST(KeyBuffer, EachSideOfAModifierGivesTheSameBit)
{
	static_assert(Modifiers(false, false, false) == 0);
	static_assert(Modifiers(true, false, false) == 0x10);
	static_assert(Modifiers(false, true, false) == 0x20);
	static_assert(Modifiers(false, false, true) == 0x40);
	static_assert(Modifiers(true, true, true) == 0x70);
	Buffer buffer;
	buffer.StartFrame();
	EXPECT_TRUE(buffer.Add({.key = k_KeyP, .modifiers = Modifiers(true, false, false)}));
	EXPECT_FALSE(buffer.Add({.key = k_KeyP, .modifiers = modifier::k_Shift}));
}
