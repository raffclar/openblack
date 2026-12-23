/*******************************************************************************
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

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// The players who play on this computer, each with a profile of their own: the name they go by, the symbol they
/// picked, their creature's name and the file their creature is kept in between lands
namespace openblack::player_profiles
{

/// What the player sets in the options, kept with their profile. A profile that has never kept a setting has the
/// game's own: intelligent tooltips, the important texts shown, all but the least help, the creature's help on, reading
/// at middle speed, the newest text at the top, the right hand, no push scrolling, the land saved automatically and no
/// crash reports
struct Settings
{
	/// None, minimum, intelligent or all
	int toolTips {2};
	/// No text, the important texts or all of them
	int storyText {1};
	/// No help up to all help, 0 to 4
	int helpLevel {3};
	bool creatureHelp {true};
	/// From 0 (slow) to 1 (fast)
	float readSpeed {0.5f};
	bool textFromBottom {false};
	bool leftHanded {false};
	bool pushScrolling {false};
	bool autoSave {true};
	/// The player lets the game send error and crash reports to Sentry. Vanilla has no such option (deviation 261).
	bool crashReports {true};

	bool operator==(const Settings&) const = default;
};

/// What the save game room's scroll counts for the player: the seconds they played in the games that ended, and how
/// many times they saved and loaded a game in the room
struct Statistics
{
	uint32_t secondsPlayed {0};
	uint32_t saves {0};
	uint32_t loads {0};

	bool operator==(const Statistics&) const = default;
};

/// The seconds played that the save game room shows: those kept with the profile, and those since the game started.
/// The count is in whole seconds of the system clock and wraps as the game's 32-bit count does.
[[nodiscard]] constexpr uint32_t TimePlayed(uint32_t secondsKept, int64_t gameStarted, int64_t now)
{
	return secondsKept - static_cast<uint32_t>(gameStarted) + static_cast<uint32_t>(now);
}

/// A binding of the Controls page as the profile keeps it, by the numbers of the game: the key, the modifier key held
/// with it (0 for none) and the mouse input (0 for none)
struct KeptKey
{
	uint32_t primary {0};
	uint32_t primaryModifier {0};
	uint32_t mouseButton {0};

	bool operator==(const KeptKey&) const = default;
};

struct Profile
{
	/// The name the player typed, as UTF-8
	std::string name;
	/// The file, in the creature-mind folder, the profile's creature is kept in
	std::string creatureFile;
	/// The creature's name, the player's own until it is changed
	std::string creatureName;
	/// The player's symbol, one of the sixteen
	int symbol {0};
	/// The options the player set
	Settings settings;
	/// How good or evil the player was when it was last kept as they played, from -1 to 1: a new game starts them there.
	/// Neither good nor evil until one is kept
	double alignment {0.0};
	/// The time played and the saves and loads, which the game keeps as the game ends and with each other change
	Statistics statistics;
	/// For each land, how many times the game autosaved on it: the autosaves of a land go in turn into the three
	/// autosave slots
	std::map<uint32_t, uint32_t> landAutosaves;
	/// The bindings of the Controls page, by the place of each action in the list. Empty until the player leaves the
	/// page or closes the menu.
	std::map<uint32_t, KeptKey> keys;

	bool operator==(const Profile&) const = default;
};

/// Every profile, in the order the Players page lists them (by name, ignoring the case of plain letters), and the one
/// being played, by its name
struct Profiles
{
	std::vector<Profile> profiles;
	std::string current;

	bool operator==(const Profiles&) const = default;
};

/// The players' symbols
constexpr int k_SymbolCount = 16;
/// The most characters a name typed into the new player's box can have
constexpr size_t k_NameBoxLength = 29;
/// A name longer than this is turned down
constexpr size_t k_LongestName = 64;
/// The name cut to k_LongestName characters, less the first half of a character pair that the cut divides. The name
/// of the computer's account and a name in a profiles file that someone changed can be longer than a typed name.
[[nodiscard]] std::u16string FitName(std::u16string_view name);
/// The name a profile made without one takes when the computer's account has no name either
constexpr std::string_view k_UnnamedPlayer = "Player";

/// What becomes of a name given for a new profile
enum class NameCheck : uint8_t
{
	Accepted,
	/// A profile of that name is already kept
	AlreadyExists,
	/// Empty, or too long
	Invalid,
};

/// A new profile's creature file is named after the time on the system's clock in milliseconds, scrambled so the names
/// look unlike each other: each of its four bytes, lowest first, has the C runtime's next random number added to it,
/// the random numbers always starting from the same seed
[[nodiscard]] uint32_t ScrambleTicks(uint32_t ticks);
/// The creature file of a profile made at that time: "C", the scrambled time in lower-case hexadecimal, ".erc"
[[nodiscard]] std::string CreatureFileName(uint32_t ticks);

/// Two names are one profile's when they are the same but for the case of their plain (ASCII) letters: profiles were
/// kept by name in a store that ignores the case of those letters
[[nodiscard]] bool SameName(std::u16string_view a, std::u16string_view b);
/// Whether a new profile may take the name: the check for a name already kept comes first, then its length
[[nodiscard]] NameCheck CheckNewName(const Profiles& profiles, std::u16string_view name);

/// The name a profile's own folder goes by: each plain (ASCII) letter or digit as an underscore and itself, any other
/// character as its four lower-case hexadecimal digits, ending once the name made reaches k_LongestKey characters
[[nodiscard]] std::string ProfileKey(std::u16string_view name);
/// A profile's folder name stops growing once it is this long, finishing the character it is on
constexpr size_t k_LongestKey = 252;
/// The text of a path for the log. The folder of a player has the name of the player in its own name (ProfileKey), so
/// the text shows "<player>" in place of each part that has the form of a ProfileKey. The text also shows "<user>" in
/// place of the folder after "Users" or "home", which has the name of the account of the operating system.
[[nodiscard]] std::string PathForLog(const std::filesystem::path& path);

/// The profile being played, if there is one by its name
[[nodiscard]] const Profile* Current(const Profiles& profiles);
/// The profile of a name, if one is kept
[[nodiscard]] const Profile* Find(const Profiles& profiles, std::u16string_view name);
/// Makes a profile: an empty name is the account's (or k_UnnamedPlayer), and FitName cuts the name; a name already kept
/// is used as it is, else a new profile is made with the creature file, the player's name for its creature and the
/// symbol. The first profile becomes the one played. The profile of that name
const Profile& Add(Profiles& profiles, std::u16string_view name, std::u16string_view accountName, std::string_view creatureFile,
                   int symbol);

/// The place of the profile of a name in the list, none when it isn't kept
[[nodiscard]] std::optional<size_t> IndexOf(const Profiles& profiles, std::u16string_view name);
/// Plays as the profile of the name, if one is kept; whether it is
bool Select(Profiles& profiles, std::u16string_view name);
/// Forgets the profile of the name, if one is kept; whether it was. Forgetting the one played leaves none played
bool Remove(Profiles& profiles, std::u16string_view name);

/// The player's edits on the Players page kept with their profile: the creature's name typed (an empty one is the
/// player's own name) and the symbol picked (one past the sixteen is the first)
void Edit(Profile& profile, std::u16string_view creatureName, int symbol);

/// The profiles as they are kept on disk, UTF-8: one line naming the current profile, then a line for each profile with
/// its name, its creature file, its symbol and its creature's name, then a line for each of its settings: the profile's
/// name, the setting's and its value, then a line with the profile's name and the alignment kept, then a line with the
/// profile's name, the seconds played, the saves and the loads; all separated by tabs (no name can hold a tab)
[[nodiscard]] std::string Write(const Profiles& profiles);
/// The profiles read back, in the list's order; lines that aren't understood are passed over, and settings not kept
/// are the game's own. FitName cuts each name of a profile.
[[nodiscard]] Profiles Read(std::string_view text);

/// The folders of the other game, that a game takes the profiles and the creatures from
struct Origin
{
	/// The folder of the profiles' file of the other game
	std::filesystem::path folder;
	/// The folder that the other game keeps its creatures in
	std::filesystem::path creatureMinds;

	bool operator==(const Origin&) const = default;
};

/// Where the profiles and their creatures are kept for a run
struct Store
{
	/// The folder of the profiles' file, none when they can't be kept
	std::optional<std::filesystem::path> folder;
	/// The folder the profiles' creatures are kept in
	std::optional<std::filesystem::path> creatureMinds;
	/// A developer's run plays as one profile made for it, never kept, whose creature is kept in a folder of its own
	bool developer {false};
	/// The folders of the base game, when this game is Creature Isle. The original Creature Isle lists the profiles of
	/// the base game with its own, and it starts with the creatures of the base game in its creature folder.
	std::optional<Origin> takesFrom {};
};

/// The profiles of a game joined with the profiles of the game that it takes from
struct Joined
{
	Profiles profiles;
	/// The names of the profiles that came from the other game and that the player did not play yet
	std::vector<std::string> notPlayed;
	/// The names of the profiles of the other game
	std::vector<std::string> otherNames;
};

/// Puts the profiles in the order of the list of the original Creature Isle: the profiles that have a name of the other
/// game come first, then the profiles of this game only. Each part is in the order of the list (by name).
void ListOtherFirst(Profiles& profiles, const std::vector<std::string>& otherNames);

/// Joins the profiles of a game with the profiles of the other game, as the original Creature Isle does:
/// - The list has each profile of the two games one time. When both games have a name, the profile of this game stays.
/// - The list is in the order of ListOtherFirst.
/// - The profile that this game played last stays the current profile. When it has none, the current profile of the
///   other game becomes current.
[[nodiscard]] Joined Join(const Profiles& own, const Profiles& other);
/// The profiles that this game keeps in its own file: all the profiles, but not those of the other game that the
/// player did not play. The original Creature Isle copies a profile of the base game when the player plays it.
[[nodiscard]] Profiles OwnProfiles(const Profiles& profiles, const std::vector<std::string>& notPlayed);

/// How the game was started, as far as it decides where the profiles are kept
struct RunOptions
{
	/// A folder given for the profiles
	std::optional<std::filesystem::path> profileFolder;
	/// The profile folder in the working folder of the game. There is no folder when the system cannot give it.
	std::optional<std::filesystem::path> userFolder;
	/// Started by a developer or a tool: on a level of its own, the testbed or a scenario, with the opening skipped, the
	/// logos left out, the inspector on, a seed, a video or a number of frames to run
	bool automated {false};
	/// The sub-folder that keeps the profiles, the saves and the creatures of the game that runs, apart from those of
	/// the other game. It is empty for the base game.
	std::filesystem::path gameFolder {};
};

/// The name of a developer's profile, and the file its creature is kept in
constexpr std::string_view k_DeveloperName = "Developer";
constexpr std::string_view k_DeveloperCreatureFile = "Player.erc";
/// The folder, in the game's own, that a developer's run keeps its creature in
constexpr std::string_view k_DeveloperFolder = "developer";

/// Where the game keeps the profiles:
/// - In a folder that the command line gives, as for a player, for all runs. Thus a clean folder gives a first start.
/// - For a run of a developer or a tool, in a folder of its own in the profile folder, apart from the profiles of the
///   players.
/// - For a player, in the profile folder.
/// Each of these folders gets the sub-folder of the game that runs, when it has one.
[[nodiscard]] Store StoreFor(const RunOptions& options);

/// Where a game server keeps the profile it plays as: nowhere. The server plays as a profile made in memory that no file
/// ever holds, and it has no folder for saved games, so it saves no game and keeps no player's data. A folder given on
/// the command line is not used.
[[nodiscard]] Store ServerStore();

/// Where the game keeps the settings of this computer (see computer_settings), which all the profiles share:
/// - In the folder that the command line gives for the profiles, for all runs.
/// - Nowhere for a run of a developer or a tool, so that its runs do not change with the player's settings.
/// - For a player, in the file next to the profile folder (playerFile), when there is one.
[[nodiscard]] std::optional<std::filesystem::path> SettingsFileFor(const RunOptions& options,
                                                                   std::optional<std::filesystem::path> playerFile);

} // namespace openblack::player_profiles
