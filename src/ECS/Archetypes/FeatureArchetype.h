/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/fwd.hpp>
#include <glm/fwd.hpp>

#include "Enums.h"

namespace openblack
{
struct GFeatureInfo;
}

namespace openblack::ecs::archetypes
{
class FeatureArchetype
{
public:
	/// A feature of a row of the features' table. In Creature Isle, the row can be one of the rows after the rows of the
	/// base game. Null when the table has no such row.
	static entt::entity Create(const glm::vec3& position, FeatureInfo type, float yAngleRadians, float scale);
	/// A fixed thing with the model of a feature row, with no Feature component. A building of Creature Isle, such as
	/// the Creature Dojo, is a feature with a row of another table.
	static entt::entity CreateFixed(const glm::vec3& position, const GFeatureInfo& info, float yAngleRadians, float scale);
	FeatureArchetype() = delete;
};
} // namespace openblack::ecs::archetypes
