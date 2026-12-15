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
#include <cstdlib>

#include <algorithm>
#include <string>
#include <string_view>

namespace openblack::lhscriptx::script_number
{

/// Whether a character is white space in a land script
[[nodiscard]] constexpr bool IsSpace(char c) noexcept
{
	return c == ' ' || (c >= '\t' && c <= '\r');
}

[[nodiscard]] constexpr bool IsDigit(char c) noexcept
{
	return c >= '0' && c <= '9';
}

/// The start of a text that is a decimal number. The text is empty when it does not start with a number.
/// The game does not know the other forms that the C library reads now, such as "0x10", "INF" and "NAN".
[[nodiscard]] inline std::string DecimalText(std::string_view text)
{
	const auto skipDigits = [text](size_t from) {
		while (from < text.size() && IsDigit(text[from]))
		{
			++from;
		}
		return from;
	};
	const auto skipSign = [text](size_t from) {
		return from < text.size() && (text[from] == '-' || text[from] == '+') ? from + 1 : from;
	};

	const auto start = static_cast<size_t>(std::ranges::find_if_not(text, IsSpace) - text.begin());
	const auto whole = skipSign(start);
	auto end = skipDigits(whole);
	auto digits = end - whole;
	if (end < text.size() && text[end] == '.')
	{
		const auto fraction = end + 1;
		end = skipDigits(fraction);
		digits += end - fraction;
	}
	if (digits == 0)
	{
		return {};
	}
	if (end < text.size() && (text[end] == 'e' || text[end] == 'E'))
	{
		const auto power = skipSign(end + 1);
		const auto powerEnd = skipDigits(power);
		end = powerEnd > power ? powerEnd : end;
	}
	return std::string(text.substr(start, end - start));
}

/// The number at the start of a text. The characters after the number have no effect. A text with no number is 0.
[[nodiscard]] inline double ReadDouble(std::string_view text)
{
	return std::strtod(DecimalText(text).c_str(), nullptr);
}

/// The value that the game gives to a float argument: "1" is 1.0
[[nodiscard]] inline float ReadFloat(std::string_view text)
{
	return static_cast<float>(ReadDouble(text));
}

/// The value that the game gives to a number argument. Only the whole digits count: "1.9" is 1, and a text with no
/// number is 0. A number that is too large wraps round.
[[nodiscard]] constexpr int32_t ReadInteger(std::string_view text) noexcept
{
	size_t at = 0;
	while (at < text.size() && IsSpace(text[at]))
	{
		++at;
	}
	const bool negative = at < text.size() && text[at] == '-';
	if (at < text.size() && (text[at] == '-' || text[at] == '+'))
	{
		++at;
	}
	uint32_t value = 0;
	for (; at < text.size() && IsDigit(text[at]); ++at)
	{
		value = (value * 10U) + static_cast<uint32_t>(text[at] - '0');
	}
	return static_cast<int32_t>(negative ? 0U - value : value);
}

} // namespace openblack::lhscriptx::script_number
