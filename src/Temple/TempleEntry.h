/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>
#include <utility>

#include "3D/TempleRoom.h"

namespace openblack::temple
{

/// The way into the temple that the player asked for. The game first draws a frame of the land for the picture of the
/// saved games. The player goes in after that frame.
///
/// A turn can play beside the draw of a frame. A tap in such a turn comes too late for the picture of that frame, so
/// the player goes in after the next frame.
class Entry
{
public:
	/// The player asks to go into the temple at a room
	void Ask(TempleRoom room) noexcept { _asked = Asked {.room = room, .inFrame = false}; }
	[[nodiscard]] bool IsAsked() const noexcept { return _asked.has_value(); }
	/// The game starts the draw of a frame, which takes the picture that the entry asked for before
	void FrameStarts() noexcept
	{
		if (_asked.has_value())
		{
			_asked->inFrame = true;
		}
	}
	/// The draw of the frame ends. Gives the room that the player goes into now, if the frame took the picture.
	[[nodiscard]] std::optional<TempleRoom> FrameEnds() noexcept
	{
		if (!_asked.has_value() || !_asked->inFrame)
		{
			return std::nullopt;
		}
		return std::exchange(_asked, std::nullopt)->room;
	}
	/// Forgets the entry, as the land goes. Gives whether the player asked for one.
	bool Forget() noexcept { return std::exchange(_asked, std::nullopt).has_value(); }

private:
	struct Asked
	{
		TempleRoom room;
		bool inFrame;
	};
	std::optional<Asked> _asked;
};

} // namespace openblack::temple
