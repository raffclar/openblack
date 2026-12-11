/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <algorithm>

/// The rules of the scroll bar of a list in a dialog box, as the game uses them. All values are units of the dialog
/// space. The scroll is the distance that the items moved up.
namespace openblack::gui::list_scroll
{

/// The items of the list fit the box when they take this much less than the height of the box, or more
constexpr int k_Margin = 8;
/// The thumb is this far in from the top and the bottom of the bar
constexpr int k_ThumbInset = 3;
/// A page of the scroll bar is the width of the list less this
constexpr int k_PageLess = 20;

/// Whether the list needs its scroll bar: the items take more than the height of the box less the margin
[[nodiscard]] constexpr bool NeedsBar(int content, int height) noexcept
{
	return content > height - k_Margin;
}

/// The most that the list scrolls: the last item then stops the margin above the bottom of the box
[[nodiscard]] constexpr int MostScroll(int content, int height) noexcept
{
	return std::max(0, content - height + k_Margin);
}

/// The scroll cut to the range of the list. The game keeps the scroll as a whole number.
[[nodiscard]] constexpr int Held(int scroll, int content, int height) noexcept
{
	return scroll <= 0 ? 0 : std::min(scroll, MostScroll(content, height));
}

/// The top and the bottom of a thumb, in the dialog space
struct Thumb
{
	int top;
	int bottom;
};

/// The thumb that the list draws in its bar, between the top and the bottom of the box. With items that fit the box
/// (a bar that the game does not show), the thumb fills the bar.
[[nodiscard]] inline Thumb DrawnThumb(int top, int height, int content, int scroll)
{
	const auto track = static_cast<double>(height - (2 * k_ThumbInset));
	if (!NeedsBar(content, height) || content <= 0)
	{
		return {.top = top + k_ThumbInset, .bottom = top + k_ThumbInset + static_cast<int>(track)};
	}
	const auto total = static_cast<double>(content);
	const auto start = static_cast<int>(static_cast<double>(scroll) / total * track);
	const auto end = static_cast<int>(static_cast<double>(height + scroll - k_Margin) / total * track);
	return {.top = top + k_ThumbInset + start, .bottom = top + k_ThumbInset + end};
}

/// The part of the bar that a press takes as a press on the thumb. The game measures it over the whole height of the
/// box, without the insets of the drawn thumb, thus it is not the drawn thumb.
[[nodiscard]] inline Thumb PressedThumb(int top, int height, int content, int scroll)
{
	if (content <= 0)
	{
		return {.top = top, .bottom = top + height};
	}
	const auto total = static_cast<double>(content);
	const auto full = static_cast<double>(height);
	return {.top = static_cast<int>(static_cast<double>(top) + (static_cast<double>(scroll) / total * full)),
	        .bottom =
	            static_cast<int>(static_cast<double>(top) + (static_cast<double>(height + scroll - k_Margin) / total * full))};
}

/// The scroll while the thumb is dragged: the scroll at the press and the distance that the pointer moved, as a part of
/// the height of the box
[[nodiscard]] inline int DraggedScroll(int scrollAtPress, int moved, int content, int height)
{
	if (height <= 0)
	{
		return Held(scrollAtPress, content, height);
	}
	const auto scroll = (static_cast<double>(moved) * static_cast<double>(content) / static_cast<double>(height)) +
	                    static_cast<double>(scrollAtPress);
	return Held(static_cast<int>(scroll), content, height);
}

/// The scroll after a press on the bar above or below the thumb. The game moves the scroll by the width of the list
/// less 20, not by its height.
[[nodiscard]] constexpr int PagedScroll(int scrollAtPress, bool up, int width, int content, int height) noexcept
{
	const auto page = std::max(0, width - k_PageLess);
	return Held(up ? scrollAtPress - page : scrollAtPress + page, content, height);
}

} // namespace openblack::gui::list_scroll
