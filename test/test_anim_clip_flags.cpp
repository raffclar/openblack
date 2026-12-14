/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <limits>

#include <ANMFile.h>
#include <glm/mat4x4.hpp>
#include <gtest/gtest.h>

#include "3D/L3DAnim.h"

using namespace openblack;

namespace
{
/// A clip header with these flags and this stride, and no keyframes
anm::ANMFile Header(uint32_t flags, float stride)
{
	anm::ANMFile file;
	auto& header = file.GetHeader();
	header.unknown0x20 = 1000;
	header.unknown0x28 = stride;
	header.frameCount = 0;
	header.unknown0x50 = flags;
	return file;
}
} // namespace

TEST(AnimClipFlags, AClipWithNoStrideIsPlayedByTheClock)
{
	// The cow's eat clip in the game's pack has no stride and no mark to play by the clock
	L3DAnim clip;
	clip.Load(Header(0x50D, 0.0f));
	EXPECT_TRUE(clip.IsPlayedByTime());
	EXPECT_TRUE(clip.IsLooping());
}

TEST(AnimClipFlags, AClipWithAStrideBelowTheLimitIsPlayedByTheClock)
{
	// The lion's turn to the left in the game's pack
	L3DAnim clip;
	clip.Load(Header(0x50D, 0.024841630831360817f));
	EXPECT_TRUE(clip.IsPlayedByTime());
	clip.Load(Header(0x50D, -0.0499f));
	EXPECT_TRUE(clip.IsPlayedByTime());
}

TEST(AnimClipFlags, AClipWithAStrideAtOrAboveTheLimitKeepsTheFlagsOfItsFile)
{
	L3DAnim clip;
	clip.Load(Header(0x50D, L3DAnim::k_StationaryStride));
	EXPECT_FALSE(clip.IsPlayedByTime());
	clip.Load(Header(0x50D, -1.5f));
	EXPECT_FALSE(clip.IsPlayedByTime());
	clip.Load(Header(0x70D, 1.5f));
	EXPECT_TRUE(clip.IsPlayedByTime());
}

TEST(AnimClipFlags, AStrideThatIsNotANumberGetsTheMark)
{
	EXPECT_EQ(L3DAnim::FlagsWhenLoaded(0x100, std::numeric_limits<float>::quiet_NaN()), 0x300u);
	EXPECT_EQ(L3DAnim::FlagsWhenLoaded(0x100, 0.0f), 0x300u);
	EXPECT_EQ(L3DAnim::FlagsWhenLoaded(0x100, 0.05f), 0x100u);
}
