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

#include <optional>

#include <entt/fwd.hpp>
#include <glm/fwd.hpp>

#include "3D/AllMeshes.h"
#include "Enums.h"

namespace openblack::ecs::archetypes
{
class AbodeArchetype
{
public:
	/// A building of a town, standing as much built as given: one not all built is under construction and doesn't work yet.
	/// The town number components::k_NoTown gives a building of no town. A building with no model of its own has the model
	/// of its row.
	static entt::entity Create(uint32_t townId, const glm::vec3& position, AbodeInfo type, float yAngleRadians, float scale,
	                           uint32_t foodAmount, uint32_t woodAmount, float built = 1.0f,
	                           std::optional<MeshId> ownModel = std::nullopt);
	/// A building a town is to build later, planned where it will stand; none without a town
	static entt::entity CreatePlan(uint32_t townId, const glm::vec3& position, AbodeInfo type, float yAngleRadians,
	                               float scale);
	AbodeArchetype() = delete;
};
} // namespace openblack::ecs::archetypes
