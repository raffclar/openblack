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
#include <cstring>

#include <array>
#include <bit>
#include <memory>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureDesires.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreaturePhysiology.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::creature_physiology;

namespace
{
constexpr float k_Tolerance = 1e-6f;
/// The seconds of a game day and night, as the game's default cycle
constexpr float k_DayLength = 1700.0f;

/// A made-up species with round numbers
Species Fake()
{
	return {.startEnergy = 1.0f,
	        .startWarmth = 0.0f,
	        .comfortTemperature = 15.0f,
	        .secondsPerAgeTick = 10,
	        .growUpMinutes = 120.0f,
	        .lowEnergyThreshold = 0.2f,
	        .exhaustionRate = 1e-3f,
	        .secondsToDehydrate = 100.0f,
	        .strengthDecay = 1.0f,
	        .carryStrengthMinutes = 5.0f,
	        .energyDrain = 0.01f,
	        .fatBurn = 0.001f,
	        .overeatFatFactor = 0.1f,
	        .sleepHeal = 0.01f,
	        .sleepRecover = 0.02f,
	        .sleepLength = 0.5f,
	        .foodToEnergy = 1000.0f,
	        .pooPerEnergy = 0.5f};
}

Turn Standing(float temperature = 15.0f)
{
	return {.moving = false,
	        .slowEnergyUse = false,
	        .fastGrowth = false,
	        .phase = 13,
	        .carriedWeight = std::nullopt,
	        .temperature = temperature,
	        .turnsPerSecond = 10.0f};
}
} // namespace

TEST(CreaturePhysiology, ANewBodyStartsFromItsSpecies)
{
	auto species = Fake();
	species.startEnergy = 0.75f;
	species.startWarmth = -0.25f;
	const auto needs = Start(species);
	EXPECT_FLOAT_EQ(needs.energy, 0.75f);
	EXPECT_FLOAT_EQ(needs.warmth, -0.25f);
	EXPECT_FLOAT_EQ(Hunger(needs), 0.25f);
	EXPECT_FLOAT_EQ(needs.life, 1.0f);
	EXPECT_EQ(needs.age, 0u);
}

TEST(CreaturePhysiology, ItAgesOncePerTickOfGameTime)
{
	auto needs = Start(Fake());
	Shape shape;
	// Ten seconds of ten turns each
	for (int i = 0; i < 99; ++i)
	{
		TickTurn(needs, shape, Fake(), Standing());
	}
	EXPECT_EQ(needs.age, 0u);
	TickTurn(needs, shape, Fake(), Standing());
	EXPECT_EQ(needs.age, 1u);
}

TEST(CreaturePhysiology, NothingChangesBeforeTheBodyStage)
{
	auto needs = Start(Fake());
	Shape shape;
	auto turn = Standing();
	turn.phase = 0;
	TickTurn(needs, shape, Fake(), turn);
	EXPECT_FLOAT_EQ(needs.energy, 1.0f);
	EXPECT_EQ(needs.turns, 1u);
	EXPECT_EQ(needs.age, 0u);
	EXPECT_FLOAT_EQ(shape.size, 1.0f);
}

TEST(CreaturePhysiology, TheFirstStageCountsTurnsLivedButDoesNotAge)
{
	auto needs = Start(Fake());
	Shape shape;
	auto first = Standing();
	first.phase = 0;
	// One tick of age is 100 turns. The first stage lives 199 turns and does not age.
	for (int i = 0; i < 199; ++i)
	{
		TickTurn(needs, shape, Fake(), first);
	}
	EXPECT_EQ(needs.turns, 199u);
	EXPECT_EQ(needs.age, 0u);
	// At the body stage, the age follows the turns that the creature lived, also in the first stage
	TickTurn(needs, shape, Fake(), Standing());
	EXPECT_EQ(needs.turns, 200u);
	EXPECT_EQ(needs.age, 1u);
}

TEST(CreaturePhysiology, YoungCreaturesGrowFastThenSlowly)
{
	const auto species = Fake();
	Needs needs;
	needs.energy = 1.0f;
	needs.exhaustion = 0.0f;
	// Twice as fast as one full growing up spread over its time, until 7/8 of it
	EXPECT_NEAR(Growth(needs, species, false), 2.0f / (120.0f * 600.0f), k_Tolerance);
	// With a plan to sleep at home or by a thing, three times as fast
	EXPECT_NEAR(Growth(needs, species, true), 3.0f * 2.0f / (120.0f * 600.0f), k_Tolerance);
	// Grown up, at the slowest
	needs.age = 2;
	EXPECT_FLOAT_EQ(Growth(needs, species, false), k_MinGrowth);
	// Without energy to spare, at the slowest too
	needs.age = 0;
	needs.exhaustion = 1.0f;
	EXPECT_FLOAT_EQ(Growth(needs, species, false), k_MinGrowth);
}

TEST(CreaturePhysiology, ItGrowsOnlyStandingStillAndUpToFullSize)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	TickTurn(needs, shape, species, Standing());
	EXPECT_GT(shape.size, 1.0f);
	const auto grown = shape.size;
	auto moving = Standing();
	moving.moving = true;
	TickTurn(needs, shape, species, moving);
	EXPECT_FLOAT_EQ(shape.size, grown);
	// Not grown up enough to grow
	auto young = Standing();
	young.phase = 2;
	TickTurn(needs, shape, species, young);
	EXPECT_FLOAT_EQ(shape.size, grown);
	shape.size = k_MaxGrownSize - 1e-6f;
	TickTurn(needs, shape, species, Standing());
	EXPECT_FLOAT_EQ(shape.size, k_MaxGrownSize);
}

// In Creature Isle, a creature that a script holds at a scale does not grow
TEST(CreaturePhysiology, ItDoesNotGrowWhileAScriptHoldsItAtAScale)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	auto held = Standing();
	held.sizeHeld = true;
	TickTurn(needs, shape, species, held);
	EXPECT_FLOAT_EQ(shape.size, 1.0f);
	TickTurn(needs, shape, species, Standing());
	EXPECT_GT(shape.size, 1.0f);
}

TEST(CreaturePhysiology, MadeBiggerThanFullSizeItIsBroughtBackTheFirstTurnItGrows)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 3.0f};
	// Not while it moves, nor while it is too young to grow
	auto moving = Standing();
	moving.moving = true;
	TickTurn(needs, shape, species, moving);
	EXPECT_FLOAT_EQ(shape.size, 3.0f);
	auto young = Standing();
	young.phase = 2;
	TickTurn(needs, shape, species, young);
	EXPECT_FLOAT_EQ(shape.size, 3.0f);
	// Standing still, it is its full size again
	TickTurn(needs, shape, species, Standing());
	EXPECT_FLOAT_EQ(shape.size, k_MaxGrownSize);
	// And stays there
	TickTurn(needs, shape, species, Standing());
	EXPECT_FLOAT_EQ(shape.size, k_MaxGrownSize);
}

TEST(CreaturePhysiology, ItIsShownNoSmallerOrBiggerThanACreatureCanBeDrawn)
{
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 0.0f}), 0.05f);
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 0.01f}), 0.05f);
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 1.5f}), 1.5f);
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 4.0f}), 4.0f);
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 6.0f}), 4.0f);
	// Once its turn set the size that it shows, that size stays until its next turn, whatever its own size becomes
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 6.0f, .shownSize = 0.22f}), 0.22f);
	EXPECT_FLOAT_EQ(ShownSize(Shape {.size = 0.5f, .shownSize = 1.5f}), 1.5f);
}

TEST(CreaturePhysiology, EnergyRunsDownSlowerForBigOrSleepingCreatures)
{
	const auto species = Fake();
	auto small = Start(species);
	// Of size 0, it is shown at the smallest size a creature is drawn at, 0.05
	Shape smallShape {.fatness = 0.5f, .strength = 0.5f, .size = 0.0f};
	TickTurn(small, smallShape, species, Standing());
	EXPECT_NEAR(small.energy, 1.0f - (0.01f / 1.025f), k_Tolerance);

	auto big = Start(species);
	Shape bigShape {.fatness = 0.5f, .strength = 0.5f, .size = 2.0f};
	TickTurn(big, bigShape, species, Standing());
	EXPECT_NEAR(big.energy, 1.0f - 0.005f, k_Tolerance);

	auto asleep = Start(species);
	Shape asleepShape {.fatness = 0.5f, .strength = 0.5f, .size = 0.0f};
	auto turn = Standing();
	turn.slowEnergyUse = true;
	TickTurn(asleep, asleepShape, species, turn);
	EXPECT_NEAR(asleep.energy, 1.0f - (0.01f / 4.025f), k_Tolerance);
}

TEST(CreaturePhysiology, InCreatureIsleABodyThatRestsUsesNoEnergy)
{
	EXPECT_FALSE(RestUsesNoEnergy(edition::Edition::Base));
	EXPECT_TRUE(RestUsesNoEnergy(edition::Edition::CreatureIsle));
	const auto species = Fake();
	auto resting = Start(species);
	resting.energy = 0.8f;
	Shape restingShape {.fatness = 0.5f, .strength = 0.5f, .size = 0.0f};
	auto turn = Standing();
	turn.slowEnergyUse = true;
	turn.restUsesNoEnergy = RestUsesNoEnergy(edition::Edition::CreatureIsle);
	TickTurn(resting, restingShape, species, turn);
	EXPECT_FLOAT_EQ(resting.energy, 0.8f);

	// Without the plan to rest, the rule does not change the energy that the body uses
	auto standing = Start(species);
	standing.energy = 0.8f;
	Shape standingShape {.fatness = 0.5f, .strength = 0.5f, .size = 0.0f};
	turn.slowEnergyUse = false;
	TickTurn(standing, standingShape, species, turn);
	EXPECT_LT(standing.energy, 0.8f);
}

TEST(CreaturePhysiology, HungryCreaturesBurnFat)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 0.0f};
	needs.energy = 0.6f;
	TickTurn(needs, shape, species, Standing());
	EXPECT_FLOAT_EQ(shape.fatness, 0.5f);
	needs.energy = 0.4f;
	TickTurn(needs, shape, species, Standing());
	EXPECT_NEAR(shape.fatness, 0.499f, k_Tolerance);
}

TEST(CreaturePhysiology, MovingTiresYoungAndHungryCreaturesFaster)
{
	const auto species = Fake();
	auto turn = Standing();
	turn.moving = true;
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 0.0f};

	auto young = Start(species);
	TickTurn(young, shape, species, turn);
	EXPECT_NEAR(young.exhaustion, 4.0f * 1e-3f, k_Tolerance);

	auto old = Start(species);
	old.age = 40;
	TickTurn(old, shape, species, turn);
	EXPECT_NEAR(old.exhaustion, 1e-3f, k_Tolerance);

	auto hungry = Start(species);
	hungry.age = 40;
	hungry.energy = 0.1f;
	TickTurn(hungry, shape, species, turn);
	EXPECT_NEAR(hungry.exhaustion, 1.3f * 1e-3f, k_Tolerance);

	auto still = Start(species);
	TickTurn(still, shape, species, Standing());
	EXPECT_FLOAT_EQ(still.exhaustion, 0.0f);
}

TEST(CreaturePhysiology, ThirstBuildsUpOnceGrownEnough)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape;
	TickTurn(needs, shape, species, Standing());
	EXPECT_NEAR(needs.dehydration, 1.0f / 1000.0f, k_Tolerance);
	Drink(needs);
	EXPECT_FLOAT_EQ(needs.dehydration, 0.0f);
}

TEST(CreaturePhysiology, WarmthFollowsTheSigmoidOfTheTemperature)
{
	const auto species = Fake();
	Shape shape;
	// 40 degrees too hot is a whole step of the table past its threshold
	auto hot = Start(species);
	TickTurn(hot, shape, species, Standing(55.0f));
	EXPECT_FLOAT_EQ(hot.warmth, SigmoidThreshold(0.6f, 1.0f));
	EXPECT_GT(hot.warmth, 0.99f);
	// 24 degrees too cold is right at the threshold, half a step
	auto cold = Start(species);
	TickTurn(cold, shape, species, Standing(-9.0f));
	EXPECT_NEAR(cold.warmth, -0.5f, 1e-3f);
	// At its comfort, it drifts ever so slightly colder
	auto comfortable = Start(species);
	TickTurn(comfortable, shape, species, Standing(15.0f));
	EXPECT_LE(comfortable.warmth, 0.0f);
	EXPECT_GT(comfortable.warmth, -1e-4f);
}

TEST(CreaturePhysiology, CarryingMakesItStronger)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	auto turn = Standing();
	turn.moving = true;
	turn.carriedWeight = 2.0f;
	TickTurn(needs, shape, species, turn);
	// Half its strength in five minutes of carrying its own weight or more
	EXPECT_NEAR(shape.strength, 0.5f + (0.5f / 3000.0f), k_Tolerance);
}

TEST(CreaturePhysiology, CarryingCountsTheTurnsOfAMinuteFirst)
{
	// For these minutes, the minutes times 60 times 10 rounds to a different float than the minutes times 600
	auto species = Fake();
	species.carryStrengthMinutes = std::bit_cast<float>(0x3E0F5C28u);
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.0f, .size = 1.0f};
	auto turn = Standing();
	turn.moving = true;
	turn.carriedWeight = 1.0f;
	TickTurn(needs, shape, species, turn);
	const float expected = (0.5f / (species.carryStrengthMinutes * 600.0f)) * species.strengthDecay;
	EXPECT_EQ(std::bit_cast<uint32_t>(shape.strength), std::bit_cast<uint32_t>(expected));
}

TEST(CreaturePhysiology, ActionsCostEnergyAndBuildStrength)
{
	auto needs = Start(Fake());
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	ApplyActionCost(needs, shape, {.strengthGain = 0.012f, .energyCost = 0.03f, .exhaustionCost = 0.16f}, 13);
	EXPECT_NEAR(shape.strength, 0.512f, k_Tolerance);
	EXPECT_NEAR(needs.energy, 1.0f - 0.015f, k_Tolerance);
	EXPECT_NEAR(needs.exhaustion, 0.08f, k_Tolerance);
}

TEST(CreaturePhysiology, TheEnergyOfAMealDoesNotChangeTheBody)
{
	const auto species = Fake();
	const Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	// The same energy as the meal gives, by the size and the species, with no meal eaten
	EXPECT_FLOAT_EQ(MealEnergy(shape, species, 250.0f), 0.3125f);
	EXPECT_FLOAT_EQ(MealEnergy({.size = 0.2f}, species, 100.0f), 0.5f);
	EXPECT_FLOAT_EQ(MealEnergy(shape, species, -10.0f), 0.0f);
	EXPECT_FLOAT_EQ(MealEnergy({.size = 0.0f}, species, 100.0f), 0.0f);
}

TEST(CreaturePhysiology, EatingFillsItUpFattensAndBuildsPoo)
{
	const auto species = Fake();
	auto needs = Start(species);
	needs.energy = 0.5f;
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	// A creature of size 0.8 or more counts as 0.8 for a meal: 250 food is 250 / 800 of a meal
	const auto gained = Eat(needs, shape, species, 250.0f);
	EXPECT_FLOAT_EQ(gained, 0.3125f);
	EXPECT_FLOAT_EQ(needs.energy, 0.8125f);
	EXPECT_FLOAT_EQ(shape.fatness, 0.5f);
	EXPECT_FLOAT_EQ(needs.poo, 0.15625f);
	EXPECT_EQ(needs.meals, 1u);

	// A big meal when full: energy up to its size, and the excess goes to fat
	needs.energy = 1.0f;
	shape.size = 1.5f;
	EXPECT_FLOAT_EQ(Eat(needs, shape, species, 1500.0f), 1.875f);
	EXPECT_FLOAT_EQ(needs.energy, 1.5f);
	EXPECT_NEAR(shape.fatness, 0.6875f, k_Tolerance);
	// Smaller creatures fill up on less
	needs.energy = 0.0f;
	shape.size = 0.2f;
	EXPECT_FLOAT_EQ(Eat(needs, shape, species, 100.0f), 0.5f);
	EXPECT_FLOAT_EQ(needs.energy, 0.5f);
	Poo(needs);
	EXPECT_FLOAT_EQ(needs.poo, 0.0f);
}

TEST(CreaturePhysiology, AMealOfNoFoodGivesNoEnergyButFattensACreatureThatIsMoreThanFull)
{
	const auto species = Fake();
	auto needs = Start(species);
	needs.energy = 1.25f;
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.5f};
	EXPECT_FLOAT_EQ(Eat(needs, shape, species, 0.0f), 0.0f);
	EXPECT_FLOAT_EQ(needs.energy, 1.25f);
	EXPECT_FLOAT_EQ(shape.fatness, 0.75f);
	EXPECT_FLOAT_EQ(needs.poo, 0.0f);
	EXPECT_EQ(needs.meals, 1u);
}

TEST(CreaturePhysiology, ThePooLumpIsThrownBackAlongTheGroundFromTheGroin)
{
	// Facing +x, shown at size 2, its groin 3 m up
	const auto lump = PooLumpOf(glm::vec3(10.0f, 3.0f, 20.0f), openblack::GameHeading(std::numbers::pi_v<float> / 2.0f), 2.0f);
	EXPECT_EQ(lump.position, glm::vec3(10.0f, 3.0f, 20.0f));
	EXPECT_FLOAT_EQ(lump.velocity.x, -5.0f);
	EXPECT_FLOAT_EQ(lump.velocity.y, 0.0f);
	EXPECT_NEAR(lump.velocity.z, 0.0f, 1e-5f);
	EXPECT_FLOAT_EQ(lump.scale, 3.0f);
	// Facing -z (heading 0): thrown towards +z at the same speed, whatever its size
	const auto small = PooLumpOf(glm::vec3(0.0f), openblack::GameHeading(0.0f), 0.5f).velocity;
	EXPECT_NEAR(small.x, 0.0f, 1e-5f);
	EXPECT_FLOAT_EQ(small.z, 5.0f);
}

TEST(CreaturePhysiology, ShrunkInItsPenItUsesUpEnergyAsTheSizeItIsShownAt)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 2.0f, .shownSize = 0.22f};
	EXPECT_FLOAT_EQ(ShownSize(shape), 0.22f);
	TickTurn(needs, shape, species, Standing());
	EXPECT_NEAR(needs.energy, 1.0f - (0.01f / 1.11f), k_Tolerance);
	// Its own size is untouched
	EXPECT_FLOAT_EQ(shape.size, 2.0f);
}

TEST(CreaturePhysiology, ShrunkInItsPenAMealGoesByItsOwnSizeButFillsItOnlyToItsShownSize)
{
	const auto species = Fake();
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.5f, .shownSize = 0.22f};
	// The meal is 1500 / 800 for its own size, and fills it only up to 1, not to its own size
	EXPECT_FLOAT_EQ(Eat(needs, shape, species, 1500.0f), 1.875f);
	EXPECT_FLOAT_EQ(needs.energy, 1.0f);
	EXPECT_NEAR(shape.fatness, 0.6875f, k_Tolerance);
}

TEST(CreaturePhysiology, ShrunkInItsPenActionsStillCostByItsOwnSize)
{
	auto needs = Start(Fake());
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f, .shownSize = 0.22f};
	ApplyActionCost(needs, shape, {.strengthGain = 0.0f, .energyCost = 0.03f, .exhaustionCost = 0.16f}, 13);
	EXPECT_NEAR(needs.energy, 1.0f - 0.015f, k_Tolerance);
	EXPECT_NEAR(needs.exhaustion, 0.08f, k_Tolerance);
}

TEST(CreaturePhysiology, SleepHealsAndRestsThenWakes)
{
	const auto species = Fake();
	auto needs = Start(species);
	needs.exhaustion = 0.5f;
	needs.life = 0.5f;
	EXPECT_FALSE(SleepTurn(needs, species, 1.0f, 1, false, k_DayLength));
	EXPECT_NEAR(needs.exhaustion, 0.48f, k_Tolerance);
	EXPECT_NEAR(needs.life, 0.51f, k_Tolerance);
	// Rested, it still sleeps out its first turns
	needs.exhaustion = 0.0f;
	EXPECT_FALSE(SleepTurn(needs, species, 1.0f, k_MinSleepTurns, false, k_DayLength));
	EXPECT_TRUE(SleepTurn(needs, species, 1.0f, k_MinSleepTurns + 1, false, k_DayLength));
	// Nearly rested, it wakes even at night once it has slept long enough: size 1 x sleep length 0.5 x 1700 s x 5
	needs.exhaustion = 0.09f;
	EXPECT_FALSE(SleepTurn(needs, species, 1.0f, 4249, true, k_DayLength));
	needs.exhaustion = 0.09f;
	EXPECT_TRUE(SleepTurn(needs, species, 1.0f, 4250, true, k_DayLength));
	// Still tired, it sleeps on
	needs.exhaustion = 0.5f;
	EXPECT_FALSE(SleepTurn(needs, species, 1.0f, 10000, false, k_DayLength));
}

TEST(CreaturePhysiology, NearlyRestedItSleepsLongerForABiggerBodyAndALongerDay)
{
	auto species = Fake();
	species.sleepLength = 0.1f;
	auto needs = Start(species);
	// A size 1 creature with a sleep length of 0.1 in a day of 1700 s sleeps 850 turns
	needs.exhaustion = 0.09f;
	EXPECT_FALSE(SleepTurn(needs, species, 1.0f, 849, true, k_DayLength));
	needs.exhaustion = 0.09f;
	EXPECT_TRUE(SleepTurn(needs, species, 1.0f, 850, true, k_DayLength));
	// Twice as big, or with a day twice as long, it sleeps twice as long
	needs.exhaustion = 0.09f;
	EXPECT_FALSE(SleepTurn(needs, species, 2.0f, 850, true, k_DayLength));
	needs.exhaustion = 0.09f;
	EXPECT_FALSE(SleepTurn(needs, species, 1.0f, 850, true, 2.0f * k_DayLength));
	needs.exhaustion = 0.09f;
	EXPECT_TRUE(SleepTurn(needs, species, 2.0f, 1700, true, k_DayLength));
	// Fully rested in the day, it wakes after its first turns, however short its sleep
	needs.exhaustion = 0.0f;
	EXPECT_TRUE(SleepTurn(needs, species, 2.0f, k_MinSleepTurns + 1, false, k_DayLength));
}

TEST(CreaturePhysiology, WalkingLowOnEnergyAddsTheExtraTirednessToTheSum)
{
	// The game adds the rate to the exhaustion, then three tenths of the rate to that sum. Adding the two parts of the
	// rate first gives a different last bit for this exhaustion.
	auto species = Fake();
	species.exhaustionRate = 4e-5f;
	auto needs = Start(species);
	needs.energy = 0.1f;
	needs.exhaustion = std::bit_cast<float>(0x3e0996c8u);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	auto walking = Standing();
	walking.moving = true;
	walking.phase = 2;
	TickTurn(needs, shape, species, walking);
	EXPECT_EQ(std::bit_cast<uint32_t>(needs.exhaustion), 0x3e09cd4eu);
}

TEST(CreaturePhysiology, TheTurnsToDehydrateAreCutToAWholeNumber)
{
	// 10 turns a second x 1000.05 s is 10000.5 turns, which the game cuts to 10000
	auto species = Fake();
	species.secondsToDehydrate = 1000.05f;
	auto needs = Start(species);
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};
	TickTurn(needs, shape, species, Standing());
	EXPECT_EQ(std::bit_cast<uint32_t>(needs.dehydration), std::bit_cast<uint32_t>(1.0f / 10000.0f));
}

TEST(CreaturePhysiology, OnlyAPlayersOwnCreatureFaintsFromItsNeeds)
{
	EXPECT_TRUE(CanFaintFromNeeds(true, false, false));
	// Nobody's creature, one the computer plays, and one a script controls never faint from their needs
	EXPECT_FALSE(CanFaintFromNeeds(false, false, false));
	EXPECT_FALSE(CanFaintFromNeeds(true, true, false));
	EXPECT_FALSE(CanFaintFromNeeds(true, false, true));
}

TEST(CreaturePhysiology, FaintingOnlyForGrownUpOwnedCreatures)
{
	Needs needs;
	needs.exhaustion = 1.0f;
	EXPECT_EQ(ShouldFaint(needs, 13, true), Faint::Exhausted);
	EXPECT_FALSE(ShouldFaint(needs, 13, false).has_value());
	EXPECT_FALSE(ShouldFaint(needs, 4, true).has_value());
	needs.energy = 0.0f;
	EXPECT_EQ(ShouldFaint(needs, 13, true), Faint::Starving);
	needs.life = 0.0f;
	EXPECT_EQ(ShouldFaint(needs, 13, true), Faint::OutOfLife);
	WakeFromFaint(needs);
	EXPECT_FLOAT_EQ(needs.exhaustion, 0.9f);
	EXPECT_FLOAT_EQ(needs.energy, 0.1f);
}

TEST(CreaturePhysiology, TheBodyDrivesItsDesireSources)
{
	namespace sources = creature_desires::sources;
	Needs needs;
	needs.energy = 0.3f;
	needs.poo = 0.4f;
	needs.exhaustion = 0.5f;
	needs.dehydration = 0.6f;
	needs.life = 0.25f;
	needs.warmth = -0.5f;
	needs.itchiness = 0.2f;
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_HungerFromLowEnergy, needs, false), 0.7f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_PooFromAmountOfPoo, needs, false), 0.4f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_TirednessFromExhaustion, needs, false), 0.5f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_TirednessFromNight, needs, true), 1.0f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_FearFromDark, needs, false), 0.0f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_WaterFromDehydration, needs, false), 0.6f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_RestoreHealthFromLife, needs, false), 0.75f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_GetWarmer, needs, false), 0.5f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_GetColder, needs, false), 0.0f);
	EXPECT_FLOAT_EQ(*SourceValue(sources::k_Scratch, needs, false), 0.2f);
	EXPECT_FALSE(SourceValue(sources::k_Sadness, needs, false).has_value());
}

TEST(CreaturePhysiology, LeftAloneItsBodyDrivesItsHungerThirstAndPoo)
{
	namespace sources = creature_desires::sources;
	using creature_desires::Desire;
	const auto species = Fake();
	auto needs = Start(species);
	needs.poo = 0.6f;
	Shape shape {.fatness = 0.5f, .strength = 0.5f, .size = 1.0f};

	// Each need's desire grows from its source once the source is well past its threshold
	std::array<creature_desires::DesireSetup, creature_desires::k_DesireCount> setup {};
	const auto need = [&setup](Desire desire, uint32_t source) {
		setup.at(static_cast<size_t>(desire)) = {.max = 2.0f,
		                                         .decayMin = 0.9f,
		                                         .decayMax = 0.9f,
		                                         .increaseSeconds = 2.0f,
		                                         .sources = {{.type = source, .threshold = 0.5f}}};
	};
	need(Desire::Hunger, sources::k_HungerFromLowEnergy);
	need(Desire::Water, sources::k_WaterFromDehydration);
	need(Desire::Poo, sources::k_PooFromAmountOfPoo);
	auto desires = creature_desires::Create(setup, [](float) { return 0.0f; });
	for (const auto desire : {Desire::Hunger, Desire::Water, Desire::Poo})
	{
		desires[desire].activated = true;
	}
	const auto read = [&needs](uint32_t type, const creature_desires::Desires&) { return SourceValue(type, needs, false); };

	// Nothing holds the body: a second of turns at a time, it runs down by itself and its desires follow
	constexpr float k_ActOnNeed = 0.3f;
	std::optional<float> hungryAtEnergy;
	std::optional<float> thirstyAtDehydration;
	bool wantsToPoo = false;
	for (int turn = 0; turn < 1000; ++turn)
	{
		TickTurn(needs, shape, species, Standing());
		creature_desires::UpdateSources(desires, read);
		creature_desires::UpdateDesires(desires, 10.0f);
		if (!hungryAtEnergy.has_value() && desires[Desire::Hunger].value >= k_ActOnNeed)
		{
			hungryAtEnergy = needs.energy;
		}
		if (!thirstyAtDehydration.has_value() && desires[Desire::Water].value >= k_ActOnNeed)
		{
			thirstyAtDehydration = needs.dehydration;
		}
		wantsToPoo = wantsToPoo || desires[Desire::Poo].value >= k_ActOnNeed;
	}
	// Hungry enough to eat while it still has some energy, but not while it is full; the same for thirst
	ASSERT_TRUE(hungryAtEnergy.has_value());
	EXPECT_GT(*hungryAtEnergy, 0.0f);
	EXPECT_LT(*hungryAtEnergy, 0.9f);
	ASSERT_TRUE(thirstyAtDehydration.has_value());
	EXPECT_GT(*thirstyAtDehydration, 0.1f);
	EXPECT_LT(*thirstyAtDehydration, 1.0f);
	// The poo inside it, which only meals add to, drives its desire to go
	EXPECT_TRUE(wantsToPoo);
	EXPECT_FLOAT_EQ(needs.poo, 0.6f);
}

TEST(CreaturePhysiology, AScriptScalesACreatureHalfwayToItsShareOfThePlayersCreatureEachTurn)
{
	// A guide at 1.2 times a creature of size 1 grows from 1 to 1.1, then 1.15
	EXPECT_FLOAT_EQ(AutoScaledSize(1.0f, 1.0f, 1.2f), 1.1f);
	EXPECT_FLOAT_EQ(AutoScaledSize(1.1f, 1.0f, 1.2f), 1.15f);
	// It shrinks as readily, and never goes above 2
	EXPECT_FLOAT_EQ(AutoScaledSize(2.0f, 1.0f, 1.0f), 1.5f);
	EXPECT_FLOAT_EQ(AutoScaledSize(1.9f, 2.0f, 1.5f), 2.0f);
}

TEST(CreaturePhysiology, AScriptScalesACreatureOnlyInAGameAloneAndNotWhileAHandHoldsIt)
{
	constexpr AutoScaleFacts k_On {.on = true, .playersCreature = true, .held = false, .networkGame = false};
	static_assert(AutoScales(k_On));
	static_assert(!AutoScales({.on = false, .playersCreature = true, .held = false, .networkGame = false}));
	static_assert(!AutoScales({.on = true, .playersCreature = false, .held = false, .networkGame = false}));
	static_assert(!AutoScales({.on = true, .playersCreature = true, .held = true, .networkGame = false}));
	// A network game has no player of its own to scale to
	static_assert(!AutoScales({.on = true, .playersCreature = true, .held = false, .networkGame = true}));
}

TEST(CreatureBalance, BalanceRowOverridesTheCreatureRow)
{
	auto creature = std::make_unique<GCreatureInfo>();
	std::memset(creature.get(), 0, sizeof(GCreatureInfo));
	creature->growUpMinutes = 240.0f;
	creature->startEnergy = 0.75f;
	creature->comfortTemperature = 0.5f;
	DifferentCreatureInfo balance {};
	balance.startScale = 0.22f;
	balance.growUpMinutes = 1044.0f;
	balance.energyDrain = 1.164e-4f;
	balance.strength = 0.31f;
	balance.walkSpeed = 0.7f;
	balance.headTurnRate = 28.0f;
	balance.defenceMultiplierHit = 0.11f;
	balance.secondsPerAgeTick = 3600;
	balance.pooPerEnergy = 0.6f;
	balance.miracleSightingsMultiplier = 1.03f;
	balance.alignmentChangeScale = 0.2f;
	ApplyCreatureBalance(*creature, balance);
	EXPECT_FLOAT_EQ(creature->startScale, 0.22f);
	EXPECT_FLOAT_EQ(creature->growUpMinutes, 1044.0f);
	EXPECT_FLOAT_EQ(creature->energyDrain, 1.164e-4f);
	EXPECT_FLOAT_EQ(creature->strength, 0.31f);
	EXPECT_FLOAT_EQ(creature->walkSpeed, 0.7f);
	EXPECT_FLOAT_EQ(creature->defenceMultiplierHit, 0.11f);
	EXPECT_EQ(creature->secondsPerAgeTick, 3600u);
	EXPECT_FLOAT_EQ(creature->pooPerEnergy, 0.6f);
	EXPECT_FLOAT_EQ(creature->miracleSightingsMultiplier, 1.03f);
	EXPECT_FLOAT_EQ(creature->headTurnRate, 28.0f);
	EXPECT_FLOAT_EQ(creature->alignmentChangeScale, 0.2f);
	// What the balance row doesn't hold stays as it was
	EXPECT_FLOAT_EQ(creature->startEnergy, 0.75f);
	EXPECT_FLOAT_EQ(creature->comfortTemperature, 0.5f);
}

TEST(CreatureBalance, TheBalanceRowSetsHowManyTimesASpeciesMustSeeAMiracle)
{
	auto info = std::make_unique<InfoConstants>();
	// The second species has a value in its creature row, and its balance row has another value
	info->creature.at(1).miracleSightingsMultiplier = 1.7f;
	info->differentCreature.at(1).miracleSightingsMultiplier = 2.2f;
	ApplyCreatureBalance(*info);
	const auto pastTheLastRow = info->creature.size();
	Locator::infoConstants::emplace(*info);
	const auto multiplier = creature_mind_tables::MiracleMultiplier(1);
	const auto noRow = creature_mind_tables::MiracleMultiplier(pastTheLastRow);
	Locator::infoConstants::reset();
	EXPECT_FLOAT_EQ(multiplier, 2.2f);
	EXPECT_FLOAT_EQ(noRow, 1.0f);
}

TEST(CreaturePhysiology, ThePlanNotTheBodySetsThePaceOfEnergyAndGrowth)
{
	// Sleep at home: slow energy use and fast growth, for the walk home too
	const auto home = PaceOfPlan("SleepAtHome");
	EXPECT_TRUE(home.slowEnergyUse);
	EXPECT_TRUE(home.fastGrowth);
	// Rest to get better: slow energy use only
	const auto rest = PaceOfPlan("RestToGetBetter");
	EXPECT_TRUE(rest.slowEnergyUse);
	EXPECT_FALSE(rest.fastGrowth);
	// Sleep by a thing: fast growth only
	const auto byObject = PaceOfPlan("SleepByObject");
	EXPECT_FALSE(byObject.slowEnergyUse);
	EXPECT_TRUE(byObject.fastGrowth);
	// A sleep on the spot, the walk home to recover and no plan change nothing
	for (const auto action : {std::optional<std::string_view>("SleepOnTheSpot"),
	                          std::optional<std::string_view>("GoHomeToRecover"), std::optional<std::string_view>()})
	{
		const auto pace = PaceOfPlan(action);
		EXPECT_FALSE(pace.slowEnergyUse);
		EXPECT_FALSE(pace.fastGrowth);
	}
}

TEST(CreaturePhysiology, AFastGrowthTripleIsAppliedAfterTheSlowestGrowth)
{
	const auto species = Fake();
	Needs needs;
	needs.age = 2;
	EXPECT_FLOAT_EQ(Growth(needs, species, true), k_SleepGrowthFactor * k_MinGrowth);
}

TEST(CreaturePhysiology, GrowthUsesTheGamesOrderOfOperations)
{
	// The constants are the game's floats
	static_assert(std::bit_cast<uint32_t>(k_GrownAgePerMinute) == 0x3C888889U);
	static_assert(std::bit_cast<uint32_t>(k_MinGrowth) == 0x3490F484U);
	// The game multiplies by the share of one turn and finds the grown up age with a multiplication. A division in
	// each place gives a different last bit for these values.
	auto species = Fake();
	species.growUpMinutes = 1200.0f;
	Needs needs;
	needs.energy = 1.0f;
	needs.exhaustion = 0.0f;
	needs.age = 16;
	EXPECT_EQ(std::bit_cast<uint32_t>(Growth(needs, species, false)), 0x3615217FU);
	needs.age = 17;
	EXPECT_EQ(std::bit_cast<uint32_t>(Growth(needs, species, false)), 0x35DFB245U);
	needs.age = 16;
	needs.energy = 0.3f;
	EXPECT_EQ(std::bit_cast<uint32_t>(Growth(needs, species, false)), 0x3532F500U);
}

TEST(CreaturePhysiology, ANewBodyAddsTheDrawThenTakesTheSpreadOff)
{
	// The strength and the fatness each draw up to 0.2: (r + v) - 0.1, with no limit to 0 to 1
	std::vector<float> mosts;
	const auto upTo = [&mosts](float most) {
		mosts.push_back(most);
		return 0.05f;
	};
	const float expected = (0.05f + 0.02f) - 0.1f;
	EXPECT_EQ(creature_physiology::SpreadStart(0.02f, upTo), expected);
	EXPECT_LT(expected, 0.0f);
	ASSERT_EQ(mosts.size(), 1u);
	EXPECT_FLOAT_EQ(mosts.front(), 0.2f);
}

TEST(CreaturePhysiology, TheFileKeepsWhatTheMindFileKeepsOfTheBody)
{
	// The file keeps the age, the turns, the energy, the exhaustion, the itchiness, the poo and the dehydration. The
	// warmth, the life and the meals stay with the body.
	const Needs lived {.age = 5,
	                   .turns = 900,
	                   .warmth = -0.5f,
	                   .energy = 0.4f,
	                   .itchiness = 0.3f,
	                   .poo = 0.7f,
	                   .exhaustion = 0.2f,
	                   .dehydration = 0.9f,
	                   .life = 0.6f,
	                   .meals = 3};
	const auto kept = Keep(lived);
	Needs other {.warmth = 0.25f, .life = 1.0f, .meals = 1};
	TakeUp(other, kept);
	EXPECT_EQ(other.age, 5u);
	EXPECT_EQ(other.turns, 900u);
	EXPECT_EQ(other.energy, 0.4f);
	EXPECT_EQ(other.itchiness, 0.3f);
	EXPECT_EQ(other.poo, 0.7f);
	EXPECT_EQ(other.exhaustion, 0.2f);
	EXPECT_EQ(other.dehydration, 0.9f);
	EXPECT_EQ(other.warmth, 0.25f);
	EXPECT_EQ(other.life, 1.0f);
	EXPECT_EQ(other.meals, 1u);
}

TEST(CreaturePhysiology, InCreatureIsleACutSceneOfAScriptStopsTheBody)
{
	EXPECT_FALSE(HoldsStopBody(edition::Edition::Base));
	EXPECT_TRUE(HoldsStopBody(edition::Edition::CreatureIsle));
	EXPECT_TRUE(BodyTurns(false, {.scriptWideScreen = true}));
	EXPECT_TRUE(BodyTurns(true, {}));
	EXPECT_FALSE(BodyTurns(true, {.scriptWideScreen = true}));
}

TEST(CreaturePhysiology, InCreatureIsleAScriptThatControlsTheCreatureStopsTheBody)
{
	EXPECT_FALSE(BodyTurns(true, {.scriptControlled = true}));
	EXPECT_TRUE(BodyTurns(false, {.scriptControlled = true}));
}

TEST(CreaturePhysiology, InCreatureIsleTheWalkBackStopsTheBody)
{
	EXPECT_FALSE(BodyTurns(true, {.walksBack = true}));
	EXPECT_TRUE(BodyTurns(false, {.scriptWideScreen = true, .scriptControlled = true, .walksBack = true}));
}
