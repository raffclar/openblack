/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <bit>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Fire/FireGraphic.h"
#include "Fire/FireModel.h"
#include "Fire/ViaPoint.h"
#include "Magic/MiracleDeeds.h"
#include "Magic/WaterRules.h"

using namespace openblack;
using namespace openblack::fire;

namespace
{
constexpr float k_Epsilon = 1e-4f;

/// A villager's table row: combustion 120, heat capacity 82.5, burn defence 0.5
Material Villager()
{
	return {.combustion = 120.0f,
	        .capacity = 82.5f,
	        .defence = 0.5f,
	        .burningPriority = 1.0f,
	        .radius = 0.5f,
	        .height = 1.8f,
	        .fireRadius = 0.5f};
}

/// A hut: combustion 150, heat capacity 2000, burn defence 0.01
Material Hut()
{
	return {.combustion = 150.0f,
	        .capacity = 2000.0f,
	        .defence = 0.01f,
	        .burningPriority = 0.5f,
	        .radius = 4.0f,
	        .height = 5.0f,
	        .fireRadius = 4.0f};
}

/// A tree: combustion 110, heat capacity 1000, burn defence 0.01
Material Tree()
{
	return {.combustion = 110.0f,
	        .capacity = 1000.0f,
	        .defence = 0.01f,
	        .burningPriority = 0.5f,
	        .radius = 2.0f,
	        .height = 8.0f,
	        .fireRadius = 2.0f};
}

/// A rock: combustion 500, heat capacity 4000, no burn defence
Material Rock()
{
	return {.combustion = 500.0f,
	        .capacity = 4000.0f,
	        .defence = 0.0f,
	        .burningPriority = 0.0f,
	        .radius = 1.5f,
	        .height = 2.0f,
	        .fireRadius = 1.5f};
}
} // namespace

TEST(FireModel, NothingCatchesBelowFortyDegreesAndHoldsAtLeastOneUnitOfHeat)
{
	Material cold {.combustion = 10.0f, .capacity = 0.0f};
	EXPECT_FLOAT_EQ(CombustionTemperature(cold), 40.0f);
	EXPECT_FLOAT_EQ(MaxTemperature(cold), 80.0f);
	// A creature's table gives a capacity that is next to nothing as a float
	cold.capacity = 2.1e-43f;
	EXPECT_FLOAT_EQ(Capacity(cold), 1.0f);
}

TEST(FireModel, BurningAtTwiceItsCombustionHurtsByItsDefence)
{
	// A villager loses a twentieth of its life a turn, a hut a thousandth
	EXPECT_NEAR(BurnDamage(240.0f, Villager()), 0.05f, k_Epsilon);
	EXPECT_NEAR(BurnDamage(300.0f, Hut()), 0.001f, k_Epsilon);
	EXPECT_FLOAT_EQ(BurnDamage(120.0f, Villager()), 0.0f);
}

TEST(FireModel, FlowersBurnWithNoHurtAndAnAnimalLosesAFiftiethOfItsLifeATurn)
{
	// The flowers' rows: combustion 100, heat capacity 50, burn defence 0. They catch and burn but lose no life.
	const Material flowers {.combustion = 100.0f, .capacity = 50.0f, .defence = 0.0f};
	EXPECT_FLOAT_EQ(CombustionTemperature(flowers), 100.0f);
	EXPECT_FLOAT_EQ(BurnDamage(200.0f, flowers), 0.0f);
	// The ground animals' rows: combustion 140, burn defence 0.2. At full heat an animal burns to death in 50 turns.
	const Material sheep {.combustion = 140.0f, .capacity = 20.0f, .defence = 0.2f};
	EXPECT_NEAR(BurnDamage(280.0f, sheep), 0.02f, k_Epsilon);
}

TEST(FireModel, TheFireIsFiercestAtTwiceItsCombustionAndWeakAsItsObjectBurnsAway)
{
	const auto hut = Hut();
	EXPECT_FLOAT_EQ(FireFraction(120.0f, hut, 1.0f), 0.0f);
	EXPECT_FLOAT_EQ(FireFraction(300.0f, hut, 1.0f), 1.0f);
	EXPECT_NEAR(FireFraction(210.0f, hut, 1.0f), (210.0f - 120.0f) / 180.0f, k_Epsilon);
	// No more than twice the life left
	EXPECT_NEAR(FireFraction(300.0f, hut, 0.1f), 0.2f, k_Epsilon);
	EXPECT_FLOAT_EQ(FireRadius(hut, 1.0f), 5.0f);
	EXPECT_FLOAT_EQ(MaxFireRadius(hut), 5.0f);
	EXPECT_FLOAT_EQ(SafeFireRadius(2.0f, 5.0f), 3.0f);
	EXPECT_NEAR(FlameHeight(300.0f, hut), 5.0f * 1.25f, k_Epsilon);
	EXPECT_FLOAT_EQ(FlameHeight(k_AmbientTemperature, hut), 0.0f);
}

TEST(FireModel, ABurnPullsTheTemperatureTowardsTheAirsPlusTheBurn)
{
	// Water's -4000 cools something light at once, a hut by about 21 degrees a drop
	const Material light {.combustion = 100.0f, .capacity = 10.0f};
	EXPECT_NEAR(ApplyBurn(300.0f, light, -4000.0f), k_AmbientTemperature - 4000.0f, 0.01f);
	EXPECT_NEAR(ApplyBurn(300.0f, Hut(), -4000.0f), 300.0f + 10.0f * (k_AmbientTemperature - 4300.0f) / 2000.0f, 0.01f);
	// A villager's beat cools a burning hut by about 1.4 degrees
	EXPECT_NEAR(300.0f - ApplyBurn(300.0f, Hut(), -8.0f), 1.4165f, 0.001f);
	// Each turn of a blast's 200 heats a villager by ten times the gap over its capacity
	EXPECT_NEAR(ApplyBurn(k_AmbientTemperature, Villager(), 200.0f), k_AmbientTemperature + 2000.0f / 82.5f, 0.01f);
	EXPECT_FLOAT_EQ(SetOnFireTemperature(Hut(), 0.5f), 300.0f * 0.5f + 150.0f);
}

TEST(FireModel, AFireHeatsItsNeighbourByTheDifferenceUpToHalfItsHeat)
{
	const auto tree = Tree();
	const auto hut = Hut();
	// Ten for each degree of difference, which changes the hut by no more than the difference
	const auto transfer = HeatTransfer(220.0f, tree, k_AmbientTemperature, hut);
	EXPECT_NEAR(transfer.targetTemperature, k_AmbientTemperature + 10.0f * (220.0f - k_AmbientTemperature) / 2000.0f, 0.01f);
	EXPECT_FLOAT_EQ(transfer.sourceTemperature, 220.0f);
	// Something hot but not burning, as a fireball below its combustion, loses what it gives
	const Material ball {.combustion = 2000.0f, .capacity = 75.0f};
	const auto cooling = HeatTransfer(1500.0f, ball, k_AmbientTemperature, Villager());
	const float heat = 10.0f * (1500.0f - k_AmbientTemperature);
	EXPECT_NEAR(cooling.sourceTemperature, 1500.0f - heat / 75.0f, 0.01f);
	EXPECT_NEAR(cooling.targetTemperature, k_AmbientTemperature + heat / 82.5f, 0.01f);
	// Nothing passes to something hotter
	EXPECT_FLOAT_EQ(HeatTransfer(100.0f, tree, 200.0f, hut).targetTemperature, 200.0f);
}

TEST(FireModel, ABurningThingHeatsItselfSlowlyAndHurts)
{
	const auto hut = Hut();
	State state {.temperature = 150.0f, .previous = 140.0f};
	const auto outcome = Step(state, hut, {.life = 1.0f});
	EXPECT_FALSE(outcome.gone);
	EXPECT_NE(state.flags & k_JustIgnited, 0);
	EXPECT_NEAR(state.temperature, 150.0f + 0.1f * 150.0f / 300.0f, k_Epsilon);
	EXPECT_NEAR(outcome.damage, BurnDamage(state.temperature, hut), k_Epsilon);
	// It heats itself no hotter than twice its combustion
	state = {.temperature = 300.0f, .previous = 300.0f};
	(void)Step(state, hut, {.life = 1.0f});
	EXPECT_FLOAT_EQ(state.temperature, 300.0f);
	EXPECT_EQ(state.flags & k_VeryHot, 0);
}

TEST(FireModel, SomethingNotBurningCoolsBySurfaceOverCapacityFasterInTheWetAndRain)
{
	const auto tree = Tree();
	const float t = 100.0f;
	const float dry = t - (t + 10.0f - k_AmbientTemperature) * (4.0f * 8.0f * 2.0f) * 0.1f / 1000.0f;
	State state {.temperature = t, .previous = t};
	(void)Step(state, tree, {.life = 1.0f});
	EXPECT_NEAR(state.temperature, dry, k_Epsilon);
	state = {.temperature = t, .previous = t};
	(void)Step(state, tree, {.inWater = true, .life = 1.0f});
	EXPECT_NEAR(state.temperature, t - (t - dry) * 50.0f, k_Epsilon);
	state = {.temperature = t, .previous = t};
	const auto outcome = Step(state, tree, {.rain = 127.0f, .life = 1.0f});
	EXPECT_TRUE(outcome.rainedOn);
	EXPECT_NEAR(state.temperature, t - (t - dry) * 2.27f, k_Epsilon);
	// Heated this turn, it doesn't cool
	state = {.temperature = t, .previous = t - 1.0f};
	(void)Step(state, tree, {.life = 1.0f});
	EXPECT_FLOAT_EQ(state.temperature, t);
	// A burning thing cooled below its combustion has just gone out
	state = {.temperature = 111.0f, .previous = 111.0f};
	(void)Step(state, tree, {.inWater = true, .life = 1.0f});
	EXPECT_NE(state.flags & k_JustExtinguished, 0);
}

TEST(FireModel, InWaterABigLightThingCoolsFarBelowTheAirAndStartsAtTheAirNextTurn)
{
	// A creature: its table capacity counts as 1, its height is 15 for each unit of size, its radius is its body's reach
	const Material creature {.combustion = 140.0f, .capacity = 0.0f, .defence = 0.2f, .radius = 5.0f, .height = 15.0f};
	const float area = 4.0f * 15.0f * 5.0f;
	State state {.temperature = 300.0f, .previous = 300.0f, .charring = 0.5f};
	(void)Step(state, creature, {.inWater = true, .life = 0.5f});
	// Nothing holds the cooling at the air, so one turn in the water takes it far below
	const float first = 300.0f - (300.0f + 10.0f - k_AmbientTemperature) * area * 0.1f * 50.0f;
	EXPECT_FLOAT_EQ(state.temperature, first);
	EXPECT_LT(state.temperature, -100000.0f);
	EXPECT_NE(state.flags & k_JustExtinguished, 0);
	// Still charred, the record stays. The next turn puts it back at the air, which is warmer than the turn before, so it
	// does not cool.
	state.previous = state.temperature;
	EXPECT_FALSE(Step(state, creature, {.inWater = true, .life = 0.5f}).gone);
	EXPECT_FLOAT_EQ(state.temperature, k_AmbientTemperature);
	// The turn after, it cools from the air to far below it again
	state.previous = state.temperature;
	EXPECT_FALSE(Step(state, creature, {.inWater = true, .life = 0.5f}).gone);
	EXPECT_FLOAT_EQ(state.temperature, k_AmbientTemperature - 10.0f * area * 0.1f * 50.0f);
	// Clean, the record goes
	state.charring = 0.0f;
	EXPECT_TRUE(Step(state, creature, {.inWater = true, .life = 0.5f}).gone);
}

TEST(FireModel, MostThingsFireReachesByTheirRadiusADeadTreesByItsHeightAndAWorshipSitesByFourteen)
{
	// A hut and a field: their radius across the ground, whatever their height
	EXPECT_FLOAT_EQ(DefaultFireRadius(FireReach::Radius, 6.5f, 12.0f), 6.5f);
	EXPECT_FLOAT_EQ(DefaultFireRadius(FireReach::Radius, 5.0f, 0.4f), 5.0f);
	// A dead or felled tree: 0.35 of its height, whatever its radius
	EXPECT_EQ(DefaultFireRadius(FireReach::ShareOfHeight, 3.0f, 20.0f), 20.0f * 0.35f);
	EXPECT_EQ(k_DeadTreeFireShare, std::bit_cast<float>(0x3EB33333u));
	// A worship site: always 14
	EXPECT_EQ(DefaultFireRadius(FireReach::WorshipSite, 40.0f, 30.0f), 14.0f);
	EXPECT_EQ(DefaultFireRadius(FireReach::WorshipSite, 0.0f, 0.0f), 14.0f);
}

// A villager beats a fire from beyond the radius of the object across the ground, but looks for the nearest safe fire by
// the default reach of the fire. For a dead tree, the two radii are not the same.
TEST(FireModel, AVillagerStandsBackByTheWiderOfTheObjectRadiusAndTheSafeRadius)
{
	// The wider of the two, and the safe radius when they are equal
	EXPECT_EQ(StandBackRadius(6.5f, 3.0f), 6.5f);
	EXPECT_EQ(StandBackRadius(2.0f, 3.0f), 3.0f);
	EXPECT_EQ(StandBackRadius(3.0f, 3.0f), 3.0f);
	// A dead tree with a radius of 3 and a height of 20 when its fire is small
	constexpr float k_TreeRadius = 3.0f;
	const float defaultRadius = DefaultFireRadius(FireReach::ShareOfHeight, k_TreeRadius, 20.0f);
	EXPECT_EQ(StandBackRadius(k_TreeRadius, 1.5f), k_TreeRadius);
	EXPECT_EQ(StandBackRadius(defaultRadius, 1.5f), 20.0f * 0.35f);
	// A worship site: its radius beats, 14 finds the nearest safe fire
	const float siteRadius = DefaultFireRadius(FireReach::WorshipSite, 40.0f, 30.0f);
	EXPECT_EQ(StandBackRadius(40.0f, 1.5f), 40.0f);
	EXPECT_EQ(StandBackRadius(siteRadius, 1.5f), 14.0f);
}

TEST(FireModel, ItCharsAsItsLifeRunsLowAndGoesOnceColdAndClean)
{
	const auto hut = Hut();
	State state {.temperature = 300.0f, .previous = 300.0f};
	(void)Step(state, hut, {.life = 0.3f});
	EXPECT_NEAR(state.charring, 0.04f, k_Epsilon);
	// No more charred than its lost life allows
	state.charring = 0.6f;
	(void)Step(state, hut, {.life = 0.3f});
	EXPECT_NEAR(state.charring, 0.5f, k_Epsilon);
	// Out, the charring fades
	state = {.temperature = 30.0f, .previous = 30.0f, .charring = 0.3f};
	(void)Step(state, hut, {.life = 0.3f});
	EXPECT_NEAR(state.charring, 0.28f, k_Epsilon);
	state = {.temperature = k_AmbientTemperature + 0.05f, .previous = k_AmbientTemperature, .charring = 0.0f};
	EXPECT_TRUE(Step(state, hut, {.life = 1.0f}).gone);
}

TEST(FireGraphic, FlamesBySizeAndCellsByAge)
{
	EXPECT_EQ(graphic::MaxFlames(true, 10.0f, 10.0f), 2);
	EXPECT_EQ(graphic::MaxFlames(false, 1.0f, 2.0f), 2);
	EXPECT_EQ(graphic::MaxFlames(false, 1.0f, 3.0f), 7);
	EXPECT_FLOAT_EQ(graphic::LocalFlameScale(graphic::FlameShape::Tree, 10.0f), 2.0f);
	EXPECT_FLOAT_EQ(graphic::LocalFlameScale(graphic::FlameShape::Jointed, 10.0f), 3.0f);
	EXPECT_FLOAT_EQ(graphic::LocalFlameScale(graphic::FlameShape::TemplePart, 10.0f), 3.0f);
	EXPECT_FLOAT_EQ(graphic::LocalFlameScale(graphic::FlameShape::Plain, 10.0f), 5.0f);
	EXPECT_EQ(graphic::FlameCell(0.0f), 32);
	EXPECT_EQ(graphic::FlameCell(0.1f), 29);
	EXPECT_EQ(graphic::PuffCell(0.1f), 2);
	EXPECT_EQ(graphic::CharredGrey(0.0f), 255);
	EXPECT_EQ(graphic::CharredGrey(1.0f), 80);
	EXPECT_NEAR(graphic::LightStrength(1.0f, 0.0f, 0.0f), 0.6f, k_Epsilon);
	// The glow: full at 1000 degrees, 45/64 red and 15/64 green of it; none out of the fire's heat
	EXPECT_EQ(graphic::GlowColour(1000.0f, 0.0f, 0.0f), (179u << 16u) | (59u << 8u));
	EXPECT_EQ(graphic::GlowColour(2000.0f, 0.0f, 0.0f), (179u << 16u) | (59u << 8u));
	EXPECT_EQ(graphic::GlowColour(500.0f, 0.0f, 0.0f), (89u << 16u) | (29u << 8u));
	EXPECT_EQ(graphic::GlowColour(500.0f, 0.5f, 1.0f), (53u << 16u) | (17u << 8u));
	EXPECT_EQ(graphic::GlowColour(-10.0f, 0.0f, 0.0f), 0u);
	EXPECT_NEAR(graphic::LightStrength(1.0f, 0.5f, 1.0f), 0.6f * 1.2f * 0.5f, k_Epsilon);
}

TEST(FireGraphic, AFlamesFirstNumberGoesToTheSecondCornerAndItsSecondToTheThird)
{
	const glm::vec3 first(0.0f);
	const glm::vec3 second(10.0f, 0.0f, 0.0f);
	const glm::vec3 third(0.0f, 0.0f, 10.0f);
	EXPECT_EQ(graphic::PointOnTriangle(first, second, third, 0.25f, 0.5f), glm::vec3(2.5f, 0.0f, 5.0f));
	// Two numbers with a sum over 1 are both taken from 1
	EXPECT_EQ(graphic::PointOnTriangle(first, second, third, 0.75f, 0.5f), glm::vec3(2.5f, 0.0f, 5.0f));
	// A sum of exactly 1 stays on the far edge
	EXPECT_EQ(graphic::PointOnTriangle(first, second, third, 0.75f, 0.25f), glm::vec3(7.5f, 0.0f, 2.5f));
}

TEST(FireGraphic, FlamesGrowInByTheFireAndFadeOver4Seconds)
{
	graphic::Graphic look;
	look.maxFlames = 7;
	look.localScale = 2.0f;
	const graphic::Sampler sampler {
	    .localPoint = [] { return std::optional(graphic::Anchor {.point = glm::vec3(1.0f)}); },
	    .toWorld = [](const graphic::Anchor& a) { return a.point; },
	    .random = [](float range) { return range * 0.5f; },
	};
	// Catching adds half its flames at once
	(void)graphic::Update(look, {.fraction = 1.0f, .temperature = 300.0f, .flags = k_JustIgnited}, 0.0f, sampler);
	EXPECT_EQ(look.flames.size(), 4u);
	// Then as many as it keeps every 4.3 s at its fiercest
	(void)graphic::Update(look, {.fraction = 1.0f, .temperature = 300.0f}, 4.3f / 7.0f, sampler);
	EXPECT_EQ(look.flames.size(), 5u);
	EXPECT_NEAR(look.flames.front().scale, 2.0f, k_Epsilon);
	EXPECT_NEAR(look.flames.front().alpha, 250.0f * (4.3f / 7.0f), 0.01f);
	(void)graphic::Update(look, {.fraction = 0.0f, .temperature = 30.0f}, 4.0f, sampler);
	EXPECT_TRUE(look.flames.empty());
}

TEST(FireGraphic, SteamHissesOnceAsAHotFireIsCooledAndPuffsForThirtyTurns)
{
	graphic::Graphic look;
	look.localScale = 1.0f;
	const graphic::Sampler sampler {
	    .localPoint = [] { return std::optional(graphic::Anchor {}); },
	    .toWorld = [](const graphic::Anchor& a) { return a.point; },
	    .random = [](float range) { return range * 0.5f; },
	};
	EXPECT_TRUE(graphic::Update(look, {.temperature = 200.0f, .flags = k_Cooling, .turn = 10}, 0.0f, sampler));
	EXPECT_FALSE(graphic::Update(look, {.temperature = 150.0f, .flags = k_Cooling, .turn = 11}, 1.0f, sampler));
	EXPECT_EQ(look.steam.size(), 4u);
	(void)graphic::Update(look, {.temperature = 150.0f, .flags = k_Cooling, .turn = 41}, 0.0f, sampler);
	EXPECT_FALSE(look.steamStart.has_value());
	// Going out, it smokes
	(void)graphic::Update(look, {.temperature = 100.0f, .flags = k_JustExtinguished, .turn = 50}, 0.0f, sampler);
	(void)graphic::Update(look, {.temperature = 100.0f, .turn = 51}, 0.5f, sampler);
	EXPECT_EQ(look.smoke.size(), 2u);
	EXPECT_NEAR(look.smoke.front().alpha, std::round(180.0f * (1.0f - 0.5f / 3.0f)), 0.01f);
}

TEST(FireGraphic, AGraphicLongUndrawnCatchesUpByAFlamesLife)
{
	graphic::Graphic look;
	look.maxFlames = 7;
	look.localScale = 1.0f;
	const graphic::Sampler sampler {
	    .localPoint = [] { return std::optional(graphic::Anchor {}); },
	    .toWorld = [](const graphic::Anchor& a) { return a.point; },
	    .random = [](float range) { return range * 0.5f; },
	};
	(void)graphic::Update(look, {.fraction = 0.5f, .temperature = 300.0f, .turn = 100}, 0.0f, sampler);
	EXPECT_TRUE(look.flames.empty());
	// Ten turns unseen is not enough
	(void)graphic::Update(look, {.fraction = 0.6f, .temperature = 300.0f, .turn = 110}, 0.0f, sampler);
	EXPECT_TRUE(look.flames.empty());
	// Eleven, with the fire changed, and it moves on 4.3 s at once: 4.9 flames' worth at 0.7, so five
	(void)graphic::Update(look, {.fraction = 0.7f, .temperature = 300.0f, .turn = 121}, 0.0f, sampler);
	EXPECT_EQ(look.flames.size(), 5u);
	// Unchanged, it doesn't
	const auto before = look.flames.size();
	(void)graphic::Update(look, {.fraction = 0.7f, .temperature = 300.0f, .turn = 140}, 0.0f, sampler);
	EXPECT_EQ(look.flames.size(), before);
}

TEST(FireGraphic, FlamesAndSmokeOnABodyStayAtTheirBone)
{
	graphic::Graphic look;
	look.maxFlames = 2;
	look.localScale = 1.0f;
	// The body moves: the bone is at a new place in each frame
	glm::vec3 boneNow(1.0f, 2.0f, 3.0f);
	const graphic::Sampler sampler {
	    .localPoint = [] { return std::optional(graphic::Anchor {.point = glm::vec3(9.0f), .bone = 5u}); },
	    .toWorld = [&boneNow](const graphic::Anchor& a) { return a.bone == std::optional(5u) ? boneNow : a.point; },
	    .random = [](float range) { return range * 0.5f; },
	};
	(void)graphic::Update(look, {.fraction = 1.0f, .temperature = 300.0f, .flags = k_JustIgnited}, 0.0f, sampler);
	ASSERT_FALSE(look.flames.empty());
	EXPECT_EQ(look.flames.front().bone, std::optional(5u));

	// The smoke keeps its bone, and each puff starts where the bone is at the time
	(void)graphic::Update(look, {.temperature = 20.0f, .flags = k_JustExtinguished, .turn = 50}, 0.0f, sampler);
	EXPECT_EQ(look.smokeBone, std::optional(5u));
	(void)graphic::Update(look, {.temperature = 20.0f, .turn = 51}, 0.25f, sampler);
	ASSERT_EQ(look.smoke.size(), 1u);
	boneNow = glm::vec3(-4.0f, 0.0f, 6.0f);
	(void)graphic::Update(look, {.temperature = 20.0f, .turn = 52}, 0.25f, sampler);
	ASSERT_EQ(look.smoke.size(), 2u);
	EXPECT_NEAR(look.smoke.back().position.x, -4.0f, 0.5f);
	EXPECT_NEAR(look.smoke.front().position.x, 1.0f, 0.5f);
}

TEST(WaterRules, AFieldIsSownAtOnceThenRipensWithEachDrop)
{
	magic::WaterCrop crop;
	const magic::WaterCropType type {};
	magic::WaterField(crop, type);
	EXPECT_EQ(crop.timesSown, 31);
	magic::WaterField(crop, type);
	EXPECT_FLOAT_EQ(crop.age, 2.0f);
	EXPECT_NEAR(crop.food, 2.0f * 350.0f / 1200.0f, k_Epsilon);
	crop.age = 1201.0f;
	magic::WaterField(crop, type);
	EXPECT_FLOAT_EQ(crop.age, 1201.0f);
}

TEST(WaterRules, TheWaterGrowsYoungTreesAndTheExtremeAnyTree)
{
	const magic::WaterTreeType type {.growthAmount = 0.01f, .waterAccelerator = 1.0f};
	auto grown = magic::WaterTree(0.5f, 1.2f, type, false);
	EXPECT_TRUE(grown.canGrow);
	EXPECT_NEAR(grown.scale, 0.51f, k_Epsilon);
	// Full grown, the normal water does nothing
	grown = magic::WaterTree(1.2f, 1.2f, type, false);
	EXPECT_FALSE(grown.canGrow);
	EXPECT_FLOAT_EQ(grown.scale, 1.2f);
	// The extreme grows it past its size, ever more slowly
	grown = magic::WaterTree(1.2f, 1.2f, type, true);
	EXPECT_NEAR(grown.scale, 1.2f + 0.01f * 0.8855627f * 0.5f, 1e-6f);
	EXPECT_FLOAT_EQ(grown.target, grown.scale);
	EXPECT_FLOAT_EQ(magic::WaterTree(3.0f, 3.0f, type, true).scale, 3.0f);
	// A tree made at its full size never counts as still growing, even short of its size
	const magic::WaterTreeType made {.growthAmount = 0.01f, .waterAccelerator = 1.0f, .madeToGrow = false};
	grown = magic::WaterTree(0.5f, 1.2f, made, false);
	EXPECT_FALSE(grown.canGrow);
	EXPECT_FLOAT_EQ(grown.scale, 0.5f);
}

TEST(MiracleDeeds, TheLastThingAMiracleReachedSaysWhatThePlayerDid)
{
	using magic::MiracleDeed;
	const magic::DeedTarget nothing {};
	// Near another player's town a miracle not meant to anger is an attempt to impress it
	EXPECT_EQ(MiracleDeed(MagicType::Water, false, true, nothing), magic::k_DeedImpressWithMagic);
	EXPECT_EQ(MiracleDeed(MagicType::Fireball, true, true, nothing), magic::k_DeedDamageWithFire);
	// The water: a field is crops, something burning a fire put out, anything else crops too
	EXPECT_EQ(MiracleDeed(MagicType::WaterPowerUpOne, false, false, {.field = true, .onFire = true}),
	          magic::k_DeedCastWaterOnCrops);
	EXPECT_EQ(MiracleDeed(MagicType::Water, false, false, {.onFire = true}), magic::k_DeedCastWaterToPutOutFire);
	EXPECT_EQ(MiracleDeed(MagicType::Water, false, false, nothing), magic::k_DeedCastWaterOnCrops);
	// The blast's second power-up shows nothing; the others damage with magic
	EXPECT_EQ(MiracleDeed(MagicType::ExplosionOnePuOne, true, false, nothing), magic::k_DeedDamageWithMagic);
	EXPECT_EQ(MiracleDeed(MagicType::ExplosionOnePuTwo, true, false, nothing), magic::k_NoDeed);
	EXPECT_EQ(MiracleDeed(MagicType::Food, false, false, {.storagePit = true}), magic::k_DeedCastFoodInStoragePit);
	EXPECT_EQ(MiracleDeed(MagicType::Wood, false, false, nothing), magic::k_NoDeed);
	// Wood shows a deed only at a storage pit or a building that goes up. Wood by a workshop shows none: no part of the
	// game tells the workshop wood miracle deed.
	EXPECT_EQ(MiracleDeed(MagicType::Wood, false, false, {.storagePit = true}), magic::k_DeedCastWoodInStoragePit);
	EXPECT_EQ(MiracleDeed(MagicType::Wood, false, false, {.buildingBeingBuilt = true}), magic::k_DeedCastWoodByBuildingSite);
	EXPECT_EQ(MiracleDeed(MagicType::FlockGround, true, false, nothing), magic::k_DeedImpressWithMagic);
}

TEST(FireGraphic, ABurningTreeDarkensThinsAndShrinksAwayAtTheLast)
{
	// Hot through, it is drawn at 50 of 256, its foliage cut away below 254
	auto look = graphic::BurningTree(200.0f, 110.0f, 0.5f);
	EXPECT_EQ(look.grey, 50);
	EXPECT_FLOAT_EQ(look.alphaReference, 254.0f);
	EXPECT_FLOAT_EQ(look.scale, 1.0f);
	// Barely hurt and just warm, it is lighter and keeps its foliage nearer its own
	look = graphic::BurningTree(110.0f, 110.0f, 0.95f);
	EXPECT_EQ(look.grey, static_cast<int>(255.0f - 0.05f * 2550.0f));
	EXPECT_FLOAT_EQ(look.alphaReference, 230.0f);
	// In the last fifth of its life it shrinks to nothing
	EXPECT_NEAR(graphic::BurningTree(200.0f, 110.0f, 0.1f).scale, 0.5f, k_Epsilon);
	EXPECT_NEAR(graphic::BurningTree(200.0f, 110.0f, 0.0f).scale, 0.0f, k_Epsilon);
}

TEST(ViaPoint, AVillagerGoesRoundAFireInItsWayOnTheSideItLeansTo)
{
	using openblack::map_coords::MapCoords;
	using openblack::map_coords::ToFixed;
	const auto at = [](float x, float z) { return MapCoords {ToFixed(x), ToFixed(z), 0.0f}; };
	// A fire of 5 m in the middle of the way from 0 to 40 along x, passed by a margin of 1 m
	const auto via = openblack::fire::GetViaPoint(at(0.0f, 0.0f), at(40.0f, 1.0f), at(20.0f, 0.0f), 5.0f, 1.0f, 0.0f);
	EXPECT_TRUE(via.detour);
	EXPECT_FALSE(via.inside);
	EXPECT_NE(via.angle, 0.0f);
	// The point lies on the tangent from the start to the circle grown by the margin: 6 m from the centre
	const auto dx = static_cast<float>(via.point.x - ToFixed(20.0f));
	const auto dz = static_cast<float>(via.point.z);
	EXPECT_NEAR(std::sqrt(dx * dx + dz * dz) / openblack::map_coords::k_FixedPerMetre, 6.0f, 0.01f);
	// Kept to the same side when asked
	const auto again = openblack::fire::GetViaPoint(at(0.0f, 0.0f), at(40.0f, 1.0f), at(20.0f, 0.0f), 5.0f, 1.0f, via.angle);
	EXPECT_EQ(again.point.z > 0, via.point.z > 0);
	// A way that clears the circle needs no detour, and a start inside it none either
	EXPECT_FALSE(openblack::fire::GetViaPoint(at(0.0f, 20.0f), at(40.0f, 20.0f), at(20.0f, 0.0f), 5.0f, 1.0f, 0.0f).detour);
	EXPECT_TRUE(openblack::fire::GetViaPoint(at(19.0f, 0.0f), at(40.0f, 0.0f), at(20.0f, 0.0f), 5.0f, 1.0f, 0.0f).inside);
}

TEST(FireModel, AHeldHotThingSpreadsFireOnlyInsideItsHoldersInfluence)
{
	// A thing on the land always spreads
	EXPECT_TRUE(fire::SpreadsFrom(false, 0.0f));
	// A thing in the hand spreads where its holder has some influence, and not where the holder has none
	EXPECT_TRUE(fire::SpreadsFrom(true, 0.25f));
	EXPECT_FALSE(fire::SpreadsFrom(true, 0.0f));
}

TEST(FireModel, AHotRockIsOnFireFromItsCombustionTemperatureUntilItCoolsBelowIt)
{
	const auto rock = Rock();
	EXPECT_TRUE(IsOnFire(500.0f, rock));
	EXPECT_FALSE(IsOnFire(499.99f, rock));
	// With no burn defence it never heats itself, so it only cools, a little each turn, and stops being on fire when
	// it goes below its combustion temperature
	State state {.temperature = 501.0f, .previous = 501.0f};
	int turns = 0;
	while (IsOnFire(state.temperature, rock) && turns < 1000)
	{
		const float before = state.temperature;
		(void)Step(state, rock, {.life = 1.0f});
		state.previous = state.temperature;
		EXPECT_LT(state.temperature, before);
		++turns;
	}
	EXPECT_GT(turns, 1);
	EXPECT_LT(turns, 1000);
	EXPECT_LT(state.temperature, 500.0f);
}

TEST(FireGraphic, ANewFlameStartsOnThePartsOfTheDetailThatTheFrameDrawsTheThingIn)
{
	// A tree drawn as its standard mesh starts its flames on the parts that the standard mesh draws
	const auto standard = fire::graphic::FlameLevels(uint8_t {0b010});
	EXPECT_FALSE(fire::graphic::FlameStartsOnPart(0b001, standard));
	EXPECT_TRUE(fire::graphic::FlameStartsOnPart(0b010, standard));
	EXPECT_TRUE(fire::graphic::FlameStartsOnPart(0b111, standard));
	// A far tree drawn as its low mesh starts them on its far card
	const auto low = fire::graphic::FlameLevels(uint8_t {0b100});
	EXPECT_TRUE(fire::graphic::FlameStartsOnPart(0b100, low));
	EXPECT_FALSE(fire::graphic::FlameStartsOnPart(0b011, low));
	// A thing that the frame does not draw as a mesh uses the parts of the most detail
	const auto notDrawn = fire::graphic::FlameLevels(std::nullopt);
	EXPECT_TRUE(fire::graphic::FlameStartsOnPart(0b001, notDrawn));
	EXPECT_FALSE(fire::graphic::FlameStartsOnPart(0b110, notDrawn));
}

TEST(FireModel, InCreatureIsleTheFoodShareOfABurningFieldIsItsLife)
{
	EXPECT_FLOAT_EQ(FieldLife(FieldLifeRuleOf(edition::Edition::Base), 0.0f), 1.0f);
	EXPECT_FLOAT_EQ(FieldLife(FieldLifeRuleOf(edition::Edition::Base), 0.4f), 1.0f);
	EXPECT_FLOAT_EQ(FieldLife(FieldLifeRuleOf(edition::Edition::CreatureIsle), 0.4f), 0.4f);
	EXPECT_FLOAT_EQ(FieldLife(FieldLifeRuleOf(edition::Edition::CreatureIsle), 0.0f), 0.0f);
}

TEST(FireModel, InCreatureIsleACoolFireDestroysAThingWithNoLife)
{
	const auto base = CoolFireRuleOf(edition::Edition::Base);
	const auto isle = CoolFireRuleOf(edition::Edition::CreatureIsle);
	// The base game leaves the thing as it is
	EXPECT_FALSE(CoolFireDestroys(base, true, 0.0f, false));
	EXPECT_TRUE(CoolFireDestroys(isle, true, 0.0f, false));
	EXPECT_TRUE(CoolFireDestroys(isle, true, -0.5f, false));
	// A thing with life, a creature, or a fire hot enough to burn: the cool fire does nothing
	EXPECT_FALSE(CoolFireDestroys(isle, true, 0.1f, false));
	EXPECT_FALSE(CoolFireDestroys(isle, true, 0.0f, true));
	EXPECT_FALSE(CoolFireDestroys(isle, false, 0.0f, false));
}
