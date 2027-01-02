/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>

#include <entt/entity/fwd.hpp>

#include "3D/AllMeshes.h"
#include "Enums.h"
#include "InfoLayout.h"
#include "Physics/Materials.h"

namespace openblack
{
struct InfoConstants;
namespace ecs
{
class Registry;
}
} // namespace openblack

/// What the physics makes of each kind of object: which material it is made of, how heavy it is, whether it can fly,
/// whether flying things hit it, and the shape of its body.
namespace openblack::ecs::physics_classes
{

/// The shape a kind of object's body takes
enum class BodyKind : uint8_t
{
	/// No body: the physics passes it by
	None,
	/// The model's own points and triangles
	Model,
	/// A spindle along the trunk
	Tree,
	VillagerBox,
	AnimalBox,
	/// The creature's skeleton, as ellipsoids
	Creature,
	/// The physical shield's dome, as it stands
	ShieldDome,
	/// A gate, the piper's cave or the phone box: a collision model of its own, picked by its state; a vortex: its unseen
	/// cylinder
	CollisionModel,
	/// A piece broken off a building: a slab of its triangles
	BuildingPiece,
};

/// What the physics knows of an object's kind
struct ClassFacts
{
	BodyKind body {BodyKind::None};
	physics::MaterialRow row {physics::MaterialRow::DefaultUnmovable};
	/// It can be thrown, dropped or knocked into flight
	bool canBecomePhysicsObject {false};
	/// Flying bodies hit it: it becomes a resting obstacle when something moves near it
	bool interacts {false};
	/// Its own points are tested against other bodies' faces; buildings and the temple's heart only take hits
	bool checksPoints {true};
	/// It stays in the physics whether or not anything moves near it (the physical shield)
	bool alwaysStays {false};
	/// Thrown, it breaks buildings: rocks and the bowling ball
	bool physicallyDestroysAbodes {false};
	/// A standing tree or a crop, whose centre of mass is lower and whose spindle reaches below its base
	bool rooted {false};
	/// The weight of a kind whose body has a weight of its own, whatever its size: buildings, the temple's heart and the
	/// creature
	std::optional<float> fixedMass;
	/// Moved by bones: drawn turned a quarter about its up axis from its body
	bool animated {false};
	/// A script holds it where it is: it is never thrown, dropped or knocked into flight
	bool immovable {false};
	/// Its body moves: a villager's, an animal's, a tree's and a building piece's always do; a model's only when its object
	/// can become a physics object and isn't held immovable
	bool dynamic {false};
	/// The weight of its body is never raised to the least a body weighs (a tree's isn't)
	bool unclampedMass {false};
	/// The model a gate, the piper's cave, the phone box or a vortex collides with
	std::optional<uint32_t> collisionMesh;
	/// Its body lies over the shape of the land: each point of its model goes up by the land under it, less the land
	/// under the model's origin. A model that follows the land does this, and the physical shield's dome too.
	bool followsLand {false};
};

/// What deciding an object's kind needs from the rest of the game
struct ClassInputs
{
	/// Its life, 0 to 1
	float life {1.0f};
	/// How much of a building is built, 0 to 1
	float percentBuilt {1.0f};
	/// A villager that can be reached: not at home, not in a hand, not hiding in a building
	bool villagerReachable {true};
	/// A pile that is part of a storage pit
	bool partOfStoragePit {false};
	/// A script holds it where it is: it never becomes a physics object, and a model's body never moves
	bool immovable {false};
	/// A scaffold that stands in its place of a workshop's yard: it never becomes a physics object
	bool scaffoldInYard {false};
	/// A scaffold that stands on a building site: it never becomes a physics object
	bool scaffoldOnSite {false};
};

/// The kind of an object, from its components and its table row
[[nodiscard]] ClassFacts Classify(const Registry& registry, entt::entity entity, const InfoConstants& info,
                                  const ClassInputs& inputs);
/// The physicallyDestroysAbodes fact that Classify gives the object. This check does not find the other facts, so it
/// costs less. The other inputs of Classify do not change this fact.
[[nodiscard]] bool PhysicallyDestroysAbodes(const Registry& registry, entt::entity entity, const InfoConstants& info);

/// The row whose physics a mobile object of a row takes. `kind` is the kind that the info table gives the row.
/// - A lump of poo always takes the row of the poo.
/// - The game makes a row of the crop kind as a crop, and a row of the creed kind as a creed. Thus the eyes row is a
///   creed.
/// - Every other row takes its own physics, whatever kind the table gives it.
[[nodiscard]] MobileObjectInfo MobileObjectPhysicsRow(MobileObjectInfo row, MobileObjectInfo kind);

/// Whether a static's model is one of the toys the hand plays with
[[nodiscard]] bool IsToyModel(MeshId mesh);
/// Whether a static is a toy, by the rule of the edition: by its model, or by its kind
[[nodiscard]] bool IsToyStatic(const info::FileLayout& layout, MeshId mesh, MobileStaticInfo kind);
/// Whether a thing is a toy: the football, or a static that is a toy by the rule of the edition
[[nodiscard]] bool IsToy(const Registry& registry, entt::entity entity, const InfoConstants& info);
/// Whether a static's model is a fence
[[nodiscard]] bool IsFenceModel(MeshId mesh);

/// An object's weight: its table weight times its scale cubed
[[nodiscard]] float Weight(float infoWeight, float scale);
/// The row of the villager table of the man with the head of a mule, whom only Creature Isle has
inline constexpr auto k_MuleManRow = static_cast<VillagerInfo>(84);
/// The material of a villager, by its row of the villager table. The man with the head of a mule has his own material,
/// with no air drag.
[[nodiscard]] physics::MaterialRow VillagerMaterial(VillagerInfo kind);
/// A body's mass from its object's weight: never below a hundredth, and a hundredth for a weight that is not a number
[[nodiscard]] float BodyMass(float weight);

} // namespace openblack::ecs::physics_classes
