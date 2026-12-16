/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Graphics/MemoryRefusal.h"

using openblack::graphics::IsMemoryRefusal;

TEST(MemoryRefusal, ANoteOfARefusalIsAWarning)
{
	EXPECT_TRUE(IsMemoryRefusal("Graphics memory refused: texture 12 (65536 bytes) is left out."));
	EXPECT_TRUE(IsMemoryRefusal("Graphics memory refused"));
}

TEST(MemoryRefusal, OtherNotesAreNot)
{
	EXPECT_FALSE(IsMemoryRefusal(""));
	EXPECT_FALSE(IsMemoryRefusal("Create scratch staging buffer 0"));
	EXPECT_FALSE(IsMemoryRefusal("Init error: Graphics memory refused"));
}
