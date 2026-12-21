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

#include <map>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace openblack::script
{

/// A tool for developers. It keeps each native call of the scripts by the source file and the source line of the call.
/// It also keeps the calls that went to a native that openblack does not have. A tool then finds the lines of a story
/// script that the game ran.
class ScriptLineRecord
{
public:
	struct Entry
	{
		std::string file;
		uint32_t line;
		uint32_t native;
		std::string nativeName;
		uint32_t calls;
		/// The calls that went to a native, or a case of a native, that openblack does not have
		uint32_t stubCalls;
		uint32_t firstTurn;
	};

	/// Keeps one call of a native at a line of a source file, at the turn of the game
	void Record(std::string_view file, uint32_t line, uint32_t native, std::string_view nativeName, uint32_t turn);
	/// The native of the last call is not in openblack, or this case of it is not
	void MarkLastAsStub();
	/// Each line and native, in the order of the file, the line and the native
	[[nodiscard]] std::vector<Entry> Entries() const;
	/// Writes one line of text for each entry, with the values divided by tabs, after a line of column names
	void WriteTable(std::ostream& out) const;
	void Clear();

private:
	using Key = std::tuple<std::string, uint32_t, uint32_t>;
	struct Value
	{
		std::string nativeName;
		uint32_t calls {0};
		uint32_t stubCalls {0};
		uint32_t firstTurn {0};
	};
	std::map<Key, Value> _entries;
	Value* _last {nullptr};
};

} // namespace openblack::script
