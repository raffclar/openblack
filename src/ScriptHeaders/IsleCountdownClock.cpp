/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "IsleCountdownClock.h"

#include <cmath>
#include <cstdlib>

#include <algorithm>
#include <bit>

namespace openblack::script::isle_clock
{

namespace
{
constexpr float k_RedBelow = 10.0f;
constexpr float k_YellowBelow = 15.0f;
constexpr float k_GreenBelow = 20.0f;
/// The size of the text is this share of the screen width (40 x 0.00125)
constexpr float k_TextSize = 40.0f;
constexpr float k_SizePerWidth = 0.00125f;
/// The text is this many digit widths wide
constexpr float k_TextWidthInDigits = 6.5f;
/// The space between the text and the edge of the screen
constexpr float k_Margin = 2.0f;
/// The hundredths are smaller, and they sit lower by a share of their size
constexpr float k_SmallShare = 0.66f;
constexpr float k_SmallDrop = 0.35f;
constexpr float k_Half = 0.5f;
/// The share of the width that a picture of 16 to 9 has as its height
constexpr float k_SixteenByNine = 0.5625f;
constexpr size_t k_ColonIndex = 2;
constexpr size_t k_PointIndex = 5;
constexpr int32_t k_LastPlace = 7;

/// A float times a whole number, cut to a whole number as the game cuts it
int32_t Cut(double value)
{
	return static_cast<int32_t>(value);
}
} // namespace

void IsleCountdownClock::Start(bool countUp, float seconds, uint32_t turnMs)
{
	_running = true;
	_countUp = countUp;
	// The whole turns in a second come first, then the seconds multiply them
	const auto turnsPerSecond = turnMs == 0 ? 0u : 1000u / turnMs;
	_turns = Cut(static_cast<double>(turnsPerSecond) * static_cast<double>(seconds));
}

void IsleCountdownClock::ProcessTurn()
{
	if (!_running)
	{
		return;
	}
	// The count passes zero and continues; it wraps as a 32-bit number
	const auto step = _countUp ? 1u : static_cast<uint32_t>(-1);
	_turns = static_cast<int32_t>(static_cast<uint32_t>(_turns) + step);
}

float IsleCountdownClock::GetSeconds(uint32_t turnMs) const
{
	constexpr float k_Thousandth = 0.001f;
	return static_cast<float>(static_cast<double>(_turns) * static_cast<double>(turnMs) * static_cast<double>(k_Thousandth));
}

bool IsleCountdownClock::IsShown() const
{
	// The game tests the bits of the place, as a whole number
	return _running && std::bit_cast<uint32_t>(_drawPlace) != 0;
}

uint32_t ColourFor(float seconds)
{
	constexpr uint32_t k_Red = 0xFFFF0000;
	constexpr uint32_t k_Yellow = 0xFFFFFF00;
	constexpr uint32_t k_Green = 0xFF00FF00;
	constexpr uint32_t k_White = 0xFFFFFFFF;
	if (seconds < k_RedBelow)
	{
		return k_Red;
	}
	if (seconds < k_YellowBelow)
	{
		return k_Yellow;
	}
	return seconds < k_GreenBelow ? k_Green : k_White;
}

std::u16string TextFor(float seconds)
{
	constexpr double k_Hundredths = 100.0;
	constexpr int32_t k_PerMinute = 6000;
	constexpr int32_t k_PerSecond = 100;
	constexpr int32_t k_SecondsInMinute = 60;
	constexpr int32_t k_HalfSecond = 50;
	const auto rounded = Cut(static_cast<double>(seconds) * k_Hundredths + k_Half);
	const auto hundredths = std::abs(rounded);
	const auto minutes = hundredths / k_PerMinute;
	const auto wholeSeconds = (hundredths / k_PerSecond) % k_SecondsInMinute;
	const auto parts = hundredths % k_PerSecond;
	const char16_t colon = parts >= k_HalfSecond ? u' ' : u':';
	const auto two = [](int32_t value) {
		// At least two digits, as the game writes them
		const auto digits = std::to_string(value);
		const auto padded = digits.size() < 2 ? std::string(2 - digits.size(), '0') + digits : digits;
		return std::u16string(padded.begin(), padded.end());
	};
	return two(minutes) + colon + two(wholeSeconds) + u'.' + two(parts);
}

float BarOffset(glm::vec2 screen)
{
	// The game cuts the free height to whole pixels, then halves it towards zero. A screen wider than 16 to 9 has no
	// free height, and the clock stays at the edge (deviation CI-15).
	const auto free = Cut(static_cast<double>(screen.y) - static_cast<double>(screen.x) * k_SixteenByNine);
	return static_cast<float>(std::max(free / 2, 0));
}

std::optional<Layout> Lay(float place, float seconds, glm::vec2 screen, float barOffset, const WidthOf& width)
{
	const auto size = k_TextSize * screen.x * k_SizePerWidth;
	const auto where = static_cast<int32_t>(place);
	if (size < 1.0f || place == 0.0f || where > k_LastPlace)
	{
		return std::nullopt;
	}
	// The widest digit, as a share of the size
	float widest = 0.0f;
	for (char16_t digit = u'0'; digit <= u'9'; ++digit)
	{
		widest = std::max(widest, width(digit, size));
	}
	widest /= size;
	const auto textWidth = widest * size * k_TextWidthInDigits;

	// A place below 1 puts the clock at the corner of the screen, with no margin
	float y = 0.0f;
	switch (where)
	{
	case 1:
	case 3:
	case 6:
		y = barOffset + k_Margin;
		break;
	case 2:
	case 4:
	case 7:
		y = screen.y - size - k_Margin - barOffset;
		break;
	case 5:
		y = screen.y * k_Half - size * k_Half;
		break;
	default:
		break;
	}
	float x = 0.0f;
	switch (where)
	{
	case 1:
	case 2:
		x = k_Margin;
		break;
	case 3:
	case 4:
		x = screen.x - textWidth - k_Margin;
		break;
	case 5:
	case 6:
	case 7:
		x = screen.x * k_Half - textWidth * k_Half;
		break;
	default:
		break;
	}

	Layout layout;
	layout.colour = ColourFor(seconds);
	// The dark copy is black, with half the alpha of the text
	constexpr uint32_t k_AlphaBits = 0x7F000000;
	layout.shadowColour = (layout.colour >> 1u) & k_AlphaBits;
	const auto text = TextFor(seconds);
	layout.count = std::min(text.size(), layout.glyphs.size());
	for (size_t i = 0; i < layout.count; ++i)
	{
		auto glyphSize = size;
		if (i >= k_PointIndex)
		{
			glyphSize = size * k_SmallShare;
			if (i == k_PointIndex)
			{
				y += glyphSize * k_SmallDrop;
			}
		}
		auto cell = widest * glyphSize;
		if (i == k_ColonIndex || i == k_PointIndex)
		{
			cell *= k_Half;
		}
		// Each character is centred in its cell
		const auto left = (cell - width(text[i], glyphSize)) * k_Half + x;
		layout.glyphs.at(i) = {.character = text[i], .at = {left, y}, .size = glyphSize};
		x += cell;
	}
	return layout;
}

} // namespace openblack::script::isle_clock
