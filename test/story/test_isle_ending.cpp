/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Story/IsleEnding.h"

using namespace openblack;
using namespace openblack::isle_ending;

namespace
{

/// A small program with the island control, the two endings and the helper of the first ending. Each line of the
/// table of changes has 12 instructions, with the instruction of the live ending at its place.
struct FakeProgram
{
	std::vector<lhvm::VMInstruction> instructions;
	std::vector<lhvm::VMScript> scripts;

	static constexpr uint32_t k_ControlId = 1;
	static constexpr uint32_t k_LiveId = 2;
	static constexpr uint32_t k_FirstId = 3;
	static constexpr uint32_t k_HelperId = 4;

	FakeProgram()
	{
		AddScript(std::string(k_ControlScript), k_ControlId);
		Add(InstructionOf(PushFloat(1.0f), 290));
		Add({lhvm::Opcode::Run, lhvm::VMMode::Immediate, lhvm::DataType::None, lhvm::VMValue(k_LiveId), 294});
		End();
		AddScript(std::string(k_LiveEnding), k_LiveId);
		End();
		AddScript(std::string(k_FirstEnding), k_FirstId);
		AddLines(k_FirstEnding);
		AddScript("OutroMoveCreatureFromDojoCave", k_HelperId);
		AddLines("OutroMoveCreatureFromDojoCave");
	}

	void Add(const lhvm::VMInstruction& instruction) { instructions.push_back(instruction); }

	/// The end of a script
	void End() { Add({lhvm::Opcode::End, lhvm::VMMode::Immediate, lhvm::DataType::None, lhvm::VMValue(0U), 0}); }

	void AddScript(const std::string& name, uint32_t id)
	{
		scripts.emplace_back(name, "Outro.txt", lhvm::ScriptType::Script, 0, std::vector<std::string> {},
		                     static_cast<uint32_t>(instructions.size()), 0, id);
	}

	void AddLines(std::string_view script)
	{
		std::vector<uint32_t> lines;
		for (const auto& change : k_FirstEndingChanges)
		{
			if (change.script == script && std::ranges::find(lines, change.line) == lines.end())
			{
				lines.push_back(change.line);
			}
		}
		for (const auto line : lines)
		{
			for (uint32_t index = 0; index < 12; ++index)
			{
				auto code = PushFloat(0.5f);
				for (const auto& change : k_FirstEndingChanges)
				{
					if (change.script == script && change.line == line && change.index == index)
					{
						code = change.live;
					}
				}
				Add(InstructionOf(code, line));
			}
		}
		End();
	}

	void Apply(const std::vector<PlannedChange>& plan, Ending ending)
	{
		for (const auto& change : plan)
		{
			instructions[change.address] = ending == Ending::First ? change.first : change.live;
		}
	}
};

} // namespace

TEST(IsleEnding, TheOriginalProgramPlaysTheLiveEnding)
{
	FakeProgram program;
	const auto plan = Plan(program.instructions, program.scripts);
	ASSERT_TRUE(plan.has_value());
	EXPECT_EQ(plan->size(), k_FirstEndingChanges.size() + 1);
	EXPECT_EQ(EndingOf(*plan, program.instructions), Ending::Live);
}

TEST(IsleEnding, TheFirstEndingRunsTheFirstScriptAndCanGoBack)
{
	FakeProgram program;
	const auto original = program.instructions;
	const auto plan = Plan(program.instructions, program.scripts);
	ASSERT_TRUE(plan.has_value());
	program.Apply(*plan, Ending::First);
	EXPECT_EQ(program.instructions[1].code, lhvm::Opcode::Run);
	EXPECT_EQ(program.instructions[1].data.uintVal, FakeProgram::k_FirstId);
	// A plan of the changed program finds the same places
	const auto again = Plan(program.instructions, program.scripts);
	ASSERT_TRUE(again.has_value());
	EXPECT_EQ(EndingOf(*again, program.instructions), Ending::First);
	program.Apply(*again, Ending::Live);
	EXPECT_EQ(EndingOf(*again, program.instructions), Ending::Live);
	for (size_t address = 0; address < original.size(); ++address)
	{
		EXPECT_EQ(CodeOf(program.instructions[address]), CodeOf(original[address])) << address;
		EXPECT_EQ(program.instructions[address].line, original[address].line) << address;
	}
}

TEST(IsleEnding, TheCaveOfTheFirstEndingIsTheCaveMouth)
{
	FakeProgram program;
	const auto plan = Plan(program.instructions, program.scripts);
	ASSERT_TRUE(plan.has_value());
	program.Apply(*plan, Ending::First);
	std::vector<float> cave;
	for (const auto& instruction : program.instructions)
	{
		if (instruction.line == 101 && instruction.data.floatVal != 0.5f)
		{
			cave.push_back(instruction.data.floatVal);
		}
	}
	EXPECT_EQ(cave, (std::vector<float> {1183.43f, 60.97f, 967.365f}));
}

TEST(IsleEnding, AProgramWithoutBothEndingsHasNoChoice)
{
	FakeProgram program;
	program.scripts.erase(program.scripts.begin() + 1);
	EXPECT_FALSE(Plan(program.instructions, program.scripts).has_value());
}

TEST(IsleEnding, AnUnknownInstructionStopsThePlan)
{
	FakeProgram program;
	for (auto& instruction : program.instructions)
	{
		if (instruction.line == 134 && CodeOf(instruction) == PushInt(20))
		{
			instruction = InstructionOf(PushInt(21), 134);
		}
	}
	EXPECT_FALSE(Plan(program.instructions, program.scripts).has_value());
}

TEST(IsleEnding, AMixOfTheTwoEndingsIsNoEnding)
{
	FakeProgram program;
	const auto plan = Plan(program.instructions, program.scripts);
	ASSERT_TRUE(plan.has_value());
	program.instructions[plan->back().address] = plan->back().first;
	EXPECT_FALSE(EndingOf(*plan, program.instructions).has_value());
}
