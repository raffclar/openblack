/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <utility>

#include "ECS/Systems/EditionSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class EditionSystem final: public EditionSystemInterface
{
public:
	explicit EditionSystem(edition::Edition edition, std::optional<std::filesystem::path> folder = std::nullopt,
	                       std::optional<std::filesystem::path> speciesFolder = std::nullopt)
	    : _edition(edition)
	    , _folder(std::move(folder))
	    , _speciesFolder(std::move(speciesFolder))
	{
	}

	[[nodiscard]] edition::Edition GetEdition() const override { return _edition; }
	[[nodiscard]] const std::optional<std::filesystem::path>& GetFolder() const override { return _folder; }
	[[nodiscard]] const std::optional<std::filesystem::path>& GetSpeciesFolder() const override { return _speciesFolder; }

private:
	edition::Edition _edition;
	std::optional<std::filesystem::path> _folder;
	std::optional<std::filesystem::path> _speciesFolder;
};

} // namespace openblack::ecs::systems
