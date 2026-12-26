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

/// The rules of THING_PLAY_ANIM, a script function that only Creature Isle has. The script gives a thing, an animation and
/// a number of plays. A villager plays the animation in its script state for animations. A creature plays the movement
/// of its body. The function gives no result.
namespace openblack::script::isle_play_anim
{

/// The plays that a creature gets when the script asks for too many or for fewer than none
inline constexpr uint32_t k_CreatureDefaultPlays = 30;
/// A creature gets k_CreatureDefaultPlays when the script asks for this number of plays or more
inline constexpr uint32_t k_CreaturePlaysLimit = 31;
/// The integer that the game gets from a number that is not a number or that is out of the range of an integer
inline constexpr uint32_t k_IntegerIndefinite = 0x80000000U;

/// The plays of a villager or of a member of a group: the number of the script, cut to an integer towards zero. The game
/// keeps it with no sign, so -1 gives the largest count, and the plays do not end.
[[nodiscard]] constexpr uint32_t PlaysOf(float value) noexcept
{
	constexpr float k_Lowest = -2147483648.0f;
	constexpr float k_Highest = 2147483648.0f;
	// A comparison with a value that is not a number is false, so that value also gives the indefinite integer. The
	// form of De Morgan would let that value through.
	if (!(value >= k_Lowest && value < k_Highest)) // NOLINT(readability-simplify-boolean-expr): keep the test of NaN
	{
		return k_IntegerIndefinite;
	}
	return static_cast<uint32_t>(static_cast<int32_t>(value));
}

/// The plays of a creature that the script names itself. A number below 0, a number from k_CreaturePlaysLimit up, and a
/// value that is not a number give k_CreatureDefaultPlays.
[[nodiscard]] constexpr uint32_t CreaturePlaysOf(float value) noexcept
{
	constexpr auto k_Limit = static_cast<float>(k_CreaturePlaysLimit);
	// A value that is not a number fails both comparisons and gets the default plays
	if (!(value >= 0.0f && value < k_Limit)) // NOLINT(readability-simplify-boolean-expr): keep the test of NaN
	{
		return k_CreatureDefaultPlays;
	}
	return static_cast<uint32_t>(value);
}

/// The plays of a creature in a group. The game compares the integer of the plays with no sign, so a negative number
/// also gives k_CreatureDefaultPlays.
[[nodiscard]] constexpr uint32_t GroupCreaturePlaysOf(uint32_t plays) noexcept
{
	return plays >= k_CreaturePlaysLimit ? k_CreatureDefaultPlays : plays;
}

/// Whether the script gets the message "Object not living for set state" for a thing that is not a creature. The thing
/// must be a living thing that does not drown. A living thing that is held or in flight takes no state, but it gives
/// no message.
[[nodiscard]] constexpr bool GivesNotLivingMessage(bool living, bool drowning) noexcept
{
	return !living || drowning;
}

} // namespace openblack::script::isle_play_anim
