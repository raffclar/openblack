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

#include <span>
#include <string>
#include <vector>

#include "Common/PlayerProfiles.h"

/// The profile record of the original game: the user data of a player. The game of a god that plays for a clan sends it
/// with a new clan creature to the lobby, as the second buffer. No game reads it back.
namespace openblack::profile_record
{

/// The bytes of one text of the record: 256 characters of UTF-16
inline constexpr size_t k_TextBytes = 0x200;
inline constexpr size_t k_CreatureNameAt = 0;
inline constexpr size_t k_ProfileNameAt = 0x200;
/// The name that the player uses for the login to the online service. openblack always leaves it zero.
inline constexpr size_t k_LoginNameAt = 0x400;
/// The password of the login. openblack always leaves it zero.
inline constexpr size_t k_LoginPasswordAt = 0x600;
/// The numbers of the record, of four bytes each
inline constexpr size_t k_SymbolAt = 0x804;
inline constexpr size_t k_SecondsPlayedAt = 0x808;
inline constexpr size_t k_SavesAt = 0x80C;
inline constexpr size_t k_LoadsAt = 0x810;
inline constexpr size_t k_PushScrollingAt = 0x818;
inline constexpr size_t k_LeftHandedAt = 0x81C;
inline constexpr size_t k_ForceFeedbackAt = 0x820;
inline constexpr size_t k_FlagsAt = 0x824;
/// The bytes of a record with no picture. The player's own picture for the symbol comes after them.
inline constexpr size_t k_Bytes = 0x828;
/// The flag of a record that has the player's own picture for the symbol
inline constexpr uint32_t k_HasPicture = 2;

/// The record of a profile, with the player's own picture for its symbol (empty when the player has none).
///
/// The record never has a login name, an email address or a password (deviation 326):
/// - the fields of the login name and of the password are always zero;
/// - the name of the profile, or of its creature, stays zero when it is one of the login names or has an "@".
/// The login names are the names that the player uses for a login, such as the name of the lobby account.
[[nodiscard]] std::vector<uint8_t> Write(const player_profiles::Profile& profile, std::span<const uint8_t> picture,
                                         std::span<const std::u16string> loginNames);

} // namespace openblack::profile_record
