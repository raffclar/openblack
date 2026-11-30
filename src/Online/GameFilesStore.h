/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <filesystem>

#include "GameFilesStoreInterface.h"

namespace openblack::online
{

/// The folder of the game files on the disk. The part files are in the folder ".part" of the folder, and the record of the
/// checked files is the file that k_GameFilesRecordFile names. A path of a file must stay in the folder (the list is
/// checked before: IsSafeGameFilePath).
class GameFilesStore final: public GameFilesStoreInterface
{
public:
	explicit GameFilesStore(std::filesystem::path root);

	[[nodiscard]] std::optional<uint64_t> FileSize(std::string_view path) const override;
	[[nodiscard]] std::optional<uint64_t> PartSize(std::string_view sha256) const override;
	[[nodiscard]] bool WritePart(std::string_view sha256, uint64_t offset, std::span<const uint8_t> bytes) override;
	[[nodiscard]] std::optional<std::string> PartSha256(std::string_view sha256) const override;
	[[nodiscard]] bool Place(std::string_view sha256, std::string_view path) override;
	void DropPart(std::string_view sha256) override;
	[[nodiscard]] std::string LoadRecord() const override;
	[[nodiscard]] bool SaveRecord(std::string_view text) override;

private:
	[[nodiscard]] std::filesystem::path PartPath(std::string_view sha256) const;

	std::filesystem::path _root;
};

} // namespace openblack::online
