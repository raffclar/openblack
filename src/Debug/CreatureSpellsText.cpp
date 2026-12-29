/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureSpellsText.h"

#include <cstddef>

#include <array>
#include <string_view>

#include <fmt/format.h>

using namespace openblack;
using creature_spells::Phase;
using creature_spells::Spell;

namespace
{
constexpr std::array<std::string_view, 5> k_PhaseNames {"off", "waiting", "starting", "holding", "finishing"};
constexpr std::array<std::string_view, creature_spells::k_SpellCount> k_SpellNames {
    "Freeze", "Small",  "Big",        "Weak",  "Strong", "Fat",     "Thin",  "Invisible",  "Nice",
    "Nasty",  "Hungry", "Frightened", "Tired", "Ill",    "Thirsty", "Itchy", "Anti-Spell", "Fast"};
} // namespace

std::string debug::creature_spells_text::ActiveSpells(const creature_spells::Spells& spells)
{
	std::string text;
	for (size_t i = 0; i < k_SpellNames.size(); ++i)
	{
		const auto& slot = spells[static_cast<Spell>(i)];
		if (slot.phase != Phase::Off)
		{
			text += fmt::format(" {} ({}, {} turns)", k_SpellNames.at(i), k_PhaseNames.at(static_cast<size_t>(slot.phase)),
			                    slot.turnsLeft);
		}
	}
	return text;
}
