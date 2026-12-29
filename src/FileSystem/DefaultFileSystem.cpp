/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "DefaultFileSystem.h"

#include <filesystem>
#include <fstream>
#include <ios>
#include <istream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_set>

#include "Common/StringUtils.h"
#include "FileStream.h"
#include "fmt/format.h"

#ifdef _WIN32
// clang-format off
// can't sort these includes
#include <wtypes.h>
#include <winreg.h>
// clang-format on
#endif

using namespace openblack::filesystem;

// todo: exceptions need to be replaced with real exceptions

std::filesystem::path DefaultFileSystem::FindPath(const std::filesystem::path& path) const
{
	if (path.empty())
	{
		throw std::invalid_argument("empty path");
	}

	// try absolute first
	if (path.is_absolute())
	{
		if (std::filesystem::exists(path))
		{
			return path;
		}
	}
	else
	{
		// try relative to current directory
		if (std::filesystem::exists(path))
		{
			return path;
		}

		// Creature Isle reads a file from its own folder first, in any letter case, then from the folder of the base game
		if (const auto& folder = GetEditionFolder(); folder.has_value())
		{
			if (std::filesystem::exists(*folder / path))
			{
				return *folder / path;
			}
#if !defined(_WIN32)
			if (const auto found = FindIgnoringCase(*folder, path); found.has_value())
			{
				return *found;
			}
#endif
		}

		// try relative to game directory
		if (std::filesystem::exists(_gamePath / path))
		{
			return _gamePath / path;
		}

		// try relative to additional paths
		for (const auto& p : _additionalPaths)
		{
			if (std::filesystem::exists(p / path))
			{
				return p / path;
			}
		}

#if !defined(_WIN32)
		// The game's own scripts name files in any letter case, which a file system where case matters does not find
		// as written. Windows finds them as written already.
		for (const auto& root : {std::filesystem::current_path(), _gamePath})
		{
			if (const auto found = FindIgnoringCase(root, path); found.has_value())
			{
				return *found;
			}
		}
		for (const auto& p : _additionalPaths)
		{
			if (const auto found = FindIgnoringCase(p, path); found.has_value())
			{
				return *found;
			}
		}
#endif
	}

	throw std::runtime_error("File " + path.string() + " not found");
}

bool DefaultFileSystem::IsPathValid(const std::filesystem::path& path)
{
	if (path.empty())
	{
		return false;
	}

	if (!std::filesystem::exists(path))
	{
		return false;
	}

	return true;
}

std::unique_ptr<Stream> DefaultFileSystem::Open(const std::filesystem::path& path, Stream::Mode mode)
{
	auto found = FindPath(path);
	if (mode == Stream::Mode::Read)
	{
		// Linux opens a folder as a file, but the folder has no bytes to read. An empty file name of a script gives the
		// path of a folder, so the open must fail here, as it does for a file that is not there.
		if (std::filesystem::is_directory(found))
		{
			throw std::runtime_error("File " + path.string() + " is a folder");
		}
		NoteRead(found);
	}
	return std::unique_ptr<Stream>(new FileStream(found, mode));
}

bool DefaultFileSystem::Exists(const std::filesystem::path& path) const
{
	try
	{
		[[maybe_unused]] auto realPath = FindPath(path);
		return true;
	}
	catch (std::exception&)
	{
		return false;
	}
}

std::vector<uint8_t> DefaultFileSystem::ReadAll(const std::filesystem::path& path)
{
	auto file = Open(path, Stream::Mode::Read);
	const std::size_t size = file->Size();

	std::vector<uint8_t> data(size);
	file->Read(data.data(), size);

	return data;
}

void DefaultFileSystem::Iterate(const std::filesystem::path& path, bool recursive,
                                const std::function<void(const std::filesystem::path&)>& function) const
{
	const auto fixedPath = FindPath(path);
	// The path of each entry under its folder, in lower case. A second folder does not give an entry again.
	std::unordered_set<std::string> listed;
	const auto list = [&listed, recursive, &function](const std::filesystem::path& folder) {
		const auto visit = [&](const std::filesystem::path& entry) {
			if (listed.insert(string_utils::LowerCase(entry.lexically_relative(folder).generic_string())).second)
			{
				function(entry);
			}
		};
		if (recursive)
		{
			for (const auto& f : std::filesystem::recursive_directory_iterator {folder})
			{
				visit(f);
			}
		}
		else
		{
			for (const auto& f : std::filesystem::directory_iterator {folder})
			{
				visit(f);
			}
		}
	};
	list(fixedPath);

	// Creature Isle lists a folder of its own files, then the same folder of the base game. A file of the base game with
	// the name of a listed file does not show.
	const auto& editionFolder = GetEditionFolder();
	if (!editionFolder.has_value() || path.is_absolute())
	{
		return;
	}
	const auto relative = fixedPath.lexically_relative(*editionFolder);
	if (relative.empty() || *relative.begin() == "..")
	{
		return;
	}
	auto baseFolder = std::optional<std::filesystem::path>(_gamePath / relative);
#if !defined(_WIN32)
	if (!std::filesystem::is_directory(*baseFolder))
	{
		baseFolder = FindIgnoringCase(_gamePath, relative);
	}
#endif
	if (baseFolder.has_value() && std::filesystem::is_directory(*baseFolder))
	{
		list(*baseFolder);
	}
}

void DefaultFileSystem::SetGamePath(const std::filesystem::path& path)
{
	_gamePath = path;

#if defined(unix) || defined(__unix__) || defined(__unix)
	if (_gamePath.string().size() >= 2 && _gamePath.string().c_str()[0] == '~' && _gamePath.string().c_str()[1] == '/')
	{
		_gamePath = std::getenv("HOME") + _gamePath.string().substr(1);
	}
#endif

	if (_gamePath.empty())
	{
#ifdef _WIN32
		DWORD dataLen = 0;
		const LSTATUS status = RegGetValue(HKEY_CURRENT_USER, "SOFTWARE\\Lionhead Studios Ltd\\Black & White", "GameDir",
		                                   RRF_RT_REG_SZ, nullptr, nullptr, &dataLen);
		if (status == ERROR_SUCCESS)
		{
			std::vector<char> data(dataLen);
			RegGetValue(HKEY_CURRENT_USER, "SOFTWARE\\Lionhead Studios Ltd\\Black & White", "GameDir", RRF_RT_REG_SZ, nullptr,
			            data.data(), &dataLen);

			_gamePath = std::filesystem::path(data.data());
		}
		else
		{
			throw std::runtime_error(fmt::format("Failed to find the GameDir registry value, game not installed."));
		}
#endif // _WIN32
	}

	if (!_gamePath.empty() && !Exists(_gamePath))
	{
		throw std::runtime_error(fmt::format("GamePath does not exist: '{}'", _gamePath.generic_string()));
	}
}
std::unique_ptr<std::istream> DefaultFileSystem::GetData(const std::filesystem::path& path)
{
	auto found = FindPath(path);
	NoteRead(found);
	return std::make_unique<std::ifstream>(found, std::ios::binary);
}
