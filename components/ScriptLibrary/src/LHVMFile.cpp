/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

/*
 * The layout of a LHVM File is as follows:
 *
 * - 8 byte header, containing
 *         magic number, containing 4 chars "LHVM"
 *         version number - 4 bytes
 *
 * ------------------------ start of variable block ----------------------------
 * - 4 byte header containing:
 *         number of entries - 4 bytes
 * - number of entries * null terminated strings
 *
 * ------------------------ start of code block --------------------------------
 * - 4 byte header containing:
 *         number of entries - 4 bytes
 * - number of entries, each containing:
 *         opcode - 4 bytes
 *         access code - 4 bytes
 *         three data types - 4 bytes each
 *
 * ------------------------ start of auto block --------------------------------
 * - 4 byte header containing:
 *         number of entries - 4 bytes
 * - number of entries, each containing:
 *         id - 4 bytes
 *
 * ------------------------ start of script block ------------------------------
 * - 4 byte header containing:
 *         number of entries - 4 bytes
 * - number of entries, each containing:
 *         script name - null terminated string
 *         file name - null terminated string
 *         script type - 4 bytes
 *         variable offset - 4 bytes
 *         variable block - see above
 *         instruction address - 4 bytes
 *         parameter count - 4 bytes
 *         script id - 4 bytes
 *
 * ------------------------ start of data block --------------------------------
 * - 4 byte header containing:
 *         size of data - 4 bytes
 * - arbitrary size data based on size in head
 *
 * ---------------- start of the blocks of Creature Isle (version 8) -----------
 * - the table of references: 512 slots, each containing:
 *         task number - 4 bytes
 *         variable number - 4 bytes
 * - the number of slots given - 4 bytes
 * - 4 byte header containing:
 *         number of start values - 4 bytes
 * - number of start values, each containing:
 *         type - 4 bytes
 *         value - 4 bytes
 *         variable name - null terminated string
 *
 * In version 8, the instructions have other numbers and modes (see LHVMIsleCode.h).
 *
 * ------------------ start of optional runtime data (.sav) --------------------
 *
 * ------------------------ start of stack block -------------------------------
 * - 12 byte header containing:
 *         number of values/types - 4 bytes
 *         push count - 4 bytes
 *         pop count - 4 bytes
 * - number of values * 4 bytes (can be either float, int or uint)
 * - number of types * 4 bytes
 *
 * ----------------------- start of vars values block --------------------------
 * - 4 byte header containing:
 *         number of entries - 4 bytes
 * - number of entries, each containing:
 *         type - 4 bytes
 *         values - 4 bytes
 *         name - null terminated string
 *
 * -------------------------- start of tasks block -----------------------------
 * - 4 byte header containing:
 *         number of entries - 4 bytes
 * - number of entries, each containing:
 *         local vars block - see above
 *         task number - 4 bytes
 *         current instruction address - 4 bytes
 *         previous instruction address - 4 bytes
 *         waiting task number - 4 bytes
 *         variable offset - 4 bytes
 *         current exception handler index - 4 bytes
 *         clock ticks - 4 bytes
 *         script id - 4 bytes
 *         script type - 4 bytes
 *         is in exception handler - 1 byte
 *         must stop - 1 byte
 *         must stop exception handler - 1 byte
 *         is sleeping - 1 byte
 *         stack - see above
 *         number of active exception handlers - 4 bytes
 *         number of active exception handlers * 4 bytes
 *
 * -------------------------- start of status block ----------------------------
 * - 20 byte header containing:
 *         clock ticks - 4 bytes
 *         current line number - 4 bytes
 *         highest task number - 4 bytes
 *         highest script id - 4 bytes
 *         script instruction count - 4 bytes
 */

#include "LHVMFile.h"

#include <cassert>
#include <cstdlib>
#include <cstring>

#include <algorithm>
#include <fstream>
#include <stdexcept>

#include "LHVMIsleCode.h"
#include "LHVMTypes.h"

using namespace openblack::lhvm;

namespace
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
} // namespace

LHVMFile::LHVMFile()
    : _version(LHVMVersion::BlackAndWhite) {};

LHVMFile::LHVMFile(const LHVMVersion version, const std::vector<std::string>& variablesNames,
                   const std::vector<VMInstruction>& instructions, const std::vector<uint32_t>& autostart,
                   const std::vector<VMScript>& scripts, const std::vector<char>& data)
    : _isLoaded(true)
    , _version(version)
    , _variablesNames(variablesNames)
    , _instructions(instructions)
    , _autostart(autostart)
    , _scripts(scripts)
    , _data(data) {};

LHVMFile::LHVMFile(const LHVMVersion version, const std::vector<std::string>& variablesNames,
                   const std::vector<VMInstruction>& instructions, const std::vector<uint32_t>& autostart,
                   const std::vector<VMScript>& scripts, const std::vector<char>& data, const VMStack& stack,
                   const std::vector<VMVar>& variableValues, const std::vector<VMTask>& tasks, uint32_t ticks,
                   uint32_t currentLineNumber, uint32_t highestTaskId, uint32_t highestScriptId, uint32_t executedInstructions)
    : _isLoaded(true)
    , _version(version)
    , _variablesNames(variablesNames)
    , _instructions(instructions)
    , _autostart(autostart)
    , _scripts(scripts)
    , _data(data)
    , _hasStatus(true)
    , _stack(stack)
    , _variableValues(variableValues)
    , _tasks(tasks)
    , _ticks(ticks)
    , _currentLineNumber(currentLineNumber)
    , _highestTaskId(highestTaskId)
    , _highestScriptId(highestScriptId)
    , _executedInstructions(executedInstructions) {};

LHVMFile::~LHVMFile() = default;

void LHVMFile::ReadFile(std::istream& stream)
{
	assert(!_isLoaded);

	// Total file size
	std::size_t fsize = 0;
	if (stream.seekg(0, std::ios_base::end))
	{
		fsize = static_cast<std::size_t>(stream.tellg());
		stream.seekg(0);
	}

	if (fsize < 8)
	{
		return; // File too small to be a valid LHVM file.
	}

	// First 8 bytes
	std::array<char, 4> magic;
	stream.read(reinterpret_cast<char*>(magic.data()), 4);
	if (magic != k_Magic)
	{
		return; // Unrecognized LHVM header
	}

	stream.read(reinterpret_cast<char*>(&_version), sizeof(_version));
	if (_version != LHVMVersion::BlackAndWhite && _version != LHVMVersion::CreatureIsle)
	{
		return; // Unsupported LHVM version
	}

	if (LoadVariablesNames(stream, _variablesNames) != EXIT_SUCCESS)
	{
		return;
	}
	if (LoadCode(stream) != EXIT_SUCCESS)
	{
		return;
	}
	if (LoadAuto(stream) != EXIT_SUCCESS)
	{
		return;
	}
	if (LoadScripts(stream) != EXIT_SUCCESS)
	{
		return;
	}
	if (LoadData(stream) != EXIT_SUCCESS)
	{
		return;
	}
	if (_version == LHVMVersion::CreatureIsle &&
	    (LoadReferences(stream) != EXIT_SUCCESS || LoadStartValues(stream) != EXIT_SUCCESS))
	{
		return;
	}

	// VM status data (.sav files only)
	if (LoadStatus(stream) != EXIT_SUCCESS)
	{
		return;
	}

	_isLoaded = true;
}

void LHVMFile::Open(const std::filesystem::path& filepath)
{
	assert(!_isLoaded);

	std::ifstream stream(filepath, std::ios::binary);

	if (!stream.is_open())
	{
		return; // Could not open file.
	}

	ReadFile(stream);
}

void LHVMFile::Open(const std::vector<uint8_t>& buffer)
{
	assert(!_isLoaded);

	imemstream stream(reinterpret_cast<const char*>(buffer.data()), buffer.size() * sizeof(buffer[0]));

	ReadFile(stream);
}

namespace
{

void WriteU32(std::ostream& stream, uint32_t value)
{
	stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

void WriteString(std::ostream& stream, const std::string& value)
{
	stream.write(value.c_str(), static_cast<std::streamsize>(value.size() + 1));
}

void WriteStrings(std::ostream& stream, const std::vector<std::string>& values)
{
	WriteU32(stream, static_cast<uint32_t>(values.size()));
	for (const auto& value : values)
	{
		WriteString(stream, value);
	}
}

void WriteBool(std::ostream& stream, bool value)
{
	// The game writes all bits set for true
	const auto byte = static_cast<char>(value ? 0xFF : 0);
	stream.write(&byte, sizeof(byte));
}

void WriteStack(std::ostream& stream, const VMStack& stack)
{
	WriteU32(stream, stack.count);
	WriteU32(stream, stack.pushCount);
	WriteU32(stream, stack.popCount);
	// The game writes each place as its type, then its value
	for (uint32_t i = 0; i < stack.count; ++i)
	{
		WriteU32(stream, static_cast<uint32_t>(stack.types.at(i)));
		WriteU32(stream, stack.values.at(i).uintVal);
	}
}

/// Each value: its type in one byte, the value, then the variable's name
void WriteVariableValues(std::ostream& stream, const std::vector<VMVar>& variables)
{
	WriteU32(stream, static_cast<uint32_t>(variables.size()));
	for (const auto& variable : variables)
	{
		const auto type = static_cast<char>(variable.type);
		stream.write(&type, sizeof(type));
		WriteU32(stream, variable.value.uintVal);
		WriteString(stream, variable.name);
	}
}

/// Each state of a task is one byte, true when it is not zero
bool ReadFlag(std::istream& stream, bool& flag)
{
	char byte = 0;
	if (!stream.read(&byte, sizeof(byte)))
	{
		return false;
	}
	flag = byte != 0;
	return true;
}

} // namespace

bool LHVMFile::Write(const std::filesystem::path& filepath) const
{
	std::ofstream stream(filepath, std::ios::binary);
	if (!stream.is_open())
	{
		return false;
	}
	Write(stream);
	return stream.good();
}

void LHVMFile::Write(std::ostream& stream) const
{
	[[maybe_unused]] const auto layout = WriteWithLayout(stream);
}

LHVMFile::RunningStateLayout LHVMFile::WriteWithLayout(std::ostream& stream) const
{
	assert(_isLoaded);

	const auto start = stream.tellp();
	const auto here = [&stream, start]() { return static_cast<size_t>(stream.tellp() - start); };

	stream.write(k_Magic.data(), k_Magic.size());
	WriteU32(stream, static_cast<uint32_t>(_version));
	WriteStrings(stream, _variablesNames);

	WriteU32(stream, static_cast<uint32_t>(_instructions.size()));
	const bool isle = _version == LHVMVersion::CreatureIsle;
	for (const auto& machineInstruction : _instructions)
	{
		const auto instruction = isle ? isle_code::Encode(machineInstruction) : machineInstruction;
		WriteU32(stream, static_cast<uint32_t>(instruction.code));
		WriteU32(stream, static_cast<uint32_t>(instruction.mode));
		WriteU32(stream, static_cast<uint32_t>(instruction.type));
		WriteU32(stream, instruction.data.uintVal);
		WriteU32(stream, instruction.line);
	}

	WriteU32(stream, static_cast<uint32_t>(_autostart.size()));
	for (const auto id : _autostart)
	{
		WriteU32(stream, id);
	}

	WriteU32(stream, static_cast<uint32_t>(_scripts.size()));
	for (const auto& script : _scripts)
	{
		WriteString(stream, script.name);
		WriteString(stream, script.filename);
		WriteU32(stream, static_cast<uint32_t>(script.type));
		WriteU32(stream, script.variablesOffset);
		WriteStrings(stream, script.variables);
		WriteU32(stream, script.instructionAddress);
		WriteU32(stream, script.parameterCount);
		WriteU32(stream, script.scriptId);
	}

	WriteU32(stream, static_cast<uint32_t>(_data.size()));
	stream.write(_data.data(), static_cast<std::streamsize>(_data.size()));

	if (isle)
	{
		for (const auto& slot : _references.slots)
		{
			WriteU32(stream, slot.taskId);
			WriteU32(stream, slot.variable);
		}
		WriteU32(stream, _references.count);
		WriteU32(stream, static_cast<uint32_t>(_startValues.size()));
		for (const auto& value : _startValues)
		{
			WriteU32(stream, static_cast<uint32_t>(value.type));
			WriteU32(stream, value.value.uintVal);
			WriteString(stream, value.name);
		}
	}

	RunningStateLayout layout {.stack = here(), .variables = here(), .tasks = here(), .end = here()};
	if (!_hasStatus)
	{
		return layout;
	}

	// The running state, in the layout of the game's own script saves
	WriteStack(stream, _stack);
	layout.variables = here();
	WriteVariableValues(stream, _variableValues);
	layout.tasks = here();
	WriteU32(stream, static_cast<uint32_t>(_tasks.size()));
	for (const auto& task : _tasks)
	{
		WriteVariableValues(stream, task.localVars);
		WriteU32(stream, task.id);
		WriteU32(stream, task.instructionAddress);
		WriteU32(stream, task.pevInstructionAddress);
		WriteU32(stream, task.waitingTaskId);
		WriteU32(stream, task.variablesOffset);
		WriteU32(stream, task.currentExceptionHandlerIndex);
		WriteU32(stream, task.ticks);
		WriteU32(stream, task.scriptId);
		WriteU32(stream, static_cast<uint32_t>(task.type));
		WriteBool(stream, task.inExceptionHandler);
		WriteBool(stream, task.stop);
		WriteBool(stream, task.iield);
		WriteBool(stream, task.sleeping);
		WriteStack(stream, task.stack);
		WriteU32(stream, static_cast<uint32_t>(task.exceptionHandlerIps.size()));
		for (const auto ip : task.exceptionHandlerIps)
		{
			WriteU32(stream, ip);
		}
	}
	WriteU32(stream, _ticks);
	WriteU32(stream, _currentLineNumber);
	WriteU32(stream, _highestTaskId);
	WriteU32(stream, _highestScriptId);
	WriteU32(stream, _executedInstructions);
	layout.end = here();
	return layout;
}

int LHVMFile::LoadVariablesNames(std::istream& stream, std::vector<std::string>& variables)
{
	int32_t count;

	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE; // Error reading variable count
	}

	// if there are no variables, return
	if (count <= 0)
	{
		return EXIT_SUCCESS;
	}

	// preallocate a buffer to reuse for each variable
	std::array<char, 255> buffer;

	variables.reserve(count);
	for (int32_t i = 0; i < count; i++)
	{
		// reset cur pointer to 0
		char* cur = buffer.data();
		do
		{
			if (!stream.read(cur++, sizeof(*cur)))
			{
				return EXIT_FAILURE; // Error reading variable
			}
		} while (*(cur - 1) != '\0');

		// throw it into the std::string vector
		variables.emplace_back(buffer.data());
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadCode(std::istream& stream)
{
	int32_t count;
	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE; // Error reading code count
	}

	// if there are no variables, return
	if (count <= 0)
	{
		return EXIT_SUCCESS;
	}

	_instructions.resize(count);
	if (!stream.read(reinterpret_cast<char*>(_instructions.data()), sizeof(VMInstruction) * _instructions.size()))
	{
		return EXIT_FAILURE; // Error reading instructions
	}

	if (_version == LHVMVersion::CreatureIsle)
	{
		for (auto& instruction : _instructions)
		{
			const auto decoded = isle_code::Decode(instruction);
			if (!decoded.has_value())
			{
				return EXIT_FAILURE; // An instruction that version 8 does not have
			}
			instruction = *decoded;
		}
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadReferences(std::istream& stream)
{
	for (auto& slot : _references.slots)
	{
		if (!stream.read(reinterpret_cast<char*>(&slot.taskId), sizeof(slot.taskId)) ||
		    !stream.read(reinterpret_cast<char*>(&slot.variable), sizeof(slot.variable)))
		{
			return EXIT_FAILURE;
		}
	}
	if (!stream.read(reinterpret_cast<char*>(&_references.count), sizeof(_references.count)))
	{
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}

int LHVMFile::LoadStartValues(std::istream& stream)
{
	uint32_t count = 0;
	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE;
	}
	_startValues.clear();
	for (uint32_t i = 0; i < count; ++i)
	{
		uint32_t type = 0;
		VMValue value;
		if (!stream.read(reinterpret_cast<char*>(&type), sizeof(type)) ||
		    !stream.read(reinterpret_cast<char*>(&value), sizeof(value)))
		{
			return EXIT_FAILURE;
		}
		std::string name;
		char character = 0;
		while (stream.read(&character, sizeof(character)) && character != '\0')
		{
			name.push_back(character);
		}
		if (!stream)
		{
			return EXIT_FAILURE;
		}
		_startValues.emplace_back(static_cast<DataType>(type), value, std::move(name));
	}
	return EXIT_SUCCESS;
}

int LHVMFile::LoadAuto(std::istream& stream)
{
	int32_t count;
	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE; // error reading id count
	}

	// if there are no auto scripts, return
	if (count <= 0)
	{
		return EXIT_SUCCESS;
	}

	_autostart.resize(count);
	if (!stream.read(reinterpret_cast<char*>(_autostart.data()), sizeof(_autostart[0]) * _autostart.size()))
	{
		return EXIT_FAILURE; // error reading ids
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadScripts(std::istream& stream)
{
	int32_t count;
	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE; // error reading script count
	}

	// if there are no variables, return
	if (count <= 0)
	{
		return EXIT_SUCCESS;
	}

	_scripts.reserve(count);
	for (int32_t i = 0; i < count; i++)
	{
		if (LoadScript(stream, _scripts.emplace_back()) != EXIT_SUCCESS)
		{
			return EXIT_FAILURE;
		}
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadScript(std::istream& stream, VMScript& script)
{
	std::array<char, 256> scriptName;
	std::array<char, 256> filename;

	char* cur = scriptName.data();
	do
	{
		if (!stream.read(cur++, sizeof(*cur)))
		{
			return EXIT_FAILURE; // Error script name
		}
	} while (*(cur - 1) != '\0');
	script.name = std::string(scriptName.data());

	cur = filename.data();
	do
	{
		if (!stream.read(cur++, sizeof(*cur)))
		{
			return EXIT_FAILURE; // Error reading script filename
		}
	} while (*(cur - 1) != '\0');
	script.filename = std::string(filename.data());

	if (!stream.read(reinterpret_cast<char*>(&script.type), sizeof(script.type)))
	{
		return EXIT_FAILURE; // Error reading script type
	}

	if (!stream.read(reinterpret_cast<char*>(&script.variablesOffset), sizeof(script.variablesOffset)))
	{
		return EXIT_FAILURE; // Error reading script variables offset
	}

	if (LoadVariablesNames(stream, script.variables) != EXIT_SUCCESS)
	{
		return EXIT_FAILURE;
	}

	if (!stream.read(reinterpret_cast<char*>(&script.instructionAddress), sizeof(script.instructionAddress)))
	{
		return EXIT_FAILURE; // Error reading instruction address
	}

	if (!stream.read(reinterpret_cast<char*>(&script.parameterCount), sizeof(script.parameterCount)))
	{
		return EXIT_FAILURE; // Error reading parameter count
	}

	if (!stream.read(reinterpret_cast<char*>(&script.scriptId), sizeof(script.scriptId)))
	{
		return EXIT_FAILURE; // Error reading script_id
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadData(std::istream& stream)
{
	int32_t size;
	if (!stream.read(reinterpret_cast<char*>(&size), sizeof(size)))
	{
		return EXIT_FAILURE; // Error reading data size
	}

	_data.resize(size);
	if (size > 0)
	{
		if (!stream.read(reinterpret_cast<char*>(_data.data()), sizeof(_data[0]) * _data.size()))
		{
			return EXIT_FAILURE; // Error reading data
		}
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadStatus(std::istream& stream)
{
	const int rc = LoadStack(stream, _stack);
	if (rc == EXIT_FAILURE)
	{
		return EXIT_FAILURE;
	}
	if (rc == EOF)
	{
		return EXIT_SUCCESS;
	}

	if (LoadVariableValues(stream, _variableValues) != EXIT_SUCCESS)
	{
		return EXIT_FAILURE;
	}
	if (LoadTasks(stream) != EXIT_SUCCESS)
	{
		return EXIT_FAILURE;
	}
	if (LoadRuntimeInfo(stream) != EXIT_SUCCESS)
	{
		return EXIT_FAILURE;
	}
	_hasStatus = true;

	return EXIT_SUCCESS;
}

int LHVMFile::LoadStack(std::istream& stream, VMStack& stack)
{
	if (!stream.read(reinterpret_cast<char*>(&stack.count), sizeof(stack.count)))
	{
		if (stream.eof())
		{
			return EOF;
		}
		return EXIT_FAILURE; // Error reading stack count
	}
	if (stack.count > VMStack::k_Size)
	{
		return EXIT_FAILURE; // Invalid stack count
	}

	if (!stream.read(reinterpret_cast<char*>(&stack.pushCount), sizeof(stack.pushCount)))
	{
		return EXIT_FAILURE; // Error reading stack push count
	}

	if (!stream.read(reinterpret_cast<char*>(&stack.popCount), sizeof(stack.popCount)))
	{
		return EXIT_FAILURE; // Error reading stack pop count
	}

	// Each place is its type, then its value
	for (uint32_t i = 0; i < stack.count; i++)
	{
		if (!stream.read(reinterpret_cast<char*>(&stack.types.at(i)), sizeof(stack.types[0])))
		{
			return EXIT_FAILURE; // Error reading stack types
		}
		if (!stream.read(reinterpret_cast<char*>(&stack.values.at(i)), sizeof(stack.values[0])))
		{
			return EXIT_FAILURE; // Error reading stack values
		}
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadVariableValues(std::istream& stream, std::vector<VMVar>& variables)
{
	uint32_t count;
	uint8_t type;
	VMValue value;
	std::array<char, 256> name;

	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE; // Error reading variables count
	}

	variables.reserve(count);
	for (int i = 0; i < count; i++)
	{
		if (!stream.read(reinterpret_cast<char*>(&type), sizeof(type)))
		{
			return EXIT_FAILURE; // Error reading variable type
		}

		if (!stream.read(reinterpret_cast<char*>(&value), sizeof(value)))
		{
			return EXIT_FAILURE; // Error reading variable value
		}

		char* cur = name.data();
		do
		{
			if (!stream.read(cur++, sizeof(*cur)))
			{
				return EXIT_FAILURE; // Error reading variable name
			}
		} while (*(cur - 1) != '\0');

		variables.emplace_back(static_cast<DataType>(type), value, std::string(name.data()));
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadTasks(std::istream& stream)
{
	uint32_t count;

	if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)))
	{
		return EXIT_FAILURE; // Error reading tasks count
	}

	_tasks.reserve(count);
	for (int i = 0; i < count; i++)
	{
		if (LoadTask(stream, _tasks.emplace_back()) != EXIT_SUCCESS)
		{
			return EXIT_FAILURE;
		}
	}

	return EXIT_SUCCESS;
}

int LHVMFile::LoadTask(std::istream& stream, VMTask& task)
{
	if (LoadVariableValues(stream, task.localVars) != EXIT_SUCCESS)
	{
		return EXIT_FAILURE;
	}

	if (!stream.read(reinterpret_cast<char*>(&task.id), sizeof(task.id)))
	{
		return EXIT_FAILURE; // Error reading task number
	}

	if (!stream.read(reinterpret_cast<char*>(&task.instructionAddress), sizeof(task.instructionAddress)))
	{
		return EXIT_FAILURE; // Error reading instruction address
	}

	if (!stream.read(reinterpret_cast<char*>(&task.pevInstructionAddress), sizeof(task.pevInstructionAddress)))
	{
		return EXIT_FAILURE; // Error reading prev instruction address
	}

	if (!stream.read(reinterpret_cast<char*>(&task.waitingTaskId), sizeof(task.waitingTaskId)))
	{
		return EXIT_FAILURE; // Error reading waiting task
	}

	if (!stream.read(reinterpret_cast<char*>(&task.variablesOffset), sizeof(task.variablesOffset)))
	{
		return EXIT_FAILURE; // Error reading var offset
	}

	if (!stream.read(reinterpret_cast<char*>(&task.currentExceptionHandlerIndex), sizeof(task.currentExceptionHandlerIndex)))
	{
		return EXIT_FAILURE; // Error reading current exception handler index
	}

	if (!stream.read(reinterpret_cast<char*>(&task.ticks), sizeof(task.ticks)))
	{
		return EXIT_FAILURE; // Error reading ticks
	}

	if (!stream.read(reinterpret_cast<char*>(&task.scriptId), sizeof(task.scriptId)))
	{
		return EXIT_FAILURE; // Error reading script id
	}

	if (!stream.read(reinterpret_cast<char*>(&task.type), sizeof(task.type)))
	{
		return EXIT_FAILURE; // Error reading type
	}

	if (!ReadFlag(stream, task.inExceptionHandler))
	{
		return EXIT_FAILURE; // Error reading 'in exception handler'
	}

	if (!ReadFlag(stream, task.stop))
	{
		return EXIT_FAILURE; // Error reading stop
	}

	if (!ReadFlag(stream, task.iield))
	{
		return EXIT_FAILURE; // Error reading yield
	}

	if (!ReadFlag(stream, task.sleeping))
	{
		return EXIT_FAILURE; // Error reading sleeping
	}

	if (LoadStack(stream, task.stack) != EXIT_SUCCESS)
	{
		return EXIT_FAILURE; // Error reading stack
	}

	uint32_t exceptStructCount;
	if (!stream.read(reinterpret_cast<char*>(&exceptStructCount), sizeof(exceptStructCount)))
	{
		return EXIT_FAILURE; // Error reading except struct count
	}
	task.exceptionHandlerIps.resize(exceptStructCount);
	if (!stream.read(reinterpret_cast<char*>(task.exceptionHandlerIps.data()), sizeof(uint32_t) * exceptStructCount))
	{
		return EXIT_FAILURE; // Error reading except struct
	}

	// The game finds the task's script by its id. A task with no script stays, with "Not compiled" as its names.
	const auto script = std::ranges::find(_scripts, task.scriptId, &VMScript::scriptId);
	task.name = script != _scripts.end() ? script->name : "Not compiled";
	task.filename = script != _scripts.end() ? script->filename : "Not compiled";

	return EXIT_SUCCESS;
}

int LHVMFile::LoadRuntimeInfo(std::istream& stream)
{
	if (!stream.read(reinterpret_cast<char*>(&_ticks), sizeof(_ticks)))
	{
		return EXIT_FAILURE; // Error reading clock ticks
	}

	if (!stream.read(reinterpret_cast<char*>(&_currentLineNumber), sizeof(_currentLineNumber)))
	{
		return EXIT_FAILURE; // Error reading current line number
	}

	if (!stream.read(reinterpret_cast<char*>(&_highestTaskId), sizeof(_highestTaskId)))
	{
		return EXIT_FAILURE; // Error reading highest task id
	}

	if (!stream.read(reinterpret_cast<char*>(&_highestScriptId), sizeof(_highestScriptId)))
	{
		return EXIT_FAILURE; // Error reading highest script id
	}

	if (!stream.read(reinterpret_cast<char*>(&_executedInstructions), sizeof(_executedInstructions)))
	{
		return EXIT_FAILURE; // Error reading script instruction count
	}

	return EXIT_SUCCESS;
}
