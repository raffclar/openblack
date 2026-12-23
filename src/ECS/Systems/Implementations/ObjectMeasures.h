/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"

namespace openblack::ecs
{
class Registry;
}

// How big the things of the world are, as creatures measure them to walk up to them and cast at them (see
// creature_cast_moves): a thing's radius on the ground and height from its model and scale, the radius of a field and a fish
// farm always 5, a creature's from its size and how far its bones reach.
namespace openblack::ecs::systems::object_measures
{

/// The part of a thing whose model gives its radius on the ground and its height. A town centre's totem measures as the
/// icon on its plinth; every other thing measures as itself.
[[nodiscard]] entt::entity MeasuredPart(const Registry& registry, entt::entity entity);
/// A thing's radius on the ground, 0 for one without a model. Fields and teleport stones have fixed radii. A fireball
/// has the radius of its particle. A need flag
/// of a worship site has the radius of its model at its first size. A food pile is as wide as it is raised by what it
/// holds.
[[nodiscard]] float TwoDRadius(const Registry& registry, entt::entity entity);
/// The radius that a creature keeps clear of things by on its walks. In a temple's pen it is the radius of the creature's
/// own size, not of its shown size. While the creature clears its way, it is the radius of its shown size.
[[nodiscard]] float NavRadius(const Registry& registry, entt::entity creature);
/// How far above the land a thing's place is: a pile of food or wood is as far under the land as it sinks for what it
/// holds (a negative value). Every other thing stands on the land, at 0.
[[nodiscard]] float PlaceAltitude(const Registry& registry, entt::entity entity);
/// A thing's height, 0 for one without a model
[[nodiscard]] float Height(const Registry& registry, entt::entity entity);
/// How far the fire of a thing reaches across the land from its fire middle (FireMiddle). An area effect reaches the
/// thing by the same radius. A dead or felled tree uses a share of its height, and a worship site uses a fixed radius.
/// Every other thing uses its radius on the ground (TwoDRadius).
[[nodiscard]] float FireRadius(const Registry& registry, entt::entity entity);
/// The point across the land that the fire of a thing and an area effect on it measure from. A worship site measures
/// from its middle. A dead or felled tree measures from the middle of the box of its model, as the tree lies. Every
/// other thing measures from where it stands.
[[nodiscard]] glm::vec2 FireMiddle(const Registry& registry, entt::entity entity);
/// The fire middle (FireMiddle) as whole map units. A thing that measures from where it stands gives its own map
/// position. A worship site and a dead or felled tree change their middle from metres to map units.
[[nodiscard]] glm::ivec2 FireMiddlePlace(const Registry& registry, entt::entity entity);
/// Where a point of a model is across the land, for a model at the position with the turn and the scale. The sum adds
/// the third axis, then the second axis, then the first axis, then the position, as the game adds them.
[[nodiscard]] glm::vec2 PlacedAcrossLand(glm::vec3 point, const glm::mat3& rotation, float scale, glm::vec3 position);
/// What a creature walking up to the thing keeps clear of: the thing's radius less a share of the creature's radius on
/// its walks (NavRadius)
[[nodiscard]] float RoutePlanRadius(const Registry& registry, entt::entity entity, entt::entity creature);
/// A building or anything else of several map cells fixed to the land, or a tree: a creature walking up to one stops
/// where its walk takes it
[[nodiscard]] bool WalkedUpToItself(const Registry& registry, entt::entity entity);
/// The distance from the edge of a thing to the edge of another thing, across the land. A worship site measures from
/// its middle with its fixed reach. Every other thing measures from where it stands with its radius on the ground.
[[nodiscard]] float DistanceFromObject(const Registry& registry, entt::entity entity, entt::entity other);
/// The map position that a villager looks at when it inspects a thing. A worship site gives its middle, changed from
/// metres to a map position, with the height of the site above the ground there. Every other thing gives its own map
/// position.
[[nodiscard]] map_coords::MapCoords InspectPlace(const Registry& registry, entt::entity entity);
/// Where a thing stands, none once it has gone. A need flag of a worship site stands at the altar of its site.
[[nodiscard]] std::optional<glm::vec3> PositionOf(const Registry& registry, entt::entity entity);

} // namespace openblack::ecs::systems::object_measures
