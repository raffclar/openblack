/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <string>
#include <string_view>

#include "ScriptNumber.h"

namespace openblack::lhscriptx
{

/// Reads the words of one line of a land script, as the game reads them. White space ends a word, and so does one
/// ',', '(', ')' or ':', which the reader passes over. These marks have no other meaning, so a line can leave them out.
/// The game has no mark for a comment: it passes over the words that it does not know.
class ScriptLineWords
{
public:
	struct Word
	{
		/// A word with no quotes is in capital letters. A quoted text stays as the line gives it.
		std::string text;
		bool quoted {false};
	};

	/// A line ends at its first zero character
	explicit constexpr ScriptLineWords(std::string_view line) noexcept
	    : _rest(line.substr(0, line.find('\0')))
	{
	}

	/// Whether the last word ended at the end of the line. White space after a word is not the end of the line, so the
	/// next word is then empty.
	[[nodiscard]] constexpr bool AtEnd() const noexcept { return _atEnd; }

	/// The next word of the line
	[[nodiscard]] Word Next()
	{
		Word word;
		SkipSpace();
		if (!_rest.empty() && _rest.front() == '"')
		{
			word.quoted = true;
			_rest.remove_prefix(1);
			word.text = Take(_rest.find('"'));
			// The quote that ends the text, then one mark
			if (!_rest.empty())
			{
				_rest.remove_prefix(1);
				SkipSpace();
				SkipMark();
			}
		}
		else if (!_rest.empty() && IsCompare(_rest.front()))
		{
			const bool two = _rest.size() > 1 && (_rest[1] == '=' || _rest[1] == '>');
			word.text = Take(two ? 2 : 1);
		}
		else
		{
			size_t size = 0;
			while (size < _rest.size() && !script_number::IsSpace(_rest[size]) && !IsMark(_rest[size]) &&
			       !IsCompare(_rest[size]))
			{
				++size;
			}
			word.text = Take(size);
			for (auto& c : word.text)
			{
				c = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
			}
			SkipMark();
		}
		_atEnd = _rest.empty();
		return word;
	}

private:
	[[nodiscard]] static constexpr bool IsMark(char c) noexcept { return c == ',' || c == '(' || c == ')' || c == ':'; }
	[[nodiscard]] static constexpr bool IsCompare(char c) noexcept { return c == '=' || c == '!' || c == '>' || c == '<'; }

	constexpr void SkipSpace() noexcept
	{
		while (!_rest.empty() && script_number::IsSpace(_rest.front()))
		{
			_rest.remove_prefix(1);
		}
	}

	constexpr void SkipMark() noexcept
	{
		if (!_rest.empty() && IsMark(_rest.front()))
		{
			_rest.remove_prefix(1);
		}
	}

	/// Takes characters from the start of the line, at most all of them
	[[nodiscard]] std::string Take(size_t count)
	{
		const auto taken = _rest.substr(0, count);
		_rest.remove_prefix(taken.size());
		return std::string(taken);
	}

	std::string_view _rest;
	bool _atEnd {false};
};

} // namespace openblack::lhscriptx
