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

#include <array>
#include <span>

#include "Common/Edition.h"

/// The numbers of the help texts in each game. The code gives the numbers of the base game. The scripts and the info
/// file of each game give the numbers of their own text file.
///
/// The text file of Creature Isle has each text of the base game, with the same name, but it adds new texts between
/// them. Thus most texts of the base game have a higher number in Creature Isle. The program of Creature Isle uses
/// the numbers of its own file, so openblack moves the numbers of the code one time for the edition.
namespace openblack::help_numbers
{

/// From the base number `from` until the next move, a text of the base game has its base number plus `by`
struct Move
{
	uint32_t from;
	int32_t by;
};

/// The texts of a range that the base game does not have. From the parameter `fromParameter`, the range of the base
/// game that starts at `baseFirst` continues at `first` plus the parameter.
struct LaterTexts
{
	uint32_t baseFirst;
	uint32_t fromParameter;
	uint32_t first;
};

/// The numbers of the help texts of an edition
struct Numbers
{
	std::span<const Move> moves;
	std::span<const LaterTexts> later;
	/// The rows of the creature table whose help text serves the creatures of every player: the chimp and the ogre
	std::array<uint32_t, 2> oneTextCreatures {12, 13};
	/// The help says what the ground under the hand is made of. In Creature Isle, it says only that it is not interested.
	bool saysGroundMaterial {true};
};

/// The moves of the text file of Creature Isle. Each text of the base game has the same name in the two files, and
/// these moves give the number of the name in the file of Creature Isle.
inline constexpr std::array<Move, 9> k_IsleMoves {{
    {.from = 0, .by = 0},        // HELP_TEXT_NONE
    {.from = 945, .by = 2},      // HELP_TEXT_CREATURE_LESSON_NEARLY_LEARNT_MAGIC_ACTION_01
    {.from = 989, .by = 4},      // HELP_TEXT_CREATURE_CANNOT_LEARN_LESSON_YET_01
    {.from = 2764, .by = 8},     // HELP_TEXT_QUESTION_VILLAGER_INFO_HOUSEWIFE_FEMALE_01
    {.from = 3852, .by = 25},    // HELP_TEXT_NEW_DEVELOPMENT_STAGE_INITIAL_01
    {.from = 6660, .by = -2800}, // HELP_TEXT_TOOLTIP_154
    {.from = 6663, .by = 22},    // HELP_TEXT_FUTURE_ROOM_DIALOG_BOX
    {.from = 6688, .by = -2825}, // HELP_TEXT_TOOLTIP_157
    {.from = 6692, .by = 18},    // HELP_TEXT_DIALOG_ADDITION_02
}};

/// The texts of the creature spells that only Creature Isle has: spells 17 and 18. The base game has 16 texts of each
/// kind. Creature Isle puts the texts of the new spells at the end of its file.
inline constexpr std::array<LaterTexts, 2> k_IsleLaterTexts {{
    {.baseFirst = 1046, .fromParameter = 16, .first = 8795}, // HELP_TEXT_CREATURE_RECEIVED_SPELL_17 is 8811
    {.baseFirst = 1062, .fromParameter = 16, .first = 8797}, // HELP_TEXT_CREATURE_FINISHED_SPELL_17 is 8813
}};

/// The numbers of the edition. The base game moves no number.
[[nodiscard]] constexpr Numbers NumbersOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		// In Creature Isle, the ogre and the rhinoceros have one text for all players, and the chimp has the two texts of
		// the ape
		return {.moves = k_IsleMoves, .later = k_IsleLaterTexts, .oneTextCreatures = {13, 15}, .saysGroundMaterial = false};
	}
	return {};
}

/// The number in the text file of the edition of the text that has this number in the base game
[[nodiscard]] uint32_t FromBase(uint32_t baseNumber, const Numbers& numbers) noexcept;

/// The number in the text file of the edition of the text at a parameter of a range. The range starts at `baseFirst` in
/// the base game. A parameter past the range of the base game takes the later texts of the edition.
[[nodiscard]] uint32_t FromBaseRange(uint32_t baseFirst, uint32_t parameter, const Numbers& numbers) noexcept;

} // namespace openblack::help_numbers
