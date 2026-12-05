/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <functional>

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>

#include "3D/MapCoords.h"

namespace openblack::ecs
{
class Registry;
}

/// Where a thing is, as the map keeps it
namespace openblack::ecs::thing_map_place
{

/// Where a thing is, as a map position with altitude 0. A thing that moves in map units has its place in map units: a
/// flock, an animal that no hand holds, a firefly, and a walker where its walk holds it. Their metres are not used, because
/// they are where the thing is drawn, or because metres cannot keep every map position far from the corner of the map. A thing
/// that the game put at an exact map position keeps that position while it stays there. Any other thing is where it stands. A
/// thing with no place is at the corner of the map.
[[nodiscard]] map_coords::MapCoords Of(const Registry& registry, entt::entity thing);

/// Where a thing is, as Of gives it, with the height of the thing above the land as the altitude. A creature that keeps
/// the map position of its turn has the altitude of that turn (see TakeFromBody). A thing with no metres has altitude 0.
[[nodiscard]] map_coords::MapCoords OfWithAltitude(const Registry& registry, entt::entity thing);

/// The map position of where a body stands: x and z by ToFixed, and the height of the body above the land at that map
/// position as the altitude. A thing with no metres is at the corner of the map.
[[nodiscard]] map_coords::MapCoords FromBody(const Registry& registry, entt::entity thing);

/// Whether the turn of a creature moves its map position to where its body stands. The map position stays when the body
/// is off the map, and when another creature carries the creature.
[[nodiscard]] constexpr bool TurnMovesPlace(const map_coords::MapCoords& body, bool carriedByCreature)
{
	return map_coords::InBounds(body) && !carriedByCreature;
}

/// The turn of a creature takes its map position from where its body stands (see FromBody and TurnMovesPlace). The
/// creature keeps this map position and its altitude until its next turn, also while its walk moves it (see
/// FollowWalk). Gives true when the map position moved.
bool TakeFromBody(Registry& registry, entt::entity creature, bool carriedByCreature);

/// A thing that its walk moved keeps the map position that it had. `from` is the x and z of its metres before the walk
/// moved it. A thing that something else moved since it got its map position keeps nothing.
void FollowWalk(Registry& registry, entt::entity thing, glm::vec2 from);

/// Gives a thing the exact map position that the game puts it at, where its metres are now. A walker's walk and an
/// animal's turn also start from this map position. A thing with no metres gets nothing.
void Keep(Registry& registry, entt::entity thing, const map_coords::MapCoords& place);

/// Puts a thing at an exact map position: its metres become those of the map position, at the given height, and the
/// thing keeps the map position (see Keep). A thing in the map's cells goes into the cells of the new place at once.
void Put(Registry& registry, entt::entity thing, const map_coords::MapCoords& place, float height);

/// A thing that turned or changed its size comes out of the map's cells and goes in again at once, as the game does
/// (see MapInterface::Reinsert). Nothing changes for a thing that is not in the cells.
void Reinsert(entt::entity thing);
/// A thing that changes its size comes out of the map's cells before the change and goes in again after it, as the
/// game does (see MapInterface::Reinsert). A thing that is not in the cells only changes.
void ReinsertWith(entt::entity thing, const std::function<void()>& change);
/// A thing takes a size that is the same along every axis. Only a new size changes the thing. Then the thing comes out of
/// the map's cells at its old size and goes in again at its new size, as ReinsertWith does. Gives true when the size
/// changed.
bool Resize(Registry& registry, entt::entity thing, float scale);

} // namespace openblack::ecs::thing_map_place
