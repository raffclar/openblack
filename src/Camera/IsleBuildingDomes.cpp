/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "IsleBuildingDomes.h"

#include "Creature/IsleObstacles.h"

using openblack::camera_zones::Exclusion;

Exclusion openblack::isle_building_domes::DomeOf(uint32_t row, const glm::vec3& position, const glm::mat3& rotation,
                                                 float scale)
{
	if (row == isle_obstacles::k_DojoRow)
	{
		return {.position = position + rotation * glm::vec3(0.0f, 0.0f, k_DojoDistance * scale),
		        .radius = k_DojoRadius,
		        .height = k_DojoHeight,
		        .kind = Exclusion::Kind::Dome};
	}
	return {.position = position, .radius = k_StadiumRadius, .height = k_StadiumHeight, .kind = Exclusion::Kind::Dome};
}
