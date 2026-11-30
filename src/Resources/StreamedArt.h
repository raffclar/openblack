/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>

#include "Common/Platform.h"

/// The art that the web game can draw before it arrives. The web game gets each file from the site when the game first
/// reads it. A streamed texture (see ResourceManager::Stream) shows a small stand-in until the loading threads load it,
/// so that the draw never waits for the site. The desktop game reads all the art at the start and streams nothing.
namespace openblack::streamed_art
{

/// The web game streams the raw textures of the folder Data/Textures
inline constexpr bool k_StreamsRawTextures = k_Platform == Platform::Web;

/// The loader keeps the texels of a grey picture of one channel up to this side, because the game also reads them
inline constexpr uint16_t k_LargestKeptSide = 64;

/// Whether the web game can stream a raw texture of this number of bytes. A texture whose texels the game reads must be
/// there when the game reads them, so the texture never streams. A raw file of at most k_LargestKeptSide texels a side
/// and one channel has at most this number of bytes.
[[nodiscard]] constexpr bool Streams(size_t bytes)
{
	return bytes > static_cast<size_t>(k_LargestKeptSide) * k_LargestKeptSide;
}

/// What a texture gives to the draw
enum class TextureKind : uint8_t
{
	/// Colours, with or without an alpha
	Colour,
	/// The alpha of the colour texture beside it
	Alpha,
};

/// The side of a stand-in texture, in texels
inline constexpr uint16_t k_StandInSide = 2;

/// The texel of the stand-in of a texture, red, green, blue and alpha. A colour texture shows a mid grey with full
/// alpha. An alpha texture shows nothing, so that a picture with an alpha texture is not on the screen until its
/// texture arrives.
[[nodiscard]] constexpr std::array<uint8_t, 4> StandInTexel(TextureKind kind)
{
	return kind == TextureKind::Colour ? std::array<uint8_t, 4> {128, 128, 128, 255} : std::array<uint8_t, 4> {0, 0, 0, 0};
}

/// The web game streams the textures of the mesh pack when the site gives the list of the places of its blocks
inline constexpr bool k_StreamsPackTextures = k_Platform == Platform::Web;

/// What the stand-in of a texture of the mesh pack gives, by the four letters of the format of its picture. A DXT1
/// picture shows the mid grey of a colour texture. A picture of another format has an alpha of its own, which can cut
/// holes in a model (for example the leaves of a tree), so it shows nothing until it arrives.
[[nodiscard]] constexpr TextureKind PackTextureKind(const std::array<char, 4>& format)
{
	return format == std::array<char, 4> {'D', 'X', 'T', '1'} ? TextureKind::Colour : TextureKind::Alpha;
}

/// The texels of the stand-in of a texture, k_StandInSide texels a side, four bytes a texel
[[nodiscard]] constexpr std::array<uint8_t, 4 * k_StandInSide * k_StandInSide> StandInTexels(TextureKind kind)
{
	std::array<uint8_t, 4 * k_StandInSide * k_StandInSide> texels {};
	const auto texel = StandInTexel(kind);
	for (size_t i = 0; i < texels.size(); ++i)
	{
		texels.at(i) = texel.at(i % texel.size());
	}
	return texels;
}

} // namespace openblack::streamed_art
