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

#include "ECS/Components/LivingAction.h"
#include "Enums.h"

namespace openblack::ecs
{
class Registry;

/// The state that a villager works towards, by the rule of the game: its top state when the table of villager states
/// marks that state as final, else its final state. Without the villagers' states, it is the final state.
[[nodiscard]] VillagerStates VillagerFinalStateOf(const components::LivingAction& action);

/// Whether a thing is a villager on its way to die: its final state, by the rule of the game, is the state of a villager
/// that dies. The game makes such a villager not available. The hand can do nothing with it, the cursor does not pick
/// it, and its sounds, reactions and dances stop.
[[nodiscard]] bool IsDyingVillager(const Registry& registry, entt::entity thing);

} // namespace openblack::ecs
