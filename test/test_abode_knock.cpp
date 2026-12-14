/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <bit>

#include <gtest/gtest.h>

#include "ECS/AbodeKnock.h"

using namespace openblack;
using namespace openblack::ecs::abode_knock;

TEST(AbodeKnock, AnyBegunBuildingButTheVillageCentreTakesAKnock)
{
	EXPECT_TRUE(IsTappable(AbodeType::LivingQuarters, 0.1f));
	EXPECT_TRUE(IsTappable(AbodeType::StoragePit, 1.0f));
	EXPECT_FALSE(IsTappable(AbodeType::LivingQuarters, 0.0f));
	EXPECT_FALSE(IsTappable(AbodeType::TownCentre, 1.0f));
}

TEST(AbodeKnock, OnlyHousesAndWindmillsKnockBack)
{
	EXPECT_TRUE(KnocksBack(AbodeType::LivingQuarters));
	EXPECT_TRUE(KnocksBack(AbodeType::Windmill));
	EXPECT_FALSE(KnocksBack(AbodeType::StoragePit));
	EXPECT_FALSE(KnocksBack(AbodeType::Wonder));
	EXPECT_FALSE(KnocksBack(AbodeType::Field));
}

TEST(AbodeKnock, AMiracleDispenserTakesAKnockButDoesNotKnockBack)
{
	// Pressed on, a dispenser is knocked on as any building of its town: its town's read-out, nobody inside to come out
	EXPECT_TRUE(IsTappable(AbodeType::SpellDispenser, 1.0f));
	EXPECT_FALSE(KnocksBack(AbodeType::SpellDispenser));
}

TEST(AbodeKnock, AFieldTakesAKnockButDoesNotKnockBack)
{
	EXPECT_TRUE(IsTappable(AbodeType::Field, 1.0f));
	EXPECT_FALSE(KnocksBack(AbodeType::Field));
}

TEST(AbodeKnock, TheNineSoundsComeInTurn)
{
	EXPECT_EQ(NextKnockSound(0), 1u);
	EXPECT_EQ(NextKnockSound(8), 0u);
}

TEST(AbodeKnock, AKnockStartsOrHoldsTheReadout)
{
	// Nothing showing: it starts, growing in
	EXPECT_EQ(Knock(0), 8000u);
	// Still growing in: unchanged
	EXPECT_EQ(Knock(7500), 7500u);
	// Showing: held for its full six seconds again
	EXPECT_EQ(Knock(7000), 7000u);
	EXPECT_EQ(Knock(3000), 7000u);
	EXPECT_EQ(Knock(1000), 7000u);
	// Shrinking: it grows back from the size it had shrunk to
	EXPECT_EQ(Knock(400), 7600u);
	EXPECT_NEAR(ReadoutScale(400), ReadoutScale(7600), 1.0f / 255.0f);
}

TEST(AbodeKnock, TheReadoutRunsDownByTheFrame)
{
	EXPECT_EQ(Tick(8000, 16), 7984u);
	EXPECT_EQ(Tick(10, 16), 0u);
}

TEST(AbodeKnock, TheMarkersGrowInHoldAndShrinkAway)
{
	EXPECT_FLOAT_EQ(ReadoutScale(8000), 0.0f);
	EXPECT_FLOAT_EQ(ReadoutScale(7000), 1.0f);
	EXPECT_FLOAT_EQ(ReadoutScale(4000), 1.0f);
	// 1000 x 0.255 is 255 as a float, so the last second starts at full size
	EXPECT_FLOAT_EQ(ReadoutScale(1000), 1.0f);
	EXPECT_FLOAT_EQ(ReadoutScale(0), 0.0f);
	// Half way through growing or shrinking: 127 of 255 steps, the fraction cut off
	EXPECT_FLOAT_EQ(ReadoutScale(500), 127.0f / 255.0f);
	EXPECT_FLOAT_EQ(ReadoutScale(7500), 127.0f / 255.0f);
}

TEST(AbodeKnock, TheReadoutStepsAreFloatProducts)
{
	// Each fifth of a second of shrinking is a whole number of steps as a float: 51, 102, 153, 204 and 255
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadoutScale(200)), 0x3E4CCCCEu);
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadoutScale(400)), 0x3ECCCCCEu);
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadoutScale(1000)), 0x3F800000u);
	// Growing in: 255 less 200 x 0.255 is 204 steps
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadoutScale(7200)), 0x3F4CCCCEu);
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadoutScale(7001)), 0x3F7EFF00u);
}

TEST(AbodeKnock, AHouseShowsGoldForItsAdultsAndGreenForItsFreePlaces)
{
	const auto markers = Readout(3, 1, 1.0f);
	ASSERT_EQ(markers.size(), 3u);
	EXPECT_EQ(markers[0].colour, k_LivedInColour);
	EXPECT_EQ(markers[1].colour, k_FreePlaceColour);
	EXPECT_EQ(markers[2].colour, k_FreePlaceColour);
	// The row starts half a place to the left for each place, and its markers stand a 1.3th apart
	EXPECT_FLOAT_EQ(markers[0].offset, -1.5f);
	EXPECT_FLOAT_EQ(markers[2].offset, -1.5f + 2.0f / 1.3f);
	EXPECT_FLOAT_EQ(markers[0].size, 1.0f / 1.3f);
}

TEST(AbodeKnock, AHouseWithAPersonInAHandShowsOneTealMarkerAtFullSize)
{
	const auto marker = HeldResidentMarker();
	EXPECT_EQ(marker.colour, k_HeldResidentColour);
	// The place and size of the first marker of a full row of one place
	EXPECT_FLOAT_EQ(marker.offset, Readout(1, 0, 1.0f)[0].offset);
	EXPECT_FLOAT_EQ(marker.size, 1.0f / 1.3f);
}

TEST(AbodeKnock, AVillagerHeldOverAHouseOfTheHoldersTownShowsTheReadout)
{
	constexpr HouseNearHeld k_Over {
	    .places = 3, .distance = 2.0f, .radius = 4.0f, .hasTown = true, .uninhabitable = false, .townOfHolder = true};
	EXPECT_TRUE(HeldVillagerShowsReadout(k_Over));
	// Not over the house: the distance must be less than the radius
	auto house = k_Over;
	house.distance = 4.0f;
	EXPECT_FALSE(HeldVillagerShowsReadout(house));
	// A building with no places for people
	house = k_Over;
	house.places = 0;
	EXPECT_FALSE(HeldVillagerShowsReadout(house));
	// A house of another player's town, of no town, or of an uninhabitable town
	house = k_Over;
	house.townOfHolder = false;
	EXPECT_FALSE(HeldVillagerShowsReadout(house));
	house = k_Over;
	house.hasTown = false;
	EXPECT_FALSE(HeldVillagerShowsReadout(house));
	house = k_Over;
	house.uninhabitable = true;
	EXPECT_FALSE(HeldVillagerShowsReadout(house));
}

TEST(AbodeKnock, ShrunkMarkersKeepASmallestSize)
{
	EXPECT_FLOAT_EQ(Readout(1, 0, 0.0f)[0].size, k_SmallestMarker);
	EXPECT_TRUE(Readout(0, 0, 1.0f).empty());
}

TEST(AbodeKnock, DamageBelowFullLifeBringsPeopleOut)
{
	EXPECT_TRUE(HurtBringsPeopleOut(0.999f));
	EXPECT_TRUE(HurtBringsPeopleOut(0.0f));
	EXPECT_FALSE(HurtBringsPeopleOut(1.0f));
}

TEST(AbodeKnock, OnlyAPitOrCentreThatStopsWorkingCallsAnEmergency)
{
	// It must go from above the level to the level or below
	EXPECT_TRUE(HurtCallsEmergency(AbodeType::StoragePit, 0.6f, 0.5f, 0.5f));
	EXPECT_TRUE(HurtCallsEmergency(AbodeType::TownCentre, 1.0f, 0.1f, 0.5f));
	EXPECT_FALSE(HurtCallsEmergency(AbodeType::StoragePit, 0.5f, 0.4f, 0.5f));
	EXPECT_FALSE(HurtCallsEmergency(AbodeType::StoragePit, 0.9f, 0.6f, 0.5f));
	// Other buildings never call one
	EXPECT_FALSE(HurtCallsEmergency(AbodeType::Graveyard, 1.0f, 0.1f, 0.5f));
}

TEST(AbodeKnock, OnlyACentreThatStopsWorkingStopsTheWorship)
{
	// It must go from above the level to the level or below
	EXPECT_TRUE(HurtStopsWorship(AbodeType::TownCentre, 0.6f, 0.5f, 0.5f));
	EXPECT_TRUE(HurtStopsWorship(AbodeType::TownCentre, 1.0f, 0.0f, 0.5f));
	EXPECT_FALSE(HurtStopsWorship(AbodeType::TownCentre, 0.5f, 0.4f, 0.5f));
	EXPECT_FALSE(HurtStopsWorship(AbodeType::TownCentre, 0.9f, 0.6f, 0.5f));
	// A storage pit calls an emergency but keeps the worship
	EXPECT_FALSE(HurtStopsWorship(AbodeType::StoragePit, 1.0f, 0.1f, 0.5f));
	EXPECT_FALSE(HurtStopsWorship(AbodeType::Graveyard, 1.0f, 0.1f, 0.5f));
}
