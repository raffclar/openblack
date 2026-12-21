/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WaterCannonArchetype.h"

#include "3D/AllMeshes.h"
#include "Common/X87Angle.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WaterCannon.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "Locator.h"
#include "Physics/WaterCannonRules.h"
#include "Resources/ResourceManager.h"
#include "Utils.h"

using namespace openblack;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;

entt::entity WaterCannonArchetype::Create(const glm::vec3& position, MeshId base, MeshId barrel, float yAngleRadians)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto cannon = registry.Create();
	// It takes its place in the order of the things made
	TakeThingMadePlace();
	const auto turn = x87::GameUprightTurn(yAngleRadians);
	const glm::vec3 scale(water_cannon::k_Scale);
	registry.Assign<Transform>(cannon, position, turn, scale);
	registry.Assign<Mesh>(cannon, resources::HashIdentifier(base), static_cast<int8_t>(0), static_cast<int8_t>(0));
	ecs::placed_turn::KeepAngles(registry, cannon, glm::vec3(0.0f, yAngleRadians, 0.0f));

	const auto pivot = water_cannon::BarrelPivot(position, turn, water_cannon::k_Scale);
	const auto barrelThing = registry.Create();
	registry.Assign<Transform>(barrelThing, pivot, water_cannon::BarrelTurn(yAngleRadians, {}), scale);
	registry.Assign<Mesh>(barrelThing, resources::HashIdentifier(barrel), static_cast<int8_t>(0), static_cast<int8_t>(0));
	registry.Assign<WaterCannonBarrel>(barrelThing, WaterCannonBarrel {.cannon = cannon});
	registry.Assign<WaterCannon>(cannon, WaterCannon {.barrel = barrelThing, .pivot = pivot});
	return cannon;
}
