/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <vector>

#include <gtest/gtest.h>

#include "Graphics/EffectsAfterParticles.h"
#include "Graphics/ListedDrawOrder.h"
#include "Particles/ParticleDrawer.h"

using namespace openblack::graphics::listed_draw_order;

TEST(ListedDrawOrder, ThePartsOfASlotComeRoundItsEffect)
{
	for (uint32_t slot = 0; slot + 1 < k_Slots; ++slot)
	{
		EXPECT_LT(BeforeEffect(slot, 0), BeforeEffect(slot, 1));
		EXPECT_LT(BeforeEffect(slot, 3), Effect(slot));
		EXPECT_LT(Effect(slot), AfterEffect(slot, 0));
		EXPECT_LT(AfterEffect(slot, 0), AfterEffect(slot, 1));
		EXPECT_LT(AfterEffect(slot, 2), BeforeEffect(slot + 1, 0));
	}
	// A part out of range stays in its slot
	EXPECT_EQ(BeforeEffect(2, 9), BeforeEffect(2, 3));
	EXPECT_EQ(AfterEffect(2, 9), AfterEffect(2, 2));
}

TEST(ListedDrawOrder, TheKeyGoesByThePlaceInTheListFirst)
{
	EXPECT_LT(Key(1, AfterEffect(k_Slots - 1, 2)), Key(2, BeforeEffect(0)));
	EXPECT_LT(Key(4, BeforeEffect(0)), Key(4, Effect(0)));
	EXPECT_LT(Key(2999, AfterEffect(0)), Key(k_NotListed, BeforeEffect(0)));
}

TEST(ListedDrawOrder, AnEffectTakesThePlaceAndTheSlotOfItsGroup)
{
	using openblack::particles::draw::k_SlotBits;
	EXPECT_EQ(EffectKey((7u << k_SlotBits) | 3u), Key(7, Effect(3)));
	EXPECT_EQ(EffectKey(k_NotListed << k_SlotBits), Key(k_NotListed, Effect(0)));
}

TEST(ListedDrawOrder, TheListGivesThePlaceOfEachThing)
{
	ListPlaces places;
	const std::array list {entt::entity {40}, entt::entity {3}, entt::entity {17}};
	places.Fill(list);
	EXPECT_EQ(places.PlaceOf(entt::entity {40}), 0u);
	EXPECT_EQ(places.PlaceOf(entt::entity {3}), 1u);
	EXPECT_EQ(places.PlaceOf(entt::entity {17}), 2u);
	EXPECT_EQ(places.PlaceOf(entt::entity {5}), k_NotListed);
	EXPECT_EQ(places.PlaceOf(entt::null), k_NotListed);
	places.Clear();
	EXPECT_EQ(places.PlaceOf(entt::entity {40}), k_NotListed);
}

TEST(ListedDrawOrder, TheSameListAgainKeepsThePlacesAndANewListChangesThem)
{
	ListPlaces places;
	const std::array first {entt::entity {40}, entt::entity {3}, entt::entity {17}};
	const std::array second {entt::entity {17}, entt::entity {40}};
	places.Fill(first);
	places.Fill(first);
	EXPECT_EQ(places.PlaceOf(entt::entity {3}), 1u);
	places.Fill(second);
	EXPECT_EQ(places.PlaceOf(entt::entity {17}), 0u);
	EXPECT_EQ(places.PlaceOf(entt::entity {40}), 1u);
	EXPECT_EQ(places.PlaceOf(entt::entity {3}), k_NotListed);
	// After a clear, the same list makes the places again
	places.Clear();
	places.Fill(second);
	EXPECT_EQ(places.PlaceOf(entt::entity {40}), 1u);
	places.Fill(std::span<const entt::entity> {});
	EXPECT_EQ(places.PlaceOf(entt::entity {40}), k_NotListed);
}

TEST(ListedDrawOrder, TheTurnsFollowTheKeysAndKeepTheOrderOfEqualKeys)
{
	Turns turns;
	turns.Add(Key(2, Effect(0)), Source::ParticleGroup, 0);
	turns.Add(Key(1, BeforeEffect(0)), Source::ScrollBeam, 0);
	turns.Add(Key(2, BeforeEffect(0)), Source::GlobeSeed, 4);
	turns.Add(Key(1, Effect(0)), Source::ParticleGroup, 1);
	turns.Add(Key(2, BeforeEffect(0)), Source::RewardSeed, 0);
	EXPECT_EQ(turns.Give(100), 105u);
	EXPECT_EQ(turns.TurnOf(Source::ScrollBeam, 0), 100u);
	EXPECT_EQ(turns.TurnOf(Source::ParticleGroup, 1), 101u);
	EXPECT_EQ(turns.TurnOf(Source::GlobeSeed, 4), 102u);
	EXPECT_EQ(turns.TurnOf(Source::RewardSeed, 0), 103u);
	EXPECT_EQ(turns.TurnOf(Source::ParticleGroup, 0), 104u);
	// A draw that was not added comes after the listed draws
	EXPECT_EQ(turns.TurnOf(Source::GlobeSeed, 0), 105u);
	EXPECT_EQ(turns.TurnOf(Source::KnockReadout, 0), 105u);
	turns.Clear();
	EXPECT_EQ(turns.Count(), 0u);
	EXPECT_EQ(turns.Give(7), 7u);
	EXPECT_EQ(turns.TurnOf(Source::ScrollBeam, 0), 7u);
}

TEST(ListedDrawOrder, TheStoneHandsOfACentreDrawOneAfterTheOther)
{
	using openblack::particles::draw::IconRingSlot;
	using openblack::particles::draw::IconSeedSlot;
	// Each hand draws its seed, the effect of its seed, the rings of its power-up, its ring of light and its pulse, and
	// the next hand comes after all of these
	for (uint32_t hand = 0; hand + 1 < 6; ++hand)
	{
		const auto seed = BeforeEffect(IconSeedSlot(hand));
		const auto seedEffect = Effect(IconSeedSlot(hand));
		const auto rings = AfterEffect(IconSeedSlot(hand));
		const auto ring = Effect(IconRingSlot(hand));
		const auto pulse = AfterEffect(IconRingSlot(hand));
		EXPECT_LT(seed, seedEffect);
		EXPECT_LT(seedEffect, rings);
		EXPECT_LT(rings, ring);
		EXPECT_LT(ring, pulse);
		EXPECT_LT(pulse, BeforeEffect(IconSeedSlot(hand + 1)));
	}
	EXPECT_LT(IconRingSlot(5), k_Slots);
}

TEST(ListedDrawOrder, AVillageCentreDrawsItsBuildingBeforeItsStoneHands)
{
	using openblack::particles::draw::IconSeedSlot;
	// The centre draws its building, its fire, its smoke and its read-out first. Then the first stone hand draws its seed.
	const auto fire = Effect(0);
	const auto smoke = ChimneySmokeStep(false);
	const auto readout = AfterEffect(0, 1);
	EXPECT_LT(fire, smoke);
	EXPECT_LT(smoke, readout);
	EXPECT_LT(readout, BeforeEffect(IconSeedSlot(0)));
}

TEST(ListedDrawOrder, ACreatureDrawsItsSmokeAfterAllItsOtherParts)
{
	EXPECT_GT(ChimneySmokeStep(true), AfterEffect(k_Slots - 1, 2));
	EXPECT_GT(ChimneySmokeStep(true), Effect(k_Slots - 1));
	EXPECT_GT(ChimneySmokeStep(true), ChimneySmokeStep(false));
	EXPECT_LT(Key(7, ChimneySmokeStep(true)), Key(8, BeforeEffect(0)));
	EXPECT_EQ(ChimneySmokeStep(false), AfterEffect(0, 0));
}

TEST(ListedDrawOrder, ASmokeOfACreatureComesAfterItsGroupEffectAtTheSameKeyPlace)
{
	Turns turns;
	turns.Add(Key(3, ChimneySmokeStep(true)), Source::ChimneySmoke, 0);
	turns.Add(EffectKey((3u << openblack::particles::draw::k_SlotBits) | 5u), Source::ParticleGroup, 0);
	turns.Give(1);
	EXPECT_LT(turns.TurnOf(Source::ParticleGroup, 0), turns.TurnOf(Source::ChimneySmoke, 0));
}

TEST(ListedDrawOrder, TheRingsOnTheWaterComeBetweenTheTempleColumnsAndTheGhosts)
{
	// The land draws the rings at once after the columns over the temples and before it adds the ghosts to its sort
	constexpr uint32_t k_First = 10;
	const auto columns = TurnBeforeList(k_First, BeforeList::TempleColumns);
	const auto rings = TurnBeforeList(k_First, BeforeList::WaterRings);
	const auto ghosts = TurnBeforeList(k_First, BeforeList::Ghosts);
	EXPECT_EQ(columns, k_First);
	EXPECT_LT(columns, rings);
	EXPECT_LT(rings, ghosts);
	// The objects of the list take the turns after the ghosts
	Turns turns;
	turns.Add(Key(0, BeforeEffect(0)), Source::RewardSeed, 0);
	turns.Give(k_First + k_TurnsBeforeList);
	EXPECT_GT(turns.TurnOf(Source::RewardSeed, 0), ghosts);
}

TEST(ListedDrawOrder, TheTribalPowerNamesGoIntoTheSortAfterTheTipBubble)
{
	using openblack::graphics::effects_after_particles::k_Order;
	using openblack::graphics::effects_after_particles::Step;
	const auto tip = std::ranges::find(k_Order, Step::TipBubble);
	const auto names = std::ranges::find(k_Order, Step::TribalPowerNames);
	ASSERT_NE(names, k_Order.end());
	EXPECT_EQ(tip + 1, names);
	EXPECT_EQ(names + 1, k_Order.end());
	EXPECT_FALSE(openblack::graphics::effects_after_particles::LabelsOf(Step::TribalPowerNames).has_value());
}
