/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "WalkPathSystem.h"

#include <utility>
#include <vector>

#include <glm/vec2.hpp>
#include <spdlog/spdlog.h>

#include "3D/CameraEdits.h"
#include "3D/LandIslandInterface.h"
#include "ECS/Components/Shark.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WalkPath.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Registry.h"
#include "ECS/ThingMapPlace.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

bool WalkPathSystem::Start(entt::entity thing, int32_t number, bool forward, float from, float to)
{
	auto track = camera_edits::FindTrack(number);
	if (track == nullptr)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "Cannot load track No {}", number);
		return false;
	}
	auto walk = camera_track::StartWalk(*track, forward, from, to);
	auto& registry = Locator::entitiesRegistry::value();
	const auto listPlace = ecs::local_draw_walk::TrackListPlace(registry, thing);
	registry.AssignOrReplace<WalkPath>(
	    thing, WalkPath {.number = number, .track = std::move(track), .walk = walk, .listPlace = listPlace});
	return true;
}

void WalkPathSystem::ProcessTurn()
{
	if (!Locator::terrainSystem::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto& land = Locator::terrainSystem::value();
	std::vector<entt::entity> done;
	registry.Each<WalkPath, Transform>([&](entt::entity entity, WalkPath& path, Transform& /*unused*/) {
		// A living walks its own track in its state
		if (path.living)
		{
			return;
		}
		const auto at = camera_track::WalkTurn(path.walk, *path.track);
		if (!at.has_value())
		{
			done.push_back(entity);
			return;
		}
		// The map position there, on the land; a shark moves for its turn and is drawn getting there
		const auto place = map_coords::FromMetres(*at);
		const auto metres = map_coords::ToMetres(place);
		const glm::vec3 position(metres.x, land.GetHeightAt(metres), metres.y);
		if (auto* shark = registry.TryGet<Shark>(entity))
		{
			shark->position = position;
		}
		else
		{
			ecs::thing_map_place::Put(registry, entity, place, position.y);
		}
	});
	for (const auto entity : done)
	{
		registry.Remove<WalkPath>(entity);
	}
	registry.SetDirty();
}
