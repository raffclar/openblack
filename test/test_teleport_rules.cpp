/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <array>

#include <gtest/gtest.h>

#include "Common/GUtilsDistance.h"
#include "Creature/CreatureRoute.h"
#include "Magic/TeleportRules.h"

using namespace openblack::magic::teleport;

TEST(TeleportRules, FastDistanceIsTheLongerSidePlusHalfTheShorter)
{
	// 10 m across and 4 m up the land: 10 + 2 in fixed point
	const auto d = FastDistance({0.0f, 0.0f, 0.0f}, {10.0f, 50.0f, 4.0f});
	EXPECT_EQ(d, 65536 + (26214 >> 1));
	EXPECT_EQ(FastDistance({0.0f, 0.0f, 0.0f}, {-4.0f, 0.0f, 10.0f}), d);
	EXPECT_EQ(FastDistance({1.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 1.0f}), 0);
}

TEST(TeleportRules, DetourMustBeAFifthShorterThanTheWalk)
{
	const glm::vec3 traveller {0.0f, 0.0f, 0.0f};
	const glm::vec3 destination {100.0f, 0.0f, 0.0f};
	// 10 to the stone and 10 from the other: 24 with the fifth more, well under 100
	EXPECT_TRUE(IsWorthTheDetour(traveller, destination, {10.0f, 0.0f, 0.0f}, {90.0f, 0.0f, 0.0f}));
	// 40 and 45: 102 with the fifth more, over 100
	EXPECT_FALSE(IsWorthTheDetour(traveller, destination, {40.0f, 0.0f, 0.0f}, {55.0f, 0.0f, 0.0f}));
}

TEST(TeleportRules, ReactsOnlyThroughAnotherStone)
{
	const std::array stones {glm::vec3 {5.0f, 0.0f, 0.0f}, glm::vec3 {95.0f, 0.0f, 0.0f}};
	EXPECT_TRUE(ShouldReact({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, stones, 0));
	// Alone, a stone leads nowhere
	EXPECT_FALSE(ShouldReact({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, std::span(stones).first(1), 0));
	// Going the other way the stones don't help
	EXPECT_FALSE(ShouldReact({0.0f, 0.0f, 0.0f}, {-100.0f, 0.0f, 0.0f}, stones, 0));
}

TEST(TeleportRules, ChoosesTheStoneNearestTheDestination)
{
	const std::array stones {glm::vec3 {0.0f, 0.0f, 0.0f}, glm::vec3 {60.0f, 0.0f, 0.0f}, glm::vec3 {90.0f, 0.0f, 0.0f}};
	const auto jump = ChooseTarget({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, stones, 0, false);
	ASSERT_TRUE(jump.has_value());
	EXPECT_EQ(jump->stone, 2u);
	// Measured as the game measures it, a little long
	const auto metres = [](int32_t units) {
		return openblack::gutils::ConvertWholeDistanceToMeters(openblack::gutils::Hypotenuse(units, 0));
	};
	EXPECT_FLOAT_EQ(jump->saving, metres(655360) - metres(65536));
	EXPECT_NEAR(jump->saving, 90.0f, 0.1f);
}

TEST(TeleportRules, OnlyAForcedJumpGoesBackwards)
{
	const std::array stones {glm::vec3 {0.0f, 0.0f, 0.0f}, glm::vec3 {-50.0f, 0.0f, 0.0f}};
	EXPECT_FALSE(ChooseTarget({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, stones, 0, false).has_value());
	const auto forced = ChooseTarget({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, stones, 0, true);
	ASSERT_TRUE(forced.has_value());
	EXPECT_EQ(forced->stone, 1u);
	EXPECT_NEAR(forced->saving, -50.0f, 0.1f);
}

TEST(TeleportRules, EqualStonesKeepTheFirst)
{
	// Stones come newest first: of two as good, the newer
	const std::array stones {glm::vec3 {0.0f, 0.0f, 0.0f}, glm::vec3 {100.0f, 0.0f, 10.0f}, glm::vec3 {100.0f, 0.0f, -10.0f}};
	const auto jump = ChooseTarget({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, stones, 0, false);
	ASSERT_TRUE(jump.has_value());
	EXPECT_EQ(jump->stone, 1u);
}

TEST(TeleportRules, UsefulJumpsGiveBackPrayerPower)
{
	EXPECT_FLOAT_EQ(JumpCost(100.0f, 200.0f), -20.0f);
	EXPECT_FLOAT_EQ(JumpCost(-50.0f, 200.0f), 10.0f);
}

TEST(TeleportRules, NoStoneNextToSomethingFixed)
{
	const std::array fixed {glm::vec3 {10.0f, 0.0f, 0.0f}};
	EXPECT_FALSE(CanPlaceStone({5.0f, 0.0f, 0.0f}, fixed));
	EXPECT_TRUE(CanPlaceStone({3.9f, 0.0f, 0.0f}, fixed));
	EXPECT_TRUE(CanPlaceStone({5.0f, 0.0f, 0.0f}, {}));
}

TEST(TeleportRules, AThingJustBeyondTheStonesReachLetsTheStoneBePut)
{
	// Nearer than six metres keeps the stone off; farther lets it be put
	const std::array fixed {glm::vec3 {10.0f, 3.0f, 20.0f}};
	EXPECT_TRUE(CanPlaceStone({16.1f, 0.0f, 20.0f}, fixed));
	EXPECT_FALSE(CanPlaceStone({15.9f, 0.0f, 20.0f}, fixed));
	// Only the place across the land counts, not the height
	EXPECT_FALSE(CanPlaceStone({10.0f, 40.0f, 20.0f}, fixed));
}

// The test at a map position measures from the map position as it is
TEST(TeleportRules, TheStoneTestAtAMapPositionMeasuresFromThatPosition)
{
	const std::array fixed {glm::vec3 {10.0f, 0.0f, 0.0f}};
	// Seven metres off is beyond the reach of six metres, and five metres off is in it
	const auto atTen = openblack::map_coords::ToFixed(10.0f);
	EXPECT_TRUE(CanPlaceStoneAt({.x = atTen - openblack::map_coords::ToFixed(7.0f), .z = 0}, fixed));
	EXPECT_FALSE(CanPlaceStoneAt({.x = atTen - openblack::map_coords::ToFixed(5.0f), .z = 0}, fixed));
	// The point test is the test at the map position of the point
	for (const float x : {3.9f, 4.0f, 4.1f, 5.0f})
	{
		EXPECT_EQ(CanPlaceStone({x, 0.0f, 0.0f}, fixed),
		          CanPlaceStoneAt({.x = openblack::map_coords::ToFixed(x), .z = 0}, fixed))
		    << x;
	}
}

TEST(TeleportRules, WorshippersGoThroughTheNearestStone)
{
	using openblack::map_coords::FromMetres;
	const std::array stones {FromMetres({200.0f, 0.0f}), FromMetres({10.0f, 0.0f}), FromMetres({490.0f, 0.0f})};
	const auto route = FindRouteStone(FromMetres({0.0f, 0.0f}), FromMetres({500.0f, 0.0f}), stones, 100.0f);
	ASSERT_TRUE(route.has_value());
	EXPECT_EQ(*route, 1u);
	// Too far either way
	EXPECT_FALSE(FindRouteStone(FromMetres({0.0f, 0.0f}), FromMetres({500.0f, 0.0f}), stones, 15.0f).has_value());
}

TEST(TeleportRules, WorshippersMeasureTheWayThroughTheStonesBetweenMapPositions)
{
	// The way through the stones is measured as the game measures a distance between map positions, not exactly
	using openblack::map_coords::FromMetres;
	const auto worshipper = FromMetres({0.0f, 0.0f});
	const auto site = FromMetres({123.4f, 321.7f});
	const std::array stones {site};
	const float measured = openblack::gutils::GetDistanceInMetres(worshipper, site);
	ASSERT_NE(measured, std::hypot(123.4f, 321.7f));
	// The way must be shorter than the limit
	EXPECT_FALSE(FindRouteStone(worshipper, site, stones, measured).has_value());
	const auto route = FindRouteStone(worshipper, site, stones, std::nextafter(measured, 1000.0f));
	ASSERT_TRUE(route.has_value());
	EXPECT_EQ(*route, 0u);
}

TEST(TeleportRules, WorshippersGoThroughTheFirstOfTwoStonesEquallyNear)
{
	using openblack::map_coords::FromMetres;
	const std::array stones {FromMetres({10.0f, 0.0f}), FromMetres({0.0f, 10.0f}), FromMetres({490.0f, 0.0f})};
	const auto route = FindRouteStone(FromMetres({0.0f, 0.0f}), FromMetres({500.0f, 0.0f}), stones, 100.0f);
	ASSERT_TRUE(route.has_value());
	EXPECT_EQ(*route, 0u);
}

TEST(TeleportRules, DroppedVillagersJumpOnlyFromTheirOwnPlayersNetwork)
{
	EXPECT_TRUE(CanDropOnStone(true, 2));
	EXPECT_FALSE(CanDropOnStone(true, 1));
	EXPECT_FALSE(CanDropOnStone(false, 3));
}

TEST(TeleportRules, InCreatureIsleTheHandDropsOnlyALivingVillagerOntoAStone)
{
	EXPECT_EQ(DropRuleOf(openblack::edition::Edition::Base), DropRule::AnyVillager);
	EXPECT_EQ(DropRuleOf(openblack::edition::Edition::CreatureIsle), DropRule::LivingVillager);
	EXPECT_TRUE(TakesVillager(DropRule::AnyVillager, true));
	EXPECT_TRUE(TakesVillager(DropRule::AnyVillager, false));
	EXPECT_FALSE(TakesVillager(DropRule::LivingVillager, true));
	EXPECT_TRUE(TakesVillager(DropRule::LivingVillager, false));
}

TEST(TeleportRules, AVillagerIsThereWithinAStep)
{
	// Within a step of half a metre, measured in the land's units
	EXPECT_TRUE(WithinAStep({100.0f, 0.0f, 100.0f}, {100.3f, 5.0f, 100.3f}, 0.5f));
	EXPECT_FALSE(WithinAStep({100.0f, 0.0f, 100.0f}, {100.4f, 0.0f, 100.4f}, 0.5f));
	// Standing still, only on the point itself
	EXPECT_TRUE(WithinAStep({100.0f, 0.0f, 100.0f}, {100.0f, 0.0f, 100.0f}, 0.0f));
}

TEST(TeleportRules, ACreatureFadesOutAndInOverTwoSeconds)
{
	EXPECT_EQ(CreatureFadeTurns(100.0f), 20);
	// Fading out it never quite vanishes before it comes out; fading in it starts from there
	EXPECT_FLOAT_EQ(CreatureFadeOut(19, 20), 0.05f);
	EXPECT_FLOAT_EQ(CreatureFadeOut(1, 20), 0.95f);
	EXPECT_FLOAT_EQ(CreatureFadeIn(19, 20), 0.95f);
	EXPECT_FLOAT_EQ(CreatureFadeIn(0, 20), 0.0f);
}

TEST(TeleportRules, ACarriedCreatureComesOutWhereTheStonesPlaceGoesThroughMetres)
{
	using openblack::map_coords::MapCoords;
	// Through metres and back, these map positions change by one unit; this one does not
	EXPECT_EQ(CreatureArrival({.x = 8090858, .z = 8388870}), (MapCoords {.x = 8090857, .z = 8388871}));
	EXPECT_EQ(CreatureArrival({.x = 0x01000001, .z = 0x00FC131F}), (MapCoords {.x = 0x01000002, .z = 0x00FC131F}));
}

TEST(TeleportRules, ACarriedCreatureComesOutOfTheFarStoneOnTheTurnThatItsFadeOutEnds)
{
	EXPECT_EQ(NextCarryStep(false, 2), CarryStep::FadeOut);
	EXPECT_EQ(NextCarryStep(false, 0), CarryStep::Arrive);
	EXPECT_EQ(NextCarryStep(true, 1), CarryStep::FadeIn);
	EXPECT_EQ(NextCarryStep(true, 0), CarryStep::BackInSight);
}

TEST(TeleportRules, InCreatureIsleACreatureMustStandWhereTheStoneGoes)
{
	using namespace openblack::magic::teleport;
	// The base game tests only the fixed things near the place
	EXPECT_EQ(StandingClearance(PlaceRuleOf(openblack::edition::Edition::Base)), std::nullopt);
	// Creature Isle also tests the place as the end of a walk of a creature, at three times the clearance of a walk
	EXPECT_EQ(StandingClearance(PlaceRuleOf(openblack::edition::Edition::CreatureIsle)), std::optional(21.3f));
	EXPECT_FLOAT_EQ(k_StandingClearance, 3.0f * openblack::creature_route::k_DestinationClearance);
}
