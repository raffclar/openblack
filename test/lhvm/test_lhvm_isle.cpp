/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <array>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <LHVM.h>
#include <LHVMFile.h>
#include <LHVMIsleCode.h>
#include <gtest/gtest.h>

using namespace openblack::lhvm;

// The scripts of Creature Isle (file version 8): the numbers of the instructions, the blocks of the file, the references
// and the new instructions. The programs here are small fakes, not the scripts of the game.

namespace
{

VMInstruction Raw(uint32_t code, uint32_t mode, DataType type, VMValue data)
{
	return {static_cast<Opcode>(code), static_cast<VMMode>(mode), type, data, 0};
}

VMInstruction Make(Opcode code, VMValue data = VMValue(uint32_t {0}), DataType type = DataType::Int,
                   VMMode mode = VMMode::Immediate)
{
	return {code, mode, type, data, 0};
}

} // namespace

TEST(LhvmIsleCode, TheCopyOfTheStackAndTheLineChangePlaces)
{
	const auto copy = isle_code::Decode(Raw(30, 0, DataType::None, VMValue(uint32_t {1})));
	ASSERT_TRUE(copy.has_value());
	EXPECT_EQ(copy->code, Opcode::StackCopy);
	EXPECT_EQ(copy->data.uintVal, 1u);
	const auto line = isle_code::Decode(Raw(31, 1, DataType::None, VMValue(uint32_t {0})));
	ASSERT_TRUE(line.has_value());
	EXPECT_EQ(line->code, Opcode::Line);
}

TEST(LhvmIsleCode, EachModeIsOneLessForTheMachine)
{
	const auto jump = isle_code::Decode(Raw(20, 2, DataType::Int, VMValue(uint32_t {7})));
	ASSERT_TRUE(jump.has_value());
	EXPECT_EQ(jump->mode, VMMode::Forward);
	const auto push = isle_code::Decode(Raw(2, 1, DataType::Int, VMValue(int32_t {5})));
	ASSERT_TRUE(push.has_value());
	EXPECT_EQ(push->mode, VMMode::Immediate);
	EXPECT_EQ(push->data.intVal, 5);
	const auto end = isle_code::Decode(Raw(0, 0, DataType::None, VMValue(uint32_t {0})));
	ASSERT_TRUE(end.has_value());
	EXPECT_EQ(end->code, Opcode::End);
	const auto sine = isle_code::Decode(Raw(37, 0, DataType::None, VMValue(uint32_t {0})));
	ASSERT_TRUE(sine.has_value());
	EXPECT_EQ(sine->code, Opcode::Sin);
}

TEST(LhvmIsleCode, APushOfAVariableGivesItsNumberAsAFloat)
{
	const auto push = isle_code::Decode(Raw(2, 2, DataType::Reference, VMValue(4.0f)));
	ASSERT_TRUE(push.has_value());
	EXPECT_EQ(push->mode, VMMode::Reference);
	EXPECT_EQ(push->data.intVal, 4);
}

TEST(LhvmIsleCode, AnUnknownInstructionOrModeIsRefused)
{
	EXPECT_FALSE(isle_code::Decode(Raw(45, 1, DataType::None, VMValue(uint32_t {0}))).has_value());
	EXPECT_FALSE(isle_code::Decode(Raw(3, 0, DataType::None, VMValue(uint32_t {0}))).has_value());
}

TEST(LhvmIsleCode, EncodeGivesTheInstructionOfVersionEightBack)
{
	const std::vector<VMInstruction> raw {
	    Raw(30, 0, DataType::None, VMValue(uint32_t {1})), Raw(31, 1, DataType::None, VMValue(uint32_t {0})),
	    Raw(2, 2, DataType::Reference, VMValue(12.0f)),    Raw(3, 2, DataType::Float, VMValue(uint32_t {3})),
	    Raw(32, 2, DataType::Reference, VMValue(0u)),      Raw(42, 0, DataType::None, VMValue(0u)),
	    Raw(24, 2, DataType::Int, VMValue(uint32_t {9})),  Raw(0, 0, DataType::None, VMValue(0u)),
	};
	for (const auto& instruction : raw)
	{
		const auto decoded = isle_code::Decode(instruction);
		ASSERT_TRUE(decoded.has_value());
		const auto encoded = isle_code::Encode(*decoded);
		EXPECT_EQ(encoded.code, instruction.code);
		EXPECT_EQ(encoded.mode, instruction.mode);
		EXPECT_EQ(encoded.type, instruction.type);
		EXPECT_EQ(encoded.data.uintVal, instruction.data.uintVal);
	}
}

namespace
{

void PutU32(std::string& bytes, uint32_t value)
{
	bytes.append(reinterpret_cast<const char*>(&value), sizeof(value));
}

void PutText(std::string& bytes, const std::string& text)
{
	bytes.append(text);
	bytes.push_back('\0');
}

void PutFloat(std::string& bytes, float value)
{
	uint32_t bits = 0;
	std::memcpy(&bits, &value, sizeof(bits));
	PutU32(bytes, bits);
}

/// A challenge file of version 8, written byte by byte: one global, two instructions, the table of references with one
/// slot given and two start values
std::string IsleFileBytes()
{
	std::string bytes = "LHVM";
	PutU32(bytes, 8);
	PutU32(bytes, 1); // globals
	PutText(bytes, "Counter");
	PutU32(bytes, 2); // code
	for (const auto& [code, mode, type, data] : {std::array<uint32_t, 4> {2, 2, 7, 0x3F800000u}, {30, 0, 0, 1}})
	{
		PutU32(bytes, code);
		PutU32(bytes, mode);
		PutU32(bytes, type);
		PutU32(bytes, data);
		PutU32(bytes, 12); // line
	}
	PutU32(bytes, 0); // autostart
	PutU32(bytes, 0); // scripts
	PutU32(bytes, 0); // data
	for (uint32_t slot = 0; slot < VMReferences::k_Size; ++slot)
	{
		PutU32(bytes, slot == 0 ? 3 : 0);
		PutU32(bytes, slot == 0 ? 7 : 0);
	}
	PutU32(bytes, 1); // slots given
	PutU32(bytes, 2); // start values
	PutU32(bytes, static_cast<uint32_t>(DataType::Float));
	PutFloat(bytes, 0.0f);
	PutText(bytes, "Null variable");
	PutU32(bytes, static_cast<uint32_t>(DataType::Int));
	PutU32(bytes, 5);
	PutText(bytes, "Counter");
	return bytes;
}

} // namespace

TEST(LhvmIsleFile, AFileOfVersionEightIsRead)
{
	const auto bytes = IsleFileBytes();
	LHVMFile file;
	file.Open(std::vector<uint8_t>(bytes.begin(), bytes.end()));
	ASSERT_TRUE(file.IsLoaded());
	EXPECT_EQ(file.GetVersion(), LHVMVersion::CreatureIsle);
	ASSERT_EQ(file.GetInstructions().size(), 2u);
	EXPECT_EQ(file.GetInstructions()[0].code, Opcode::Push);
	EXPECT_EQ(file.GetInstructions()[0].mode, VMMode::Reference);
	EXPECT_EQ(file.GetInstructions()[0].data.intVal, 1);
	EXPECT_EQ(file.GetInstructions()[1].code, Opcode::StackCopy);
	EXPECT_EQ(file.GetReferences().count, 1u);
	EXPECT_EQ(file.GetReferences().slots[0], (VMReference {.taskId = 3, .variable = 7}));
	ASSERT_EQ(file.GetStartValues().size(), 2u);
	EXPECT_EQ(file.GetStartValues()[1].name, "Counter");
	EXPECT_EQ(file.GetStartValues()[1].type, DataType::Int);
	EXPECT_EQ(file.GetStartValues()[1].value.intVal, 5);
	EXPECT_FALSE(file.HasStatus());
}

TEST(LhvmIsleFile, TheWriterGivesTheSameBytes)
{
	const auto bytes = IsleFileBytes();
	LHVMFile file;
	file.Open(std::vector<uint8_t>(bytes.begin(), bytes.end()));
	ASSERT_TRUE(file.IsLoaded());
	std::ostringstream stream(std::ios::binary);
	file.Write(stream);
	EXPECT_EQ(stream.str(), bytes);
}

TEST(LhvmIsleFile, AFileOfAnotherVersionIsRefused)
{
	auto bytes = IsleFileBytes();
	bytes[4] = 9;
	LHVMFile file;
	file.Open(std::vector<uint8_t>(bytes.begin(), bytes.end()));
	EXPECT_FALSE(file.IsLoaded());
}

namespace
{

/// The machine with its instructions of Creature Isle open to the tests
class TestVm: public LHVM
{
public:
	using LHVM::AddReferenceSlot;
	using LHVM::KeepReference;
	using LHVM::OpcodeAbs;
	using LHVM::OpcodeArcTan;
	using LHVM::OpcodeArcTan2;
	using LHVM::OpcodeCos;
	using LHVM::OpcodeSin;
	using LHVM::OpcodeSqrt;
	using LHVM::OpcodeStackCopy;
	using LHVM::ReleaseReference;
};

class LhvmIsle: public ::testing::Test
{
protected:
	void SetUp() override { _vm.Initialise(&_natives, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr); }

	/// Runs the turns of the scripts
	void Turns(int count)
	{
		for (int turn = 0; turn < count; ++turn)
		{
			_vm.LookIn(ScriptType::All);
		}
	}

	[[nodiscard]] const VMVar& Global(const std::string& name) const
	{
		for (const auto& variable : _vm.GetVariables())
		{
			if (variable.name == name)
			{
				return variable;
			}
		}
		throw std::runtime_error("no variable " + name);
	}

	std::vector<NativeFunction> _natives {NativeFunction(nullptr, 0, 0, "NONE")};
	TestVm _vm;
	VMTask _task;
};

LHVMFile IsleProgram(std::vector<std::string> globals, std::vector<VMInstruction> code, std::vector<VMScript> scripts,
                     std::vector<uint32_t> autostart, std::vector<VMVar> startValues = {})
{
	LHVMFile file(LHVMVersion::CreatureIsle, globals, code, autostart, scripts, {});
	file.SetStartValues(std::move(startValues));
	return file;
}

} // namespace

TEST_F(LhvmIsle, TheStartValuesSetTheGlobalsByName)
{
	auto program = IsleProgram({"a", "b"}, {Make(Opcode::End)}, {}, {},
	                           {VMVar(DataType::Int, VMValue(int32_t {5}), "a"), VMVar(DataType::Float, VMValue(2.5f), "c")});
	ASSERT_EQ(_vm.LoadBinary(program), EXIT_SUCCESS);
	EXPECT_EQ(Global("a").type, DataType::Int);
	EXPECT_EQ(Global("a").value.intVal, 5);
	EXPECT_EQ(Global("b").value.floatVal, 0.0f);
	// A name that the program does not have makes a new global variable
	EXPECT_EQ(Global("c").value.floatVal, 2.5f);
}

TEST_F(LhvmIsle, AnElementOfAGlobalArrayIsWrittenAndRead)
{
	// The globals: the array arr (numbers 1 to 3) and the result (number 4). The offset 1 names arr[1].
	const std::vector<VMInstruction> code {
	    Make(Opcode::Push, VMValue(1.0f), DataType::Float),     // offset
	    Make(Opcode::Push, VMValue(1.0f), DataType::Reference), // arr
	    Make(Opcode::Push, VMValue(7.0f), DataType::Float),     // the value
	    Make(Opcode::RefAndOffsetPop, VMValue(0u), DataType::Float, VMMode::Reference),
	    Make(Opcode::Push, VMValue(1.0f), DataType::Float),     // offset
	    Make(Opcode::Push, VMValue(1.0f), DataType::Reference), // arr
	    Make(Opcode::RefAndOffsetPush, VMValue(0u), DataType::Reference, VMMode::Immediate),
	    Make(Opcode::Pop, VMValue(uint32_t {4}), DataType::Float, VMMode::Reference), // result = arr[1]
	    Make(Opcode::End),
	};
	const std::vector<VMScript> scripts {VMScript("Arrays", "test.txt", ScriptType::Script, 4, {}, 0, 0, 1)};
	ASSERT_EQ(_vm.LoadBinary(IsleProgram({"arr", "arr1", "arr2", "result"}, code, scripts, {1})), EXIT_SUCCESS);
	Turns(2);
	EXPECT_EQ(Global("arr1").value.floatVal, 7.0f);
	EXPECT_EQ(Global("result").value.floatVal, 7.0f);
}

TEST_F(LhvmIsle, AScriptWritesALocalOfItsCallerThroughAReference)
{
	// Caller: x = 2, run Callee with a reference to x, then out = x. Callee: the element 0 of the reference = 9.
	const std::vector<VMInstruction> code {
	    // Caller, at 0. The global is number 1, the local x is number 2.
	    Make(Opcode::Push, VMValue(2.0f), DataType::Float),
	    Make(Opcode::Pop, VMValue(uint32_t {2}), DataType::Float, VMMode::Reference),
	    Make(Opcode::Push, VMValue(2.0f), DataType::Reference),
	    Make(Opcode::RefPush, VMValue(0u), DataType::Reference, VMMode::Immediate),
	    Make(Opcode::Run, VMValue(uint32_t {2}), DataType::Int, VMMode::Sync),
	    Make(Opcode::Push, VMValue(int32_t {2}), DataType::Float, VMMode::Reference),
	    Make(Opcode::Pop, VMValue(uint32_t {1}), DataType::Float, VMMode::Reference),
	    Make(Opcode::End),
	    // Callee, at 8. Its parameter r is number 2.
	    Make(Opcode::Pop, VMValue(uint32_t {2}), DataType::Reference, VMMode::Reference),
	    Make(Opcode::Push, VMValue(0.0f), DataType::Float),
	    Make(Opcode::Push, VMValue(int32_t {2}), DataType::Reference, VMMode::Reference),
	    Make(Opcode::RefAndOffsetPush, VMValue(0u), DataType::Reference, VMMode::Reference),
	    Make(Opcode::Pop, VMValue(0u), DataType::Float, VMMode::Immediate),
	    Make(Opcode::Push, VMValue(9.0f), DataType::Float),
	    Make(Opcode::RefAndOffsetPop, VMValue(0u), DataType::Float, VMMode::Reference),
	    Make(Opcode::End),
	};
	const std::vector<VMScript> scripts {
	    VMScript("Caller", "test.txt", ScriptType::Script, 1, {"x"}, 0, 0, 1),
	    VMScript("Callee", "test.txt", ScriptType::Script, 1, {"r"}, 8, 1, 2),
	};
	ASSERT_EQ(_vm.LoadBinary(IsleProgram({"out"}, code, scripts, {1})), EXIT_SUCCESS);
	Turns(6);
	EXPECT_EQ(Global("out").value.floatVal, 9.0f);
	// The caller made one slot, and the parameter of the callee got a copy of it
	EXPECT_EQ(_vm.GetReferences().count, 2u);
}

TEST_F(LhvmIsle, AReferenceToAGlobalIsItsNumber)
{
	const std::vector<VMInstruction> code {
	    Make(Opcode::Push, VMValue(1.0f), DataType::Float),
	    Make(Opcode::RefPush, VMValue(0u), DataType::Reference, VMMode::Immediate),
	    Make(Opcode::Pop, VMValue(uint32_t {2}), DataType::Reference, VMMode::Reference),
	    Make(Opcode::End),
	};
	const std::vector<VMScript> scripts {VMScript("Refs", "test.txt", ScriptType::Script, 2, {}, 0, 0, 1)};
	ASSERT_EQ(_vm.LoadBinary(IsleProgram({"a", "ref"}, code, scripts, {1})), EXIT_SUCCESS);
	Turns(2);
	EXPECT_EQ(Global("ref").type, DataType::Reference);
	EXPECT_EQ(Global("ref").value.floatVal, 1.0f);
	EXPECT_EQ(_vm.GetReferences().count, 0u);
}

TEST_F(LhvmIsle, TheTableOfReferencesStartsAgainWhenItIsFull)
{
	for (uint32_t i = 1; i <= VMReferences::k_Size; ++i)
	{
		ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = i}), i);
	}
	EXPECT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 1}), 0u);
	EXPECT_EQ(_vm.AddReferenceSlot({.taskId = 2, .variable = 3}), 1u);
	EXPECT_EQ(_vm.GetReferences().slots[0], (VMReference {.taskId = 2, .variable = 3}));
}

TEST_F(LhvmIsle, AReleaseClearsTheSlotAfterTheSlotOfTheHandle)
{
	ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 4}), 1u);
	ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 5}), 2u);
	// The original Creature Isle clears the slot of the next handle
	_vm.ReleaseReference(VMValue(-1.0f));
	EXPECT_EQ(_vm.GetReferences().slots[0], (VMReference {.taskId = 1, .variable = 4}));
	EXPECT_EQ(_vm.GetReferences().slots[1], VMReference {});
}

TEST_F(LhvmIsle, AKeptReferenceGetsACopyOfTheSlot)
{
	ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 4}), 1u);
	const auto kept = _vm.KeepReference(VMValue(-1.0f));
	EXPECT_EQ(kept.floatVal, -2.0f);
	EXPECT_EQ(_vm.GetReferences().slots[1], (VMReference {.taskId = 1, .variable = 4}));
	// A global by its number stays as it is
	EXPECT_EQ(_vm.KeepReference(VMValue(3.0f)).floatVal, 3.0f);
}

TEST_F(LhvmIsle, TheZeroOfAFloatReleasesTheReferenceThatTheVariableHeld)
{
	// The global r holds the handle of the first slot of the table of references. The zero of the float stores a float
	// 0 into r. The store gives back the reference that r held, as each store of a value does.
	const std::vector<VMInstruction> code {
	    Make(Opcode::Cast, VMValue(uint32_t {1}), DataType::Float, VMMode::Zero),
	    Make(Opcode::Cast, VMValue(uint32_t {2}), DataType::Int, VMMode::Zero),
	    Make(Opcode::End),
	};
	const std::vector<VMScript> scripts {VMScript("Zero", "test.txt", ScriptType::Script, 3, {}, 0, 0, 1)};
	ASSERT_EQ(_vm.LoadBinary(IsleProgram(
	              {"r", "i"}, code, scripts, {1},
	              {VMVar(DataType::Reference, VMValue(-1.0f), "r"), VMVar(DataType::Int, VMValue(int32_t {9}), "i")})),
	          EXIT_SUCCESS);
	ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 4}), 1u);
	ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 5}), 2u);
	Turns(2);
	EXPECT_EQ(Global("r").type, DataType::Float);
	EXPECT_EQ(Global("r").value.floatVal, 0.0f);
	// The release clears the slot after the slot of the handle, as the original Creature Isle does
	EXPECT_EQ(_vm.GetReferences().slots[0], (VMReference {.taskId = 1, .variable = 4}));
	EXPECT_EQ(_vm.GetReferences().slots[1], VMReference {});
	// The zero of another type does nothing
	EXPECT_EQ(Global("i").value.intVal, 9);
}

TEST_F(LhvmIsle, TheCopyOfTheStackTakesAValueBelowTheTop)
{
	_vm.Pushi(1);
	_vm.Pushi(2);
	_vm.OpcodeStackCopy(_task, Make(Opcode::StackCopy, VMValue(uint32_t {1})));
	EXPECT_EQ(_vm.Pop().intVal, 1);
	_vm.OpcodeStackCopy(_task, Make(Opcode::StackCopy, VMValue(uint32_t {0})));
	EXPECT_EQ(_vm.Pop().intVal, 2);
	// Too few values: a zero with no type
	_vm.OpcodeStackCopy(_task, Make(Opcode::StackCopy, VMValue(uint32_t {5})));
	DataType type = DataType::Int;
	EXPECT_EQ(_vm.Pop(type).uintVal, 0u);
	EXPECT_EQ(type, DataType::None);
}

TEST_F(LhvmIsle, TheArithmeticWorksInDegrees)
{
	_vm.Pushf(45.0f);
	_vm.Pushf(1.0f);
	_vm.OpcodeArcTan(_task, Make(Opcode::ArcTan));
	EXPECT_NEAR(_vm.Popf(), 45.0f, 1e-3f);
	// The second value over the top value
	_vm.Pushf(1.0f);
	_vm.Pushf(-1.0f);
	_vm.OpcodeArcTan2(_task, Make(Opcode::ArcTan2));
	EXPECT_NEAR(_vm.Popf(), 135.0f, 1e-3f);
	_vm.OpcodeSqrt(_task, Make(Opcode::Sqrt));
	EXPECT_NEAR(_vm.Popf(), std::sqrt(45.0f), 1e-5f);
	_vm.Pushf(-2.5f);
	_vm.OpcodeAbs(_task, Make(Opcode::Abs));
	EXPECT_EQ(_vm.Popf(), 2.5f);
}

TEST_F(LhvmIsle, TheSineIsMultipliedByTheFactorOfDegrees)
{
	// The original Creature Isle multiplies the result of the sine and the cosine by 57.2958
	_vm.Pushf(30.0f);
	_vm.OpcodeSin(_task, Make(Opcode::Sin));
	EXPECT_NEAR(_vm.Popf(), 0.5f * 57.2958f, 1e-3f);
	_vm.Pushf(60.0f);
	_vm.OpcodeCos(_task, Make(Opcode::Cos));
	EXPECT_NEAR(_vm.Popf(), 0.5f * 57.2958f, 1e-3f);
}

TEST_F(LhvmIsle, AProgramOfVersionEightIsSavedWithItsVersion)
{
	const std::vector<VMInstruction> code {Make(Opcode::Jmp, VMValue(uint32_t {0}))};
	const std::vector<VMScript> scripts {VMScript("Waits", "test.txt", ScriptType::Script, 1, {}, 0, 0, 1)};
	ASSERT_EQ(_vm.LoadBinary(IsleProgram({"a"}, code, scripts, {1}, {VMVar(DataType::Int, VMValue(int32_t {3}), "a")})),
	          EXIT_SUCCESS);
	ASSERT_EQ(_vm.AddReferenceSlot({.taskId = 1, .variable = 1}), 1u);
	const auto saved = _vm.SaveState();
	TestVm restored;
	restored.Initialise(&_natives, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
	ASSERT_EQ(restored.RestoreState(saved), EXIT_SUCCESS);
	EXPECT_EQ(restored.GetVersion(), LHVMVersion::CreatureIsle);
	EXPECT_EQ(restored.GetReferences().count, 1u);
	EXPECT_EQ(restored.GetTasks().size(), 1u);
}
