/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <string>

#include "Creature/CreatureSpells.h"

/// The text of the debug windows about the spells on a creature
namespace openblack::debug::creature_spells_text
{

/// The spells that are on the creature, each with its phase and its turns: " Freeze (holding, 12 turns)". The text is
/// empty when no spell is on the creature. A creature has no slot for a spell of Creature Isle until it takes one, and
/// such a spell is off.
[[nodiscard]] std::string ActiveSpells(const creature_spells::Spells& spells);

} // namespace openblack::debug::creature_spells_text
