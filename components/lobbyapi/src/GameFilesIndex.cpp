/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GameFilesIndex.h"

#include <algorithm>
#include <unordered_set>

#include "JsonReaders.h"

namespace openblack::lobby_api
{

namespace
{
using json_read::Json;

constexpr uint64_t k_MostBlockSize = 64ULL * 1024 * 1024;

[[nodiscard]] uint64_t BlockCountOf(uint64_t size, uint64_t blockSize) noexcept
{
	return blockSize == 0 ? 0 : (size + blockSize - 1) / blockSize;
}

[[nodiscard]] std::optional<std::vector<GameFilePack>> ParsePacks(const Json& packs,
                                                                  const std::unordered_set<std::string>& contents)
{
	if (!packs.is_array())
	{
		return std::nullopt;
	}
	std::vector<GameFilePack> result;
	std::unordered_set<std::string> inPack;
	for (const auto& entry : packs)
	{
		GameFilePack pack;
		const auto* members = entry.is_object() ? json_read::Member(entry, "members") : nullptr;
		if (!entry.is_object() || !json_read::ReadString(entry, "sha256", pack.sha256) || !IsSha256Hex(pack.sha256) ||
		    !json_read::ReadInteger(entry, "size", pack.size) || members == nullptr || !members->is_array() ||
		    members->size() < 2)
		{
			return std::nullopt;
		}
		uint64_t offset = 0;
		for (const auto& member : *members)
		{
			if (!member.is_array() || member.size() != 3 || !member[0].is_string() || !member[1].is_number_unsigned() ||
			    !member[2].is_number_unsigned())
			{
				return std::nullopt;
			}
			GameFilePackMember part {
			    .sha256 = member[0].get<std::string>(),
			    .offset = member[1].get<uint64_t>(),
			    .size = member[2].get<uint64_t>(),
			};
			// The members follow each other from the first byte, and the content of each is a file of the list, in one pack
			if (!IsSha256Hex(part.sha256) || part.offset != offset || !contents.contains(part.sha256) ||
			    !inPack.insert(part.sha256).second)
			{
				return std::nullopt;
			}
			offset += part.size;
			pack.members.push_back(std::move(part));
		}
		if (offset != pack.size)
		{
			return std::nullopt;
		}
		result.push_back(std::move(pack));
	}
	return result;
}

} // namespace

bool IsSha256Hex(std::string_view text) noexcept
{
	return text.size() == 64 &&
	       std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool IsSafeGameFilePath(std::string_view path) noexcept
{
	if (path.empty() || path.size() > 1024)
	{
		return false;
	}
	size_t nameStart = 0;
	for (size_t i = 0; i <= path.size(); ++i)
	{
		if (i < path.size() && (path[i] == '\\' || path[i] == ':' || static_cast<unsigned char>(path[i]) < 0x20))
		{
			return false;
		}
		if (i == path.size() || path[i] == '/')
		{
			const auto name = path.substr(nameStart, i - nameStart);
			if (name.empty() || name == "." || name == ".." || name.back() == ' ' || name.back() == '.')
			{
				return false;
			}
			nameStart = i + 1;
		}
	}
	return true;
}

std::optional<GameFilesIndex> ParseGameFilesIndex(std::string_view text)
{
	const auto root = json_read::ParseObject(text);
	if (!root)
	{
		return std::nullopt;
	}
	GameFilesIndex index;
	bool hashed = false;
	const auto* files = json_read::Member(*root, "files");
	if (!json_read::ReadInteger(*root, "format", index.format) || index.format < 1 || index.format > 3 ||
	    !json_read::ReadInteger(*root, "block_size", index.blockSize, false) || index.blockSize > k_MostBlockSize ||
	    !json_read::ReadInteger(*root, "total_bytes", index.totalBytes, false) ||
	    !json_read::ReadBool(*root, "hashed_addresses", hashed, false) || !hashed ||
	    !json_read::ReadString(*root, "archive_sha256", index.archiveSha256, false) || files == nullptr ||
	    !files->is_object() || files->empty())
	{
		return std::nullopt;
	}
	index.hashedAddresses = hashed;
	if (index.format < 2)
	{
		index.blockSize = 0;
	}
	uint64_t total = 0;
	std::unordered_set<std::string> contents;
	for (const auto& [path, entry] : files->items())
	{
		GameFile file;
		file.path = path;
		if (!IsSafeGameFilePath(path) || !entry.is_object() || !json_read::ReadInteger(entry, "size", file.size) ||
		    !json_read::ReadString(entry, "sha256", file.sha256) || !IsSha256Hex(file.sha256))
		{
			return std::nullopt;
		}
		if (const auto* blocks = json_read::Member(entry, "blocks"); blocks != nullptr && index.format >= 2)
		{
			if (!blocks->is_array() || index.blockSize == 0 || file.size == 0 ||
			    blocks->size() != BlockCountOf(file.size, index.blockSize))
			{
				return std::nullopt;
			}
			for (const auto& block : *blocks)
			{
				if (!block.is_string() || !IsSha256Hex(block.get_ref<const std::string&>()))
				{
					return std::nullopt;
				}
				file.blocks.push_back(block.get<std::string>());
			}
		}
		total += file.size;
		contents.insert(file.sha256);
		index.files.push_back(std::move(file));
	}
	if (index.totalBytes != 0 && index.totalBytes != total)
	{
		return std::nullopt;
	}
	index.totalBytes = total;
	if (const auto* packs = json_read::Member(*root, "packs"); packs != nullptr && index.format >= 3)
	{
		auto parsed = ParsePacks(*packs, contents);
		if (!parsed)
		{
			return std::nullopt;
		}
		index.packs = std::move(*parsed);
	}
	return index;
}

std::vector<const GameFile*> PlanGameFiles(const GameFilesIndex& index, const GameFilesRecord& record,
                                           const GameFileSizeOf& sizeOf)
{
	std::vector<const GameFile*> plan;
	for (const auto& file : index.files)
	{
		const auto known = record.find(file.path);
		const auto size = sizeOf(file.path);
		if (known == record.end() || known->second != file.sha256 || !size || *size != file.size)
		{
			plan.push_back(&file);
		}
	}
	return plan;
}

std::vector<const GameFilePack*> PlanGameFilePacks(const GameFilesIndex& index, uint64_t mostBytes,
                                                   const std::function<bool(std::string_view sha256)>& wanted)
{
	std::vector<const GameFilePack*> plan;
	for (const auto& pack : index.packs)
	{
		uint64_t wantedBytes = 0;
		for (const auto& member : pack.members)
		{
			if (wanted(member.sha256))
			{
				wantedBytes += member.size;
			}
		}
		if (pack.size <= mostBytes && wantedBytes > 0 &&
		    static_cast<double>(wantedBytes) >= static_cast<double>(pack.size) * k_GameFilePackShare)
		{
			plan.push_back(&pack);
		}
	}
	return plan;
}

std::string ToJson(const GameFilesRecord& record)
{
	return ToJson(record, std::nullopt);
}

std::string ToJson(const GameFilesRecord& record, const std::optional<GameFilesComplete>& complete)
{
	Json files = Json::object();
	for (const auto& [path, sha256] : record)
	{
		files[path] = sha256;
	}
	Json root = {{"format", 1}, {"files", std::move(files)}};
	if (complete.has_value())
	{
		Json sizes = Json::object();
		for (const auto& [path, size] : complete->sizes)
		{
			sizes[path] = size;
		}
		root["complete"] = {{"list", complete->listSha256}, {"files", std::move(sizes)}};
	}
	return json_read::Dump(root);
}

GameFilesComplete CompleteMarkOf(const GameFilesIndex& index, std::string listSha256)
{
	GameFilesComplete complete {.listSha256 = std::move(listSha256), .sizes = {}};
	for (const auto& file : index.files)
	{
		complete.sizes.emplace(file.path, file.size);
	}
	return complete;
}

std::optional<GameFilesComplete> ParseGameFilesComplete(std::string_view text)
{
	const auto root = json_read::ParseObject(text);
	const auto* mark = root ? json_read::Member(*root, "complete") : nullptr;
	const auto* files = mark != nullptr && mark->is_object() ? json_read::Member(*mark, "files") : nullptr;
	GameFilesComplete complete;
	if (files == nullptr || !files->is_object() || !json_read::ReadString(*mark, "list", complete.listSha256) ||
	    !IsSha256Hex(complete.listSha256))
	{
		return std::nullopt;
	}
	for (const auto& [path, size] : files->items())
	{
		// A mark with a path or a size that is not correct does not tell that the folder is complete
		if (!IsSafeGameFilePath(path) || !size.is_number_unsigned())
		{
			return std::nullopt;
		}
		complete.sizes.emplace(path, size.get<uint64_t>());
	}
	return complete;
}

bool IsGameFolderComplete(const GameFilesRecord& record, const std::optional<GameFilesComplete>& complete,
                          const GameFileSizeOf& sizeOf)
{
	if (!complete.has_value())
	{
		return false;
	}
	return std::ranges::all_of(complete->sizes, [&](const auto& entry) {
		const auto& [path, size] = entry;
		return record.contains(path) && sizeOf(path) == std::optional<uint64_t>(size);
	});
}

std::optional<GameFilesRecord> ParseGameFilesRecord(std::string_view text)
{
	const auto root = json_read::ParseObject(text);
	const auto* files = root ? json_read::Member(*root, "files") : nullptr;
	if (files == nullptr || !files->is_object())
	{
		return std::nullopt;
	}
	GameFilesRecord record;
	for (const auto& [path, sha256] : files->items())
	{
		if (IsSafeGameFilePath(path) && sha256.is_string() && IsSha256Hex(sha256.get_ref<const std::string&>()))
		{
			record.emplace(path, sha256.get<std::string>());
		}
	}
	return record;
}

} // namespace openblack::lobby_api
