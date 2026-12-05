/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <bit>
#include <limits>
#include <vector>

#include <ECS/ScriptWeatherRules.h>
#include <gtest/gtest.h>

namespace
{
namespace weather = openblack::ecs::script_weather;
using openblack::ecs::components::Storm;
} // namespace

TEST(ScriptWeather, AClimateBlowsFullyWithinItsInnerRadiusAndFadesToItsOuter)
{
	const weather::ClimateWind climate {
	    .centre = {100.0f, 100.0f}, .innerRadius = 10.0f, .outerRadius = 30.0f, .windX = 20.0f, .windZ = 0.0f};
	EXPECT_FLOAT_EQ(*weather::ClimateShare(climate, {105.0f, 100.0f}), 1.0f);
	EXPECT_FLOAT_EQ(*weather::ClimateShare(climate, {120.0f, 100.0f}), 0.5f);
	EXPECT_FLOAT_EQ(*weather::ClimateShare(climate, {130.0f, 100.0f}), 0.0f);
	EXPECT_FALSE(weather::ClimateShare(climate, {131.0f, 100.0f}).has_value());
	// Inside the square round its reach but beyond its reach
	EXPECT_FALSE(weather::ClimateShare(climate, {125.0f, 125.0f}).has_value());
}

TEST(ScriptWeather, TheGlobalClimatesWindCountsTwiceOverTheIsland)
{
	// The global climate covers the whole map at full strength: its wind is added first and again among the climates
	const weather::ClimateWind global {
	    .centre = {2560.0f, 2560.0f}, .innerRadius = 5120.0f, .outerRadius = 5120.0f, .windX = 24.0f, .windZ = -3.5f};
	const std::vector<weather::ClimateWind> climates {global};
	const auto wind = weather::DriftWind({.x = 10, .z = 0}, global, climates, {1000.0f, 1000.0f});
	EXPECT_EQ(wind.x, 10 + 24 + 24);
	// Each part is cut towards nought
	EXPECT_EQ(wind.z, -3 + -3);
}

TEST(ScriptWeather, ALocalClimatesShareIsCutToAWholeNumberAsItIsAdded)
{
	const weather::ClimateWind global {
	    .centre = {0.0f, 0.0f}, .innerRadius = 0.0f, .outerRadius = 0.0f, .windX = 0.0f, .windZ = 0.0f};
	const std::vector<weather::ClimateWind> climates {
	    {.centre = {0.0f, 0.0f}, .innerRadius = 10.0f, .outerRadius = 30.0f, .windX = 21.0f, .windZ = 0.0f}};
	// Half its wind of 21 is 10.5, cut to 10
	const auto wind = weather::DriftWind({.x = 0, .z = 0}, global, climates, {20.0f, 0.0f});
	EXPECT_EQ(wind.x, 10);
	EXPECT_EQ(wind.z, 0);
}

TEST(ScriptWeather, TheWindsSumIsHeldWithinAByte)
{
	const weather::ClimateWind global {
	    .centre = {0.0f, 0.0f}, .innerRadius = 0.0f, .outerRadius = 0.0f, .windX = 100.0f, .windZ = -100.0f};
	const auto wind = weather::DriftWind({.x = 100, .z = -100}, global, {}, {500.0f, 500.0f});
	EXPECT_EQ(wind.x, 127);
	EXPECT_EQ(wind.z, -128);
}

TEST(ScriptWeather, TheClimatesAddTheirTemperatureAndWindToTheAir)
{
	// The global climate counts first and again among the climates, a local one by its share
	const weather::ClimateWind global {.centre = {2560.0f, 2560.0f},
	                                   .innerRadius = 5120.0f,
	                                   .outerRadius = 5120.0f,
	                                   .windX = 4.0f,
	                                   .windZ = 0.0f,
	                                   .temperature = 12.6f};
	const std::vector<weather::ClimateWind> climates {
	    {.centre = {1000.0f, 1000.0f},
	     .innerRadius = 10.0f,
	     .outerRadius = 30.0f,
	     .windX = 0.0f,
	     .windZ = 0.0f,
	     .temperature = 9.0f},
	    global,
	};
	const openblack::ecs::components::WeatherInfo air {
	    .temperature = 3, .rain = 40, .snow = 20, .overcast = 70, .windX = 1, .windZ = 2, .snowCover = 9};
	const auto weather = weather::ClimateWeather(air, global, climates, {1020.0f, 1000.0f});
	// 12 + half of 9 cut to 4 (16), then 12 more (28), then the air's 3
	EXPECT_EQ(weather.temperature, 3 + 28);
	EXPECT_EQ(weather.windX, 1 + 4 + 4);
	EXPECT_EQ(weather.windZ, 2);
	// The climates do not change the rain, the snow, the clouds or the snow that lies on the ground
	EXPECT_EQ(weather.rain, 40);
	EXPECT_EQ(weather.snow, 20);
	EXPECT_EQ(weather.overcast, 70);
	EXPECT_EQ(weather.snowCover, 9);
}

TEST(ScriptWeather, AClimateOutOfReachAddsNoTemperature)
{
	const weather::ClimateWind global {
	    .centre = {0.0f, 0.0f}, .innerRadius = 0.0f, .outerRadius = 0.0f, .windX = 0.0f, .windZ = 0.0f, .temperature = 0.0f};
	const std::vector<weather::ClimateWind> climates {{.centre = {0.0f, 0.0f},
	                                                   .innerRadius = 10.0f,
	                                                   .outerRadius = 30.0f,
	                                                   .windX = 0.0f,
	                                                   .windZ = 0.0f,
	                                                   .temperature = 25.0f}};
	EXPECT_EQ(weather::ClimateWeather({.temperature = 5}, global, climates, {40.0f, 0.0f}).temperature, 5);
	EXPECT_EQ(weather::ClimateWeather({.temperature = 5}, global, climates, {5.0f, 0.0f}).temperature, 30);
}

TEST(ScriptWeather, AStormTheWindBlowsMovesAHundredthOfItsWindATurn)
{
	const auto moved = weather::Drift({100.0f, 5.0f, 200.0f}, {.x = 50, .z = -20});
	EXPECT_FLOAT_EQ(moved.x, 100.5f);
	EXPECT_FLOAT_EQ(moved.y, 5.0f);
	EXPECT_FLOAT_EQ(moved.z, 199.8f);
}

TEST(ScriptWeather, TheDriftRoundsToAFloatAtEachStep)
{
	// The hundredth of the wind rounds to a float before it is added
	const auto moved = weather::Drift({4.155892848968506f, 0.0f, 0.0f}, {.x = -116, .z = 0});
	EXPECT_EQ(std::bit_cast<uint32_t>(moved.x), 0x403FBCB6u);
}

TEST(ScriptWeather, TheLostBrothersDrizzle)
{
	// The sick brother's storm: "degrees 15 rainfall 1 snowfall 0 overcast 1 fallspeed 2", "time 120 fade 40",
	// "clouds 8 shade 0.8 height 130", no lightning, "inner 600 outer 1000"
	Storm storm {};
	weather::SetWeather(storm, 15.0f, 1.0f, 0.0f, 1.0f, 2.0f);
	weather::SetTimeFade(storm, 120.0f, 40.0f);
	weather::SetClouds(storm, 8.0f, 0.8f, 130.0f);
	weather::SetLightning(storm, 0.0f, 0.0f, 0.0f, 0.0f);
	weather::SetInnerOuter(storm, 600.0f, 1000.0f);
	EXPECT_EQ(storm.effect.temperature, 15);
	EXPECT_EQ(storm.effect.rain, 100);
	EXPECT_EQ(storm.effect.snow, 0);
	EXPECT_EQ(storm.effect.overcast, 100);
	EXPECT_FLOAT_EQ(storm.rainSpeed, 2.0f);
	EXPECT_FLOAT_EQ(storm.lastsFor, 120.0f);
	EXPECT_FLOAT_EQ(storm.fadeTime, 40.0f);
	EXPECT_EQ(storm.cloudCount, 8);
	EXPECT_FLOAT_EQ(storm.cloudShade, 0.8f);
	EXPECT_FLOAT_EQ(storm.cloudHeight, 130.0f);
	EXPECT_EQ(storm.thunderWait.y, 0.0f);
	EXPECT_EQ(storm.boltWait.y, 0.0f);
	EXPECT_FLOAT_EQ(storm.innerRadius, 600.0f);
	EXPECT_FLOAT_EQ(storm.outerRadius, 1000.0f);
}

TEST(ScriptWeather, AmountsAreCutToWholePercentsAndCloudsToAWholeNumber)
{
	EXPECT_EQ(weather::Percent(0.999f), 99);
	EXPECT_EQ(weather::Percent(-0.5f), -50);
	// Past a byte the storm keeps only the low byte
	EXPECT_EQ(weather::Percent(2.0f), static_cast<int8_t>(200 - 256));
	Storm storm {};
	weather::SetClouds(storm, 3.9f, 0.5f, 100.0f);
	EXPECT_EQ(storm.cloudCount, 3);
}

TEST(ScriptWeather, NumbersOutOfRangeBecomeWholeNumbersByTheGameRule)
{
	// The game keeps the low 32 bits of the whole number, and gives 0 for a NaN
	Storm storm {};
	weather::SetClouds(storm, 1.0e10f, 0.5f, 100.0f);
	EXPECT_EQ(storm.cloudCount, 1410065408);
	weather::SetClouds(storm, std::numeric_limits<float>::quiet_NaN(), 0.5f, 100.0f);
	EXPECT_EQ(storm.cloudCount, 0);
	EXPECT_EQ(weather::Percent(std::numeric_limits<float>::quiet_NaN()), 0);
	weather::SetWeather(storm, -3.0e9f, 0.0f, 0.0f, 0.0f, 1.0f);
	EXPECT_EQ(storm.effect.temperature, 0);
}

TEST(ScriptWeather, SheetLightningThundersAndForksStrike)
{
	Storm storm {};
	weather::SetLightning(storm, 1.0f, 2.0f, 3.0f, 4.0f);
	EXPECT_EQ(storm.thunderWait, glm::vec2(1.0f, 2.0f));
	EXPECT_EQ(storm.boltWait, glm::vec2(3.0f, 4.0f));
}

TEST(ScriptWeather, ChangingAStormDrawsTheForkWaitThenTheFlashWait)
{
	Storm storm {};
	weather::SetLightning(storm, 1.0f, 2.0f, 3.0f, 7.0f);
	std::vector<float> asked;
	weather::DrawLightningWaits(storm, [&asked](float range) {
		asked.push_back(range);
		return range * 0.5f;
	});
	ASSERT_EQ(asked.size(), 2u);
	EXPECT_FLOAT_EQ(asked[0], 4.0f);
	EXPECT_FLOAT_EQ(asked[1], 1.0f);
	EXPECT_FLOAT_EQ(storm.boltTimer, 5.0f);
	EXPECT_FLOAT_EQ(storm.thunderTimer, 1.5f);
}

TEST(ScriptWeather, ALandStormReadsItsShapeCloudsAndWeather)
{
	// The first storm of the Three Gods playground
	const auto storm =
	    weather::ParseLandStorm("160.00,176.00,10.00,460.00,1.00,1.10", "0.12,500.00,0.00,0.00,0.00,0.00", "0,0,8,93,-3,39");
	EXPECT_FLOAT_EQ(storm.innerRadius, 160.0f);
	EXPECT_FLOAT_EQ(storm.outerRadius, 176.0f);
	EXPECT_FLOAT_EQ(storm.fadeSeconds, 10.0f);
	EXPECT_FLOAT_EQ(storm.lastsFor, 460.0f);
	EXPECT_FLOAT_EQ(storm.strength, 1.0f);
	EXPECT_FLOAT_EQ(storm.rainSpeed, 1.1f);
	EXPECT_FLOAT_EQ(storm.cloudShade, 0.12f);
	EXPECT_FLOAT_EQ(storm.cloudHeight, 500.0f);
	EXPECT_EQ(storm.boltWait, glm::vec2(0.0f));
	EXPECT_EQ(storm.thunderWait, glm::vec2(0.0f));
	EXPECT_EQ(storm.effect.temperature, 8);
	EXPECT_EQ(storm.effect.rain, 93);
	EXPECT_EQ(storm.effect.snow, 0);
	EXPECT_EQ(storm.effect.overcast, 0);
	EXPECT_EQ(storm.effect.windX, -3);
	EXPECT_EQ(storm.effect.windZ, 39);
	EXPECT_EQ(storm.effect.snowCover, 0);
}

TEST(ScriptWeather, ALandStormsLightningWaitsAreForksThenFlashes)
{
	const auto storm = weather::ParseLandStorm("", "0.5,160,1,2,3,4", "");
	EXPECT_EQ(storm.boltWait, glm::vec2(1.0f, 2.0f));
	EXPECT_EQ(storm.thunderWait, glm::vec2(3.0f, 4.0f));
}

TEST(ScriptWeather, ALandStormsWeatherNumbersSpillIntoTheBytesAfterThem)
{
	// The cloud and snow are overwritten by the temperature and rain stored after them; the wind along spills on
	const auto storm = weather::ParseLandStorm("", "", "50,20,8,-1,-3,-39");
	EXPECT_EQ(storm.effect.temperature, 8);
	EXPECT_EQ(storm.effect.rain, -1);
	EXPECT_EQ(storm.effect.snow, -1);
	EXPECT_EQ(storm.effect.overcast, -1);
	EXPECT_EQ(storm.effect.windX, -3);
	EXPECT_EQ(storm.effect.windZ, -39);
	EXPECT_EQ(storm.effect.snowCover, -1);
	EXPECT_EQ(storm.effect.stamp, 0xff);
}

TEST(ScriptWeather, ALandStormKeepsWhatItsListsLeaveOut)
{
	const auto storm = weather::ParseLandStorm("300, 400", "0.25 ,90", "5,x");
	EXPECT_FLOAT_EQ(storm.innerRadius, 300.0f);
	EXPECT_FLOAT_EQ(storm.outerRadius, 400.0f);
	EXPECT_FLOAT_EQ(storm.fadeSeconds, 10.0f);
	EXPECT_FLOAT_EQ(storm.lastsFor, 100.0f);
	EXPECT_FLOAT_EQ(storm.strength, 1.0f);
	EXPECT_FLOAT_EQ(storm.rainSpeed, 1.0f);
	// Reading stops where a number isn't followed straight by a comma
	EXPECT_FLOAT_EQ(storm.cloudShade, 0.25f);
	EXPECT_FLOAT_EQ(storm.cloudHeight, 160.0f);
	// Only the cloud is read, and its upper bytes clear the wind across, the wind along and the snow cover
	EXPECT_EQ(storm.effect.temperature, 10);
	EXPECT_EQ(storm.effect.rain, 100);
	EXPECT_EQ(storm.effect.snow, 0);
	EXPECT_EQ(storm.effect.overcast, 5);
	EXPECT_EQ(storm.effect.windX, 0);
	EXPECT_EQ(storm.effect.windZ, 0);
}

TEST(ScriptWeather, AWeatherThingFollowsItsStormThenStaysOnlyWhileAScriptHoldsIt)
{
	using weather::ThingAfterTurn;
	EXPECT_EQ(weather::AfterTurn(true, true), ThingAfterTurn::FollowsItsStorm);
	EXPECT_EQ(weather::AfterTurn(true, false), ThingAfterTurn::FollowsItsStorm);
	// The storm ended at the end of its life
	EXPECT_EQ(weather::AfterTurn(false, true), ThingAfterTurn::StaysWithoutStorm);
	EXPECT_EQ(weather::AfterTurn(false, false), ThingAfterTurn::Goes);
}

TEST(ScriptWeather, AWeatherThingThatGoesEndsItsStormAtOnce)
{
	Storm storm {};
	storm.lastsFor = 6000.0f;
	storm.age = 150.0f;
	weather::EndStorm(storm);
	EXPECT_TRUE(storm.dead);
	EXPECT_EQ(storm.deadTurns, 0);
	// A storm that is already dead keeps its count of dead turns
	storm.deadTurns = 1;
	weather::EndStorm(storm);
	EXPECT_TRUE(storm.dead);
	EXPECT_EQ(storm.deadTurns, 1);
	// A weather thing that goes no longer follows the storm
	EXPECT_EQ(weather::AfterTurn(!storm.dead, false), weather::ThingAfterTurn::Goes);
}

// A script reads the speed of a weather thing's storm, and 0 once the thing has lost its storm
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ScriptWeather, AWeatherThingGivesTheSpeedOfItsStorm)
{
	openblack::ecs::components::Storm storm {};
	storm.speed = 2.5f;
	EXPECT_EQ(openblack::ecs::script_weather::ThingSpeed(&storm), 2.5f);
	// A storm that ended this turn still gives its speed until the thing loses it
	storm.dead = true;
	EXPECT_EQ(openblack::ecs::script_weather::ThingSpeed(&storm), 2.5f);
	EXPECT_EQ(openblack::ecs::script_weather::ThingSpeed(nullptr), 0.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ScriptWeather, AWeatherThingStandsOnTheLandAtTheMapPositionOfItsStorm)
{
	// The map position cuts the fraction of a map unit towards 0, and the height of the storm has no effect
	const auto place = weather::ThingPlace({0.5f, 300.0f, -0.5f});
	EXPECT_EQ(place.x, 3276);
	EXPECT_EQ(place.z, -3276);
	EXPECT_EQ(place.altitude, 0.0f);
	// The same cut applies to a point far from the corner of the map
	const auto far = weather::ThingPlace({2464.363f, 24.128f, 2069.785f});
	EXPECT_EQ(far.x, static_cast<int32_t>(2464.363f * 6553.6f));
	EXPECT_EQ(far.z, static_cast<int32_t>(2069.785f * 6553.6f));
}

TEST(ScriptWeather, AStormEndsWhenItsEdgeIsInTheCircle)
{
	// The Land 3 command: a circle of 220 round the home town
	const glm::vec3 town {3108.09f, 0.0f, 3116.82f};
	// The edge of a storm of outer radius 100 is 10 into the circle
	EXPECT_TRUE(weather::InKillArea({town.x + 310.0f, 50.0f, town.z}, 100.0f, town, 220.0f));
	// The edge touches the circle but is not in it
	EXPECT_FALSE(weather::InKillArea({town.x, 0.0f, town.z - 320.0f}, 100.0f, town, 220.0f));
	// Only the distance across the land counts, not the height
	EXPECT_TRUE(weather::InKillArea({town.x + 180.0f, 900.0f, town.z + 240.0f}, 81.0f, town, 220.0f));
	EXPECT_FALSE(weather::InKillArea({town.x + 180.0f, 900.0f, town.z + 240.0f}, 80.0f, town, 220.0f));
}

TEST(ScriptWeather, AStormEndsWhereTheLastWeatherTurnPutIt)
{
	// After the weather turn the wind moves the storm a little. The command looks at the place of the weather turn.
	Storm storm {};
	storm.outerRadius = 50.0f;
	storm.currentPosition = {0.0f, 0.0f, 269.9f};
	storm.position = weather::Drift(storm.currentPosition, {.x = 0, .z = 30});
	EXPECT_TRUE(weather::InKillArea(storm.currentPosition, storm.outerRadius, {}, 220.0f));
	EXPECT_FALSE(weather::InKillArea(storm.position, storm.outerRadius, {}, 220.0f));
}

// A weather thing that lost its storm gets a new storm from the settings of the last storm. The new storm stands still
// at the place of the last storm, at the speed of a new weather thing, and starts its life again.
TEST(ScriptWeather, ANewStormOfAWeatherThingStandsStillWhereTheLastStormWas)
{
	Storm last {};
	last.position = {100.0f, 0.0f, 200.0f};
	last.destination = {900.0f, 0.0f, 900.0f};
	last.speed = 10.0f;
	last.arrived = false;
	last.innerRadius = 120.0f;
	last.outerRadius = 330.0f;
	last.lastsFor = 60.0f;
	last.fadeTime = 5.0f;
	last.strength = 0.8f;
	last.cloudCount = 12;
	last.age = 60.0f;
	last.currentStrength = 0.8f;
	last.thunderWait = {2.0f, 4.0f};
	last.thunderTimer = 1.5f;
	last.dead = true;
	last.deadTurns = 2;
	last.effect.rain = 40;

	const auto storm = weather::StormFromSettings(last);
	EXPECT_EQ(storm.position, last.position);
	EXPECT_EQ(storm.destination, last.position);
	EXPECT_EQ(storm.currentPosition, last.position);
	EXPECT_EQ(storm.speed, 1.0f);
	EXPECT_TRUE(storm.arrived);
	EXPECT_EQ(storm.innerRadius, 120.0f);
	EXPECT_EQ(storm.outerRadius, 330.0f);
	EXPECT_EQ(storm.lastsFor, 60.0f);
	EXPECT_EQ(storm.fadeTime, 5.0f);
	EXPECT_EQ(storm.strength, 0.8f);
	EXPECT_EQ(storm.cloudCount, 12);
	EXPECT_EQ(storm.effect.rain, 40);
	EXPECT_EQ(storm.thunderWait, last.thunderWait);
	EXPECT_EQ(storm.age, 0.0f);
	EXPECT_EQ(storm.currentStrength, 0.0f);
	EXPECT_EQ(storm.thunderTimer, 0.0f);
	EXPECT_FALSE(storm.dead);
	EXPECT_EQ(storm.deadTurns, 0);
}

TEST(ScriptWeather, AStormOfAMiracleRainsAtTheSpeedOfOneAndHasNoCloudsOfItsOwn)
{
	const openblack::ecs::components::WeatherInfo effect {.temperature = 20, .rain = 100, .overcast = 80};
	const auto storm = weather::StormOfAMiracle(60.0f, 150.0f, 4.0f, 90.0f, effect);
	// It is made at the origin of the world, and it moves towards that point
	EXPECT_EQ(storm.position, glm::vec3(0.0f));
	EXPECT_EQ(storm.destination, glm::vec3(0.0f));
	EXPECT_EQ(storm.currentPosition, glm::vec3(0.0f));
	EXPECT_EQ(storm.speed, 1.0f);
	EXPECT_TRUE(storm.arrived);
	EXPECT_EQ(storm.rainSpeed, 1.0f);
	EXPECT_EQ(storm.cloudCount, 0);
	EXPECT_EQ(storm.strength, 1.0f);
	EXPECT_EQ(storm.currentStrength, 0.0f);
	EXPECT_EQ(storm.lastsFor, 1e9f);
	EXPECT_EQ(storm.fadeTime, 4.0f);
	EXPECT_EQ(storm.cloudHeight, 90.0f);
	EXPECT_EQ(storm.innerRadius, 60.0f);
	EXPECT_EQ(storm.outerRadius, 150.0f);
	EXPECT_EQ(storm.thunderWait.y, 0.0f);
	EXPECT_EQ(storm.boltWait.y, 0.0f);
	EXPECT_EQ(storm.effect.rain, 100);
}

TEST(ScriptWeather, AStormOfAMiracleStaysATenthOfAUnitFromItsMiracleTowardsTheOriginOfTheWorld)
{
	auto storm = weather::StormOfAMiracle(60.0f, 150.0f, 4.0f, 90.0f, {});
	// The miracle moves its storm. The present place stays until the step of the storm.
	weather::MoveStormOfAMiracle(storm, {10.0f, 5.0f, 0.0f});
	EXPECT_EQ(storm.currentPosition, glm::vec3(0.0f));
	EXPECT_EQ(storm.destination, glm::vec3(0.0f));

	// One step of a turn at a speed of 1 goes a tenth of a unit towards the origin
	weather::TravelStorm(storm, 0.1f);
	EXPECT_FLOAT_EQ(storm.currentPosition.x, 9.9f);
	EXPECT_EQ(storm.currentPosition.y, 5.0f);
	EXPECT_EQ(storm.currentPosition.z, 0.0f);
	EXPECT_EQ(storm.position, storm.currentPosition);
	EXPECT_FALSE(storm.arrived);

	// The miracle moves it again before the next step, so the storm never gets far from the miracle
	weather::MoveStormOfAMiracle(storm, {10.0f, 5.0f, 0.0f});
	weather::TravelStorm(storm, 0.1f);
	EXPECT_FLOAT_EQ(storm.currentPosition.x, 9.9f);

	// Near the origin, it arrives there
	weather::MoveStormOfAMiracle(storm, {0.0005f, 0.0f, 0.0f});
	weather::TravelStorm(storm, 0.1f);
	EXPECT_EQ(storm.currentPosition, glm::vec3(0.0f));
	EXPECT_TRUE(storm.arrived);
}

TEST(ScriptWeather, AStormWithNoSpeedStaysAtItsPoint)
{
	Storm storm {};
	storm.position = {3.0f, 0.0f, 4.0f};
	storm.destination = {30.0f, 0.0f, 40.0f};
	storm.speed = 0.0f;
	weather::TravelStorm(storm, 0.1f);
	EXPECT_EQ(storm.currentPosition, storm.position);
	EXPECT_EQ(storm.position, glm::vec3(3.0f, 0.0f, 4.0f));
}

// SET_HEADING_AND_SPEED gives the storm of a weather thing a wind of eight times the velocity across and along the land
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ScriptWeather, AHeadingAndSpeedGiveTheStormOfAWeatherThingItsWind)
{
	Storm storm {};
	storm.position = {100.0f, 0.0f, 200.0f};
	storm.destination = storm.position;
	weather::SetMovement(storm, {1.99f, 50.0f, -3.2f});
	// The wind is cut towards zero: 15.92 gives 15 and -25.6 gives -25. The height of the velocity is not used.
	EXPECT_EQ(storm.effect.windX, 15);
	EXPECT_EQ(storm.effect.windZ, -25);
	// The storm does not travel along the velocity
	EXPECT_EQ(storm.position, storm.destination);
	// A wind past a byte is held at 127 each way
	weather::SetMovement(storm, {40.0f, 0.0f, -100.0f});
	EXPECT_EQ(storm.effect.windX, 127);
	EXPECT_EQ(storm.effect.windZ, -127);
	// A thing that is at the place already has no velocity, thus no wind
	weather::SetMovement(storm, {0.0f, 0.0f, 0.0f});
	EXPECT_EQ(storm.effect.windX, 0);
	EXPECT_EQ(storm.effect.windZ, 0);
}
