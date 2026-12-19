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
#include <set>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Graphics/NightSky.h"
#include "Graphics/SkyCalendar.h"

namespace night = openblack::graphics::night_sky;
namespace calendar = openblack::graphics::sky_calendar;

namespace
{
constexpr double k_Degrees = 180.0 / std::numbers::pi;

/// The Julian day of a date and an hour of universal time
double Day(int year, int month, int day, double hour = 0.0)
{
	// Meeus 7.1, for dates of the Gregorian calendar
	if (month <= 2)
	{
		year -= 1;
		month += 12;
	}
	const int a = year / 100;
	const int b = 2 - a + (a / 4);
	return std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + b - 1524.5 + (hour / 24.0);
}

const night::PlanetView& Find(const std::array<night::PlanetView, night::k_PlanetCount>& planets, night::Planet planet)
{
	return planets.at(static_cast<size_t>(planet));
}
} // namespace

TEST(NightSky, TheDatesOfTheTestsAreRight)
{
	EXPECT_DOUBLE_EQ(Day(2000, 1, 1, 12.0), calendar::k_J2000);
	EXPECT_DOUBLE_EQ(Day(1987, 4, 10, 19.35), 2446896.30625);
}

TEST(NightSky, ThePlanetsAreAtTheirRealPlaces)
{
	// Jupiter was opposite the sun on 2026-01-10, at magnitude -2.7
	const auto jupiter = Find(night::PlanetsAt(Day(2026, 1, 10, 12.0)), night::Planet::Jupiter);
	EXPECT_GT(jupiter.elongationDegrees, 178.0);
	EXPECT_NEAR(jupiter.magnitude, -2.7, 0.2);
	// Mars was opposite the sun on 2025-01-16, at magnitude -1.4
	const auto mars = Find(night::PlanetsAt(Day(2025, 1, 16)), night::Planet::Mars);
	EXPECT_GT(mars.elongationDegrees, 175.0);
	EXPECT_NEAR(mars.magnitude, -1.4, 0.3);
	// Venus was at its greatest angle from the sun, 47.2 degrees, on 2025-01-10
	const auto venus = Find(night::PlanetsAt(Day(2025, 1, 10)), night::Planet::Venus);
	EXPECT_NEAR(venus.elongationDegrees, 47.2, 0.5);
	EXPECT_LT(venus.magnitude, -4.2);
	// Saturn was opposite the sun on 2025-09-21, with its rings almost edge on
	const auto saturn = Find(night::PlanetsAt(Day(2025, 9, 21)), night::Planet::Saturn);
	EXPECT_GT(saturn.elongationDegrees, 177.0);
	EXPECT_NEAR(saturn.magnitude, 0.6, 0.4);
	// Mercury and Venus never go far from the sun; all planets stay near the ecliptic
	const glm::dvec3 pole = night::EclipticPole();
	for (int step = 0; step < 73; ++step)
	{
		const double day = Day(2026, 1, 1) + (step * 5.0);
		const auto planets = night::PlanetsAt(day);
		EXPECT_LT(Find(planets, night::Planet::Mercury).elongationDegrees, 28.5);
		EXPECT_LT(Find(planets, night::Planet::Venus).elongationDegrees, 47.9);
		for (const auto& planet : planets)
		{
			EXPECT_LT(std::abs(std::asin(glm::dot(planet.direction, pole)) * k_Degrees), 8.0);
			EXPECT_NEAR(glm::length(planet.direction), 1.0, 1e-9);
		}
	}
}

TEST(NightSky, TheEclipsesOfTheMoonAreOnTheirRealDates)
{
	const auto eclipses = night::FindLunarEclipses(Day(2026, 1, 1), Day(2027, 1, 1));
	ASSERT_EQ(eclipses.size(), 2u);
	// The total eclipse of 2026-03-03, greatest at 11:34 with an umbral magnitude of 1.15
	EXPECT_EQ(eclipses[0].type, night::LunarEclipseType::Total);
	EXPECT_NEAR(eclipses[0].greatestJulianDay, Day(2026, 3, 3, 11.0 + (34.0 / 60.0)), 40.0 / 1440.0);
	EXPECT_NEAR(eclipses[0].umbralMagnitude, 1.15, 0.1);
	// The partial eclipse of 2026-08-28, greatest at 04:13 with an umbral magnitude of 0.93
	EXPECT_EQ(eclipses[1].type, night::LunarEclipseType::Partial);
	EXPECT_NEAR(eclipses[1].greatestJulianDay, Day(2026, 8, 28, 4.0 + (13.0 / 60.0)), 40.0 / 1440.0);
	EXPECT_NEAR(eclipses[1].umbralMagnitude, 0.93, 0.1);

	// In the totality the moon is dark copper red; out of the shadow it is all lit
	const auto total = night::EarthShadowAt(eclipses[0].greatestJulianDay);
	EXPECT_LT(night::EclipsedMoonLight(total), 0.01);
	EXPECT_NEAR(night::EclipsedMoonLight(night::EarthShadowAt(Day(2026, 3, 10))), 1.0, 1e-9);
	// The radii of the shadow at the moon's distance
	EXPECT_NEAR(total.umbraRadius * k_Degrees, 0.7, 0.07);
	EXPECT_NEAR(total.penumbraRadius * k_Degrees, 1.25, 0.08);
}

TEST(NightSky, TheShadowDimsTheMoonStepByStep)
{
	EXPECT_DOUBLE_EQ(night::ShadowLight(0.0, 0.7, 1.2), night::k_UmbraLight);
	EXPECT_DOUBLE_EQ(night::ShadowLight(1.3, 0.7, 1.2), 1.0);
	EXPECT_NEAR(night::ShadowLight(0.95, 0.7, 1.2), 0.5, 1e-9);
	double last = 0.0;
	for (int step = 0; step <= 10; ++step)
	{
		const double x = 0.7 + (step * 0.05);
		const double light = night::ShadowLight(x, 0.7, 1.2);
		EXPECT_GE(light, last);
		last = light;
	}
	// The debug eclipse goes from no shadow through the totality and back
	ASSERT_TRUE(night::TriggeredShadow(0.0).has_value());
	EXPECT_FALSE(night::TriggeredShadow(0.0)->InShadow());
	EXPECT_GT(night::TriggeredShadow(60.0)->umbralMagnitude, 1.0);
	EXPECT_LT(night::EclipsedMoonLight(*night::TriggeredShadow(60.0)), 0.01);
	EXPECT_GT(night::EclipsedMoonLight(*night::TriggeredShadow(30.0)), night::EclipsedMoonLight(*night::TriggeredShadow(45.0)));
	EXPECT_FALSE(night::TriggeredShadow(121.0).has_value());
	EXPECT_FALSE(night::TriggeredShadow(-1.0).has_value());
}

TEST(NightSky, TheAutumnFullMoonsHaveTheirNames)
{
	// 2026: the full moon of 26 September is the harvest moon, and the full moon of 26 October is the hunter's moon
	EXPECT_EQ(night::NameOfFullMoon(Day(2026, 9, 26, 16.8)), night::FullMoonName::Harvest);
	EXPECT_EQ(night::NameOfFullMoon(Day(2026, 10, 26, 4.2)), night::FullMoonName::Hunters);
	EXPECT_EQ(night::NameOfFullMoon(Day(2026, 3, 3)), night::FullMoonName::None);
	EXPECT_NEAR(night::NearestFullMoon(Day(2026, 10, 20)), Day(2026, 10, 26, 4.2), 0.05);
	// The moon looks larger near the horizon
	EXPECT_FLOAT_EQ(night::MoonIllusionScale(1.0f), 1.0f);
	EXPECT_FLOAT_EQ(night::MoonIllusionScale(0.0f), night::k_HorizonMoonScale);
	EXPECT_GT(night::MoonIllusionScale(0.1f), night::MoonIllusionScale(0.2f));
}

TEST(NightSky, TheShowersComeOnTheirRealDates)
{
	const auto* perseids = night::FindShower("PER");
	ASSERT_NE(perseids, nullptr);
	// The Perseids are at their peak near 12 August and gone in October
	const double peak = night::SolarLongitudeJ2000(Day(2026, 8, 12, 20.0));
	EXPECT_NEAR(peak, 140.0, 0.5);
	EXPECT_NEAR(night::ShowerZhr(*perseids, peak), 100.0, 15.0);
	EXPECT_LT(night::ShowerZhr(*perseids, night::SolarLongitudeJ2000(Day(2026, 8, 1))), 30.0);
	EXPECT_EQ(night::ShowerZhr(*perseids, night::SolarLongitudeJ2000(Day(2026, 10, 1))), 0.0);
	// The Geminids in December
	EXPECT_GT(night::ShowerZhr(*night::FindShower("GEM"), night::SolarLongitudeJ2000(Day(2026, 12, 14, 6.0))), 100.0);
	// The radiant of the Perseids is in Perseus, high in the north
	const glm::dvec3 radiant = night::ShowerRadiant(*perseids, 140.0);
	EXPECT_NEAR(std::asin(radiant.z) * k_Degrees, 58.0, 0.1);
	// A person sees fewer meteors when the radiant is low and the sky is bright
	EXPECT_DOUBLE_EQ(night::ObservedHourlyRate(100.0, 1.0, 2.2, 6.5), 100.0);
	EXPECT_NEAR(night::ObservedHourlyRate(100.0, 0.5, 2.2, 6.5), 50.0, 1e-9);
	EXPECT_LT(night::ObservedHourlyRate(100.0, 1.0, 2.2, 4.5), 25.0);
	EXPECT_EQ(night::ObservedHourlyRate(100.0, -0.1, 2.2, 6.5), 0.0);
}

TEST(NightSky, TheMeteorsComeAtTheirRateAndAreAlwaysTheSame)
{
	night::MeteorSkyInput input {.julianDay = Day(2026, 3, 20), .limitingMagnitude = 6.5, .burstZhr = 0.0, .dark = true};
	const double rate = night::MeteorRate(input);
	EXPECT_NEAR(rate, night::k_SporadicHourlyRate, 1e-9);
	// Count the meteors that start in ten hours. The shortest meteor shows for 0.15 seconds, so look each 0.1 seconds.
	constexpr double k_Hours = 10.0;
	std::set<double> starts;
	for (int step = 0; step < static_cast<int>(k_Hours * 36000.0); ++step)
	{
		const double t = step * 0.1;
		for (const auto& meteor : night::MeteorsAt(t, input))
		{
			starts.insert(meteor.startSeconds);
			// Each meteor starts over the horizon and is a short line
			EXPECT_GT(meteor.start.y, 0.1f);
			EXPECT_NEAR(glm::length(meteor.start), 1.0f, 1e-4f);
			EXPECT_LT(std::acos(std::clamp(glm::dot(meteor.start, meteor.end), -1.0f, 1.0f)), 0.5f);
			EXPECT_LE(meteor.magnitude, 6.5);
			EXPECT_GE(meteor.seconds, 0.15);
		}
	}
	EXPECT_GT(static_cast<double>(starts.size()), rate * k_Hours * 0.75);
	EXPECT_LT(static_cast<double>(starts.size()), rate * k_Hours * 1.25);
	// The same time gives the same meteors
	const auto a = night::MeteorsAt(3000.0, input);
	const auto b = night::MeteorsAt(3000.0, input);
	ASSERT_EQ(a.size(), b.size());
	for (size_t i = 0; i < a.size(); ++i)
	{
		EXPECT_EQ(a[i].startSeconds, b[i].startSeconds);
	}
	// By day no meteor shows; a burst brings many
	input.dark = false;
	EXPECT_TRUE(night::MeteorsAt(3000.0, input).empty());
	input.dark = true;
	input.burstZhr = 3000.0;
	EXPECT_GT(night::MeteorRate(input), 1000.0);
}

TEST(NightSky, AMeteorGrowsThenGoesOut)
{
	const night::Meteor meteor {.startSeconds = 10.0, .seconds = 1.0, .magnitude = 0.0};
	EXPECT_FALSE(night::MeteorMagnitudeAt(meteor, 9.9).has_value());
	EXPECT_FALSE(night::MeteorMagnitudeAt(meteor, 11.1).has_value());
	EXPECT_NEAR(*night::MeteorMagnitudeAt(meteor, 10.0 + (2.0 / 3.0)), 0.0, 1e-9);
	EXPECT_GT(*night::MeteorMagnitudeAt(meteor, 10.2), *night::MeteorMagnitudeAt(meteor, 10.5));
	// Slow meteors are orange, fast meteors are white-green
	EXPECT_GT(night::MeteorColour(20.0).r, night::MeteorColour(20.0).b + 0.3f);
	EXPECT_GT(night::MeteorColour(70.0).g, night::MeteorColour(70.0).r);
}

TEST(NightSky, SatellitesShowOnlyWhileTheSunLightsThem)
{
	const glm::dvec3 overhead {0.0, calendar::k_EarthRadiusKm + 550.0, 0.0};
	const auto sunDown = [](double degrees) {
		const double r = degrees / k_Degrees;
		return glm::dvec3(std::cos(r), -std::sin(r), 0.0);
	};
	// The earth's shadow covers a satellite 550 km over the island once the sun is about 23 degrees down
	EXPECT_TRUE(night::Sunlit(overhead, sunDown(10.0)));
	EXPECT_TRUE(night::Sunlit(overhead, sunDown(20.0)));
	EXPECT_FALSE(night::Sunlit(overhead, sunDown(30.0)));
	EXPECT_FALSE(night::Sunlit(overhead, sunDown(90.0)));
	// After dusk some cross the sky; at midnight in winter almost none is lit
	int dusk = 0;
	int midnight = 0;
	for (int step = 0; step < 1440; ++step)
	{
		const double t = step * 10.0;
		for (const auto& look : night::SatellitesAt(t, glm::vec3(sunDown(12.0))))
		{
			dusk += look.magnitude.has_value() ? 1 : 0;
		}
		for (const auto& look : night::SatellitesAt(t, glm::vec3(sunDown(70.0))))
		{
			midnight += look.magnitude.has_value() ? 1 : 0;
		}
	}
	EXPECT_GT(dusk, 50);
	EXPECT_LT(midnight, dusk / 5);
}

TEST(NightSky, TheFaintLightsHaveTheirShapes)
{
	// The zodiacal light is bright near the sun and narrow far from it; the gegenschein shows opposite the sun
	EXPECT_GT(night::ZodiacalLight(30.0f, 0.0f), night::ZodiacalLight(60.0f, 0.0f));
	EXPECT_GT(night::ZodiacalLight(30.0f, 0.0f), 4.0f * night::ZodiacalLight(30.0f, 25.0f));
	EXPECT_GT(night::ZodiacalLight(180.0f, 0.0f), night::ZodiacalLight(150.0f, 0.0f));
	// The halo has a sharp inside edge at 22 degrees and a soft outside
	EXPECT_LT(night::HaloRing(21.0f), 1e-6f);
	EXPECT_NEAR(night::HaloRing(22.2f), 1.0f, 1e-6f);
	EXPECT_GT(night::HaloRing(24.0f), night::HaloRing(30.0f));
	// The corona's first dark ring is nearer for blue light than for red light, so its rings are blue inside and red
	// outside
	const auto firstDark = [](float wavelength) {
		float last = night::CoronaRing(0.01f, wavelength, 10.0f);
		for (int step = 2; step < 1000; ++step)
		{
			const float degrees = static_cast<float>(step) * 0.01f;
			const float now = night::CoronaRing(degrees, wavelength, 10.0f);
			if (now > last)
			{
				return degrees;
			}
			last = now;
		}
		return 0.0f;
	};
	EXPECT_NEAR(night::CoronaRing(0.0f, 0.55f, 10.0f), 1.0f, 1e-6f);
	EXPECT_LT(firstDark(0.45f), firstDark(0.65f));
	EXPECT_NEAR(firstDark(0.55f), 1.92f, 0.1f);
}

TEST(NightSky, TheNightsToShowHaveTheirEvents)
{
	const auto at = [](int64_t date, float hour) {
		return calendar::SkyTime {.julianDay = calendar::JulianDay(date, 0, hour)};
	};
	const auto showcases = night::Showcases();
	ASSERT_GE(showcases.size(), 6u);
	EXPECT_EQ(showcases[0].unixDay, 0);

	// The total eclipse of 2029: the moon is deep in the umbra and high over the island
	const auto eclipse = at(showcases[1].unixDay, showcases[1].hour);
	EXPECT_GT(night::EarthShadowAt(eclipse.julianDay).umbralMagnitude, 1.0);
	EXPECT_GT(calendar::MoonTowards(eclipse).y, 0.5f);

	// The partial eclipse of 2026-08-28: the moon is in the umbra and over the horizon
	const auto partial = at(showcases[2].unixDay, showcases[2].hour);
	EXPECT_GT(night::EarthShadowAt(partial.julianDay).umbralMagnitude, 0.5);
	EXPECT_GT(calendar::MoonTowards(partial).y, 0.0f);

	// The Perseids: the radiant is up, the sky is dark and the moon is down
	const auto perseids = at(showcases[3].unixDay, showcases[3].hour);
	EXPECT_LT(calendar::SunTowards(perseids).y, -0.3f);
	EXPECT_LT(calendar::MoonTowards(perseids).y, 0.0f);

	// The hunter's moon has just come up, and the sun has gone down
	const auto hunters = at(showcases[4].unixDay, showcases[4].hour);
	EXPECT_EQ(night::NameOfFullMoon(hunters.julianDay), night::FullMoonName::Hunters);
	EXPECT_GT(calendar::MoonTowards(hunters).y, 0.0f);
	EXPECT_LT(calendar::MoonTowards(hunters).y, 0.2f);
	EXPECT_LT(calendar::SunTowards(hunters).y, 0.0f);
}
