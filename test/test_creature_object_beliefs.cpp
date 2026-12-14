/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <random>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureObjectBeliefs.h"
#include "Creature/CreatureReach.h"

using namespace openblack::creature_object_beliefs;

namespace
{
constexpr uint32_t k_Forest = 1;
constexpr uint32_t k_Temple = 2;
constexpr uint32_t k_Flock = 22;

entt::entity Thing(uint32_t n)
{
	return static_cast<entt::entity>(n);
}
} // namespace

TEST(CreatureObjectBeliefs, ItKeepsOneBeliefAboutEachThingWhereItLastCameAcrossIt)
{
	Store store;
	const auto first = store.Add(Thing(1), k_Forest, {.x = 10, .z = 20});
	ASSERT_NE(first.belief, nullptr);
	EXPECT_TRUE(first.isNew);
	const auto again = store.Add(Thing(1), k_Forest, {.x = 8090858, .z = 0x01000001});
	EXPECT_FALSE(again.isNew);
	EXPECT_EQ(store.Size(), 1u);
	ASSERT_NE(store.Find(Thing(1)), nullptr);
	// The place stays in map units: no unit is lost to metres
	EXPECT_EQ(store.Find(Thing(1))->place, (openblack::map_coords::MapCoords {.x = 8090858, .z = 0x01000001}));
	EXPECT_EQ(store.Find(Thing(2)), nullptr);
}

TEST(CreatureObjectBeliefs, ItCountsTheBeliefsOfEachKind)
{
	Store store;
	store.Add(Thing(1), k_Temple, {});
	store.Add(Thing(2), k_Flock, {});
	store.Add(Thing(3), k_Flock, {});
	store.Add(Thing(4), k_Forest, {});
	store.Add(Thing(5), k_Forest, {});
	store.Add(Thing(6), k_Forest, {});
	EXPECT_EQ(store.Count(k_Temple), 1u);
	EXPECT_EQ(store.Count(k_Flock), 2u);
	EXPECT_EQ(store.Count(k_Forest), 3u);
	EXPECT_EQ(store.Count(0), 0u);
	// The game has no kinds beyond its 24
	EXPECT_EQ(store.Add(Thing(7), k_KindCount, {}).belief, nullptr);
	EXPECT_EQ(store.Count(k_KindCount), 0u);
}

TEST(CreatureObjectBeliefs, ItKeepsTwentyTemplesFortyFlocksAndFiftyForests)
{
	EXPECT_EQ(k_Capacity[k_Temple], 20u);
	EXPECT_EQ(k_Capacity[k_Flock], 40u);
	EXPECT_EQ(k_Capacity[k_Forest], 50u);
	Store store;
	for (uint32_t i = 0; i < 60; ++i)
	{
		store.Add(Thing(i), k_Forest, {});
	}
	EXPECT_EQ(store.Count(k_Forest), 50u);
}

TEST(CreatureObjectBeliefs, OnceFullEachNewBeliefReplacesTheOnePutAtTheOldestPlace)
{
	Store store;
	for (uint32_t i = 0; i < 20; ++i)
	{
		store.Add(Thing(i), k_Temple, {});
	}
	// The first temple's place is the oldest kept: the next temple takes it, and the one after takes it again
	EXPECT_TRUE(store.Add(Thing(100), k_Temple, {}).isNew);
	EXPECT_EQ(store.Find(Thing(0)), nullptr);
	EXPECT_NE(store.Find(Thing(100)), nullptr);
	store.Add(Thing(101), k_Temple, {});
	EXPECT_EQ(store.Find(Thing(100)), nullptr);
	EXPECT_NE(store.Find(Thing(1)), nullptr);
	EXPECT_EQ(store.Count(k_Temple), 20u);
}

TEST(CreatureObjectBeliefs, ForgettingTheBeliefAtTheOldestPlaceMovesTheMarkerOn)
{
	Store store;
	for (uint32_t i = 0; i < 20; ++i)
	{
		store.Add(Thing(i), k_Temple, {});
	}
	EXPECT_TRUE(store.Forget(Thing(0)));
	EXPECT_FALSE(store.Forget(Thing(0)));
	// A free place is taken first, then the marker's, which has moved on to the second temple's
	store.Add(Thing(100), k_Temple, {});
	EXPECT_NE(store.Find(Thing(1)), nullptr);
	store.Add(Thing(101), k_Temple, {});
	EXPECT_EQ(store.Find(Thing(1)), nullptr);
	EXPECT_NE(store.Find(Thing(100)), nullptr);
	EXPECT_NE(store.Find(Thing(2)), nullptr);
}

TEST(CreatureObjectBeliefs, TheMarkerGoesRoundFromTheLastPlaceToTheFirst)
{
	Store store;
	// Things 0 to 19 in places 0 to 19; forgetting 0 to 18 one by one moves the marker to the last place
	for (uint32_t i = 0; i < 20; ++i)
	{
		store.Add(Thing(i), k_Temple, {});
	}
	for (uint32_t i = 0; i < 19; ++i)
	{
		store.Forget(Thing(i));
	}
	// Forgetting the last place's belief with others still held takes the marker round to the first place
	for (uint32_t i = 0; i < 19; ++i)
	{
		store.Add(Thing(100 + i), k_Temple, {});
	}
	store.Forget(Thing(19));
	store.Add(Thing(200), k_Temple, {});
	store.Add(Thing(201), k_Temple, {});
	EXPECT_EQ(store.Find(Thing(100)), nullptr);
	EXPECT_NE(store.Find(Thing(200)), nullptr);
	EXPECT_NE(store.Find(Thing(101)), nullptr);
}

TEST(CreatureObjectBeliefs, ItForgetsBeliefsAboutThingsThatAreGone)
{
	Store store;
	store.Add(Thing(1), k_Forest, {});
	store.Add(Thing(2), k_Flock, {});
	store.Add(Thing(3), k_Forest, {});
	store.ForgetIf([](entt::entity thing) { return thing != Thing(2); });
	EXPECT_EQ(store.Size(), 1u);
	EXPECT_EQ(store.Count(k_Forest), 0u);
	EXPECT_EQ(store.Count(k_Flock), 1u);
	// With nothing of a kind held, the first place taken next is the oldest
	store.Add(Thing(4), k_Forest, {});
	EXPECT_EQ(store.All().size(), 2u);
}

// The parts of a whole thing come newest first, and a part replaced in a full kind is no longer a part
TEST(CreatureObjectBeliefs, ItKnowsThePartsOfAWholeThingNewestFirst)
{
	constexpr uint32_t k_Tree = 5;
	Store store;
	store.Add(Thing(1), k_Forest, {});
	store.Add(Thing(2), k_Tree, {});
	store.Add(Thing(3), k_Tree, {});
	store.Add(Thing(4), k_Tree, {});
	store.JoinTo(Thing(2), Thing(1));
	store.JoinTo(Thing(3), Thing(1));
	store.JoinTo(Thing(9), Thing(1));
	const auto parts = store.PartsOf(Thing(1));
	ASSERT_EQ(parts.size(), 2u);
	EXPECT_EQ(parts[0].thing, Thing(3));
	EXPECT_EQ(parts[1].thing, Thing(2));
	EXPECT_TRUE(store.PartsOf(Thing(4)).empty());
	const auto newest = store.NewestFirst();
	ASSERT_EQ(newest.size(), 4u);
	EXPECT_EQ(newest.front().thing, Thing(4));
	EXPECT_EQ(newest.back().thing, Thing(1));
	store.Forget(Thing(3));
	ASSERT_EQ(store.PartsOf(Thing(1)).size(), 1u);
	EXPECT_EQ(store.PartsOf(Thing(1))[0].thing, Thing(2));
}

TEST(CreatureObjectBeliefs, ItLooksThroughTheWholeThingsFirstThenTheOtherThingsEachNewestFirst)
{
	constexpr uint32_t k_Town = 0;
	constexpr uint32_t k_Villager = 6;
	constexpr uint32_t k_Creature = 8;
	constexpr uint32_t k_Pot = 16;
	Store store;
	store.Add(Thing(1), k_Villager, {});
	store.Add(Thing(2), k_Town, {});
	store.Add(Thing(3), k_Pot, {});
	store.Add(Thing(4), k_Creature, {});
	store.Add(Thing(5), k_Flock, {});
	const auto order = store.InListOrder();
	ASSERT_EQ(order.size(), 5u);
	EXPECT_EQ(order[0].thing, Thing(5));
	EXPECT_EQ(order[1].thing, Thing(4));
	EXPECT_EQ(order[2].thing, Thing(2));
	EXPECT_EQ(order[3].thing, Thing(3));
	EXPECT_EQ(order[4].thing, Thing(1));
	EXPECT_TRUE(InListOfWholeThings(k_Forest));
	EXPECT_TRUE(InListOfWholeThings(k_Temple));
	EXPECT_FALSE(InListOfWholeThings(k_Villager));
	EXPECT_FALSE(InListOfWholeThings(4));
}

TEST(CreatureObjectBeliefs, TheKeptNewestFirstListFollowsEachBeliefThatComesOrGoes)
{
	constexpr uint32_t k_Villager = 6;
	constexpr uint32_t k_Town = 0;
	// The list that the store keeps must be the list that a new sort of all the beliefs gives
	const auto expectSorted = [](const Store& store) {
		auto all = store.All();
		std::ranges::sort(all, std::ranges::greater {}, &Belief::order);
		const auto held = store.HeldNewestFirst();
		ASSERT_EQ(held.size(), all.size());
		for (size_t i = 0; i < all.size(); ++i)
		{
			EXPECT_EQ(held[i]->thing, all[i].thing);
		}
		// The walk of the whole things gives the beliefs about whole things of the newest first list, in its order
		std::vector<entt::entity> wholes;
		store.ForEachWholeThingNewestFirst([&wholes](const Belief& belief) { wholes.push_back(belief.thing); });
		std::vector<entt::entity> wholesOfAll;
		for (const auto& belief : all)
		{
			if (InListOfWholeThings(belief.kind))
			{
				wholesOfAll.push_back(belief.thing);
			}
		}
		EXPECT_EQ(wholes, wholesOfAll);
		const auto listed = store.HeldInListOrder();
		ASSERT_EQ(listed.size(), all.size());
		std::ranges::stable_partition(all, [](const Belief& belief) { return InListOfWholeThings(belief.kind); });
		std::vector<entt::entity> things {Thing(1000)};
		std::vector<BeliefPlace> places;
		store.ThingsInListOrder(things, places);
		ASSERT_EQ(things.size(), all.size());
		ASSERT_EQ(places.size(), all.size());
		for (size_t i = 0; i < all.size(); ++i)
		{
			EXPECT_EQ(listed[i]->thing, all[i].thing);
			EXPECT_EQ(things[i], all[i].thing);
		}
	};
	Store store;
	expectSorted(store);
	store.Add(Thing(1), k_Villager, {});
	store.Add(Thing(2), k_Town, {});
	expectSorted(store);
	// A sighting again of a known thing changes no order
	store.Add(Thing(1), k_Villager, {});
	expectSorted(store);
	store.Forget(Thing(1));
	expectSorted(store);
	// A full kind replaces the belief at its oldest place
	const auto capacity = static_cast<uint32_t>(k_Capacity.at(k_Villager));
	for (uint32_t n = 10; n < 10 + capacity + 3; ++n)
	{
		store.Add(Thing(n), k_Villager, {});
		expectSorted(store);
	}
	// A copy keeps the same beliefs in the same places, and a store that takes saved contents sorts them again
	const auto copy = store;
	expectSorted(copy);
	Store loaded;
	loaded.Add(Thing(99), k_Town, {});
	expectSorted(loaded);
	loaded.SetContents(store.Contents());
	expectSorted(loaded);
	EXPECT_EQ(loaded.HeldNewestFirst().size(), store.Size());
}

TEST(CreatureObjectBeliefs, AThingWithNoWayToItIsLeftAloneForTenOrSixtySeconds)
{
	constexpr uint32_t k_Villager = 6;
	Store store;
	store.Add(Thing(1), k_Villager, {});
	store.MarkBlocked(Thing(2), 5);
	EXPECT_FALSE(BlockedRecently(*store.Find(Thing(1)), 50, false));
	store.MarkBlocked(Thing(1), 50);
	EXPECT_TRUE(BlockedRecently(*store.Find(Thing(1)), 150, false));
	EXPECT_FALSE(BlockedRecently(*store.Find(Thing(1)), 151, false));
	EXPECT_TRUE(BlockedRecently(*store.Find(Thing(1)), 650, true));
	EXPECT_FALSE(BlockedRecently(*store.Find(Thing(1)), 651, true));
}

TEST(CreatureObjectBeliefs, ItsEyesSweepASquareThatGrowsWithItsSize)
{
	// The odd number below the root of sixty times its size and a hundred and sixty, squared
	EXPECT_EQ(SweepCells(1.0f), 15u * 15u);
	EXPECT_EQ(SweepCells(0.22f), 13u * 13u);
	EXPECT_EQ(SweepCells(4.0f), 21u * 21u);
	EXPECT_EQ(SweepCells(0.0f), 13u * 13u);
}

TEST(CreatureObjectBeliefs, TheSweepSquareHasTheGamesFloatSteps)
{
	// The game's own count for these sizes (the oracle at 24-bit precision). Just below a size where the root comes to
	// an even number, the float sum already comes to that square, so the square is the larger one.
	struct Case
	{
		uint32_t sizeBits;
		uint32_t cells;
	};
	constexpr std::array<Case, 10> k_Cases {{{0x3F199997, 225},
	                                         {0x3F199999, 225},
	                                         {0x3F19999A, 225},
	                                         {0x3FCCCCCC, 289},
	                                         {0x402EEEED, 361},
	                                         {0x407FFFFE, 441},
	                                         {0x40800000, 441},
	                                         {0x40ACCCCC, 529},
	                                         {0x41266666, 841},
	                                         {0x3F800000, 225}}};
	for (const auto& [sizeBits, cells] : k_Cases)
	{
		EXPECT_EQ(SweepCells(std::bit_cast<float>(sizeBits)), cells) << std::hex << sizeBits;
	}
}

TEST(CreatureObjectBeliefs, EachRingGoesRoundFromTheCornerAtTheLeastXAndZ)
{
	const glm::ivec2 centre {10, 10};
	EXPECT_EQ(RingCell(centre, 1, 0), centre);
	const std::vector<glm::ivec2> ring2 {{9, 9}, {10, 9}, {11, 9}, {11, 10}, {11, 11}, {10, 11}, {9, 11}, {9, 10}};
	for (uint32_t step = 0; step < 8; ++step)
	{
		EXPECT_EQ(RingCell(centre, 2, step), ring2[step]) << step;
	}
	EXPECT_EQ(RingCell(centre, 3, 0), glm::ivec2(8, 8));
	EXPECT_EQ(RingCell(centre, 3, 4), glm::ivec2(12, 8));
	EXPECT_EQ(RingCell(centre, 3, 15), glm::ivec2(8, 9));
}

TEST(CreatureObjectBeliefs, ASweepLooksAtEveryCellOnceANinthAtATimeThenStartsAgain)
{
	Sweep sweep;
	const glm::ivec2 centre {100, 100};
	std::set<std::pair<int, int>> seen;
	size_t looked = 0;
	for (int turn = 0; turn < 25; ++turn)
	{
		const auto cells = NextCells(sweep, centre, 1.0f);
		ASSERT_EQ(cells.size(), 9u) << turn;
		if (turn == 0)
		{
			EXPECT_EQ(cells[0], centre);
			EXPECT_EQ(cells[1], glm::ivec2(99, 99));
		}
		for (const auto cell : cells)
		{
			EXPECT_LE(std::abs(cell.x - centre.x), 7);
			EXPECT_LE(std::abs(cell.y - centre.y), 7);
			seen.insert({cell.x, cell.y});
		}
		looked += cells.size();
	}
	EXPECT_EQ(looked, 225u);
	EXPECT_EQ(seen.size(), 225u);
	EXPECT_EQ(sweep.left, 0u);
	// Then it starts again from its own cell
	EXPECT_EQ(NextCells(sweep, centre, 1.0f).front(), centre);
}

TEST(CreatureObjectBeliefs, TheLastTurnOfASweepLooksAtWhatIsLeft)
{
	// 169 cells, nine a turn: eighteen turns of nine and one of seven
	Sweep sweep;
	for (int turn = 0; turn < 18; ++turn)
	{
		EXPECT_EQ(NextCells(sweep, {50, 50}, 0.0f).size(), 9u);
	}
	EXPECT_EQ(NextCells(sweep, {50, 50}, 0.0f).size(), 7u);
	EXPECT_EQ(NextCells(sweep, {50, 50}, 0.0f).size(), 9u);
}

TEST(CreatureObjectBeliefs, ItSeesAThirdOfACircleEitherSideOfTheWayItLooks)
{
	EXPECT_TRUE(CanSee(0, 0, false));
	EXPECT_TRUE(CanSee(0, 0x2AA, false));
	EXPECT_FALSE(CanSee(0, 0x2AB, false));
	EXPECT_TRUE(CanSee(0, 0x556, false));
	EXPECT_FALSE(CanSee(0, 0x555, false));
	EXPECT_TRUE(CanSee(0x700, 0x100, false));
	EXPECT_FALSE(CanSee(0x400, 0, false));
	// Whatever is in its own cell it always sees
	EXPECT_TRUE(CanSee(0x400, 0, true));
}

// When it last looked another creature over is kept with its belief, through coming across it again, and starts afresh
// for a new belief
TEST(CreatureObjectBeliefs, ItKeepsWhenItLastLookedACreatureOver)
{
	constexpr uint32_t k_Creature = 8;
	Store store;
	EXPECT_FALSE(store.Add(Thing(1), k_Creature, {}).belief->inspected.has_value());
	store.Find(Thing(1))->inspected = 600;
	store.Add(Thing(1), k_Creature, {.x = 1, .z = 1});
	EXPECT_EQ(store.Find(Thing(1))->inspected, 600u);
	store.Forget(Thing(1));
	EXPECT_FALSE(store.Add(Thing(1), k_Creature, {}).belief->inspected.has_value());
}

TEST(CreatureObjectBeliefs, ItListsItsBeliefsNewestFirst)
{
	Store store;
	(void)store.Add(Thing(1), k_Forest, {});
	(void)store.Add(Thing(2), k_Forest, {});
	(void)store.Add(Thing(3), k_Forest, {});
	// Coming across a thing again does not make its belief newer
	(void)store.Add(Thing(1), k_Forest, {.x = 1, .z = 1});
	const auto newest = store.NewestFirst();
	ASSERT_EQ(newest.size(), 3u);
	EXPECT_EQ(newest[0].thing, Thing(3));
	EXPECT_EQ(newest[1].thing, Thing(2));
	EXPECT_EQ(newest[2].thing, Thing(1));
}

TEST(CreatureObjectBeliefs, TownsAreAsFarAsTheLongerSideAndHalfTheShorter)
{
	EXPECT_EQ(TownCellDistance({0, 0}, {10, 4}), 12);
	EXPECT_EQ(TownCellDistance({0, 0}, {-3, 10}), 11);
	EXPECT_EQ(TownCellDistance({5, 5}, {5, 5}), 0);
}

TEST(CreatureObjectBeliefs, ItComesAcrossTheTwoNearestTownsInTurn)
{
	const std::array<TownCell, 3> towns {
	    TownCell {.id = 1, .cell = {20, 0}},
	    TownCell {.id = 2, .cell = {0, 10}},
	    TownCell {.id = 3, .cell = {0, 40}},
	};
	auto last = NearestOtherTown({0, 0}, towns, std::nullopt);
	EXPECT_EQ(last, 2u);
	last = NearestOtherTown({0, 0}, towns, last);
	EXPECT_EQ(last, 1u);
	last = NearestOtherTown({0, 0}, towns, last);
	EXPECT_EQ(last, 2u);
	// With one town, it comes across that town only once
	const std::array<TownCell, 1> one {TownCell {.id = 7, .cell = {3, 3}}};
	EXPECT_EQ(NearestOtherTown({0, 0}, one, std::nullopt), 7u);
	EXPECT_FALSE(NearestOtherTown({0, 0}, one, 7u).has_value());
	// Of towns equally near, the first counts
	const std::array<TownCell, 2> tie {TownCell {.id = 4, .cell = {2, 0}}, TownCell {.id = 5, .cell = {0, 2}}};
	EXPECT_EQ(NearestOtherTown({0, 0}, tie, std::nullopt), 4u);
}

TEST(CreatureObjectBeliefs, APickUpWithNoWayLeavesItsThingAloneAndOnlyNoRouteRefuses)
{
	using openblack::creature_object_actions::Failure;
	using openblack::creature_object_actions::Kind;
	using openblack::creature_object_actions::LeavesThingAlone;
	using openblack::creature_object_actions::RefusesAloud;
	EXPECT_TRUE(LeavesThingAlone(Kind::PickUp, Failure::NoWay));
	EXPECT_TRUE(LeavesThingAlone(Kind::PickUp, Failure::NoRoute));
	EXPECT_FALSE(LeavesThingAlone(Kind::PickUp, Failure::Other));
	EXPECT_FALSE(LeavesThingAlone(Kind::Throw, Failure::NoWay));
	EXPECT_FALSE(LeavesThingAlone(Kind::Eat, Failure::NoRoute));
	EXPECT_TRUE(RefusesAloud(Failure::NoRoute));
	EXPECT_FALSE(RefusesAloud(Failure::NoWay));
	EXPECT_FALSE(RefusesAloud(Failure::Other));

	// After the failed pick-up, the creature does not choose the same thing for ten seconds. Then it can choose it again.
	constexpr uint32_t k_Object = 1;
	constexpr uint32_t k_FailedTurn = 400;
	Store store;
	store.Add(Thing(7), k_Object, {});
	if (LeavesThingAlone(Kind::PickUp, Failure::NoWay))
	{
		store.MarkBlocked(Thing(7), k_FailedTurn);
	}
	EXPECT_TRUE(BlockedRecently(*store.Find(Thing(7)), k_FailedTurn + 1, false));
	EXPECT_TRUE(BlockedRecently(*store.Find(Thing(7)), k_FailedTurn + k_BlockedTurns, false));
	EXPECT_FALSE(BlockedRecently(*store.Find(Thing(7)), k_FailedTurn + k_BlockedTurns + 1, false));
}

TEST(CreatureObjectBeliefs, AStompOrAKickWithNoWayLeavesItsThingAlone)
{
	using openblack::creature_object_actions::Failure;
	using openblack::creature_object_actions::Kind;
	using openblack::creature_object_actions::LeavesThingAlone;
	// A stomp on a thing that is not on the map, or with no place to stand, leaves the thing alone for a time
	EXPECT_TRUE(LeavesThingAlone(Kind::Destroy, Failure::NoWay));
	EXPECT_TRUE(LeavesThingAlone(Kind::Destroy, Failure::NoRoute));
	EXPECT_FALSE(LeavesThingAlone(Kind::Destroy, Failure::Other));
	// A kick does the same when its walk to the thing fails
	EXPECT_TRUE(LeavesThingAlone(Kind::Kick, Failure::NoWay));
	EXPECT_TRUE(LeavesThingAlone(Kind::Kick, Failure::NoRoute));
	EXPECT_FALSE(LeavesThingAlone(Kind::Kick, Failure::Other));
}

TEST(CreatureObjectBeliefs, AWalkUpToAThingContinuesUntilTheThingIsInReach)
{
	using openblack::creature_object_actions::ApproachStep;
	using openblack::creature_object_actions::NextApproachStep;
	// Not seen yet, it walks near to the thing first, whatever its reach
	EXPECT_EQ(NextApproachStep(false, 30.0f, 2.5f, false), ApproachStep::WalkNear);
	EXPECT_EQ(NextApproachStep(false, 1.0f, 2.5f, true), ApproachStep::WalkNear);
	// Seen, it begins when the thing is nearer than its straight reach, or where its reaching animations get to
	EXPECT_EQ(NextApproachStep(true, 2.4f, 2.5f, false), ApproachStep::Begin);
	EXPECT_EQ(NextApproachStep(true, 2.6f, 2.5f, true), ApproachStep::Begin);
	// Out of reach, it walks again, however many times it walked before: there is no turn and no step that gives up
	EXPECT_EQ(NextApproachStep(true, 2.5f, 2.5f, false), ApproachStep::WalkInReach);
	EXPECT_EQ(NextApproachStep(true, 9.0f, 2.5f, false), ApproachStep::WalkInReach);
}

TEST(CreatureObjectBeliefs, TheTurnToGetAThingInReachIsNotAWalk)
{
	using openblack::creature_object_actions::MovingApproachStep;
	using openblack::creature_object_actions::NextMovingApproachStep;
	// A creature that stopped just inside its straight reach but outside the corners turns first: the walk-up waits
	EXPECT_EQ(NextMovingApproachStep(true), MovingApproachStep::WaitForTurn);
	// On its way to the thing, it aims again on each turn
	EXPECT_EQ(NextMovingApproachStep(false), MovingApproachStep::AimAgain);
}

TEST(CreatureObjectBeliefs, AKeptMeasureHoldsOnlyForTheBodyShapeItWasMadeFor)
{
	using openblack::creature_object_actions::MeasureHolds;
	// No measure yet: the first use measures
	EXPECT_FALSE(MeasureHolds(std::nullopt, 0));
	// The body shape is the same: the kept measure is used
	EXPECT_TRUE(MeasureHolds(3, 3));
	// The animations follow a new body shape: the next use measures again
	EXPECT_FALSE(MeasureHolds(3, 4));
}

TEST(CreatureObjectBeliefs, AThingJustInsideTheStraightReachOfTheSameCornersIsInReach)
{
	namespace reach = openblack::creature_reach;
	// The corners of a size 1 tiger's pick-up, and the same corners of a body shape with arms three percent longer
	const reach::Points now {glm::vec3 {3.68f, 2.62f, -0.92f}, glm::vec3 {-3.11f, 1.10f, -1.44f},
	                         glm::vec3 {3.91f, 1.65f, -7.29f}, glm::vec3 {-1.14f, 0.24f, -7.38f}};
	const auto longer = reach::Scaled(now, 1.03f);
	// The thing lies 10 cm inside a straight reach, where the creature faces with the middle of its corners on it
	const auto centre = reach::Centre(now);
	const auto ahead = glm::vec2 {centre.x, centre.z} / std::sqrt((centre.x * centre.x) + (centre.z * centre.z));
	const auto placeAt = [&ahead](float distance) { return glm::vec3 {ahead.x * distance, 0.0f, ahead.y * distance}; };
	// The straight reach and the corners come from one measure: the thing is in reach
	EXPECT_TRUE(reach::Solve(now, placeAt(reach::StraightReach(now, 1.0f) - 0.1f)).inRange);
	// A straight reach from the measure of an older body shape stops the walk too far away for the corners of now
	EXPECT_FALSE(reach::Solve(now, placeAt(reach::StraightReach(longer, 1.0f) - 0.1f)).inRange);
}

TEST(CreatureObjectBeliefs, AWalkNearAThingStopsAtTwiceTheRadii)
{
	using openblack::creature_object_actions::NearWalkDistance;
	EXPECT_FLOAT_EQ(NearWalkDistance(1.25f, 0.75f), 4.0f);
	EXPECT_FLOAT_EQ(NearWalkDistance(0.0f, 0.0f), 0.0f);
}

TEST(CreatureObjectBeliefs, AThingHighAboveTheCreatureIsNotPickedUp)
{
	using openblack::creature_object_actions::TooHighToPickUp;
	// Too high only when the rise is more than 5 m and more than the distance between them
	EXPECT_TRUE(TooHighToPickUp(6.0f, 2.0f));
	EXPECT_FALSE(TooHighToPickUp(6.0f, 7.0f));
	EXPECT_FALSE(TooHighToPickUp(5.0f, 2.0f));
	EXPECT_FALSE(TooHighToPickUp(4.0f, 1.0f));
}

TEST(CreatureObjectBeliefs, ABeliefKeepsTheAttributesItLastTookIn)
{
	using openblack::creature_tree::Attribute;
	namespace types = openblack::creature_tree::belief_types;
	const auto villager = [](uint32_t sex, uint32_t onFire) {
		openblack::creature_tree::Belief belief {.type = types::k_Villager};
		belief.Set(Attribute::Sex, sex);
		belief.Set(Attribute::OnFire, onFire);
		return belief;
	};
	Belief belief {.kind = types::k_Villager};
	// A new belief takes every attribute
	TakeIn(belief, true, villager(0, 1));
	ASSERT_TRUE(belief.attributes.has_value());
	EXPECT_EQ(belief.attributes->Value(Attribute::OnFire), 1u);
	// Seen again, it takes the attributes that change with the thing, and keeps the others from the first sight
	TakeIn(belief, false, villager(1, 0));
	EXPECT_EQ(belief.attributes->Value(Attribute::OnFire), 0u);
	EXPECT_EQ(belief.attributes->Value(Attribute::Sex), 0u);
	// A belief about a building keeps every attribute from the first sight
	EXPECT_FALSE(TakesInAgain(types::k_Abode));
	EXPECT_TRUE(TakesInAgain(types::k_Villager));
	openblack::creature_tree::Belief hut {.type = types::k_Abode};
	hut.Set(Attribute::OnFire, 1);
	hut.Set(Attribute::AbodeBeingBuilt, 0);
	Belief building {.kind = types::k_Abode};
	TakeIn(building, true, hut);
	hut.Set(Attribute::OnFire, 0);
	hut.Set(Attribute::AbodeBeingBuilt, 1);
	TakeIn(building, false, hut);
	EXPECT_EQ(building.attributes->Value(Attribute::OnFire), 1u);
	EXPECT_EQ(building.attributes->Value(Attribute::AbodeBeingBuilt), 0u);
}

// The store looks for beliefs about gone things only when things went since it last looked; a copy looks again
TEST(CreatureObjectBeliefs, ItLooksForGoneThingsOnlyWhenThingsWent)
{
	Store store;
	store.Add(Thing(1), k_Forest, {});
	store.Add(Thing(2), k_Flock, {});
	size_t looks = 0;
	const auto goneIsTwo = [&looks](entt::entity thing) {
		++looks;
		return thing == Thing(2);
	};
	store.ForgetIfAnyWent(5, goneIsTwo);
	EXPECT_EQ(store.Size(), 1u);
	EXPECT_EQ(looks, 2u);
	store.ForgetIfAnyWent(5, goneIsTwo);
	EXPECT_EQ(looks, 2u);
	auto copy = store;
	copy.ForgetIfAnyWent(5, goneIsTwo);
	EXPECT_EQ(looks, 3u);
	store.ForgetIfAnyWent(6, [](entt::entity thing) { return thing == Thing(1); });
	EXPECT_EQ(store.Size(), 0u);
}

TEST(CreatureObjectBeliefs, TheFastIndexFindsWhatTheIndexOfTheContentsFinds)
{
	// Many things in and out, each change done to the two indexes: they find the same place for each thing
	ThingIndex index;
	std::unordered_map<entt::entity, BeliefPlace> reference;
	uint32_t state = 12345;
	const auto next = [&state]() {
		state = state * 1103515245u + 12345u;
		return (state >> 8) % 3000u;
	};
	for (uint32_t step = 0; step < 20000; ++step)
	{
		const auto thing = Thing(next());
		if (next() % 3 == 0)
		{
			index.Erase(thing);
			reference.erase(thing);
		}
		else
		{
			const BeliefPlace place {.kind = step % k_KindCount, .slot = step};
			index.Set(thing, place);
			reference[thing] = place;
		}
	}
	EXPECT_EQ(index.Size(), reference.size());
	for (uint32_t n = 0; n < 3000; ++n)
	{
		const auto found = index.Find(Thing(n));
		const auto known = reference.find(Thing(n));
		ASSERT_EQ(found.has_value(), known != reference.end()) << n;
		if (found.has_value())
		{
			EXPECT_EQ(found->kind, known->second.kind);
			EXPECT_EQ(found->slot, known->second.slot);
		}
	}
}

TEST(CreatureObjectBeliefs, TheFastIndexKeepsNoNoThingValue)
{
	ThingIndex index;
	index.Set(entt::null, {.kind = 1, .slot = 2});
	EXPECT_EQ(index.Size(), 0u);
	EXPECT_FALSE(index.Find(entt::null).has_value());
	index.Set(Thing(7), {.kind = 1, .slot = 2});
	index.Erase(Thing(8));
	EXPECT_EQ(index.Size(), 1u);
	index.Clear();
	EXPECT_FALSE(index.Find(Thing(7)).has_value());
}

TEST(CreatureObjectBeliefs, PutBackContentsKeepTheIndexInTheOrderOfTheThings)
{
	// A load can give the things new numbers, thus the saved index can come back out of order. The store keeps the
	// things in the order of their numbers, and the last entry of a thing, as a map that the load fills does.
	Store store;
	store.Add(Thing(30), 6, {});
	store.Add(Thing(10), 6, {});
	store.Add(Thing(20), 7, {});
	auto contents = store.Contents();
	std::ranges::reverse(contents.index);
	// The first entry of thing 20 points to a wrong place, and its last entry to the true place
	contents.index.push_back(contents.index.front());
	contents.index.front().place = contents.index.at(1).place;
	Store loaded;
	loaded.SetContents(contents);
	std::vector<entt::entity> things;
	for (const auto& [thing, at] : loaded.Contents().index)
	{
		things.push_back(thing);
	}
	EXPECT_EQ(things, (std::vector {Thing(10), Thing(20), Thing(30)}));
	ASSERT_NE(loaded.Find(Thing(20)), nullptr);
	EXPECT_EQ(loaded.Find(Thing(20))->kind, 7u);
	EXPECT_EQ(loaded.Find(Thing(40)), nullptr);
	EXPECT_TRUE(loaded.Forget(Thing(10)));
	EXPECT_FALSE(loaded.Forget(Thing(10)));
	EXPECT_EQ(loaded.Size(), 2u);
}

TEST(CreatureObjectBeliefs, AStoreFindsItsBeliefsAfterItsContentsArePutBack)
{
	Store store;
	for (uint32_t n = 0; n < 60; ++n)
	{
		store.Add(Thing(n), k_Forest, {.x = static_cast<int32_t>(n), .z = 0});
	}
	store.Forget(Thing(30));
	Store copy;
	copy.SetContents(store.Contents());
	for (uint32_t n = 0; n < 60; ++n)
	{
		const auto* mine = store.Find(Thing(n));
		const auto* theirs = copy.Find(Thing(n));
		ASSERT_EQ(mine != nullptr, theirs != nullptr) << n;
		if (mine != nullptr)
		{
			EXPECT_EQ(mine->place.x, theirs->place.x);
		}
	}
	// Fifty forests at most: the first ten and the forgotten one are gone
	EXPECT_EQ(copy.Find(Thing(0)), nullptr);
	EXPECT_EQ(copy.Find(Thing(30)), nullptr);
	EXPECT_NE(copy.Find(Thing(59)), nullptr);
}

TEST(CreatureObjectBeliefs, ANewSweepTellsWhereAThingOfThePlanIsOnlyWhenTheLastSweepMissedItWhereItWasBelieved)
{
	SweepTargets found {};
	// Not looked at where it was believed: nothing is told
	EXPECT_FALSE(TellsWhereNow(found, k_PlanThingActedOn, false, false, true));
	found.believedCellSeen.at(k_PlanThingActedOn) = true;
	EXPECT_TRUE(TellsWhereNow(found, k_PlanThingActedOn, false, false, true));
	// The other thing of the plan keeps its own marks
	EXPECT_FALSE(TellsWhereNow(found, k_PlanThingUsed, false, false, true));
	// Seen where it is: the belief knows the place already
	found.cameAcross.at(k_PlanThingActedOn) = true;
	EXPECT_FALSE(TellsWhereNow(found, k_PlanThingActedOn, false, false, true));
}

TEST(CreatureObjectBeliefs, ANewSweepTellsNothingWhileTheBodyActsInAStartedStepOrTheThingIsOutOfTheMap)
{
	SweepTargets found {};
	found.believedCellSeen.at(k_PlanThingUsed) = true;
	// A step that did not start yet, or a body that only stands or walks
	EXPECT_TRUE(TellsWhereNow(found, k_PlanThingUsed, false, true, true));
	EXPECT_TRUE(TellsWhereNow(found, k_PlanThingUsed, true, false, true));
	EXPECT_FALSE(TellsWhereNow(found, k_PlanThingUsed, true, true, true));
	EXPECT_FALSE(TellsWhereNow(found, k_PlanThingUsed, false, false, false));
}

TEST(CreatureObjectBeliefs, ASweepStartsAgainWithNoMarksForTheThingsOfThePlan)
{
	Sweep sweep {};
	EXPECT_TRUE(StartsAgain(sweep));
	sweep.targets.believedCellSeen.at(k_PlanThingActedOn) = true;
	sweep.targets.cameAcross.at(k_PlanThingUsed) = true;
	static_cast<void>(NextCells(sweep, {50, 50}, 0.0f));
	EXPECT_FALSE(StartsAgain(sweep));
	EXPECT_FALSE(sweep.targets.believedCellSeen.at(k_PlanThingActedOn));
	EXPECT_FALSE(sweep.targets.cameAcross.at(k_PlanThingUsed));
}

TEST(CreatureObjectBeliefs, OnlyASightThatChangesWhatTheTestsReadChangesThem)
{
	namespace kinds = openblack::creature_tree::belief_types;
	openblack::creature_tree::Belief attributes {.type = kinds::k_Town};
	attributes.values.at(0) = 3;
	const Belief town {.thing = Thing(1), .kind = kinds::k_Town, .place = {.x = 10, .z = 20}, .attributes = attributes};
	const auto before = TestedOf(town);
	// The same town seen again, though its desire sources moved on, changes nothing that the tests read
	auto again = town;
	again.sourcesTurn = 7;
	again.order = 9;
	EXPECT_FALSE(SightChangesTests(before, again));
	// A new belief, a new place and new attributes change it
	EXPECT_TRUE(SightChangesTests(std::nullopt, town));
	auto moved = town;
	moved.place.x = 11;
	EXPECT_TRUE(SightChangesTests(before, moved));
	auto changed = town;
	changed.attributes->values.at(0) = 4;
	EXPECT_TRUE(SightChangesTests(before, changed));
	auto taken = town;
	taken.attributes.reset();
	EXPECT_TRUE(SightChangesTests(before, taken));
	// A villager or a creature seen again can teach or give attention
	auto villager = town;
	villager.kind = kinds::k_Villager;
	EXPECT_TRUE(SightChangesTests(TestedOf(villager), villager));
	auto creature = town;
	creature.kind = kinds::k_Creature;
	EXPECT_TRUE(SightChangesTests(TestedOf(creature), creature));
}

namespace
{
/// The beliefs of a store as (thing, kind, order), kind by kind, each kind in the order of its places
std::vector<std::tuple<entt::entity, uint32_t, uint64_t>> Listed(const Store& store)
{
	std::vector<std::tuple<entt::entity, uint32_t, uint64_t>> listed;
	for (const auto& belief : store.All())
	{
		listed.emplace_back(belief.thing, belief.kind, belief.order);
	}
	return listed;
}
} // namespace

// The store forgets the gone things in the same order as a walk of the index of its contents, also the no-thing value.
// The places that the next beliefs take are then the same too.
TEST(CreatureObjectBeliefs, ItForgetsGoneThingsAsAWalkOfItsIndexDoes)
{
	std::mt19937 random(777);
	for (int round = 0; round < 60; ++round)
	{
		Store store;
		std::uniform_int_distribution<uint32_t> thingOf(0, 400);
		std::uniform_int_distribution<uint32_t> kindOf(0, 5);
		for (int i = 0; i < 600; ++i)
		{
			const auto n = thingOf(random);
			const auto thing = n == 400 ? entt::null : Thing(n * 37 + 5);
			if (random() % 5 == 0)
			{
				store.Forget(thing);
			}
			else
			{
				store.Add(thing, kindOf(random), {});
			}
		}
		const uint32_t cut = random() % 3;
		const auto gone = [cut](entt::entity thing) {
			return thing == entt::null || (entt::to_integral(thing) / 37) % 3 == cut;
		};
		// The walk of the index of the contents, as the store did it before
		Store walked = store;
		std::vector<std::pair<BeliefPlace, entt::entity>> forgotten;
		for (const auto& [thing, at] : walked.Contents().index)
		{
			if (gone(thing))
			{
				forgotten.emplace_back(at, thing);
			}
		}
		std::ranges::sort(forgotten, [](const auto& a, const auto& b) {
			return std::tie(a.first.kind, a.first.slot) < std::tie(b.first.kind, b.first.slot);
		});
		for (const auto& [at, thing] : forgotten)
		{
			walked.Forget(thing);
		}
		ASSERT_FALSE(forgotten.empty());
		store.ForgetIf(gone);
		ASSERT_EQ(Listed(store), Listed(walked));
		for (uint32_t i = 0; i < 50; ++i)
		{
			const auto kind = kindOf(random);
			store.Add(Thing(100'000 + i), kind, {});
			walked.Add(Thing(100'000 + i), kind, {});
		}
		ASSERT_EQ(Listed(store), Listed(walked));
	}
}

// The things in the list order are the things of the held beliefs in the list order
TEST(CreatureObjectBeliefs, ItGivesTheThingsInTheListOrder)
{
	Store store;
	store.Add(Thing(1), k_Forest, {});
	store.Add(Thing(2), k_Temple, {});
	store.Add(Thing(3), k_Flock, {});
	store.Add(Thing(4), k_Temple, {});
	store.Forget(Thing(2));
	std::vector<entt::entity> things {Thing(99)};
	store.ThingsInListOrder(things);
	std::vector<entt::entity> held;
	for (const auto* belief : store.HeldInListOrder())
	{
		held.push_back(belief->thing);
	}
	EXPECT_EQ(things, held);
	EXPECT_EQ(things.size(), 3u);
}

// The places in the list order hold the beliefs about the things in the same order
TEST(CreatureObjectBeliefs, ItGivesThePlacesOfTheThingsInTheListOrder)
{
	Store store;
	store.Add(Thing(1), k_Forest, {});
	store.Add(Thing(2), k_Temple, {});
	store.Add(Thing(3), k_Flock, {});
	store.Add(Thing(4), k_Temple, {});
	store.Forget(Thing(2));
	std::vector<entt::entity> things;
	std::vector<BeliefPlace> places {{.kind = 7, .slot = 7}};
	store.ThingsInListOrder(things, places);
	ASSERT_EQ(things.size(), places.size());
	for (size_t i = 0; i < things.size(); ++i)
	{
		EXPECT_EQ(store.FindNear(things[i], places[i]), store.Find(things[i]));
		EXPECT_EQ(store.FindNear(things[i], places[i])->thing, things[i]);
	}
}

// A search near a place gives the same belief as a full search, also when the place holds another belief or none
TEST(CreatureObjectBeliefs, ASearchNearAPlaceGivesTheSameBeliefAsAFullSearch)
{
	std::mt19937 random(11);
	for (int round = 0; round < 20; ++round)
	{
		Store store;
		std::vector<BeliefPlace> places;
		for (uint32_t i = 0; i < 400; ++i)
		{
			const auto thing = Thing(1 + random() % 300);
			const auto kind = static_cast<uint32_t>(random() % k_KindCount);
			if (random() % 5 == 0)
			{
				store.Forget(thing);
			}
			else
			{
				store.Add(thing, kind, {});
			}
			places.push_back(
			    {.kind = static_cast<uint32_t>(random() % (k_KindCount + 2)), .slot = static_cast<size_t>(random() % 120)});
		}
		std::vector<entt::entity> things;
		std::vector<BeliefPlace> held;
		store.ThingsInListOrder(things, held);
		places.insert(places.end(), held.begin(), held.end());
		for (uint32_t number = 0; number <= 301; ++number)
		{
			for (const auto& place : places)
			{
				ASSERT_EQ(store.FindNear(Thing(number), place), store.Find(Thing(number)));
			}
		}
		ASSERT_EQ(store.FindNear(entt::null, places.front()), store.Find(entt::null));
	}
}
