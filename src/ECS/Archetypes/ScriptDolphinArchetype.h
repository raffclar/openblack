/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "3D/AllMeshes.h"

namespace openblack::ecs::archetypes
{
class ScriptDolphinArchetype
{
public:
	/// In Creature Isle, a dolphin where a script makes one, on the land, with the model of its mobile object row. It
	/// rests with its head bob until a script gives it a trip.
	static entt::entity Create(const glm::vec3& position, MeshId model, float yAngleRadians, float scale);
	ScriptDolphinArchetype() = delete;
};
} // namespace openblack::ecs::archetypes
