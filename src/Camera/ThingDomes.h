/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <functional>
#include <optional>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "CameraZones.h"

namespace openblack::ecs
{
class Registry;
}

/// Each temple, each creature and, in Creature Isle, the Dojo and the Stadium keep the player's world camera out of a dome.
/// The domes come from the things themselves, so a new zone file does not remove them, and a save does not hold them.
namespace openblack::thing_domes
{

/// The dome of a temple has this radius at each size of the temple
inline constexpr float k_TempleRadius = 15.0f;
/// The dome of a creature is this much larger than its body
inline constexpr float k_CreatureScale = 1.35f;

/// @param height The height of the temple's outside on the land. A height of 0 gives a dome as high as its radius.
[[nodiscard]] camera_zones::Exclusion DomeOfTemple(const glm::vec3& position, float height);
/// @param bodyRadius How far its drawn body reaches from its middle
/// @param size The size that its body is shown at, where 1 is 15 units tall
[[nodiscard]] camera_zones::Exclusion DomeOfCreature(const glm::vec3& position, float bodyRadius, float size);

/// The height of a temple's outside, nothing before the temple has its first mesh
using TempleHeight = std::function<std::optional<float>(entt::entity)>;

/// Adds the domes of all things to the exclusions, each at the place and the size that the last game turn gave the thing.
/// This is the one place that collects the domes of things.
void AddDomes(const ecs::Registry& registry, const TempleHeight& templeHeight,
              std::vector<camera_zones::Exclusion>& exclusions);

} // namespace openblack::thing_domes
