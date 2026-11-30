/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GameFilesStore.h"

#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>
#include <vector>

#include <GameFilesIndex.h>

#include "Sha256.h"

namespace openblack::online
{

namespace
{
constexpr std::string_view k_PartFolder = ".part";
constexpr size_t k_ReadBytes = 1024 * 1024;

[[nodiscard]] std::optional<uint64_t> SizeOfFile(const std::filesystem::path& path)
{
	std::error_code error;
	const auto size = std::filesystem::file_size(path, error);
	if (error)
	{
		return std::nullopt;
	}
	return static_cast<uint64_t>(size);
}
} // namespace

GameFilesStore::GameFilesStore(std::filesystem::path root)
    : _root(std::move(root))
{
}

std::filesystem::path GameFilesStore::PartPath(std::string_view sha256) const
{
	// Only 64 hex digits make a name of a part file, so that a bad name cannot leave the folder
	if (!lobby_api::IsSha256Hex(sha256))
	{
		return {};
	}
	return _root / k_PartFolder / std::string(sha256);
}

std::optional<uint64_t> GameFilesStore::FileSize(std::string_view path) const
{
	if (!lobby_api::IsSafeGameFilePath(path))
	{
		return std::nullopt;
	}
	return SizeOfFile(_root / std::filesystem::path(std::u8string(path.begin(), path.end())));
}

std::optional<uint64_t> GameFilesStore::PartSize(std::string_view sha256) const
{
	const auto part = PartPath(sha256);
	return part.empty() ? std::nullopt : SizeOfFile(part);
}

bool GameFilesStore::WritePart(std::string_view sha256, uint64_t offset, std::span<const uint8_t> bytes)
{
	const auto part = PartPath(sha256);
	if (part.empty())
	{
		return false;
	}
	std::error_code error;
	std::filesystem::create_directories(part.parent_path(), error);
	if (error)
	{
		return false;
	}
	if (offset == 0)
	{
		std::ofstream file(part, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		return file.good();
	}
	const auto size = SizeOfFile(part);
	if (!size || *size < offset)
	{
		return false;
	}
	// Bytes after the offset are from a chunk that did not finish, so they go
	std::filesystem::resize_file(part, offset, error);
	if (error)
	{
		return false;
	}
	std::ofstream file(part, std::ios::binary | std::ios::app);
	file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	return file.good();
}

std::optional<std::string> GameFilesStore::PartSha256(std::string_view sha256) const
{
	const auto part = PartPath(sha256);
	if (part.empty())
	{
		return std::nullopt;
	}
	std::ifstream file(part, std::ios::binary);
	if (!file)
	{
		return std::nullopt;
	}
	sha256::Hasher hasher;
	std::vector<uint8_t> block(k_ReadBytes);
	while (file)
	{
		file.read(reinterpret_cast<char*>(block.data()), static_cast<std::streamsize>(block.size()));
		hasher.Add(std::span<const uint8_t>(block.data(), static_cast<size_t>(file.gcount())));
	}
	if (!file.eof())
	{
		return std::nullopt;
	}
	return sha256::Hex(hasher.Finish());
}

bool GameFilesStore::Place(std::string_view sha256, std::string_view path)
{
	const auto part = PartPath(sha256);
	if (part.empty() || !lobby_api::IsSafeGameFilePath(path))
	{
		return false;
	}
	const auto target = _root / std::filesystem::path(std::u8string(path.begin(), path.end()));
	std::error_code error;
	std::filesystem::create_directories(target.parent_path(), error);
	if (error)
	{
		return false;
	}
	std::filesystem::copy_file(part, target, std::filesystem::copy_options::overwrite_existing, error);
	return !error;
}

void GameFilesStore::DropPart(std::string_view sha256)
{
	const auto part = PartPath(sha256);
	if (!part.empty())
	{
		std::error_code error;
		std::filesystem::remove(part, error);
	}
}

std::string GameFilesStore::LoadRecord() const
{
	std::ifstream file(_root / lobby_api::k_GameFilesRecordFile, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool GameFilesStore::SaveRecord(std::string_view text)
{
	std::error_code error;
	std::filesystem::create_directories(_root, error);
	const auto target = _root / lobby_api::k_GameFilesRecordFile;
	auto temporary = target;
	temporary += ".new";
	{
		std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (!file.good())
		{
			return false;
		}
	}
	// The rename keeps the old record whole when the game stops in the middle of the write
	std::filesystem::rename(temporary, target, error);
	return !error;
}

} // namespace openblack::online
