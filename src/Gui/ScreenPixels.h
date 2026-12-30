/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstdlib>

#include <algorithm>
#include <optional>
#include <utility>

#include <glm/vec2.hpp>

#include "Graphics/PixelCentres.h"

/// The pixel rules of the game's screen draws. The game puts the centre of a pixel at whole coordinates, and a modern
/// renderer puts it half a pixel further right and down. Thus a screen quad of the game reads its texture half a pixel
/// further on than the same quad in a modern renderer.
namespace openblack::gui::screen_pixels
{

/// How a screen draw of the game places the corners that it gets
enum class Corners : uint8_t
{
	/// The corners stay where they are, as the game's text, mouse pictures, gesture pictures and filled rectangles do
	AsGiven,
	/// The corners move half a pixel right and down, as the game's box draw does: the boxes, buttons, key caps, glows,
	/// arrows and the pointer
	BoxDraw,
};

/// The distance from the game's centre of a pixel to the centre of the same pixel in a modern renderer. The 3D views
/// use the same distance.
constexpr float k_PixelCentre = graphics::pixel_centres::k_GameToModern;
/// The distance that the game's box draw moves each corner, right and down
constexpr float k_BoxDrawShift = 0.5f;

/// The distance that a draw moves the corners that it gets, on the game's screen
[[nodiscard]] constexpr float CornerShift(Corners corners) noexcept
{
	return corners == Corners::BoxDraw ? k_BoxDrawShift : 0.0f;
}

/// The point in the render target of a corner on the game's screen. The game and the target then fill the same pixels,
/// and each pixel reads the same point of the texture.
[[nodiscard]] constexpr glm::vec2 ToTarget(glm::vec2 corner, Corners corners) noexcept
{
	return corner + (CornerShift(corners) + k_PixelCentre);
}

/// The first pixel inside a clip edge on the game's screen. The game shows a pixel when its centre is on or after the
/// edge, and the edge moves with the corners of the draw. The pixel is in 0 to most.
[[nodiscard]] inline uint16_t ClipEdge(float edge, Corners corners, uint16_t most) noexcept
{
	const auto first = std::ceil(edge + CornerShift(corners));
	return static_cast<uint16_t>(std::clamp(first, 0.0f, static_cast<float>(most)));
}

/// The pixels that a line fills, on the game's screen, from the first to the last in each direction
struct LineSpan
{
	glm::ivec2 first;
	glm::ivec2 last;
};

/// The pixels that the game's line draw fills for a line along a row or a column, between the pixels `from` and `to`.
/// The game adds half a pixel to the two ends, thus the line runs on the boundary between two rows (or two columns).
/// The graphics card fills a pixel when the line leaves the diamond round the centre of the pixel. The diamond keeps its
/// bottom corner, and also its right corner for a line along a column. Thus:
/// - a line along a row fills that row, from the pixel after the left end to the right end;
/// - a line along a column fills that column, from the pixel under the top end to the bottom end.
/// The end of the line is in no diamond, thus the last pixel rule of the game adds no pixel. A line of no length fills
/// no pixel. ForEachLineSpan gives the pixels of a slanted line.
[[nodiscard]] constexpr std::optional<LineSpan> LinePixels(glm::ivec2 from, glm::ivec2 to) noexcept
{
	if (from.y == to.y && from.x != to.x)
	{
		return LineSpan {.first = {std::min(from.x, to.x) + 1, from.y}, .last = {std::max(from.x, to.x), from.y}};
	}
	if (from.x == to.x && from.y != to.y)
	{
		return LineSpan {.first = {from.x, std::min(from.y, to.y) + 1}, .last = {from.x, std::max(from.y, to.y)}};
	}
	return std::nullopt;
}

/// The smallest whole number that is not less than a fraction. The divisor is more than 0.
[[nodiscard]] constexpr int64_t CeilOfFraction(int64_t dividend, int64_t divisor) noexcept
{
	const auto cut = dividend / divisor;
	return dividend % divisor > 0 ? cut + 1 : cut;
}

/// Gives the pixels that the game's line draw fills for a line between the pixels `from` and `to`, with any slope. The
/// two ends are half a pixel right of and below the centres of these pixels (see LinePixels). Thus:
/// - a line that is as wide as it is high, or wider, fills one pixel in each column. The columns start after the left end
///   and stop at the right end. The pixel is the one whose centre is less than half a pixel from the line, up or down.
/// - a line that is higher than it is wide fills one pixel in each row in the same way, from the row under the top end to
///   the row of the bottom end.
/// A line that crosses half-way between two pixels fills the upper pixel, or the left pixel. The line touches the bottom
/// corner or the right corner of the diamond of that pixel, and the diamond keeps these corners.
/// The direction of the line does not matter. The function joins the pixels that touch in one row or one column to one
/// span, from left to right or from top to bottom.
template <std::invocable<const LineSpan&> Visitor>
void ForEachLineSpan(glm::ivec2 from, glm::ivec2 to, const Visitor& visit)
{
	if (const auto straight = LinePixels(from, to); straight.has_value())
	{
		visit(*straight);
		return;
	}
	if (from == to)
	{
		return;
	}
	const auto width = std::abs(int64_t {to.x} - from.x);
	const auto height = std::abs(int64_t {to.y} - from.y);
	// The line goes one pixel at a time along its longer side, from its left end or its top end
	const auto along = width >= height ? 0 : 1;
	const auto across = 1 - along;
	const auto [start, end] = from[along] < to[along] ? std::pair {from, to} : std::pair {to, from};
	const auto length = int64_t {end[along]} - start[along];
	const auto rise = int64_t {end[across]} - start[across];
	std::optional<LineSpan> span;
	for (int64_t step = 1; step <= length; ++step)
	{
		glm::ivec2 pixel {};
		pixel[along] = static_cast<int>(start[along] + step);
		pixel[across] = static_cast<int>(start[across] + CeilOfFraction(((2 * step) - 1) * rise, 2 * length));
		if (span.has_value() && span->last[across] == pixel[across])
		{
			span->last = pixel;
			continue;
		}
		if (span.has_value())
		{
			visit(*span);
		}
		span = LineSpan {.first = pixel, .last = pixel};
	}
	visit(*span);
}

} // namespace openblack::gui::screen_pixels
