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

#include "Enums.h"

/// Which models go onto the shape of the land. Each point of such a model moves up by how much higher the land is
/// under the point than under the origin of the model. A model that does not follow the land stays rigid.
///
/// The kind of the thing decides it, not the model file. The flag in the model file gives only a rigid model or a
/// model with bones. These kinds follow the land: big forests, flowers, piles of food, physical shields, the temple,
/// its worship sites, fields and the abodes below.
namespace openblack::ecs::land_follow
{

/// Whether a wonder of this tribe follows the land. The African, Aztec, Egyptian and Greek wonders stay rigid. The
/// other tribes, and a tribe that is not in the list of tribes, follow the land.
[[nodiscard]] constexpr bool WonderFollowsLand(Tribe tribe) noexcept
{
	switch (tribe)
	{
	case Tribe::AFRICAN:
	case Tribe::AZTEC:
	case Tribe::EGYPTIAN:
	case Tribe::GREEK:
		return false;
	default:
		return true;
	}
}

/// Whether an abode of this type and tribe follows the land. Houses, windmills, totems and spell dispensers stay
/// rigid: the game sinks them into the land once when it makes them.
[[nodiscard]] constexpr bool AbodeFollowsLand(AbodeType type, Tribe tribe) noexcept
{
	switch (type)
	{
	case AbodeType::StoragePit:
	case AbodeType::Creche:
	case AbodeType::Workshop:
	case AbodeType::Graveyard:
	case AbodeType::TownCentre:
	case AbodeType::Citadel:
	case AbodeType::FootballPitch:
	case AbodeType::Field:
		return true;
	case AbodeType::Wonder:
		return WonderFollowsLand(tribe);
	default:
		return false;
	}
}

/// A worship site follows the land. Its altar stays rigid.
inline constexpr bool k_WorshipSiteFollowsLand = true;

} // namespace openblack::ecs::land_follow
