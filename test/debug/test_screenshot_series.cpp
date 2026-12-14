/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <filesystem>
#include <limits>
#include <vector>

#include <Debug/ScreenshotSeries.h>
#include <gtest/gtest.h>

using openblack::screenshot_series::NextFrameAfter;
using openblack::screenshot_series::PathOf;
using openblack::screenshot_series::Series;

namespace
{

/// The frames of all the pictures of a series, as the game asks for them one after the other
std::vector<uint32_t> FramesOf(const Series& series)
{
	std::vector<uint32_t> frames {series.first};
	while (const auto next = NextFrameAfter(series, frames.back()))
	{
		frames.push_back(*next);
	}
	return frames;
}

} // namespace

TEST(ScreenshotSeries, OnePictureKeepsThePath)
{
	const Series series {.first = 300, .count = 1, .every = 1, .path = "Profiles/shot.png"};
	EXPECT_EQ(PathOf(series, 300), std::filesystem::path("Profiles/shot.png"));
	EXPECT_FALSE(NextFrameAfter(series, 300).has_value());
	EXPECT_EQ(FramesOf(series), (std::vector<uint32_t> {300}));
}

TEST(ScreenshotSeries, EachPictureGetsItsFrameNumber)
{
	const Series series {.first = 1200, .count = 3, .every = 1, .path = "Profiles/rec.png"};
	EXPECT_EQ(PathOf(series, 1200), std::filesystem::path("Profiles/rec_001200.png"));
	EXPECT_EQ(PathOf(series, 7), std::filesystem::path("Profiles/rec_000007.png"));
	EXPECT_EQ(PathOf(series, 12345678), std::filesystem::path("Profiles/rec_12345678.png"));
}

TEST(ScreenshotSeries, APathWithNoFolderStaysWithNoFolder)
{
	const Series series {.first = 5, .count = 2, .every = 1, .path = "shot.png"};
	EXPECT_EQ(PathOf(series, 5), std::filesystem::path("shot_000005.png"));
}

TEST(ScreenshotSeries, EachFrameGivesConsecutiveFrames)
{
	const Series series {.first = 100, .count = 4, .every = 1, .path = "rec.png"};
	EXPECT_EQ(FramesOf(series), (std::vector<uint32_t> {100, 101, 102, 103}));
}

TEST(ScreenshotSeries, EveryFewFramesSkipsTheFramesBetween)
{
	const Series series {.first = 100, .count = 3, .every = 5, .path = "rec.png"};
	EXPECT_EQ(FramesOf(series), (std::vector<uint32_t> {100, 105, 110}));
	// A frame between two pictures gives the next picture
	EXPECT_EQ(NextFrameAfter(series, 102), 105u);
	// After the last picture there is no picture
	EXPECT_FALSE(NextFrameAfter(series, 110).has_value());
	EXPECT_FALSE(NextFrameAfter(series, 500).has_value());
}

TEST(ScreenshotSeries, AFrameBeforeTheSeriesGivesTheFirstPicture)
{
	const Series series {.first = 100, .count = 3, .every = 5, .path = "rec.png"};
	EXPECT_EQ(NextFrameAfter(series, 0), 100u);
	EXPECT_EQ(NextFrameAfter(series, 99), 100u);
}

TEST(ScreenshotSeries, ZeroFramesBetweenIsOne)
{
	const Series series {.first = 10, .count = 3, .every = 0, .path = "rec.png"};
	EXPECT_EQ(FramesOf(series), (std::vector<uint32_t> {10, 11, 12}));
}

TEST(ScreenshotSeries, NoPictureAfterTheLastFrameNumber)
{
	constexpr auto k_Last = std::numeric_limits<uint32_t>::max();
	const Series series {.first = k_Last - 1, .count = 10, .every = 2, .path = "rec.png"};
	EXPECT_FALSE(NextFrameAfter(series, k_Last - 1).has_value());
}
