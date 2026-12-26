/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Common/Edition.h"

/// The rules of the damage to a building that are not the same in each game
namespace openblack::ecs::building_damage_edition
{

struct EditionRules
{
	/// A rock that strikes an indestructible building does not break it and makes no sound. In the base game, the
	/// blow of the rock breaks an indestructible building as it breaks any other building.
	bool indestructibleStopsBlows {false};
};

/// The rules of each game
[[nodiscard]] constexpr EditionRules EditionRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.indestructibleStopsBlows = true};
	}
	return {};
}

} // namespace openblack::ecs::building_damage_edition
