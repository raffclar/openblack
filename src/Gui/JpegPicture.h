/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>
#include <span>
#include <vector>

/// The pictures of the screens of Creature Isle, which are JPEG files
namespace openblack::jpeg_picture
{

/// A picture as blue, green, red and an unused byte for each pixel, row by row from the top
struct Picture
{
	uint32_t width {0};
	uint32_t height {0};
	std::vector<uint8_t> bgrx;
};

/// The picture of the bytes of a JPEG file. None when the bytes are not a JPEG picture that the decoder can read.
[[nodiscard]] std::optional<Picture> Decode(std::span<const uint8_t> bytes);

} // namespace openblack::jpeg_picture
