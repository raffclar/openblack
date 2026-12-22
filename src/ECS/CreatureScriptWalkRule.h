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

#include "Creature/CreatureScriptAgendas.h"
#include "ECS/Components/RouteIgnoresThings.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "Locator.h"

namespace openblack::ecs
{

/// The rules for the walk of a creature that a script sends to a point, in the game that the program plays. The edition
/// selects the rules. A program with no edition service plays the base game.
[[nodiscard]] inline creature_mind::ScriptWalkRules CreatureScriptWalkRules()
{
	return creature_mind::ScriptWalkRulesOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                                      : edition::Edition::Base);
}

/// Turns the navigation of a creature on or off. With the navigation off, its route goes through the things on the land.
inline void SetCreatureNavigation(Registry& registry, entt::entity creature, bool on)
{
	if (on)
	{
		registry.Remove<components::RouteIgnoresThings>(creature);
	}
	else if (!registry.AllOf<components::RouteIgnoresThings>(creature))
	{
		registry.Assign<components::RouteIgnoresThings>(creature);
	}
}

} // namespace openblack::ecs
