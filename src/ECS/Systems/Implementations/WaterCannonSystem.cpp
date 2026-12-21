/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "WaterCannonSystem.h"

#include <cstdint>

#include <optional>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <fmt/format.h>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "ECS/Archetypes/MobileStaticArchetype.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WaterCannon.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "Locator.h"
#include "Physics/WaterCannonRules.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The row of the shot in the mobile statics of Creature Isle
constexpr auto k_ShotRow = static_cast<MobileStaticInfo>(87);
/// The angles in radians that a shot starts with
constexpr float k_ShotLean = 1.5707964f;

float AngleOf(const ecs::Registry& registry, entt::entity cannon)
{
	return ecs::placed_turn::AnglesOf(registry, cannon).y;
}

/// The height of a point above the land
float AltitudeOf(const glm::vec3& point)
{
	const float land =
	    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(glm::vec2(point.x, point.z)) : 0.0f;
	return point.y - land;
}

/// The barrel stands on its pivot, turned with the aim
void TurnBarrel(ecs::Registry& registry, entt::entity entity, const WaterCannon& cannon)
{
	if (!registry.Valid(cannon.barrel))
	{
		return;
	}
	if (auto* barrel = registry.TryGet<Transform>(cannon.barrel); barrel != nullptr)
	{
		barrel->position = cannon.pivot;
		barrel->rotation = water_cannon::BarrelTurn(AngleOf(registry, entity), cannon.aim);
		registry.SetDirty();
	}
}

/// The end of the barrel: the first marked point of its model. Without the model, the point that the barrel turns about.
glm::vec3 MuzzleOf(const ecs::Registry& registry, const WaterCannon& cannon)
{
	if (!registry.Valid(cannon.barrel) || !Locator::resources::has_value())
	{
		return cannon.pivot;
	}
	const auto* transform = registry.TryGet<const Transform>(cannon.barrel);
	const auto* mesh = registry.TryGet<const Mesh>(cannon.barrel);
	auto& meshes = Locator::resources::value().GetMeshes();
	if (transform == nullptr || mesh == nullptr || !meshes.Contains(mesh->id))
	{
		return cannon.pivot;
	}
	const auto model = meshes.Handle(mesh->id);
	if (model->GetExtraMetrics().empty())
	{
		return cannon.pivot;
	}
	return transform->position + (transform->rotation * (glm::vec3(model->GetExtraMetrics().front()[3]) * transform->scale));
}

void RemoveShot(entt::entity shot)
{
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().RemoveObject(shot, false, true);
	}
	if (Locator::entitiesRegistry::value().Valid(shot))
	{
		ecs::world_objects::Remove(shot);
	}
}
} // namespace

void WaterCannonSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	registry.Each<WaterCannon, const Transform>([&](entt::entity entity, WaterCannon& cannon, const Transform& transform) {
		std::erase_if(cannon.shots, [&](entt::entity shot) {
			if (!registry.Valid(shot) || !registry.AllOf<WaterCannonShot, Transform>(shot))
			{
				return true;
			}
			const auto& at = registry.Get<const Transform>(shot).position;
			const bool flying = Locator::dynamicsSystem::has_value() && Locator::dynamicsSystem::value().IsFlying(shot);
			if (!registry.Get<const WaterCannonShot>(shot).struck &&
			    water_cannon::ShotStays(flying, AltitudeOf(at), glm::distance(at, transform.position)))
			{
				return false;
			}
			gone.push_back(shot);
			return true;
		});
		TurnBarrel(registry, entity, cannon);
	});
	registry.Each<const WaterCannonBarrel>([&](entt::entity entity, const WaterCannonBarrel& barrel) {
		if (!registry.Valid(barrel.cannon) || !registry.AllOf<WaterCannon>(barrel.cannon))
		{
			gone.push_back(entity);
		}
	});
	for (const auto thing : gone)
	{
		RemoveShot(thing);
	}
}

bool WaterCannonSystem::Aim(entt::entity entity, float across, float down)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* cannon = registry.Valid(entity) ? registry.TryGet<WaterCannon>(entity) : nullptr;
	if (cannon == nullptr)
	{
		return false;
	}
	cannon->aim = water_cannon::AimAt(across, down);
	TurnBarrel(registry, entity, *cannon);
	return true;
}

bool WaterCannonSystem::Fire(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* cannon = registry.Valid(entity) ? registry.TryGet<const WaterCannon>(entity) : nullptr;
	if (cannon == nullptr)
	{
		return false;
	}
	const auto burst = water_cannon::Fire(cannon->burst, Locator::time::value().GetTurn());
	if (!burst.has_value())
	{
		return true;
	}
	const float angle = AngleOf(registry, entity);
	const auto velocity = water_cannon::ShotVelocity(angle, cannon->aim);
	const auto shot = ecs::archetypes::MobileStaticArchetype::Create(MuzzleOf(registry, *cannon), k_ShotRow, 0.0f, k_ShotLean,
	                                                                 angle, 0.0f, water_cannon::k_Scale);
	auto& fired = registry.Get<WaterCannon>(entity);
	fired.burst = *burst;
	if (shot == entt::null)
	{
		return true;
	}
	registry.Assign<WaterCannonShot>(shot);
	fired.shots.insert(fired.shots.begin(), shot);
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().InitialisePhysics(shot, {.velocity = velocity, .thrower = entity});
	}
	if (Locator::soundTagSystem::has_value())
	{
		const auto name = fmt::format("InGame.sad/{}", water_cannon::k_ShotSound);
		Locator::soundTagSystem::value().AttachObjectSound(shot, entt::hashed_string(name.c_str()).value(), false, true);
	}
	return true;
}

entt::entity WaterCannonSystem::ShotThatHits(const glm::vec3& dolphin) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	entt::entity found = entt::null;
	registry.Each<const WaterCannon>([&](const WaterCannon& cannon) {
		if (found != entt::null)
		{
			return;
		}
		for (const auto shot : cannon.shots)
		{
			const auto* transform = registry.Valid(shot) ? registry.TryGet<const Transform>(shot) : nullptr;
			if (transform != nullptr && water_cannon::Hits(transform->position, dolphin))
			{
				found = shot;
				return;
			}
		}
	});
	return found;
}
