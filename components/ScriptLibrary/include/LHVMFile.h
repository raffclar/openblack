/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

#include "LHVMTypes.h"

namespace openblack::lhvm
{

class LHVMFile
{
protected:
	static constexpr const std::array<char, 4> k_Magic = {'L', 'H', 'V', 'M'};

	/// True when a file has been loaded
	bool _isLoaded {false};

	LHVMVersion _version;
	std::vector<std::string> _variablesNames;
	std::vector<VMInstruction> _instructions;
	std::vector<uint32_t> _autostart;
	std::vector<VMScript> _scripts;
	std::vector<char> _data;
	bool _hasStatus {false};
	VMStack _stack;
	std::vector<VMVar> _variableValues;
	std::vector<VMTask> _tasks;
	uint32_t _ticks {0};
	uint32_t _currentLineNumber {0};
	uint32_t _highestTaskId {0};
	uint32_t _highestScriptId {0};
	uint32_t _executedInstructions {0};
	/// In Creature Isle, the table of references and the start values of the global variables
	VMReferences _references;
	std::vector<VMVar> _startValues;

	/// Read file from the input source
	void ReadFile(std::istream& stream);

	int LoadVariablesNames(std::istream& stream, std::vector<std::string>& variables);
	int LoadCode(std::istream& stream);
	int LoadAuto(std::istream& stream);
	int LoadScripts(std::istream& stream);
	int LoadScript(std::istream& stream, VMScript& script);
	int LoadData(std::istream& stream);
	int LoadStatus(std::istream& stream);
	int LoadStack(std::istream& stream, VMStack& stack);
	int LoadVariableValues(std::istream& stream, std::vector<VMVar>& variables);
	int LoadTasks(std::istream& stream);
	int LoadTask(std::istream& stream, VMTask& task);
	int LoadRuntimeInfo(std::istream& stream);
	int LoadReferences(std::istream& stream);
	int LoadStartValues(std::istream& stream);

public:
	LHVMFile();

	LHVMFile(LHVMVersion version, const std::vector<std::string>& variablesNames,
	         const std::vector<VMInstruction>& instructions, const std::vector<uint32_t>& autostart,
	         const std::vector<VMScript>& scripts, const std::vector<char>& data);

	LHVMFile(LHVMVersion version, const std::vector<std::string>& variablesNames,
	         const std::vector<VMInstruction>& instructions, const std::vector<uint32_t>& autostart,
	         const std::vector<VMScript>& scripts, const std::vector<char>& data, const VMStack& stack,
	         const std::vector<VMVar>& variableValues, const std::vector<VMTask>& tasks, uint32_t ticks,
	         uint32_t currentLineNumber, uint32_t highestTaskId, uint32_t highestScriptId, uint32_t executedInstructions);

	~LHVMFile();

	/// Read lhvm file from the filesystem
	void Open(const std::filesystem::path& filepath);

	/// Read lhvm file from a buffer
	void Open(const std::vector<uint8_t>& buffer);

	/// Write the program (globals, code, autostart scripts, scripts and data) and, for a saved game, the running state
	/// (stacks, variable values, tasks and clocks) in the layout the game's script saves use. False when the file can't be
	/// written.
	[[nodiscard]] bool Write(const std::filesystem::path& filepath) const;
	void Write(std::ostream& stream) const;

	/// Where each part of the running state starts in the bytes that Write gives, counted from the start of the file
	struct RunningStateLayout
	{
		/// The main stack, with its counts of pushes and pops
		size_t stack {0};
		/// The values of the global variables
		size_t variables {0};
		/// The tasks, then the clocks and the counts of the machine
		size_t tasks {0};
		/// The end of the file
		size_t end {0};
	};
	/// Writes as Write does and gives where the parts of the running state are. A file with no running state gives the
	/// end of its program for each part.
	[[nodiscard]] RunningStateLayout WriteWithLayout(std::ostream& stream) const;

	[[nodiscard]] bool IsLoaded() const { return _isLoaded; }
	[[nodiscard]] LHVMVersion GetVersion() const { return _version; }
	[[nodiscard]] const std::vector<std::string>& GetVariablesNames() const { return _variablesNames; }
	[[nodiscard]] const std::vector<VMInstruction>& GetInstructions() const { return _instructions; }
	[[nodiscard]] const std::vector<uint32_t>& GetAutostart() const { return _autostart; }
	[[nodiscard]] const std::vector<VMScript>& GetScripts() const { return _scripts; }
	[[nodiscard]] const std::vector<char>& GetData() const { return _data; }
	[[nodiscard]] bool HasStatus() const { return _hasStatus; }
	[[nodiscard]] const VMStack& GetStack() const { return _stack; }
	[[nodiscard]] const std::vector<VMVar>& GetVariablesValues() const { return _variableValues; }
	[[nodiscard]] const std::vector<VMTask>& GetTasks() const { return _tasks; }
	[[nodiscard]] uint32_t GetTicks() const { return _ticks; }
	[[nodiscard]] uint32_t GetCurrentLineNumber() const { return _currentLineNumber; }
	[[nodiscard]] uint32_t GetHighestTaskId() const { return _highestTaskId; }
	[[nodiscard]] uint32_t GetHighestScriptId() const { return _highestScriptId; }
	[[nodiscard]] uint32_t GetExecutedInstructions() const { return _executedInstructions; }

	/// In Creature Isle, the table of references of the file
	[[nodiscard]] const VMReferences& GetReferences() const { return _references; }
	void SetReferences(const VMReferences& references) { _references = references; }
	/// In Creature Isle, the value and the type that each global variable has at the start, by the name of the variable
	[[nodiscard]] const std::vector<VMVar>& GetStartValues() const { return _startValues; }
	void SetStartValues(std::vector<VMVar> values) { _startValues = std::move(values); }
};

} // namespace openblack::lhvm
