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
#include <optional>

#include "Common/Edition.h"

namespace openblack::ecs::systems
{

/// The game that the program plays: the base game or Creature Isle. The program selects it one time, at the start, and
/// it does not change until the program stops. Code asks this service. It does not read the launch option again.
class EditionSystemInterface
{
public:
	virtual ~EditionSystemInterface() = default;

	[[nodiscard]] virtual edition::Edition GetEdition() const = 0;
	/// The folder of the files of Creature Isle. The base game has no such folder.
	[[nodiscard]] virtual const std::optional<std::filesystem::path>& GetFolder() const = 0;
	/// For the base game only, the folder of Creature Isle that it reads the Chicken and the Crocodile from. Nothing when
	/// the folder is not on the disk, and nothing in Creature Isle.
	[[nodiscard]] virtual const std::optional<std::filesystem::path>& GetSpeciesFolder() const = 0;
};

} // namespace openblack::ecs::systems
