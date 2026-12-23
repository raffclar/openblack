/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "PlayerProfiles.h"

#include <charconv>
#include <cstddef>

#include <algorithm>
#include <array>
#include <format>
#include <iterator>
#include <locale>
#include <sstream>
#include <string>

#include <ComputerSettings.h>

#include "Common/GameRandom.h"
#include "Gui/TextDatabase.h"

namespace openblack::player_profiles
{
namespace
{
/// The seed the scrambling's random numbers always start from
constexpr uint32_t k_ScrambleSeed = 0x913;
constexpr std::string_view k_CurrentKey = "current";
constexpr std::string_view k_ProfileKey = "profile";
constexpr std::string_view k_SettingKey = "setting";
constexpr std::string_view k_AlignmentKey = "alignment";
constexpr std::string_view k_StatisticsKey = "statistics";
constexpr std::string_view k_AutosavesKey = "autosaves";
constexpr std::string_view k_KeysKey = "keys";
constexpr char k_Separator = '\t';

char16_t FoldCase(char16_t c)
{
	return c >= u'A' && c <= u'Z' ? static_cast<char16_t>(c - u'A' + u'a') : c;
}

/// The profiles are listed by name, the case of plain letters ignored
bool ListedBefore(const Profile& a, const Profile& b)
{
	const auto first = gui::ToUtf16(a.name);
	const auto second = gui::ToUtf16(b.name);
	return std::ranges::lexicographical_compare(first, second, {}, FoldCase, FoldCase);
}

void SortForTheList(Profiles& profiles)
{
	std::ranges::stable_sort(profiles.profiles, ListedBefore);
}

/// A setting as it is kept: its name and how its value is written and read
struct SettingField
{
	std::string_view name;
	std::string (*write)(const Settings& settings);
	bool (*read)(Settings& settings, std::string_view text);
};

template <typename T>
bool ParseNumber(std::string_view text, T& value)
{
	T parsed {};
	const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
	if (result.ec != std::errc {} || result.ptr != text.data() + text.size())
	{
		return false;
	}
	value = parsed;
	return true;
}

/// A fraction written in the classic locale, whatever the computer's
template <typename T>
bool ParseFraction(std::string_view text, T& value)
{
	std::istringstream stream {std::string(text)};
	stream.imbue(std::locale::classic());
	T parsed {};
	stream >> parsed;
	if (!stream || stream.peek() != std::char_traits<char>::eof())
	{
		return false;
	}
	value = parsed;
	return true;
}

bool ParseFlag(std::string_view text, bool& value)
{
	int parsed = 0;
	if (!ParseNumber(text, parsed) || (parsed != 0 && parsed != 1))
	{
		return false;
	}
	value = parsed == 1;
	return true;
}

// clang-format off
constexpr std::array k_SettingFields = {
    SettingField {"tooltips", [](const Settings& s) { return std::to_string(s.toolTips); }, [](Settings& s, std::string_view t) { return ParseNumber(t, s.toolTips); }},
    SettingField {"story_text", [](const Settings& s) { return std::to_string(s.storyText); }, [](Settings& s, std::string_view t) { return ParseNumber(t, s.storyText); }},
    SettingField {"help_level", [](const Settings& s) { return std::to_string(s.helpLevel); }, [](Settings& s, std::string_view t) { return ParseNumber(t, s.helpLevel); }},
    SettingField {"creature_help", [](const Settings& s) { return std::to_string(static_cast<int>(s.creatureHelp)); }, [](Settings& s, std::string_view t) { return ParseFlag(t, s.creatureHelp); }},
    SettingField {"read_speed", [](const Settings& s) { return std::format("{}", s.readSpeed); }, [](Settings& s, std::string_view t) { return ParseFraction(t, s.readSpeed); }},
    SettingField {"text_from_bottom", [](const Settings& s) { return std::to_string(static_cast<int>(s.textFromBottom)); }, [](Settings& s, std::string_view t) { return ParseFlag(t, s.textFromBottom); }},
    SettingField {"left_handed", [](const Settings& s) { return std::to_string(static_cast<int>(s.leftHanded)); }, [](Settings& s, std::string_view t) { return ParseFlag(t, s.leftHanded); }},
    SettingField {"push_scrolling", [](const Settings& s) { return std::to_string(static_cast<int>(s.pushScrolling)); }, [](Settings& s, std::string_view t) { return ParseFlag(t, s.pushScrolling); }},
    SettingField {"auto_save", [](const Settings& s) { return std::to_string(static_cast<int>(s.autoSave)); }, [](Settings& s, std::string_view t) { return ParseFlag(t, s.autoSave); }},
    SettingField {"crash_reports", [](const Settings& s) { return std::to_string(static_cast<int>(s.crashReports)); }, [](Settings& s, std::string_view t) { return ParseFlag(t, s.crashReports); }},
};
// clang-format on

/// The next field of a line, and the rest of the line after its separator
std::string_view NextField(std::string_view& line)
{
	const auto end = line.find(k_Separator);
	const auto field = line.substr(0, end);
	line = end == std::string_view::npos ? std::string_view {} : line.substr(end + 1);
	return field;
}
} // namespace

uint32_t ScrambleTicks(uint32_t ticks)
{
	uint32_t seed = k_ScrambleSeed;
	uint32_t scrambled = 0;
	for (uint32_t byte = 0; byte < 4; ++byte)
	{
		const uint32_t shift = byte * 8;
		// Only the low byte of the random number counts, the sum wrapping within the byte
		const auto value = static_cast<uint8_t>(((ticks >> shift) & 0xFFu) + static_cast<uint32_t>(game_random::CrtRand(seed)));
		scrambled |= static_cast<uint32_t>(value) << shift;
	}
	return scrambled;
}

std::string CreatureFileName(uint32_t ticks)
{
	return std::format("C{:x}.erc", ScrambleTicks(ticks));
}

std::string ProfileKey(std::u16string_view name)
{
	constexpr std::string_view k_HexDigits = "0123456789abcdef";
	constexpr char16_t k_FirstOther = 0x80;
	constexpr unsigned k_Nibble = 4;
	constexpr unsigned k_NibbleMask = 0xf;
	std::string key;
	for (const char16_t character : name)
	{
		const bool plain =
		    character < k_FirstOther && ((character >= u'a' && character <= u'z') || (character >= u'A' && character <= u'Z') ||
		                                 (character >= u'0' && character <= u'9'));
		if (plain)
		{
			key += '_';
			key += static_cast<char>(character);
		}
		else
		{
			for (int shift = 3; shift >= 0; --shift)
			{
				key += k_HexDigits.at((static_cast<unsigned>(character) >> (static_cast<unsigned>(shift) * k_Nibble)) &
				                      k_NibbleMask);
			}
		}
		if (key.size() >= k_LongestKey)
		{
			break;
		}
	}
	return key;
}

namespace
{
/// Whether the text has the form of a ProfileKey: each part is an underscore and a letter or a digit, or four
/// lower-case hexadecimal digits
bool LooksLikeProfileKey(std::string_view text)
{
	constexpr size_t k_HexGroup = 4;
	const auto isPlain = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
	const auto isHex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); };
	size_t at = 0;
	while (at < text.size())
	{
		if (text[at] == '_' && at + 1 < text.size() && isPlain(text[at + 1]))
		{
			at += 2;
		}
		else if (at + k_HexGroup <= text.size() && std::ranges::all_of(text.substr(at, k_HexGroup), isHex))
		{
			at += k_HexGroup;
		}
		else
		{
			return false;
		}
	}
	return !text.empty();
}

std::string LowerAscii(std::string_view text)
{
	std::string lower(text);
	std::ranges::transform(lower, lower.begin(),
	                       [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; });
	return lower;
}
} // namespace

std::string PathForLog(const std::filesystem::path& path)
{
	std::filesystem::path shown;
	bool homeFolderBefore = false;
	for (const auto& part : path)
	{
		const auto text = part.generic_string();
		// The part after "Users" or "home" is the name of the account of the operating system
		if (homeFolderBefore)
		{
			shown /= "<user>";
		}
		else
		{
			shown /= LooksLikeProfileKey(text) ? std::filesystem::path("<player>") : part;
		}
		homeFolderBefore = !homeFolderBefore && (LowerAscii(text) == "users" || LowerAscii(text) == "home");
	}
	return shown.generic_string();
}

bool SameName(std::u16string_view a, std::u16string_view b)
{
	return std::ranges::equal(a, b, [](char16_t x, char16_t y) { return FoldCase(x) == FoldCase(y); });
}

NameCheck CheckNewName(const Profiles& profiles, std::u16string_view name)
{
	if (Find(profiles, name) != nullptr)
	{
		return NameCheck::AlreadyExists;
	}
	if (name.empty() || name.size() > k_LongestName)
	{
		return NameCheck::Invalid;
	}
	return NameCheck::Accepted;
}

const Profile* Current(const Profiles& profiles)
{
	const auto found = std::ranges::find(profiles.profiles, profiles.current, &Profile::name);
	return found != profiles.profiles.end() ? &*found : nullptr;
}

const Profile* Find(const Profiles& profiles, std::u16string_view name)
{
	if (name.empty())
	{
		return nullptr;
	}
	const auto found = std::ranges::find_if(
	    profiles.profiles, [name](const Profile& profile) { return SameName(gui::ToUtf16(profile.name), name); });
	return found != profiles.profiles.end() ? &*found : nullptr;
}

std::u16string FitName(std::u16string_view name)
{
	return gui::CutText(name, k_LongestName);
}

const Profile& Add(Profiles& profiles, std::u16string_view name, std::u16string_view accountName, std::string_view creatureFile,
                   int symbol)
{
	const auto given = FitName(!name.empty()          ? std::u16string(name)
	                           : !accountName.empty() ? std::u16string(accountName)
	                                                  : gui::ToUtf16(k_UnnamedPlayer));
	const auto* found = Find(profiles, given);
	if (found == nullptr)
	{
		const auto text = gui::ToUtf8(given);
		profiles.profiles.push_back({.name = text,
		                             .creatureFile = std::string(creatureFile),
		                             .creatureName = text,
		                             .symbol = symbol,
		                             .settings = {},
		                             .alignment = 0.0,
		                             .statistics = {},
		                             .landAutosaves = {},
		                             .keys = {}});
		SortForTheList(profiles);
		found = Find(profiles, given);
	}
	if (profiles.current.empty())
	{
		profiles.current = found->name;
	}
	return *found;
}

std::optional<size_t> IndexOf(const Profiles& profiles, std::u16string_view name)
{
	const auto* found = Find(profiles, name);
	if (found == nullptr)
	{
		return std::nullopt;
	}
	return static_cast<size_t>(found - profiles.profiles.data());
}

bool Select(Profiles& profiles, std::u16string_view name)
{
	const auto* found = Find(profiles, name);
	if (found == nullptr)
	{
		return false;
	}
	profiles.current = found->name;
	return true;
}

bool Remove(Profiles& profiles, std::u16string_view name)
{
	const auto index = IndexOf(profiles, name);
	if (!index.has_value())
	{
		return false;
	}
	const auto removed = profiles.profiles.at(*index).name;
	profiles.profiles.erase(profiles.profiles.begin() + static_cast<std::ptrdiff_t>(*index));
	if (profiles.current == removed)
	{
		profiles.current.clear();
	}
	return true;
}

void Edit(Profile& profile, std::u16string_view creatureName, int symbol)
{
	profile.creatureName = creatureName.empty() ? profile.name : gui::ToUtf8(creatureName);
	profile.symbol = symbol >= 0 && symbol < k_SymbolCount ? symbol : 0;
}

std::string Write(const Profiles& profiles)
{
	std::string text = std::format("{}{}{}\n", k_CurrentKey, k_Separator, profiles.current);
	for (const auto& profile : profiles.profiles)
	{
		text += std::format("{1}{0}{2}{0}{3}{0}{4}{0}{5}\n", k_Separator, k_ProfileKey, profile.name, profile.creatureFile,
		                    profile.symbol, profile.creatureName);
		for (const auto& field : k_SettingFields)
		{
			text += std::format("{1}{0}{2}{0}{3}{0}{4}\n", k_Separator, k_SettingKey, profile.name, field.name,
			                    field.write(profile.settings));
		}
		text += std::format("{1}{0}{2}{0}{3}\n", k_Separator, k_AlignmentKey, profile.name, profile.alignment);
		text += std::format("{1}{0}{2}{0}{3}{0}{4}{0}{5}\n", k_Separator, k_StatisticsKey, profile.name,
		                    profile.statistics.secondsPlayed, profile.statistics.saves, profile.statistics.loads);
		for (const auto& [land, count] : profile.landAutosaves)
		{
			text += std::format("{1}{0}{2}{0}{3}{0}{4}\n", k_Separator, k_AutosavesKey, profile.name, land, count);
		}
		for (const auto& [row, key] : profile.keys)
		{
			text += std::format("{1}{0}{2}{0}{3}{0}{4}{0}{5}{0}{6}\n", k_Separator, k_KeysKey, profile.name, row, key.primary,
			                    key.primaryModifier, key.mouseButton);
		}
	}
	return text;
}

namespace
{
/// A name of the profiles file cut by FitName. A name that is short enough stays as the file has it.
std::string FitNameText(std::string_view text)
{
	// A UTF-8 text never has more 16-bit characters than bytes
	if (text.size() <= k_LongestName)
	{
		return std::string(text);
	}
	const auto name = gui::ToUtf16(text);
	return name.size() <= k_LongestName ? std::string(text) : gui::ToUtf8(FitName(name));
}
} // namespace

Profiles Read(std::string_view text)
{
	Profiles profiles;
	while (!text.empty())
	{
		const auto end = text.find('\n');
		auto line = text.substr(0, end);
		text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
		if (!line.empty() && line.back() == '\r')
		{
			line.remove_suffix(1);
		}
		const auto key = NextField(line);
		if (key == k_CurrentKey)
		{
			profiles.current = FitNameText(line);
			continue;
		}
		if (key == k_SettingKey)
		{
			const auto owner = FitNameText(NextField(line));
			const auto name = NextField(line);
			const auto field = std::ranges::find(k_SettingFields, name, &SettingField::name);
			const auto profile = std::ranges::find(profiles.profiles, owner, &Profile::name);
			if (field != k_SettingFields.end() && profile != profiles.profiles.end())
			{
				// A value that can't be read leaves the setting as it was
				auto settings = profile->settings;
				if (field->read(settings, line))
				{
					profile->settings = settings;
				}
			}
			continue;
		}
		if (key == k_AlignmentKey)
		{
			const auto owner = FitNameText(NextField(line));
			const auto profile = std::ranges::find(profiles.profiles, owner, &Profile::name);
			// A value that can't be read leaves the profile neither good nor evil
			if (profile != profiles.profiles.end())
			{
				ParseFraction(line, profile->alignment);
			}
			continue;
		}
		if (key == k_StatisticsKey)
		{
			const auto owner = FitNameText(NextField(line));
			const auto profile = std::ranges::find(profiles.profiles, owner, &Profile::name);
			// The counts are taken only when all three can be read
			Statistics statistics;
			const auto seconds = NextField(line);
			const auto saves = NextField(line);
			if (profile != profiles.profiles.end() && ParseNumber(seconds, statistics.secondsPlayed) &&
			    ParseNumber(saves, statistics.saves) && ParseNumber(line, statistics.loads))
			{
				profile->statistics = statistics;
			}
			continue;
		}
		if (key == k_AutosavesKey)
		{
			const auto owner = FitNameText(NextField(line));
			const auto profile = std::ranges::find(profiles.profiles, owner, &Profile::name);
			// The count is taken only when the land and the count can both be read
			uint32_t land = 0;
			uint32_t count = 0;
			const auto landText = NextField(line);
			if (profile != profiles.profiles.end() && ParseNumber(landText, land) && ParseNumber(line, count))
			{
				profile->landAutosaves[land] = count;
			}
			continue;
		}
		if (key == k_KeysKey)
		{
			const auto owner = FitNameText(NextField(line));
			const auto profile = std::ranges::find(profiles.profiles, owner, &Profile::name);
			// A binding is taken only when its row and its three values can all be read
			uint32_t row = 0;
			KeptKey kept;
			const auto rowText = NextField(line);
			const auto primary = NextField(line);
			const auto modifier = NextField(line);
			if (profile != profiles.profiles.end() && ParseNumber(rowText, row) && ParseNumber(primary, kept.primary) &&
			    ParseNumber(modifier, kept.primaryModifier) && ParseNumber(line, kept.mouseButton))
			{
				profile->keys[row] = kept;
			}
			continue;
		}
		if (key != k_ProfileKey)
		{
			continue;
		}
		const auto name = NextField(line);
		const auto file = NextField(line);
		const auto symbolText = NextField(line);
		int symbol = 0;
		const auto parsed = std::from_chars(symbolText.data(), symbolText.data() + symbolText.size(), symbol);
		if (name.empty() || file.empty() || parsed.ec != std::errc {})
		{
			continue;
		}
		profiles.profiles.push_back({.name = FitNameText(name),
		                             .creatureFile = std::string(file),
		                             .creatureName = std::string(line),
		                             .symbol = symbol,
		                             .settings = {},
		                             .alignment = 0.0,
		                             .statistics = {},
		                             .landAutosaves = {},
		                             .keys = {}});
	}
	SortForTheList(profiles);
	return profiles;
}

void ListOtherFirst(Profiles& profiles, const std::vector<std::string>& otherNames)
{
	SortForTheList(profiles);
	std::ranges::stable_partition(profiles.profiles, [&otherNames](const Profile& profile) {
		const auto name = gui::ToUtf16(profile.name);
		return std::ranges::any_of(otherNames,
		                           [&name](const std::string& other) { return SameName(gui::ToUtf16(other), name); });
	});
}

Joined Join(const Profiles& own, const Profiles& other)
{
	Joined joined {.profiles = own, .notPlayed = {}, .otherNames = {}};
	for (const auto& profile : other.profiles)
	{
		joined.otherNames.push_back(profile.name);
		if (Find(joined.profiles, gui::ToUtf16(profile.name)) == nullptr)
		{
			joined.profiles.profiles.push_back(profile);
			joined.notPlayed.push_back(profile.name);
		}
	}
	// The original Creature Isle lists the profiles of the base game first, then its own profiles that the base game
	// does not have
	ListOtherFirst(joined.profiles, joined.otherNames);
	if (Current(joined.profiles) == nullptr)
	{
		joined.profiles.current = Current(other) != nullptr ? other.current : std::string {};
	}
	// The original Creature Isle copies the profile that it plays at the start
	std::erase(joined.notPlayed, joined.profiles.current);
	return joined;
}

Profiles OwnProfiles(const Profiles& profiles, const std::vector<std::string>& notPlayed)
{
	Profiles own {.profiles = {}, .current = profiles.current};
	std::ranges::copy_if(profiles.profiles, std::back_inserter(own.profiles), [&notPlayed, &profiles](const Profile& profile) {
		return profile.name == profiles.current || std::ranges::find(notPlayed, profile.name) == notPlayed.end();
	});
	return own;
}

namespace
{
/// Where the base game keeps the profiles
Store BaseStoreFor(const RunOptions& options)
{
	if (options.profileFolder.has_value())
	{
		const auto& folder = *options.profileFolder;
		return {.folder = folder,
		        .creatureMinds = folder / "Scripts" / "CreatureMind",
		        .developer = false,
		        .takesFrom = std::nullopt};
	}
	if (!options.userFolder.has_value())
	{
		return {
		    .folder = std::nullopt, .creatureMinds = std::nullopt, .developer = options.automated, .takesFrom = std::nullopt};
	}
	if (options.automated)
	{
		const auto folder = *options.userFolder / k_DeveloperFolder;
		return {.folder = folder,
		        .creatureMinds = folder / "Scripts" / "CreatureMind",
		        .developer = true,
		        .takesFrom = std::nullopt};
	}
	const auto& folder = *options.userFolder;
	return {
	    .folder = folder, .creatureMinds = folder / "Scripts" / "CreatureMind", .developer = false, .takesFrom = std::nullopt};
}
} // namespace

Store StoreFor(const RunOptions& options)
{
	auto store = BaseStoreFor(options);
	if (options.gameFolder.empty())
	{
		return store;
	}
	// Creature Isle keeps its own sub-folder, and takes the profiles and the creatures from the folders of the base game
	if (store.folder.has_value() && store.creatureMinds.has_value())
	{
		store.takesFrom = Origin {.folder = *store.folder, .creatureMinds = *store.creatureMinds};
		*store.folder /= options.gameFolder;
		store.creatureMinds = *store.folder / "Scripts" / "CreatureMind";
	}
	return store;
}

Store ServerStore()
{
	return {.folder = std::nullopt, .creatureMinds = std::nullopt, .developer = true, .takesFrom = std::nullopt};
}

std::optional<std::filesystem::path> SettingsFileFor(const RunOptions& options, std::optional<std::filesystem::path> playerFile)
{
	if (options.profileFolder.has_value())
	{
		return *options.profileFolder / computer_settings::k_FileName;
	}
	if (options.automated)
	{
		return std::nullopt;
	}
	return playerFile;
}

} // namespace openblack::player_profiles
