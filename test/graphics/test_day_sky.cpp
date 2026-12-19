/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// EXPERIMENT (not for merge): the weather of the day sky

#include <cmath>

#include <gtest/gtest.h>

#include "Graphics/DaySky.h"

namespace day = openblack::graphics::day_sky;

namespace
{
/// The sine of a height in degrees
float Up(float degrees)
{
	return std::sin(degrees * day::k_Pi / 180.0f);
}
} // namespace

TEST(DaySky, ASummerAfternoonIsHotterThanAWinterMorning)
{
	const float summer = day::HeatOf(15.0f, 197, Up(60.0f), 0.0f, 0.0f);
	const float winter = day::HeatOf(9.0f, 15, Up(15.0f), 0.0f, 0.0f);
	EXPECT_GT(summer, 0.9f);
	EXPECT_LT(winter, 0.05f);
	// Wet land and clouds keep the day cooler, and the night has no heat haze
	EXPECT_LT(day::HeatOf(15.0f, 197, Up(60.0f), 1.0f, 0.0f), 0.3f);
	EXPECT_LT(day::HeatOf(15.0f, 197, Up(60.0f), 0.0f, 1.0f), 0.5f);
	EXPECT_FLOAT_EQ(day::HeatOf(3.0f, 197, Up(-20.0f), 0.0f, 0.0f), 0.0f);
}

TEST(DaySky, TheAirIsClearAfterRainAndHazyOnAHotDay)
{
	EXPECT_FLOAT_EQ(day::ClearAfterRain(0.0f, 0.0f), 1.0f);
	EXPECT_FLOAT_EQ(day::ClearAfterRain(0.0f, 0.5f), 0.0f);
	EXPECT_LT(day::ClearAfterRain(10.0f, 0.0f), 0.1f);
	day::Weather hot;
	hot.heat = 1.0f;
	day::Weather washed;
	washed.clear = 1.0f;
	EXPECT_GT(day::TurbidityChange(hot), 1.0f);
	EXPECT_LT(day::TurbidityChange(washed), -1.0f);
}

TEST(DaySky, TheMistRisesFromTheWetLandInTheSunAfterRain)
{
	EXPECT_GT(day::RainMist(0.8f, 1.0f, Up(30.0f), 0.0f), 0.5f);
	// None while it rains, none at night, none once the land has dried
	EXPECT_FLOAT_EQ(day::RainMist(0.8f, 1.0f, Up(30.0f), 0.8f), 0.0f);
	EXPECT_FLOAT_EQ(day::RainMist(0.8f, 1.0f, Up(-10.0f), 0.0f), 0.0f);
	EXPECT_FLOAT_EQ(day::RainMist(4.0f, 1.0f, Up(30.0f), 0.0f), 0.0f);
}

TEST(DaySky, TheValleyFogBurnsOffAsTheSunClimbs)
{
	const float sunrise = day::ValleyFog(Up(0.0f), 6.0f, 0.5f, 0.0f);
	const float mid = day::ValleyFog(Up(10.0f), 7.5f, 0.5f, 0.0f);
	const float burnt = day::ValleyFog(Up(22.0f), 9.0f, 0.5f, 0.0f);
	EXPECT_GT(sunrise, 0.8f);
	EXPECT_GT(sunrise, mid);
	EXPECT_GT(mid, burnt);
	EXPECT_FLOAT_EQ(burnt, 0.0f);
	// No fog at sunset; it builds in the late evening, and less under clouds
	EXPECT_FLOAT_EQ(day::ValleyFog(Up(0.0f), 18.0f, 0.5f, 0.0f), 0.0f);
	EXPECT_GT(day::ValleyFog(Up(-30.0f), 23.5f, 0.5f, 0.0f), 0.3f);
	EXPECT_LT(day::ValleyFog(Up(0.0f), 6.0f, 0.5f, 1.0f), 0.5f * sunrise);
}

TEST(DaySky, TheHighCloudsComeBeforeAFront)
{
	EXPECT_FLOAT_EQ(day::CirrusBefore(60.0f), 0.0f);
	EXPECT_GT(day::CirrusBefore(20.0f), 0.9f);
	EXPECT_FLOAT_EQ(day::MackerelBefore(30.0f), 0.0f);
	EXPECT_GT(day::MackerelBefore(8.0f), 0.9f);
	EXPECT_FLOAT_EQ(day::MackerelBefore(0.0f), 0.0f);
	// The cirrus comes before the mackerel sky
	EXPECT_GT(day::CirrusBefore(26.0f), day::MackerelBefore(26.0f));
	// The fronts come about every four days, and the hours to the next one go down as the time goes
	int fronts = 0;
	float before = day::HoursToFront(0.0);
	for (int hour = 1; hour < 24 * 40; ++hour)
	{
		const float now = day::HoursToFront(hour / 24.0);
		EXPECT_GE(now, -6.01f);
		EXPECT_LE(now, 24.0f * 7.0f);
		if (now > before + 1.5f)
		{
			++fronts;
		}
		before = now;
	}
	EXPECT_GE(fronts, 8);
	EXPECT_LE(fronts, 11);
}

TEST(DaySky, AFarStormFlashesOnSomeAfternoons)
{
	int stormy = 0;
	for (int dayNumber = 0; dayNumber < 300; ++dayNumber)
	{
		const auto storm = day::FarStormOf(dayNumber + 0.75, 18.0f, 1.0f, 100.0f);
		EXPECT_GE(storm.y, 0.0f);
		EXPECT_LT(storm.y, 2.0f * day::k_Pi);
		stormy += storm.x > 0.5f ? 1 : 0;
		// None in the morning of a day with no front
		EXPECT_FLOAT_EQ(day::FarStormOf(dayNumber + 0.4, 9.0f, 1.0f, 100.0f).x, 0.0f);
	}
	EXPECT_GT(stormy, 60);
	EXPECT_LT(stormy, 150);
}

TEST(DaySky, TheRainbowNeedsRainAndALowSun)
{
	EXPECT_GT(day::RainbowStrength(0.5f, Up(20.0f), 0.3f), 0.9f);
	EXPECT_FLOAT_EQ(day::RainbowStrength(0.0f, Up(20.0f), 0.3f), 0.0f);
	EXPECT_FLOAT_EQ(day::RainbowStrength(0.5f, Up(45.0f), 0.3f), 0.0f);
	EXPECT_FLOAT_EQ(day::RainbowStrength(0.5f, Up(-2.0f), 0.3f), 0.0f);
	EXPECT_FLOAT_EQ(day::RainbowStrength(0.5f, Up(20.0f), 1.0f), 0.0f);
	// Red is outside in the primary bow and inside in the secondary bow
	EXPECT_GT(day::PrimaryBowDegrees(1.0f), day::PrimaryBowDegrees(0.0f));
	EXPECT_LT(day::SecondaryBowDegrees(1.0f), day::SecondaryBowDegrees(0.0f));
	EXPECT_GT(day::SecondaryBowDegrees(1.0f), day::PrimaryBowDegrees(1.0f));
}

TEST(DaySky, TheControlsTakeThePlaceOfTheDaysWeather)
{
	const day::Inputs inputs {.hour = 12.0f, .dayOfYear = 100, .day = 1.5, .sunHeight = Up(50.0f)};
	const day::Controls controls {.heat = 0.25f, .hoursToFront = 8.0f, .valleyFog = 0.7f, .showerRain = 0.5f, .farStorm = 0.9f};
	const auto weather = day::WeatherFor(inputs, controls);
	EXPECT_FLOAT_EQ(weather.heat, 0.25f);
	EXPECT_FLOAT_EQ(weather.valleyFog, 0.7f);
	EXPECT_FLOAT_EQ(weather.farStorm, 0.9f);
	EXPECT_GT(weather.mackerel, 0.9f);
	// A sun at 50 degrees gives no rainbow, also with rain
	EXPECT_FLOAT_EQ(weather.rainbow, 0.0f);
}

TEST(DaySky, GodRaysAreStrongestAtDawnAndDusk)
{
	const float low = day::GodRays(Up(5.0f), 0.5f);
	const float high = day::GodRays(Up(60.0f), 0.5f);
	EXPECT_GT(low, high + 1.0f);
	EXPECT_GE(day::GodRays(Up(60.0f), 0.0f), 1.0f);
}

TEST(DaySky, TheFarStormFlashesInShortPulses)
{
	int lit = 0;
	int flashes = 0;
	bool before = false;
	for (int step = 0; step < 100 * 600; ++step)
	{
		const float light = day::FarFlash(step / 100.0);
		EXPECT_GE(light, 0.0f);
		EXPECT_LE(light, 1.0f);
		const bool on = light > 0.3f;
		lit += on ? 1 : 0;
		flashes += on && !before ? 1 : 0;
		before = on;
	}
	// The flashes light the cloud for a small part of the time, and come some seconds apart
	EXPECT_LT(lit, 100 * 600 / 10);
	EXPECT_GT(flashes, 100);
}

TEST(DaySky, TheSunIsWhiteHighAndRedLow)
{
	const auto noon = day::SunDiscColour(Up(60.0f));
	const auto morning = day::SunDiscColour(Up(6.0f));
	const auto sunset = day::SunDiscColour(Up(0.5f));
	EXPECT_FLOAT_EQ(noon.x, 1.0f);
	EXPECT_GT(noon.z, 0.75f);
	// Gold: much green, less blue
	EXPECT_GT(morning.y, 0.4f);
	EXPECT_LT(morning.z, 0.4f);
	// Red: little green and almost no blue
	EXPECT_LT(sunset.y, 0.2f);
	EXPECT_LT(sunset.z, 0.02f);
}

TEST(DaySky, AnEclipseDarkensTheLandAsADusk)
{
	EXPECT_FLOAT_EQ(day::EclipseSunHeight(0.7f, 0.0f), 0.7f);
	EXPECT_FLOAT_EQ(day::EclipseSunHeight(0.7f, 1.0f), -0.15f);
	EXPECT_GT(day::EclipseSunHeight(0.7f, 0.5f), 0.4f);
	// A sun that is already lower stays as it is
	EXPECT_FLOAT_EQ(day::EclipseSunHeight(-0.3f, 1.0f), -0.3f);
}
