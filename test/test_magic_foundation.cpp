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
#include <limits>
#include <numbers>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Creature/LeashOwnership.h"
#include "ECS/SpellCreator.h"
#include "Gestures/GestureRecorder.h"
#include "InfoConstants.h"
#include "Magic/AreaEffect.h"
#include "Magic/CastInput.h"
#include "Magic/HandMotion.h"
#include "Magic/Impressiveness.h"
#include "Magic/MagicWorldInterface.h"
#include "Magic/PrayerRules.h"
#include "Magic/SpellBehaviours.h"
#include "Magic/SpellLifetime.h"

using namespace openblack;
using namespace openblack::magic;
using openblack::ecs::components::PrayerPower;

namespace
{
constexpr float k_Epsilon = 1e-4f;
} // namespace

// How long a miracle lives

TEST(SpellLifetime, AMiracleWithAnEffectLivesWhileItsEffectDoes)
{
	EXPECT_EQ(FateOf({.hasParticleType = true, .effectRunning = true}), SpellFate::Continue);
	// Closed down, its effect dies away first
	EXPECT_EQ(FateOf({.hasParticleType = true, .effectRunning = true, .closedDown = true}), SpellFate::Continue);
	EXPECT_EQ(FateOf({.hasParticleType = true, .effectRunning = false}), SpellFate::Delete);
}

TEST(SpellLifetime, AMiracleWithoutAnEffectLivesUntilItClosesDown)
{
	// The physical shield, teleport and the flocks have no particle effect: they aren't gone on their first turn
	EXPECT_EQ(FateOf({.hasParticleType = false, .effectRunning = false, .closedDown = false}), SpellFate::Continue);
	EXPECT_EQ(FateOf({.hasParticleType = false, .effectRunning = false, .closedDown = true}), SpellFate::Delete);
}

TEST(SpellLifetime, WhatItsKindMadeKeepsItLonger)
{
	EXPECT_EQ(FateOf({.hasParticleType = false, .closedDown = true, .keptByKind = true}), SpellFate::Continue);
	EXPECT_EQ(FateOf({.hasParticleType = true, .effectRunning = false, .closedDown = true, .keptByKind = true}),
	          SpellFate::Continue);
}

TEST(SpellLifetime, AMiracleWhoseObjectTheWorldDestroyedGoesUnlessItsEffectRuns)
{
	// Running or closed down, with nothing left to keep it
	EXPECT_EQ(FateOf({.hasParticleType = false, .closedDown = false, .lostByKind = true}), SpellFate::Delete);
	EXPECT_EQ(FateOf({.hasParticleType = false, .closedDown = true, .lostByKind = true}), SpellFate::Delete);
	// Its effect keeps it while the effect runs
	EXPECT_EQ(FateOf({.hasParticleType = true, .effectRunning = true, .lostByKind = true}), SpellFate::Continue);
}

TEST(SpellLifetime, ACastIsRefusedWhenItsEffectCantStart)
{
	EXPECT_TRUE(CastRefusedWithoutEffect(true, false));
	EXPECT_FALSE(CastRefusedWithoutEffect(true, true));
	EXPECT_FALSE(CastRefusedWithoutEffect(false, false));
}

TEST(SpellLifetime, TheSeedStaysOrLeavesLinkedByItsRecord)
{
	// Lightning, water, food and wood, and the creature spells' phials, stay in the hand
	EXPECT_EQ(SeedAfterCastOf(true, true), SeedAfterCast::StaysInHand);
	// The fireball, the heal, teleport and the flocks leave the hand, linked to their miracle until it goes
	EXPECT_EQ(SeedAfterCastOf(false, false), SeedAfterCast::LinkedToSpell);
	// The storms, the shields and the forest follow their miracle
	EXPECT_EQ(SeedAfterCastOf(false, true), SeedAfterCast::FollowsSpell);
}

TEST(SpellLifetime, APhialLeavesTheHandOnceItsMiracleIsOldEnough)
{
	EXPECT_FALSE(SeedLeavesHandWithSpell(SpellClass::Creature, 0.0f));
	EXPECT_FALSE(SeedLeavesHandWithSpell(SpellClass::Creature, k_CreatureSeedInHandSeconds));
	EXPECT_TRUE(SeedLeavesHandWithSpell(SpellClass::Creature, k_CreatureSeedInHandSeconds + 0.1f));
	// Other miracles' seeds do not leave the hand by age
	EXPECT_FALSE(SeedLeavesHandWithSpell(SpellClass::Resource, 10.0f));
}

// The action button

namespace
{
constexpr CastProfile k_Gesture {.castType = SpellCastType::SpellCastHandGesture, .castOnObject = false};
constexpr CastProfile k_InHand {.castType = SpellCastType::SpellCastInHand, .castOnObject = false};
constexpr CastProfile k_Position {.castType = SpellCastType::SpellCastHandPosition, .castOnObject = false};
constexpr CastProfile k_OnCreature {.castType = SpellCastType::SpellCastHandPosition, .castOnObject = true};
constexpr PressContext k_OverLand {.seedReady = true, .onValidObject = false, .pointValid = true, .turn = 10};
} // namespace

TEST(CastInput, AGestureSeedIsArmedOnPressAndCastOnRelease)
{
	CastInput input;
	const auto press = Press(input, k_Gesture, k_OverLand);
	EXPECT_TRUE(press.startHoldLoop);
	EXPECT_FALSE(press.cast.has_value());
	EXPECT_EQ(input.state, CastInput::State::Armed);
	const auto release = Release(input);
	EXPECT_TRUE(release.stopHoldLoop);
	EXPECT_EQ(release.cast, CastTarget::Point);
	EXPECT_EQ(input.state, CastInput::State::Idle);
}

// The hum sounds from the land under the newest point of the gesture path, not from the hand. A point over the sky
// keeps the land of the point before it. With no point in the path, the hum sounds from the hand.
TEST(CastInput, TheHumSoundsFromTheLandUnderTheNewestPointOfThePath)
{
	constexpr glm::vec3 k_Hand {5.0f, 30.0f, 5.0f};
	gesture::GestureRecorder path;
	EXPECT_EQ(HumPlace(path, k_Hand), k_Hand);
	path.AddPoint({100.0f, 100.0f}, {10.0f, 1.0f, 20.0f});
	path.AddPoint({140.0f, 100.0f}, {12.0f, 2.0f, 21.0f});
	EXPECT_EQ(HumPlace(path, k_Hand), glm::vec3(12.0f, 2.0f, 21.0f));
	path.AddPoint({180.0f, 60.0f});
	EXPECT_EQ(HumPlace(path, k_Hand), glm::vec3(12.0f, 2.0f, 21.0f));
	path.Reset();
	EXPECT_EQ(HumPlace(path, k_Hand), k_Hand);
}

// A seed that a press armed on a thing is used on the thing at once. The seed is then not armed, the hum continues, and
// the let go casts nothing more.
TEST(CastInput, AnArmedSeedUsedOnItsThingKeepsTheHumAndTheLetGoCastsNothing)
{
	CastInput input;
	constexpr PressContext k_OnThing {.seedReady = true, .onValidObject = true, .pointValid = true, .turn = 10};
	ASSERT_TRUE(Press(input, k_Gesture, k_OnThing).startHoldLoop);
	ASSERT_EQ(input.state, CastInput::State::Armed);
	const auto use = UseArmedSeedOnThing(input);
	EXPECT_EQ(use, CastActions {.cast = CastTarget::Object});
	EXPECT_EQ(input.state, CastInput::State::Idle);
	EXPECT_EQ(Release(input), CastActions {});
	EXPECT_EQ(Cancel(input), CastActions {});
	// A seed that is not armed is not used
	EXPECT_EQ(UseArmedSeedOnThing(input), CastActions {});
	ASSERT_EQ(Press(input, k_InHand, k_OverLand).cast, CastTarget::Point);
	EXPECT_EQ(UseArmedSeedOnThing(input), CastActions {});
	EXPECT_EQ(input.state, CastInput::State::Locked);
}

TEST(CastInput, AHeldSeedLocksOnCastsAtOnceAndAppliesOnceATurn)
{
	CastInput input;
	const auto press = Press(input, k_InHand, k_OverLand);
	EXPECT_EQ(press.cast, CastTarget::Point);
	EXPECT_EQ(input.state, CastInput::State::Locked);
	// Not again the same turn
	EXPECT_FALSE(Tick(input, 10, true).cast.has_value());
	EXPECT_EQ(Tick(input, 11, true).cast, CastTarget::Point);
	EXPECT_FALSE(Tick(input, 11, true).cast.has_value());
	// Over a place it can't be cast it isn't applied, and nothing is shown
	const auto invalid = Tick(input, 12, false);
	EXPECT_EQ(invalid, CastActions {});
	EXPECT_EQ(TurnsHeld(input, 15), 5u);
	const auto release = Release(input);
	EXPECT_TRUE(release.unlock);
	EXPECT_FALSE(release.cast.has_value());
}

TEST(CastInput, APlacedSeedIsCastOnPress)
{
	CastInput input;
	EXPECT_EQ(Press(input, k_Position, k_OverLand).cast, CastTarget::Point);
	EXPECT_EQ(input.state, CastInput::State::Idle);
	EXPECT_EQ(Release(input), CastActions {});
}

TEST(CastInput, PressingWhereItCantBeCastFails)
{
	CastInput input;
	auto outside = k_OverLand;
	outside.pointValid = false;
	EXPECT_TRUE(Press(input, k_Gesture, outside).fail);
	EXPECT_TRUE(Press(input, k_InHand, outside).fail);
	EXPECT_TRUE(Press(input, k_Position, outside).fail);
	EXPECT_EQ(input.state, CastInput::State::Idle);
}

TEST(CastInput, ACreatureSpellIsCastOnlyOnACreature)
{
	CastInput input;
	EXPECT_TRUE(Press(input, k_OnCreature, k_OverLand).fail);
	auto onCreature = k_OverLand;
	onCreature.onValidObject = true;
	EXPECT_EQ(Press(input, k_OnCreature, onCreature).cast, CastTarget::Object);
}

TEST(CastInput, AnObjectUnderTheHandComesFirst)
{
	CastInput input;
	auto onObject = k_OverLand;
	onObject.onValidObject = true;
	EXPECT_TRUE(Press(input, k_Gesture, onObject).startHoldLoop);
	EXPECT_EQ(Release(input).cast, CastTarget::Object);
	// A miracle that runs in the hand is cast on the thing one time. It does not lock on, so the let go does nothing.
	EXPECT_EQ(Press(input, k_InHand, onObject).cast, CastTarget::Object);
	EXPECT_EQ(input.state, CastInput::State::Idle);
	EXPECT_EQ(Tick(input, 5, true), CastActions {});
	EXPECT_EQ(Release(input), CastActions {});
}

TEST(CastInput, OnlyThePressThatArmsAGestureSeedStartsTheGesturePathAgain)
{
	CastInput input;
	auto onObject = k_OverLand;
	onObject.onValidObject = true;
	EXPECT_TRUE(Press(input, k_Gesture, k_OverLand).restartGesturePath);
	EXPECT_FALSE(Release(input).restartGesturePath);
	EXPECT_TRUE(Press(input, k_Gesture, onObject).restartGesturePath);
	(void)Release(input);
	EXPECT_FALSE(Press(input, k_InHand, k_OverLand).restartGesturePath);
	(void)Release(input);
	EXPECT_FALSE(Press(input, k_Position, k_OverLand).restartGesturePath);
	// A press that fails, or one before the seed is ready, keeps the path
	auto outside = k_OverLand;
	outside.pointValid = false;
	EXPECT_FALSE(Press(input, k_Gesture, outside).restartGesturePath);
	auto early = k_OverLand;
	early.seedReady = false;
	EXPECT_FALSE(Press(input, k_Gesture, early).restartGesturePath);
}

TEST(CastInput, APressBeforeTheSeedIsReadyFails)
{
	CastInput input;
	auto early = k_OverLand;
	early.seedReady = false;
	const auto press = Press(input, k_Gesture, early);
	EXPECT_TRUE(press.notReady);
	EXPECT_TRUE(press.fail);
	EXPECT_FALSE(press.startHoldLoop || press.cast.has_value());
	EXPECT_EQ(input.state, CastInput::State::Idle);
	// Over an object it could be cast on too
	early.onValidObject = true;
	EXPECT_TRUE(Press(input, k_InHand, early).fail);
	EXPECT_EQ(input.state, CastInput::State::Idle);
}

TEST(CastInput, APressOutsideThePlayersInfluenceDoesNothingAtAll)
{
	CastInput input;
	auto outside = k_OverLand;
	outside.inInfluence = false;
	EXPECT_EQ(Press(input, k_Gesture, outside), CastActions {});
	EXPECT_EQ(Press(input, k_InHand, outside), CastActions {});
	outside.seedReady = false;
	outside.pointValid = false;
	EXPECT_EQ(Press(input, k_Position, outside), CastActions {});
	outside.onValidObject = true;
	EXPECT_EQ(Press(input, k_OnCreature, outside), CastActions {});
	EXPECT_EQ(input.state, CastInput::State::Idle);
}

TEST(CastInput, CancellingStopsTheHumOrStoresTheHeldMiracleBack)
{
	CastInput input;
	(void)Press(input, k_Gesture, k_OverLand);
	const auto armed = Cancel(input);
	EXPECT_TRUE(armed.stopHoldLoop);
	EXPECT_FALSE(armed.cast.has_value());
	(void)Press(input, k_InHand, k_OverLand);
	EXPECT_TRUE(Cancel(input).unlock);
	EXPECT_EQ(input.state, CastInput::State::Idle);
	EXPECT_EQ(Cancel(input), CastActions {});
}

TEST(CastInput, ASecondPressWhileArmedIsIgnored)
{
	CastInput input;
	(void)Press(input, k_Gesture, k_OverLand);
	EXPECT_EQ(Press(input, k_Position, k_OverLand), CastActions {});
	EXPECT_EQ(input.state, CastInput::State::Armed);
}

// How the hand moves

TEST(HandMotion, TheHandsMovementGetsFourFifthsOfTheWayInATenthOfASecond)
{
	const glm::vec3 raw {100.0f, 0.0f, 0.0f};
	EXPECT_NEAR(FilterHandVelocity(glm::vec3(0.0f), raw, 0.1f).x, 80.0f, 0.01f);
	// The same in many small steps
	glm::vec3 smoothed(0.0f);
	for (int i = 0; i < 10; ++i)
	{
		smoothed = FilterHandVelocity(smoothed, raw, 0.01f);
	}
	EXPECT_NEAR(smoothed.x, 80.0f, 0.01f);
	EXPECT_EQ(FilterHandVelocity(glm::vec3(3.0f), raw, 0.0f), glm::vec3(3.0f));
}

TEST(HandMotion, TheHandsSpeedOverAStepMultipliesByOneOverTheSeconds)
{
	// One divided by a sixtieth of a second, then the movement times that value. A division gives a different last bit.
	constexpr float k_Step = 1.0f / 60.0f;
	const float perSecond = 1.0f / k_Step;
	const glm::vec3 step {0.05f, 0.3f, -0.05f};
	const auto velocity = HandStepVelocity(step, k_Step);
	EXPECT_EQ(velocity.x, 0.05f * perSecond);
	EXPECT_EQ(velocity.y, 0.3f * perSecond);
	EXPECT_EQ(velocity.z, -0.05f * perSecond);
	EXPECT_NE(velocity.x, 0.05f / k_Step);
}

TEST(HandMotion, TheSpinDividesBySpeedWithTheSquaresAddedFromZToX)
{
	constexpr float k_Step = 1.0f / 60.0f;
	HandSpin spin;
	StepHandSpin(spin, {0.5f, 0.0f, 0.0f}, {30.0f, 0.0f, 0.0f}, k_Step);
	// The hand turns: the second step goes partly across the first
	const glm::vec3 velocity {22.5f, 15.4f, -6.9f};
	StepHandSpin(spin, {0.4f, 0.0f, 0.3f}, velocity, k_Step);
	const float speed = std::sqrt(((velocity.z * velocity.z) + (velocity.y * velocity.y)) + (velocity.x * velocity.x));
	EXPECT_NE(spin.lateral, 0.0f);
	EXPECT_EQ(spin.spin, -spin.lateral / speed);
	// The sum from x to z gives a different speed for this velocity
	EXPECT_NE(speed, std::sqrt(((velocity.x * velocity.x) + (velocity.y * velocity.y)) + (velocity.z * velocity.z)));
}

TEST(HandMotion, TheEffectInTheHandGetsOnlyItsPointAndFullPower)
{
	const glm::vec3 point {10.0f, 2.0f, -4.0f};
	const auto info = InHandEffectInfo(point);
	EXPECT_EQ(info.handPosition, point);
	EXPECT_EQ(info.cameraForward, glm::vec3(0.0f));
	EXPECT_EQ(info.direction, glm::vec3(0.0f));
	EXPECT_EQ(info.spin, 0.0f);
	EXPECT_EQ(info.power, 1.0f);
	EXPECT_TRUE(info.enabled);
}

TEST(HandMotion, ANaturalSplinePassesThroughItsPointsWithoutBendingAtTheEnds)
{
	const CubicSpline curve(k_PourKeyPoints);
	for (const auto& point : k_PourKeyPoints)
	{
		EXPECT_NEAR(curve(point.x), point.y, k_Epsilon);
	}
	// Symmetric, and rising above the held points between them
	EXPECT_NEAR(curve(0.1f), curve(0.9f), k_Epsilon);
	EXPECT_NEAR(curve(0.5f), 1.6136f, 1e-3f);
	// A straight line stays one
	const std::array line {glm::vec2 {0.0f, 0.0f}, glm::vec2 {1.0f, 2.0f}, glm::vec2 {3.0f, 6.0f}};
	EXPECT_NEAR(CubicSpline(line)(2.0f), 4.0f, k_Epsilon);
}

TEST(HandMotion, ThePoursCurveIsFlatAtBothEndsAndSwellsToAlmostTwiceItsPoints)
{
	const CubicSpline curve(k_PourKeyPoints, 0.0f, 0.0f);
	for (const auto& point : k_PourKeyPoints)
	{
		EXPECT_NEAR(curve(point.x), point.y, k_Epsilon);
	}
	EXPECT_NEAR(curve(0.1f), 0.3393f, 1e-3f);
	EXPECT_NEAR(curve(0.9f), 0.3393f, 1e-3f);
	EXPECT_NEAR(curve(0.5f), 1.9643f, 1e-3f);
	// Flat at the ends: barely moving a hair in
	EXPECT_NEAR(curve(0.001f), 0.0f, 1e-4f);
}

TEST(HandMotion, FoodAndWoodLiftTheHandOverFourSecondsAndStartOver)
{
	PourState pour;
	StartPour(pour, k_FoodWoodPour);
	EXPECT_TRUE(pour.active);
	// Eight tenths of a second in, the curve's first key point: up ten, tipped 61 degrees
	for (int turn = 0; turn < 8; ++turn)
	{
		StepPour(pour, 0.1f);
	}
	EXPECT_NEAR(pour.current.raise, 10.0f, 1e-3f);
	EXPECT_NEAR(pour.current.tilt, 1.07257f, 1e-3f);
	// Halfway through, at the top of the curve: up 19.6 and tipped 121 degrees
	for (int turn = 8; turn < 20; ++turn)
	{
		StepPour(pour, 0.1f);
	}
	EXPECT_NEAR(pour.current.raise, 19.643f, 1e-2f);
	EXPECT_NEAR(pour.current.tilt, 2.1068f, 1e-3f);
	// Halfway between turns it is halfway between their poses
	const auto half = PourPoseAt(pour, 0.5f);
	EXPECT_NEAR(half.raise, (pour.previous.raise + pour.current.raise) * 0.5f, k_Epsilon);
	// At the end it is down again, and it starts over
	for (int turn = 20; turn < 40; ++turn)
	{
		StepPour(pour, 0.1f);
	}
	EXPECT_NEAR(pour.current.raise, 0.0f, 1e-2f);
	StepPour(pour, 0.1f);
	EXPECT_TRUE(pour.active);
	StepPour(pour, 0.1f);
	EXPECT_GT(pour.current.raise, 0.0f);
	// Stopped, it comes back to rest over the next turn from where it was drawn
	const float before = pour.current.raise;
	StopPour(pour);
	EXPECT_FLOAT_EQ(PourPoseAt(pour, 1.0f).raise, 0.0f);
	EXPECT_FLOAT_EQ(PourPoseAt(pour, 0.0f).raise, pour.previous.raise);
	EXPECT_NEAR(PourPoseAt(pour, 0.5f).raise, pour.previous.raise * 0.5f, k_Epsilon);
	EXPECT_GT(before, 0.0f);
	StepPour(pour, 0.1f);
	EXPECT_FLOAT_EQ(PourPoseAt(pour, 0.0f).raise, 0.0f);
}

TEST(HandMotion, APourThatDoesntLoopStops)
{
	PourState pour;
	StartPour(pour, {.totalTime = 1.0f, .heightToRaise = 4.0f, .angleToRaise = 1.0f, .loops = false});
	for (int turn = 0; turn < 12; ++turn)
	{
		StepPour(pour, 0.1f);
	}
	EXPECT_FALSE(pour.active);
}

// Prayer power

TEST(PrayerRules, ThePlayerPaysFromTheirStoreAsMuchAsTheyHave)
{
	PrayerPower store {.chants = 100.0f};
	EXPECT_FLOAT_EQ(DrawPrayer(store, 30.0f), 30.0f);
	EXPECT_FLOAT_EQ(store.chants, 70.0f);
	EXPECT_FLOAT_EQ(DrawPrayer(store, 100.0f), 70.0f);
	EXPECT_FLOAT_EQ(store.chants, 0.0f);
	EXPECT_FLOAT_EQ(DrawPrayer(store, -5.0f), 0.0f);
	PrayerPower infinite {.chants = 0.0f, .infinite = true};
	EXPECT_FLOAT_EQ(DrawPrayer(infinite, 5000.0f), 5000.0f);
	EXPECT_FLOAT_EQ(infinite.chants, 0.0f);
}

TEST(PrayerRules, AMiracleFromAGlobesSeedIsToppedUpByNobodyButTheNeutralPlayer)
{
	GlobeSpellCaster caster;
	caster.Bind(PlayerNames::PLAYER_ONE);
	EXPECT_FLOAT_EQ(caster.MaintainSpell(40.0f), 0.0f);
	caster.Bind(PlayerNames::NEUTRAL);
	EXPECT_FLOAT_EQ(caster.MaintainSpell(40.0f), 40.0f);
}

TEST(PrayerRules, TheNeutralPlayerGivesAllAndAPlayerWithoutAStoreNothing)
{
	EXPECT_FLOAT_EQ(PlayerMaintainSpell(PlayerNames::NEUTRAL, nullptr, 40.0f), 40.0f);
	EXPECT_FLOAT_EQ(PlayerMaintainSpell(PlayerNames::PLAYER_ONE, nullptr, 40.0f), 0.0f);
	PrayerPower store {.chants = 25.0f};
	EXPECT_FLOAT_EQ(PlayerMaintainSpell(PlayerNames::PLAYER_ONE, &store, 40.0f), 25.0f);
}

TEST(PrayerRules, ASummonedSeedIsChargedAndGivesBackWhatItHoldsWhenDropped)
{
	PrayerPower store {.chants = 10000.0f};
	const float charge = ChargeSeed(store, 7000.0f);
	EXPECT_FLOAT_EQ(charge, 7000.0f);
	EXPECT_FLOAT_EQ(store.chants, 3000.0f);
	// Never cast: all of it back
	ReturnPrayer(store, SeedRefund(true, charge));
	EXPECT_FLOAT_EQ(store.chants, 10000.0f);
	// A held miracle let go: what it had left, which the store put in the charge
	EXPECT_FLOAT_EQ(SeedRefund(true, 1200.0f), 1200.0f);
	// Cast and gone: the cast emptied the charge
	EXPECT_FLOAT_EQ(SeedRefund(true, 0.0f), 0.0f);
	// A bubble's seed was never the player's
	EXPECT_FLOAT_EQ(SeedRefund(false, charge), 0.0f);
	EXPECT_TRUE(ReadyAtOnce(SeedOrigin::Bubble));
	EXPECT_FALSE(ReadyAtOnce(SeedOrigin::Worship));
}

// Effects over an area

namespace
{
/// The alignment table's burn, crush, hit, heal and fly-away rows, as the game's tables have them for a villager,
/// a nasty animal and a building
std::array<GAlignmentInfo, 7> AlignmentTable()
{
	std::array<GAlignmentInfo, 7> table {};
	table[0].villager = -1.0f;
	table[1].villager = -0.9f;
	table[2].villager = -0.8f;
	table[3].villager = 1.0f;
	table[4].villager = -0.25f;
	table[2].animalNasty = 0.6f;
	table[2].building = -0.1f;
	return table;
}

EffectReceiver Villager(entt::entity entity, glm::vec3 position, float life)
{
	return {.entity = entity,
	        .position = position,
	        .radius = 0.5f,
	        .height = 2.0f,
	        .life = life,
	        .defence = {},
	        .alignmentType = AlignmentType::Villager,
	        .crushable = true};
}
} // namespace

TEST(AreaEffect, TheCellsSearchedSpanTheSquareOfTheRadius)
{
	const auto cells = EffectCellsAround(glm::vec3(55.0f, 0.0f, 55.0f), 12.0f);
	EXPECT_EQ(cells.first, glm::ivec2(4, 4));
	EXPECT_EQ(cells.last, glm::ivec2(6, 6));
	EXPECT_EQ(cells.Count(), 9u);
	EXPECT_TRUE(cells.Contains({5, 6}));
	EXPECT_FALSE(cells.Contains({7, 5}));
	EXPECT_EQ(EffectCellOf({-0.5f, 0.0f, 19.9f}), glm::ivec2(-1, 1));
}

TEST(AreaEffect, TheCellsOfAMapPositionFarOutComeFromItsExactMapUnits)
{
	// Past 2^24 map units a float cannot hold each unit. The game multiplies the exact unit by 10 and then rounds one
	// time, so the low cell here is 377. A float of the unit first gives 378.
	const map_coords::MapCoords place {.x = 24792267, .z = 24792267, .altitude = 0.0f};
	const auto cells = EffectCellsAround(place, 3.0f);
	EXPECT_EQ(cells.first, glm::ivec2(377, 377));
	EXPECT_EQ(cells.last, glm::ivec2(378, 378));
}

TEST(AreaEffect, AnEffectAtAMapPositionMeasuresFromThatPosition)
{
	EffectValues values;
	values.radius = 3.0f;
	const EffectReceiver hut {
	    .entity = static_cast<entt::entity>(1), .position = {30.0f, 2.0f, 0.0f}, .radius = 1.0f, .height = 5.0f};
	// The effect reaches 4 m across, to the edge of the hut
	EXPECT_TRUE(Reaches(values, map_coords::FromMetres({26.5f, 0.0f}), 2.0f, hut));
	EXPECT_FALSE(Reaches(values, map_coords::FromMetres({25.0f, 0.0f}), 2.0f, hut));
	// Up and down it is the height of the land at the position plus the altitude
	EXPECT_TRUE(Reaches(values, map_coords::FromMetres({30.0f, 0.0f}), 10.0f, hut));
	EXPECT_FALSE(Reaches(values, map_coords::FromMetres({30.0f, 0.0f}), 10.5f, hut));
}

TEST(AreaEffect, AnObjectWithAMiddleOfItsOwnIsReachedAcrossTheLandFromItsMiddle)
{
	EffectValues values;
	values.radius = 3.0f;
	// As a worship site: its middle is to one side of its position, with a radius of its own
	const EffectReceiver site {.entity = static_cast<entt::entity>(1),
	                           .position = {0.0f, 0.0f, 0.0f},
	                           .middle = glm::vec2(30.0f, 0.0f),
	                           .radius = 14.0f,
	                           .height = 5.0f};
	EXPECT_TRUE(Reaches(values, {46.5f, 0.0f, 0.0f}, site));
	EXPECT_FALSE(Reaches(values, {47.5f, 0.0f, 0.0f}, site));
	EXPECT_FALSE(Reaches(values, {-10.0f, 0.0f, 0.0f}, site));
	// Up and down it is still measured from its position
	EXPECT_FALSE(Reaches(values, {30.0f, 8.5f, 0.0f}, site));
}

TEST(AreaEffect, EveryObjectInReachTakesItNotOnlyTheNearest)
{
	EffectValues values;
	values[EffectKind::Hit] = 0.2f;
	values.radius = 3.0f;
	const auto table = AlignmentTable();
	const std::array receivers {
	    Villager(static_cast<entt::entity>(1), {1.0f, 0.0f, 0.0f}, 1.0f),
	    Villager(static_cast<entt::entity>(2), {0.0f, 0.0f, 3.4f}, 1.0f),
	    // Too far across the land: 3 + 0.5 is the reach
	    Villager(static_cast<entt::entity>(3), {3.6f, 0.0f, 0.0f}, 1.0f),
	    // Too far above
	    Villager(static_cast<entt::entity>(4), {0.0f, 5.5f, 0.0f}, 1.0f),
	};
	const auto outcomes = ApplyEffectToAll(values, glm::vec3(0.0f), receivers, table, 0.75f, 0.0f);
	ASSERT_EQ(outcomes.size(), 2u);
	EXPECT_EQ(outcomes[0].entity, static_cast<entt::entity>(1));
	EXPECT_EQ(outcomes[1].entity, static_cast<entt::entity>(2));
	// No falloff with distance
	EXPECT_FLOAT_EQ(*outcomes[0].lifeAfter, 0.8f);
	EXPECT_FLOAT_EQ(*outcomes[1].lifeAfter, 0.8f);
	EXPECT_TRUE(outcomes[0].aggression);
}

TEST(AreaEffect, AnEventsValuesCarryTheTribalPowerTwice)
{
	EffectValues values;
	values[EffectKind::Burn] = 100.0f;
	values.radius = 2.0f;
	// Paid strength 1.5 already carries a tribal power of 1.5
	const auto scaled = EventEffectValues(values, 1.5f, 1.5f, 0.5f);
	EXPECT_FLOAT_EQ(scaled[EffectKind::Burn], 100.0f * 1.5f * 1.5f * 0.5f);
	EXPECT_FLOAT_EQ(scaled.radius, 2.0f);
}

TEST(AreaEffect, HurtingVillagersTurnsTheCasterEvilAndHealingGood)
{
	const auto table = AlignmentTable();
	EffectValues hit;
	hit[EffectKind::Hit] = 0.4f;
	const auto hurt = ApplyEffectTo(hit, Villager(static_cast<entt::entity>(1), {}, 1.0f), table, 0.75f, 0.0f);
	// 0.4 hit times the villager's -0.8 times (0.4 of life lost + 0.75)
	EXPECT_NEAR(hurt.alignmentChange, 0.4f * -0.8f * (0.4f + 0.75f), k_Epsilon);
	EffectValues heal;
	heal[EffectKind::Heal] = 0.3f;
	const auto healed = ApplyEffectTo(heal, Villager(static_cast<entt::entity>(1), {}, 0.5f), table, 0.75f, 0.0f);
	EXPECT_NEAR(healed.alignmentChange, 0.3f * 1.0f * (0.3f + 0.75f), k_Epsilon);
	EXPECT_FALSE(healed.aggression);
	// Nothing changed, nothing moves
	const auto full = ApplyEffectTo(heal, Villager(static_cast<entt::entity>(1), {}, 1.0f), table, 0.75f, 0.0f);
	EXPECT_FLOAT_EQ(full.alignmentChange, 0.0f);
}

TEST(AreaEffect, TheAlignmentMovesByTheLifeReadAfterTheDestruction)
{
	const auto table = AlignmentTable();
	EffectValues hit;
	hit[EffectKind::Hit] = 0.4f;
	const auto killed = ApplyEffectTo(hit, Villager(static_cast<entt::entity>(1), {}, 0.3f), table, 0.75f, 0.0f);
	EXPECT_TRUE(killed.destroyed);
	EXPECT_NEAR(killed.alignmentChange, 0.4f * -0.8f * (0.3f + 0.75f), k_Epsilon);
	// A thing that gets all of its life again when it is destroyed counts the change from 0.3 to 1
	const auto revived = WithLifeAfter(killed, hit, 1.0f, table, 0.75f, 0.0f);
	EXPECT_FALSE(revived.destroyed);
	EXPECT_FLOAT_EQ(*revived.lifeAfter, 1.0f);
	EXPECT_NEAR(revived.alignmentChange, 0.4f * -0.8f * (0.7f + 0.75f), k_Epsilon);
	EXPECT_EQ(revived.alignmentType, AlignmentType::Villager);
	// The same life again changes nothing
	const auto same = WithLifeAfter(killed, hit, 0.0f, table, 0.75f, 0.0f);
	EXPECT_EQ(same.alignmentTerms, killed.alignmentTerms);
	EXPECT_TRUE(same.destroyed);
	// A thing with no life before keeps its outcome
	const EffectOutcome lifeless {.entity = static_cast<entt::entity>(2)};
	const auto kept = WithLifeAfter(lifeless, hit, 1.0f, table, 0.75f, 0.0f);
	EXPECT_FALSE(kept.lifeAfter.has_value());
	EXPECT_FLOAT_EQ(kept.alignmentChange, 0.0f);
}

TEST(AreaEffect, TheApplierIsWhatAppliedTheEffectElseTheCastingCreature)
{
	const auto creature = static_cast<entt::entity>(3);
	const auto rock = static_cast<entt::entity>(4);
	// A creature's miracle
	EXPECT_EQ(ApplierOf({.casterCreature = creature}), creature);
	// A creature that applied the effect with no miracle, as a creature that douses a fire
	EXPECT_EQ(ApplierOf({.appliedBy = creature, .playerless = true}), creature);
	// A thrown rock applied it: the rock, not the creature that threw it
	EXPECT_EQ(ApplierOf({.appliedBy = rock}), rock);
	// A fall onto the land, and a player's miracle
	EXPECT_EQ(ApplierOf({.appliedBy = entt::entity {entt::null}}), entt::entity {entt::null});
	EXPECT_EQ(ApplierOf({.player = PlayerNames::PLAYER_ONE}), entt::entity {entt::null});
}

TEST(SpellSource, AMiracleIsAppliedByTheThingThatMadeItElseByItsPlayer)
{
	using ecs::components::Spell;
	using ecs::components::SpellCaster;
	using Kind = SpellCaster::Kind;
	const auto creature = static_cast<entt::entity>(3);
	const auto icon = static_cast<entt::entity>(5);
	const auto makeSpell = [](const SpellCaster& caster) {
		Spell spell {.magicType = MagicType::LightningBolt, .caster = caster};
		spell.creator = ecs::spell_creator::CreatorOf(caster);
		return spell;
	};
	// A creature's miracle: the creature applies it
	const auto byCreature =
	    spells::SourceOf(makeSpell({.kind = Kind::Creature, .player = PlayerNames::PLAYER_ONE, .entity = creature}));
	EXPECT_EQ(byCreature.appliedBy, std::optional(creature));
	EXPECT_EQ(ApplierOf(byCreature), creature);
	EXPECT_FALSE(byCreature.appliedByPlayer);
	// A seed that a spell icon made: the icon applies it, not the player
	const auto byIcon = spells::SourceOf(
	    makeSpell({.kind = Kind::Player, .player = PlayerNames::PLAYER_ONE, .madeBySpellIcon = true, .icon = icon}));
	EXPECT_EQ(byIcon.appliedBy, std::optional(icon));
	EXPECT_FALSE(byIcon.appliedByPlayer);
	EXPECT_FALSE(AppliedByOwnPlayer(byIcon, PlayerNames::PLAYER_ONE));
	// A seed that no icon made, as from a globe: the player applies it, and no thing does
	const auto byPlayer =
	    spells::SourceOf(makeSpell({.kind = Kind::Player, .player = PlayerNames::PLAYER_ONE, .withoutIcon = true}));
	EXPECT_EQ(byPlayer.appliedBy, std::optional(entt::entity {entt::null}));
	EXPECT_TRUE(byPlayer.appliedByPlayer);
	EXPECT_TRUE(AppliedByOwnPlayer(byPlayer, PlayerNames::PLAYER_ONE));
	EXPECT_FALSE(AppliedByOwnPlayer(byPlayer, PlayerNames::PLAYER_TWO));
	// A script's miracle for the neutral player
	EXPECT_TRUE(spells::SourceOf(makeSpell({.kind = Kind::Player})).appliedByPlayer);
	// The maker gone: nothing applies it, and no creature counts what it destroys
	auto orphan = makeSpell({.kind = Kind::Creature, .player = PlayerNames::PLAYER_ONE, .entity = creature});
	orphan.creator = entt::null;
	const auto byNothing = spells::SourceOf(orphan);
	EXPECT_EQ(byNothing.appliedBy, std::optional(entt::entity {entt::null}));
	EXPECT_EQ(ApplierOf(byNothing), entt::entity {entt::null});
	EXPECT_FALSE(byNothing.appliedByPlayer);
	EXPECT_EQ(byNothing.player, PlayerNames::PLAYER_ONE);
}

TEST(AreaEffect, TheStrikeOfAStormBoltIsTheNeutralPlayersAndNothingAppliesIt)
{
	// The strike has a player for the life, the fire and the alignment, but no thing, so no town counts an attack
	const auto source = StormBoltSource();
	EXPECT_EQ(source.player, PlayerNames::NEUTRAL);
	EXPECT_FALSE(source.playerless);
	ASSERT_TRUE(source.appliedBy.has_value());
	EXPECT_EQ(*source.appliedBy, entt::entity {entt::null});
	EXPECT_EQ(ApplierOf(source), entt::entity {entt::null});
}

TEST(AreaEffect, TheNeutralPlayerTakesTheAlignmentOfItsEffects)
{
	// The strike of a storm bolt moves the waiting alignment of the neutral player
	EXPECT_EQ(AlignmentPlayerOf(StormBoltSource()), PlayerNames::NEUTRAL);
	EXPECT_EQ(AlignmentPlayerOf(EffectSource {.player = PlayerNames::PLAYER_TWO}), PlayerNames::PLAYER_TWO);
	// An effect from no player moves the alignment of no player
	EXPECT_FALSE(AlignmentPlayerOf(EffectSource {.playerless = true}).has_value());
}

TEST(AreaEffect, TheNeutralPlayerTellsTheWaterOnCropsDeedToNoCreature)
{
	// Water from the neutral player tells the deed as the neutral player, as water from any player does
	EXPECT_EQ(AlignmentPlayerOf(EffectSource {.player = PlayerNames::NEUTRAL}), PlayerNames::NEUTRAL);
	EXPECT_EQ(AlignmentPlayerOf(EffectSource {.player = PlayerNames::PLAYER_ONE}), PlayerNames::PLAYER_ONE);
	// The neutral player leads no creature, so no creature learns the deed from it
	EXPECT_FALSE(creature_leash::CanLead(PlayerNames::NEUTRAL));
	EXPECT_TRUE(creature_leash::CanLead(PlayerNames::PLAYER_ONE));
}

TEST(AreaEffect, HeatCountsOnlyWithAChangeOfLifeAndInFull)
{
	const auto table = AlignmentTable();
	auto receiver = Villager(static_cast<entt::entity>(1), {}, 1.0f);
	receiver.defence.combustionTemperature = 100.0f;
	receiver.defence.heatMultiplier = 1.0f;
	// Heat alone heats, taking no life, so the caster's alignment doesn't move
	EffectValues burn;
	burn[EffectKind::Burn] = 1100.0f;
	EXPECT_FLOAT_EQ(ApplyEffectTo(burn, receiver, table, 0.75f, 0.0f).alignmentChange, 0.0f);
	// With a hit it counts by the harm it would do, 1 here, though that is more than the life lost
	burn[EffectKind::Hit] = 0.1f;
	const auto outcome = ApplyEffectTo(burn, receiver, table, 0.75f, 0.0f);
	const float weight = 0.1f + 0.75f;
	EXPECT_NEAR(outcome.alignmentChange, (0.1f * -0.8f * weight) + (1.0f * -1.0f * weight), k_Epsilon);
}

TEST(AreaEffect, AnyHarmThatIsNotZeroAttacksTheTown)
{
	const auto table = AlignmentTable();
	auto receiver = Villager(static_cast<entt::entity>(1), {}, 1.0f);
	receiver.defence.combustionTemperature = 100.0f;
	// A burn multiplier below zero gives a heat harm below zero. The game tests the harm for zero, so this still counts.
	receiver.defence.heatMultiplier = -1.0f;
	EffectValues burn;
	burn[EffectKind::Burn] = 1100.0f;
	const auto outcome = ApplyEffectTo(burn, receiver, table, 0.75f, 0.0f);
	EXPECT_LT(outcome.burnt, 0.0f);
	EXPECT_TRUE(outcome.aggression);
	// With no harm there is no attack
	receiver.defence.heatMultiplier = 0.0f;
	EXPECT_FALSE(ApplyEffectTo(burn, receiver, table, 0.75f, 0.0f).aggression);
}

TEST(AreaEffect, TheChangeIsDampedByHowFarTheCasterLeans)
{
	// An evil caster turns more evil less, and good more
	EXPECT_NEAR(DampAlignmentChange(-0.1f, -0.5f), -0.1f * 0.75f, k_Epsilon);
	EXPECT_NEAR(DampAlignmentChange(0.1f, -0.5f), 0.1f * 1.25f, k_Epsilon);
	EXPECT_NEAR(DampAlignmentChange(0.1f, 0.0f), 0.1f, k_Epsilon);
}

TEST(AreaEffect, AKillDestroysItAndACrushMakesPeopleReact)
{
	const auto table = AlignmentTable();
	EffectValues crush;
	crush[EffectKind::Crush] = 2.0f;
	const auto outcome = ApplyEffectTo(crush, Villager(static_cast<entt::entity>(1), {}, 0.5f), table, 0.75f, 0.0f);
	EXPECT_TRUE(outcome.destroyed);
	EXPECT_TRUE(outcome.crushed);
	EXPECT_FLOAT_EQ(*outcome.lifeAfter, 0.0f);
	// Something without life is reached but loses none, and moves no alignment
	EffectReceiver hut {.entity = static_cast<entt::entity>(9), .radius = 4.0f, .height = 5.0f};
	hut.alignmentType = AlignmentType::Building;
	const auto building = ApplyEffectTo(crush, hut, table, 0.75f, 0.0f);
	EXPECT_FALSE(building.lifeAfter.has_value());
	EXPECT_FALSE(building.destroyed || building.crushed);
	EXPECT_FLOAT_EQ(building.alignmentChange, 0.0f);
}

TEST(AreaEffect, ThePendingAlignmentScalesTheTurnsChangeAndIsThenGone)
{
	float pending = 0.5f;
	float alignment = 0.0f;
	alignment = StepPendingAlignment(alignment, pending, 0.0019444f);
	EXPECT_NEAR(alignment, 0.5f * 0.0019444f, 1e-7f);
	EXPECT_FLOAT_EQ(pending, 0.0f);
	// Nothing carries over to the next turn
	alignment = StepPendingAlignment(alignment, pending, 0.0019444f);
	EXPECT_NEAR(alignment, 0.5f * 0.0019444f, 1e-7f);
	// More than a whole change waiting counts as a whole one
	pending = -5.0f;
	alignment = StepPendingAlignment(0.0f, pending, 0.01f);
	EXPECT_FLOAT_EQ(alignment, -0.01f);
	pending = -5.0f;
	alignment = StepPendingAlignment(-0.999f, pending, 0.01f);
	EXPECT_FLOAT_EQ(alignment, -1.0f);
	// A change that is not a number counts as a whole evil one
	pending = std::numeric_limits<float>::quiet_NaN();
	EXPECT_FLOAT_EQ(StepPendingAlignment(0.0f, pending, 0.01f), -0.01f);
	pending = 0.0f;
	EXPECT_FLOAT_EQ(StepPendingAlignment(std::numeric_limits<float>::quiet_NaN(), pending, 0.01f), -1.0f);
}

// Impressiveness

TEST(Impressiveness, CloseByAllOfItAtTheEdgeAboutATenth)
{
	EXPECT_FLOAT_EQ(DistanceChangeToBelief(0.0f, 60.0f), 1.0f);
	EXPECT_NEAR(DistanceChangeToBelief(60.0f, 60.0f), 0.11443728f, 1e-6f);
	EXPECT_NEAR(DistanceChangeToBelief(600.0f, 60.0f), 0.11443728f, 1e-6f);
	// Falling all the way between
	EXPECT_GT(DistanceChangeToBelief(20.0f, 60.0f), DistanceChangeToBelief(50.0f, 60.0f));
}

TEST(Impressiveness, ItMultipliesTheLandsBalanceTheMiracleTheReactionAndTheBoredom)
{
	const float value = ImpressiveValue({.landBalance = 2.0f,
	                                     .impressiveValue = 3.0f,
	                                     .reactionMultiplier = 0.5f,
	                                     .distance = 0.0f,
	                                     .maxDistance = 60.0f,
	                                     .power = 1.0f,
	                                     .boredom = 0.25f});
	EXPECT_FLOAT_EQ(value, 2.0f * 3.0f * 0.5f * 0.25f);
	// The game multiplies the boredom, the power and the distance first, then the multiplier, the value and the land's
	// balance. Each step rounds to a float, so the other order gives a different last bit.
	const float ordered = ImpressiveValue({.landBalance = 0.54f,
	                                       .impressiveValue = 1.94f,
	                                       .reactionMultiplier = 2.62f,
	                                       .distance = 0.0f,
	                                       .maxDistance = 60.0f,
	                                       .power = 1.62f,
	                                       .boredom = 2.25f});
	EXPECT_EQ(ordered, 10.004476f);
	// Each impression adds the belief table's boredom, -0.02, by the villager's share of its town; never below 0
	EXPECT_FLOAT_EQ(BoredomAfterImpression(1.0f, -0.02f * 0.5f), 0.99f);
	EXPECT_FLOAT_EQ(BoredomAfterImpression(0.005f, -0.02f), 0.0f);
}

TEST(Impressiveness, AMissionaryMultipliesTheLandsBalanceAndItsValueFirst)
{
	// The game multiplies the land's balance and the value of the missionary first, then the reaction's multiplier. The
	// order of a miracle gives a different last bit.
	const ImpressionInputs inputs {.landBalance = 1.24f,
	                               .impressiveValue = 2.13f,
	                               .reactionMultiplier = 1.96f,
	                               .distance = 0.0f,
	                               .maxDistance = 60.0f,
	                               .power = 1.0f,
	                               .boredom = 1.0f};
	EXPECT_EQ(MissionaryImpressiveValue(inputs), 5.176752f);
	EXPECT_EQ(ImpressiveValue(inputs), 5.1767526f);
	// The power has no effect on the preaching
	auto stronger = inputs;
	stronger.power = 3.0f;
	EXPECT_EQ(MissionaryImpressiveValue(stronger), 5.176752f);
}

TEST(Impressiveness, BoredomWearsOffAtEachTownTurnBelowOne)
{
	EXPECT_FLOAT_EQ(BoredomAtTownTurn(0.5f, 0.00056f, 1.0f), 0.5f + 0.00056f);
	EXPECT_FLOAT_EQ(BoredomAtTownTurn(0.5f, 0.00056f, 2.0f), 0.5f + 0.00112f);
	// It is kept as it was rather than reach 1
	EXPECT_FLOAT_EQ(BoredomAtTownTurn(0.9999f, 0.00056f, 1.0f), 0.9999f);
	EXPECT_FLOAT_EQ(BoredomAtTownTurn(1.0f, 0.00056f, 1.0f), 1.0f);
}

TEST(Impressiveness, AnImpressionMovesTheAlignmentByItsKindAndTheTownsDesire)
{
	EXPECT_FLOAT_EQ(ImpressionAlignment(-0.01f, std::nullopt), -0.01f);
	EXPECT_FLOAT_EQ(ImpressionAlignment(0.01f, 0.5f), 0.005f);
}

TEST(Impressiveness, CloserMeansMoreUrgentToFlee)
{
	EXPECT_FLOAT_EQ(FleeFromSpellPriority(150.0f, 0.0f), 250.0f);
	EXPECT_NEAR(FleeFromSpellPriority(150.0f, k_FleeUrgencyReach * 0.5f), 200.0f, k_Epsilon);
	EXPECT_FLOAT_EQ(FleeFromSpellPriority(150.0f, 200.0f), 150.0f);
}

// What a miracle looks to a creature like its player did

// A creature's size impresses between 1 and 4 times its species' multiplier, after its species' addition
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(MagicFoundation, CreatureImpressiveSizeIsHeldBetweenOneAndFour)
{
	EXPECT_FLOAT_EQ(magic::CreatureImpressiveSize(0.5f, 0.2f, 2.0f), 2.0f);
	EXPECT_FLOAT_EQ(magic::CreatureImpressiveSize(1.5f, 0.5f, 2.0f), 4.0f);
	EXPECT_FLOAT_EQ(magic::CreatureImpressiveSize(3.5f, 1.0f, 0.5f), 2.0f);
}

// A creature impresses by its size, the town's weariness, the distance, what it last did times the reaction's
// multiplier, and the land's balance; a town only curious about it takes its one-off belief for seeing a creature instead
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(MagicFoundation, CreatureImpressiveValue)
{
	magic::CreatureImpressionInputs inputs {.landBalance = 2.0f,
	                                        .actionImpressiveness = 3.0f,
	                                        .reactionMultiplier = 0.5f,
	                                        .distance = 0.0f,
	                                        .maxDistance = 100.0f,
	                                        .boredom = 0.5f,
	                                        .size = 2.0f,
	                                        .sizeAddition = 0.0f,
	                                        .sizeMultiplier = 1.0f};
	const float near = magic::DistanceChangeToBelief(0.0f, 100.0f);
	EXPECT_FLOAT_EQ(magic::CreatureImpressiveValue(inputs), 2.0f * 0.5f * near * 1.5f * 2.0f);
	inputs.curiousTownBelief = 4.0f;
	EXPECT_FLOAT_EQ(magic::CreatureImpressiveValue(inputs), 2.0f * 0.5f * near * 4.0f * 2.0f);
}

// A creature's life below 0 after a fight: a small heal keeps it below 0, a heal stops at full life, and a harm more
// than the life makes the life 0
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(AreaEffect, ACreatureLifeBelowZeroTakesAHealAndAHarmAsACreature)
{
	EXPECT_EQ(magic::CreatureLifeAfterEffect(-0.5f, 0.25f, 0.0f), -0.25f);
	EXPECT_EQ(magic::CreatureLifeAfterEffect(-0.5f, 0.0f, 0.0f), -0.5f);
	EXPECT_EQ(magic::CreatureLifeAfterEffect(-0.5f, 2.0f, 0.0f), -0.5f + (1.0f - -0.5f));
	EXPECT_EQ(magic::CreatureLifeAfterEffect(-0.5f, 0.0f, 0.1f), 0.0f);
	EXPECT_EQ(magic::CreatureLifeAfterEffect(0.5f, 0.0f, 0.25f), 0.25f);
	EXPECT_EQ(magic::CreatureLifeAfterEffect(0.5f, 0.75f, 0.25f), 0.75f);
	// The effect on a creature receiver keeps its life below 0 where the effect takes no life
	auto creature = Villager(static_cast<entt::entity>(1), {}, -0.5f);
	creature.creature = true;
	EffectValues heal;
	heal[EffectKind::Heal] = 0.25f;
	EXPECT_EQ(ApplyEffectTo(heal, creature, AlignmentTable(), 0.75f, 0.0f).lifeAfter, std::optional<float>(-0.25f));
	// A villager keeps a life of 0 to 1
	auto villager = Villager(static_cast<entt::entity>(1), {}, -0.5f);
	EXPECT_EQ(ApplyEffectTo(heal, villager, AlignmentTable(), 0.75f, 0.0f).lifeAfter, std::optional<float>(0.0f));
}
