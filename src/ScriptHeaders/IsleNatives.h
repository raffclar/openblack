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

#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <LHVMTypes.h>

/// The script functions of Creature Isle. Creature Isle gives the functions of the base game other numbers, removes 8 of
/// them and adds 72. The game selects the table of its edition one time, when it starts.
namespace openblack::script::isle_natives
{

/// How the function of Creature Isle gets its work
enum class Rule : uint8_t
{
	/// The function of the base game, with the same arguments
	Base,
	/// The function of the base game. The table of Creature Isle gives one more argument, which the function leaves on
	/// the stack, as in the original Creature Isle.
	BaseWithTableCount,
	/// The function of the base game, with more arguments on the top of the stack. openblack takes them off and does
	/// not use them yet.
	ExtraOnTop,
	/// A function of the base game that Creature Isle changed in a way that openblack does not do yet
	NotResearched,
	/// A function of the base game that Creature Isle changed. The makers give the work of the Creature Isle form.
	Changed,
	/// A new function of Creature Isle
	New,
};

/// A script function of Creature Isle, by its number
struct Entry
{
	std::string_view name;
	/// The values that the function takes off the stack and puts on it. A position is three values.
	int32_t arguments {0};
	uint32_t results {0};
	/// The number of the same function in the base game, or -1 for a new function
	int32_t baseNumber {-1};
	Rule rule {Rule::New};
};

/// The 528 script functions of Creature Isle, by their number
[[nodiscard]] std::span<const Entry> Table() noexcept;

/// The numbers of the new functions that take control of the things that they get, as the flag of the table of Creature
/// Isle tells. A function of the base game takes control as in the base game.
[[nodiscard]] std::span<const uint32_t> NewFunctionsThatTakeControl() noexcept;

/// How the table of the edition gets the work of the functions that do not come from the base game as they are
struct Makers
{
	/// The work of a function that openblack does not do: it takes the arguments and gives the default results
	std::function<std::function<void()>(uint32_t number, const Entry& entry)> notDone;
	/// The work of a function of the base game with more arguments on the top of the stack
	std::function<std::function<void()>(const lhvm::NativeFunction& base, uint32_t extra)> extraOnTop;
	/// The work of a new or changed function of Creature Isle that openblack does. Nothing when openblack does not do it.
	std::function<std::optional<std::function<void()>>(uint32_t number)> isle;
};

/// The functions of the table, with the work of the base functions and the work that the makers give
[[nodiscard]] std::vector<lhvm::NativeFunction> Compose(std::span<const lhvm::NativeFunction> base,
                                                        std::span<const Entry> table, const Makers& makers);

/// The number of the same function in the base game. Nothing for a new function and for a number past the table.
[[nodiscard]] std::optional<uint32_t> BaseNumberOf(std::span<const Entry> table, uint32_t number) noexcept;

} // namespace openblack::script::isle_natives
