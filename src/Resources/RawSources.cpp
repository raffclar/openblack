/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "RawSources.h"

#include <string>

#include <spdlog/spdlog.h>

#include "FileSystem/FileSystemInterface.h"
#include "Locator.h"
#include "Resources/Loaders.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

namespace openblack::resources::raw_sources
{

namespace
{
[[nodiscard]] entt::id_type IdOf(std::string_view name)
{
	return HashIdentifier(std::string("source/").append(name));
}
} // namespace

Source Acquire(std::string_view name)
{
	auto& textures = Locator::resources::value().GetTextures();
	const auto id = IdOf(name);
	if (!textures.Contains(id))
	{
		auto& fileSystem = Locator::filesystem::value();
		const auto path = fileSystem.GetPath<filesystem::Path::Textures>() / (std::string(name) + ".raw");
		if (!fileSystem.Exists(path))
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Missing {}", path.generic_string());
			return {};
		}
		try
		{
			textures.Load(id, Texture2DLoader::FromDiskKeptTag {}, path);
		}
		catch (const std::exception& error)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", error.what());
			return {};
		}
	}
	return Source(textures.Handle(id).handle());
}

void Release(std::string_view name)
{
	Locator::resources::value().GetTextures().Erase(IdOf(name));
}

} // namespace openblack::resources::raw_sources
