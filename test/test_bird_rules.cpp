/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <limits>
#include <numbers>
#include <vector>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Animals/AnimalRules.h"
#include "Animals/BirdRules.h"

using namespace openblack;
using namespace openblack::animals::birds;

namespace
{
/// A roll that always gives the same whole number, below whatever it is asked for
auto Always(uint32_t value)
{
	return [value](uint32_t below) { return below == 0 ? 0 : value % below; };
}
} // namespace

TEST(BirdRules, OnlyTheLandsOwnKindsAreLandBirds)
{
	for (const auto type :
	     {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull, AnimalInfo::Bat})
	{
		EXPECT_TRUE(IsLandBird(type));
	}
	// The vulture's kind is never made, and the miracles' and the unused temple rows aren't the land's
	for (const auto type : {AnimalInfo::Vulture, AnimalInfo::CitadelDove, AnimalInfo::CitadelBat, AnimalInfo::SpellDove,
	                        AnimalInfo::SpellBat, AnimalInfo::Sheep})
	{
		EXPECT_FALSE(IsLandBird(type));
	}
}

TEST(BirdRules, EveryBirdTheGameMakesInterestsACreatureAsADove)
{
	for (const auto type : {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull,
	                        AnimalInfo::Bat, AnimalInfo::Vulture, AnimalInfo::SpellDove, AnimalInfo::SpellBat})
	{
		EXPECT_TRUE(InterestsACreatureAsADove(type));
	}
	// The game makes no bird for the temple's own rows, and the other animals have the interest of an animal
	for (const auto type : {AnimalInfo::CitadelDove, AnimalInfo::CitadelBat, AnimalInfo::Sheep, AnimalInfo::SpellWolf})
	{
		EXPECT_FALSE(InterestsACreatureAsADove(type));
	}
}

TEST(BirdRules, OnlyAVultureKeepsItsClip)
{
	EXPECT_TRUE(KeepsItsClip(AnimalInfo::Vulture));
	for (const auto type : {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull,
	                        AnimalInfo::Bat, AnimalInfo::SpellDove, AnimalInfo::SpellBat, AnimalInfo::Sheep})
	{
		EXPECT_FALSE(KeepsItsClip(type));
	}
}

TEST(BirdRules, ABirdKeepsItsClipWhenAMoveStarts)
{
	for (const auto type : {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull,
	                        AnimalInfo::Bat, AnimalInfo::SpellDove, AnimalInfo::SpellBat, AnimalInfo::Vulture})
	{
		EXPECT_TRUE(MoveKeepsClip(type));
	}
	for (const auto type : {AnimalInfo::Sheep, AnimalInfo::Cow, AnimalInfo::Wolf, AnimalInfo::SpellWolf, AnimalInfo::Lion})
	{
		EXPECT_FALSE(MoveKeepsClip(type));
	}
}

TEST(BirdRules, MostKindsFlapOnAZeroAndGlideOtherwise)
{
	EXPECT_EQ(FlyingClip(AnimalInfo::Crow, Always(0)), AnimId::CrowFlap);
	EXPECT_EQ(FlyingClip(AnimalInfo::Crow, Always(1)), AnimId::CrowGlide);
	EXPECT_EQ(FlyingClip(AnimalInfo::Dove, Always(0)), AnimId::DoveFlap);
	EXPECT_EQ(FlyingClip(AnimalInfo::Dove, Always(1)), AnimId::DoveGlide);
	EXPECT_EQ(FlyingClip(AnimalInfo::Pigeon, Always(0)), AnimId::PigeonFlap);
	EXPECT_EQ(FlyingClip(AnimalInfo::Pigeon, Always(1)), AnimId::PigeonGlide);
	EXPECT_EQ(FlyingClip(AnimalInfo::Seagull, Always(0)), AnimId::SeagullFlap);
	EXPECT_EQ(FlyingClip(AnimalInfo::Seagull, Always(1)), AnimId::SeagullGlide);
}

TEST(BirdRules, ASwallowChoosesAmongThreeAndABatAlwaysFlaps)
{
	EXPECT_EQ(FlyingClip(AnimalInfo::Swallow, Always(0)), AnimId::SwallowFlap);
	EXPECT_EQ(FlyingClip(AnimalInfo::Swallow, Always(1)), AnimId::SwallowEraticglide);
	EXPECT_EQ(FlyingClip(AnimalInfo::Swallow, Always(2)), AnimId::SwallowCalmglide);
	// A bat doesn't roll at all
	std::vector<uint32_t> asked;
	const auto clip = FlyingClip(AnimalInfo::Bat, [&asked](uint32_t below) {
		asked.push_back(below);
		return 0u;
	});
	EXPECT_EQ(clip, AnimId::BatFlap);
	EXPECT_TRUE(asked.empty());
}

TEST(BirdRules, EachKindLiesDeadInItsOwnClip)
{
	EXPECT_EQ(DeadClip(AnimalInfo::Crow), AnimId::CrowGlide);
	EXPECT_EQ(DeadClip(AnimalInfo::Dove), AnimId::DoveFlap);
	EXPECT_EQ(DeadClip(AnimalInfo::Pigeon), AnimId::PigeonGlide);
	EXPECT_EQ(DeadClip(AnimalInfo::Seagull), AnimId::SeagullGentleflap);
	EXPECT_EQ(DeadClip(AnimalInfo::Swallow), AnimId::SwallowEraticglide);
	EXPECT_EQ(DeadClip(AnimalInfo::Bat), AnimId::BatGlide);
	EXPECT_FALSE(DeadClip(AnimalInfo::Cow).has_value());
}

TEST(BirdRules, LandBirdsBankSlowerThanTheMiraclesBirds)
{
	EXPECT_FLOAT_EQ(BankOf(AnimalInfo::Seagull).angle, 0.5f);
	EXPECT_FLOAT_EQ(BankOf(AnimalInfo::Seagull).seconds, 2.0f);
	EXPECT_FLOAT_EQ(BankOf(AnimalInfo::SpellDove).angle, 0.5f);
	EXPECT_FLOAT_EQ(BankOf(AnimalInfo::SpellDove).seconds, 0.5f);
	EXPECT_FLOAT_EQ(BankOf(AnimalInfo::SpellBat).seconds, 0.5f);
}

TEST(BirdRules, TheLeaderGivesUpItsLegOnceItsStayTimeIsUp)
{
	EXPECT_FALSE(LeaderPicksNewLeg(99, 100));
	EXPECT_TRUE(LeaderPicksNewLeg(100, 100));
	EXPECT_TRUE(LeaderPicksNewLeg(101, 100));
}

TEST(BirdRules, ABirdWithNoAgeGetsARandomOne)
{
	EXPECT_EQ(ScriptBirdAge(13, true, Always(7)), 13u);
	std::vector<uint32_t> asked;
	const auto roll = [&asked](uint32_t below) {
		asked.push_back(below);
		return below - 1;
	};
	EXPECT_EQ(ScriptBirdAge(0, true, roll), 24u);
	EXPECT_EQ(ScriptBirdAge(0, false, roll), 44u);
	EXPECT_EQ(asked, (std::vector<uint32_t> {20, 40}));
	EXPECT_EQ(ScriptBirdAge(0, true, Always(0)), 5u);
}

TEST(BirdRules, AFlocksOwnHeightGoesBeforeItsKinds)
{
	EXPECT_FLOAT_EQ(BaseHeight(0.0f, 40.0f), 40.0f);
	EXPECT_FLOAT_EQ(BaseHeight(25.0f, 40.0f), 25.0f);
}

TEST(BirdRules, AGoodTempleHasDovesAndAnEvilOneBats)
{
	EXPECT_EQ(TempleBirdKind(0.3f), AnimalInfo::Dove);
	EXPECT_EQ(TempleBirdKind(0.0f), AnimalInfo::Dove);
	EXPECT_EQ(TempleBirdKind(-0.01f), AnimalInfo::Bat);
}

TEST(BirdRules, ATemplesBirdsGrowWithHowFarItsPlayerIsFromNeutral)
{
	EXPECT_EQ(TempleBirdCount(1.0f, 20, true), 20u);
	EXPECT_EQ(TempleBirdCount(-1.0f, 20, true), 20u);
	EXPECT_EQ(TempleBirdCount(0.5f, 20, true), 10u);
	// Cut down to a whole bird: none until a twentieth of the way
	EXPECT_EQ(TempleBirdCount(0.049f, 20, true), 0u);
	EXPECT_EQ(TempleBirdCount(-0.07f, 20, true), 1u);
	EXPECT_EQ(TempleBirdCount(1.0f, 20, false), 0u);
}

TEST(BirdRules, TheTemplesFlockMovesOneBirdAtATime)
{
	EXPECT_EQ(StepTowards(3, 5), TempleFlockStep::AddOne);
	EXPECT_EQ(StepTowards(5, 5), TempleFlockStep::None);
	EXPECT_EQ(StepTowards(6, 0), TempleFlockStep::RemoveOne);
}

TEST(BirdRules, TheTemplesBirdsFlyTenMetresOverItsModel)
{
	EXPECT_FLOAT_EQ(TempleFlockHeight(1.0f, 30.0f), 40.0f);
	EXPECT_FLOAT_EQ(TempleFlockHeight(1.5f, 20.0f), 40.0f);
}

TEST(BirdRules, ACreaturePicksUpOnlyABirdUnderAMetreAboveTheLand)
{
	EXPECT_TRUE(CreatureCanPickUp(0.0f));
	EXPECT_TRUE(CreatureCanPickUp(0.99f));
	EXPECT_FALSE(CreatureCanPickUp(1.0f));
	EXPECT_FALSE(CreatureCanPickUp(20.0f));
}

TEST(BirdRules, ACreatureStampsOnlyOnABirdLowerThanAQuarterOfItsOwnHeight)
{
	// A creature 15 m tall reaches birds under 3.75 m
	EXPECT_TRUE(CreatureCanStompOn(0.0f, 15.0f));
	EXPECT_TRUE(CreatureCanStompOn(3.7f, 15.0f));
	EXPECT_FALSE(CreatureCanStompOn(3.75f, 15.0f));
	// A small one only those on the ground
	EXPECT_TRUE(CreatureCanStompOn(0.5f, 3.0f));
	EXPECT_FALSE(CreatureCanStompOn(1.0f, 3.0f));
}

TEST(BirdRules, ADeadBodyLiesItsTurnsAndOneMoreUnlessAScriptControlsIt)
{
	int16_t left = 2;
	EXPECT_FALSE(animals::DeadBodyGoes(left, false));
	EXPECT_FALSE(animals::DeadBodyGoes(left, false));
	EXPECT_TRUE(animals::DeadBodyGoes(left, false));
	// Under a script's control its turns don't count down
	int16_t held = 0;
	EXPECT_FALSE(animals::DeadBodyGoes(held, true));
	EXPECT_EQ(held, 0);
	EXPECT_TRUE(animals::DeadBodyGoes(held, false));
}

TEST(BirdRules, ADeadBodyWithACountBelowNoneLiesUntilTheCountComesRound)
{
	// The count goes from its lowest value round to its highest value, then down to none
	int16_t left = -1;
	EXPECT_FALSE(animals::DeadBodyGoes(left, false));
	EXPECT_EQ(left, -2);
	left = std::numeric_limits<int16_t>::min();
	EXPECT_FALSE(animals::DeadBodyGoes(left, false));
	EXPECT_EQ(left, std::numeric_limits<int16_t>::max());
}

TEST(BirdRules, ADyingBirdFallsAndAnyOtherAnimalWaitsForItsFall)
{
	// A bird falls out of the sky through the physics
	EXPECT_EQ(animals::DyingTurnOf(true), animals::DyingTurn::Fall);
	// Any other animal starts to wait for its fall in its first turn of the dying state
	EXPECT_EQ(animals::DyingTurnOf(false), animals::DyingTurn::WaitForTheFall);
}

TEST(BirdRules, ADeadBodysSmokeRisesHalfItsHeightOutTheWayItFaces)
{
	const glm::vec3 lying {10.0f, 2.0f, 20.0f};
	const auto east = animals::DeadBodySmokePlace(lying, 0.0f, 0.4f);
	EXPECT_FLOAT_EQ(east.x, 10.2f);
	EXPECT_FLOAT_EQ(east.y, 2.0f);
	EXPECT_FLOAT_EQ(east.z, 20.0f);
	const auto south = animals::DeadBodySmokePlace(lying, std::numbers::pi_v<float> * 0.5f, 0.4f);
	EXPECT_NEAR(south.x, 10.0f, 1e-5f);
	EXPECT_NEAR(south.z, 20.2f, 1e-5f);
}

TEST(BirdRules, AnAnimalInAHandTakesItsTurn)
{
	using animals::TakesOwnTurn;
	EXPECT_TRUE(TakesOwnTurn({}));
	// In the player's hand or in the hand of a creature, its needs grow and a creature can make it die
	EXPECT_TRUE(TakesOwnTurn({.playersHand = true}));
	EXPECT_TRUE(TakesOwnTurn({.creature = true}));
	// In the air it counts its turns and lets go of its target
	EXPECT_TRUE(TakesOwnTurn({.physics = true}));
	// It takes no turn while a tornado carries it
	EXPECT_FALSE(TakesOwnTurn({.tornado = true}));
	EXPECT_FALSE(TakesOwnTurn({.tornado = true, .physics = true}));
}

TEST(BirdRules, AnAnimalWithNoLifeLiesDeadAtOnceOnlyWhenAKillMadeItDie)
{
	using animals::LandedAs;
	using animals::LandsAs;
	EXPECT_EQ(LandsAs(true, false), LandedAs::Landed);
	// The mark of a kill does not stop a landing with life
	EXPECT_EQ(LandsAs(true, true), LandedAs::Landed);
	// A body that a hunter ate has no mark, so it falls dying again
	EXPECT_EQ(LandsAs(false, false), LandedAs::Dying);
	EXPECT_EQ(LandsAs(false, true), LandedAs::Dead);
}

TEST(BirdRules, AnAnimalLetsGoOfATargetThatIsGoneOrInThePlayersHand)
{
	using animals::DropOfTarget;
	using animals::TargetDrop;
	EXPECT_EQ(DropOfTarget({}), TargetDrop::Keeps);
	// An animal in a hand keeps a target that is in the world
	EXPECT_EQ(DropOfTarget({.inHand = true}), TargetDrop::Keeps);
	EXPECT_EQ(DropOfTarget({.gone = true}), TargetDrop::DropsAndDecides);
	EXPECT_EQ(DropOfTarget({.inPlayersHand = true}), TargetDrop::DropsAndDecides);
	// The state of the hand refuses the change, so the animal only lets go of the target
	EXPECT_EQ(DropOfTarget({.gone = true, .inHand = true}), TargetDrop::Drops);
	EXPECT_EQ(DropOfTarget({.inPlayersHand = true, .inHand = true}), TargetDrop::Drops);
	// The state of the flight also refuses the change
	EXPECT_EQ(DropOfTarget({.flying = true}), TargetDrop::Keeps);
	EXPECT_EQ(DropOfTarget({.gone = true, .flying = true}), TargetDrop::Drops);
	EXPECT_EQ(DropOfTarget({.inPlayersHand = true, .flying = true}), TargetDrop::Drops);
}

TEST(BirdRules, TheStateOfTheHandLetsAnAnimalGoOnlyIntoFlightALandingOrDeath)
{
	using animals::HandStateAllows;
	// Flying, landed, and the states of death from the start of a death to brought down
	for (const uint8_t state : {10, 11, 13, 14, 15, 16, 17})
	{
		EXPECT_TRUE(HandStateAllows(state)) << static_cast<int>(state);
	}
	// No other state: for example a move, being eaten, the state of the hand itself, a wander or deciding again
	for (const uint8_t state : {0, 1, 12, 18, 24, 31, 43})
	{
		EXPECT_FALSE(HandStateAllows(state)) << static_cast<int>(state);
	}
}

TEST(BirdRules, TheHealNeverHealsABird)
{
	for (const auto type : {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull,
	                        AnimalInfo::Bat, AnimalInfo::Vulture, AnimalInfo::SpellDove, AnimalInfo::SpellBat})
	{
		EXPECT_FALSE(TheHealHeals(type)) << static_cast<int>(type);
	}
	for (const auto type : {AnimalInfo::Cow, AnimalInfo::Sheep, AnimalInfo::Horse, AnimalInfo::Pig, AnimalInfo::Tortoise,
	                        AnimalInfo::Lion, AnimalInfo::Tiger, AnimalInfo::Leopard, AnimalInfo::Wolf})
	{
		EXPECT_TRUE(TheHealHeals(type)) << static_cast<int>(type);
	}
}

// The draw of a bird shows no fire on it. The draw of each other animal shows its fire.
TEST(BirdRules, OnlyTheDrawOfABirdShowsNoFire)
{
	for (const auto type : {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull,
	                        AnimalInfo::Bat, AnimalInfo::Vulture, AnimalInfo::SpellDove, AnimalInfo::SpellBat})
	{
		EXPECT_FALSE(DrawnWithItsFire(type)) << static_cast<int>(type);
	}
	for (const auto type : {AnimalInfo::Cow, AnimalInfo::Sheep, AnimalInfo::Horse, AnimalInfo::Pig, AnimalInfo::Tortoise,
	                        AnimalInfo::Lion, AnimalInfo::Tiger, AnimalInfo::Leopard, AnimalInfo::Wolf, AnimalInfo::SpellWolf})
	{
		EXPECT_TRUE(DrawnWithItsFire(type)) << static_cast<int>(type);
	}
}

// The draw of a bird on the land does not lean it to the slope. The draw of each other animal leans it.
TEST(BirdRules, OnlyTheDrawOfABirdDoesNotLeanToTheSlope)
{
	for (const auto type : {AnimalInfo::Crow, AnimalInfo::Dove, AnimalInfo::Swallow, AnimalInfo::Pigeon, AnimalInfo::Seagull,
	                        AnimalInfo::Bat, AnimalInfo::Vulture, AnimalInfo::SpellDove, AnimalInfo::SpellBat})
	{
		EXPECT_FALSE(DrawnLeanedToTheSlope(type)) << static_cast<int>(type);
	}
	for (const auto type : {AnimalInfo::Cow, AnimalInfo::Sheep, AnimalInfo::Horse, AnimalInfo::Pig, AnimalInfo::Tortoise,
	                        AnimalInfo::Lion, AnimalInfo::Tiger, AnimalInfo::Leopard, AnimalInfo::Wolf, AnimalInfo::SpellWolf})
	{
		EXPECT_TRUE(DrawnLeanedToTheSlope(type)) << static_cast<int>(type);
	}
}

TEST(BirdRules, ADyingBirdFallsForwardAtTheSpeedOfItsMove)
{
	// 6553 map units a turn is a little under 10 metres a second
	constexpr uint16_t k_Speed = 6553;
	constexpr float k_Metres = 9.999084f;
	// Angle 0 points along x, a quarter turn (512) along z. The other part is what is left of the sine or cosine of the
	// quarter turn the game adds, in float
	const auto alongX = DyingFallVelocity(0, k_Speed);
	EXPECT_FLOAT_EQ(alongX.x, k_Metres);
	EXPECT_EQ(alongX.y, 0.0f);
	EXPECT_NEAR(alongX.z, 4.3707388e-07f, 1e-12f);
	const auto alongZ = DyingFallVelocity(512, k_Speed);
	EXPECT_NEAR(alongZ.x, -8.7414776e-07f, 1e-12f);
	EXPECT_FLOAT_EQ(alongZ.z, k_Metres);
	// A bird that does not move falls straight down
	const auto still = DyingFallVelocity(300, 0);
	EXPECT_EQ(glm::length(still), 0.0f);
}
