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

#include "3D/AllMeshes.h"
#include "Enums.h"

namespace openblack::ecs::components
{

/// The clip a villager's state chose for it, where the state picks its own rather than its table's. A choice belongs
/// to the state that made it: a later state chooses afresh.
struct VillagerClip
{
	VillagerStates state {VillagerStates::InvalidState};
	AnimId clip {AnimId::Invalid};
};

/// The player whose throw put a villager on a water cell, which the landing keeps. Its drowning goes to this player.
struct LastInteractingPlayer
{
	std::optional<PlayerNames> player;
};

/// The flying thing a villager is pointing at
struct WatchedFlyingObject
{
	entt::entity object {entt::null};
};

} // namespace openblack::ecs::components
