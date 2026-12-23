/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <optional>

#include "Common/Edition.h"

// The rules of an animal that plays a clip for a script. In Creature Isle, a script can tell an animal to play a clip a
// number of times. The info file of Creature Isle has a row for this state in its table of the animal states, and the
// info file of the base game does not. Pure functions, tested on their own.

namespace openblack::animals::script_play
{

/// The number of the state in the game's table of the animal states. Only the info file of Creature Isle has this row.
inline constexpr size_t k_GameState = 53;

/// What the animal does after the clip that plays now
enum class Next : uint8_t
{
	/// It plays the clip again, in the same state
	PlayAgain,
	/// It stands in the script's hands
	InScript,
};

/// One turn of the state: the plays left after it, and what the animal does when the clip ends. Nothing when the
/// animal has no plays left: then the state does nothing.
struct Step
{
	uint32_t playsLeft {0};
	std::optional<Next> then;
};

/// Each turn of the state counts one play. With plays left, the animal plays the clip again. After the last play, it
/// stands in the script's hands. A count that the script made from -1 is so large that it does not end.
[[nodiscard]] constexpr Step StepPlay(uint32_t playsLeft) noexcept
{
	if (playsLeft == 0)
	{
		return {.playsLeft = 0, .then = std::nullopt};
	}
	--playsLeft;
	return {.playsLeft = playsLeft, .then = playsLeft == 0 ? Next::InScript : Next::PlayAgain};
}

/// Whether the clip starts again from its start when the state counts a play. A clip that loops plays on. A clip that
/// does not loop starts again, but not on the turn that the state started.
[[nodiscard]] constexpr bool RestartsClip(bool looping, uint32_t turnsInState) noexcept
{
	return !looping && turnsInState > 0;
}

/// How the script asks whether an animal has played what the script gave it
enum class PlayedRule : uint8_t
{
	/// The base game: the animal is in the script's hands, or on its way into them
	BackInScript,
	/// Creature Isle: the animal does not wait for the end of a clip, and has no plays left in the state that plays
	/// for a script. An animal in any other state has played.
	ClipPlayed,
};

/// What the answer needs to know of the animal
struct PlayedFacts
{
	/// The animal waits for the end of its clip
	bool waitsForClip {false};
	/// The animal is in the state that plays a clip for a script
	bool playsForScript {false};
	uint32_t playsLeft {0};
	/// The state that the animal is to end up in is the state in the script's hands
	bool endsInScript {false};
};

/// Whether the animal has played what the script gave it
[[nodiscard]] constexpr bool HasPlayed(PlayedRule rule, const PlayedFacts& facts) noexcept
{
	switch (rule)
	{
	case PlayedRule::BackInScript:
		return facts.endsInScript;
	case PlayedRule::ClipPlayed:
		if (facts.waitsForClip)
		{
			return false;
		}
		return !facts.playsForScript || facts.playsLeft == 0;
	}
	return facts.endsInScript;
}

/// The rule of each game
[[nodiscard]] constexpr PlayedRule PlayedRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return PlayedRule::BackInScript;
	case edition::Edition::CreatureIsle:
		return PlayedRule::ClipPlayed;
	}
	return PlayedRule::BackInScript;
}

/// Which animals see to their needs and grow up in a turn
enum class NeedsRule : uint8_t
{
	/// Each animal in a state that sees to its needs
	EveryAnimal,
	/// In Creature Isle, an animal that a script controls does not see to its needs and does not grow up
	NotUnderScript,
};

/// Whether the animal sees to its needs and grows up in this turn
[[nodiscard]] constexpr bool SeesToNeeds(NeedsRule rule, bool scriptControlled) noexcept
{
	switch (rule)
	{
	case NeedsRule::EveryAnimal:
		return true;
	case NeedsRule::NotUnderScript:
		return !scriptControlled;
	}
	return true;
}

/// The rule of each game about the needs of an animal under the control of a script
[[nodiscard]] constexpr NeedsRule NeedsRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return NeedsRule::EveryAnimal;
	case edition::Edition::CreatureIsle:
		return NeedsRule::NotUnderScript;
	}
	return NeedsRule::EveryAnimal;
}

} // namespace openblack::animals::script_play
