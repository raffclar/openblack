/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ProfileRecord.h"

#include <algorithm>

#include "Gui/TextDatabase.h"

namespace openblack::profile_record
{
namespace
{

void PutNumber(std::span<uint8_t> record, size_t at, uint32_t value)
{
	for (size_t i = 0; i < sizeof(value); ++i)
	{
		record[at + i] = static_cast<uint8_t>(value >> (8 * i));
	}
}

char16_t FoldCase(char16_t c)
{
	return c >= u'A' && c <= u'Z' ? static_cast<char16_t>(c - u'A' + u'a') : c;
}

/// Whether a name can tell who the player is at a login: one of the login names, or an email address
bool IsPrivate(std::u16string_view name, std::span<const std::u16string> loginNames)
{
	return name.find(u'@') != std::u16string_view::npos ||
	       std::ranges::any_of(loginNames, [name](const std::u16string& loginName) {
		       return std::ranges::equal(name, loginName, {}, FoldCase, FoldCase);
	       });
}

void PutName(std::span<uint8_t> record, size_t at, std::string_view name, std::span<const std::u16string> loginNames)
{
	const auto whole = gui::ToUtf16(name);
	if (IsPrivate(whole, loginNames))
	{
		return;
	}
	// A cut name always has room for the zero character at its end
	const auto text = player_profiles::FitName(whole);
	for (size_t i = 0; i < text.size(); ++i)
	{
		record[at + (2 * i)] = static_cast<uint8_t>(text[i] & 0xFF);
		record[at + (2 * i) + 1] = static_cast<uint8_t>(text[i] >> 8);
	}
}

} // namespace

std::vector<uint8_t> Write(const player_profiles::Profile& profile, std::span<const uint8_t> picture,
                           std::span<const std::u16string> loginNames)
{
	static_assert(2 * (player_profiles::k_LongestName + 1) <= k_TextBytes);
	std::vector<uint8_t> record(k_Bytes, 0);
	PutName(record, k_CreatureNameAt, profile.creatureName, loginNames);
	PutName(record, k_ProfileNameAt, profile.name, loginNames);
	PutNumber(record, k_SymbolAt, static_cast<uint32_t>(profile.symbol));
	PutNumber(record, k_SecondsPlayedAt, profile.statistics.secondsPlayed);
	PutNumber(record, k_SavesAt, profile.statistics.saves);
	PutNumber(record, k_LoadsAt, profile.statistics.loads);
	PutNumber(record, k_PushScrollingAt, profile.settings.pushScrolling ? 1 : 0);
	PutNumber(record, k_LeftHandedAt, profile.settings.leftHanded ? 1 : 0);
	// openblack has no setting for a mouse with force feedback. A new profile of the game has it on.
	PutNumber(record, k_ForceFeedbackAt, 1);
	PutNumber(record, k_FlagsAt, picture.empty() ? 0 : k_HasPicture);
	record.insert(record.end(), picture.begin(), picture.end());
	return record;
}

} // namespace openblack::profile_record
