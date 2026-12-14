/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include <glm/vec2.hpp>

/// When the game loses the pictures of the land's block textures. The game keeps each block texture in the video memory.
/// When the window becomes an icon, and when the display mode changes, the game releases all of this memory. Each block
/// then paints all of its texture again: its footprints, its snow and its baked shadows as they are now. A block that
/// kept an old picture, as after a thing moved with no paint, then shows its things as they are.
///
/// The game also releases the memory of one texture when another texture needs its place, and when a film needs places
/// that are not free. This occurs only when all the places are full. With the most memory that the game uses by
/// default, the places do not become full, thus these releases do not occur.
namespace openblack::graphics::land_texture_loss
{

/// The state of the window that the land's block textures depend on
struct Window
{
	/// The size of the window, in pixels. Some systems give a window that is an icon no area.
	glm::ivec2 size {0};
	/// The window is an icon
	bool minimised {false};

	bool operator==(const Window&) const = default;
};

/// Finds each time that the game loses the pictures of the land's block textures, from the state of the window at each
/// frame. The game paints a lost block again when it next draws the block, thus the loss counts when the window shows
/// again after it was an icon. The first state is the start, which paints each block anyway.
class Watch
{
public:
	/// True one time for each loss
	[[nodiscard]] constexpr bool Lost(Window window) noexcept
	{
		if (!_last.has_value())
		{
			_last = window;
			return false;
		}
		if (window.minimised || window.size.x <= 0 || window.size.y <= 0)
		{
			_wasMinimised = _wasMinimised || !_last->minimised;
			_last->minimised = true;
			return false;
		}
		const bool lost = _wasMinimised || window.size != _last->size;
		_wasMinimised = false;
		_last = window;
		return lost;
	}

private:
	std::optional<Window> _last;
	/// The window became an icon after the last state that it showed
	bool _wasMinimised {false};
};

} // namespace openblack::graphics::land_texture_loss
