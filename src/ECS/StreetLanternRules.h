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

#include <algorithm>
#include <span>

#include <glm/vec3.hpp>

#include "Common/GUtilsDistance.h"
#include "ECS/Systems/EditionSystemInterface.h"

/// Where a street lantern can be made
namespace openblack::ecs::street_lanterns
{

/// How near a thing of the statics' kind can stand to a new lantern, in metres
inline constexpr float k_Spacing = 0.5f;

/// Which things of the statics' kind keep a new lantern away
enum class Keepers : uint8_t
{
	/// Each of them
	All,
	/// Only those of the lantern's own row of the table, so that a lantern can stand on a bonfire
	SameRow,
};

[[nodiscard]] constexpr Keepers KeepersOf(edition::Edition edition)
{
	switch (edition)
	{
	case edition::Edition::Base:
		return Keepers::All;
	case edition::Edition::CreatureIsle:
		return Keepers::SameRow;
	}
	return Keepers::All;
}

/// No lantern is made where a thing of the statics' kind in the lantern's map cell stands less than the spacing away,
/// measured across the land as the game measures
[[nodiscard]] inline bool Refused(glm::vec3 at, std::span<const glm::vec3> staticsInCell)
{
	return std::ranges::any_of(staticsInCell,
	                           [at](glm::vec3 other) { return gutils::GetDistanceInMetres(at, other) < k_Spacing; });
}

} // namespace openblack::ecs::street_lanterns
