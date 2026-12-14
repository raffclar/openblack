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

/// The rule for when the client writes the counts of its compares with the server to the log
namespace openblack::online::compare_log
{

/// The client writes its counts after this many compares or this many turns
inline constexpr uint32_t k_Every = 100;

/// The client writes its counts at a compare when the number of compares is a multiple of k_Every, or when the turn is
/// in a later block of k_Every turns than the turn of the last line, or when the turn is before the last line (a new
/// land). The block rule keeps the lines coming when the server checks only one turn in each interval, and when a
/// resume skips turns.
[[nodiscard]] constexpr bool ShouldWrite(uint32_t compared, uint32_t turn, uint32_t lastWrittenTurn) noexcept
{
	return compared % k_Every == 0 || turn < lastWrittenTurn || turn / k_Every > lastWrittenTurn / k_Every;
}

} // namespace openblack::online::compare_log
