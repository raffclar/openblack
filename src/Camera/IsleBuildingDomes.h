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

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include "CameraZones.h"

/// In Creature Isle, the Dojo and the Stadium each have a dome that the world camera does not go into
namespace openblack::isle_building_domes
{

/// The dome of the Stadium has its middle at the building
inline constexpr float k_StadiumRadius = 111.0f;
inline constexpr float k_StadiumHeight = 80.0f;
/// The dome of the Dojo is over the arena, this far in front of the building
inline constexpr float k_DojoDistance = 155.0f;
inline constexpr float k_DojoRadius = 102.0f;
inline constexpr float k_DojoHeight = 60.0f;

/// The dome of a building of the island, from its row in the table of the island's buildings and its place. The scale
/// of the building does not change the radius and the height of its dome.
[[nodiscard]] camera_zones::Exclusion DomeOf(uint32_t row, const glm::vec3& position, const glm::mat3& rotation, float scale);

} // namespace openblack::isle_building_domes
