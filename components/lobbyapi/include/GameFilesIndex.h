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

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// The list of the game files that the site gives at /assets/index.json (formats 1 to 3), and the plan of the files that
/// a desktop game must get. The rules are the same as in LobbyApiJson.h: nothing throws, and a parse gives none for
/// text that does not have the shape.
namespace openblack::lobby_api
{

/// A part of a pack: the bytes of one file inside the bytes of the pack
struct GameFilePackMember
{
	std::string sha256;
	uint64_t offset {0};
	uint64_t size {0};
};

/// The bytes of two or more small files, one after the other. The site gives a pack at its address by SHA-256.
struct GameFilePack
{
	std::string sha256;
	uint64_t size {0};
	std::vector<GameFilePackMember> members;
};

struct GameFile
{
	/// The path in the folder of the game files, with "/" between the names
	std::string path;
	uint64_t size {0};
	/// The SHA-256 of the file as 64 hex digits in lower case
	std::string sha256;
	/// The SHA-256 of each part of the file of the size GameFilesIndex::blockSize. Only a file with no compressed copy has
	/// them. A file with no parts has none.
	std::vector<std::string> blocks;
};

struct GameFilesIndex
{
	/// The format of the list: 1, 2 or 3
	uint32_t format {0};
	/// The size of a part of a file in blocks, 0 when no file has parts
	uint64_t blockSize {0};
	uint64_t totalBytes {0};
	/// True when the site gives each file at its address by SHA-256: /assets/sha256/<sha256>
	bool hashedAddresses {false};
	std::string archiveSha256;
	/// The files in the order of their paths
	std::vector<GameFile> files;
	std::vector<GameFilePack> packs;
};

/// True for 64 hex digits in lower case
[[nodiscard]] bool IsSha256Hex(std::string_view text) noexcept;

/// True when the path stays in the folder of the game files: it has names with "/" between them, no empty name, no "." or
/// "..", no backslash, no ":" and no control character. A path that does not stay would let a list write outside the
/// folder.
[[nodiscard]] bool IsSafeGameFilePath(std::string_view path) noexcept;

/// Reads the list. None when the text is not JSON, the format is not 1 to 3, a path or a hash is not correct, the parts
/// of a file do not fit its size, the total does not match the files, or a pack is not correct. A list with no hashed
/// addresses is also none, as the desktop game gets each file by its SHA-256.
[[nodiscard]] std::optional<GameFilesIndex> ParseGameFilesIndex(std::string_view text);

/// What the folder of the game files holds: the SHA-256 that a file got when it was checked, by its path
using GameFilesRecord = std::map<std::string, std::string, std::less<>>;

/// The size of the file at a path of the folder, none when it does not exist
using GameFileSizeOf = std::function<std::optional<uint64_t>(std::string_view path)>;

/// The files to get: each file of the list that the folder does not hold with the right size and the checked SHA-256, in
/// the order of the list
[[nodiscard]] std::vector<const GameFile*> PlanGameFiles(const GameFilesIndex& index, const GameFilesRecord& record,
                                                         const GameFileSizeOf& sizeOf);

/// A pack is worth one request when the files that the folder must get have this part of the bytes of the pack or more.
/// The web page uses the same part.
inline constexpr double k_GameFilePackShare = 0.5;

/// The packs to get in place of their files: each pack of the list with at most mostBytes, where the contents that wanted
/// gives true for have k_GameFilePackShare or more of its bytes. The other files come alone. In the order of the list.
[[nodiscard]] std::vector<const GameFilePack*> PlanGameFilePacks(const GameFilesIndex& index, uint64_t mostBytes,
                                                                 const std::function<bool(std::string_view sha256)>& wanted);

/// The name of the file of the record in the folder of the game files
inline constexpr std::string_view k_GameFilesRecordFile = ".openblack-files.json";
[[nodiscard]] std::string ToJson(const GameFilesRecord& record);
/// The record of a text, none when the text does not have the shape. A path or a hash that is not correct goes.
[[nodiscard]] std::optional<GameFilesRecord> ParseGameFilesRecord(std::string_view text);

/// The mark of a folder that holds all the files of one list. The download keeps it in the record when the folder is
/// complete, and removes it before it changes a file. With the mark, the game can start on the folder when the site does
/// not answer.
struct GameFilesComplete
{
	/// The SHA-256 of the text of the list as 64 hex digits in lower case
	std::string listSha256;
	/// The size of each file of the list, by its path
	std::map<std::string, uint64_t, std::less<>> sizes;

	bool operator==(const GameFilesComplete&) const = default;
};

/// The mark for a folder that holds all the files of the list
[[nodiscard]] GameFilesComplete CompleteMarkOf(const GameFilesIndex& index, std::string listSha256);
/// The text of the record with the mark of a complete folder, or with no mark
[[nodiscard]] std::string ToJson(const GameFilesRecord& record, const std::optional<GameFilesComplete>& complete);
/// The mark of the text of a record, none when the record has no mark or the mark does not have the shape
[[nodiscard]] std::optional<GameFilesComplete> ParseGameFilesComplete(std::string_view text);
/// True when the folder holds all the files of the mark: the record has each file, and each file has the size of the
/// mark. False with no mark.
[[nodiscard]] bool IsGameFolderComplete(const GameFilesRecord& record, const std::optional<GameFilesComplete>& complete,
                                        const GameFileSizeOf& sizeOf);

} // namespace openblack::lobby_api
