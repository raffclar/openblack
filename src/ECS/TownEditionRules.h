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

#include "Common/Edition.h"

/// The rules of a town that are not the same in each game
namespace openblack::ecs::town_edition
{

struct EditionRules
{
	/// Each storage pit that leaves the town clears the main storage pit of the town, and the town lets go of its
	/// temporary piles. In the base game, only the main pit that leaves clears the main pit, and the piles stay.
	bool anyPitClearsMainPit {false};
	/// The fish farms of a town that goes keep no town. In the base game, they keep the town that went.
	bool fishFarmsForgetGoneTown {false};
};

/// The rules of each game
[[nodiscard]] constexpr EditionRules EditionRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.anyPitClearsMainPit = true, .fishFarmsForgetGoneTown = true};
	}
	return {};
}

/// What a town does when a storage pit leaves it
enum class PitLeftStep : uint8_t
{
	/// Nothing: the pit was not the main pit
	None,
	/// The town has no main pit from now on. Its temporary piles stay.
	ClearMainPit,
	/// The town has no main pit from now on, and it lets go of its temporary piles
	ClearMainPitAndPiles,
};
[[nodiscard]] constexpr PitLeftStep OnPitLeft(const EditionRules& rules, bool mainPit)
{
	if (rules.anyPitClearsMainPit)
	{
		return PitLeftStep::ClearMainPitAndPiles;
	}
	return mainPit ? PitLeftStep::ClearMainPit : PitLeftStep::None;
}

} // namespace openblack::ecs::town_edition
