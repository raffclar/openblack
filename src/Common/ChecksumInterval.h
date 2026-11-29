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

#include <optional>

#include "Common/DeveloperTools.h"

/// The turns of a network game that get a checksum of the synced world (deviation 308). The game server picks the
/// interval and sends it in the start of the game, so that the server and each client hash the world at the same turns
/// and compare only those checksums. A desync shows at the first checked turn after the worlds part.
namespace openblack::checksum_interval
{

/// The interval of a build for players: a checksum each 10 turns, so that the hash costs less of each turn
inline constexpr uint32_t k_PlayerBuild = 10;
/// The interval of a build with the developer tools: a checksum each turn, so that the tools find the turn of a part
inline constexpr uint32_t k_DeveloperBuild = 1;
/// The interval that the game server uses when no option changes it
inline constexpr uint32_t k_Default = developer_tools::k_Built ? k_DeveloperBuild : k_PlayerBuild;
/// The largest interval that a start can give
inline constexpr uint32_t k_Most = 1000;

/// The interval is in the range that a start can give
[[nodiscard]] constexpr bool IsValid(uint32_t every) noexcept
{
	return every >= 1 && every <= k_Most;
}

/// The interval of a start. A start with no interval comes from an older game server, which made a checksum each turn.
/// An interval out of the range also gives a checksum each turn.
[[nodiscard]] constexpr uint32_t OfStart(std::optional<uint32_t> every) noexcept
{
	return every.has_value() && IsValid(*every) ? *every : 1;
}

/// The turn gets a checksum. The turn is the turn of the clock at the end of the turn, as the checksum names it.
[[nodiscard]] constexpr bool IsChecked(uint32_t turn, uint32_t every) noexcept
{
	return every <= 1 || turn % every == 0;
}

} // namespace openblack::checksum_interval
