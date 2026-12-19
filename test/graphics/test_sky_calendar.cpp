/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <numbers>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Graphics/SkyCalendar.h"

namespace calendar = openblack::graphics::sky_calendar;

namespace
{
constexpr double k_Degrees = 180.0 / std::numbers::pi;

/// 2026-03-03 00:00 UTC, the day of a total eclipse of the moon (full moon at 11:38)
constexpr int64_t k_FullMoonDay = 1772496000;
/// 2026-03-19 00:00 UTC, the day of a new moon (at 01:24)
constexpr int64_t k_NewMoonDay = 1773878400;
/// 2026-03-20 00:00 UTC, the day of the March equinox (at 14:46)
constexpr int64_t k_EquinoxDay = 1773964800;
/// 2026-06-21 00:00 UTC, the day of the June solstice
constexpr int64_t k_SolsticeDay = 1782000000;

calendar::SkyTime At(int64_t day, float hour)
{
	return {.julianDay = calendar::JulianDay(day, 0, hour)};
}

float ElevationDegrees(glm::vec3 towards)
{
	return static_cast<float>(std::asin(std::clamp(towards.y, -1.0f, 1.0f)) * k_Degrees);
}

double AngleDegrees(glm::vec3 a, glm::vec3 b)
{
	return std::acos(std::clamp(static_cast<double>(glm::dot(glm::normalize(a), glm::normalize(b))), -1.0, 1.0)) * k_Degrees;
}
} // namespace

TEST(SkyCalendar, TheJulianDayCountsTheDaysOfTheComputerAndTheGame)
{
	EXPECT_DOUBLE_EQ(calendar::JulianDay(0, 0, 0.0f), calendar::k_UnixEpochJulianDay);
	// 2000-01-01 12:00 is J2000.0
	EXPECT_DOUBLE_EQ(calendar::JulianDay(946684800, 0, 12.0f), calendar::k_J2000);
	// The seconds of the day do not count: the hour of script time gives the time of the day
	EXPECT_DOUBLE_EQ(calendar::JulianDay(946684800 + 5000, 0, 12.0f), calendar::k_J2000);
	EXPECT_DOUBLE_EQ(calendar::JulianDay(946684800, 3, 12.0f), calendar::k_J2000 + 3.0);
	// Midnight at the end of a day is the start of the next day
	EXPECT_DOUBLE_EQ(calendar::JulianDay(k_EquinoxDay, 0, 24.0f), calendar::JulianDay(k_EquinoxDay, 1, 0.0f));
	EXPECT_EQ(calendar::UnixDay(calendar::JulianDay(k_EquinoxDay, 2, 17.5f)), k_EquinoxDay + (2 * 86400));
}

TEST(SkyCalendar, TheSiderealTimeIsMeeusExample12b)
{
	// 1987 April 10 at 19:21:00 universal time: 128.7378734 degrees
	EXPECT_NEAR(calendar::GreenwichSiderealDegrees(2446896.30625), 128.7378734, 1e-5);
	// The sky turns once in a sidereal day, about four minutes less than a day of the sun
	const double day = calendar::GreenwichSiderealDegrees(2446897.30625) - calendar::GreenwichSiderealDegrees(2446896.30625);
	EXPECT_NEAR(day, 0.9856, 1e-3);
}

TEST(SkyCalendar, TheSunIsMeeusExample25a)
{
	// 1992 October 13.0: the apparent longitude is 199.90895 degrees, the right ascension 198.38083 degrees and the
	// declination -7.78507 degrees
	const auto sun = calendar::SunAt(2448908.5);
	EXPECT_NEAR(sun.longitudeDegrees, 199.90895, 0.003);
	EXPECT_NEAR(sun.equatorial.rightAscension * k_Degrees, 198.38083, 0.003);
	EXPECT_NEAR(sun.equatorial.declination * k_Degrees, -7.78507, 0.003);
	EXPECT_NEAR(sun.distanceAu, 0.99766, 1e-4);
}

TEST(SkyCalendar, TheMoonIsMeeusExample47a)
{
	// 1992 April 12.0: the apparent longitude is 133.167265 degrees, the latitude -3.229126 degrees and the distance
	// 368409.7 km. The method keeps only the larger terms, so it is near to about 0.05 degrees.
	const auto moon = calendar::MoonAt(2448724.5);
	EXPECT_NEAR(moon.longitudeDegrees, 133.167265, 0.05);
	EXPECT_NEAR(moon.latitudeDegrees, -3.229126, 0.02);
	EXPECT_NEAR(moon.distanceKm, 368409.7, 150.0);
	EXPECT_NEAR(moon.equatorial.rightAscension * k_Degrees, 134.688470, 0.06);
	EXPECT_NEAR(moon.equatorial.declination * k_Degrees, 13.768368, 0.03);
}

TEST(SkyCalendar, ThePrecessionIsMeeusExample21b)
{
	// A star at 41.054063 and 49.227750 degrees for J2000.0 is at 41.547214 and 49.348483 degrees on 2028 November 13.19
	const calendar::Equatorial star {.rightAscension = 41.054063 / k_Degrees, .declination = 49.227750 / k_Degrees};
	const glm::dvec3 moved = calendar::PrecessionFromJ2000(2462088.69) * calendar::SphereDirection(star);
	EXPECT_NEAR(std::atan2(moved.y, moved.x) * k_Degrees, 41.547214, 1e-4);
	EXPECT_NEAR(std::asin(moved.z) * k_Degrees, 49.348483, 1e-4);
}

TEST(SkyCalendar, TheSunClimbsHigherInSummerThanInWinter)
{
	// At noon the sun is in the south at 90 degrees less the latitude, plus its declination
	const glm::vec3 equinox = calendar::SunTowards(At(k_EquinoxDay, 12.0f));
	EXPECT_NEAR(ElevationDegrees(equinox), 50.0f, 0.5f);
	EXPECT_LT(glm::dot(equinox, calendar::k_WorldNorth), -0.6f);
	const glm::vec3 summer = calendar::SunTowards(At(k_SolsticeDay, 12.0f));
	EXPECT_NEAR(ElevationDegrees(summer), 50.0f + 23.44f, 0.5f);
	const glm::vec3 winter = calendar::SunTowards(At(k_SolsticeDay - (182 * 86400), 12.0f));
	EXPECT_NEAR(ElevationDegrees(winter), 50.0f - 23.44f, 0.6f);
	// At the equinox the sun comes up near east at 6 and goes down near west at 18
	const glm::vec3 rise = calendar::SunTowards(At(k_EquinoxDay, 6.0f));
	EXPECT_NEAR(rise.y, 0.0f, 0.04f);
	EXPECT_GT(glm::dot(rise, calendar::k_WorldEast), 0.99f);
	const glm::vec3 set = calendar::SunTowards(At(k_EquinoxDay, 18.0f));
	EXPECT_NEAR(set.y, 0.0f, 0.04f);
	EXPECT_LT(glm::dot(set, calendar::k_WorldEast), -0.99f);
	// In summer the day is long: the sun is up at 5 and at 19
	EXPECT_GT(calendar::SunTowards(At(k_SolsticeDay, 5.0f)).y, 0.0f);
	EXPECT_GT(calendar::SunTowards(At(k_SolsticeDay, 19.0f)).y, 0.0f);
}

TEST(SkyCalendar, TheMoonIsNextToTheSunAtANewMoonAndOppositeAtAFullMoon)
{
	const auto newMoon = At(k_NewMoonDay, 1.4f);
	EXPECT_LT(AngleDegrees(calendar::MoonTowards(newMoon), calendar::SunTowards(newMoon)), 6.0);
	const double newFraction = calendar::MoonMonthFraction(newMoon.julianDay);
	EXPECT_LT(std::min(newFraction, 1.0 - newFraction), 0.003);
	EXPECT_LT(calendar::MoonLitFraction(newMoon.julianDay), 0.01);

	// The full moon of the eclipse is in the shadow of the earth: almost exactly opposite the sun from the earth's middle
	const double full = calendar::JulianDay(k_FullMoonDay, 0, 11.63f);
	const auto moon = calendar::MoonAt(full);
	const auto sun = calendar::SunAt(full);
	const double apart =
	    std::acos(glm::dot(calendar::SphereDirection(moon.equatorial), calendar::SphereDirection(sun.equatorial)));
	EXPECT_NEAR(apart * k_Degrees, 180.0, 0.6);
	EXPECT_NEAR(calendar::MoonMonthFraction(full), 0.5, 0.002);
	EXPECT_GT(calendar::MoonLitFraction(full), 0.999);

	// The moon is up all night at a full moon, and the island sees it lower than the earth's middle sees it
	const auto midnight = At(k_FullMoonDay + 86400, 0.0f);
	EXPECT_GT(calendar::MoonTowards(midnight).y, 0.5f);
	const glm::dvec3 fromIsland = calendar::MoonFromIsland(midnight);
	EXPECT_GT(glm::length(fromIsland), 350000.0);
	EXPECT_LT(glm::length(fromIsland), 410000.0);
}

TEST(SkyCalendar, TheMoonComesUpAboutFiftyMinutesLaterEachDay)
{
	const auto rise = [](int64_t day) {
		for (int step = 1; step < 24 * 120; ++step)
		{
			const float hour = static_cast<float>(step) / 120.0f;
			const float before = static_cast<float>(step - 1) / 120.0f;
			if (calendar::MoonTowards(At(day, hour)).y >= 0.0f && calendar::MoonTowards(At(day, before)).y < 0.0f)
			{
				return hour;
			}
		}
		return -1.0f;
	};
	// Days after the full moon: the moon comes up in the evening, later each day
	float sum = 0.0f;
	int count = 0;
	float last = rise(k_FullMoonDay + 86400);
	for (int day = 2; day < 6; ++day)
	{
		const float today = rise(k_FullMoonDay + (day * 86400));
		ASSERT_GT(today, 0.0f);
		sum += (today - last) * 60.0f;
		++count;
		last = today;
	}
	EXPECT_GT(sum / static_cast<float>(count), 25.0f);
	EXPECT_LT(sum / static_cast<float>(count), 80.0f);
}

TEST(SkyCalendar, TheMoonsMonthMovesOnSmoothly)
{
	// A day is about a 29.53th of a moon month; the real moon is faster near the earth and slower far from it
	const double a = calendar::MoonMonthFraction(calendar::JulianDay(k_EquinoxDay, 2, 6.0f));
	const double b = calendar::MoonMonthFraction(calendar::JulianDay(k_EquinoxDay, 3, 6.0f));
	const double day = b - a - std::floor(b - a);
	EXPECT_GT(day, 0.028);
	EXPECT_LT(day, 0.041);
	// The moon's disc is about half a degree across, as is the sun's
	EXPECT_NEAR(calendar::MoonDiameter(At(k_EquinoxDay, 0.0f)) * k_Degrees, 0.52, 0.05);
	EXPECT_NEAR(calendar::SunDiameter(calendar::JulianDay(k_EquinoxDay, 0, 0.0f)) * k_Degrees, 0.533, 0.01);
}

TEST(SkyCalendar, TheSkysSphereTurnsWithTheSiderealTime)
{
	const auto time = At(k_EquinoxDay, 12.0f);
	// The pole of the sky stands in the north at the height of the latitude
	const glm::vec3 pole = glm::transpose(calendar::WorldToCatalogue(time)) * glm::vec3(0.0f, 0.0f, 1.0f);
	EXPECT_NEAR(ElevationDegrees(pole), 40.0f, 0.2f);
	EXPECT_GT(glm::dot(pole, calendar::k_WorldNorth), 0.7f);
	// Near the equinox the sun is near a right ascension of 0 in the catalogue's frame
	const glm::vec3 sun = calendar::WorldToCatalogue(time) * calendar::SunTowards(time);
	EXPECT_GT(sun.x, 0.999f);
	EXPECT_NEAR(sun.z, 0.0f, 0.01f);
	// Polaris (2h31m49s, +89 15 51) stays near the pole all night
	const calendar::Equatorial polaris {.rightAscension = 37.9529 / k_Degrees, .declination = 89.2641 / k_Degrees};
	for (const float hour : {20.0f, 0.0f, 4.0f})
	{
		const auto night = At(k_EquinoxDay, hour);
		const glm::vec3 star =
		    glm::transpose(calendar::WorldToCatalogue(night)) * glm::vec3(calendar::SphereDirection(polaris));
		EXPECT_NEAR(ElevationDegrees(star), 40.0f, 1.0f);
	}
	// A star at the equator moves 15 degrees in each hour of the sun, and a little more
	const calendar::Equatorial equator {.rightAscension = 0.0, .declination = 0.0};
	const auto starAt = [&](float hour) {
		return glm::transpose(calendar::WorldToCatalogue(At(k_EquinoxDay, hour))) *
		       glm::vec3(calendar::SphereDirection(equator));
	};
	EXPECT_NEAR(AngleDegrees(starAt(1.0f), starAt(2.0f)), 15.04, 0.02);
}
