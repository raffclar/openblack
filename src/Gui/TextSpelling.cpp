/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TextSpelling.h"

#include <algorithm>

namespace openblack::gui::spelling
{
namespace
{
[[nodiscard]] constexpr bool IsUpper(char16_t c)
{
	return c >= u'A' && c <= u'Z';
}

[[nodiscard]] constexpr bool IsLetter(char16_t c)
{
	return IsUpper(c) || (c >= u'a' && c <= u'z');
}

[[nodiscard]] constexpr char16_t Lower(char16_t c)
{
	return IsUpper(c) ? static_cast<char16_t>(c - u'A' + u'a') : c;
}

[[nodiscard]] constexpr char16_t Upper(char16_t c)
{
	return (c >= u'a' && c <= u'z') ? static_cast<char16_t>(c - u'a' + u'A') : c;
}

/// The new word in the letter case of the old word
[[nodiscard]] std::u16string InCaseOf(std::u16string_view word, std::u16string_view to)
{
	std::u16string changed(to);
	const bool allUpper = word.size() > 1 && std::ranges::all_of(word, IsUpper);
	if (allUpper)
	{
		std::ranges::transform(changed, changed.begin(), Upper);
	}
	else if (IsUpper(word.front()))
	{
		changed.front() = Upper(changed.front());
	}
	return changed;
}

/// The change of the word, in any letter case. Nothing when the list does not have the word.
[[nodiscard]] const WordChange* FindChange(std::u16string_view word, std::span<const WordChange> changes)
{
	const auto found = std::ranges::find_if(changes, [word](const WordChange& change) {
		return std::ranges::equal(word, change.from, [](char16_t a, char16_t b) { return Lower(a) == b; });
	});
	return found != changes.end() ? &*found : nullptr;
}
} // namespace

std::u16string ChangeWords(std::u16string_view text, std::span<const WordChange> changes)
{
	if (changes.empty())
	{
		return std::u16string(text);
	}
	std::u16string changed;
	changed.reserve(text.size());
	size_t at = 0;
	while (at < text.size())
	{
		if (!IsLetter(text[at]))
		{
			changed.push_back(text[at]);
			++at;
			continue;
		}
		// A backslash or a dollar sign and the letter after it make a code, such as a new line, not a part of a word
		if (at > 0 && (text[at - 1] == u'\\' || text[at - 1] == u'$'))
		{
			changed.push_back(text[at]);
			++at;
			continue;
		}
		size_t end = at;
		while (end < text.size() && IsLetter(text[end]))
		{
			++end;
		}
		const auto word = text.substr(at, end - at);
		if (const auto* change = FindChange(word, changes); change != nullptr)
		{
			changed += InCaseOf(word, change->to);
		}
		else
		{
			changed += word;
		}
		at += word.size();
	}
	return changed;
}

} // namespace openblack::gui::spelling
