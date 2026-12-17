/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FlowersArchetype.h"

#include <glm/gtx/euler_angles.hpp>

#include "Common/PortableRotations.h"
#include "ECS/Components/Fixed.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MorphWithTerrain.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Unlit.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Utils.h"

using namespace openblack;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;

entt::entity FlowersArchetype::Create(const glm::vec3& position, FlowersInfo type, float yAngleRadians, float scale)
{
	// The row is a row of the info struct, or a row after them that only the info file of Creature Isle has
	const auto& rows = Locator::infoConstants::value().flowers;
	const auto row = Locator::infoExtras::has_value()
	                     ? info::RowOf(rows, Locator::infoExtras::value(), info::Table::Flowers, static_cast<size_t>(type))
	                     : std::optional(rows.at(static_cast<size_t>(type)));
	if (!row.has_value())
	{
		return entt::null;
	}
	const auto& info = *row;

	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	// It takes its place in the order of the things made
	TakeThingMadePlace();

	const auto& transform =
	    registry.Assign<Transform>(entity, position, portable_math::EulerAngleY(-yAngleRadians), glm::vec3(scale));
	const auto [point, radius] = GetFixedObstacleBoundingCircle(info.meshId, transform);
	registry.Assign<Fixed>(entity, point, radius);
	registry.Assign<Flowers>(entity, type);
	registry.Assign<MorphWithTerrain>(entity);
	registry.Assign<Unlit>(entity);
	const auto resourceId = resources::HashIdentifier(info.meshId);
	registry.Assign<Mesh>(entity, resourceId, static_cast<int8_t>(0), static_cast<int8_t>(1));

	// The thing keeps the angles it got
	ecs::placed_turn::KeepAngles(Locator::entitiesRegistry::value(), entity, glm::vec3(0.0f, yAngleRadians, 0.0f));
	return entity;
}
