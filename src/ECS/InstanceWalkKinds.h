/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

namespace openblack::ecs::components
{
struct Animal;
struct AtHome;
struct BuildingDamage;
struct CarriedByTornado;
struct CreatureAnimation;
struct CreatureMorph;
struct CreedObject;
struct DetailMeshes;
struct DrawnHeight;
struct Firefly;
struct Hand;
struct HandPulled;
struct HeldByCreature;
struct HiddenByState;
struct HighDetail;
struct InHand;
struct Mesh;
struct PhysicsDrawPose;
struct Pot;
struct Reward;
struct ScaffoldDrawnScale;
struct ScaffoldGhost;
struct ScriptHighlight;
struct Shark;
struct Temple;
struct TempleInteriorPart;
struct TownCentreIcon;
struct TownDesireFlag;
struct Transform;
struct Tree;
struct VillageTotemGhostHidden;
struct VillagerPose;
struct WalkPath;
} // namespace openblack::ecs::components

namespace openblack::ecs
{

/// The kinds of component that the walk over the things with a model reads before it knows that a thing outside the
/// land's draw list shows nothing. A thing with none of these kinds gives the same result in each frame while the draw
/// list and its map cells stay the same. The registry marks a thing when it gains or loses one of these kinds (see
/// Registry::InstanceWalkKindChanges).
template <template <typename...> typename List>
using InstanceWalkKinds =
    List<components::AtHome, components::CreedObject, components::Hand, components::HiddenByState, components::HighDetail,
         components::ScriptHighlight, components::Temple, components::TownCentreIcon, components::WalkPath>;

/// The kinds of component that tell whether a thing outside the land's draw list shows nothing at all, or keeps a slot
/// for a thing too far off. A pot that holds nothing keeps no slot, thus the walk tests the pot in each frame. The
/// registry marks a thing when it gains or loses one of these kinds.
template <template <typename...> typename List>
using InstanceWalkShapeKinds = List<components::CreatureMorph, components::DetailMeshes, components::Pot>;

/// The kinds of component that move the place where the walk draws a thing, or change its model. A thing outside the
/// land's draw list with none of these kinds and none of InstanceWalkKinds keeps the same slot for a thing too far off
/// while its place and its model stay the same. The registry marks a thing when it gains or loses one of these kinds.
template <template <typename...> typename List>
using InstanceWalkPlaceKinds =
    List<components::Animal, components::BuildingDamage, components::CarriedByTornado, components::CreatureAnimation,
         components::DrawnHeight, components::Firefly, components::HandPulled, components::HeldByCreature, components::InHand,
         components::PhysicsDrawPose, components::Reward, components::ScaffoldDrawnScale, components::ScaffoldGhost,
         components::Shark, components::TownDesireFlag, components::VillagerPose>;

/// The kinds of component that change which things the walk visits, and in which order, when a thing with a model gains
/// or loses one of them. The walk goes along the store of the models.
template <template <typename...> typename List>
using InstanceWalkOrderKinds =
    List<components::Transform, components::Tree, components::TempleInteriorPart, components::VillageTotemGhostHidden>;

} // namespace openblack::ecs
