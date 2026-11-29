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

#include <memory>
#include <span>
#include <string_view>

#include "Graphics/Texture2D.h"

/// The raw files of Data/Textures that the game reads for itself: the front end sheets that it cuts into pictures, the
/// sheets that it paints symbols into and the parchment that it writes text on. The texture cache holds the bytes of each
/// file, so the game reads no such file from the disk itself. The cache loads a file when it is first asked for.
namespace openblack::resources::raw_sources
{

/// The bytes of one raw file, held by the texture cache for as long as the value lives
class Source
{
public:
	Source() = default;
	explicit Source(std::shared_ptr<const graphics::Texture2D> texture)
	    : _texture(std::move(texture))
	{
	}

	/// The bytes of the file, none when the file is not there
	[[nodiscard]] std::span<const uint8_t> Bytes() const
	{
		return _texture != nullptr ? _texture->GetTexels() : std::span<const uint8_t> {};
	}
	[[nodiscard]] bool Empty() const { return Bytes().empty(); }

private:
	std::shared_ptr<const graphics::Texture2D> _texture;
};

/// The raw file "<name>.raw" of Data/Textures. The cache loads it at the first call. The result is empty when the file is
/// not there.
[[nodiscard]] Source Acquire(std::string_view name);

/// Lets the cache drop the file, for a file that the game needs only for a short time. The values that hold the bytes
/// keep them.
void Release(std::string_view name);

} // namespace openblack::resources::raw_sources
