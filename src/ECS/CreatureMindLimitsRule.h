/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <algorithm>
#include <optional>
#include <string_view>

#include <MindFile.h>

#include "Common/Edition.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"

namespace openblack::ecs
{

/// The newest version of a mind file and the species rows that each game reads, and the version that it writes. The base
/// game reads files up to version 50 with 17 species rows, and it writes version 33. Creature Isle reads files up to
/// version 50 with 19 species rows, and it writes version 50.
[[nodiscard]] constexpr creaturemind::MindLimits MindLimitsOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return creaturemind::k_BaseLimits;
	case edition::Edition::CreatureIsle:
		return creaturemind::k_IsleLimits;
	}
	return creaturemind::k_BaseLimits;
}

/// The limits with the species rows that the info of the game keeps. The base game keeps the rows of the Chicken and
/// the Crocodile when it found the files of Creature Isle, and then it reads a mind file of these species. The count
/// never goes below the rows of the edition or above the rows of Creature Isle.
[[nodiscard]] constexpr creaturemind::MindLimits WithKeptSpeciesRows(creaturemind::MindLimits limits, size_t keptRows) noexcept
{
	const auto kept = static_cast<uint32_t>(std::min<size_t>(keptRows, creaturemind::k_IsleSpeciesRows));
	limits.speciesRows = std::max(limits.speciesRows, kept);
	return limits;
}

/// Why the game refused a mind file of the Chicken or the Crocodile, for the log. Nothing when it refused the file for
/// another reason. The base game reads these species only when it found the files of Creature Isle.
[[nodiscard]] constexpr std::optional<std::string_view> IsleSpeciesRefusal(uint32_t speciesRow, creaturemind::MindResult result,
                                                                           creaturemind::MindLimits limits) noexcept
{
	if (result != creaturemind::MindResult::ErrNotAMindFile || speciesRow < limits.speciesRows ||
	    speciesRow < creaturemind::k_SpeciesRows || speciesRow >= creaturemind::k_IsleSpeciesRows)
	{
		return std::nullopt;
	}
	return "the creature is a Chicken or a Crocodile of Creature Isle, and the game found no data and art of this species "
	       "in the folder of Creature Isle (give the folder with --creature-isle-path)";
}

/// The limits of the mind files in the game that the program plays, with the same species rows on each computer of a
/// network game. A program with no edition service plays the base game.
[[nodiscard]] inline creaturemind::MindLimits SyncedCreatureMindLimits()
{
	return MindLimitsOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base);
}

/// The limits of the mind files that this computer reads. The species rows include the rows of the Chicken and the
/// Crocodile that the base game reads from the files of Creature Isle on this computer.
[[nodiscard]] inline creaturemind::MindLimits CreatureMindLimits()
{
	return WithKeptSpeciesRows(SyncedCreatureMindLimits(), KeptCreatureRowCount());
}

} // namespace openblack::ecs
