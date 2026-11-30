/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <filesystem>
#include <limits>
#include <optional>
#include <string>

/// A series of pictures of the game that a tool asks for on the command line: a picture at a first frame, then one
/// picture each so many frames, up to a count. A lane records the game in motion with it where the browser cannot
/// record the game canvas (Firefox cannot capture a canvas that a worker draws to).
namespace openblack::screenshot_series
{

/// The number of digits of the frame number in the name of a picture of a series
inline constexpr std::size_t k_FrameDigits = 6;

struct Series
{
	/// The frame of the first picture
	uint32_t first {0};
	/// The number of pictures. One picture keeps the path as it is.
	uint32_t count {1};
	/// The frames from one picture to the next. Zero is one.
	uint32_t every {1};
	/// The path of the picture. With more than one picture, each picture adds its frame number to the name.
	std::filesystem::path path;
};

/// The path of the picture of a frame. With one picture it is the path of the series. With more, the name gets the frame
/// number with zeros before it: "shot.png" at frame 1200 gives "shot_001200.png", in the same folder.
[[nodiscard]] inline std::filesystem::path PathOf(const Series& series, uint32_t frame)
{
	if (series.count <= 1)
	{
		return series.path;
	}
	auto number = std::to_string(frame);
	if (number.size() < k_FrameDigits)
	{
		number.insert(0, k_FrameDigits - number.size(), '0');
	}
	auto name = series.path.stem();
	name += "_" + number;
	name += series.path.extension();
	return series.path.parent_path() / name;
}

/// The frame of the next picture of the series after a frame, or none when the series has no picture after it. A
/// series of one picture has nothing after its picture.
[[nodiscard]] inline std::optional<uint32_t> NextFrameAfter(const Series& series, uint32_t frame)
{
	if (series.count == 0)
	{
		return std::nullopt;
	}
	if (frame < series.first)
	{
		return series.first;
	}
	const uint64_t every = series.every == 0 ? 1 : series.every;
	// The pictures at or before the frame
	const uint64_t taken = (static_cast<uint64_t>(frame) - series.first) / every + 1;
	if (taken >= series.count)
	{
		return std::nullopt;
	}
	const uint64_t next = series.first + taken * every;
	if (next > std::numeric_limits<uint32_t>::max())
	{
		return std::nullopt;
	}
	return static_cast<uint32_t>(next);
}

} // namespace openblack::screenshot_series
