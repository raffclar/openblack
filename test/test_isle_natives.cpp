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
#include <limits>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "CHLApi.h"
#include "ScriptHeaders/IsleNatives.h"
#include "ScriptHeaders/IslePlayAnimRules.h"
#include "ScriptHeaders/IsleScriptMarkRules.h"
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
	// The speaker of the text is on the top of the stack, and the form of Creature Isle uses it
	EXPECT_EQ(table[13].name, "RUN_TEXT");
	EXPECT_EQ(table[13].rule, Rule::Changed);
	EXPECT_EQ(table[13].arguments, 4);
	EXPECT_EQ(script::isle_natives::BaseNumberOf(table, 13), 13u);
	// The teach of an action has its own work, with the share of the sightings on the top of the stack
	EXPECT_EQ(table[68].name, "CREATURE_SET_KNOWS_ACTION");
	EXPECT_EQ(table[68].rule, Rule::Changed);
	EXPECT_EQ(table[68].arguments, 5);
	// The forced animation is a number of the animation pack of Creature Isle
	EXPECT_EQ(table[65].name, "OVERRIDE_STATE_ANIMATION");
	EXPECT_EQ(table[65].rule, Rule::Changed);
	EXPECT_EQ(table[65].arguments, 2);
	// The script tells if the new creature is a dumb creature, with the value on the top of the stack
	EXPECT_EQ(table[66].name, "CREATURE_CREATE_RELATIVE_TO_CREATURE");
	EXPECT_EQ(table[66].rule, Rule::Changed);
	EXPECT_EQ(table[66].arguments, 7);
	// A move to a place takes the rules of Creature Isle
	EXPECT_EQ(table[21].name, "SET_POSITION");
	EXPECT_EQ(table[21].rule, Rule::Changed);
	// A villager that turns to a point draws its new heading at once
	EXPECT_EQ(table[31].name, "SET_FOCUS");
	EXPECT_EQ(table[31].rule, Rule::Changed);
	// A script can also set a lantern active
	EXPECT_EQ(table[248].name, "SET_ACTIVE");
	EXPECT_EQ(table[248].rule, Rule::Changed);
	EXPECT_EQ(table[248].arguments, 2);
	// The records of a challenge take the challenge in another place among the values
	EXPECT_EQ(table[54].name, "SNAPSHOT");
	EXPECT_EQ(table[54].rule, Rule::Changed);
	EXPECT_EQ(table[231].name, "UPDATE SNAPSHOT");
	EXPECT_EQ(table[231].rule, Rule::Changed);
	EXPECT_EQ(table[344].name, "UPDATE SNAPSHOT_PICTURE");
	EXPECT_EQ(table[344].rule, Rule::Changed);
	// In Creature Isle, the fourth argument raises a plinth of the dojo
	EXPECT_EQ(table[342].name, "THING_JC_SPECIAL");
	EXPECT_EQ(table[342].arguments, 4);
	EXPECT_EQ(table[342].rule, Rule::Changed);
	// In Creature Isle, the specials 20 to 32 play the boat films of the missionaries and more
	EXPECT_EQ(table[319].name, "PLAY_JC_SPECIAL");
	EXPECT_EQ(table[319].baseNumber, 326);
	EXPECT_EQ(table[319].rule, Rule::Changed);
	// A creature in a fight answers by its fight, and a creature that looks for ever has played
	EXPECT_EQ(table[61].name, "PLAYED");
	EXPECT_EQ(table[61].rule, Rule::Changed);
	EXPECT_EQ(script::isle_natives::BaseNumberOf(table, 61), 64u);
	// In Creature Isle, a queued miracle or step replaces the queued moves
	EXPECT_EQ(table[386].name, "SET_CREATURE_QUEUE_FIGHT_SPELL");
	EXPECT_EQ(table[386].rule, Rule::Changed);
	EXPECT_EQ(table[386].arguments, 2);
	EXPECT_EQ(table[387].name, "SET_CREATURE_QUEUE_FIGHT_STEP");
	EXPECT_EQ(table[387].rule, Rule::Changed);
	EXPECT_EQ(table[387].arguments, 2);
	EXPECT_EQ(table[490].name, "IN_WIDESCREEN");
	EXPECT_EQ(table[490].results, 1);
	EXPECT_EQ(table[490].rule, Rule::New);
	// The cast of a miracle takes one more value on the top of the stack
	EXPECT_EQ(table[188].name, "SPELL_AT_THING");
	EXPECT_EQ(table[188].arguments, 9);
	EXPECT_EQ(table[188].rule, Rule::Changed);
	EXPECT_EQ(table[189].name, "SPELL_AT_POS");
	EXPECT_EQ(table[189].arguments, 11);
	EXPECT_EQ(table[189].rule, Rule::Changed);
	EXPECT_EQ(table[489].name, "MOUSE_DOWN");
	EXPECT_EQ(table[489].arguments, 1);
	EXPECT_EQ(table[489].results, 1);
	EXPECT_EQ(table[483].name, "GET_CREATURE_SPELL_SKILL");
	EXPECT_EQ(table[483].arguments, 2);
	EXPECT_EQ(table[500].name, "SET_OBJECT_LIGHTBULB");
	EXPECT_EQ(table[500].arguments, 2);
	EXPECT_EQ(table[464].name, "SET_CREATURE_DISTANCE_FROM_HOME");
	EXPECT_EQ(table[464].arguments, 2);
	EXPECT_EQ(table[496].name, "SET_OBJECT_TATTOO");
	EXPECT_EQ(table[496].arguments, 3);
	EXPECT_EQ(table[498].name, "CAN_BE_LEASHED");
	EXPECT_EQ(table[498].arguments, 2);
	// The object is on the top of the stack, and the flag is under it
	// The object is on the top of the stack, and the navigation switch is under it
	EXPECT_EQ(table[479].name, "SET_OBJECT_NAVIGATION");
	EXPECT_EQ(table[479].arguments, 2);
	EXPECT_EQ(table[479].results, 0u);
	EXPECT_EQ(table[524].name, "ENABLE_OBJECT_IMMUNE_TO_SPELLS");
	EXPECT_EQ(table[524].arguments, 2);
	EXPECT_EQ(table[525].name, "IS_OBJECT_IMMUNE_TO_SPELLS");
	EXPECT_EQ(table[525].arguments, 1);
	EXPECT_EQ(table[525].results, 1u);
	EXPECT_EQ(table[484].name, "GET_CREATURE_KNOWS_ACTION");
	EXPECT_EQ(table[484].arguments, 2);
	EXPECT_EQ(table[484].results, 1u);
	EXPECT_EQ(table[473].name, "SET_CREATURE_MASTER");
	EXPECT_EQ(table[473].arguments, 2);
	EXPECT_EQ(table[510].name, "CREATURE_CAN_LEARN");
	EXPECT_EQ(table[510].arguments, 3);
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
	// The new and changed functions that openblack does are not the stand-in that gives zeros
	EXPECT_EQ(functions[189].stackIn, 11);
	EXPECT_EQ(functions[188].stackIn, 9);
	EXPECT_EQ(isle.BaseNumberOf(41), 44u);
	EXPECT_EQ(isle.BaseNumberOf(456), 0u);
	chlapi::CHLApi base;
	EXPECT_EQ(base.GetFunctionsTable().size(), 464u);
	EXPECT_EQ(base.BaseNumberOf(41), 41u);
}

TEST(IsleNatives, TheTableTellsWhichFunctionsTakeControl)
{
	// Each function in the list is a new function of Creature Isle
	const auto table = script::isle_natives::Table();
	for (const auto number : script::isle_natives::NewFunctionsThatTakeControl())
	{
		ASSERT_LT(number, table.size());
		EXPECT_EQ(table[number].rule, Rule::New) << number;
	}
	const chlapi::CHLApi isle(edition::Edition::CreatureIsle);
	// The new functions with the flag of the table
	EXPECT_TRUE(isle.TakesControl(456));
	EXPECT_TRUE(isle.TakesControl(457));
	EXPECT_TRUE(isle.TakesControl(488));
	EXPECT_FALSE(isle.TakesControl(509));
	// The functions of the base game take control as in the base game: SET_SCRIPT_STATE and MOVE_GAME_THING do
	EXPECT_TRUE(isle.TakesControl(17));
	EXPECT_TRUE(isle.TakesControl(30));
	EXPECT_FALSE(isle.TakesControl(41));
	EXPECT_FALSE(isle.TakesControl(600));
	const chlapi::CHLApi base;
	EXPECT_TRUE(base.TakesControl(17));
	EXPECT_TRUE(base.TakesControl(33));
	EXPECT_FALSE(base.TakesControl(30));
	EXPECT_FALSE(base.TakesControl(456));
}

TEST(IslePlayAnim, AVillagerGetsTheIntegerOfTheNumberWithNoSign)
{
	namespace rules = script::isle_play_anim;
	EXPECT_EQ(rules::PlaysOf(1.0f), 1u);
	EXPECT_EQ(rules::PlaysOf(2.9f), 2u);
	EXPECT_EQ(rules::PlaysOf(2000.0f), 2000u);
	EXPECT_EQ(rules::PlaysOf(0.5f), 0u);
	EXPECT_EQ(rules::PlaysOf(-0.5f), 0u);
	// -1 asks for plays that do not end
	EXPECT_EQ(rules::PlaysOf(-1.0f), 0xFFFFFFFFu);
	EXPECT_EQ(rules::PlaysOf(-11.0f), static_cast<uint32_t>(-11));
	EXPECT_EQ(rules::PlaysOf(3.0e9f), rules::k_IntegerIndefinite);
	EXPECT_EQ(rules::PlaysOf(std::numeric_limits<float>::quiet_NaN()), rules::k_IntegerIndefinite);
}

TEST(IslePlayAnim, ACreatureGetsThirtyPlaysForANumberOutOfItsRange)
{
	namespace rules = script::isle_play_anim;
	EXPECT_EQ(rules::CreaturePlaysOf(1.0f), 1u);
	EXPECT_EQ(rules::CreaturePlaysOf(0.0f), 0u);
	EXPECT_EQ(rules::CreaturePlaysOf(20.0f), 20u);
	EXPECT_EQ(rules::CreaturePlaysOf(30.9f), 30u);
	EXPECT_EQ(rules::CreaturePlaysOf(31.0f), 30u);
	EXPECT_EQ(rules::CreaturePlaysOf(2000.0f), 30u);
	EXPECT_EQ(rules::CreaturePlaysOf(-1.0f), 30u);
	EXPECT_EQ(rules::CreaturePlaysOf(-0.5f), 30u);
	EXPECT_EQ(rules::CreaturePlaysOf(std::numeric_limits<float>::quiet_NaN()), 30u);
}

TEST(IslePlayAnim, ACreatureInAGroupComparesTheIntegerWithNoSign)
{
	namespace rules = script::isle_play_anim;
	EXPECT_EQ(rules::GroupCreaturePlaysOf(rules::PlaysOf(-0.5f)), 0u);
	EXPECT_EQ(rules::GroupCreaturePlaysOf(rules::PlaysOf(-1.0f)), 30u);
	EXPECT_EQ(rules::GroupCreaturePlaysOf(30), 30u);
	EXPECT_EQ(rules::GroupCreaturePlaysOf(31), 30u);
	EXPECT_EQ(rules::GroupCreaturePlaysOf(5), 5u);
}

TEST(IslePlayAnim, OnlyAThingThatIsNotLivingOrThatDrownsGivesTheMessage)
{
	namespace rules = script::isle_play_anim;
	EXPECT_FALSE(rules::GivesNotLivingMessage(true, false));
	EXPECT_TRUE(rules::GivesNotLivingMessage(true, true));
	EXPECT_TRUE(rules::GivesNotLivingMessage(false, false));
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

TEST(IsleNatives, EachTypeOfSpecialTattooHasItsBit)
{
	using script::isle_marks::TattooBitOf;
	// The Brotherhood and the super gods have the same bit
	EXPECT_EQ(TattooBitOf(1), script::isle_marks::k_BrotherhoodBit);
	EXPECT_EQ(TattooBitOf(2), script::isle_marks::k_BrotherhoodBit);
	EXPECT_EQ(TattooBitOf(3), script::isle_marks::k_FighterBit);
	EXPECT_EQ(TattooBitOf(4), script::isle_marks::k_FighterAlwaysBit);
	EXPECT_FALSE(TattooBitOf(0).has_value());
	EXPECT_FALSE(TattooBitOf(5).has_value());
	EXPECT_FALSE(TattooBitOf(-1).has_value());
}

TEST(IsleNatives, ATattooSetsOrClearsOnlyItsBit)
{
	using script::isle_marks::WithTattoo;
	EXPECT_EQ(WithTattoo(0x00, 0x04, true), 0x04);
	EXPECT_EQ(WithTattoo(0x83, 0x04, true), 0x87);
	EXPECT_EQ(WithTattoo(0x87, 0x02, false), 0x85);
	EXPECT_EQ(WithTattoo(0x00, 0x01, false), 0x00);
}

TEST(IsleNatives, TheDistanceFromHomeIsCutToAWholeNumberTowardsZero)
{
	using script::isle_marks::WholeDistance;
	EXPECT_EQ(WholeDistance(12.7f), 12.0f);
	EXPECT_EQ(WholeDistance(-12.7f), -12.0f);
	EXPECT_EQ(WholeDistance(350.0f), 350.0f);
}

TEST(IsleNatives, ATykeGoesToTheLastStageOfTheBaseGame)
{
	EXPECT_EQ(script::isle_marks::k_TykeStage, 13u);
}
