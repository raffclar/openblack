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

#include <glm/vec2.hpp>

#include "Creature/CreatureSpellMind.h"
#include "Creature/CreatureSpells.h"

namespace openblack::ecs::components
{

/// The miracles cast on a creature and what they are doing to it
struct CreatureSpells
{
	creature_spells::Spells spells;
	/// How frozen it is, 0 to 1: its body slows to a stop and takes an icy look
	float freeze {0.0f};
	/// How far it has fizzed out of sight, 0 to the most invisible makes it
	float fizz {0.0f};
	/// How far the static it fizzes through has slid across its skin, which slides on only while it is drawn fizzing
	glm::vec2 staticScroll {0.0f};
	/// Others don't see it while it is invisible
	bool invisible {false};
	/// The freeze paused its mind, which it starts again as it thaws
	bool pausedMind {false};
	/// The smallest and largest the size spells take it to, which scripts may change
	float smallestSize {creature_spells::k_SmallestSize};
	float largestSize {creature_spells::k_LargestSize};
	/// A desire a spell made dominant over the others, while it lasts
	std::optional<creature_spell_mind::Cheat> cheat;
};

/// In Creature Isle, the Anti-Spell took hold of the creature: the creature refuses each new spell until the Anti-Spell
/// wears off
struct CreatureAntiSpell
{
	/// How many times the shield of the Anti-Spell came over the creature: one time when the Anti-Spell took hold, and
	/// one time for each spell that it refused. The frames show a new shield for each.
	uint16_t shields {0};
	/// How many of those shields flashed: the shield that took hold over a spell, and each shield that refused a spell
	uint16_t flashes {0};
};

/// In Creature Isle, the Fast spell took hold of the creature: it walks and runs at the speed of the largest creature
/// until the spell wears off
struct CreatureFast
{
};

/// In Creature Isle, the game turn when the creature last cast the Fast miracle on itself before a long walk. A creature
/// without this component never did it. Its mind file keeps the turn.
struct SelfFastTurn
{
	uint32_t turn {0};
};

} // namespace openblack::ecs::components
