/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <optional>
#include <variant>

#include <gtest/gtest.h>

#include "Help/HelpQuery.h"

using namespace openblack;
using namespace openblack::help_query;
namespace messages = openblack::help_messages;

namespace
{
size_t SetOf(const Answer& answer)
{
	const auto* set = std::get_if<SaySet>(&answer);
	return set != nullptr ? set->set : 0;
}

SayTexts TextsOfAnswer(const Answer& answer)
{
	const auto* say = std::get_if<SayTexts>(&answer);
	return say != nullptr ? *say : SayTexts {.texts = {.first = 0, .last = 0}};
}

Person Believer()
{
	return {.players = true};
}

Thing PersonWith(Person person, Texts texts = {.first = 3015, .last = 3015})
{
	return {.person = person, .texts = texts};
}
} // namespace

TEST(HelpQuery, ScriptControlledPersonFirst)
{
	auto person = Believer();
	person.scriptControlled = true;
	person.dead = true;
	const auto say = TextsOfAnswer(About(PersonWith(person)));
	EXPECT_EQ(say.texts.first, k_ScriptControlledText);
	EXPECT_EQ(say.texts.last, k_ScriptControlledText);
}

TEST(HelpQuery, PeopleStockAnswersInOrder)
{
	auto person = Believer();
	person.dead = true;
	person.child = true;
	EXPECT_EQ(TextsOfAnswer(About(PersonWith(person))).texts.first, k_DeadText);
	person.dead = false;
	person.vagrant = true;
	EXPECT_EQ(SetOf(About(PersonWith(person))), messages::k_Child);
	person.child = false;
	person.players = false;
	EXPECT_EQ(SetOf(About(PersonWith(person))), messages::k_Vagrant);
	person.vagrant = false;
	EXPECT_EQ(SetOf(About(PersonWith(person))), messages::k_NonBeliever);
	person.players = true;
	const auto say = TextsOfAnswer(About(PersonWith(person)));
	EXPECT_EQ(say.texts.first, 3015u);
	EXPECT_EQ(say.script, messages::Script::JustTalkWithText);
}

TEST(HelpQuery, WorkingDiscipleIsToldByItsTexts)
{
	auto person = Believer();
	person.workingDisciple = true;
	person.players = false;
	person.child = true;
	EXPECT_EQ(TextsOfAnswer(About(PersonWith(person, {.first = 3130, .last = 3130}))).texts.first, 3130u);
}

TEST(HelpQuery, OthersWonderAndNoTexts)
{
	EXPECT_EQ(SetOf(About({.othersWonder = true, .texts = {.first = 2829, .last = 2829}})), messages::k_OthersWonder);
	EXPECT_EQ(SetOf(About({})), messages::k_NotInterested);
}

TEST(HelpQuery, TownCentreAndNeeds)
{
	const auto town = TextsOfAnswer(About({.texts = {.first = 2816, .last = 2826}, .role = Role::Town}));
	EXPECT_EQ(town.script, messages::Script::Town);
	EXPECT_EQ(town.texts.last, 2826u);

	const auto need = TextsOfAnswer(
	    About({.texts = {.first = 3083, .last = 3083}, .role = Role::TownNeed, .needText = 3006, .rawDesire = 2.5f}));
	EXPECT_EQ(need.script, messages::Script::TownNeeds);
	ASSERT_TRUE(need.townNeed.has_value());
	EXPECT_EQ(need.townNeed->first, 3006u);
	EXPECT_FLOAT_EQ(need.townNeed->second, 100.0f);

	const auto noTown =
	    TextsOfAnswer(About({.texts = {.first = 3083, .last = 3083}, .role = Role::TownNeed, .needText = 3006}));
	EXPECT_EQ(noTown.texts.first, 3006u);
	EXPECT_EQ(noTown.script, messages::Script::JustTalkWithText);
}

TEST(HelpQuery, Ground)
{
	// The height is kept as a float but compared with the shallow water height as a double, so 0.15f is just above it
	EXPECT_EQ(SetOf(AboutGround({.hasPoint = true, .altitude = 0.15f, .onLand = true})), messages::k_NotInterested);
	EXPECT_EQ(SetOf(AboutGround({})), messages::k_NotInterested);
	EXPECT_EQ(TextsOfAnswer(AboutGround({.hasPoint = true, .fishFarm = true, .altitude = 0.0f, .onLand = true})).texts.first,
	          k_FishFarmText);
	EXPECT_EQ(TextsOfAnswer(AboutGround({.hasPoint = true, .altitude = 0.1f, .onLand = true})).texts.first, k_ShallowWaterText);
	// Off the land's blocks low ground is told by its material
	EXPECT_EQ(
	    TextsOfAnswer(AboutGround({.hasPoint = true, .altitude = 0.0f, .material = {.first = 2948, .last = 2948}})).texts.first,
	    2948u);
	EXPECT_EQ(TextsOfAnswer(
	              AboutGround({.hasPoint = true, .altitude = 5.0f, .onLand = true, .material = {.first = 2961, .last = 2961}}))
	              .texts.first,
	          2961u);
	EXPECT_EQ(SetOf(AboutGround({.hasPoint = true, .altitude = 5.0f, .onLand = true})), messages::k_NotInterested);
}

TEST(HelpQuery, CreatureIsleDoesNotSayWhatTheGroundIsMadeOf)
{
	const auto isle = help_numbers::NumbersOf(edition::Edition::CreatureIsle);
	const help_query::Ground grass {
	    .hasPoint = true, .altitude = 5.0f, .onLand = true, .material = {.first = 2961, .last = 2961}};
	EXPECT_EQ(SetOf(AboutGround(grass, isle)), messages::k_NotInterested);
	EXPECT_EQ(TextsOfAnswer(AboutGround(grass, help_numbers::NumbersOf(edition::Edition::Base))).texts.first, 2961u);
	// The shallow water keeps its text, with the number of the file of Creature Isle
	EXPECT_EQ(TextsOfAnswer(AboutGround({.hasPoint = true, .altitude = 0.1f, .onLand = true}, isle)).texts.first, 2957u);
}

TEST(HelpQuery, VillagerTexts)
{
	const Texts kind {.first = 2767, .last = 2767};
	EXPECT_EQ(VillagerTexts(3024, VillagerDisciple::Farmer, kind).first, 3024u);
	EXPECT_EQ(VillagerTexts(0, VillagerDisciple::Farmer, kind).first, 3130u);
	EXPECT_EQ(VillagerTexts(0, VillagerDisciple::Missionary, kind).first, 3136u);
	EXPECT_EQ(VillagerTexts(0, VillagerDisciple::Craftsman, kind).first, 3129u);
	EXPECT_EQ(VillagerTexts(0, VillagerDisciple::Trader, kind).first, 2770u);
	EXPECT_EQ(VillagerTexts(0, VillagerDisciple::Worship, kind).first, 2767u);
	EXPECT_EQ(VillagerTexts(0, std::nullopt, kind).first, 2767u);
}

TEST(HelpQuery, CreatureTexts)
{
	EXPECT_EQ(CreatureTexts({.first = 3096, .last = 3096}, 2, true).first, 3096u);
	const auto others = CreatureTexts({.first = 3096, .last = 3096}, 2, false);
	EXPECT_EQ(others.first, 3097u);
	EXPECT_EQ(others.last, 3097u);
	EXPECT_EQ(CreatureTexts({.first = 2425, .last = 2425}, 13, false).first, 2425u);
	EXPECT_EQ(CreatureTexts({.first = 3092, .last = 3092}, 12, false).first, 3092u);
}

// In Creature Isle, the rhinoceros has one text for all players, and the chimp has two texts
TEST(HelpQuery, CreatureTextsOfCreatureIsle)
{
	const auto numbers = openblack::help_numbers::NumbersOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_EQ(CreatureTexts({.first = 3100, .last = 3100}, 12, false, numbers).first, 3101u);
	EXPECT_EQ(CreatureTexts({.first = 2429, .last = 2429}, 13, false, numbers).first, 2429u);
	EXPECT_EQ(CreatureTexts({.first = 3126, .last = 3126}, 15, false, numbers).first, 3126u);
	EXPECT_EQ(CreatureTexts({.first = 3126, .last = 3126}, 15, false).first, 3127u);
}

// In Creature Isle, the player's tyke and a female creature have texts of their own
TEST(HelpQuery, TheTykeAndTheFemaleCreatureHaveTheirOwnTexts)
{
	EXPECT_FALSE(OwnCreatureTexts(false, false).has_value());
	EXPECT_EQ(OwnCreatureTexts(true, false)->first, 8762u);
	EXPECT_EQ(OwnCreatureTexts(false, true)->first, 8763u);
	EXPECT_EQ(OwnCreatureTexts(false, true)->last, 8763u);
	EXPECT_EQ(OwnCreatureTexts(true, true)->first, 8762u);
}

TEST(HelpQuery, FeaturePileAndSeedTexts)
{
	EXPECT_EQ(FeatureTexts(FeatureInfo::ArkDryDock, 1.0f, {.first = 1, .last = 1}).first, 2865u);
	EXPECT_EQ(FeatureTexts(FeatureInfo::ArkDryDock, 0.5f, {.first = 1, .last = 1}).first, 1u);
	EXPECT_EQ(FoodPileTexts(false, {.first = 2870, .last = 2870}).first, k_FoodPileText);
	EXPECT_EQ(FoodPileTexts(true, {.first = 2870, .last = 2870}).first, 2870u);
	const auto seed = SeedTexts({.first = 2711, .last = 0}, {.first = 5961, .last = 5961});
	EXPECT_EQ(seed.first, 2711u);
	EXPECT_EQ(seed.last, 5961u);
}

TEST(HelpQuery, LeashTextsAreTheirToolTips)
{
	// The leashes of aggression, compassion and learning tell their tooltips' texts
	const auto aggression = LeashTexts(85);
	EXPECT_EQ(aggression.first, 0xEC8u);
	EXPECT_EQ(aggression.last, 0xEC8u);
	EXPECT_EQ(LeashTexts(86).first, 0xEC9u);
	EXPECT_EQ(LeashTexts(87).last, 0xECAu);
	// A leash's answer is said as it is, not as a set
	const help_query::Thing leash {.texts = LeashTexts(87)};
	const auto answer = About(leash);
	ASSERT_TRUE(std::holds_alternative<SayTexts>(answer));
	EXPECT_EQ(std::get<SayTexts>(answer).texts.first, 0xECAu);
}

TEST(HelpQuery, InsideTheTempleOnlyAMousePressOfTheHelpKeyAsks)
{
	EXPECT_TRUE(help_query::HelpPressAsks(false, false));
	EXPECT_TRUE(help_query::HelpPressAsks(false, true));
	EXPECT_FALSE(help_query::HelpPressAsks(true, false));
	EXPECT_TRUE(help_query::HelpPressAsks(true, true));
}

TEST(HelpQuery, TheHeldThingComesFirstThenTheThingUnderTheHandThenTheGround)
{
	const auto both = help_query::TargetOf<int, float>(1, 2, 3.0f, false);
	EXPECT_EQ(both.thing, 1);
	EXPECT_EQ(both.ground, 3.0f);
	const auto under = help_query::TargetOf<int, float>(std::nullopt, 2, 3.0f, false);
	EXPECT_EQ(under.thing, 2);
}

TEST(HelpQuery, InsideTheTempleTheHandIsOverNothing)
{
	const auto empty = help_query::TargetOf<int, float>(std::nullopt, 2, 3.0f, true);
	EXPECT_FALSE(empty.thing.has_value());
	EXPECT_FALSE(empty.ground.has_value());
	EXPECT_EQ(SetOf(help_query::AboutGround({})), messages::k_NotInterested);
	const auto held = help_query::TargetOf<int, float>(1, 2, 3.0f, true);
	EXPECT_EQ(held.thing, 1);
	EXPECT_FALSE(held.ground.has_value());
}
