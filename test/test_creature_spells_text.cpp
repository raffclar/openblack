/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Creature/CreatureSpells.h"
#include "Debug/CreatureSpellsText.h"

using namespace openblack;
using creature_spells::Phase;
using creature_spells::Spell;
using creature_spells::Spells;
using debug::creature_spells_text::ActiveSpells;

// A creature that never took a spell of Creature Isle has slots only for the spells of the base game
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureSpellsText, ACreatureWithNoSlotForTheSpellsOfCreatureIsleHasAText)
{
	Spells spells;
	ASSERT_EQ(spells.slots.size(), creature_spells::k_BaseSpellCount);
	EXPECT_EQ(ActiveSpells(spells), "");
	spells[Spell::Freeze] = {.phase = Phase::Holding, .turnsLeft = 12};
	spells[Spell::Itchy] = {.phase = Phase::Waiting, .turnsLeft = 3};
	EXPECT_EQ(ActiveSpells(spells), " Freeze (holding, 12 turns) Itchy (waiting, 3 turns)");
	EXPECT_EQ(spells.slots.size(), creature_spells::k_BaseSpellCount);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureSpellsText, TheSpellsOfCreatureIsleHaveNames)
{
	Spells spells;
	spells[Spell::AntiSpell] = {.phase = Phase::Starting, .turnsLeft = 1};
	EXPECT_EQ(ActiveSpells(spells), " Anti-Spell (starting, 1 turns)");
	spells[Spell::Fast] = {.phase = Phase::Finishing, .turnsLeft = 2};
	EXPECT_EQ(ActiveSpells(spells), " Anti-Spell (starting, 1 turns) Fast (finishing, 2 turns)");
}
