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
#include <functional>
#include <optional>
#include <string>

#include <glm/vec2.hpp>

/// The trial clock of Creature Isle. The scripts start it, stop it and read it, and the game shows it in a place of the
/// screen. The base game has another countdown timer (see ScriptTimers.h).
namespace openblack::script::isle_clock
{

/// The clock counts game turns up or down. It does not stop at zero: the scripts test for a time of zero or less, and
/// stop the clock themselves.
class IsleCountdownClock
{
public:
	/// Starts the clock for some seconds. The turns are the whole turns in a second times the seconds, cut to a whole
	/// number.
	void Start(bool countUp, float seconds, uint32_t turnMs);
	/// Stops the clock and hides it. The time stays, and the scripts can still read it.
	void End() { _running = false; }
	/// The place of the screen where the clock shows: 1 to 7, or 0 to show it nowhere. The scripts give it as a whole
	/// number.
	void SetDrawPlace(int32_t place) { _drawPlace = place; }
	/// Moves the clock on by one game turn while it runs
	void ProcessTurn();
	/// A new land starts with a clock that does not run
	void Reset() { *this = {}; }

	[[nodiscard]] bool IsRunning() const { return _running; }
	[[nodiscard]] bool CountsUp() const { return _countUp; }
	[[nodiscard]] int32_t GetTurns() const { return _turns; }
	[[nodiscard]] int32_t GetDrawPlace() const { return _drawPlace; }
	/// The time of the clock in seconds. It can be below zero.
	[[nodiscard]] float GetSeconds(uint32_t turnMs) const;
	/// The game shows the clock while it runs and its place is not zero
	[[nodiscard]] bool IsShown() const;
	/// No script used the clock since the land started. A save keeps the clock only when a script used it.
	[[nodiscard]] bool IsUnused() const { return !_running && !_countUp && _turns == 0 && _drawPlace == 0; }

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self._running, self._countUp, self._turns, self._drawPlace);
	}

private:
	bool _running {false};
	bool _countUp {false};
	int32_t _turns {0};
	int32_t _drawPlace {0};
};

/// The colour of the clock, as 0xAARRGGBB: red below 10 seconds, yellow below 15, green below 20, else white
[[nodiscard]] uint32_t ColourFor(float seconds);

/// The words of the clock: minutes, seconds and hundredths ("02:15.40"). The colon shows in the first half of each
/// second, and a space replaces it in the second half. A time below zero shows without its sign.
[[nodiscard]] std::u16string TextFor(float seconds);

/// One character of the clock on the screen, from the top left corner of its cell
struct Glyph
{
	char16_t character {u' '};
	glm::vec2 at {0.0f};
	float size {0.0f};
};

/// The characters of the clock, where they go and how large they are, and their colour
struct Layout
{
	std::array<Glyph, 8> glyphs {};
	size_t count {0};
	uint32_t colour {0};
	/// How far down and right the dark copy under the text goes, in pixels
	float shadowOffset {1.0f};
	/// The colour of the dark copy: black at half the alpha of the text
	uint32_t shadowColour {0};
};

/// The width of one character at a size, in pixels
using WidthOf = std::function<float(char16_t, float)>;

/// The clock as the game lays it out, or none where the game does not show it: a place of 0 or above 7, or a screen so
/// small that the text is less than one pixel high. The places are 1 top left, 2 bottom left, 3 top right, 4 bottom
/// right, 5 the centre, 6 top centre and 7 bottom centre. A place below 1 puts the clock at the corner. Each digit has a cell
/// of the width of the widest digit, the colon and the point have half a cell, and the hundredths are smaller. In the wide
/// screen, the clock moves away from the bars by the bar offset.
[[nodiscard]] std::optional<Layout> Lay(int32_t place, float seconds, glm::vec2 screen, float barOffset, const WidthOf& width);

/// The distance that the clock moves away from the top and the bottom of the screen while the cinema bars show: half
/// the height that a picture of 16 to 9 leaves free, cut to whole pixels
[[nodiscard]] float BarOffset(glm::vec2 screen);

} // namespace openblack::script::isle_clock
