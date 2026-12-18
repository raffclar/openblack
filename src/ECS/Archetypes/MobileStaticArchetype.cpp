/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "MobileStaticArchetype.h"

#include "AbodeArchetype.h"
#include "Common/X87Angle.h"
#include "ECS/Components/EnvironmentMapped.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Transform.h"
#include "ECS/MobileStaticRules.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Utils.h"

using namespace openblack;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;

entt::entity MobileStaticArchetype::Create(const glm::vec3& position, MobileStaticInfo type, float altitude,
                                           float xAngleRadians, float yAngleRadians, float zAngleRadians, float scale)
{
	// The row is a row of the info struct, or in Creature Isle a row after them
	const auto* row = GMobileStaticInfo::FindRow(type);
	if (row == nullptr)
	{
		return entt::null;
	}
	const auto& info = *row;

	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	// It takes its place in the order of the things made
	TakeThingMadePlace();

	const glm::vec3 offset(0.0f, altitude, 0.0f);

	registry.Assign<Transform>(entity, position + offset, x87::GameTurnMatrix(xAngleRadians, yAngleRadians, zAngleRadians),
	                           glm::vec3(scale));
	registry.Assign<Mobile>(entity);
	registry.Assign<MobileStatic>(entity, type);
	if (mobile_static_rules::IsScriptRock(type, info.mobileType))
	{
		registry.Assign<Rock>(entity);
	}
	// The program of the edition can draw some rows with the environment map. A rock never takes it.
	else if (Locator::infoExtras::has_value() &&
	         info::DrawsMobileStaticWithEnvironmentMap(Locator::infoExtras::value().Layout(), static_cast<size_t>(type)))
	{
		registry.Assign<EnvironmentMapped>(entity);
	}
	const auto resourceId = resources::HashIdentifier(info.meshId);
	registry.Assign<Mesh>(entity, resourceId, static_cast<int8_t>(0), static_cast<int8_t>(1));

	// A bonfire's flames are a spot visual on it that burns for as long as it stands; it is no fire, so it never spreads,
	// hurts or heats what is held over it
	if (type == MobileStaticInfo::Bonfire && Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Show(
		    {.type = SpotVisualType::Bonfire, .position = position + offset, .turns = -1, .owner = entity});
	}

	// The thing keeps the angles it got
	ecs::placed_turn::KeepAngles(Locator::entitiesRegistry::value(), entity,
	                             glm::vec3(xAngleRadians, yAngleRadians, zAngleRadians));
	return entity;
}
