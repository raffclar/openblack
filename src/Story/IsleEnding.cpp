/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "IsleEnding.h"

#include <algorithm>
#include <ranges>

namespace openblack::isle_ending
{

namespace
{

/// The script of the name
[[nodiscard]] const lhvm::VMScript* ScriptNamed(std::span<const lhvm::VMScript> scripts, std::string_view name)
{
	const auto found = std::ranges::find(scripts, name, &lhvm::VMScript::name);
	return found != scripts.end() ? &*found : nullptr;
}

/// The address of the instruction at the place in the line of the script. Nothing when the script has no such line, or
/// when the line has fewer instructions.
[[nodiscard]] std::optional<uint32_t> AddressOf(std::span<const lhvm::VMInstruction> instructions, const lhvm::VMScript& script,
                                                uint32_t line, uint32_t index)
{
	for (auto address = script.instructionAddress; address < instructions.size(); ++address)
	{
		const auto& instruction = instructions[address];
		if (instruction.line == line)
		{
			const auto place = address + index;
			if (place >= instructions.size() || instructions[place].line != line)
			{
				return std::nullopt;
			}
			return place;
		}
		if (instruction.code == lhvm::Opcode::End)
		{
			break;
		}
	}
	return std::nullopt;
}

/// The address of the run of either ending by the island control
[[nodiscard]] std::optional<uint32_t> RunOfEnding(std::span<const lhvm::VMInstruction> instructions,
                                                  const lhvm::VMScript& control, uint32_t liveId, uint32_t firstId)
{
	for (auto address = control.instructionAddress; address < instructions.size(); ++address)
	{
		const auto& instruction = instructions[address];
		if (instruction.code == lhvm::Opcode::End)
		{
			break;
		}
		if (instruction.code == lhvm::Opcode::Run &&
		    (instruction.data.uintVal == liveId || instruction.data.uintVal == firstId))
		{
			return address;
		}
	}
	return std::nullopt;
}

} // namespace

lhvm::VMInstruction InstructionOf(const Code& code, uint32_t line)
{
	return {code.code, code.mode, code.type, lhvm::VMValue(code.bits), line};
}

Code CodeOf(const lhvm::VMInstruction& instruction)
{
	return {.code = instruction.code, .mode = instruction.mode, .type = instruction.type, .bits = instruction.data.uintVal};
}

std::optional<std::vector<PlannedChange>> Plan(std::span<const lhvm::VMInstruction> instructions,
                                               std::span<const lhvm::VMScript> scripts)
{
	const auto* control = ScriptNamed(scripts, k_ControlScript);
	const auto* live = ScriptNamed(scripts, k_LiveEnding);
	const auto* first = ScriptNamed(scripts, k_FirstEnding);
	if (control == nullptr || live == nullptr || first == nullptr)
	{
		return std::nullopt;
	}
	const auto run = RunOfEnding(instructions, *control, live->scriptId, first->scriptId);
	if (!run.has_value())
	{
		return std::nullopt;
	}
	std::vector<PlannedChange> plan;
	plan.reserve(k_FirstEndingChanges.size() + 1);
	auto runLive = instructions[*run];
	runLive.data = lhvm::VMValue(live->scriptId);
	auto runFirst = instructions[*run];
	runFirst.data = lhvm::VMValue(first->scriptId);
	plan.push_back({.address = *run, .live = runLive, .first = runFirst});

	for (const auto& change : k_FirstEndingChanges)
	{
		const auto* script = ScriptNamed(scripts, change.script);
		if (script == nullptr)
		{
			return std::nullopt;
		}
		const auto address = AddressOf(instructions, *script, change.line, change.index);
		if (!address.has_value())
		{
			return std::nullopt;
		}
		const auto code = CodeOf(instructions[*address]);
		if (code != change.live && code != change.first)
		{
			return std::nullopt;
		}
		plan.push_back({.address = *address,
		                .live = InstructionOf(change.live, change.line),
		                .first = InstructionOf(change.first, change.line)});
	}
	return plan;
}

std::optional<Ending> EndingOf(std::span<const PlannedChange> plan, std::span<const lhvm::VMInstruction> instructions)
{
	const auto all = [&](auto member) {
		return std::ranges::all_of(plan, [&](const PlannedChange& change) {
			return change.address < instructions.size() && CodeOf(instructions[change.address]) == CodeOf(change.*member);
		});
	};
	if (plan.empty())
	{
		return std::nullopt;
	}
	if (all(&PlannedChange::live))
	{
		return Ending::Live;
	}
	if (all(&PlannedChange::first))
	{
		return Ending::First;
	}
	return std::nullopt;
}

} // namespace openblack::isle_ending
