/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "AnimatedStaticArchetype.h"

#include <ECS/Components/Feature.h>
#include <glm/gtx/euler_angles.hpp>

#include "3D/AllMeshes.h"
#include "Common/PortableRotations.h"
#include "ECS/Archetypes/VillageLightArchetype.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Fixed.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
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

namespace
{
/// The Norse gate holds up two town lanterns, 15 units either side of it and 30 up, each with a village light. They
/// stand unturned and are not part of the gate. The gate draws them. The gate is taken by value, because the new
/// lanterns can move the storage of the registry.
void CreateNorseGateLanterns(entt::entity gateEntity, const Transform gate)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto mesh = resources::HashIdentifier(MeshId::ObjectTownLight);
	for (const float side : {-15.0f, 15.0f})
	{
		const glm::vec3 position = gate.position + gate.rotation * (gate.scale * glm::vec3(side, 30.0f, 0.0f));
		const auto lantern = registry.Create();
		registry.Assign<Transform>(lantern, position, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Mesh>(lantern, mesh, static_cast<int8_t>(0), static_cast<int8_t>(1));
		registry.Assign<GateLantern>(lantern, gateEntity);
		VillageLightArchetype::Create(position, VillageLight::Kind::Town);
	}
}
} // namespace

entt::entity AnimatedStaticArchetype::Create(const glm::vec3& position, AnimatedStaticInfo type, float yAngleRadians,
                                             float scale)
{
	// The row is a row of the info struct, or in Creature Isle a row after them
	const auto& rows = Locator::infoConstants::value().animatedStatic;
	const auto row = Locator::infoExtras::has_value() ? info::RowOf(rows, Locator::infoExtras::value(),
	                                                                info::Table::AnimatedStatic, static_cast<size_t>(type))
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

	// The exact same as Feature but info is different and type is a different enum
	const auto& transform =
	    registry.Assign<Transform>(entity, position, portable_math::EulerAngleY(-yAngleRadians), glm::vec3(scale));
	const auto [point, radius] = GetFixedObstacleBoundingCircle(info.meshId, transform);
	registry.Assign<Fixed>(entity, point, radius);
	// const auto& feature = registry.Assign<Feature>(entity, type);
	const auto resourceId = resources::HashIdentifier(info.meshId);
	registry.Assign<Mesh>(entity, resourceId, static_cast<int8_t>(0), static_cast<int8_t>(1));

	registry.Assign<AnimatedStatic>(entity, type);
	// It is drawn posed by its clip, which starts closed
	registry.Assign<AnimatedStaticPose>(entity);
	// In Creature Isle, the ballista keeps the aim of its pivot and arm
	if (animated_static::IsBallista(static_cast<size_t>(type)))
	{
		registry.Assign<AimedArm>(entity);
	}

	if (info.meshId == MeshId::BuildingNorseGate)
	{
		CreateNorseGateLanterns(entity, transform);
	}

	// The thing keeps the angles it got
	ecs::placed_turn::KeepAngles(Locator::entitiesRegistry::value(), entity, glm::vec3(0.0f, yAngleRadians, 0.0f));
	return entity;
}
