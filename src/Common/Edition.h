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

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

/// The game that the program plays: the base game or its expansion, Creature Isle. One program plays both. The launch
/// option --edition selects the game one time, at the start.
namespace openblack::edition
{

enum class Edition : uint8_t
{
	/// Black & White, the base game. This is the default.
	Base,
	/// Creature Isle, the expansion of Black & White
	CreatureIsle,
};

/// The name of the sub-folder of the base game where the original installer puts Creature Isle
inline constexpr std::string_view k_IsleFolderName = "CreatureIsle";
/// A file that only the data of Creature Isle has: the compiled story of the island
inline constexpr std::string_view k_IsleStoryFile = "Scripts/CreatureIsles/Challenge.chl";

/// The edition that the text names, in any letter case: "base" or "creature-isle". Nothing for another text.
[[nodiscard]] std::optional<Edition> Parse(std::string_view text) noexcept;
/// The id of the edition, as the launch option, the logs and the crash reports write it
[[nodiscard]] std::string_view Id(Edition edition) noexcept;
/// The name of the edition for a person
[[nodiscard]] std::string_view Name(Edition edition) noexcept;
/// The short label of the edition: BW or CI
[[nodiscard]] std::string_view Label(Edition edition) noexcept;
/// The sub-folder of the profile folder that keeps the profiles, the saves and the creatures of the edition. The base
/// game has none. Creature Isle keeps its own, as the original Creature Isle keeps its profiles in its own folder.
[[nodiscard]] std::string_view ProfileFolderOf(Edition edition) noexcept;
/// The title of the window. The base game keeps the title as it is. Creature Isle adds its name.
[[nodiscard]] std::string WindowTitle(std::string_view title, Edition edition);

/// The files that start a new game of the edition, relative to the Scripts folder. The original games use these when no
/// settings file names others.
struct StartFiles
{
	/// The map script. It names the land script of the first land.
	std::string_view mapScript;
	/// The folder of the challenge file, the compiled story
	std::string_view questFolder;
	/// The map script can select the start of the story with SET_STARTUP. Only the map script reader of Creature Isle
	/// knows this command.
	bool startupCommand {false};
	/// A new game asks the start-of-game question of the base game. Creature Isle never asks it.
	bool startQuestion {true};
	/// The version that the tips screen shows, in hundredths: 120 shows "V1.20". The base game shows the version of its
	/// last patch. The original Creature Isle shows "V1.00" when the install has no version record, and its installer
	/// writes none.
	uint32_t shownVersion {120};
	/// A settings file can name the map script with MAPFILE. Only the reader of Creature Isle knows this word. The base
	/// game always reads its own map script.
	bool settingsMapFile {false};
	/// The game reads the challenge file and the map script that a settings file names only from the folder of the
	/// edition. The file layer of the original Creature Isle reads only its own folder and its disc. Thus the challenge
	/// file and the map script of the base game do not start a game of Creature Isle. The base game has no such folder.
	bool settingsFilesInOwnFolder {false};
	/// The game continues with no script when it does not find the challenge file. The original Creature Isle then loads
	/// no script and starts no control script, and the start continues. openblack ends the start of the base game.
	bool playsWithNoChallengeFile {false};
	/// A saved game keeps the names of the start files, and a load puts them back. Only Creature Isle does this.
	bool savesStartFiles {false};

	bool operator==(const StartFiles&) const = default;
};

/// The start files of the edition. The base game reads Map.txt and the Quests folder. Creature Isle reads IsleMap.txt
/// and the challenge file in its CreatureIsles folder.
[[nodiscard]] StartFiles StartFilesOf(Edition edition) noexcept;

/// The path of a start file that a settings file names, relative to the folder of the game. When the edition reads such
/// files only from its own folder, the path is in that folder, in any letter case. When the file is not there, the path
/// is the folder and the name, and the game does not find the file. An absolute path stays as it is.
[[nodiscard]] std::filesystem::path NamedStartFile(const std::filesystem::path& named, const StartFiles& files,
                                                   const std::optional<std::filesystem::path>& editionFolder);

/// Why the program does not start Creature Isle
enum class Refusal : uint8_t
{
	/// A build for players has no developer tools. It does not start Creature Isle before the go-live of Creature Isle.
	PlayerBuild,
	/// The program did not find the folder of Creature Isle
	FolderMissing,
	/// The folder has no story of Creature Isle
	FolderWrong,
};

/// What the program found on this computer before it starts an edition
struct Facts
{
	Edition asked {Edition::Base};
	/// The build has the developer tools
	bool developerTools {false};
	/// The folder of Creature Isle is there
	bool folderFound {false};
	/// The folder has the story of Creature Isle
	bool folderHasStory {false};
};

/// The edition that the program starts, and why it did not start the edition that the player asked for
struct Choice
{
	Edition edition {Edition::Base};
	std::optional<Refusal> refusal;

	bool operator==(const Choice&) const = default;
};

/// The rules of the start. The base game always starts. Creature Isle starts only in a build with the developer tools,
/// and only from a folder with its story. Else the base game starts, and the choice tells why.
[[nodiscard]] Choice Choose(const Facts& facts) noexcept;
/// The reason for a person, for the log
[[nodiscard]] std::string_view RefusalText(Refusal refusal) noexcept;
/// The message for the person who asked for Creature Isle: the reason, the folder that the program looked in when the
/// folder is the problem, and that the base game starts
[[nodiscard]] std::string RefusalMessage(Refusal refusal, const std::optional<std::filesystem::path>& folder);

/// The folder of Creature Isle. The folder that the player gives wins. Else it is the sub-folder of the base game,
/// where the original installer puts it, in any letter case. Nothing when neither is given.
[[nodiscard]] std::optional<std::filesystem::path> IsleFolderOf(const std::optional<std::filesystem::path>& given,
                                                                const std::filesystem::path& gamePath);

/// The edition that the program starts, with the folder of its own files
struct Start
{
	Choice choice;
	/// The folder of Creature Isle, for Creature Isle only. The game reads a file from this folder first.
	std::optional<std::filesystem::path> folder;
	/// For a refusal only, the folder that the program looked in, when there was one
	std::optional<std::filesystem::path> refusedFolder;
	/// For the base game only, the folder of Creature Isle when it is on the disk. The base game reads only the data and
	/// the art of the Chicken and the Crocodile from it, so that it can load a creature that Creature Isle saved.
	std::optional<std::filesystem::path> speciesFolder;
};

/// Finds the folder of Creature Isle on the disk, looks for its story, and applies the rules of Choose
[[nodiscard]] Start StartOf(Edition asked, const std::optional<std::filesystem::path>& given,
                            const std::filesystem::path& gamePath, bool developerTools);

} // namespace openblack::edition
