/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/entity.hpp>

#include "ECS/Components/Abode.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"

namespace openblack
{
struct GObjectInfo;
} // namespace openblack

namespace openblack::ecs::world_objects
{

/// The stores of the components that the table row of an object's kind reads, found one time for a walk of many
/// things. Make the set again when the walk can make the first component of one of its kinds.
using InfoStores = ComponentLookups<components::Villager, components::Creature, components::Tree, components::DeadTree,
                                    components::Abode, components::SpellDispenser, components::Mesh, components::BigForest,
                                    components::AnimatedStatic, components::Feature, components::Pot, components::MobileStatic,
                                    components::MobileObject, components::Ball, components::Scaffold>;

/// The same row as InfoOf, for an object that exists, with the stores of a walk
[[nodiscard]] const GObjectInfo* InfoOf(const InfoStores& stores, entt::entity object);

} // namespace openblack::ecs::world_objects
