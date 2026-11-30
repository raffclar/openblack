/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>

#include <array>

#include <gtest/gtest.h>

#include "Resources/StreamedArt.h"

using namespace openblack::streamed_art;

TEST(StreamedArt, OnlyTheWebStreamsTheRawTextures)
{
#if defined(__EMSCRIPTEN__)
	EXPECT_TRUE(k_StreamsRawTextures);
#else
	EXPECT_FALSE(k_StreamsRawTextures);
#endif
}

TEST(StreamedArt, ATextureWhoseTexelsTheGameReadsNeverStreams)
{
	// The loader keeps the texels of a grey picture of one channel up to 64 texels a side
	EXPECT_FALSE(Streams(6 * 6));
	EXPECT_FALSE(Streams(32 * 32));
	EXPECT_FALSE(Streams(64 * 64));
	// The small pictures of three channels have too few bytes to need it
	EXPECT_FALSE(Streams(3 * 32 * 32));
	// A larger picture streams, with one channel or three
	EXPECT_TRUE(Streams(128 * 128));
	EXPECT_TRUE(Streams(3 * 40 * 40));
	EXPECT_TRUE(Streams(3 * 256 * 256));
}

TEST(StreamedArt, AColourStandInIsMidGreyAndAnAlphaStandInShowsNothing)
{
	constexpr std::array<uint8_t, 4> k_Grey {128, 128, 128, 255};
	constexpr std::array<uint8_t, 4> k_Nothing {0, 0, 0, 0};
	EXPECT_EQ(StandInTexel(TextureKind::Colour), k_Grey);
	EXPECT_EQ(StandInTexel(TextureKind::Alpha), k_Nothing);
}

TEST(StreamedArt, EachTexelOfTheStandInIsTheSame)
{
	for (const auto kind : {TextureKind::Colour, TextureKind::Alpha})
	{
		const auto texels = StandInTexels(kind);
		ASSERT_EQ(texels.size(), size_t {4} * k_StandInSide * k_StandInSide);
		const auto texel = StandInTexel(kind);
		for (size_t i = 0; i < texels.size(); ++i)
		{
			EXPECT_EQ(texels.at(i), texel.at(i % texel.size())) << i;
		}
	}
}

TEST(StreamedArt, OnlyTheWebStreamsThePackTextures)
{
#if defined(__EMSCRIPTEN__)
	EXPECT_TRUE(k_StreamsPackTextures);
#else
	EXPECT_FALSE(k_StreamsPackTextures);
#endif
}

TEST(StreamedArt, APackPictureWithItsOwnAlphaShowsNothingUntilItArrives)
{
	EXPECT_EQ(PackTextureKind({'D', 'X', 'T', '1'}), TextureKind::Colour);
	EXPECT_EQ(PackTextureKind({'D', 'X', 'T', '3'}), TextureKind::Alpha);
	EXPECT_EQ(PackTextureKind({'D', 'X', 'T', '5'}), TextureKind::Alpha);
}
