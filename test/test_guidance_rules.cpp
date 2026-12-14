/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <functional>
#include <limits>
#include <numbers>
#include <vector>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Help/GuidanceRules.h"

using namespace openblack::guidance;

TEST(GuidanceRules, FirstLandKindsAreTheGamesOwn)
{
	// On the first land only these of the advisors' remarks may be heard
	for (auto kind = static_cast<size_t>(Kind::OurTownAttacked); kind <= static_cast<size_t>(Kind::DestroyBuilding); ++kind)
	{
		const auto k = static_cast<Kind>(kind);
		const bool expected = k == Kind::AttackingTown || k == Kind::CreatureFight || k == Kind::GoodBeingEvil ||
		                      k == Kind::EvilBeingGood || k == Kind::DestroyBuilding;
		EXPECT_EQ(Rule(k).onFirstLand, expected) << kind;
	}
	EXPECT_EQ(Rule(Kind::AnyRemark).leastGap, 100u);
	EXPECT_EQ(Rule(Kind::AttackingTown).helpLevel, 3u);
	EXPECT_EQ(Rule(Kind::DestroyBuilding).leastGap, 1000u);
	EXPECT_EQ(Rule(Kind::GoodBeingEvil).leastGap, 5000u);
	EXPECT_EQ(Rule(Kind::CreatureFight).leastGap, 200u);
}

TEST(GuidanceRules, GapSpreadShrinksByTheCube)
{
	EXPECT_EQ(GapSpread(100, 0.0f), 500u);
	EXPECT_EQ(GapSpread(100, 1.0f), 0u);
	// 1 - 0.125 = 0.875 of 500
	EXPECT_EQ(GapSpread(100, 0.5f), 437u);
	EXPECT_EQ(GapSpread(0, 0.3f), 0u);
}

TEST(GuidanceRules, MayPlayNeedsLevelLandAndWait)
{
	const KindRule rule {.leastGap = 1000, .helpLevel = 3, .onFirstLand = false};
	EXPECT_TRUE(MayPlay(rule, 3, false, 1000, 1001));
	EXPECT_FALSE(MayPlay(rule, 3, false, 1000, 1000));
	EXPECT_FALSE(MayPlay(rule, 2, false, 10, 1001));
	EXPECT_FALSE(MayPlay(rule, 3, true, 10, 1001));
	const KindRule firstLand {.leastGap = 0, .helpLevel = 1, .onFirstLand = true};
	EXPECT_TRUE(MayPlay(firstLand, 1, true, 0, 1));
	// Not on the very turn it was last heard
	EXPECT_FALSE(MayPlay(firstLand, 1, true, 0, 0));
	// The help system off counts as help level 0
	EXPECT_FALSE(MayPlay(firstLand, 0, true, 0, 5));
}

namespace
{
/// Gives the numbers in turn, and counts how many it gave
struct Draws
{
	std::vector<uint32_t> numbers;
	size_t given {0};
	uint32_t operator()() { return numbers.at(given++); }
};
} // namespace

TEST(GuidanceRules, FirstStampNeverBeforeTheFirstTurn)
{
	// The turn is not after the first number: the stamp is the first turn, with one number drawn
	Draws atStart {.numbers = {7}};
	EXPECT_EQ(FirstStamp(0, std::ref(atStart)), 0u);
	EXPECT_EQ(atStart.given, 1u);
	Draws equal {.numbers = {20}};
	EXPECT_EQ(FirstStamp(20, std::ref(equal)), 0u);
	EXPECT_EQ(equal.given, 1u);
}

TEST(GuidanceRules, FirstStampGoesBackByASecondNumber)
{
	// The turn is after the first number: the game draws a second number and goes back by it, not by the first
	Draws later {.numbers = {20, 35}};
	EXPECT_EQ(FirstStamp(500, std::ref(later)), 465u);
	EXPECT_EQ(later.given, 2u);
	// The second number can go back past the first turn, as the game does
	Draws past {.numbers = {3, 40}};
	EXPECT_EQ(FirstStamp(30, std::ref(past)), static_cast<uint32_t>(30 - 40));
	EXPECT_EQ(past.given, 2u);
}

TEST(GuidanceRules, RemarkRowsFollowTheKinds)
{
	EXPECT_EQ(RemarkRow(Kind::OurTownAttacked), 0u);
	EXPECT_EQ(RemarkRow(Kind::AttackingTown), 4u);
	EXPECT_EQ(RemarkRow(Kind::CreatureFight), 12u);
	EXPECT_EQ(RemarkRow(Kind::GoodBeingEvil), 16u);
	EXPECT_EQ(RemarkRow(Kind::EvilBeingGood), 17u);
	EXPECT_EQ(RemarkRow(Kind::DestroyBuilding), 21u);
	EXPECT_FALSE(RemarkRow(Kind::AnyRemark).has_value());
	EXPECT_FALSE(RemarkRow(Kind::OneOff).has_value());
}

TEST(GuidanceRules, RemarkChoicesStopAtTheEndOrOneShortOfAFullRow)
{
	RemarkTexts texts {};
	EXPECT_EQ(RemarkChoices(texts), 0u);
	texts.at(0) = 2361;
	texts.at(1) = 2362;
	texts.at(2) = 2365;
	texts.at(3) = 2017;
	EXPECT_EQ(RemarkChoices(texts), 4u);
	texts.fill(2168);
	EXPECT_EQ(RemarkChoices(texts), 33u);
}

TEST(GuidanceRules, RemarkChoicesByValueHoldTheValueAndTruncate)
{
	// Below 0 or not a number picks the first text only; above 1 counts as 1
	EXPECT_EQ(RemarkChoicesByValue(10, -0.5f), 0);
	EXPECT_EQ(RemarkChoicesByValue(10, std::numeric_limits<float>::quiet_NaN()), 0);
	EXPECT_EQ(RemarkChoicesByValue(10, 3.0f), 10);
	EXPECT_EQ(RemarkChoicesByValue(10, 0.25f), 2);
	EXPECT_EQ(RemarkChoicesByValue(33, 0.0999999f), 3);
	EXPECT_EQ(RemarkChoicesByValue(0, 1.0f), 0);
}

TEST(GuidanceRules, LowOnFoodWarnsFromItsShortage)
{
	EXPECT_FALSE(WarnsLowOnFood(0.9499f));
	EXPECT_TRUE(WarnsLowOnFood(0.95f));
	EXPECT_TRUE(WarnsLowOnFood(0.999f));
	EXPECT_FALSE(WarnsLowOnFood(std::numeric_limits<float>::quiet_NaN()));
	// The value that picks the text is the shortage less 0.9, with the shortage held at 2
	EXPECT_FLOAT_EQ(LowOnFoodValue(0.95f), 0.95f - 0.9f);
	EXPECT_FLOAT_EQ(LowOnFoodValue(5.0f), 2.0f - 0.9f);
}

TEST(GuidanceRules, LowOnWoodWarnsFromItsShortage)
{
	EXPECT_FALSE(WarnsLowOnWood(0.9499f));
	EXPECT_TRUE(WarnsLowOnWood(0.95f));
	EXPECT_TRUE(WarnsLowOnWood(3.5f));
	EXPECT_FALSE(WarnsLowOnWood(std::numeric_limits<float>::quiet_NaN()));
	// The value that picks the text is the shortage less 1, with the shortage held at 2
	EXPECT_FLOAT_EQ(LowOnWoodValue(0.95f), 0.95f - 1.0f);
	EXPECT_FLOAT_EQ(LowOnWoodValue(1.5f), 0.5f);
	EXPECT_FLOAT_EQ(LowOnWoodValue(5.0f), 1.0f);
}

TEST(GuidanceRules, TheCreatureOfThePlayerHereAttackingATownIsRemarkedOn)
{
	const CreatureAttackFacts ours {.creatureOwner = openblack::PlayerNames::PLAYER_ONE,
	                                .here = openblack::PlayerNames::PLAYER_ONE};
	EXPECT_TRUE(CreatureAttackRemarked(ours));
	// The scripts can stop the remark
	auto quiet = ours;
	quiet.remarksOn = false;
	EXPECT_FALSE(CreatureAttackRemarked(quiet));
	// A creature of no player, or of another player, is not remarked on
	auto noPlayer = ours;
	noPlayer.creatureOwner = std::nullopt;
	EXPECT_FALSE(CreatureAttackRemarked(noPlayer));
	auto other = ours;
	other.creatureOwner = openblack::PlayerNames::PLAYER_TWO;
	EXPECT_FALSE(CreatureAttackRemarked(other));
	// The creature of the town's own player is not remarked on
	auto ownTown = ours;
	ownTown.townOwnersCreature = true;
	EXPECT_FALSE(CreatureAttackRemarked(ownTown));
}

TEST(GuidanceRules, AnotherPlayerAttackingATownOfThePlayerHereIsRemarkedOn)
{
	const OurTownAttackFacts ours {.townOwner = openblack::PlayerNames::PLAYER_ONE,
	                               .causedBy = openblack::PlayerNames::PLAYER_TWO,
	                               .here = openblack::PlayerNames::PLAYER_ONE,
	                               .hasPeople = true};
	EXPECT_TRUE(OurTownAttackAsks(ours));
	// The neutral player counts as another player
	auto neutral = ours;
	neutral.causedBy = openblack::PlayerNames::NEUTRAL;
	EXPECT_TRUE(OurTownAttackAsks(neutral));
	// Harm that no player caused, or that the player here caused, is not an attack on the town
	auto nobody = ours;
	nobody.causedBy = std::nullopt;
	EXPECT_FALSE(OurTownAttackAsks(nobody));
	auto self = ours;
	self.causedBy = openblack::PlayerNames::PLAYER_ONE;
	EXPECT_FALSE(OurTownAttackAsks(self));
	// A town of another player, or a town with no people, gives no remark
	auto theirs = ours;
	theirs.townOwner = openblack::PlayerNames::PLAYER_THREE;
	EXPECT_FALSE(OurTownAttackAsks(theirs));
	auto empty = ours;
	empty.hasPeople = false;
	EXPECT_FALSE(OurTownAttackAsks(empty));
	// The aggression of the attacker must be more than 1
	EXPECT_FALSE(OurTownAttackRemarked(1.0f));
	EXPECT_TRUE(OurTownAttackRemarked(1.0001f));
}

TEST(GuidanceRules, VillagersUnhappyOnlyAboveTheThreshold)
{
	EXPECT_FALSE(WarnsVillagersUnhappy(0.5f, 0.5f));
	EXPECT_TRUE(WarnsVillagersUnhappy(0.51f, 0.5f));
	EXPECT_FALSE(WarnsVillagersUnhappy(std::numeric_limits<float>::quiet_NaN(), 0.5f));
}

TEST(GuidanceRules, DriftKeepsMostOfThePast)
{
	EXPECT_FLOAT_EQ(Drift(0.0f, 0.01f), 0.01f);
	EXPECT_FLOAT_EQ(Drift(1.0f, 0.0f), 0.95f);
	EXPECT_FLOAT_EQ(Drift(0.2f, -0.1f), 0.09f);
}

TEST(GuidanceRules, AlignmentRemarks)
{
	constexpr float k_Max = 0.01f;
	// Drift no more than twice a turn's most: nothing
	EXPECT_FALSE(AlignmentRemark(-0.02f, 0.9f, k_Max).has_value());
	// A good player drifting evil
	EXPECT_EQ(AlignmentRemark(-0.03f, 0.5f, k_Max), Kind::GoodBeingEvil);
	// Not good enough yet to be told off
	EXPECT_FALSE(AlignmentRemark(-0.03f, 0.4f, k_Max).has_value());
	// An evil player drifting good
	EXPECT_EQ(AlignmentRemark(0.03f, -0.5f, k_Max), Kind::EvilBeingGood);
	// Going further the same way needs more than 0.75, and picks the remarks the other way round
	EXPECT_FALSE(AlignmentRemark(0.03f, 0.7f, k_Max).has_value());
	EXPECT_EQ(AlignmentRemark(0.03f, 0.8f, k_Max), Kind::VeryEvil);
	EXPECT_EQ(AlignmentRemark(-0.03f, -0.8f, k_Max), Kind::VeryGood);
	// No alignment at all counts as drifting the other way
	EXPECT_FALSE(AlignmentRemark(0.03f, 0.0f, k_Max).has_value());
}

TEST(GuidanceRules, OneOffs)
{
	// Each check says its own remark, with that remark's chance
	EXPECT_EQ(Rule(OneOff::FullMoon).text, 3325u);
	EXPECT_FLOAT_EQ(Rule(OneOff::FullMoon).chance, 0.05f);
	EXPECT_EQ(Rule(OneOff::HandNearby).text, 3326u);
	EXPECT_FLOAT_EQ(Rule(OneOff::HandNearby).chance, 0.1f);
	EXPECT_TRUE(OneOffSaid(0.1f, 0.1f));
	EXPECT_FALSE(OneOffSaid(0.11f, 0.1f));
}

TEST(GuidanceRules, TheAdvisorsWatchTheOtherHandsOnceInTenThousandTurns)
{
	EXPECT_TRUE(HandWatchTurn(0));
	EXPECT_FALSE(HandWatchTurn(1));
	EXPECT_FALSE(HandWatchTurn(9999));
	EXPECT_TRUE(HandWatchTurn(10000));
	EXPECT_TRUE(HandWatchTurn(30000));
	// A hand nearer than 100 metres is near
	EXPECT_TRUE(HandWatches(0.0f));
	EXPECT_TRUE(HandWatches(99.99f));
	EXPECT_FALSE(HandWatches(100.0f));
}

TEST(GuidanceRules, AWarningMeasuresFromTheOriginWhenTheCursorIsOffTheWorld)
{
	const glm::vec3 underCursor(1000.0f, 20.0f, 1500.0f);
	EXPECT_EQ(WarnPoint(underCursor), underCursor);
	// The cursor is not on a point of the world: a town near the origin of the world is near the warn point
	EXPECT_EQ(WarnPoint(std::nullopt), glm::vec3(0.0f));
	// A thing nearer than 300 metres is in reach
	EXPECT_TRUE(InWarnReach(0.0f));
	EXPECT_TRUE(InWarnReach(299.99f));
	EXPECT_FALSE(InWarnReach(300.0f));
}

TEST(GuidanceRules, ClockNight)
{
	EXPECT_TRUE(ClockSaysNight(0, 0));
	EXPECT_TRUE(ClockSaysNight(5, 59));
	EXPECT_FALSE(ClockSaysNight(6, 0));
	EXPECT_FALSE(ClockSaysNight(20, 44));
	EXPECT_TRUE(ClockSaysNight(20, 45));
	EXPECT_TRUE(ClockSaysNight(20, 59));
	EXPECT_FALSE(ClockSaysNight(21, 0));
	EXPECT_FALSE(ClockSaysNight(22, 59));
	EXPECT_TRUE(ClockSaysNight(23, 0));
}

TEST(GuidanceRules, MoonLook)
{
	const float full = std::numbers::pi_v<float>;
	const auto atFull = LookAtMoon(full + 0.1f, true);
	EXPECT_TRUE(atFull.remark);
	EXPECT_EQ(atFull.wait, k_MoonRemarkWait);
	// Not at night by the computer's clock: looked at again later, by the cube of the distance
	const auto day = LookAtMoon(full + 0.1f, false);
	EXPECT_FALSE(day.remark);
	EXPECT_NEAR(day.wait, 12, 1);
	const auto later = LookAtMoon(full + 1.0f, true);
	EXPECT_FALSE(later.remark);
	EXPECT_NEAR(later.wait, 12000, 1);
	// A waxing moon is looked at again at once
	EXPECT_LT(LookAtMoon(full - 1.0f, true).wait, 1);
}

// The advisors warn of the first town of the list in which another player comes nearer than the margin
TEST(GuidanceRules, TheFirstTownOfTheListThatLosesBeliefIsWarnedOf)
{
	constexpr float k_Margin = 0.5f;
	constexpr size_t k_LandPlayers = 8;
	TownBeliefs safe {};
	safe.at(0) = 2.0f;
	safe.at(1) = 1.5f;
	TownBeliefs losing = safe;
	losing.at(1) = 1.6f;
	TownBeliefs toNeutral = safe;
	toNeutral.at(7) = 1.75f;

	// The other player at exactly the margin below: safe
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {safe}, 0, k_LandPlayers, k_Margin), std::nullopt);
	EXPECT_EQ(LosingBeliefTown(std::array {safe, losing, toNeutral}, 0, k_LandPlayers, k_Margin), std::optional<size_t>(1));
	// The neutral player counts as another player
	EXPECT_EQ(LosingBeliefTown(std::array {safe, toNeutral, losing}, 0, k_LandPlayers, k_Margin), std::optional<size_t>(1));
	// The player's own belief does not count against it
	TownBeliefs own {};
	own.at(1) = 2.0f;
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {own}, 1, k_LandPlayers, k_Margin), std::nullopt);
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {losing}, 1, k_LandPlayers, k_Margin), std::optional<size_t>(0));
	EXPECT_EQ(LosingBeliefTown({}, 0, k_LandPlayers, k_Margin), std::nullopt);
}

// On a land the rule looks at the 8 players of a land only. In a game of 32 gods it looks at each player of the game.
TEST(GuidanceRules, TheLaterGodsCountOnlyInAGameThatHasThem)
{
	constexpr float k_Margin = 0.5f;
	constexpr size_t k_LandPlayers = 8;
	constexpr size_t k_GameOf32Gods = 33;
	constexpr size_t k_TwentiethGod = 20;
	TownBeliefs safe {};
	safe.at(0) = 2.0f;
	TownBeliefs toLaterGod = safe;
	toLaterGod.at(k_TwentiethGod) = 1.75f;

	// The place of a later god holds no player on a land, so the result is the same as with 8 places
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {toLaterGod}, 0, k_LandPlayers, k_Margin), std::nullopt);
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {toLaterGod}, 0, k_GameOf32Gods, k_Margin), std::optional<size_t>(0));

	// A later god gets the remark for its own town in a game that has it, and never on a land
	TownBeliefs laterGodsTown {};
	laterGodsTown.at(k_TwentiethGod) = 2.0f;
	laterGodsTown.at(3) = 1.6f;
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {laterGodsTown}, k_TwentiethGod, k_GameOf32Gods, k_Margin),
	          std::optional<size_t>(0));
	laterGodsTown.at(3) = 1.5f;
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {laterGodsTown}, k_TwentiethGod, k_GameOf32Gods, k_Margin),
	          std::nullopt);
	EXPECT_EQ(LosingBeliefTown(std::array<TownBeliefs, 1> {laterGodsTown}, k_TwentiethGod, k_LandPlayers, k_Margin),
	          std::nullopt);
}

// Only the first land of a story played alone keeps most remarks quiet: a skirmish and a network game never do
TEST(GuidanceRules, OnlyTheStorysFirstLandIsQuiet)
{
	EXPECT_TRUE(QuietFirstLand(1, false, false));
	EXPECT_FALSE(QuietFirstLand(0, false, false));
	EXPECT_FALSE(QuietFirstLand(2, false, false));
	EXPECT_FALSE(QuietFirstLand(1, false, true));
	EXPECT_FALSE(QuietFirstLand(1, true, false));
}

TEST(GuidanceRules, ALostTownGivesABadLineAndATakenTownAGoodLine)
{
	using openblack::PlayerNames;
	EXPECT_EQ(TownChangedHandsLine(PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_ONE),
	          Kind::GeneralBad);
	EXPECT_EQ(TownChangedHandsLine(PlayerNames::NEUTRAL, PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_ONE), Kind::GeneralGood);
	// A town that changes hands between two other players gives no line
	EXPECT_FALSE(TownChangedHandsLine(PlayerNames::PLAYER_TWO, PlayerNames::NEUTRAL, PlayerNames::PLAYER_ONE).has_value());
}
