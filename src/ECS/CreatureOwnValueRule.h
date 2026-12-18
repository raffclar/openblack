/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Creature/CreatureSpells.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "Locator.h"

namespace openblack::ecs
{

/// The rule for the own size, strength and alignment of a creature in the game that the program plays. The edition
/// selects the rule. A program with no edition service plays the base game.
[[nodiscard]] inline creature_spells::OwnValueRule CreatureOwnValueRule()
{
	return creature_spells::OwnValueRuleOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                                     : edition::Edition::Base);
}

} // namespace openblack::ecs
