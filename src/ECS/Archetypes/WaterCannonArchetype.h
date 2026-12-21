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

#include <entt/entity/fwd.hpp>
#include <glm/fwd.hpp>

namespace openblack
{
enum class MeshId : uint32_t;
}

namespace openblack::ecs::archetypes
{
/// In Creature Isle, the water cannon that a script makes: its base with the given model, and its barrel
class WaterCannonArchetype
{
public:
	static entt::entity Create(const glm::vec3& position, MeshId base, MeshId barrel, float yAngleRadians);
	WaterCannonArchetype() = delete;
};
} // namespace openblack::ecs::archetypes
