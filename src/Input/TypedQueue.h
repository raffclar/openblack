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
#include <optional>
#include <string>
#include <string_view>

#include <SDL_keycode.h>

/// How the desktop game gives the typed characters to its text boxes.
///
/// The game keeps the typed characters in one queue. Return, Backspace and Escape also go into this queue, as
/// characters. The box that has the keyboard takes one character from the queue in each frame. The other characters
/// wait for the next frames. The queue holds 15 characters: the game drops a character that comes while 15 wait. The
/// queue becomes empty when a different box gets the keyboard, when the game resets the input (before the first frame
/// of a game and after a save), and when the chat line closes on Escape or sends on Return. Each entry is one UTF-16
/// unit. The game keeps no surrogate pair together, so a full queue can drop the second half of a pair.
namespace openblack::input::typed_queue
{

/// The character of the Backspace key
inline constexpr char16_t k_Backspace = u'\b';
/// The character of the Return key and of the Enter key of the keypad
inline constexpr char16_t k_Return = u'\r';
/// The character of the Escape key
inline constexpr char16_t k_Escape = u'\x1b';
/// The number of characters that can wait in the queue
inline constexpr size_t k_MostWaiting = 15;

/// One entry of the queue: a typed character, and the modifier keys (SDL_Keymod) that were held with a key
struct Typed
{
	char16_t character {0};
	uint16_t modifiers {0};

	[[nodiscard]] constexpr bool operator==(const Typed&) const noexcept = default;
};

/// How a box takes the characters of the queue
enum class Taker : uint8_t
{
	/// A text box: Return, Backspace and Escape reach it only through the queue
	TextBox,
	/// The chat line: Escape closes it at once as a key, and the line empties the queue when it sends on Return
	ChatLine,
	/// A box with no text, such as the tattoo editor: each key reaches it at once, and its character also goes through
	/// the queue
	CharacterBox,
};

/// What the game does with a key that puts a character, while a box takes the characters
struct KeyRoute
{
	/// The queue becomes empty before the key acts
	bool emptyFirst {false};
	/// The character goes into the queue
	bool queue {false};
	/// The key also goes to the box at once
	bool atOnce {false};

	[[nodiscard]] constexpr bool operator==(const KeyRoute&) const noexcept = default;
};

/// What the game does with the character of a key (Return, Backspace or Escape) for a box that takes the characters
[[nodiscard]] constexpr KeyRoute RouteOfKey(Taker taker, char16_t character) noexcept
{
	switch (taker)
	{
	case Taker::ChatLine:
		if (character == k_Escape)
		{
			return {.emptyFirst = true, .queue = false, .atOnce = true};
		}
		return {.queue = true};
	case Taker::CharacterBox:
		return {.queue = true, .atOnce = true};
	case Taker::TextBox:
		break;
	}
	return {.queue = true};
}

/// Whether the queue becomes empty after a box took a character from it. The chat line empties the queue when Return
/// sends its text.
[[nodiscard]] constexpr bool EmptiesAfter(Taker taker, char16_t character) noexcept
{
	return taker == Taker::ChatLine && character == k_Return;
}

/// The character that a key puts into the queue. Only Return, the Enter key of the keypad, Backspace and Escape put a
/// character. The other keys do not.
[[nodiscard]] constexpr std::optional<char16_t> CharacterOfKey(int32_t key) noexcept
{
	switch (key)
	{
	case SDLK_RETURN:
	case SDLK_KP_ENTER:
		return k_Return;
	case SDLK_BACKSPACE:
		return k_Backspace;
	case SDLK_ESCAPE:
		return k_Escape;
	default:
		return std::nullopt;
	}
}

/// The key that a character of the queue gives to a box. Gives no key for a character that a text box takes as text.
[[nodiscard]] constexpr std::optional<int32_t> KeyOfCharacter(char16_t character) noexcept
{
	switch (character)
	{
	case k_Return:
		return SDLK_RETURN;
	case k_Backspace:
		return SDLK_BACKSPACE;
	case k_Escape:
		return SDLK_ESCAPE;
	default:
		return std::nullopt;
	}
}

/// Whether a UTF-16 code unit is the first half of a surrogate pair
[[nodiscard]] constexpr bool IsHighSurrogate(char16_t unit) noexcept
{
	return unit >= 0xD800 && unit <= 0xDBFF;
}

/// The queue of the typed characters
class TypedQueue
{
public:
	/// Adds an entry at the end of the queue. When 15 entries wait, the queue drops the entry and gives false.
	constexpr bool Push(Typed typed) noexcept
	{
		if (_count >= k_MostWaiting)
		{
			return false;
		}
		_ring.at((_first + _count) % _ring.size()) = typed;
		++_count;
		return true;
	}

	/// Adds the code units of a text, one entry for each unit, with no modifier keys. The queue drops the units that do
	/// not fit. Gives the number of units that the queue kept.
	constexpr size_t PushText(std::u16string_view text) noexcept
	{
		size_t kept = 0;
		for (const auto unit : text)
		{
			if (Push({.character = unit}))
			{
				++kept;
			}
		}
		return kept;
	}

	/// Removes the first entry and gives it. Gives nothing when the queue is empty.
	constexpr std::optional<Typed> Take() noexcept
	{
		if (_count == 0)
		{
			return std::nullopt;
		}
		const auto typed = _ring.at(_first);
		_first = (_first + 1) % _ring.size();
		--_count;
		return typed;
	}

	/// Removes the text of one character from the front of the queue. A surrogate pair comes out as one character, so
	/// that a box never gets half a character. Gives an empty text when the queue is empty.
	std::u16string TakeCharacter()
	{
		std::u16string text;
		const auto first = Take();
		if (!first.has_value())
		{
			return text;
		}
		text.push_back(first->character);
		if (IsHighSurrogate(first->character) && _count > 0)
		{
			text.push_back(Take()->character);
		}
		return text;
	}

	/// The first entry, which stays in the queue
	[[nodiscard]] constexpr std::optional<Typed> Front() const noexcept
	{
		return _count == 0 ? std::nullopt : std::optional<Typed>(_ring.at(_first));
	}

	/// Removes all the entries
	constexpr void Clear() noexcept
	{
		_first = 0;
		_count = 0;
	}

	[[nodiscard]] constexpr size_t Size() const noexcept { return _count; }
	[[nodiscard]] constexpr bool Empty() const noexcept { return _count == 0; }

private:
	std::array<Typed, k_MostWaiting> _ring {};
	size_t _first {0};
	size_t _count {0};
};

} // namespace openblack::input::typed_queue
