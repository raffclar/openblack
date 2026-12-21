/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptLineRecord.h"

namespace openblack::script
{

void ScriptLineRecord::Record(std::string_view file, uint32_t line, uint32_t native, std::string_view nativeName, uint32_t turn)
{
	auto [it, added] = _entries.try_emplace(Key {std::string(file), line, native});
	if (added)
	{
		it->second.nativeName = nativeName;
		it->second.firstTurn = turn;
	}
	++it->second.calls;
	_last = &it->second;
}

void ScriptLineRecord::MarkLastAsStub()
{
	if (_last != nullptr)
	{
		++_last->stubCalls;
	}
}

std::vector<ScriptLineRecord::Entry> ScriptLineRecord::Entries() const
{
	std::vector<Entry> entries;
	entries.reserve(_entries.size());
	for (const auto& [key, value] : _entries)
	{
		const auto& [file, line, native] = key;
		entries.push_back({.file = file,
		                   .line = line,
		                   .native = native,
		                   .nativeName = value.nativeName,
		                   .calls = value.calls,
		                   .stubCalls = value.stubCalls,
		                   .firstTurn = value.firstTurn});
	}
	return entries;
}

void ScriptLineRecord::WriteTable(std::ostream& out) const
{
	out << "file\tline\tnative\tname\tcalls\tstub_calls\tfirst_turn\n";
	for (const auto& entry : Entries())
	{
		out << entry.file << '\t' << entry.line << '\t' << entry.native << '\t' << entry.nativeName << '\t' << entry.calls
		    << '\t' << entry.stubCalls << '\t' << entry.firstTurn << '\n';
	}
}

void ScriptLineRecord::Clear()
{
	_entries.clear();
	_last = nullptr;
}

} // namespace openblack::script
