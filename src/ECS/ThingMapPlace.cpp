/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ThingMapPlace.h"

#include <glm/gtx/vec_swizzle.hpp>

#include "3D/LandIslandInterface.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/Firefly.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/MapPlace.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "Locator.h"

namespace openblack::ecs
{

map_coords::MapCoords thing_map_place::Of(const Registry& registry, entt::entity thing)
{
	using components::Animal;
	using components::Firefly;
	using components::Flock;
	using components::MapPlace;
	using components::Transform;
	using components::WallHug;
	if (const auto* flock = registry.TryGet<const Flock>(thing))
	{
		return {.x = flock->place.x, .z = flock->place.z};
	}
	// An animal in a hand is where the hand holds it, as all held things are, because its turns stop
	if (const auto* animal = registry.TryGet<const Animal>(thing);
	    animal != nullptr && !registry.AnyOf<components::InHand, components::HeldByCreature>(thing))
	{
		return {.x = animal->move.position.x, .z = animal->move.position.y};
	}
	if (const auto* firefly = registry.TryGet<const Firefly>(thing))
	{
		return {.x = firefly->at.x, .z = firefly->at.z};
	}
	const auto* at = registry.TryGet<const components::Transform>(thing);
	if (at == nullptr)
	{
		return {};
	}
	// A walker is where its walk holds it, unless something else moved it since
	const auto metres = glm::xz(at->position);
	if (const auto* walk = registry.TryGet<const WallHug>(thing); walk != nullptr && walk->placedAt == metres)
	{
		return {.x = walk->position.x, .z = walk->position.y};
	}
	// A thing that the game put at an exact map position keeps it while it stays there
	if (const auto* kept = registry.TryGet<const MapPlace>(thing); kept != nullptr && kept->placedAt == metres)
	{
		return {.x = kept->place.x, .z = kept->place.z};
	}
	return {.x = map_coords::ToFixed(metres.x), .z = map_coords::ToFixed(metres.y)};
}

glm::vec2 thing_map_place::FlatOf(const Registry& registry, entt::entity thing)
{
	const auto place = Of(registry, thing);
	return {map_coords::ToMetres(place.x), map_coords::ToMetres(place.z)};
}

glm::vec3 thing_map_place::PointOf(const Registry& registry, entt::entity thing)
{
	const auto place = OfWithAltitude(registry, thing);
	const float ground =
	    Locator::terrainSystem::has_value() ? map_coords::GroundAt(Locator::terrainSystem::value(), place) : 0.0f;
	return {map_coords::ToMetres(place.x), ground + place.altitude, map_coords::ToMetres(place.z)};
}

map_coords::MapCoords thing_map_place::OfWithAltitude(const Registry& registry, entt::entity thing)
{
	auto place = Of(registry, thing);
	const auto* at = registry.TryGet<const components::Transform>(thing);
	// A creature keeps the height above the land that its turn took with its map position
	if (const auto* kept = registry.TryGet<const components::MapPlace>(thing);
	    at != nullptr && kept != nullptr && kept->altitude.has_value() && kept->placedAt == glm::xz(at->position))
	{
		place.altitude = *kept->altitude;
		return place;
	}
	// An animal that moves by itself keeps its height above the land, also after its walk moved its map position. A
	// hand, a creature, a tornado or the physics put the body of the animal where the animal is.
	if (const auto* animal = registry.TryGet<const components::Animal>(thing);
	    animal != nullptr &&
	    !registry.AnyOf<components::InHand, components::HeldByCreature, components::InPhysics, components::CarriedByTornado>(
	        thing))
	{
		place.altitude = animal->height;
		return place;
	}
	if (at == nullptr)
	{
		return place;
	}
	const auto landUnder = AltitudeLandOf(registry, thing);
	const float ground =
	    Locator::terrainSystem::has_value() ? map_coords::GroundAt(Locator::terrainSystem::value(), landUnder) : 0.0f;
	place.altitude = at->position.y - ground;
	return place;
}

map_coords::MapCoords thing_map_place::AltitudeLandOf(const Registry& registry, entt::entity thing)
{
	// A walk moves the map position and keeps the altitude. The body stays at the place of the last turn end, so the
	// altitude of a walker is the height of the body above the land under the body, not under the new map position.
	const auto* at = registry.TryGet<const components::Transform>(thing);
	const auto* walk = registry.TryGet<const components::WallHug>(thing);
	if (at != nullptr && walk != nullptr && walk->placedAt == glm::xz(at->position))
	{
		const auto body = FromBody(registry, thing);
		return {.x = body.x, .z = body.z};
	}
	return Of(registry, thing);
}

map_coords::MapCoords thing_map_place::FromBody(const Registry& registry, entt::entity thing)
{
	const auto* at = registry.TryGet<const components::Transform>(thing);
	if (at == nullptr)
	{
		return {};
	}
	if (!Locator::terrainSystem::has_value())
	{
		return map_coords::FromWorld(at->position, [](const map_coords::MapCoords& /*coords*/) { return 0.0f; });
	}
	return map_coords::FromWorld(Locator::terrainSystem::value(), at->position);
}

bool thing_map_place::TakeFromBody(Registry& registry, entt::entity creature, bool carriedByCreature)
{
	const auto* at = registry.TryGet<const components::Transform>(creature);
	const auto place = FromBody(registry, creature);
	if (at == nullptr || !TurnMovesPlace(place, carriedByCreature))
	{
		return false;
	}
	// The looks of the turn see the land from the map position that the creature had before this move
	const auto before = Of(registry, creature);
	registry.AssignOrReplace<components::MapPlace>(creature, components::MapPlace {.place = {.x = place.x, .z = place.z},
	                                                                               .placedAt = glm::xz(at->position),
	                                                                               .altitude = place.altitude,
	                                                                               .before = before});
	return true;
}

std::optional<map_coords::MapCoords> thing_map_place::TurnLooksFrom(const Registry& registry, entt::entity creature)
{
	if (registry.AllOf<components::InHand>(creature))
	{
		return std::nullopt;
	}
	const auto* kept = registry.TryGet<const components::MapPlace>(creature);
	const auto* at = registry.TryGet<const components::Transform>(creature);
	// The body has not moved since its turn took the map position, so the same test tells whether the turn moved it
	if (kept == nullptr || at == nullptr || kept->placedAt != glm::xz(at->position) ||
	    !TurnMovesPlace(FromBody(registry, creature), registry.AllOf<components::HeldByCreature>(creature)))
	{
		return std::nullopt;
	}
	return kept->before;
}

void thing_map_place::FollowWalk(Registry& registry, entt::entity thing, glm::vec2 from)
{
	const auto* kept = registry.TryGet<const components::MapPlace>(thing);
	const auto* at = registry.TryGet<const components::Transform>(thing);
	if (kept != nullptr && at != nullptr && kept->placedAt == from)
	{
		const auto metres = glm::xz(at->position);
		registry.Write<components::MapPlace>(thing, [metres](components::MapPlace& place) { place.placedAt = metres; });
	}
}

void thing_map_place::Keep(Registry& registry, entt::entity thing, const map_coords::MapCoords& place)
{
	const auto* at = registry.TryGet<const components::Transform>(thing);
	if (at == nullptr)
	{
		return;
	}
	const auto metres = glm::xz(at->position);
	const bool firstPlace = !registry.AllOf<components::MapPlace>(thing);
	registry.AssignOrReplace<components::MapPlace>(
	    thing, components::MapPlace {.place = {.x = place.x, .z = place.z}, .placedAt = metres});
	if (auto* walk = registry.TryGet<components::WallHug>(thing))
	{
		walk->position = {place.x, place.z};
		walk->placedAt = metres;
	}
	if (auto* animal = registry.TryGet<components::Animal>(thing))
	{
		animal->move.position = {place.x, place.z};
	}
	// A creature that gets its first exact map position where it was made, with its home there, gets this map position as
	// its home
	auto* leash = firstPlace ? registry.TryGet<components::CreatureLeash>(thing) : nullptr;
	if (leash != nullptr && leash->home.has_value() && leash->homeOnMap.has_value() && glm::xz(*leash->home) == metres &&
	    leash->homeOnMap->x == map_coords::ToFixed(metres.x) && leash->homeOnMap->z == map_coords::ToFixed(metres.y))
	{
		leash->homeOnMap = place;
	}
}

void thing_map_place::Put(Registry& registry, entt::entity thing, const map_coords::MapCoords& place, float height)
{
	auto* at = registry.TryGet<components::Transform>(thing);
	if (at == nullptr)
	{
		return;
	}
	at->position = {map_coords::ToMetres(place.x), height, map_coords::ToMetres(place.z)};
	Keep(registry, thing, place);
	// It goes into the map cells of the new place at once, as the game moves it, also a thing that does not move by
	// itself
	if (Locator::entitiesMap::has_value())
	{
		Locator::entitiesMap::value().Placed(thing);
	}
}

void thing_map_place::Reinsert(entt::entity thing)
{
	if (Locator::entitiesMap::has_value())
	{
		Locator::entitiesMap::value().Reinsert(thing);
	}
}

void thing_map_place::ReinsertWith(entt::entity thing, const std::function<void()>& change)
{
	if (!Locator::entitiesMap::has_value())
	{
		change();
		return;
	}
	Locator::entitiesMap::value().ReinsertWith(thing, change);
}

bool thing_map_place::Resize(Registry& registry, entt::entity thing, float scale)
{
	const auto* transform = registry.TryGet<const components::Transform>(thing);
	if (transform == nullptr || transform->scale.x == scale)
	{
		return false;
	}
	ReinsertWith(thing, [&registry, thing, scale]() { registry.Get<components::Transform>(thing).scale = glm::vec3(scale); });
	return true;
}

} // namespace openblack::ecs
