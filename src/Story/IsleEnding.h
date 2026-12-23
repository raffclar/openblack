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
#include <bit>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <LHVMTypes.h>

/// In Creature Isle, the choice of the ending. The island control script plays the live ending (Outro2) after the last
/// fight. The scripts also have a first version of the ending (Outro) that no script starts. The debug menu can let the
/// island control play the first version in place of the live one. The first version is not complete, so the choice also
/// changes some of its instructions. All the changes are in the table below.
/// These rules keep no game state: they read the program and tell what to write, so the game and the tests share them.
namespace openblack::isle_ending
{

enum class Ending : uint8_t
{
	/// The ending that the original Creature Isle plays
	Live,
	/// The first version of the ending, completed
	First,
};

/// The script that starts the ending and waits for it
inline constexpr std::string_view k_ControlScript = "IsleControl";
inline constexpr std::string_view k_LiveEnding = "Outro2";
inline constexpr std::string_view k_FirstEnding = "Outro";

/// An instruction as the tables give it. The source line of the instruction is not part of it.
struct Code
{
	lhvm::Opcode code {lhvm::Opcode::Line};
	lhvm::VMMode mode {lhvm::VMMode::Immediate};
	lhvm::DataType type {lhvm::DataType::None};
	/// The bits of the value of the instruction
	uint32_t bits {0};

	[[nodiscard]] constexpr bool operator==(const Code&) const = default;
};

/// An instruction that does nothing
inline constexpr Code k_NoOperation {};

/// A push of a number
[[nodiscard]] constexpr Code PushFloat(float value)
{
	return {.code = lhvm::Opcode::Push, .type = lhvm::DataType::Float, .bits = std::bit_cast<uint32_t>(value)};
}

/// A push of an integer
[[nodiscard]] constexpr Code PushInt(int32_t value)
{
	return {.code = lhvm::Opcode::Push, .type = lhvm::DataType::Int, .bits = std::bit_cast<uint32_t>(value)};
}

/// A push of the value of a global variable, by its number
[[nodiscard]] constexpr Code PushGlobal(int32_t number)
{
	return {.code = lhvm::Opcode::Push,
	        .mode = lhvm::VMMode::Reference,
	        .type = lhvm::DataType::Reference,
	        .bits = std::bit_cast<uint32_t>(number)};
}

/// A call of a native function, by its number
[[nodiscard]] constexpr Code CallNative(uint32_t number)
{
	return {.code = lhvm::Opcode::Sys, .bits = number};
}

/// One change of an instruction of the first ending
struct InstructionChange
{
	std::string_view script;
	/// The source line of the instruction
	uint32_t line {0};
	/// The place of the instruction among the instructions of its line, from 0
	uint32_t index {0};
	/// The instruction of the original program, and the instruction of the completed first ending
	Code live;
	Code first;
};

/// The cave mouth of the Dojo. The Dojo script of the live game makes this point and names it the Dojo cave entrance.
inline constexpr std::array k_CaveMouth {1183.43f, 60.97f, 967.365f};

/// The number of the global variable that holds the Dojo centre, and the number of the native function GET_POSITION
inline constexpr int32_t k_DojoCentreGlobal = 58;
inline constexpr uint32_t k_GetPosition = 20;

/// The changes that complete the first ending:
/// - The cave of the Dojo goes from a point near the corner of the map, (130, 61, 100), to the cave mouth. The scripts
///   of the Dojo use the far point to give the directions round the Dojo. The direction from the cave mouth to the
///   centre is almost the same, so the places round the Dojo move less than 2 degrees. Now the creatures and the camera
///   look at the cave.
/// - A creature that comes out of the cave starts at the cave mouth. The original subtracts the far point from the
///   centre, and that gives a point in the cave only for the far point.
/// - The size of the player's creature is its size (property 8, SCALE). The original reads its actual height (property
///   20), which is not a size. The start values of the program then make Eve 0.8 and the young creature 0.3 of that
///   size (the globals EveMultiplier and TykeMultiplier).
inline constexpr std::array k_FirstEndingChanges {
    InstructionChange {
        .script = k_FirstEnding, .line = 101, .index = 6, .live = PushFloat(130.0f), .first = PushFloat(k_CaveMouth[0])},
    InstructionChange {
        .script = k_FirstEnding, .line = 101, .index = 8, .live = PushFloat(61.0f), .first = PushFloat(k_CaveMouth[1])},
    InstructionChange {
        .script = k_FirstEnding, .line = 101, .index = 10, .live = PushFloat(100.0f), .first = PushFloat(k_CaveMouth[2])},
    InstructionChange {.script = k_FirstEnding, .line = 134, .index = 4, .live = PushInt(20), .first = PushInt(8)},
    InstructionChange {.script = "OutroMoveCreatureFromDojoCave",
                       .line = 704,
                       .index = 6,
                       .live = PushGlobal(k_DojoCentreGlobal),
                       .first = k_NoOperation},
    InstructionChange {.script = "OutroMoveCreatureFromDojoCave",
                       .line = 704,
                       .index = 7,
                       .live = CallNative(k_GetPosition),
                       .first = k_NoOperation},
    InstructionChange {.script = "OutroMoveCreatureFromDojoCave",
                       .line = 704,
                       .index = 10,
                       .live = {.code = lhvm::Opcode::Sub, .type = lhvm::DataType::Vector},
                       .first = k_NoOperation},
};

/// A change at its address in the program
struct PlannedChange
{
	uint32_t address {0};
	lhvm::VMInstruction live;
	lhvm::VMInstruction first;
};

/// The instruction of a code, with the source line of the instruction that it replaces
[[nodiscard]] lhvm::VMInstruction InstructionOf(const Code& code, uint32_t line);
/// The code of an instruction
[[nodiscard]] Code CodeOf(const lhvm::VMInstruction& instruction);

/// The changes that the choice of an ending writes, at their addresses: the run of the ending by the island control
/// first, then the changes of the table. Nothing when the program does not have both endings, or when an instruction is
/// not the instruction of either ending.
[[nodiscard]] std::optional<std::vector<PlannedChange>> Plan(std::span<const lhvm::VMInstruction> instructions,
                                                             std::span<const lhvm::VMScript> scripts);

/// The ending that the instructions play, when all the changes are of one ending
[[nodiscard]] std::optional<Ending> EndingOf(std::span<const PlannedChange> plan,
                                             std::span<const lhvm::VMInstruction> instructions);

} // namespace openblack::isle_ending
