/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LHVM.h"

#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <variant>

#include "LHVMFile.h"

namespace openblack::lhvm
{
// Adapted from https://stackoverflow.com/a/13059195/10604387
//          and https://stackoverflow.com/a/46069245/10604387
struct membuf: std::streambuf
{
	membuf(char const* base, size_t size)
	{
		char* p(const_cast<char*>(base));
		this->setg(p, p, p + size);
	}
	std::streampos seekoff(off_type off, std::ios_base::seekdir way, [[maybe_unused]] std::ios_base::openmode which) override
	{
		const off_type size = egptr() - eback();
		off_type target = off;
		if (way == std::ios_base::cur)
		{
			target += gptr() - eback();
		}
		else if (way == std::ios_base::end)
		{
			target += size;
		}
		// A position outside the buffer fails and does not move the read position. The stream then stops, and the
		// next read gets no bytes. Without this check, a read after a seek past the end reads outside the buffer.
		if (target < 0 || target > size)
		{
			return {static_cast<off_type>(-1)};
		}
		setg(eback(), eback() + target, egptr());
		return target;
	}

	std::streampos seekpos([[maybe_unused]] pos_type pos, [[maybe_unused]] std::ios_base::openmode which) override
	{
		return seekoff(pos - static_cast<off_type>(0), std::ios_base::beg, which);
	}
};
struct imemstream: virtual membuf, std::istream
{
	imemstream(char const* base, size_t size)
	    : membuf(base, size)
	    , std::istream(dynamic_cast<std::streambuf*>(this))
	{
	}
};

namespace
{

/// The game's conversion of a float to an integer: it truncates to 64 bits, and out of range and NaN give the lowest value
[[nodiscard]] int64_t Ftol(float value)
{
	constexpr auto k_Limit = 9.2233720368547758e18f; // 2^63
	if (!std::isfinite(value) || std::fabs(value) >= k_Limit)
	{
		return std::numeric_limits<int64_t>::min();
	}
	return static_cast<int64_t>(value);
}

/// The game's check of a divisor: its compare finds zero, and also NaN, which it cannot order
[[nodiscard]] bool IsZeroForTheGame(float value)
{
	return value == 0.0f || std::isnan(value);
}

/// The game's compare of two floats for equality. When the FPU cannot put the two values in order, it sets the "equal"
/// flag. Thus NaN is equal to all values. These flags also make "greater or equal" and "greater" true for NaN, but they
/// make "less or equal" and "less" false.
[[nodiscard]] bool FloatEqualForTheGame(float a, float b)
{
	return a == b || std::isnan(a) || std::isnan(b);
}

} // namespace

LHVM::LHVM()
{
	_currentStack = &_mainStack;

	_opcodesImpl[0] = &LHVM::Opcode00End;
	_opcodesImpl[1] = &LHVM::Opcode01Jz;
	_opcodesImpl[2] = &LHVM::Opcode02Push;
	_opcodesImpl[3] = &LHVM::Opcode03Pop;
	_opcodesImpl[4] = &LHVM::Opcode04Add;
	_opcodesImpl[5] = &LHVM::Opcode05Sys;
	_opcodesImpl[6] = &LHVM::Opcode06Sub;
	_opcodesImpl[7] = &LHVM::Opcode07Neg;
	_opcodesImpl[8] = &LHVM::Opcode08Mul;
	_opcodesImpl[9] = &LHVM::Opcode09Div;

	_opcodesImpl[10] = &LHVM::Opcode10Mod;
	_opcodesImpl[11] = &LHVM::Opcode11Not;
	_opcodesImpl[12] = &LHVM::Opcode12And;
	_opcodesImpl[13] = &LHVM::Opcode13Or;
	_opcodesImpl[14] = &LHVM::Opcode14Eq;
	_opcodesImpl[15] = &LHVM::Opcode15Neq;
	_opcodesImpl[16] = &LHVM::Opcode16Geq;
	_opcodesImpl[17] = &LHVM::Opcode17Leq;
	_opcodesImpl[18] = &LHVM::Opcode18Gt;
	_opcodesImpl[19] = &LHVM::Opcode19Lt;
	_opcodesImpl[20] = &LHVM::Opcode20Jmp;
	_opcodesImpl[21] = &LHVM::Opcode21Sleep;
	_opcodesImpl[22] = &LHVM::Opcode22Except;
	_opcodesImpl[23] = &LHVM::Opcode23Cast;
	_opcodesImpl[24] = &LHVM::Opcode24Call;
	_opcodesImpl[25] = &LHVM::Opcode25EndExcept;
	_opcodesImpl[26] = &LHVM::Opcode26RetExcept;
	_opcodesImpl[27] = &LHVM::Opcode27IterExcept;
	_opcodesImpl[28] = &LHVM::Opcode28BrkExcept;
	_opcodesImpl[29] = &LHVM::Opcode29Swap;
	_opcodesImpl[30] = &LHVM::Opcode30Line;

	// The instructions of Creature Isle
	_opcodesImpl[static_cast<size_t>(Opcode::StackCopy)] = &LHVM::OpcodeStackCopy;
	_opcodesImpl[static_cast<size_t>(Opcode::RefAndOffsetPush)] = &LHVM::OpcodeRefAndOffsetPush;
	_opcodesImpl[static_cast<size_t>(Opcode::RefAndOffsetPop)] = &LHVM::OpcodeRefAndOffsetPop;
	_opcodesImpl[static_cast<size_t>(Opcode::RefPush)] = &LHVM::OpcodeRefPush;
	_opcodesImpl[static_cast<size_t>(Opcode::RefAddPush)] = &LHVM::OpcodeRefAddPush;
	_opcodesImpl[static_cast<size_t>(Opcode::Tan)] = &LHVM::OpcodeTan;
	_opcodesImpl[static_cast<size_t>(Opcode::Sin)] = &LHVM::OpcodeSin;
	_opcodesImpl[static_cast<size_t>(Opcode::Cos)] = &LHVM::OpcodeCos;
	_opcodesImpl[static_cast<size_t>(Opcode::ArcTan)] = &LHVM::OpcodeArcTan;
	_opcodesImpl[static_cast<size_t>(Opcode::ArcSin)] = &LHVM::OpcodeArcSin;
	_opcodesImpl[static_cast<size_t>(Opcode::ArcCos)] = &LHVM::OpcodeArcCos;
	_opcodesImpl[static_cast<size_t>(Opcode::ArcTan2)] = &LHVM::OpcodeArcTan2;
	_opcodesImpl[static_cast<size_t>(Opcode::Sqrt)] = &LHVM::OpcodeSqrt;
	_opcodesImpl[static_cast<size_t>(Opcode::Abs)] = &LHVM::OpcodeAbs;
}

LHVM::~LHVM() = default;

void LHVM::Initialise(const std::vector<NativeFunction>* functions, std::function<void(uint32_t func)> nativeCallEnterCallback,
                      std::function<void(uint32_t func)> nativeCallExitCallback,
                      std::function<void(uint32_t taskNumber)> stopTaskCallback,
                      std::function<void(ErrorCode code, const std::string v0, uint32_t v1)> errorCallback,
                      std::function<void(uint32_t objId)> addReference, std::function<void(uint32_t objId)> removeReference)
{
	_functions = functions;
	_nativeCallEnterCallback = nativeCallEnterCallback;
	_nativeCallExitCallback = nativeCallExitCallback;
	_stopTaskCallback = stopTaskCallback;
	_errorCallback = errorCallback;
	_addReference = addReference;
	_removeReference = removeReference;
	Reboot();
}

int LHVM::LoadBinary(const std::filesystem::path& filepath)
{
	LHVMFile file;
	file.Open(filepath);
	return LoadBinary(file);
}

int LHVM::LoadBinary(const std::vector<uint8_t>& buffer)
{
	LHVMFile file;
	file.Open(buffer);
	return LoadBinary(file);
}

int LHVM::LoadBinary(const LHVMFile& file)
{
	if (!file.IsLoaded() || file.HasStatus())
	{
		return EXIT_FAILURE;
	}

	StopAllTasks();

	_programFile.reset();
	_instructions = file.GetInstructions();
	_instructionsRun.clear();
	_scripts = file.GetScripts();
	_data = file.GetData();
	_mainStack.count = 0;
	_mainStack.pushCount = 0;
	_mainStack.popCount = 0;
	_currentStack = &_mainStack;

	_variablesNames = file.GetVariablesNames();
	_variables.clear();
	_variables.reserve(_variablesNames.size() + 1);
	_variables.emplace_back(DataType::Float, VMValue(0.0f), "Null variable");
	for (auto& name : _variablesNames)
	{
		_variables.emplace_back(DataType::Float, VMValue(0.0f), name);
	}
	_version = file.GetVersion();
	if (_version == LHVMVersion::CreatureIsle)
	{
		_references = file.GetReferences();
		_startValues = file.GetStartValues();
		// In Creature Isle, the file gives the start value of each global variable by its name. A name that the program
		// does not have makes a new global variable.
		for (const auto& start : _startValues)
		{
			const auto found =
			    std::ranges::find_if(_variables, [&start](const VMVar& variable) { return variable.name == start.name; });
			if (found != _variables.end())
			{
				found->type = start.type;
				found->value = start.value;
			}
			else
			{
				_variables.push_back(start);
			}
		}
	}
	else
	{
		_references = {};
		_startValues.clear();
	}

	_tasks.clear();
	_stoppedWhileRunning.reset();
	_resumesInsideNative.clear();
	_heldTasks.clear();
	_resumeFrom.clear();
	_breakpoints.clear();
	_ticks = 0;
	_currentLineNumber = 0;
	_highestTaskId = 0;
	_highestScriptId = _scripts.size();
	_executedInstructions = 0;

	_auto = file.GetAutostart();
	// The game starts each one by its place in the list of scripts, of any type
	for (const auto scriptId : _auto)
	{
		StartScript(scriptId);
	}
	// The copy for saves is made now, while the game loads, and not at the first save
	[[maybe_unused]] const auto program = ProgramFile();

	return EXIT_SUCCESS;
}

int LHVM::UpdateProgram(const LHVMFile& file)
{
	if (!file.IsLoaded() || file.GetInstructions().size() < _instructions.size() ||
	    file.GetVariablesNames().size() < _variablesNames.size() || file.GetScripts().size() < _scripts.size())
	{
		return EXIT_FAILURE;
	}
	_programFile.reset();
	_instructions = file.GetInstructions();
	_scripts = file.GetScripts();
	_data = file.GetData();
	const auto& names = file.GetVariablesNames();
	for (auto i = _variablesNames.size(); i < names.size(); ++i)
	{
		_variables.emplace_back(DataType::Float, VMValue(0.0f), names[i]);
	}
	_variablesNames = names;
	_highestScriptId = static_cast<uint32_t>(_scripts.size());
	// The copy for saves is made now, while the game loads, and not at the first save
	[[maybe_unused]] const auto program = ProgramFile();
	return EXIT_SUCCESS;
}

int LHVM::RestoreState(const std::filesystem::path& filepath)
{
	auto file = LHVMFile();
	file.Open(filepath);
	return RestoreState(file);
}

int LHVM::RestoreState(const std::vector<uint8_t>& buffer)
{
	auto file = LHVMFile();
	file.Open(buffer);
	return RestoreState(file);
}

int LHVM::RestoreState(const LHVMFile& file)
{
	if (!file.IsLoaded() || !file.HasStatus())
	{
		return EXIT_FAILURE;
	}

	StopAllTasks();

	_programFile.reset();
	_instructions = file.GetInstructions();
	_scripts = file.GetScripts();
	_data = file.GetData();
	_mainStack = file.GetStack();
	_currentStack = &_mainStack;
	_variablesNames = file.GetVariablesNames();
	_variables = file.GetVariablesValues();
	_version = file.GetVersion();
	_references = file.GetReferences();
	_startValues = file.GetStartValues();

	_auto = file.GetAutostart();

	_tasks.clear();
	_stoppedWhileRunning.reset();
	_heldTasks.clear();
	_resumeFrom.clear();
	_breakpoints.clear();
	_resumesInsideNative.clear();
	for (const auto& task : file.GetTasks())
	{
		_tasks.emplace(task.id, task);
		// A save from inside a native function keeps the task at the call, with fewer values on its stack than the
		// native takes. Between two instructions, a task never stops at a call that does not have its arguments.
		if (task.instructionAddress < _instructions.size())
		{
			const auto& instruction = _instructions.at(task.instructionAddress);
			const auto id = instruction.data.intVal;
			if (instruction.code == Opcode::Sys && _functions != nullptr && id > 0 && id < _functions->size() &&
			    static_cast<int64_t>(_functions->at(id).stackIn) > static_cast<int64_t>(task.stack.count))
			{
				_resumesInsideNative.emplace(task.id, task.instructionAddress);
			}
		}
	}

	_ticks = file.GetTicks();
	_currentLineNumber = file.GetCurrentLineNumber();
	_highestTaskId = file.GetHighestTaskId();
	_highestScriptId = file.GetHighestScriptId();
	_executedInstructions = file.GetExecutedInstructions();
	// The copy for saves is made now, while the game loads, and not at the first save
	[[maybe_unused]] const auto program = ProgramFile();

	return EXIT_SUCCESS;
}

bool LHVM::RunsLoadedProgram(const LHVMFile& file) const
{
	const auto sameInstruction = [](const VMInstruction& a, const VMInstruction& b) {
		return a.code == b.code && a.mode == b.mode && a.type == b.type && a.data.uintVal == b.data.uintVal && a.line == b.line;
	};
	const auto sameScript = [](const VMScript& a, const VMScript& b) {
		return a.name == b.name && a.filename == b.filename && a.type == b.type && a.variables == b.variables &&
		       a.variablesOffset == b.variablesOffset && a.instructionAddress == b.instructionAddress &&
		       a.parameterCount == b.parameterCount && a.scriptId == b.scriptId;
	};
	if (!file.IsLoaded() || !std::ranges::equal(file.GetInstructions(), _instructions, sameInstruction) ||
	    !std::ranges::equal(file.GetScripts(), _scripts, sameScript) || file.GetData().size() < _data.size() ||
	    !std::equal(_data.begin(), _data.end(), file.GetData().begin()) || file.GetAutostart() != _auto ||
	    file.GetVariablesNames() != _variablesNames)
	{
		return false;
	}
	// Each task and each exception handler of a task goes on at an instruction of the program
	const auto inProgram = [this](uint32_t address) { return address < _instructions.size(); };
	return std::ranges::all_of(file.GetTasks(), [&inProgram](const VMTask& task) {
		return inProgram(task.instructionAddress) && std::ranges::all_of(task.exceptionHandlerIps, inProgram);
	});
}

VMValue LHVM::Pop(DataType& type)
{
	_currentStack->popCount++;
	if (_currentStack->count > 0)
	{
		_currentStack->count--;
		type = _currentStack->types.at(_currentStack->count);
		return _currentStack->values.at(_currentStack->count);
	}
	type = DataType::None;
	// The game gives a zero and reports nothing. A native that a save stopped takes its arguments again after the load,
	// and these pops are expected.
	if (!_repeatsCutNative)
	{
		SignalError(ErrorCode::ErrStackEmpty);
	}
	return VMValue(0u);
}

VMValue LHVM::Pop()
{
	DataType tmp;
	return Pop(tmp);
}

float LHVM::Popf()
{
	DataType tmp;
	return Pop(tmp).floatVal;
}

void LHVM::Push(VMValue value, DataType type)
{
	_currentStack->pushCount++;
	if (_currentStack->count < VMStack::k_Capacity)
	{
		_currentStack->values.at(_currentStack->count) = value;
		_currentStack->types.at(_currentStack->count) = type;
		_currentStack->count++;
	}
	else
	{
		SignalError(ErrorCode::ErrStackFull);
	}
}

void LHVM::Pushf(float value)
{
	Push(VMValue(value), DataType::Float);
}

void LHVM::Pushv(float value)
{
	Push(VMValue(value), DataType::Vector);
}

void LHVM::Pushi(int32_t value)
{
	Push(VMValue(value), DataType::Int);
}

void LHVM::Pusho(uint32_t value)
{
	Push(VMValue(value), DataType::Object);
}

void LHVM::Pushb(bool value)
{
	Push(VMValue(value ? 1 : 0), DataType::Boolean);
}

void LHVM::LeaveArguments()
{
	_nativeLeavesArguments = true;
}

void LHVM::Reboot()
{
	StopAllTasks();
	_variables.clear();
	_programFile.reset();
	_variablesNames.clear();
	_scripts.clear();
	_auto.clear();
	_instructions.clear();
	_instructionsRun.clear();
	_data.clear();
	_breakpoints.clear();
	_version = LHVMVersion::BlackAndWhite;
	_references = {};
	_startValues.clear();

	_ticks = 0;
	_highestTaskId = 0;
	_highestScriptId = 0;
	_currentLineNumber = 0;
	_executedInstructions = 0;

	_mainStack.popCount += _mainStack.count;
	_mainStack.count = 0;

	_currentTask = nullptr;
	_currentStack = &_mainStack;
}

LHVMFile LHVM::StateFile() const
{
	return StateFile(*ProgramFile(), CopyRunningState());
}

std::shared_ptr<const LHVMFile> LHVM::ProgramFile() const
{
	if (!_programFile)
	{
		auto program = std::make_shared<LHVMFile>(_version, _variablesNames, _instructions, _auto, _scripts, _data);
		program->SetStartValues(_startValues);
		_programFile = std::move(program);
	}
	return _programFile;
}

LHVM::RunningState LHVM::CopyRunningState() const
{
	RunningState state {.stack = _mainStack,
	                    .variables = _variables,
	                    .tasks = {},
	                    .ticks = _ticks,
	                    .currentLineNumber = _currentLineNumber,
	                    .highestTaskId = _highestTaskId,
	                    .highestScriptId = _highestScriptId,
	                    .executedInstructions = _executedInstructions,
	                    .references = _references};
	state.tasks.reserve(_tasks.size());
	for (const auto& [id, task] : _tasks)
	{
		state.tasks.emplace_back(task);
	}
	return state;
}

LHVMFile LHVM::StateFile(const LHVMFile& program, const RunningState& state)
{
	LHVMFile file {program.GetVersion(),
	               program.GetVariablesNames(),
	               program.GetInstructions(),
	               program.GetAutostart(),
	               program.GetScripts(),
	               program.GetData(),
	               state.stack,
	               state.variables,
	               state.tasks,
	               state.ticks,
	               state.currentLineNumber,
	               state.highestTaskId,
	               state.highestScriptId,
	               state.executedInstructions};
	file.SetStartValues(program.GetStartValues());
	file.SetReferences(state.references);
	return file;
}

int LHVM::SaveState(const std::filesystem::path& filepath)
{
	std::ignore = StateFile().Write(filepath);
	return EXIT_SUCCESS;
}

std::vector<uint8_t> LHVM::SaveState() const
{
	std::ostringstream stream(std::ios::binary);
	StateFile().Write(stream);
	const auto text = stream.str();
	return {text.begin(), text.end()};
}

void LHVM::LookIn(const ScriptType allowedScriptTypesMask)
{
	// First, the exception handlers of each task
	for (auto iter = _tasks.begin(); iter != _tasks.end(); ++iter)
	{
		auto& [id, task] = *iter;
		if (!(task.type & allowedScriptTypesMask) || IsParked(id))
		{
			continue;
		}
		_currentStack = &task.stack;
		if (!task.inExceptionHandler && task.waitingTaskId == 0)
		{
			task.currentExceptionHandlerIndex = 0;
			// The conditions that end the task's loops (until) and the handlers of its blocks
			if (GetExceptionHandlersCount(task) > 0)
			{
				task.pevInstructionAddress = task.instructionAddress;
				task.instructionAddress = GetCurrentExceptionHandlerIp(task, task.currentExceptionHandlerIndex);
				task.inExceptionHandler = true;
			}
		}
		if (task.inExceptionHandler)
		{
			CpuLoop(task);
			// The game cannot find the next task after a task that stopped itself. The tasks after it do not get this step.
			if (EraseTaskStoppedWhileRunning())
			{
				break;
			}
		}
	}

	// Then, the normal code of each task
	for (auto iter = _tasks.begin(); iter != _tasks.end(); ++iter)
	{
		auto& [id, task] = *iter;
		if ((task.type & allowedScriptTypesMask) && !IsParked(id) && !task.inExceptionHandler)
		{
			_currentStack = &task.stack;
			CpuLoop(task);
			if (EraseTaskStoppedWhileRunning())
			{
				break;
			}
		}
	}

	// Last, each task counts the turn and a task that waits on a task that ended continues. A task that has stopped
	// goes, and the count starts again from the first task. Thus the tasks before it count this turn two times.
	for (auto iter = _tasks.begin(); iter != _tasks.end();)
	{
		auto& [id, task] = *iter;
		if (task.stop)
		{
			StopTask(id);
			iter = _tasks.begin();
			continue;
		}
		if ((task.type & allowedScriptTypesMask) && !IsParked(id))
		{
			task.ticks++;
			if (task.waitingTaskId != 0 && !TaskExists(task.waitingTaskId))
			{
				task.waitingTaskId = 0;
				task.instructionAddress++;
			}
		}
		++iter;
	}

	_ticks++;
	_currentStack = &_mainStack;
}

bool LHVM::EraseTaskStoppedWhileRunning()
{
	if (!_stoppedWhileRunning.has_value())
	{
		return false;
	}
	const auto taskNumber = *_stoppedWhileRunning;
	_stoppedWhileRunning.reset();
	_tasks.erase(taskNumber);
	_heldTasks.erase(taskNumber);
	_resumeFrom.erase(taskNumber);
	_currentStack = &_mainStack;
	return true;
}

uint32_t LHVM::StartScript(const std::string& name, const ScriptType allowedScriptTypesMask)
{
	const auto* const script = GetScript(name);
	if (script != nullptr)
	{
		if (script->type & allowedScriptTypesMask)
		{
			return StartScript(*script);
		}
		SignalError(ErrorCode::ErrNoScriptOfType, name);
	}
	else
	{
		SignalError(ErrorCode::ErrScriptNameNotFound, name);
	}
	return 0;
}

uint32_t LHVM::StartScriptAt(const std::string& name, const ScriptType allowedScriptTypesMask, const uint32_t address)
{
	const auto* const script = GetScript(name);
	if (script == nullptr || !(script->type & allowedScriptTypesMask) || address < script->instructionAddress ||
	    address >= _instructions.size())
	{
		return 0;
	}
	// The code of the script stops at its first end instruction
	const auto code = std::span(_instructions).subspan(script->instructionAddress);
	const auto end = std::ranges::find(code, Opcode::End, &VMInstruction::code);
	if (address >= script->instructionAddress + static_cast<uint32_t>(std::distance(code.begin(), end)))
	{
		return 0;
	}
	const auto taskNumber = StartScript(*script);
	auto& task = _tasks.at(taskNumber);
	if (code.front().code == Opcode::Except)
	{
		task.exceptionHandlerIps.emplace_back(code.front().data.uintVal);
	}
	task.instructionAddress = address;
	return taskNumber;
}

std::optional<uint32_t> LHVM::FindRunOfScript(const std::string& caller, const std::string& callee) const
{
	const auto byName = [this](const std::string& name) { return std::ranges::find(_scripts, name, &VMScript::name); };
	const auto callerScript = byName(caller);
	const auto calleeScript = byName(callee);
	if (callerScript == _scripts.end() || calleeScript == _scripts.end() ||
	    callerScript->instructionAddress >= _instructions.size())
	{
		return std::nullopt;
	}
	for (auto address = callerScript->instructionAddress; address < _instructions.size(); ++address)
	{
		const auto& instruction = _instructions[address];
		if (instruction.code == Opcode::End)
		{
			break;
		}
		if (instruction.code == Opcode::Run && instruction.data.uintVal == calleeScript->scriptId)
		{
			return address;
		}
	}
	return std::nullopt;
}

uint32_t LHVM::StartScript(const uint32_t id)
{
	if (id > 0 && id <= _scripts.size())
	{
		return StartScript(_scripts.at(id - 1));
	}
	SignalError(ErrorCode::ErrScriptIdNotFound, id);
	return 0;
}

uint32_t LHVM::StartScript(const VMScript& script)
{
	const auto taskNumber = ++_highestTaskId;

	// copy values from current stack to new stack
	VMStack stack {};
	for (unsigned int i = 0; i < script.parameterCount; i++)
	{
		DataType type;
		const auto& value = Pop(type);

		stack.pushCount++;
		if (stack.count < VMStack::k_Capacity)
		{
			stack.values.at(stack.count) = value;
			stack.types.at(stack.count) = type;
			stack.count++;
		}
	}

	// allocate local variables with default values
	const auto& scriptVariables = script.variables;
	std::vector<VMVar> taskVariables;
	taskVariables.reserve(scriptVariables.size());
	for (const auto& name : scriptVariables)
	{
		taskVariables.emplace_back(DataType::Float, VMValue(0.0f), name);
	}

	const auto& task = VMTask(taskVariables, script.scriptId, taskNumber, script.instructionAddress, script.variablesOffset,
	                          stack, script.name, script.filename, script.type);

	_tasks.emplace(taskNumber, task);

	return taskNumber;
}

bool LHVM::SetInstruction(uint32_t address, const VMInstruction& instruction)
{
	if (address >= _instructions.size())
	{
		return false;
	}
	_instructions[address] = instruction;
	// The next save makes its copy of the program again
	_programFile.reset();
	return true;
}

void LHVM::StopAllTasks()
{
	std::vector<uint32_t> ids;
	ids.reserve(_tasks.size());
	for (const auto& [id, task] : _tasks)
	{
		ids.emplace_back(id);
	}
	for (const auto id : ids)
	{
		StopTask(id);
	}
}

void LHVM::StopScripts(std::function<bool(const std::string& name, const std::string& filename)> filter)
{
	std::vector<uint32_t> ids;
	for (const auto& [id, task] : _tasks)
	{
		if (filter(task.name, task.filename))
		{
			ids.emplace_back(id);
		}
	}

	for (const auto id : ids)
	{
		StopTask(id);
	}
}

void LHVM::StopTask(uint32_t taskNumber)
{
	if (_stoppedWhileRunning == taskNumber)
	{
		return;
	}
	if (TaskExists(taskNumber))
	{
		InvokeStopTaskCallback(taskNumber);
		auto& task = _tasks.at(taskNumber);
		for (auto& var : task.localVars)
		{
			if (var.type == DataType::Object)
			{
				RemoveReference(var.value.uintVal);
			}
			else if (_version == LHVMVersion::CreatureIsle && var.type == DataType::Reference)
			{
				ReleaseReference(var.value);
			}
		}

		if (_currentTask == &task)
		{
			// The task stops itself through a native function. The game frees it at once but continues its code, which
			// is not safe to copy. Here the task does no more instructions and goes when its run ends.
			_currentStack = &_mainStack;
			task.localVars.clear();
			task.stop = true;
			_stoppedWhileRunning = taskNumber;
			return;
		}

		_tasks.erase(taskNumber);
		_heldTasks.erase(taskNumber);
		_resumeFrom.erase(taskNumber);
	}
	else
	{
		SignalError(ErrorCode::ErrTaskIdNotFound, taskNumber);
	}
}

void LHVM::StopTasksOfType(const ScriptType typesMask)
{
	std::vector<uint32_t> ids;
	for (const auto& [id, task] : _tasks)
	{
		if (task.type & typesMask)
		{
			ids.emplace_back(task.id);
		}
	}

	for (const auto id : ids)
	{
		StopTask(id);
	}
}

std::string LHVM::GetString(uint32_t offset)
{
	if (offset < _data.size())
	{
		return {_data.data() + offset};
	}
	return "";
}

void LHVM::InvokeStopTaskCallback(const uint32_t taskNumber)
{
	if (_stopTaskCallback != nullptr)
	{
		_stopTaskCallback(taskNumber);
	}
}

void LHVM::AddReference(const uint32_t objectId)
{
	// A variable that holds no object gives no reference to the game
	if (objectId != 0 && _addReference != nullptr)
	{
		_addReference(objectId);
	}
}

void LHVM::RemoveReference(const uint32_t objectId)
{
	// A variable that held no object has no reference to give back
	if (objectId != 0 && _removeReference != nullptr)
	{
		_removeReference(objectId);
	}
}

void LHVM::InvokeNativeCallEnterCallback(const uint32_t funcId)
{
	if (_nativeCallEnterCallback != nullptr)
	{
		_nativeCallEnterCallback(funcId);
	}
}

void LHVM::InvokeNativeCallExitCallback(const uint32_t funcId)
{
	if (_nativeCallExitCallback != nullptr)
	{
		_nativeCallExitCallback(funcId);
	}
}

void LHVM::SignalError(const ErrorCode code)
{
	if (_errorCallback != nullptr)
	{
		_errorCallback(code, "", 0);
	}
}

void LHVM::SignalError(const ErrorCode code, const uint32_t data)
{
	if (_errorCallback != nullptr)
	{
		_errorCallback(code, "", data);
	}
}

void LHVM::SignalError(const ErrorCode code, const std::string& data)
{
	if (_errorCallback != nullptr)
	{
		_errorCallback(code, data, 0);
	}
}

const VMScript* LHVM::GetScript(const std::string& name)
{
	for (const auto& script : _scripts)
	{
		if (script.name == name)
		{
			return &script;
		}
	}
	return nullptr;
}

bool LHVM::TaskExists(const uint32_t taskId)
{
	return _tasks.contains(taskId);
}

uint32_t LHVM::GetTicksCount()
{
	return _ticks;
}

void LHVM::PushElaspedTime()
{
	// The game's script time is the tick count times 0.1f, rounded once to a float by its 24-bit FPU
	const auto time = static_cast<float>(static_cast<double>(GetTicksCount()) * static_cast<double>(0.1f));
	Pushf(time);
}

VMVar& LHVM::GetVar(VMTask& task, const uint32_t id)
{
	const auto offset = task.variablesOffset;
	return (id > offset) ? task.localVars.at(id - offset - 1) : _variables.at(id);
}

uint32_t LHVM::GetExceptionHandlersCount(const VMTask& task)
{
	return static_cast<uint32_t>(task.exceptionHandlerIps.size());
}

uint32_t LHVM::GetCurrentExceptionHandlerIp(const VMTask& task, const uint32_t index)
{
	return task.exceptionHandlerIps.at(task.exceptionHandlerIps.size() - index - 1);
}

void LHVM::CpuLoop(VMTask& task)
{
	const auto wasExceptionHandler = task.inExceptionHandler;
	task.iield = false;
	// A task that a save stopped inside a native function starts again at that call. Its exception handler can run
	// first, from another place, and the task comes back to the call after it.
	bool repeatsCutNative = false;
	if (const auto cut = _resumesInsideNative.find(task.id); cut != _resumesInsideNative.end())
	{
		repeatsCutNative = cut->second == task.instructionAddress;
		if (repeatsCutNative || !task.inExceptionHandler)
		{
			_resumesInsideNative.erase(cut);
		}
	}
	while (task.waitingTaskId == 0)
	{
		if ((!_breakpoints.empty() || !_heldTasks.empty() || !_resumeFrom.empty()) && DebuggerStops(task))
		{
			break;
		}
		_currentTask = &task;
		_executedInstructions++;
		const auto& instruction = _instructions.at(task.instructionAddress);
		if (_instructionsRun.size() != _instructions.size())
		{
			_instructionsRun.assign(_instructions.size(), false);
		}
		_instructionsRun[task.instructionAddress] = true;

		_repeatsCutNative = std::exchange(repeatsCutNative, false);
		(this->*_opcodesImpl.at(static_cast<int>(instruction.code)))(task, instruction);
		_repeatsCutNative = false;

		if (task.stop || task.iield || task.waitingTaskId != 0 || task.inExceptionHandler != wasExceptionHandler)
		{
			break;
		}
		task.instructionAddress++;
	}
	_currentTask = nullptr;
}

std::vector<LHVM::CutNative> LHVM::NativesCutBySave() const
{
	std::vector<CutNative> cut;
	cut.reserve(_resumesInsideNative.size());
	for (const auto& [task, address] : _resumesInsideNative)
	{
		cut.push_back({.task = task, .native = _instructions.at(address).data.uintVal});
	}
	return cut;
}

bool LHVM::DebuggerStops(VMTask& task)
{
	const auto address = task.instructionAddress;
	if (auto held = _heldTasks.find(task.id); held != _heldTasks.end())
	{
		if (held->second == 0)
		{
			return true;
		}
		--held->second;
		return false;
	}
	bool resuming = false;
	if (auto resume = _resumeFrom.find(task.id); resume != _resumeFrom.end())
	{
		resuming = resume->second == address;
		_resumeFrom.erase(resume);
	}
	if (!resuming && _breakpoints.contains(address))
	{
		_heldTasks[task.id] = 0;
		return true;
	}
	return false;
}

bool LHVM::IsParked(uint32_t taskNumber) const
{
	const auto held = _heldTasks.find(taskNumber);
	return held != _heldTasks.end() && held->second == 0;
}

void LHVM::SetVariable(uint32_t id, VMValue value)
{
	if (id < _variables.size())
	{
		_variables.at(id).value = value;
	}
}

void LHVM::AssignVariable(uint32_t id, VMValue value, DataType type)
{
	if (id < _variables.size())
	{
		Assign(_variables.at(id), value, type);
	}
}

void LHVM::SetTaskVariable(uint32_t taskNumber, size_t index, VMValue value)
{
	if (auto task = _tasks.find(taskNumber); task != _tasks.end() && index < task->second.localVars.size())
	{
		task->second.localVars.at(index).value = value;
	}
}

void LHVM::SetBreakpoint(uint32_t address, bool enabled)
{
	if (enabled)
	{
		_breakpoints.insert(address);
	}
	else
	{
		_breakpoints.erase(address);
	}
}

void LHVM::HoldTask(uint32_t taskNumber)
{
	if (TaskExists(taskNumber))
	{
		_heldTasks[taskNumber] = 0;
	}
}

void LHVM::StepTask(uint32_t taskNumber)
{
	if (auto held = _heldTasks.find(taskNumber); held != _heldTasks.end())
	{
		++held->second;
	}
}

void LHVM::ContinueTask(uint32_t taskNumber)
{
	if (auto task = _tasks.find(taskNumber); task != _tasks.end() && _heldTasks.erase(taskNumber) > 0)
	{
		_resumeFrom[taskNumber] = task->second.instructionAddress;
	}
}

LHVM::DebuggerState LHVM::GetDebuggerState() const
{
	return {.breakpoints = _breakpoints, .heldTasks = _heldTasks, .resumeFrom = _resumeFrom};
}

void LHVM::SetDebuggerState(DebuggerState state)
{
	const auto missing = [this](const auto& entry) { return !_tasks.contains(entry.first); };
	std::erase_if(state.heldTasks, missing);
	std::erase_if(state.resumeFrom, missing);
	_breakpoints = std::move(state.breakpoints);
	_heldTasks = std::move(state.heldTasks);
	_resumeFrom = std::move(state.resumeFrom);
}

float LHVM::Fmod(float a, float b)
{
	// The game truncates both values to integers first and takes the whole multiple of the divisor from the value
	const auto divisor = static_cast<int32_t>(Ftol(b));
	if (divisor == 0)
	{
		return 0.0f;
	}
	const auto dividend = static_cast<int32_t>(Ftol(a));
	const auto multiple = static_cast<int32_t>(static_cast<uint32_t>((static_cast<int64_t>(dividend) / divisor) * divisor));
	// The difference is exact as a double, so the conversion rounds it to a float one time, as the game does
	return static_cast<float>(static_cast<double>(a) - static_cast<double>(multiple));
}

void LHVM::Opcode00End(VMTask& task, const VMInstruction& /*instruction*/)
{
	task.stop = true;
}

void LHVM::Opcode01Jz(VMTask& task, const VMInstruction& instruction)
{
	const bool val = Pop().intVal != 0;
	if (val)
	{
		task.ticks = 1;
	}
	else // jump if popped value isn't zero
	{
		if (instruction.mode == VMMode::Forward)
		{
			task.instructionAddress = instruction.data.intVal - 1;
		}
		else // Mode::BACKWARD
		{
			task.instructionAddress = instruction.data.intVal;
			task.iield = true;
		}
	}
}

void LHVM::Opcode02Push(VMTask& task, const VMInstruction& instruction)
{
	if (instruction.mode == VMMode::Immediate)
	{
		Push(instruction.data, instruction.type);
	}
	else if (_version == LHVMVersion::CreatureIsle && instruction.data.intVal < 0)
	{
		// In Creature Isle, a negative number is a slot of the table of references
		const auto place = PlaceOf(task, static_cast<float>(instruction.data.intVal), 0.0f);
		if (!place.has_value())
		{
			Pushf(0.0f);
			return;
		}
		const auto& var = VariableAt(*place);
		Push(var.value, var.type);
	}
	else // Mode::REFERENCE
	{
		const auto& var = GetVar(task, instruction.data.uintVal);
		Push(var.value, var.type);
	}
}

void LHVM::Opcode03Pop(VMTask& task, const VMInstruction& instruction)
{
	if (instruction.mode == VMMode::Reference)
	{
		PopToVariable(task, instruction.data.uintVal);
	}
	else // Mode::IMMEDIATE
	{
		Pop(); // cannot POP to immediate value, just discard the value
	}
}

void LHVM::PopToVariable(VMTask& task, uint32_t id)
{
	auto& var = GetVar(task, id);
	DataType type;
	const auto newVal = Pop(type);
	Assign(var, newVal, type);
}

void LHVM::Assign(VMVar& var, VMValue value, DataType type)
{
	const bool isle = _version == LHVMVersion::CreatureIsle;
	if (type == DataType::Object)
	{
		AddReference(value.uintVal);
	}
	else if (isle && type == DataType::Reference)
	{
		value = KeepReference(value);
	}
	if (var.type == DataType::Object)
	{
		// the object the variable held until now
		RemoveReference(var.value.uintVal);
	}
	else if (isle && var.type == DataType::Reference)
	{
		ReleaseReference(var.value);
	}
	var.value = value;
	var.type = type;
}

void LHVM::Opcode04Add(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue a1;
	VMValue a2;
	VMValue b0;
	VMValue b1;
	VMValue b2;
	switch (instruction.type)
	{
	case DataType::Int:
		a0 = Pop();
		b0 = Pop();
		Push(VMValue(b0.uintVal + a0.uintVal), DataType::Int);
		break;
	case DataType::Float:
		a0 = Pop();
		b0 = Pop();
		Pushf(b0.floatVal + a0.floatVal);
		break;
	case DataType::Vector:
		a0 = Pop();
		a1 = Pop();
		a2 = Pop();
		b0 = Pop();
		b1 = Pop();
		b2 = Pop();
		Pushv(b2.floatVal + a2.floatVal);
		Pushv(b1.floatVal + a1.floatVal);
		Pushv(b0.floatVal + a0.floatVal);
		break;
	default:
		// The game takes nothing off the stack and puts a zero on it
		Pushf(0.0f);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode05Sys(VMTask& /*task*/, const VMInstruction& instruction)
{
	const auto id = instruction.data.intVal;
	if (id > 0 && id < _functions->size())
	{
		const auto& func = _functions->at(id);
		if (func.impl != nullptr)
		{
			_currentStack->pushCount = 0;
			_currentStack->popCount = 0;
			_nativeLeavesArguments = false;
			InvokeNativeCallEnterCallback(id);
			func.impl();
			// Nearly all of the game's functions take their arguments off the stack. A function that openblack does not
			// have yet can leave them, and then each argument after it moves. Thus the machine takes them from below the
			// values that the function pushed. A function that leaves them on purpose, as the game's function does,
			// keeps them.
			auto& stack = *_currentStack;
			const auto in = static_cast<uint32_t>(std::max(func.stackIn, 0));
			if (!_nativeLeavesArguments && stack.popCount == 0 && in > 0 && stack.count >= in + stack.pushCount)
			{
				const auto top = stack.count - stack.pushCount;
				for (uint32_t i = 0; i < stack.pushCount; ++i)
				{
					stack.values.at(top - in + i) = stack.values.at(top + i);
					stack.types.at(top - in + i) = stack.types.at(top + i);
				}
				stack.count -= in;
			}
			InvokeNativeCallExitCallback(id);
		}
		else // if impl not provided, then just adjust the stack
		{
			for (int i = 0; i < func.stackIn; i++)
			{
				Pop();
			}
			for (unsigned int i = 0; i < func.stackOut; i++)
			{
				Pushf(0.0f);
			}
		}
	}
	else
	{
		SignalError(ErrorCode::ErrNativeFuncNotFound, id);
	}
}

void LHVM::Opcode06Sub(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue a1;
	VMValue a2;
	VMValue b0;
	VMValue b1;
	VMValue b2;
	switch (instruction.type)
	{
	case DataType::Int:
		a0 = Pop();
		b0 = Pop();
		Push(VMValue(b0.uintVal - a0.uintVal), DataType::Int);
		break;
	case DataType::Float:
		a0 = Pop();
		b0 = Pop();
		Pushf(b0.floatVal - a0.floatVal);
		break;
	case DataType::Vector:
		a0 = Pop();
		a1 = Pop();
		a2 = Pop();
		b0 = Pop();
		b1 = Pop();
		b2 = Pop();
		Pushv(b2.floatVal - a2.floatVal);
		Pushv(b1.floatVal - a1.floatVal);
		Pushv(b0.floatVal - a0.floatVal);
		break;
	default:
		// The game takes nothing off the stack and puts a zero on it
		Pushf(0.0f);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode07Neg(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue a1;
	VMValue a2;
	switch (instruction.type)
	{
	case DataType::Int:
		a0 = Pop();
		Push(VMValue(0u - a0.uintVal), DataType::Int);
		break;
	case DataType::Float:
		a0 = Pop();
		Pushf(-a0.floatVal);
		break;
	case DataType::Vector:
		a0 = Pop();
		a1 = Pop();
		a2 = Pop();
		Pushv(-a2.floatVal);
		Pushv(-a1.floatVal);
		Pushv(-a0.floatVal);
		break;
	default:
		// The game takes nothing off the stack and puts a zero on it
		Pushf(0.0f);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode08Mul(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue a1;
	VMValue a2;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
		a0 = Pop();
		b0 = Pop();
		Push(VMValue(b0.uintVal * a0.uintVal), DataType::Int);
		break;
	case DataType::Float:
		a0 = Pop();
		b0 = Pop();
		Pushf(b0.floatVal * a0.floatVal);
		break;
	case DataType::Vector:
		// The vector is on top of the number
		a0 = Pop();
		a1 = Pop();
		a2 = Pop();
		b0 = Pop();
		Pushv(b0.floatVal * a2.floatVal);
		Pushv(b0.floatVal * a1.floatVal);
		Pushv(b0.floatVal * a0.floatVal);
		break;
	default:
		// The game takes nothing off the stack and puts a zero on it
		Pushf(0.0f);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode09Div(VMTask& /*task*/, const VMInstruction& instruction)
{
	// When the divisor is zero, the game puts a zero on the stack and keeps the dividend under it
	switch (instruction.type)
	{
	case DataType::Int:
	{
		// The game divides integers as unsigned values
		const auto divisor = Pop().uintVal;
		if (divisor == 0)
		{
			Pushi(0);
			SignalError(ErrorCode::ErrDivByZero);
			break;
		}
		const auto dividend = Pop().uintVal;
		Push(VMValue(dividend / divisor), DataType::Int);
		break;
	}
	case DataType::Float:
	{
		const auto divisor = Popf();
		if (IsZeroForTheGame(divisor))
		{
			Pushf(0.0f);
			SignalError(ErrorCode::ErrDivByZero);
			break;
		}
		const auto dividend = Popf();
		Pushf(dividend / divisor);
		break;
	}
	case DataType::Vector:
	{
		// The number is on top of the vector. The game takes all four values off before it does the check.
		const auto divisor = Popf();
		const auto b0 = Popf();
		const auto b1 = Popf();
		const auto b2 = Popf();
		if (IsZeroForTheGame(divisor))
		{
			Pushv(0.0f);
			Pushv(0.0f);
			Pushv(0.0f);
			SignalError(ErrorCode::ErrDivByZero);
			break;
		}
		Pushv(b2 / divisor);
		Pushv(b1 / divisor);
		Pushv(b0 / divisor);
		break;
	}
	default:
		// The game takes nothing off the stack and puts a zero on it
		Pushf(0.0f);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode10Mod(VMTask& /*task*/, const VMInstruction& instruction)
{
	// When the divisor is zero, the game puts a zero on the stack and keeps the dividend under it
	switch (instruction.type)
	{
	case DataType::Int:
	{
		// The game divides integers as unsigned values
		const auto divisor = Pop().uintVal;
		if (divisor == 0)
		{
			Pushi(0);
			SignalError(ErrorCode::ErrDivByZero);
			break;
		}
		const auto dividend = Pop().uintVal;
		Push(VMValue(dividend % divisor), DataType::Int);
		break;
	}
	case DataType::Float:
	{
		const auto divisor = Popf();
		if (IsZeroForTheGame(divisor))
		{
			Pushf(0.0f);
			SignalError(ErrorCode::ErrDivByZero);
			break;
		}
		const auto dividend = Popf();
		Pushf(Fmod(dividend, divisor));
		break;
	}
	case DataType::Vector:
		// The game takes nothing off the stack and puts a zero vector on it
		Pushv(0.0f);
		Pushv(0.0f);
		Pushv(0.0f);
		break;
	default:
		// The game takes nothing off the stack and puts a zero on it
		Pushf(0.0f);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode11Not(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	const bool a = Pop().intVal != 0;
	Pushb(!a);
}

void LHVM::Opcode12And(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	const bool b = Pop().intVal != 0;
	const bool a = Pop().intVal != 0;
	Pushb(a && b);
}

void LHVM::Opcode13Or(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	const bool b = Pop().intVal != 0;
	const bool a = Pop().intVal != 0;
	Pushb(a || b);
}

void LHVM::Opcode14Eq(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
	case DataType::Boolean:
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.uintVal == b0.uintVal);
		break;
	case DataType::Float:
		b0 = Pop();
		a0 = Pop();
		Pushb(FloatEqualForTheGame(a0.floatVal, b0.floatVal));
		break;
	default:
		// The game compares only numbers and truth values. For another type it takes nothing off the stack and puts false.
		Pushb(false);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode15Neq(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
	case DataType::Boolean:
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.uintVal != b0.uintVal);
		break;
	case DataType::Float:
		b0 = Pop();
		a0 = Pop();
		Pushb(!FloatEqualForTheGame(a0.floatVal, b0.floatVal));
		break;
	default:
		// The game compares only numbers and truth values. For another type it takes nothing off the stack and puts true.
		Pushb(true);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode16Geq(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
		// The game compares integers as unsigned values
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.uintVal >= b0.uintVal);
		break;
	case DataType::Float:
		b0 = Pop();
		a0 = Pop();
		// NaN gives true
		Pushb(!(a0.floatVal < b0.floatVal));
		break;
	default:
		Pushb(false);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode17Leq(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
		// The game compares integers as unsigned values
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.uintVal <= b0.uintVal);
		break;
	case DataType::Float:
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.floatVal <= b0.floatVal);
		break;
	default:
		Pushb(false);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode18Gt(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
		// The game compares integers as unsigned values
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.uintVal > b0.uintVal);
		break;
	case DataType::Float:
		b0 = Pop();
		a0 = Pop();
		// NaN gives true
		Pushb(!(a0.floatVal <= b0.floatVal));
		break;
	default:
		Pushb(false);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode19Lt(VMTask& /*task*/, const VMInstruction& instruction)
{
	VMValue a0;
	VMValue b0;
	switch (instruction.type)
	{
	case DataType::Int:
		// The game compares integers as unsigned values
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.uintVal < b0.uintVal);
		break;
	case DataType::Float:
		b0 = Pop();
		a0 = Pop();
		Pushb(a0.floatVal < b0.floatVal);
		break;
	default:
		Pushb(false);
		SignalError(ErrorCode::ErrInvalidType);
	}
}

void LHVM::Opcode20Jmp(VMTask& task, const VMInstruction& instruction)
{
	if (instruction.mode == VMMode::Forward)
	{
		task.instructionAddress = instruction.data.intVal - 1;
	}
	else // Mode::BACKWARD
	{
		task.instructionAddress = instruction.data.intVal;
		task.iield = true;
	}
}

void LHVM::Opcode21Sleep(VMTask& task, const VMInstruction& /*instruction*/)
{
	// The time in tenths of a second, truncated through a 64-bit integer. The low 32 bits are an unsigned count.
	const auto seconds = Popf();
	const auto tenths = static_cast<uint32_t>(Ftol(seconds * 10.0f));
	if (task.ticks <= tenths)
	{
		task.sleeping = true;
		Pushb(false);
	}
	else
	{
		task.sleeping = false;
		Pushb(true);
	}
}

void LHVM::Opcode22Except(VMTask& /*task*/, const VMInstruction& instruction)
{
	if (_currentTask != nullptr)
	{
		_currentTask->exceptionHandlerIps.emplace_back(instruction.data.uintVal);
	}
}

void LHVM::Opcode23Cast(VMTask& task, const VMInstruction& instruction)
{
	if (instruction.mode == VMMode::Zero)
	{
		// The game clears a variable only for a float. It puts a zero on the stack and takes it off into the variable.
		if (instruction.type == DataType::Float)
		{
			Pushf(0.0f);
			PopToVariable(task, instruction.data.uintVal);
		}
	}
	else // Mode::CAST
	{
		// The game's cast converts the value for two types and only retags it for the others
		switch (instruction.type)
		{
		case DataType::Int:
			// The bits read as a float, truncated through a 64-bit integer and its low 32 bits kept: out of range and NaN
			// give 0
			Push(VMValue(static_cast<int32_t>(Ftol(Pop().floatVal))), DataType::Int);
			break;
		case DataType::Float:
			// The bits read as an unsigned 32-bit integer
			Push(VMValue(static_cast<float>(Pop().uintVal)), DataType::Float);
			break;
		case DataType::Vector:
		case DataType::Object:
		case DataType::Boolean:
			// The same bits, the new type
			Push(Pop(), instruction.type);
			break;
		default:
			// Nothing: the value stays as it was
			break;
		}
	}
}

void LHVM::Opcode24Call(VMTask& task, const VMInstruction& instruction)
{
	const auto newTaskId = StartScript(instruction.data.uintVal);
	if (instruction.mode == VMMode::Sync)
	{
		task.waitingTaskId = newTaskId;
	}
}

void LHVM::Opcode25EndExcept(VMTask& task, const VMInstruction& instruction)
{
	if (instruction.mode == VMMode::EndExcept)
	{
		if (_currentTask != nullptr && !_currentTask->exceptionHandlerIps.empty())
		{
			_currentTask->exceptionHandlerIps.pop_back();
		}
	}
	else // Mode::Yield
	{
		task.iield = true;
		task.instructionAddress++;
	}
}

void LHVM::Opcode26RetExcept(VMTask& task, const VMInstruction& /*instruction*/)
{
	task.instructionAddress = task.pevInstructionAddress;
	task.pevInstructionAddress = 0;
	task.inExceptionHandler = false;
}

void LHVM::Opcode27IterExcept(VMTask& task, const VMInstruction& /*instruction*/)
{
	task.currentExceptionHandlerIndex++;
	if (task.currentExceptionHandlerIndex < task.exceptionHandlerIps.size())
	{
		task.instructionAddress = GetCurrentExceptionHandlerIp(task, task.currentExceptionHandlerIndex) - 1;
	}
	else
	{
		task.instructionAddress = task.pevInstructionAddress;
		task.pevInstructionAddress = 0;
		task.inExceptionHandler = false;
	}
}

void LHVM::Opcode28BrkExcept(VMTask& task, const VMInstruction& /*instruction*/)
{
	// The handler that runs and each handler of a block inside it go. The handlers of the blocks around it stay.
	for (uint32_t i = 0; i <= task.currentExceptionHandlerIndex && !task.exceptionHandlerIps.empty(); ++i)
	{
		task.exceptionHandlerIps.pop_back();
	}

	task.pevInstructionAddress = 0;
	task.instructionAddress++;
	task.inExceptionHandler = false;
}

void LHVM::Opcode29Swap(VMTask& /*task*/, const VMInstruction& instruction)
{
	if (instruction.type == DataType::Int) // swap the 2 topmost values on the stack
	{
		DataType t0;
		DataType t1;
		const VMValue v0 = Pop(t0);
		const VMValue v1 = Pop(t1);
		Push(v0, t0);
		Push(v1, t1);
		return;
	}
	const auto count = instruction.data.uintVal;
	if (count == 0)
	{
		SignalError(ErrorCode::ErrInvalidOperand);
		return;
	}
	// The game keeps at most 31 of the values that it takes off. For the others, it puts back zeros of the last type.
	std::array<VMValue, VMStack::k_Capacity> kept {};
	std::array<DataType, VMStack::k_Capacity> keptTypes {};
	size_t keptCount = 0;
	auto lastType = DataType::None;
	const auto keep = [&](VMValue value, DataType type) {
		if (keptCount < kept.size())
		{
			kept.at(keptCount) = value;
			keptTypes.at(keptCount) = type;
			++keptCount;
		}
	};
	const auto putBack = [&]() {
		if (keptCount == 0)
		{
			Push(VMValue(0u), lastType);
			return;
		}
		--keptCount;
		lastType = keptTypes.at(keptCount);
		Push(kept.at(keptCount), lastType);
	};
	VMValue chosen;
	auto chosenType = DataType::None;
	if (instruction.mode == VMMode::CopyFrom)
	{
		// The value N places down moves to the top, and the values above it move down one place
		for (uint32_t i = 0; i < count; ++i)
		{
			const auto value = Pop(lastType);
			if (i == count - 1)
			{
				chosen = value;
				chosenType = lastType;
			}
			else
			{
				keep(value, lastType);
			}
		}
		for (uint32_t i = 0; i + 1 < count; ++i)
		{
			putBack();
		}
		Push(chosen, chosenType);
	}
	else // Mode::CopyTo: a copy of the topmost value goes N places down
	{
		for (uint32_t i = 0; i < count; ++i)
		{
			const auto value = Pop(lastType);
			if (i == 0)
			{
				chosen = value;
				chosenType = lastType;
			}
			keep(value, lastType);
		}
		Push(chosen, chosenType);
		for (uint32_t i = 0; i < count; ++i)
		{
			putBack();
		}
	}
}

void LHVM::Opcode30Line(VMTask& /*task*/, const VMInstruction& /*instruction*/) {}

bool LHVM::CallNative(uint32_t id, std::span<const NativeArgument> arguments,
                      std::vector<std::pair<VMValue, DataType>>& results)
{
	if (_functions == nullptr || id == 0 || id >= _functions->size() || _functions->at(id).impl == nullptr ||
	    _currentTask != nullptr)
	{
		return false;
	}
	_currentStack = &_mainStack;
	const auto before = _mainStack.count;
	// The call's texts go after the scripts' own data, where the native's lookup of a text's place finds them, and are
	// taken off again after it: the scripts' data is as it was, and repeated calls don't make it grow
	const auto scriptsData = _data.size();
	for (const auto& argument : arguments)
	{
		if (const auto* text = std::get_if<std::string>(&argument))
		{
			const auto offset = static_cast<uint32_t>(_data.size());
			_programFile.reset();
			_data.insert(_data.end(), text->begin(), text->end());
			_data.push_back('\0');
			Push(VMValue(offset), DataType::Int);
		}
		else
		{
			const auto& [value, type] = std::get<std::pair<VMValue, DataType>>(argument);
			Push(value, type);
		}
	}
	const auto withTexts = _data.size();
	_mainStack.pushCount = 0;
	_mainStack.popCount = 0;
	InvokeNativeCallEnterCallback(id);
	_functions->at(id).impl();
	InvokeNativeCallExitCallback(id);
	// A native that loaded other scripts has replaced the data, texts and all: only the call's own texts are taken off
	if (_data.size() == withTexts && withTexts != scriptsData)
	{
		_programFile.reset();
		_data.resize(scriptsData);
	}
	// What it gave back sits on top of what was there before
	results.clear();
	const auto pushed = std::min<uint32_t>(_mainStack.pushCount, _mainStack.count);
	const auto first = _mainStack.count - pushed;
	for (uint32_t i = first; i < _mainStack.count; ++i)
	{
		results.emplace_back(_mainStack.values.at(i), _mainStack.types.at(i));
	}
	_mainStack.count = std::min(_mainStack.count, before);
	return true;
}

// The instructions of Creature Isle. A reference is a float. A positive value is the number of a global variable. A
// negative value names a slot of the table of references, and the slot names a task and the number of its variable.

namespace
{

/// The game multiplies an angle in degrees by this float to get radians, and a result in radians by the next float
constexpr float k_DegreesToRadians = 0.0174533f;
constexpr float k_RadiansToDegrees = 57.2958f;

/// The game's extended precision is near enough to a double for these functions. The result is a float.
[[nodiscard]] float ToFloat(double value)
{
	return static_cast<float>(value);
}

} // namespace

std::optional<LHVM::VariablePlace> LHVM::PlaceOf(VMTask& task, float reference, float offset)
{
	if (!(reference < 0.0f))
	{
		return VariablePlace {.task = &task, .number = ToFloat(static_cast<double>(reference) + offset)};
	}
	// The slot of a handle is one less than the handle. The game also reads the place before the table for a handle of
	// 0. openblack finds no slot there.
	const auto handle = Ftol(reference);
	const auto slot = (handle < 0 ? -handle : handle) - 1;
	if (slot < 0 || slot >= static_cast<int64_t>(VMReferences::k_Size))
	{
		// The game uses the variable 0 of the task that runs, and does not add the offset
		return VariablePlace {.task = &task, .number = 0.0f};
	}
	const auto& named = _references.slots.at(static_cast<size_t>(slot));
	const auto found = _tasks.find(named.taskId);
	if (found == _tasks.end())
	{
		return std::nullopt;
	}
	return VariablePlace {.task = &found->second, .number = ToFloat(static_cast<double>(named.variable) + offset)};
}

VMVar& LHVM::VariableAt(const VariablePlace& place)
{
	const auto offset = place.task->variablesOffset;
	if (place.number <= static_cast<float>(offset))
	{
		const auto index = Ftol(place.number);
		if (index >= 0 && index < static_cast<int64_t>(_variables.size()))
		{
			return _variables.at(static_cast<size_t>(index));
		}
	}
	else
	{
		const auto index = Ftol(ToFloat(static_cast<double>(place.number) - offset - 1.0));
		if (index >= 0 && index < static_cast<int64_t>(place.task->localVars.size()))
		{
			return place.task->localVars.at(static_cast<size_t>(index));
		}
	}
	// The game reads outside its lists here. openblack uses the null variable.
	SignalError(ErrorCode::ErrInvalidOperand, static_cast<uint32_t>(Ftol(place.number)));
	return _variables.at(0);
}

uint32_t LHVM::AddReferenceSlot(VMReference reference)
{
	if (_references.count >= VMReferences::k_Size)
	{
		// The table is full: it starts again at the first slot, and this request gets no slot
		_references.count = 0;
		return 0;
	}
	_references.slots.at(_references.count) = reference;
	return ++_references.count;
}

VMValue LHVM::KeepReference(VMValue value)
{
	if (!(value.floatVal < 0.0f))
	{
		return value;
	}
	// The variable gets a copy of the slot. A handle that names no slot gives the handle 0.
	const auto handle = Ftol(value.floatVal);
	const auto slot = (handle < 0 ? -handle : handle) - 1;
	uint32_t copy = 0;
	if (slot >= 0 && slot < static_cast<int64_t>(VMReferences::k_Size))
	{
		copy = AddReferenceSlot(_references.slots.at(static_cast<size_t>(slot)));
	}
	return VMValue(-static_cast<float>(copy));
}

void LHVM::ReleaseReference(VMValue value)
{
	if (!(value.floatVal < 0.0f))
	{
		return;
	}
	// The game clears the slot after the slot of the handle. This is a bug of the original Creature Isle, and openblack
	// keeps it. For the last handle, the game clears the count of the table.
	const auto handle = Ftol(value.floatVal);
	const auto slot = handle < 0 ? -handle : handle;
	if (slot < static_cast<int64_t>(VMReferences::k_Size))
	{
		_references.slots.at(static_cast<size_t>(slot)) = {};
	}
	else if (slot == static_cast<int64_t>(VMReferences::k_Size))
	{
		_references.count = 0;
	}
}

void LHVM::OpcodeStackCopy(VMTask& /*task*/, const VMInstruction& instruction)
{
	// The value that is the given number of places below the top: 0 copies the top
	const auto depth = instruction.data.uintVal;
	const auto count = _currentStack->count;
	if (count <= depth)
	{
		// The game pushes 0 with a type that is not a type of the machine
		Push(VMValue(0u), DataType::None);
		return;
	}
	const auto index = count - depth - 1;
	Push(_currentStack->values.at(index), _currentStack->types.at(index));
}

void LHVM::OpcodeRefAndOffsetPush(VMTask& task, const VMInstruction& instruction)
{
	const auto reference = Pop();
	const auto offset = Pop();
	if (instruction.mode == VMMode::Reference)
	{
		// The reference and the offset stay on the stack for the next REF_AND_OFFSET_POP
		Push(reference, DataType::Reference);
		Push(offset, DataType::Float);
	}
	const auto place = PlaceOf(task, reference.floatVal, offset.floatVal);
	if (!place.has_value())
	{
		Pushf(0.0f);
		return;
	}
	const auto& var = VariableAt(*place);
	Push(var.value, var.type);
}

void LHVM::OpcodeRefAndOffsetPop(VMTask& task, const VMInstruction& instruction)
{
	if (instruction.mode == VMMode::Immediate)
	{
		Pop();
		Pop();
		Pop();
		return;
	}
	DataType type;
	const auto value = Pop(type);
	const auto offset = Pop();
	const auto reference = Pop();
	const auto place = PlaceOf(task, reference.floatVal, offset.floatVal);
	if (!place.has_value())
	{
		// The game pushes a zero when the task of the reference has stopped
		Pushf(0.0f);
		return;
	}
	Assign(VariableAt(*place), value, type);
}

void LHVM::OpcodeRefPush(VMTask& task, const VMInstruction& instruction)
{
	const auto reference = Popf();
	if (instruction.mode == VMMode::Immediate)
	{
		// A reference to a variable: a global variable by its number, a local variable by a new slot of the table
		if (!(static_cast<float>(task.variablesOffset) < reference))
		{
			Push(VMValue(reference), DataType::Reference);
			return;
		}
		const auto handle = AddReferenceSlot({.taskId = task.id, .variable = static_cast<uint32_t>(Ftol(reference))});
		Push(VMValue(-static_cast<float>(handle)), DataType::Reference);
		return;
	}
	// The value of the variable that the reference names
	const auto place = PlaceOf(task, reference, 0.0f);
	if (!place.has_value())
	{
		Pushf(0.0f);
		return;
	}
	const auto& var = VariableAt(*place);
	Push(var.value, var.type);
}

void LHVM::OpcodeRefAddPush(VMTask& task, const VMInstruction& instruction)
{
	const auto reference = Popf();
	const auto offset = Popf();
	const auto place = PlaceOf(task, reference, offset);
	if (!place.has_value())
	{
		Pushf(0.0f);
		return;
	}
	if (instruction.mode == VMMode::Immediate)
	{
		const auto& var = VariableAt(*place);
		Push(var.value, var.type);
		return;
	}
	// A reference to the element: a global variable by its number, a local variable by a new slot of the table
	if (place->number <= static_cast<float>(place->task->variablesOffset))
	{
		Push(VMValue(place->number), DataType::Reference);
		return;
	}
	const auto handle = AddReferenceSlot({.taskId = place->task->id, .variable = static_cast<uint32_t>(Ftol(place->number))});
	Push(VMValue(-static_cast<float>(handle)), DataType::Reference);
}

// The game multiplies the result of the sine, the cosine and the tangent by the factor of degrees too. This is a bug of
// the original Creature Isle, and openblack keeps it.

void LHVM::OpcodeTan(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	const auto angle = static_cast<double>(Popf()) * k_DegreesToRadians;
	Pushf(ToFloat(std::tan(angle) * k_RadiansToDegrees));
}

void LHVM::OpcodeSin(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	const auto angle = static_cast<double>(Popf()) * k_DegreesToRadians;
	Pushf(ToFloat(std::sin(angle) * k_RadiansToDegrees));
}

void LHVM::OpcodeCos(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	const auto angle = static_cast<double>(Popf()) * k_DegreesToRadians;
	Pushf(ToFloat(std::cos(angle) * k_RadiansToDegrees));
}

void LHVM::OpcodeArcTan(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	Pushf(ToFloat(std::atan(static_cast<double>(Popf())) * k_RadiansToDegrees));
}

void LHVM::OpcodeArcSin(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	Pushf(ToFloat(std::asin(static_cast<double>(Popf())) * k_RadiansToDegrees));
}

void LHVM::OpcodeArcCos(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	Pushf(ToFloat(std::acos(static_cast<double>(Popf())) * k_RadiansToDegrees));
}

void LHVM::OpcodeArcTan2(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	// The value on the top is the divisor: the angle of the second value over the top value
	const auto across = static_cast<double>(Popf());
	const auto up = static_cast<double>(Popf());
	Pushf(ToFloat(std::atan2(up, across) * k_RadiansToDegrees));
}

void LHVM::OpcodeSqrt(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	Pushf(ToFloat(std::sqrt(static_cast<double>(Popf()))));
}

void LHVM::OpcodeAbs(VMTask& /*task*/, const VMInstruction& /*instruction*/)
{
	Pushf(std::fabs(Popf()));
}

LineCoverage CoverLines(std::span<const VMInstruction> instructions, const std::vector<bool>& instructionsRun, uint32_t first,
                        uint32_t last)
{
	std::set<uint32_t> run;
	std::set<uint32_t> seen;
	const auto end = std::min<size_t>(last, instructions.size());
	for (size_t address = first; address < end; ++address)
	{
		const auto line = instructions[address].line;
		if (line == 0)
		{
			continue;
		}
		seen.insert(line);
		if (address < instructionsRun.size() && instructionsRun[address])
		{
			run.insert(line);
		}
	}
	LineCoverage coverage {.run = {run.begin(), run.end()}, .notRun = {}};
	std::ranges::set_difference(seen, run, std::back_inserter(coverage.notRun));
	return coverage;
}

} // namespace openblack::lhvm
