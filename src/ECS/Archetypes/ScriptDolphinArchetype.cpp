/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptDolphinArchetype.h"

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Animals/ScriptDolphin.h"
#include "Common/X87Angle.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/ScriptDolphin.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Utils.h"

using namespace openblack;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;

entt::entity ScriptDolphinArchetype::Create(const glm::vec3& position, MeshId model, float yAngleRadians, float scale)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	// It takes its place in the order of the things made
	TakeThingMadePlace();
	// The script gives no height: the dolphin is on the land, and on the sea the land is at the level of the sea
	const map_coords::MapCoords at {
	    .x = map_coords::ToFixed(position.x), .z = map_coords::ToFixed(position.z), .altitude = 0.0f};
	auto& dolphin = registry.Assign<ScriptDolphin>(entity);
	dolphin.position = at;
	dolphin.turnStart = at;
	dolphin.angle = yAngleRadians;
	const glm::vec2 xz(map_coords::ToMetres(at.x), map_coords::ToMetres(at.z));
	const float height = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
	registry.Assign<Transform>(entity, glm::vec3(xz.x, height, xz.y),
	                           x87::GameTurnMatrix(0.0f, animals::script_dolphin::DrawnAngle(yAngleRadians), 0.0f),
	                           glm::vec3(scale));
	registry.Assign<Mesh>(entity, resources::HashIdentifier(model), static_cast<int8_t>(0), static_cast<int8_t>(0));
	// Posed by the clip of its move, in the light of the land
	registry.Assign<AnimalPose>(entity, AnimalPose {.light = AnimalLight::Land});
	return entity;
}
