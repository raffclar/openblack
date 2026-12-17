/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LHVMIsleCode.h"

#include <cmath>

namespace openblack::lhvm::isle_code
{

namespace
{

constexpr uint32_t k_IsleStackCopy = 30;
constexpr uint32_t k_IsleLine = 31;

/// The instructions that keep the mode 0 in version 8. All other instructions have a mode that is one more.
[[nodiscard]] bool KeepsMode(Opcode code) noexcept
{
	switch (code)
	{
	case Opcode::End:
	case Opcode::StackCopy:
	case Opcode::Tan:
	case Opcode::Sin:
	case Opcode::Cos:
	case Opcode::ArcTan:
	case Opcode::ArcSin:
	case Opcode::ArcCos:
	case Opcode::ArcTan2:
	case Opcode::Sqrt:
	case Opcode::Abs:
		return true;
	default:
		return false;
	}
}

[[nodiscard]] bool PushesVariable(const VMInstruction& instruction) noexcept
{
	return instruction.code == Opcode::Push && instruction.mode == VMMode::Reference;
}

} // namespace

std::optional<VMInstruction> Decode(const VMInstruction& raw) noexcept
{
	const auto number = static_cast<uint32_t>(raw.code);
	if (number > k_LastOpcode)
	{
		return std::nullopt;
	}
	VMInstruction instruction = raw;
	if (number == k_IsleStackCopy)
	{
		instruction.code = Opcode::StackCopy;
	}
	else if (number == k_IsleLine)
	{
		instruction.code = Opcode::Line;
	}
	if (!KeepsMode(instruction.code))
	{
		const auto mode = static_cast<uint32_t>(raw.mode);
		if (mode == 0)
		{
			return std::nullopt;
		}
		instruction.mode = static_cast<VMMode>(mode - 1);
	}
	if (PushesVariable(instruction))
	{
		// The game converts the number of the variable to an integer as it runs the instruction. The conversion cuts the
		// fraction.
		const auto value = raw.data.floatVal;
		instruction.data = VMValue(std::isfinite(value) ? static_cast<int32_t>(value) : 0);
	}
	return instruction;
}

VMInstruction Encode(const VMInstruction& instruction) noexcept
{
	VMInstruction raw = instruction;
	if (instruction.code == Opcode::StackCopy)
	{
		raw.code = static_cast<Opcode>(k_IsleStackCopy);
	}
	else if (instruction.code == Opcode::Line)
	{
		raw.code = static_cast<Opcode>(k_IsleLine);
	}
	if (!KeepsMode(instruction.code))
	{
		raw.mode = static_cast<VMMode>(static_cast<uint32_t>(instruction.mode) + 1);
	}
	if (PushesVariable(instruction))
	{
		raw.data = VMValue(static_cast<float>(instruction.data.intVal));
	}
	return raw;
}

} // namespace openblack::lhvm::isle_code
