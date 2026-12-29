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

#include "ECS/Components/Creature.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"
#include "Enums.h"

namespace openblack::ecs
{

/// The player that a miracle of a creature belongs to: the player of the creature. In Creature Isle, a tyke has no
/// player, so its miracle belongs to the player of its master. It is the neutral player when neither has a player.
[[nodiscard]] inline PlayerNames PlayerOfCreatureCast(const Registry& registry, entt::entity creature)
{
	const auto ownerOf = [&registry](entt::entity entity) {
		const auto* body = registry.Valid(entity) ? registry.TryGet<const components::Creature>(entity) : nullptr;
		return body != nullptr ? body->owner : PlayerNames::NEUTRAL;
	};
	const auto owner = ownerOf(creature);
	const auto* link = owner == PlayerNames::NEUTRAL && registry.Valid(creature)
	                       ? registry.TryGet<const components::TykeMaster>(creature)
	                       : nullptr;
	return link != nullptr ? ownerOf(link->master) : owner;
}

} // namespace openblack::ecs
