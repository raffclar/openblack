/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "JpegPicture.h"

#include <limits>
#include <memory>

// The decoder of the pictures stays private to this file
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#if defined(_MSC_VER) && !defined(__clang__)
// The compiler tells about unused functions of the decoder only at the end of the file
#pragma warning(disable : 4505)
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb_image.h>
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace openblack::jpeg_picture
{

std::optional<Picture> Decode(std::span<const uint8_t> bytes)
{
	if (bytes.empty() || bytes.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
	{
		return std::nullopt;
	}
	int width = 0;
	int height = 0;
	int channels = 0;
	constexpr int k_Rgb = 3;
	const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> rgb(
	    stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, k_Rgb),
	    &stbi_image_free);
	if (rgb == nullptr || width <= 0 || height <= 0)
	{
		return std::nullopt;
	}
	Picture picture {.width = static_cast<uint32_t>(width), .height = static_cast<uint32_t>(height), .bgrx = {}};
	const auto count = static_cast<size_t>(width) * static_cast<size_t>(height);
	picture.bgrx.resize(count * 4);
	for (size_t i = 0; i < count; ++i)
	{
		const auto* from = rgb.get() + (i * k_Rgb);
		auto* to = picture.bgrx.data() + (i * 4);
		to[0] = from[2];
		to[1] = from[1];
		to[2] = from[0];
		to[3] = 0;
	}
	return picture;
}

} // namespace openblack::jpeg_picture
