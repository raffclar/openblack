/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/LeashRules.h"

using namespace openblack;
using namespace openblack::creature_leash;
using creature_desires::Desire;

namespace
{
constexpr float k_Tolerance = 1e-4f;
}

TEST(LeashRules, HandLengthsGrowWithTheCreature)
{
	const auto one = InHand(1.0f);
	EXPECT_NEAR(one.slack, 32.5f, k_Tolerance);
	EXPECT_NEAR(one.max, 77.0f, k_Tolerance);
	const auto two = InHand(2.0f);
	EXPECT_NEAR(two.slack, 43.0f, k_Tolerance);
	EXPECT_NEAR(two.max, 122.0f, k_Tolerance);
}

TEST(LeashRules, TiedLengths)
{
	EXPECT_NEAR(TiedToThing(50.0f).max, 180.0f, k_Tolerance);
	EXPECT_NEAR(TiedToThing(200.0f).max, 300.0f, k_Tolerance);
	EXPECT_NEAR(TiedToThing(200.0f).slack, 150.0f, k_Tolerance);
	EXPECT_NEAR(TiedToThing(1000.0f).max, 360.0f, k_Tolerance);
	// A tree: six times the height of the creature, with a maximum of 40
	EXPECT_FLOAT_EQ(TiedToTree(4.0f).max, 24.0f);
	EXPECT_FLOAT_EQ(TiedToTree(4.0f).slack, 12.0f);
	EXPECT_FLOAT_EQ(TiedToTree(6.0f).max, 36.0f);
	EXPECT_FLOAT_EQ(TiedToTree(7.0f).max, 40.0f);
	EXPECT_FLOAT_EQ(TiedToTree(15.0f).max, 40.0f);
	EXPECT_FLOAT_EQ(TiedToTree(15.0f).slack, 20.0f);
}

TEST(LeashRules, EachLeashLooksItsOwn)
{
	EXPECT_FLOAT_EQ(LookFor(LeashType::Evil).v0, 0.375f);
	EXPECT_FLOAT_EQ(LookFor(LeashType::Evil).v1, 0.5f);
	EXPECT_FLOAT_EQ(LookFor(LeashType::Rope).v0, 0.125f);
	EXPECT_FLOAT_EQ(LookFor(LeashType::Good).v0, 0.25f);
	EXPECT_FLOAT_EQ(LookFor(LeashType::Good).halfWidth, 0.225f);
	EXPECT_FLOAT_EQ(LookFor(LeashType::Rope).halfWidth, 0.15f);
}

TEST(LeashRules, LeashesForceTheirFeelings)
{
	EXPECT_EQ(ForcedDesireFor(LeashType::Evil), Desire::Anger);
	EXPECT_EQ(ForcedDesireFor(LeashType::Good), Desire::Compassion);
	EXPECT_FALSE(ForcedDesireFor(LeashType::Rope).has_value());
	EXPECT_EQ(MiracleSightingWeight(true), 3u);
	EXPECT_EQ(MiracleSightingWeight(false), 1u);
}

TEST(LeashRules, Confinement)
{
	EXPECT_TRUE(FreeOfHome(139.0f, true));
	EXPECT_FALSE(FreeOfHome(141.0f, true));
	EXPECT_FALSE(FreeOfHome(10.0f, false));
	EXPECT_TRUE(IsConfined(k_HomeConfinement, false, true));
	EXPECT_FALSE(IsConfined(0.0f, false, true));
	// On a leash that doesn't work, it isn't kept anywhere
	EXPECT_FALSE(IsConfined(12.0f, true, false));
	EXPECT_TRUE(IsConfined(12.0f, true, true));
}

TEST(LeashRules, ACreatureThatWantsToHangAroundAtHomeActsOnATemplePartOutOfTheArea)
{
	EXPECT_FALSE(AreaStopsAct(true, true));
	// Other desires and other things stay inside the area
	EXPECT_TRUE(AreaStopsAct(false, true));
	EXPECT_TRUE(AreaStopsAct(true, false));
	EXPECT_TRUE(AreaStopsAct(false, false));
}

TEST(LeashRules, TheAreaRefusesAWalkPastItsRadius)
{
	constexpr AgendaArea k_Home {.radius = 10.0f, .centre = {100.0f, 200.0f}};
	EXPECT_TRUE(RefusesWalk(k_Home, {106.0f, 208.1f}));
	// At the radius or nearer, the walk goes ahead
	EXPECT_FALSE(RefusesWalk(k_Home, {106.0f, 208.0f}));
	EXPECT_FALSE(RefusesWalk(k_Home, {100.0f, 200.0f}));
	// No area holds it, or it is on a leash that does not work
	EXPECT_FALSE(RefusesWalk({.radius = 0.0f}, {50.0f, 50.0f}));
	EXPECT_FALSE(RefusesWalk({.radius = 10.0f, .leashed = true, .leashWorks = false}, {50.0f, 50.0f}));
	// It walks back into the area, a script controls it, or it goes to a teleport stone
	EXPECT_FALSE(RefusesWalk({.radius = 10.0f, .walkingBack = true}, {50.0f, 50.0f}));
	EXPECT_FALSE(RefusesWalk({.radius = 10.0f, .scriptControlled = true}, {50.0f, 50.0f}));
	EXPECT_FALSE(RefusesWalk({.radius = 10.0f, .toTeleport = true}, {50.0f, 50.0f}));
}

TEST(LeashRules, InCreatureIsleTheAreaOfATykeRefusesAWalkPastItsLargestDistanceFromHome)
{
	AgendaArea tyke {.radius = 100.0f, .centre = {0.0f, 0.0f}};
	tyke.tykeHome = AgendaArea::TykeHome {.home = {30.0f, 40.0f}, .largest = 50.0f};
	// The walk is in the area, but further than 50 from the home
	EXPECT_TRUE(RefusesWalk(tyke, {-30.0f, -40.1f}));
	// At the largest distance or nearer, the walk goes ahead
	EXPECT_FALSE(RefusesWalk(tyke, {0.0f, 0.0f}));
	EXPECT_FALSE(RefusesWalk(tyke, {60.0f, 80.0f}));
	// The walk to a teleport stone still keeps to the home, but not to the area
	tyke.toTeleport = true;
	EXPECT_TRUE(RefusesWalk(tyke, {-30.0f, -40.1f}));
	tyke.tykeHome->largest = 1000.0f;
	EXPECT_FALSE(RefusesWalk(tyke, {500.0f, 0.0f}));
	// No area holds it, it walks back into the area, or a script controls it
	tyke.toTeleport = false;
	tyke.tykeHome->largest = 0.0f;
	EXPECT_FALSE(RefusesWalk({.radius = 0.0f, .tykeHome = tyke.tykeHome}, {50.0f, 50.0f}));
	EXPECT_FALSE(RefusesWalk({.radius = 100.0f, .walkingBack = true, .tykeHome = tyke.tykeHome}, {50.0f, 50.0f}));
	EXPECT_FALSE(RefusesWalk({.radius = 100.0f, .scriptControlled = true, .tykeHome = tyke.tykeHome}, {50.0f, 50.0f}));
	// A tyke with the distance of a new creature cannot walk away from its home
	EXPECT_TRUE(RefusesWalk(tyke, {30.0f, 40.5f}));
}

TEST(LeashRules, WalksBackWhenFurtherThanTheRadius)
{
	constexpr Confinement k_Out {.radius = 77.0f, .leashed = true, .distance = 80.0f};
	EXPECT_TRUE(WalksBack(k_Out));
	// At the radius or nearer, it stays
	EXPECT_FALSE(WalksBack({.radius = 77.0f, .leashed = true, .distance = 77.0f}));
	// No area holds it
	EXPECT_FALSE(WalksBack({.radius = 0.0f, .distance = 80.0f}));
}

TEST(LeashRules, OrdersCopiesScriptsAndBadLandStopTheWalkBack)
{
	constexpr Confinement k_Out {.radius = 77.0f, .leashed = true, .distance = 80.0f};
	auto check = k_Out;
	check.leashWorks = false;
	EXPECT_FALSE(WalksBack(check));
	check = k_Out;
	check.orderInForce = true;
	EXPECT_FALSE(WalksBack(check));
	check = k_Out;
	check.mimicking = true;
	EXPECT_FALSE(WalksBack(check));
	check = k_Out;
	check.scriptControlled = true;
	EXPECT_FALSE(WalksBack(check));
	check = k_Out;
	check.teleporting = true;
	EXPECT_FALSE(WalksBack(check));
	check = k_Out;
	check.centreOpen = false;
	EXPECT_FALSE(WalksBack(check));
}

TEST(LeashRules, WalksBackAgainOnlyWhenTheCentreMoved)
{
	Confinement check {.radius = 77.0f, .leashed = true, .distance = 80.0f};
	// Half the radius is 38.5: the place it walks to must be further than that from the centre
	check.returnToCentre = 38.5f;
	EXPECT_FALSE(WalksBack(check));
	check.returnToCentre = 39.0f;
	EXPECT_TRUE(WalksBack(check));
	// A small area needs a move of more than 5
	check = {.radius = 6.0f, .distance = 7.0f, .returnToCentre = 5.0f};
	EXPECT_FALSE(WalksBack(check));
	check.returnToCentre = 5.5f;
	EXPECT_TRUE(WalksBack(check));
}

TEST(LeashRules, WalksBackFasterFurtherAway)
{
	EXPECT_NEAR(ReturnExtraSpeed(0.0f, 50.0f), 0.0f, k_Tolerance);
	EXPECT_NEAR(ReturnExtraSpeed(50.0f, 50.0f), 0.4f, k_Tolerance);
	EXPECT_NEAR(ReturnExtraSpeed(100.0f, 50.0f), 0.8f, k_Tolerance);
	EXPECT_NEAR(ReturnExtraSpeed(500.0f, 50.0f), 0.8f, k_Tolerance);
	EXPECT_NEAR(ReturnExtraSpeed(10.0f, 0.0f), 0.0f, k_Tolerance);
	EXPECT_NEAR(ReturnArrival(77.0f, 30.0f), 77.0f, k_Tolerance);
	EXPECT_NEAR(ReturnArrival(10.0f, 30.0f), 30.0f, k_Tolerance);
}

TEST(LeashRules, EachGameHasItsRulesOfTheWalkBack)
{
	constexpr auto k_Base = WalkBackRulesOf(edition::Edition::Base);
	EXPECT_FALSE(k_Base.distanceWithHeight);
	EXPECT_FALSE(k_Base.deathStays);
	EXPECT_EQ(k_Base.arrivalShare, 1.0f);
	EXPECT_EQ(k_Base, WalkBackRules {});
	constexpr auto k_Isle = WalkBackRulesOf(edition::Edition::CreatureIsle);
	EXPECT_TRUE(k_Isle.distanceWithHeight);
	EXPECT_TRUE(k_Isle.deathStays);
	EXPECT_EQ(k_Isle.arrivalShare, 0.7f);
	// In Creature Isle, the walk back of a creature with a radius of 100 ends at 70, or at its height when that is more
	EXPECT_NEAR(ReturnArrival(100.0f * k_Isle.arrivalShare, 30.0f), 70.0f, k_Tolerance);
	EXPECT_NEAR(ReturnArrival(10.0f * k_Isle.arrivalShare, 30.0f), 30.0f, k_Tolerance);
}

TEST(LeashRules, ACreatureInItsDeathStaysWhenTheRulesSaySo)
{
	constexpr Confinement k_Out {.radius = 77.0f, .leashed = true, .distance = 80.0f};
	auto check = k_Out;
	check.deathStays = true;
	EXPECT_FALSE(WalksBack(check));
	EXPECT_TRUE(WalksBack(k_Out));
}

TEST(LeashRules, WalkBackEndsWithItsAction)
{
	// The walk back continues while the mind does its agenda
	EXPECT_TRUE(ReturnInForce(7, 7, 0, 1));
	// The creature arrived or could not get there: the agenda has no more steps
	EXPECT_FALSE(ReturnInForce(7, 7, 1, 1));
	// A different action started: an order, a new plan or a script
	EXPECT_FALSE(ReturnInForce(7, 8, 0, 1));
}

TEST(LeashRules, AnOrderWithNoStepsLeadsUntilATurnWithNoPlanAndStaysMarkedUntilAStop)
{
	// The order gave the mind an agenda, and the mind still does it
	const OrderAgenda doing {.orderSerial = 4, .agendaSerial = 4, .step = 1, .steps = 3};
	EXPECT_TRUE(OrderInForce(doing));
	EXPECT_TRUE(OrderMarked(doing));
	// The agenda ended, or a new agenda started
	EXPECT_FALSE(OrderInForce({.orderSerial = 4, .agendaSerial = 4, .step = 3, .steps = 3, .ledByLeash = true}));
	EXPECT_FALSE(OrderMarked({.orderSerial = 4, .agendaSerial = 5, .step = 0, .steps = 2, .planKept = true}));
	// The plan of the order made no steps: the creature keeps the plan, and the leash leads it
	const OrderAgenda kept {.orderSerial = 4, .agendaSerial = 4, .planKept = true, .ledByLeash = true};
	EXPECT_TRUE(OrderInForce(kept));
	EXPECT_TRUE(OrderMarked(kept));
	// The next turn with no plan: the leash does not lead the creature, but the mark stays
	const OrderAgenda unled {.orderSerial = 4, .agendaSerial = 4, .planKept = true};
	EXPECT_FALSE(OrderInForce(unled));
	EXPECT_TRUE(OrderMarked(unled));
	// The creature stopped what it does: it keeps no plan
	EXPECT_FALSE(OrderMarked({.orderSerial = 4, .agendaSerial = 4}));
}

TEST(LeashRules, ALeashThatIsOnAndWorksLeadsByEachOrderAlsoARefusedOrder)
{
	// The order changes the lead from each lead before it. The creature can take or refuse the order.
	for (const auto before : {Lead::None, Lead::Pull, Lead::Order})
	{
		EXPECT_EQ(LeadAfterOrder(before, true, true), Lead::Order);
		// A leash that is off or that does not work sends no order
		EXPECT_EQ(LeadAfterOrder(before, false, false), before);
		EXPECT_EQ(LeadAfterOrder(before, true, false), before);
	}
	// Each lead lets a forced plan take up reactions
	EXPECT_FALSE(LeadsPlan(Lead::None));
	EXPECT_TRUE(LeadsPlan(Lead::Pull));
	EXPECT_TRUE(LeadsPlan(Lead::Order));
}

TEST(LeashRules, OnlyTheLeadOfAnOrderStopsTheWalkBack)
{
	constexpr Confinement k_Out {.radius = 77.0f, .leashed = true, .distance = 80.0f};
	auto check = k_Out;
	// The creature refused the order, so no order is in force. The leash still leads it by the order.
	check.lead = Lead::Order;
	EXPECT_FALSE(WalksBack(check));
	// The lead of a walk back or of a cast does not stop a walk back
	check.lead = Lead::Pull;
	EXPECT_TRUE(WalksBack(check));
	check.lead = Lead::None;
	EXPECT_TRUE(WalksBack(check));
}

TEST(LeashRules, LeashedCreaturesWarmOrCoolToEachOther)
{
	EXPECT_FLOAT_EQ(AttitudeChange(LeashType::Evil), -0.1f);
	EXPECT_FLOAT_EQ(AttitudeChange(LeashType::Good), 0.1f);
	EXPECT_FLOAT_EQ(AttitudeChange(LeashType::Rope), 0.0f);
}

TEST(LeashRules, FeelingsAreTouchedAtOnceThenAfterMoreThanSixHundredTurns)
{
	EXPECT_TRUE(AttitudeDue(std::nullopt, 5));
	EXPECT_FALSE(AttitudeDue(100u, 700));
	EXPECT_TRUE(AttitudeDue(100u, 701));
}

TEST(LeashRules, TiedToAVillageTheCreatureWantsToImpressItUnlessItIsFirmlyItsOwn)
{
	// Someone else's village, on the learning leash
	EXPECT_TRUE(ImpressesTown({.leash = LeashType::Rope, .creatureHasPlayer = true, .ownersTown = false}));
	// Never on the aggression leash, nor when impressing is already what it wants most
	EXPECT_FALSE(ImpressesTown({.leash = LeashType::Evil, .creatureHasPlayer = true}));
	EXPECT_FALSE(ImpressesTown({.leash = LeashType::Rope, .impressing = true, .creatureHasPlayer = true}));
	// Its own village believing in its player more than half as much as in anyone else is firmly its own
	EXPECT_FALSE(ImpressesTown({.leash = LeashType::Good,
	                            .creatureHasPlayer = true,
	                            .ownersTown = true,
	                            .beliefInOwner = 5.1f,
	                            .mostOtherBelief = 10.0f}));
	// Its own village believing in another player more than twice as much isn't
	EXPECT_TRUE(ImpressesTown({.leash = LeashType::Good,
	                           .creatureHasPlayer = true,
	                           .ownersTown = true,
	                           .beliefInOwner = 5.0f,
	                           .mostOtherBelief = 10.0f}));
	// A creature of no player leaves the villages of no player alone
	EXPECT_FALSE(ImpressesTown({.leash = LeashType::Rope, .ownersTown = true}));
	EXPECT_TRUE(ImpressesTown({.leash = LeashType::Rope, .ownersTown = false}));
}

TEST(LeashRules, TypeIndices)
{
	EXPECT_EQ(IndexOf(LeashType::Evil), 0u);
	EXPECT_EQ(IndexOf(LeashType::Good), 2u);
	EXPECT_FALSE(IndexOf(LeashType::None).has_value());
}

TEST(LeashRules, LessonsOfWhatThePlayerShows)
{
	const auto evil = LessonsFor(LeashType::Evil, false);
	ASSERT_EQ(evil.size(), 2u);
	EXPECT_EQ(evil[0].desire, Desire::Anger);
	EXPECT_FLOAT_EQ(evil[0].change, 1.0f);
	EXPECT_EQ(evil[1].desire, Desire::Compassion);
	EXPECT_FLOAT_EQ(evil[1].change, -1.0f);
	const auto good = LessonsFor(LeashType::Good, true);
	ASSERT_EQ(good.size(), 2u);
	// The compassion leash teaches the desire that increases first, as the aggression leash does
	EXPECT_EQ(good[0].desire, Desire::BeFriends);
	EXPECT_FLOAT_EQ(good[0].change, 1.0f);
	EXPECT_EQ(good[1].desire, Desire::Anger);
	EXPECT_FLOAT_EQ(good[1].change, -1.0f);
	const auto goodOnThing = LessonsFor(LeashType::Good, false);
	ASSERT_EQ(goodOnThing.size(), 2u);
	EXPECT_EQ(goodOnThing[0].desire, Desire::Compassion);
	EXPECT_EQ(goodOnThing[1].desire, Desire::Anger);
	EXPECT_TRUE(LessonsFor(LeashType::Rope, false).empty());
}

TEST(LeashRules, OnlyTheLeashOfAnotherPlayersCreatureMakesItsTieSoundAtTheThing)
{
	EXPECT_FALSE(TieSoundIsPlaced(PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_ONE));
	EXPECT_TRUE(TieSoundIsPlaced(PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_ONE));
	EXPECT_TRUE(TieSoundIsPlaced(PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO));
}

TEST(LeashRules, OnlyTheHandsTieStopsWhatTheCreatureDoesAndMakesItActOnTheThing)
{
	const auto hand = EffectsOf(TieSource::Hand);
	EXPECT_TRUE(hand.sound);
	EXPECT_TRUE(hand.lessons);
	EXPECT_TRUE(hand.failsAction);
	EXPECT_TRUE(hand.actsOnThing);
	for (const auto source : {TieSource::Script, TieSource::ComputerGod})
	{
		const auto only = EffectsOf(source);
		EXPECT_TRUE(only.sound);
		EXPECT_TRUE(only.lessons);
		EXPECT_FALSE(only.failsAction);
		EXPECT_FALSE(only.actsOnThing);
	}
	// A loaded game puts the tie back with no sound, no lesson and no order
	const auto loaded = EffectsOf(TieSource::LoadedGame);
	EXPECT_FALSE(loaded.sound);
	EXPECT_FALSE(loaded.lessons);
	EXPECT_FALSE(loaded.failsAction);
	EXPECT_FALSE(loaded.actsOnThing);
}

TEST(LeashRules, TheAttachSoundsPlayInTurnFromTheFirst)
{
	AttachSoundTurns turns;
	EXPECT_EQ(turns.Next(), 0);
	EXPECT_EQ(turns.Next(), 1);
	EXPECT_EQ(turns.Next(), 0);
	EXPECT_EQ(turns.Next(), 1);
}

TEST(LeashRules, TheTieAndTheHandKeepTheirOwnAttachSoundTurns)
{
	AttachSoundTurns tie;
	AttachSoundTurns hand;
	EXPECT_EQ(tie.Next(), 0);
	EXPECT_EQ(hand.Next(), 0);
	EXPECT_EQ(tie.Next(), 1);
	EXPECT_EQ(hand.Next(), 1);
}

namespace
{
/// A leash on a temple, as the pick rule sees it
struct FakePost
{
	LeashType type;
	PlayerNames owner;
	bool picked;
};

/// The temple leashes of all players after the owner's creature puts on a leash
std::vector<FakePost> AfterPutOn(std::vector<FakePost> posts, PlayerNames owner, LeashType worn)
{
	for (auto& post : posts)
	{
		if (const auto picked = PostPickedFor(post.type, worn); post.owner == owner && picked.has_value())
		{
			post.picked = *picked;
		}
	}
	return posts;
}

std::vector<FakePost> TempleOf(PlayerNames owner)
{
	return {{.type = LeashType::Evil, .owner = owner, .picked = false},
	        {.type = LeashType::Rope, .owner = owner, .picked = false},
	        {.type = LeashType::Good, .owner = owner, .picked = false}};
}
} // namespace

TEST(LeashRules, TheLeashThatGoesOnIsPickedAtTheTemple)
{
	for (const auto worn : k_Types)
	{
		const auto posts = AfterPutOn(TempleOf(PlayerNames::PLAYER_ONE), PlayerNames::PLAYER_ONE, worn);
		for (const auto& post : posts)
		{
			EXPECT_EQ(post.picked, post.type == worn);
		}
	}
}

TEST(LeashRules, TheLeashThatGoesOnReplacesTheOldPick)
{
	auto posts = TempleOf(PlayerNames::PLAYER_ONE);
	posts[2].picked = true;
	posts = AfterPutOn(posts, PlayerNames::PLAYER_ONE, LeashType::Rope);
	EXPECT_FALSE(posts[0].picked);
	EXPECT_TRUE(posts[1].picked);
	EXPECT_FALSE(posts[2].picked);
}

TEST(LeashRules, NoLeashKeepsThePick)
{
	EXPECT_FALSE(PostPickedFor(LeashType::Rope, LeashType::None).has_value());
	auto posts = TempleOf(PlayerNames::PLAYER_ONE);
	posts[0].picked = true;
	posts = AfterPutOn(posts, PlayerNames::PLAYER_ONE, LeashType::None);
	EXPECT_TRUE(posts[0].picked);
	EXPECT_FALSE(posts[1].picked);
}

TEST(LeashRules, OnlyTheOwnersTemplePicks)
{
	auto posts = TempleOf(PlayerNames::PLAYER_ONE);
	const auto other = TempleOf(PlayerNames::PLAYER_TWO);
	posts.insert(posts.end(), other.begin(), other.end());
	posts = AfterPutOn(posts, PlayerNames::PLAYER_TWO, LeashType::Good);
	for (const auto& post : posts)
	{
		EXPECT_EQ(post.picked, post.owner == PlayerNames::PLAYER_TWO && post.type == LeashType::Good);
	}
	// A player with no temple has no leashes there to pick
	EXPECT_TRUE(AfterPutOn({}, PlayerNames::PLAYER_ONE, LeashType::Rope).empty());
}

TEST(LeashRules, ANiceOrNastySpellStopsThePlayerChangingTheLeash)
{
	EXPECT_TRUE(PlayerCanChangeType(false, false));
	EXPECT_FALSE(PlayerCanChangeType(true, false));
	EXPECT_FALSE(PlayerCanChangeType(false, true));
	EXPECT_FALSE(PlayerCanChangeType(true, true));
}

TEST(LeashRules, ASpellGivesALeashThatTheCreatureDoesNotKnow)
{
	EXPECT_TRUE(TypeChangeAllowed(true, TypeChangeBy::Player));
	EXPECT_FALSE(TypeChangeAllowed(false, TypeChangeBy::Player));
	EXPECT_TRUE(TypeChangeAllowed(true, TypeChangeBy::Spell));
	EXPECT_TRUE(TypeChangeAllowed(false, TypeChangeBy::Spell));
}
