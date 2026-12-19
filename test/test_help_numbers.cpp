/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>

#include <gtest/gtest.h>

#include "Creature/CreatureHelp.h"
#include "Gui/WorldToolTipRules.h"
#include "Help/HelpMessages.h"
#include "Help/HelpNumbers.h"
#include "Help/HelpQuery.h"

using namespace openblack;
using namespace openblack::help_numbers;

namespace
{
const Numbers k_Base = NumbersOf(edition::Edition::Base);
const Numbers k_Isle = NumbersOf(edition::Edition::CreatureIsle);

/// The moves of a test text file. The test does not use the data of a game.
constexpr std::array<Move, 3> k_FakeMoves {{
    {.from = 0, .by = 0},
    {.from = 10, .by = 5},
    {.from = 20, .by = -15},
}};
constexpr std::array<LaterTexts, 1> k_FakeLater {{{.baseFirst = 30, .fromParameter = 2, .first = 100}}};
constexpr Numbers k_Fake {.moves = k_FakeMoves, .later = k_FakeLater};
} // namespace

TEST(HelpNumbers, TheBaseGameMovesNoNumber)
{
	for (const uint32_t text : {0u, 1u, 944u, 945u, 1046u, 3699u, 6660u, 6973u, 9000u})
	{
		EXPECT_EQ(FromBase(text, k_Base), text);
	}
	EXPECT_EQ(FromBaseRange(1046, 17, k_Base), 1063u);
}

TEST(HelpNumbers, EachMoveAppliesFromItsFirstTextToTheNextMove)
{
	EXPECT_EQ(FromBase(9, k_Fake), 9u);
	EXPECT_EQ(FromBase(10, k_Fake), 15u);
	EXPECT_EQ(FromBase(19, k_Fake), 24u);
	EXPECT_EQ(FromBase(20, k_Fake), 5u);
	EXPECT_EQ(FromBase(40, k_Fake), 25u);
}

TEST(HelpNumbers, ALaterParameterTakesTheLaterTexts)
{
	EXPECT_EQ(FromBaseRange(30, 1, k_Fake), 16u);
	EXPECT_EQ(FromBaseRange(30, 2, k_Fake), 102u);
	EXPECT_EQ(FromBaseRange(31, 2, k_Fake), 18u);
}

TEST(HelpNumbers, CreatureIsleMovesTheTextsOfTheBaseGame)
{
	// The texts before the first new text keep their numbers
	EXPECT_EQ(FromBase(944, k_Isle), 944u);
	// HELP_TEXT_CREATURE_RECEIVED_SPELL_01, HELP_TEXT_TOOLTIP_01, HELP_TEXT_STATE_INFO_LIFE
	EXPECT_EQ(FromBase(1046, k_Isle), 1050u);
	EXPECT_EQ(FromBase(3699, k_Isle), 3707u);
	EXPECT_EQ(FromBase(6111, k_Isle), 6136u);
	// Creature Isle puts the tooltips 154 to 160 after the tooltip 153
	EXPECT_EQ(FromBase(6660, k_Isle), FromBase(3699 + 152, k_Isle) + 1);
	EXPECT_EQ(FromBase(6691, k_Isle), FromBase(3699 + 152, k_Isle) + 7);
	// The last text of the base game
	EXPECT_EQ(FromBase(6973, k_Isle), 6991u);
}

TEST(HelpNumbers, CreatureIsleTellsOfItsTwoNewCreatureSpells)
{
	using creature_help::Kind;
	// The 16 spells of the base game move by 4. The spells 17 and 18 have the texts at the end of the file.
	EXPECT_EQ(creature_help::Text(Kind::ReceivedSpell, 0, std::nullopt, k_Isle), 1050u);
	EXPECT_EQ(creature_help::Text(Kind::ReceivedSpell, 15, std::nullopt, k_Isle), 1065u);
	EXPECT_EQ(creature_help::Text(Kind::ReceivedSpell, 16, std::nullopt, k_Isle), 8811u);
	EXPECT_EQ(creature_help::Text(Kind::ReceivedSpell, 17, std::nullopt, k_Isle), 8812u);
	EXPECT_EQ(creature_help::Text(Kind::FinishedReceivingSpell, 15, std::nullopt, k_Isle), 1081u);
	EXPECT_EQ(creature_help::Text(Kind::FinishedReceivingSpell, 16, std::nullopt, k_Isle), 8813u);
	EXPECT_EQ(creature_help::Text(Kind::FinishedReceivingSpell, 17, std::nullopt, k_Isle), 8814u);
	// The text of a miracle comes from the info file of the edition, so it does not move
	EXPECT_EQ(creature_help::Text(Kind::LessonMagicAction, 3, 2000u, k_Isle), 2000u);
	// The base game keeps its numbers
	EXPECT_EQ(creature_help::Text(Kind::ReceivedSpell, 5, std::nullopt, k_Base), 1051u);
}

TEST(HelpNumbers, TheHelpSetsOfCreatureIsleAgreeWithTheMoves)
{
	// The program of Creature Isle has its own table of the sets. Apart from its own banter, each set says the texts of
	// the base game at their numbers in the file of Creature Isle.
	const auto base = help_messages::SetsOf(edition::Edition::Base);
	const auto isle = help_messages::SetsOf(edition::Edition::CreatureIsle);
	for (size_t set = 16; set < help_messages::k_SetCount; ++set)
	{
		EXPECT_EQ(isle[set].first, FromBase(base[set].first, k_Isle)) << set;
		EXPECT_EQ(isle[set].last, FromBase(base[set].last, k_Isle)) << set;
	}
}

TEST(HelpNumbers, TheHelpKeyAndTheToolTipsUseTheNumbersOfTheEdition)
{
	const help_query::Ground water {.hasPoint = true, .fishFarm = true};
	const auto answer = help_query::AboutGround(water, k_Isle);
	ASSERT_TRUE(std::holds_alternative<help_query::SayTexts>(answer));
	// HELP_TEXT_QUESTION_FISH_FARM_01
	EXPECT_EQ(std::get<help_query::SayTexts>(answer).texts.first, 2858u);
	EXPECT_EQ(help_query::TempleEntranceTexts(k_Isle).first, 2004u);
	// The info file of Creature Isle gives the tooltip of a miracle in the numbers of its own text file
	const auto first = FromBase(gui::world_tooltip::k_FirstToolTipText, k_Isle);
	EXPECT_EQ(gui::world_tooltip::ToolTipOfText(3707 + 12, first), 12u);
	EXPECT_EQ(gui::world_tooltip::ToolTipOfText(3699 + 12), 12u);
}
