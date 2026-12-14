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
#include <span>
#include <string>
#include <string_view>

namespace openblack::online
{

/// The folder of the game files that the game gets from the site, as GameFilesDownload sees it. A file comes in parts
/// into a part file that is named by the SHA-256 of the file. When all the bytes are there and checked, the file goes to
/// its path. The tests use a fake store, and the game uses GameFilesStore.
class GameFilesStoreInterface
{
public:
	virtual ~GameFilesStoreInterface() = default;

	/// The size of the file at a path of the folder, none when it does not exist
	[[nodiscard]] virtual std::optional<uint64_t> FileSize(std::string_view path) const = 0;
	/// The bytes that the part file of a SHA-256 holds, none when it does not exist
	[[nodiscard]] virtual std::optional<uint64_t> PartSize(std::string_view sha256) const = 0;
	/// Writes bytes at the offset of the part file. The part file keeps only the bytes before the offset, so an offset of 0
	/// makes a new part file. False when the part file does not have the bytes before the offset, or it cannot be written.
	[[nodiscard]] virtual bool WritePart(std::string_view sha256, uint64_t offset, std::span<const uint8_t> bytes) = 0;
	/// The SHA-256 of all the bytes of the part file as 64 hex digits, none when it cannot be read
	[[nodiscard]] virtual std::optional<std::string> PartSha256(std::string_view sha256) const = 0;
	/// Puts a copy of the part file at a path of the folder, in place of the file that is there. False when it cannot.
	[[nodiscard]] virtual bool Place(std::string_view sha256, std::string_view path) = 0;
	/// Removes the part file
	virtual void DropPart(std::string_view sha256) = 0;
	/// The text of the record of the checked files (GameFilesRecord), empty when there is none
	[[nodiscard]] virtual std::string LoadRecord() const = 0;
	/// Keeps the text of the record. False when it cannot.
	[[nodiscard]] virtual bool SaveRecord(std::string_view text) = 0;
};

} // namespace openblack::online
