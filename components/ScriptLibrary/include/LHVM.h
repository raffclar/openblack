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
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "LHVMFile.h"

namespace openblack::lhvm
{

/// The source lines of one part of the program: the lines that a task ran, and the lines that have instructions but
/// no task ran. Each list is in order, with no line two times.
struct LineCoverage
{
	std::vector<uint32_t> run;
	std::vector<uint32_t> notRun;
};

/// The source lines of the instructions from first up to but not including last. A line counts as run when a task ran
/// one or more of its instructions. Instructions with line 0 have no source line and do not count.
[[nodiscard]] LineCoverage CoverLines(std::span<const VMInstruction> instructions, const std::vector<bool>& instructionsRun,
                                      uint32_t first, uint32_t last);

/// An argument for a native called from outside the scripts: a value of a type, or a text, which the native reads as it
/// reads a text a script gives it
using NativeArgument = std::variant<std::pair<VMValue, DataType>, std::string>;

class LHVM
{
protected:
	static constexpr const std::array<char, 4> k_Magic = {'L', 'H', 'V', 'M'};

	std::vector<std::string> _variablesNames;
	std::vector<VMInstruction> _instructions;
	std::vector<VMScript> _scripts;
	std::vector<uint32_t> _auto;
	std::vector<char> _data;
	VMStack _mainStack;
	VMTask* _currentTask {nullptr};
	VMStack* _currentStack {nullptr};
	std::vector<VMVar> _variables;
	/// The version of the loaded program: the base game or Creature Isle
	LHVMVersion _version {LHVMVersion::BlackAndWhite};
	/// In Creature Isle, the table of references and the start values of the program
	VMReferences _references;
	std::vector<VMVar> _startValues;
	std::map<uint32_t, VMTask> _tasks;
	uint32_t _ticks {0};
	uint32_t _currentLineNumber {0};
	uint32_t _highestTaskId {0};
	uint32_t _highestScriptId {0};
	uint32_t _executedInstructions {0};
	/// For each instruction, whether a task ran it since the program loaded. Only the inspector reads it; the world state
	/// and the saves do not keep it.
	std::vector<bool> _instructionsRun;

	/// The debugger's breakpoints, by instruction address; the held tasks, each with the instructions it may still run
	/// before it is held again; and the address each continued task starts from, which its breakpoint lets it past once
	std::set<uint32_t> _breakpoints;
	std::map<uint32_t, uint32_t> _heldTasks;
	std::map<uint32_t, uint32_t> _resumeFrom;
	/// The task that stopped itself during its run, which goes when the run ends
	std::optional<uint32_t> _stoppedWhileRunning;
	/// The tasks that a save stopped inside a native function, each with the address of the call. The save keeps the
	/// task at the call with the arguments already taken, so after a load the task calls the native again.
	std::map<uint32_t, uint32_t> _resumesInsideNative;
	/// True while a task calls again the native function that a save stopped. Its empty pops are expected.
	bool _repeatsCutNative {false};
	/// True when the native function that runs now leaves its arguments on the stack on purpose, as a few of the game's
	/// natives do
	bool _nativeLeavesArguments {false};
	/// A copy of the program as a SAV file has it. A save shares the copy with the writer on another thread, so that a
	/// save does not copy the program again. Only the thread of the game uses it. Each change of the program removes
	/// the copy, and the next use makes it again.
	mutable std::shared_ptr<const LHVMFile> _programFile;

	const std::vector<NativeFunction>* _functions {nullptr};
	std::function<void(const uint32_t func)> _nativeCallEnterCallback;
	std::function<void(const uint32_t func)> _nativeCallExitCallback;
	std::function<void(const uint32_t taskNumber)> _stopTaskCallback;
	std::function<void(const ErrorCode code, const std::string v0, const uint32_t v1)> _errorCallback;
	std::function<void(const uint32_t objId)> _addReference;
	std::function<void(const uint32_t objId)> _removeReference;

	std::array<void (LHVM::*)(VMTask& task, const VMInstruction& instruction), static_cast<size_t>(Opcode::_Count)>
	    _opcodesImpl {};
	void Opcode00End(VMTask& task, const VMInstruction& instruction);
	void Opcode01Jz(VMTask& task, const VMInstruction& instruction);
	void Opcode02Push(VMTask& task, const VMInstruction& instruction);
	void Opcode03Pop(VMTask& task, const VMInstruction& instruction);
	void Opcode04Add(VMTask& task, const VMInstruction& instruction);
	void Opcode05Sys(VMTask& task, const VMInstruction& instruction);
	void Opcode06Sub(VMTask& task, const VMInstruction& instruction);
	void Opcode07Neg(VMTask& task, const VMInstruction& instruction);
	void Opcode08Mul(VMTask& task, const VMInstruction& instruction);
	void Opcode09Div(VMTask& task, const VMInstruction& instruction);
	void Opcode10Mod(VMTask& task, const VMInstruction& instruction);
	void Opcode11Not(VMTask& task, const VMInstruction& instruction);
	void Opcode12And(VMTask& task, const VMInstruction& instruction);
	void Opcode13Or(VMTask& task, const VMInstruction& instruction);
	void Opcode14Eq(VMTask& task, const VMInstruction& instruction);
	void Opcode15Neq(VMTask& task, const VMInstruction& instruction);
	void Opcode16Geq(VMTask& task, const VMInstruction& instruction);
	void Opcode17Leq(VMTask& task, const VMInstruction& instruction);
	void Opcode18Gt(VMTask& task, const VMInstruction& instruction);
	void Opcode19Lt(VMTask& task, const VMInstruction& instruction);
	void Opcode20Jmp(VMTask& task, const VMInstruction& instruction);
	void Opcode21Sleep(VMTask& task, const VMInstruction& instruction);
	void Opcode22Except(VMTask& task, const VMInstruction& instruction);
	void Opcode23Cast(VMTask& task, const VMInstruction& instruction);
	void Opcode24Call(VMTask& task, const VMInstruction& instruction);
	void Opcode25EndExcept(VMTask& task, const VMInstruction& instruction);
	void Opcode26RetExcept(VMTask& task, const VMInstruction& instruction);
	void Opcode27IterExcept(VMTask& task, const VMInstruction& instruction);
	void Opcode28BrkExcept(VMTask& task, const VMInstruction& instruction);
	void Opcode29Swap(VMTask& task, const VMInstruction& instruction);
	void Opcode30Line(VMTask& task, const VMInstruction& instruction);
	void OpcodeStackCopy(VMTask& task, const VMInstruction& instruction);
	void OpcodeRefAndOffsetPush(VMTask& task, const VMInstruction& instruction);
	void OpcodeRefAndOffsetPop(VMTask& task, const VMInstruction& instruction);
	void OpcodeRefPush(VMTask& task, const VMInstruction& instruction);
	void OpcodeRefAddPush(VMTask& task, const VMInstruction& instruction);
	void OpcodeTan(VMTask& task, const VMInstruction& instruction);
	void OpcodeSin(VMTask& task, const VMInstruction& instruction);
	void OpcodeCos(VMTask& task, const VMInstruction& instruction);
	void OpcodeArcTan(VMTask& task, const VMInstruction& instruction);
	void OpcodeArcSin(VMTask& task, const VMInstruction& instruction);
	void OpcodeArcCos(VMTask& task, const VMInstruction& instruction);
	void OpcodeArcTan2(VMTask& task, const VMInstruction& instruction);
	void OpcodeSqrt(VMTask& task, const VMInstruction& instruction);
	void OpcodeAbs(VMTask& task, const VMInstruction& instruction);

	/// In Creature Isle, the variable that a reference and an offset name: the task that has it and its number. Nothing
	/// when the reference names a task that has stopped.
	struct VariablePlace
	{
		VMTask* task {nullptr};
		float number {0.0f};
	};
	[[nodiscard]] std::optional<VariablePlace> PlaceOf(VMTask& task, float reference, float offset);
	/// The variable at a place, as the game finds it: a number up to the first local variable of the task is a global
	/// variable
	[[nodiscard]] VMVar& VariableAt(const VariablePlace& place);
	/// A new slot of the table of references, or 0 when the table is full and starts again
	uint32_t AddReferenceSlot(VMReference reference);
	/// In Creature Isle, the value that a variable keeps: the variable gets a slot of its own for a reference of a task
	[[nodiscard]] VMValue KeepReference(VMValue value);
	void ReleaseReference(VMValue value);

	void InvokeNativeCallEnterCallback(uint32_t funcId);
	void InvokeNativeCallExitCallback(uint32_t funcId);
	void InvokeStopTaskCallback(uint32_t taskNumber);
	void SignalError(ErrorCode code);
	void SignalError(ErrorCode code, uint32_t data);
	void SignalError(ErrorCode code, const std::string& data);

	void AddReference(uint32_t objectId);
	void RemoveReference(uint32_t objectId);

	uint32_t StartScript(uint32_t id);
	uint32_t StartScript(const VMScript& script);
	const VMScript* GetScript(const std::string& name);
	bool TaskExists(uint32_t taskId);
	uint32_t GetTicksCount();
	VMVar& GetVar(VMTask& task, uint32_t id);
	void PopToVariable(VMTask& task, uint32_t id);
	void Assign(VMVar& var, VMValue value, DataType type);
	/// The task's exception handlers, innermost first by index
	[[nodiscard]] static uint32_t GetExceptionHandlersCount(const VMTask& task);
	[[nodiscard]] static uint32_t GetCurrentExceptionHandlerIp(const VMTask& task, uint32_t index);

	void CpuLoop(VMTask& task);
	/// Whether the debugger stops the task before its next instruction: held, or reaching a breakpoint
	bool DebuggerStops(VMTask& task);
	/// Held with no instruction left to run, so its turns pass it by
	[[nodiscard]] bool IsParked(uint32_t taskNumber) const;
	bool EraseTaskStoppedWhileRunning();

	static float Fmod(float a, float b);

public:
	LHVM();

	/// The scripts' own clock, which the game's DLL_GETTIME gives: a tenth of a second for each of the machine's ticks,
	/// pushed as a float
	void PushElaspedTime();

	~LHVM();

	/// Set environment
	void Initialise(
	    const std::vector<NativeFunction>* functions, std::function<void(uint32_t func)> nativeCallEnterCallback,
	    std::function<void(uint32_t func)> nativeCallExitCallback, std::function<void(uint32_t taskNumber)> stopTaskCallback,
	    std::function<void(ErrorCode code, [[maybe_unused]] const std::string v0, [[maybe_unused]] uint32_t v1)> errorCallback,
	    std::function<void(uint32_t objId)> addReference, std::function<void(uint32_t objId)> removeReference);

	/// Read CHL file from the filesystem
	int LoadBinary(const std::filesystem::path& filepath);

	int LoadBinary(const std::vector<uint8_t>& buffer);

	int LoadBinary(const LHVMFile& file);

	/// Read SAV file from the filesystem
	int RestoreState(const std::filesystem::path& filepath);
	/// Reads the running state from the bytes of a SAV file
	int RestoreState(const std::vector<uint8_t>& buffer);
	int RestoreState(const LHVMFile& file);
	/// Whether the running state of a SAV file runs the program that is loaded now: the same instructions, scripts,
	/// globals and scripts that start by themselves, the data of the program at the start of its data (a save in a native
	/// call adds the texts of the call after it), and each task at an instruction of that program. A state of another
	/// program could bring code that the loaded program does not have, so the game restores only a state that passes.
	[[nodiscard]] bool RunsLoadedProgram(const LHVMFile& file) const;

	/// Take a newer build of the loaded program that keeps the existing code where it is and adds to it, as recompiling
	/// a script does: the instructions, scripts and data are replaced and new globals added, while running tasks and
	/// variable values carry on. Tasks of a recompiled script finish its old code; new ones run the new code.
	int UpdateProgram(const LHVMFile& file);

	VMValue Pop(DataType& type);
	VMValue Pop();
	float Popf();
	void Push(VMValue value, DataType type);
	void Pushf(float value);
	void Pushv(float value);
	void Pushi(int32_t value);
	void Pusho(uint32_t value);
	void Pushb(bool value);
	/// Tell the machine that the native function that runs now leaves its arguments on the stack, as the game's function
	/// does. Without this call, the machine removes the arguments of a native function that takes none of them.
	void LeaveArguments();

	void Reboot();

	/// Write SAV file to filesystem
	int SaveState(const std::filesystem::path& filepath);
	/// The bytes of a SAV file with the running state
	[[nodiscard]] std::vector<uint8_t> SaveState() const;
	/// The program and its running state, as a SAV file has them
	[[nodiscard]] LHVMFile StateFile() const;

	/// The running state of the scripts, as a SAV file keeps it after the program
	struct RunningState
	{
		VMStack stack;
		std::vector<VMVar> variables;
		std::vector<VMTask> tasks;
		uint32_t ticks {0};
		uint32_t currentLineNumber {0};
		uint32_t highestTaskId {0};
		uint32_t highestScriptId {0};
		uint32_t executedInstructions {0};
		/// In Creature Isle, the table of references
		VMReferences references;
	};
	/// The program as a SAV file has it, with no running state. The VM keeps the copy until the program changes. Call
	/// it only on the thread that runs the VM.
	[[nodiscard]] std::shared_ptr<const LHVMFile> ProgramFile() const;
	/// A copy of the running state of the scripts
	[[nodiscard]] RunningState CopyRunningState() const;
	/// The SAV file of a program and a running state. Any thread can call it.
	[[nodiscard]] static LHVMFile StateFile(const LHVMFile& program, const RunningState& state);

	/// A task that a save stopped inside a native function, and that native
	struct CutNative
	{
		uint32_t task {0};
		uint32_t native {0};
	};
	/// The tasks of the last restored state that a save stopped inside a native function. Each one calls the native
	/// again when it next runs, with the arguments that the native took before the save missing, as the game does.
	/// The pops of these missing arguments give zeros and are not errors.
	[[nodiscard]] std::vector<CutNative> NativesCutBySave() const;

	void LookIn(ScriptType allowedScriptTypesMask);

	uint32_t StartScript(const std::string& name, ScriptType allowedScriptTypesMask);

	/// Starts a script at the instruction at the address, as though the script ran to that point. The script gets the
	/// exception handler that its first instruction sets. Use it only for a developer's start. The result is the number
	/// of the task, or 0 when the script is not found or the address is not in the code of the script.
	uint32_t StartScriptAt(const std::string& name, ScriptType allowedScriptTypesMask, uint32_t address);

	/// The address of the first instruction in the code of the caller that runs the callee. The result is empty when
	/// the caller does not run the callee.
	[[nodiscard]] std::optional<uint32_t> FindRunOfScript(const std::string& caller, const std::string& callee) const;

	void StopAllTasks();

	void StopScripts(std::function<bool(const std::string& name, const std::string& filename)> filter);

	void StopTask(uint32_t taskNumber);

	void StopTasksOfType(ScriptType typesMask);

	[[nodiscard]] std::string GetString(uint32_t offset);
	[[nodiscard]] const std::vector<NativeFunction>* GetFunctions() const { return _functions; };

	[[nodiscard]] const std::vector<VMVar>& GetVariables() const { return _variables; }
	[[nodiscard]] const std::vector<VMInstruction>& GetInstructions() const { return _instructions; }
	[[nodiscard]] const std::vector<VMScript>& GetScripts() const { return _scripts; }
	[[nodiscard]] const std::map<uint32_t, VMTask>& GetTasks() const { return _tasks; }
	/// How many instructions the scripts have run
	[[nodiscard]] uint32_t GetExecutedInstructions() const { return _executedInstructions; }
	/// For each instruction, whether a task ran it since the program loaded (empty before the first run)
	[[nodiscard]] const std::vector<bool>& GetInstructionsRun() const { return _instructionsRun; }
	/// The number of the task running now, 0 between tasks
	[[nodiscard]] uint32_t GetCurrentTaskNumber() const { return _currentTask != nullptr ? _currentTask->id : 0; }
	[[nodiscard]] const std::vector<char>& GetData() const { return _data; }
	[[nodiscard]] LHVMVersion GetVersion() const { return _version; }
	[[nodiscard]] const VMReferences& GetReferences() const { return _references; }

	/// Replaces the instruction at the address. The program that a save keeps then has the new instruction. False when
	/// the address is not in the program.
	bool SetInstruction(uint32_t address, const VMInstruction& instruction);

	/// Changes a global variable's value, keeping its type
	void SetVariable(uint32_t id, VMValue value);
	/// Gives a global variable a value and the type of the value, as the assignment of a script does. The variable takes
	/// a reference to a new object and gives back its reference to the object that it held before.
	void AssignVariable(uint32_t id, VMValue value, DataType type);
	/// Calls a native between the tasks' turns, as a script's call to it is made: its arguments pushed in order, the
	/// native run with its entering and leaving told, and what it pushed taken back, the first pushed first. A text is
	/// put after the scripts' own data for the length of the call and its place pushed, as a script pushes the place of
	/// one of its texts. False when there is no such native or it isn't written, or a task is running.
	bool CallNative(uint32_t id, std::span<const NativeArgument> arguments, std::vector<std::pair<VMValue, DataType>>& results);
	/// Changes one of a task's local variables, by its place among them, keeping its type
	void SetTaskVariable(uint32_t taskNumber, size_t index, VMValue value);

	/// The debugger. A breakpoint holds a task before the instruction at its address runs. A held task sits out the VM's
	/// turns, as if time stood still for it, until it is stepped one instruction at a time or continued.
	void SetBreakpoint(uint32_t address, bool enabled);
	[[nodiscard]] const std::set<uint32_t>& GetBreakpoints() const { return _breakpoints; }
	void HoldTask(uint32_t taskNumber);
	/// Lets a held task run one more instruction at its next turn
	void StepTask(uint32_t taskNumber);
	/// Lets a held task run on, past the breakpoint it waits at
	void ContinueTask(uint32_t taskNumber);
	[[nodiscard]] bool IsTaskHeld(uint32_t taskNumber) const { return _heldTasks.contains(taskNumber); }

	/// The state of the debugger: the breakpoints, the held tasks with the instructions that each can still run, and the
	/// address where each continued task starts again. A world state keeps it, so that each computer holds the same tasks.
	struct DebuggerState
	{
		std::set<uint32_t> breakpoints;
		std::map<uint32_t, uint32_t> heldTasks;
		std::map<uint32_t, uint32_t> resumeFrom;

		bool operator==(const DebuggerState&) const = default;
	};
	[[nodiscard]] DebuggerState GetDebuggerState() const;
	/// Puts back the state of the debugger after a load of the running state. The entries of a task that is not in the
	/// machine go.
	void SetDebuggerState(DebuggerState state);
};

} // namespace openblack::lhvm
