/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Creature/CreaturePhysiology.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "Locator.h"

namespace openblack::ecs
{

/// Whether the body of a creature has its turn now. The edition selects the rule for the holds of the body. A program
/// with no edition service plays the base game.
[[nodiscard]] inline bool CreatureBodyTurns(const Registry& registry, entt::entity creature)
{
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	creature_physiology::BodyHolds holds;
	if (Locator::cinematicDirectorSystem::has_value())
	{
		const auto& director = Locator::cinematicDirectorSystem::value();
		holds.scriptWideScreen = director.IsWideScreenOn() && director.GetWideScreenOwner() != 0;
	}
	holds.scriptControlled = registry.AllOf<components::ScriptControlled>(creature);
	const auto* leash = registry.TryGet<const components::CreatureLeash>(creature);
	holds.walksBack = leash != nullptr && leash->returnTo.has_value();
	return creature_physiology::BodyTurns(creature_physiology::HoldsStopBody(edition), holds);
}

} // namespace openblack::ecs
