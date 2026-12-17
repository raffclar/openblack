/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "CHLApi.h"
#include "ScriptHeaders/IsleNatives.h"
#include "Story/NewGameChoice.h"

using namespace openblack;
using script::isle_natives::Entry;
using script::isle_natives::Rule;

// The script functions of Creature Isle and the control script of each land. The tables of functions here are fakes,
// except the last test, which checks the table of Creature Isle against the base table of openblack.

namespace
{

/// A base table of fakes: each function counts its calls
struct FakeBase
{
	std::vector<lhvm::NativeFunction> functions;
	std::vector<int> calls;

	explicit FakeBase(uint32_t count)
	    : calls(count, 0)
	{
		for (uint32_t i = 0; i < count; ++i)
		{
			functions.emplace_back([this, i]() { ++calls[i]; }, 2, 1, "BASE_" + std::to_string(i));
		}
	}
};

struct Made
{
	std::set<uint32_t> notDone;
	std::vector<uint32_t> extras;
	std::set<uint32_t> isle;
};

script::isle_natives::Makers MakersFor(Made& made, std::set<uint32_t> isleDone = {})
{
	return {
	    .notDone =
	        [&made](uint32_t number, const Entry& /*entry*/) {
		        made.notDone.insert(number);
		        return []() {};
	        },
	    .extraOnTop =
	        [&made](const lhvm::NativeFunction& base, uint32_t extra) {
		        made.extras.push_back(extra);
		        return base.impl;
	        },
	    .isle = [&made, isleDone](uint32_t number) -> std::optional<std::function<void()>> {
		    if (!isleDone.contains(number))
		    {
			    return std::nullopt;
		    }
		    made.isle.insert(number);
		    return []() {};
	    },
	};
}

} // namespace

TEST(IsleNatives, EachRuleGetsItsWork)
{
	FakeBase base(10);
	const std::vector<Entry> table {
	    {.name = "NONE", .arguments = 0, .results = 0, .baseNumber = 0, .rule = Rule::Base},
	    {.name = "SAME", .arguments = 2, .results = 1, .baseNumber = 4, .rule = Rule::Base},
	    {.name = "COUNTED", .arguments = 3, .results = 1, .baseNumber = 5, .rule = Rule::BaseWithTableCount},
	    {.name = "MORE", .arguments = 4, .results = 1, .baseNumber = 6, .rule = Rule::ExtraOnTop},
	    {.name = "CHANGED", .arguments = 3, .results = 0, .baseNumber = 7, .rule = Rule::NotResearched},
	    {.name = "NEW_DONE", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},
	    {.name = "NEW", .arguments = 1, .results = 3, .baseNumber = -1, .rule = Rule::New},
	    {.name = "PAST", .arguments = 0, .results = 0, .baseNumber = 99, .rule = Rule::Base},
	    {.name = "CHANGED_DONE", .arguments = 2, .results = 0, .baseNumber = 8, .rule = Rule::Changed},
	    {.name = "CHANGED_NOT_DONE", .arguments = 2, .results = 0, .baseNumber = 9, .rule = Rule::Changed},
	};
	Made made;
	const auto functions = script::isle_natives::Compose(base.functions, table, MakersFor(made, {5, 8}));
	ASSERT_EQ(functions.size(), table.size());
	// The base function keeps its work and gets the name of Creature Isle
	EXPECT_EQ(functions[1].name, "SAME");
	functions[1].impl();
	EXPECT_EQ(base.calls[4], 1);
	// The table count replaces the count of the base function
	EXPECT_EQ(functions[2].stackIn, 3);
	// Two more values than the base function
	ASSERT_EQ(made.extras.size(), 1u);
	EXPECT_EQ(made.extras[0], 2u);
	EXPECT_EQ(functions[3].stackIn, 4);
	// A changed function gets the work of its Creature Isle form, not the work of the base function
	EXPECT_EQ(made.isle, std::set<uint32_t>({5, 8}));
	EXPECT_EQ(made.notDone, std::set<uint32_t>({4, 6, 7, 9}));
	functions[8].impl();
	EXPECT_EQ(base.calls[8], 0);
	EXPECT_EQ(functions[8].stackIn, 2);
	EXPECT_EQ(functions[6].stackIn, 1);
	EXPECT_EQ(functions[6].stackOut, 3u);
}

TEST(IsleNatives, TheTableHasTheFunctionsOfCreatureIsle)
{
	const auto table = script::isle_natives::Table();
	ASSERT_EQ(table.size(), 528u);
	EXPECT_EQ(table[456].name, "THING_PLAY_ANIM");
	EXPECT_EQ(table[456].rule, Rule::New);
	EXPECT_EQ(table[456].arguments, 3);
	EXPECT_EQ(table[13].name, "RUN_TEXT");
	EXPECT_EQ(table[13].rule, Rule::ExtraOnTop);
	EXPECT_EQ(script::isle_natives::BaseNumberOf(table, 13), 13u);
	// After the first removed function, the base numbers move
	EXPECT_EQ(script::isle_natives::BaseNumberOf(table, 41), 44u);
	EXPECT_EQ(script::isle_natives::BaseNumberOf(table, 192), 199u);
	EXPECT_FALSE(script::isle_natives::BaseNumberOf(table, 456).has_value());
	EXPECT_FALSE(script::isle_natives::BaseNumberOf(table, 600).has_value());
}

TEST(IsleNatives, TheBaseFunctionsOfTheTableHaveTheSameNames)
{
	// A function that Creature Isle took from the base game has its name in the base table of openblack. Four names have
	// a space in place of the underscore, and one function has another name.
	chlapi::CHLApi base;
	const auto& functions = base.GetFunctionsTable();
	const auto table = script::isle_natives::Table();
	int renamed = 0;
	for (uint32_t number = 0; number < table.size(); ++number)
	{
		const auto& entry = table[number];
		if (entry.baseNumber < 0)
		{
			continue;
		}
		ASSERT_LT(static_cast<size_t>(entry.baseNumber), functions.size());
		auto name = std::string(entry.name);
		std::ranges::replace(name, ' ', '_');
		if (name != functions[entry.baseNumber].name)
		{
			++renamed;
			EXPECT_EQ(name, "IS_SPIRIT_READY") << number;
		}
	}
	EXPECT_EQ(renamed, 1);
}

TEST(IsleNatives, TheGameOfCreatureIsleUsesItsTable)
{
	chlapi::CHLApi isle(edition::Edition::CreatureIsle);
	const auto& functions = isle.GetFunctionsTable();
	ASSERT_EQ(functions.size(), 528u);
	EXPECT_EQ(functions[456].name, "THING_PLAY_ANIM");
	EXPECT_EQ(functions[183].name, "RESTART_MUSIC");
	EXPECT_EQ(functions[183].stackIn, 2);
	// CREATURE_SET_PLAYER takes the player and the creature
	EXPECT_EQ(functions[80].name, "CREATURE_SET_PLAYER");
	EXPECT_EQ(functions[80].stackIn, 2);
	EXPECT_EQ(isle.BaseNumberOf(41), 44u);
	EXPECT_EQ(isle.BaseNumberOf(456), 0u);
	chlapi::CHLApi base;
	EXPECT_EQ(base.GetFunctionsTable().size(), 464u);
	EXPECT_EQ(base.BaseNumberOf(41), 41u);
}

TEST(LandControls, TheBaseGameStartsTheStoryOnItsFirstLand)
{
	const auto controls = new_game_choice::LandControlsOf(edition::Edition::Base);
	EXPECT_EQ(new_game_choice::ControlScriptOf(controls, 1), "LandControlAll");
	EXPECT_FALSE(new_game_choice::ControlScriptOf(controls, 2).has_value());
	EXPECT_FALSE(new_game_choice::ControlScriptOf(controls, 10).has_value());
}

TEST(LandControls, CreatureIsleStartsTheControlOfTheIslandOnLandTen)
{
	const auto controls = new_game_choice::LandControlsOf(edition::Edition::CreatureIsle);
	EXPECT_EQ(new_game_choice::ControlScriptOf(controls, 10), "IsleControl");
	EXPECT_EQ(new_game_choice::ControlScriptOf(controls, 1), "LandControlAll");
	EXPECT_FALSE(new_game_choice::ControlScriptOf(controls, 3).has_value());
}
