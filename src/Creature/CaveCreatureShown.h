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

#include <map>
#include <span>

#include <LHVMTypes.h>

/// Whether the creature room of the temple shows the player's creature, for a save that does not keep the switch of the
/// scripts. A save of an older build has no switch, but it keeps the scripts. Their place in the story tells if Lethys
/// holds the creature.
///
/// These rules keep no state, so that the game and the tests use them both.
namespace openblack::cave_creature_shown
{

/// What the saved scripts tell about the creature
struct StoryFacts
{
	/// The control script of the second land runs
	bool secondLandRuns {false};
	/// On the second land, Lethys started to take the creature through his vortex
	bool lethysTakesCreature {false};
	/// The control script of the third land runs
	bool thirdLandRuns {false};
	/// How many statues of the creature's prison the player put down
	int32_t statuesDown {0};
};

/// The creature is free when all the statues of its prison are down
inline constexpr int32_t k_PrisonStatues = 3;

/// Whether the room shows the creature at this place in the story. Lethys holds the creature from his vortex on the
/// second land until the last statue goes down on the third land. At each other place, the room shows the creature.
[[nodiscard]] constexpr bool ShownByStory(const StoryFacts& facts) noexcept
{
	const bool taken = facts.secondLandRuns && facts.lethysTakesCreature;
	const bool inPrison = facts.thirdLandRuns && facts.statuesDown < k_PrisonStatues;
	return !taken && !inPrison;
}

/// Reads the facts from the tasks and the global variables of the scripts
[[nodiscard]] StoryFacts FactsOf(const std::map<uint32_t, lhvm::VMTask>& tasks, std::span<const lhvm::VMVar> globals);

} // namespace openblack::cave_creature_shown
