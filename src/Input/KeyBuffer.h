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

#include <optional>

/// The keys that go down in one frame, before the game's key handling gets them
namespace openblack::input::key_buffer
{

/// The number of key downs that one frame can keep. The key downs after them in the same frame do nothing.
inline constexpr size_t k_Capacity = 128;

/// The modifier keys that are held as a key goes down, as bits. The left and the right key of each modifier give the
/// same bit. A modifier key that goes down holds its own bit.
namespace modifier
{
inline constexpr uint8_t k_Shift = 0x10;
inline constexpr uint8_t k_Ctrl = 0x20;
inline constexpr uint8_t k_Alt = 0x40;
} // namespace modifier

/// The modifier bits of the held Shift, Ctrl and Alt keys
[[nodiscard]] constexpr uint8_t Modifiers(bool shift, bool ctrl, bool alt) noexcept
{
	return static_cast<uint8_t>((shift ? modifier::k_Shift : 0U) | (ctrl ? modifier::k_Ctrl : 0U) |
	                            (alt ? modifier::k_Alt : 0U));
}

/// A key that goes down, with the modifier keys held at that time
struct KeyDown
{
	/// The key on the keyboard
	uint32_t key {0};
	/// The bits of the held modifier keys
	uint8_t modifiers {0};

	[[nodiscard]] constexpr bool operator==(const KeyDown&) const noexcept = default;
};

/// The key downs of one frame. A key down that is the same key, with the same modifiers, as the last key down that
/// the frame keeps does nothing. A repeat of a held key is a key down too. A key up does not go into the frame, so a
/// key that goes down, up and down again in one frame acts one time. Another key between the two key downs lets the
/// second key down act. When the frame keeps the full number of key downs, the key downs after them do nothing.
class Buffer
{
public:
	/// A new frame starts with no key downs
	constexpr void StartFrame() noexcept
	{
		_last.reset();
		_count = 0;
	}

	/// A key goes down: true when the frame keeps it and the key handling gets it, false when it does nothing
	[[nodiscard]] constexpr bool Add(KeyDown down) noexcept
	{
		if (_last == down || _count >= k_Capacity)
		{
			return false;
		}
		_last = down;
		++_count;
		return true;
	}

	/// The number of key downs that the frame keeps
	[[nodiscard]] constexpr size_t Count() const noexcept { return _count; }

private:
	std::optional<KeyDown> _last;
	size_t _count {0};
};

} // namespace openblack::input::key_buffer
