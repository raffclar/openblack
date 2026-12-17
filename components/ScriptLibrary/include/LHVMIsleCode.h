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

#include "LHVMTypes.h"

/// The instructions of the scripts of Creature Isle (file version 8). The machine runs one set of instructions. The
/// reader changes each instruction of version 8 to that set, and the writer changes it back.
///
/// Version 8 differs from version 7 at these places:
/// - The number 30 copies a value of the stack. LINE moves from 30 to 31. The numbers 32 to 44 are new instructions.
/// - Each access mode is one more than in version 7. END, the copy of the stack and the instructions of arithmetic keep
///   the mode 0.
/// - PUSH of a variable gives the number of the variable as a float, not as an integer.
namespace openblack::lhvm::isle_code
{

/// The highest number of an instruction in version 8
inline constexpr uint32_t k_LastOpcode = 44;

/// The instruction that the machine runs for an instruction of version 8. Nothing for an instruction that version 8
/// does not have.
[[nodiscard]] std::optional<VMInstruction> Decode(const VMInstruction& raw) noexcept;

/// The instruction of version 8 for an instruction of the machine. Decode gives the instruction back.
[[nodiscard]] VMInstruction Encode(const VMInstruction& instruction) noexcept;

} // namespace openblack::lhvm::isle_code
