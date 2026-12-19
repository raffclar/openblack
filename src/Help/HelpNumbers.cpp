/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HelpNumbers.h"

#include <algorithm>
#include <iterator>

using namespace openblack;

uint32_t help_numbers::FromBase(uint32_t baseNumber, const Numbers& numbers) noexcept
{
	// The last move that starts at or before the number applies
	const auto after = std::ranges::upper_bound(numbers.moves, baseNumber, {}, &Move::from);
	if (after == numbers.moves.begin())
	{
		return baseNumber;
	}
	return static_cast<uint32_t>(static_cast<int64_t>(baseNumber) + std::prev(after)->by);
}

uint32_t help_numbers::FromBaseRange(uint32_t baseFirst, uint32_t parameter, const Numbers& numbers) noexcept
{
	const auto later = std::ranges::find_if(numbers.later, [baseFirst, parameter](const LaterTexts& texts) {
		return texts.baseFirst == baseFirst && parameter >= texts.fromParameter;
	});
	if (later != numbers.later.end())
	{
		return later->first + parameter;
	}
	return FromBase(baseFirst + parameter, numbers);
}
