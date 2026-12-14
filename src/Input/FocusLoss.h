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

/// What the desktop game does with the mouse of the desk when its window loses the focus, and how it reads the wheel
namespace openblack::input::focus_loss
{

/// The mouse buttons that the game let go of when the window lost the focus.
///
/// When the window loses the focus, or the player switches to another app, the game lets go of every held button at
/// once. The window system keeps a held button down until the window gets the focus again, and then it sends the let go
/// of the button. The game ignores that second let go, because it let go of the button already. A released button reads
/// up until the window system sends its let go or a new press.
class ReleasedButtons
{
public:
	/// The window lost the focus. Gives the buttons that the game lets go of now: the held buttons that it did not let go
	/// of before. The mask uses the SDL_BUTTON values.
	[[nodiscard]] constexpr uint32_t LoseFocus(uint32_t held) noexcept
	{
		const uint32_t letGo = held & ~_released;
		_released |= letGo;
		return letGo;
	}

	/// Whether a press or a let go of a button of the desk mouse goes to the game. The first let go of a released button
	/// does not go to the game. A press of a released button goes to the game.
	[[nodiscard]] constexpr bool Admit(bool down, uint8_t button) noexcept
	{
		const uint32_t mask = Mask(button);
		const bool released = (_released & mask) != 0;
		_released &= ~mask;
		return down || !released;
	}

	/// The buttons that the game reads as held, from the buttons that the window system holds
	[[nodiscard]] constexpr uint32_t Held(uint32_t deviceHeld) const noexcept { return deviceHeld & ~_released; }

	/// The buttons that the game let go of and that wait for their let go from the window system
	[[nodiscard]] constexpr uint32_t Released() const noexcept { return _released; }

private:
	[[nodiscard]] static constexpr uint32_t Mask(uint8_t button) noexcept
	{
		return button == 0 || button > 32 ? 0u : 1u << (button - 1u);
	}

	uint32_t _released {0};
};

/// The units of the game's wheel reading for one notch of the wheel
constexpr int32_t k_WheelUnitsPerNotch = 120;
/// The game ignores the turn of the wheel of one reading when it is this many units or more
constexpr int32_t k_WheelReadingLimit = 2000;

/// The units that the game adds from the turn of the wheel of one reading. The game reads the wheel once a frame. It
/// keeps only the low 16 bits of the reading, as a signed number. A forward turn of 2000 units or more (about 17 notches)
/// gives 0. A backward turn has no limit.
[[nodiscard]] constexpr int32_t KeptWheelUnits(int32_t units) noexcept
{
	const auto low = static_cast<int16_t>(static_cast<uint16_t>(static_cast<uint32_t>(units) & 0xFFFFu));
	return low >= k_WheelReadingLimit ? 0 : low;
}

/// The units of the game's wheel reading for a turn of the wheel in notches. A part of a notch, from a mouse with a fine
/// wheel, gives a part of the units.
[[nodiscard]] int32_t WheelUnits(float notches) noexcept;

/// Whether the game keeps the turn of the wheel of one frame, in notches
[[nodiscard]] bool KeepsWheelReading(float notches) noexcept;

} // namespace openblack::input::focus_loss
