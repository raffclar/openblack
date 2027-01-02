/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <vector>

#include <glm/gtx/rotate_vector.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureHurlRules.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/LeashOrders.h"

using namespace openblack;
using namespace openblack::creature_leash_orders;
using creature_mind::Movement;
using creature_mind::ObjectOrder;
using creature_mind::Step;

namespace
{
constexpr float k_Tolerance = 1e-4f;
constexpr uint32_t k_Creature = 1;
constexpr uint32_t k_Cow = 2;
constexpr uint32_t k_Tree = 3;

Leash Held()
{
	return {.worn = true, .creature = k_Creature};
}

Leash TiedTo(uint32_t object)
{
	return {.worn = true, .tiedTo = object, .creature = k_Creature};
}
} // namespace

TEST(LeashOrders, ATapGivesNoOrderWhileATeleportCarriesTheCreature)
{
	auto carried = Held();
	carried.carriedByTeleport = true;
	EXPECT_EQ(OnTap(carried, {.object = k_Cow}), Tap::Normal);
	// A tap on the land is also a normal tap
	EXPECT_EQ(OnTap(carried, {}), Tap::Normal);
}

TEST(LeashOrders, ASingleTapGivesAnOrderAndNeverTies)
{
	EXPECT_EQ(OnTap(Held(), {.object = k_Cow}), Tap::OrderOnThing);
	EXPECT_EQ(OnTap(Held(), {}), Tap::OrderOnLand);
	// A tap on the creature itself is an order on the creature, as on any other thing
	EXPECT_EQ(OnTap(Held(), {.object = k_Creature}), Tap::OrderOnThing);
	// Posts and worship icons aren't ordered on
	EXPECT_EQ(OnTap(Held(), {.object = k_Cow, .leashTarget = false}), Tap::Normal);
	// Tied, or without the leash, a tap is an ordinary tap
	EXPECT_EQ(OnTap(TiedTo(k_Tree), {.object = k_Tree}), Tap::Normal);
	EXPECT_EQ(OnTap(TiedTo(k_Tree), {.object = k_Cow}), Tap::Normal);
	EXPECT_EQ(OnTap({}, {.object = k_Cow}), Tap::Normal);
}

TEST(LeashOrders, ADoubleTapTiesAndUnties)
{
	EXPECT_EQ(OnDoubleTap(Held(), {.object = k_Tree}), Tap::Tie);
	EXPECT_EQ(OnDoubleTap(Held(), {.object = k_Creature}), Tap::Nothing);
	EXPECT_EQ(OnDoubleTap(Held(), {}), Tap::Nothing);
	EXPECT_EQ(OnDoubleTap(Held(), {.object = k_Tree, .leashTarget = false}), Tap::Nothing);
	// A double tap on a miracle bubble gives the miracle. A single tap on it is an order to the creature.
	EXPECT_EQ(OnDoubleTap(Held(), {.object = k_Tree, .miracleBubble = true}), Tap::TapThing);
	EXPECT_EQ(OnTap(Held(), {.object = k_Tree, .miracleBubble = true}), Tap::OrderOnThing);
	// Tied: the tied thing or the creature unties it; anything else does nothing
	EXPECT_EQ(OnDoubleTap(TiedTo(k_Tree), {.object = k_Tree}), Tap::Untie);
	EXPECT_EQ(OnDoubleTap(TiedTo(k_Tree), {.object = k_Creature}), Tap::Untie);
	EXPECT_EQ(OnDoubleTap(TiedTo(k_Tree), {.object = k_Cow}), Tap::Nothing);
	EXPECT_EQ(OnDoubleTap(TiedTo(k_Tree), {}), Tap::Nothing);
	EXPECT_EQ(OnDoubleTap({}, {.object = k_Tree}), Tap::Normal);
}

// In Creature Isle, a double tap does nothing to a thing that a script stopped the leash from acting on
TEST(LeashOrders, ADoubleTapDoesNothingToAThingThatCannotBeLeashed)
{
	EXPECT_EQ(OnDoubleTap(Held(), {.object = k_Tree, .cannotBeLeashed = true}), Tap::Nothing);
	EXPECT_EQ(OnDoubleTap(Held(), {.object = k_Tree, .miracleBubble = true, .cannotBeLeashed = true}), Tap::Nothing);
	// Tied, the double tap unties the leash as before
	EXPECT_EQ(OnDoubleTap(TiedTo(k_Tree), {.object = k_Tree, .cannotBeLeashed = true}), Tap::Untie);
	// A single tap still gives the order
	EXPECT_EQ(OnTap(Held(), {.object = k_Tree, .cannotBeLeashed = true}), Tap::OrderOnThing);
}

TEST(LeashOrders, TheLeashToolTips)
{
	EXPECT_EQ(ToolTipFor(Held(), {}), k_FocusCreatureTip);
	EXPECT_EQ(ToolTipFor(Held(), {.object = k_Tree, .leashTarget = true, .developmentPhase = 4}), k_AttachLeashTip);
	// Too young to be tied, over itself, a post, or a miracle bubble: no tip
	EXPECT_EQ(ToolTipFor(Held(), {.object = k_Tree, .leashTarget = true, .developmentPhase = 3}), std::nullopt);
	EXPECT_EQ(ToolTipFor(Held(), {.object = k_Creature, .leashTarget = true, .developmentPhase = 4}), std::nullopt);
	EXPECT_EQ(ToolTipFor(Held(), {.object = k_Tree, .leashTarget = false, .developmentPhase = 4}), std::nullopt);
	EXPECT_EQ(ToolTipFor(Held(), {.object = k_Tree, .leashTarget = true, .miracleBubble = true, .developmentPhase = 4}),
	          std::nullopt);
	EXPECT_EQ(ToolTipFor(TiedTo(k_Tree), {.object = k_Tree}), k_DetachLeashTip);
	EXPECT_EQ(ToolTipFor(TiedTo(k_Tree), {}), std::nullopt);
	EXPECT_EQ(ToolTipFor({}, {}), std::nullopt);
}

TEST(LeashOrders, SomeStatesRefuseOrders)
{
	EXPECT_TRUE(TakesOrders({}));
	EXPECT_FALSE(TakesOrders({.leashWorks = false}));
	EXPECT_FALSE(TakesOrders({.life = 0.0f}));
	EXPECT_FALSE(TakesOrders({.exhaustion = 1.0f}));
	EXPECT_TRUE(TakesOrders({.exhaustion = 0.99f}));
	// Frozen by a miracle, its mind is stopped
	EXPECT_FALSE(TakesOrders({.frozen = true}));
	// Under a script's control it still acts on a thing, but isn't sent anywhere
	EXPECT_TRUE(TakesOrders({.scriptControlled = true}));
	EXPECT_FALSE(TakesGroundOrders({.scriptControlled = true}));
	EXPECT_TRUE(TakesGroundOrders({}));
	EXPECT_FALSE(TakesGroundOrders({.frozen = true}));
	// Held in a hand, it takes no order
	EXPECT_FALSE(TakesOrders({.held = true}));
	EXPECT_FALSE(TakesGroundOrders({.held = true}));
}

TEST(LeashOrders, AnOrderStopsTheCopyOfThePlayerWhileTheMindRuns)
{
	// The copy stops also when the creature then does not take the order
	EXPECT_TRUE(StopsCopying({}));
	EXPECT_TRUE(StopsCopying({.leashWorks = false}));
	EXPECT_TRUE(StopsCopying({.exhaustion = 1.0f}));
	EXPECT_TRUE(StopsCopying({.held = true}));
	EXPECT_TRUE(StopsCopying({.scriptControlled = true}));
	// A frozen mind does nothing
	EXPECT_FALSE(StopsCopying({.frozen = true}));
}

TEST(LeashOrders, TheLandSendsItThere)
{
	const glm::vec2 place {100.0f, 50.0f};
	const auto walk = OnGround(place, {.reachable = place, .height = 5.0f});
	EXPECT_EQ(walk.kind, GroundOrder::Kind::MoveTo);
	EXPECT_NEAR(walk.arrival, 5.0f, k_Tolerance);
	EXPECT_FALSE(walk.runAndWait);
	EXPECT_TRUE(walk.acknowledged);
	EXPECT_TRUE(walk.marked);
	// No nearer than 8 metres for a big creature
	EXPECT_NEAR(OnGround(place, {.reachable = place, .height = 20.0f}).arrival, 8.0f, k_Tolerance);
	// Told again before it's done, it runs and waits
	EXPECT_TRUE(OnGround(place, {.reachable = place, .orderInForce = true, .height = 5.0f}).runAndWait);
}

TEST(LeashOrders, AnUnreachablePlace)
{
	const glm::vec2 place {100.0f, 50.0f};
	const glm::vec2 nearest {98.0f, 50.0f};
	const auto nearer = OnGround(place, {.reachable = nearest, .placeReachable = false, .height = 5.0f});
	EXPECT_EQ(nearer.kind, GroundOrder::Kind::MoveTo);
	EXPECT_EQ(nearer.point, nearest);
	const auto none = OnGround(place, {.reachable = std::nullopt, .placeReachable = false, .height = 5.0f});
	EXPECT_EQ(none.kind, GroundOrder::Kind::Inaccessible);
	EXPECT_FALSE(none.acknowledged);
	EXPECT_FALSE(none.marked);
}

TEST(LeashOrders, TheSeaAFieldAndHome)
{
	const glm::vec2 place {0.0f};
	EXPECT_EQ(OnGround(place, {.reachable = place, .water = true, .thirsty = true}).kind, GroundOrder::Kind::Drink);
	EXPECT_EQ(OnGround(place, {.reachable = place, .water = true}).kind, GroundOrder::Kind::LookAtReflection);
	EXPECT_EQ(OnGround(place, {.reachable = place, .field = true}).kind, GroundOrder::Kind::ActOnField);
	const Ground home {
	    .reachable = place, .playerHasCitadel = true, .exhaustion = 0.2f, .distanceFromHome = 11.0f, .height = 5.0f};
	EXPECT_EQ(OnGround(place, home).kind, GroundOrder::Kind::SleepAtHome);
	auto far = home;
	far.distanceFromHome = 12.0f;
	EXPECT_EQ(OnGround(place, far).kind, GroundOrder::Kind::MoveTo);
	auto rested = home;
	rested.exhaustion = 0.1f;
	EXPECT_EQ(OnGround(place, rested).kind, GroundOrder::Kind::MoveTo);
	auto noCitadel = home;
	noCitadel.playerHasCitadel = false;
	EXPECT_EQ(OnGround(place, noCitadel).kind, GroundOrder::Kind::MoveTo);
	auto asleep = home;
	asleep.sleeping = true;
	EXPECT_EQ(OnGround(place, asleep).kind, GroundOrder::Kind::MoveTo);
}

TEST(LeashOrders, CarryingItPutsDownOrThrows)
{
	const glm::vec2 place {0.0f};
	const auto put = OnGround(place, {.carrying = true, .height = 5.0f});
	EXPECT_EQ(put.kind, GroundOrder::Kind::PutDownAt);
	EXPECT_NEAR(put.arrival, 5.0f, k_Tolerance);
	const auto angry = OnGround(place, {.carrying = true, .leash = LeashType::Evil, .height = 5.0f});
	EXPECT_EQ(angry.kind, GroundOrder::Kind::ThrowAt);
	EXPECT_NEAR(angry.arrival, 40.0f, k_Tolerance);
	EXPECT_EQ(OnGround(place, {.carrying = true, .placeReachable = false, .height = 5.0f}).kind, GroundOrder::Kind::ThrowAt);
}

TEST(LeashOrders, WhatAThingIsTriedWith)
{
	using enum Attempt;
	EXPECT_EQ(OnThing({.forest = true}), std::vector {GoToForest});
	EXPECT_EQ(OnThing({.fishFarm = true, .hungry = true, .knowsFishing = true, .energy = 0.5f}), std::vector {FishAndEat});
	EXPECT_FALSE(Acknowledges(OnThing({.fishFarm = true, .hungry = true, .knowsFishing = true, .energy = 0.5f})));
	// Full, or not knowing how, a fish farm is like anything else
	EXPECT_EQ(OnThing({.fishFarm = true, .hungry = true, .knowsFishing = true, .energy = 1.0f}), (std::vector {Desires, Look}));
	EXPECT_EQ(OnThing({.liftable = true}), std::vector {Hold});
	EXPECT_EQ(OnThing({}), (std::vector {Desires, Look}));
	// The desires choose twice when it carries something, as the game asks them again before it gives up
	EXPECT_EQ(OnThing({.carrying = true}), (std::vector {Desires, Desires, Look}));
	EXPECT_EQ(OnThing({.carrying = true, .liftable = true}), (std::vector {Desires, Desires, Hold}));
	EXPECT_TRUE(Acknowledges(OnThing({})));
}

// Told again to fish, the creature does not run. The order to fish teaches nothing on the leashes that teach.
TEST(LeashOrders, AnOrderToFishTeachesNothingAndDoesNotMakeTheCreatureRun)
{
	using enum Attempt;
	EXPECT_EQ(AfterOrderOf(FishAndEat), (AfterOrder {.runsWhenToldAgain = false, .teaches = false}));
	for (const auto attempt : {Desires, Fight, Hold, Look, Hurl})
	{
		EXPECT_EQ(AfterOrderOf(attempt), (AfterOrder {.runsWhenToldAgain = true, .teaches = true}));
	}
}

// In Creature Isle, a creature on a leash only throws what it carries: at the egg on each leash, and at anything on the
// aggression leash. The base game has no such rule.
TEST(LeashOrders, TheCreatureOfTheIsleThrowsWhatItCarries)
{
	using enum Attempt;
	const Thing egg {.carrying = true, .leash = LeashType::Rope, .onlyHurls = true, .egg = true};
	EXPECT_EQ(OnThing(egg), std::vector {Hurl});
	EXPECT_EQ(OnThing({.carrying = true, .leash = LeashType::Evil, .onlyHurls = true}), std::vector {Hurl});
	EXPECT_TRUE(OnThing({.carrying = true, .leash = LeashType::Good, .onlyHurls = true}).empty());
	EXPECT_TRUE(OnThing({.carrying = true, .liftable = true, .leash = LeashType::Rope, .onlyHurls = true}).empty());
	// With empty hands the egg is as any other thing
	EXPECT_EQ(OnThing({.leash = LeashType::Rope, .onlyHurls = true, .egg = true}), (std::vector {Desires, Look}));
	EXPECT_TRUE(Acknowledges({Hurl}));
	const auto interruption = OnThingInterrupts({Hurl});
	EXPECT_TRUE(interruption.hurries);
	EXPECT_TRUE(interruption.stopsWalk);
	EXPECT_TRUE(interruption.endsBody);
}

// In Creature Isle, a creature told to act on a ball kicks it around, also when it carries a thing. It does not nod and
// does not hurry. A fish farm comes first.
TEST(LeashOrders, TheCreatureOfTheIsleKicksABallAround)
{
	using enum Attempt;
	EXPECT_EQ(OnThing({.kickable = true}), std::vector {KickBall});
	EXPECT_EQ(OnThing({.carrying = true, .leash = LeashType::Evil, .onlyHurls = true, .kickable = true}),
	          std::vector {KickBall});
	EXPECT_EQ(OnThing({.fishFarm = true, .hungry = true, .knowsFishing = true, .energy = 0.5f, .kickable = true}),
	          std::vector {FishAndEat});
	EXPECT_FALSE(Acknowledges({KickBall}));
	const auto interruption = OnThingInterrupts({KickBall});
	EXPECT_FALSE(interruption.hurries);
	EXPECT_TRUE(interruption.stopsWalk);
	EXPECT_TRUE(interruption.endsBody);
}

// The base game kicks nothing on an order. Creature Isle kicks a football, the toy ball, the bowling ball and the ball of
// the trial of Yax.
TEST(LeashOrders, OnlyCreatureIsleKicksTheBallsOnAnOrder)
{
	const auto base = KickRulesOf(edition::Edition::Base);
	const auto isle = KickRulesOf(edition::Edition::CreatureIsle);
	EXPECT_FALSE(KicksOnOrder(base, true, std::nullopt));
	EXPECT_FALSE(KicksOnOrder(base, false, MobileStaticInfo::ToyBall));
	EXPECT_TRUE(KicksOnOrder(isle, true, std::nullopt));
	EXPECT_TRUE(KicksOnOrder(isle, false, MobileStaticInfo::ToyBall));
	EXPECT_TRUE(KicksOnOrder(isle, false, MobileStaticInfo::ToyBowlingBall));
	EXPECT_TRUE(KicksOnOrder(isle, false, static_cast<MobileStaticInfo>(74)));
	EXPECT_FALSE(KicksOnOrder(isle, false, MobileStaticInfo::ToyCuddly));
	EXPECT_FALSE(KicksOnOrder(isle, false, std::nullopt));
}

TEST(LeashOrders, OnlyTheIsleHasTheEgg)
{
	using openblack::edition::Edition;
	namespace hurl = openblack::creature_hurl;
	EXPECT_EQ(hurl::RulesOf(Edition::Base), hurl::Rules {});
	const auto isle = hurl::RulesOf(Edition::CreatureIsle);
	EXPECT_TRUE(isle.leashedOnlyHurls);
	EXPECT_TRUE(hurl::IsEgg(isle, static_cast<openblack::MobileStaticInfo>(73)));
	EXPECT_FALSE(hurl::IsEgg(isle, openblack::MobileStaticInfo::Rock));
	EXPECT_FALSE(hurl::IsEgg(isle, std::nullopt));
	EXPECT_FALSE(hurl::IsEgg(hurl::RulesOf(Edition::Base), static_cast<openblack::MobileStaticInfo>(73)));
	EXPECT_FALSE(hurl::IsEgg(hurl::RulesOf(Edition::Base), std::nullopt));
}

TEST(LeashOrders, TheAggressionLeashFightsCreaturesNearEnough)
{
	using enum Attempt;
	const Thing near {.creature = true, .distance = 39.0f, .leash = LeashType::Evil, .height = 5.0f};
	EXPECT_EQ(OnThing(near), (std::vector {Fight, Look}));
	auto far = near;
	far.distance = 40.0f;
	EXPECT_EQ(OnThing(far), (std::vector {Desires, Look}));
	auto kind = near;
	kind.leash = LeashType::Good;
	EXPECT_EQ(OnThing(kind), (std::vector {Desires, Look}));
	auto carrying = near;
	carrying.carrying = true;
	EXPECT_EQ(OnThing(carrying), (std::vector {Desires, Fight, Look}));
}

TEST(LeashOrders, TheAggressionLeashOnItselfIsAFightWithItself)
{
	using enum Attempt;
	// The creature itself is a creature at no distance
	const Thing itself {.creature = true, .distance = 0.0f, .leash = LeashType::Evil, .height = 5.0f};
	EXPECT_EQ(OnThing(itself), (std::vector {Fight, Look}));
	auto rope = itself;
	rope.leash = LeashType::Rope;
	EXPECT_EQ(OnThing(rope), (std::vector {Desires, Look}));
}

TEST(LeashOrders, TheFightWithItselfStartsAsEachFightStarts)
{
	const auto agenda = FightItself(k_Creature);
	ASSERT_EQ(agenda.size(), 3u);
	// It asks itself to fight, looking at itself
	EXPECT_EQ(agenda[0].kind, Step::Kind::RequestPartner);
	EXPECT_EQ(agenda[0].object, k_Creature);
	EXPECT_EQ(agenda[0].request, creature_friendship::RequestKind::Fight);
	ASSERT_TRUE(agenda[0].gaze.has_value());
	EXPECT_EQ(agenda[0].gaze->object, k_Creature);
	// It shows its anger as it asks and as it gives the order, as each fight does
	EXPECT_EQ(agenda[0].face, creature_face::Cue::Anger);
	EXPECT_EQ(agenda[2].face, creature_face::Cue::Anger);
	// It makes itself stand still in its mind
	EXPECT_EQ(agenda[1].kind, Step::Kind::Demobilise);
	EXPECT_EQ(agenda[1].object, k_Creature);
	// It orders itself to turn and face itself for a tenth of a second
	EXPECT_EQ(agenda[2].kind, Step::Kind::Order);
	EXPECT_EQ(agenda[2].object, k_Creature);
	ASSERT_NE(agenda[2].ordered, nullptr);
	EXPECT_EQ(agenda[2].ordered->kind, Step::Kind::Move);
	EXPECT_EQ(agenda[2].ordered->movement.kind, Movement::Kind::TurnToFaceObject);
	EXPECT_EQ(agenda[2].ordered->movement.object, k_Creature);
	EXPECT_EQ(agenda[2].ordered->seconds, 0.1f);
	// The order looks at itself, so its head looks straight ahead
	ASSERT_TRUE(agenda[2].gaze.has_value());
	EXPECT_EQ(agenda[2].gaze->object, k_Creature);
}

TEST(LeashOrders, Agendas)
{
	const auto walk = MoveTo({10.0f, 20.0f}, 5.0f, false, 0.0f);
	ASSERT_EQ(walk.size(), 1u);
	EXPECT_EQ(walk[0].movement.kind, Movement::Kind::ToPoint);
	EXPECT_FALSE(walk[0].movement.run);
	EXPECT_NEAR(walk[0].movement.maxDistance, 5.0f, k_Tolerance);
	const auto run = MoveTo({10.0f, 20.0f}, 5.0f, true, 3.0f);
	ASSERT_EQ(run.size(), 2u);
	EXPECT_TRUE(run[0].movement.run);
	EXPECT_EQ(run[1].kind, Step::Kind::Wait);
	EXPECT_NEAR(run[1].seconds, 3.0f, k_Tolerance);

	// Two to five seconds, in whole turns
	EXPECT_NEAR(RunWaitSeconds(0.0f, 10.0f), 2.0f, k_Tolerance);
	EXPECT_NEAR(RunWaitSeconds(2.97f, 10.0f), 4.9f, k_Tolerance);
	EXPECT_NEAR(HoldSeconds(5.0f, 10.0f), 45.0f, k_Tolerance);
	// 2.1 seconds at ten turns a second: the float product is 21, so the wait is 21 whole turns
	EXPECT_EQ(RunWaitSeconds(0.1f, 10.0f), 21.0f / 10.0f);
	// Only a run draws the random part of its wait, below three seconds; a walk draws nothing
	std::vector<float> limits;
	const auto draw = [&limits](float limit) {
		limits.push_back(limit);
		return 1.5f;
	};
	EXPECT_EQ(RunWaitExtraSeconds(true, draw), 1.5f);
	EXPECT_EQ(limits, (std::vector<float> {3.0f}));
	EXPECT_EQ(RunWaitExtraSeconds(false, draw), 0.0f);
	EXPECT_EQ(limits.size(), 1u);

	const auto put = PutDownAt({1.0f, 2.0f}, 5.0f);
	ASSERT_EQ(put.size(), 2u);
	EXPECT_EQ(put[1].order.kind, ObjectOrder::Kind::Discard);
	// The put-down animation, which lets go of the thing at rest, not the toss
	EXPECT_EQ(put[1].order.animation, 97u);
	const auto thrown = ThrowAt({1.0f, 2.0f}, 5.0f);
	ASSERT_EQ(thrown.size(), 2u);
	EXPECT_EQ(thrown[0].movement.kind, Movement::Kind::ToThrowAtPoint);
	EXPECT_EQ(thrown[0].movement.point, glm::vec2(1.0f, 2.0f));
	EXPECT_NEAR(thrown[0].movement.maxDistance, 40.0f, k_Tolerance);
	EXPECT_EQ(thrown[1].order.kind, ObjectOrder::Kind::Throw);

	const auto hold = Hold(k_Cow, false, 2u, 40.0f);
	ASSERT_EQ(hold.size(), 4u);
	EXPECT_EQ(hold[0].order.kind, ObjectOrder::Kind::PickUp);
	// It turns to the camera with its head on the camera and a face that shows its attitude to the player
	EXPECT_EQ(hold[1].movement.kind, Movement::Kind::TurnToFaceCamera);
	EXPECT_TRUE(hold[1].main);
	ASSERT_TRUE(hold[1].gaze.has_value());
	EXPECT_TRUE(hold[1].gaze->camera);
	EXPECT_EQ(hold[1].face, creature_face::Cue::AttitudeToPlayer);
	EXPECT_EQ(hold[2].order.kind, ObjectOrder::Kind::Keep);
	EXPECT_EQ(hold[2].order.animation, 102u);
	EXPECT_EQ(hold[3].kind, Step::Kind::Wait);
	EXPECT_EQ(Hold(k_Cow, true, std::nullopt, 40.0f).size(), 2u);

	// Home to sleep: the yawn first, then the walk, then the sleep
	const std::vector<Step> sleep {{.kind = Step::Kind::Action, .animation = 57},
	                               {.kind = Step::Kind::Static},
	                               {.kind = Step::Kind::Action, .animation = 63}};
	const auto home = SleepAtHome({5.0f, 5.0f}, 20.0f, sleep);
	ASSERT_EQ(home.size(), 4u);
	EXPECT_EQ(home[0].animation, 57u);
	EXPECT_EQ(home[1].kind, Step::Kind::Move);
	EXPECT_NEAR(home[1].movement.maxDistance, 5.0f, k_Tolerance);
	EXPECT_EQ(home[2].kind, Step::Kind::Static);
}

TEST(LeashOrders, TheMarker)
{
	EXPECT_NEAR(MarkerOverLand({1.0f, 10.0f, 2.0f}).y, 12.0f, k_Tolerance);
	EXPECT_NEAR(MarkerOverThing({1.0f, 10.0f, 2.0f}, 6.0f).y, 18.0f, k_Tolerance);
	// The ape's hand, the cow's hoof, the horse's shoe, the chicken's smiley, and the first for anything past them
	EXPECT_EQ(FootprintCell(0), 0);
	EXPECT_EQ(FootprintCell(1), 2);
	EXPECT_EQ(FootprintCell(6), 3);
	EXPECT_EQ(FootprintCell(17), 7);
	EXPECT_EQ(FootprintCell(18), 0);
}

TEST(LeashOrders, TheFootprintInTheMarker)
{
	// A ring 1.0 wide and 0.6 high, in half sizes
	const glm::vec2 ring {1.0f, 0.6f};
	const auto size = FootprintSize(ring);
	EXPECT_NEAR(size.x, 0.42f, k_Tolerance);
	EXPECT_NEAR(size.y, 0.49f, k_Tolerance);
	// After the turn, the right edge of the picture is at the top and the top of the picture is at the left
	const auto right = glm::rotate(glm::vec2(size.x, 0.0f), k_FootprintTurn);
	const auto top = glm::rotate(glm::vec2(0.0f, size.y), k_FootprintTurn);
	EXPECT_NEAR(right.x, 0.0f, k_Tolerance);
	EXPECT_NEAR(right.y, 0.7f * ring.y, k_Tolerance);
	EXPECT_NEAR(top.x, -0.49f * ring.x, k_Tolerance);
	EXPECT_NEAR(top.y, 0.0f, k_Tolerance);
}

TEST(LeashOrders, TheMarkerShowsOnlyWithTheLand)
{
	EXPECT_TRUE(MarkerShown(false, false));
	// Not in the temple
	EXPECT_FALSE(MarkerShown(true, false));
	// Not under a video that covers the screen, or behind the falling spell's film
	EXPECT_FALSE(MarkerShown(false, true));
	EXPECT_FALSE(MarkerShown(true, true));
}

TEST(LeashOrders, TheOrderToSleepAtHomeIsAnActionOfTheTable)
{
	// The plan keeps a record only of an action that the table has
	EXPECT_EQ(k_SleepAction, "SleepAtHome");
	const auto* executor = creature_plan_actions::For(k_SleepAction);
	ASSERT_NE(executor, nullptr);
	EXPECT_EQ(executor->action, "SleepAtHome");
}

TEST(LeashOrders, ACreatureThatMayNotDropIsOrderedAsWithEmptyHands)
{
	constexpr auto k_Isle = GroundOrderRuleOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_TRUE(CarriesForGroundOrder(k_Isle, true, true));
	// In Creature Isle, a script stopped the drop: the creature walks to the place and keeps the thing
	EXPECT_FALSE(CarriesForGroundOrder(k_Isle, true, false));
	EXPECT_FALSE(CarriesForGroundOrder(k_Isle, false, true));
	EXPECT_FALSE(CarriesForGroundOrder(k_Isle, false, false));
}

TEST(LeashOrders, TheBaseGameLooksOnlyAtWhatTheCreatureHolds)
{
	constexpr auto k_Base = GroundOrderRuleOf(openblack::edition::Edition::Base);
	EXPECT_TRUE(CarriesForGroundOrder(k_Base, true, true));
	EXPECT_TRUE(CarriesForGroundOrder(k_Base, true, false));
	EXPECT_FALSE(CarriesForGroundOrder(k_Base, false, false));
}

TEST(LeashOrders, ADyingCreatureThatIsVeryWeakRefusesOrdersInCreatureIsle)
{
	constexpr auto k_Isle = OrderRulesOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_TRUE(RefusesWhileDying(k_Isle, true, 0.0f, 1.0f, 0.0f));
	EXPECT_TRUE(RefusesWhileDying(k_Isle, true, 1.0f, 0.0f, 0.0f));
	EXPECT_TRUE(RefusesWhileDying(k_Isle, true, 1.0f, 1.0f, 1.0f));
	// The limits themselves do not refuse
	EXPECT_FALSE(RefusesWhileDying(k_Isle, true, 0.01f, 0.01f, 0.99f));
	EXPECT_FALSE(RefusesWhileDying(k_Isle, false, 0.0f, 0.0f, 1.0f));
	EXPECT_FALSE(RefusesWhileDying(OrderRulesOf(openblack::edition::Edition::Base), true, 0.0f, 0.0f, 1.0f));
}

TEST(LeashOrders, TheCreatureKnowsWaterAfterMoreThanSevenTenthsOfTheCasts)
{
	EXPECT_FALSE(SawEnoughWater(0, 10.0f));
	EXPECT_FALSE(SawEnoughWater(6, 10.0f));
	EXPECT_TRUE(SawEnoughWater(8, 10.0f));
	EXPECT_FALSE(SawEnoughWater(8, 0.0f));
}

TEST(LeashOrders, AFieldIsWateredOnTheCompassionLeashAndEatenFromOtherwise)
{
	using openblack::LeashType;
	const Thing watered {.carrying = true, .leash = LeashType::Good, .field = true, .knowsWater = true, .townNear = true};
	EXPECT_EQ(OnThing(watered), (std::vector {Attempt::WaterField}));
	auto thing = watered;
	thing.knowsWater = false;
	EXPECT_EQ(OnThing(thing), (std::vector {Attempt::EatFromField}));
	thing = watered;
	thing.townNear = false;
	EXPECT_EQ(OnThing(thing), (std::vector {Attempt::EatFromField}));
	thing = watered;
	thing.leash = LeashType::Rope;
	EXPECT_EQ(OnThing(thing), (std::vector {Attempt::EatFromField}));
	// The creature does not nod, and it does not hurry
	EXPECT_FALSE(Acknowledges({Attempt::WaterField}));
	EXPECT_FALSE(Acknowledges({Attempt::EatFromField}));
	EXPECT_FALSE(OnThingInterrupts({Attempt::EatFromField}).hurries);
	// Both are actions of the table
	EXPECT_NE(creature_plan_actions::For(k_WaterFieldAction), nullptr);
	EXPECT_NE(creature_plan_actions::For(k_EatFromFieldAction), nullptr);
}

TEST(LeashOrders, OnlyCreatureIsleHasTheNewOrderRules)
{
	constexpr auto k_Base = OrderRulesOf(openblack::edition::Edition::Base);
	EXPECT_FALSE(k_Base.actsOnFields);
	EXPECT_FALSE(k_Base.teleportsToRegion);
	EXPECT_TRUE(k_Base.tellsThatItObeys);
	constexpr auto k_Isle = OrderRulesOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_TRUE(k_Isle.actsOnFields);
	EXPECT_TRUE(k_Isle.teleportsToRegion);
	EXPECT_FALSE(k_Isle.tellsThatItObeys);
}
