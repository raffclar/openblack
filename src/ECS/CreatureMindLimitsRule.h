/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <MindFile.h>

#include "Common/Edition.h"
#include "ECS/Systems/EditionSystemInterface.h"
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

/// The limits of the mind files in the game that the program plays. A program with no edition service plays the base
/// game.
[[nodiscard]] inline creaturemind::MindLimits CreatureMindLimits()
{
	return MindLimitsOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base);
}

} // namespace openblack::ecs
