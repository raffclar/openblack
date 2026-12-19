/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// EXPERIMENT (not for merge): the solar eclipses on their real dates

#include <cmath>

#include <algorithm>
#include <array>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Graphics/SolarEclipse.h"

namespace eclipse = openblack::graphics::solar_eclipse;

namespace
{
/// The Julian day of a date and time of the Gregorian calendar
double JulianDay(int year, int month, int day, int hours, int minutes, int seconds)
{
	if (month <= 2)
	{
		year -= 1;
		month += 12;
	}
	const double a = std::floor(year / 100.0);
	const double b = 2.0 - a + std::floor(a / 4.0);
	const double fraction = (hours + (minutes / 60.0) + (seconds / 3600.0)) / 24.0;
	return std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + fraction + b - 1524.5;
}

/// A row of the NASA Five Millennium Canon of Solar Eclipses: the greatest eclipse in the time of the orbit (TT)
struct Row
{
	int year;
	int month;
	int day;
	int hours;
	int minutes;
	int seconds;
	eclipse::Kind kind;
	double gamma;
	double magnitude;
};

constexpr std::array k_Canon {
    Row {2023, 4, 20, 4, 17, 56, eclipse::Kind::Hybrid, -0.3952, 1.0132},
    Row {2023, 10, 14, 18, 0, 41, eclipse::Kind::Annular, 0.3753, 0.9520},
    Row {2024, 4, 8, 18, 18, 29, eclipse::Kind::Total, 0.3431, 1.0566},
    Row {2025, 3, 29, 10, 48, 36, eclipse::Kind::Partial, 1.0405, 0.9376},
    Row {2025, 9, 21, 19, 43, 4, eclipse::Kind::Partial, -1.0651, 0.8550},
    Row {2026, 2, 17, 12, 13, 5, eclipse::Kind::Annular, -0.9743, 0.9630},
    Row {2026, 8, 12, 17, 47, 6, eclipse::Kind::Total, 0.8977, 1.0386},
    Row {2027, 8, 2, 10, 7, 50, eclipse::Kind::Total, 0.1421, 1.0790},
};
} // namespace

TEST(SolarEclipse, TheDatesMatchTheCanonOfNasa)
{
	for (const auto& row : k_Canon)
	{
		const double tt = JulianDay(row.year, row.month, row.day, row.hours, row.minutes, row.seconds);
		const auto found = eclipse::Next(tt - 2.0);
		SCOPED_TRACE(testing::Message() << row.year << "-" << row.month << "-" << row.day);
		// The greatest eclipse in UT is about 69 seconds before TT, to within 3 minutes
		EXPECT_NEAR(found.greatest, tt - (69.0 / 86400.0), 3.0 / 1440.0);
		EXPECT_EQ(found.kind, row.kind);
		EXPECT_NEAR(found.gamma, row.gamma, 0.005);
		EXPECT_NEAR(found.magnitude, row.magnitude, 0.01);
	}
}

TEST(SolarEclipse, TheNextAndThePreviousEclipseFollowEachOther)
{
	const auto april = eclipse::Next(JulianDay(2024, 4, 1, 0, 0, 0));
	const auto october = eclipse::Next(april.greatest + 1.0);
	EXPECT_NEAR(october.greatest, JulianDay(2024, 10, 2, 18, 45, 0), 3.0 / 1440.0);
	EXPECT_EQ(october.kind, eclipse::Kind::Annular);
	EXPECT_EQ(eclipse::Previous(october.greatest - 1.0).lunation, april.lunation);
	// About 2.4 solar eclipses come each year: count them over 10 years
	int count = 0;
	for (int64_t k = 0; k < 124; ++k)
	{
		count += eclipse::AtLunation(k).has_value() ? 1 : 0;
	}
	EXPECT_GE(count, 20);
	EXPECT_LE(count, 28);
}

TEST(SolarEclipse, TheKindsHaveNames)
{
	for (const auto kind : {eclipse::Kind::Partial, eclipse::Kind::Annular, eclipse::Kind::Total, eclipse::Kind::Hybrid})
	{
		EXPECT_EQ(eclipse::ParseKind(eclipse::KindName(kind)), kind);
	}
	EXPECT_FALSE(eclipse::ParseKind("lunar").has_value());
}

TEST(SolarEclipse, TheDiscsShareTheirArea)
{
	constexpr double k_Pi = 3.14159265358979;
	EXPECT_DOUBLE_EQ(eclipse::DiscOverlap(1.0, 1.0, 2.5), 0.0);
	EXPECT_NEAR(eclipse::DiscOverlap(1.0, 0.5, 0.2), k_Pi * 0.25, 1e-9);
	// Two equal discs with their middles one radius apart share about 39 percent of each disc
	EXPECT_NEAR(eclipse::DiscOverlap(1.0, 1.0, 1.0) / k_Pi, 0.391, 0.001);
}

TEST(SolarEclipse, TheEyeSeesTheSunCovered)
{
	const double sun = eclipse::k_SunRadius;
	// The moon does not touch the sun
	const auto none = eclipse::LocalFor(3.0 * sun, sun, sun);
	EXPECT_DOUBLE_EQ(none.light, 1.0);
	EXPECT_DOUBLE_EQ(none.darkness, 0.0);
	// Half covered: the dark edge of the sun keeps more than half of the light
	const auto half = eclipse::LocalFor(sun, sun, sun);
	EXPECT_GT(half.light, 0.55);
	EXPECT_LT(half.darkness, 0.15);
	EXPECT_DOUBLE_EQ(half.corona, 0.0);
	// A total eclipse is dark and shows the corona
	const auto total = eclipse::LocalFor(0.0, sun, 1.05 * sun);
	EXPECT_TRUE(total.total);
	EXPECT_DOUBLE_EQ(total.light, 0.0);
	EXPECT_DOUBLE_EQ(total.darkness, 1.0);
	EXPECT_DOUBLE_EQ(total.corona, 1.0);
	// An annular eclipse keeps a ring of the sun
	const auto ring = eclipse::LocalFor(0.0, sun, 0.94 * sun);
	EXPECT_TRUE(ring.annular);
	EXPECT_GT(ring.light, 0.05);
	EXPECT_LT(ring.corona, 1e-6);
}

TEST(SolarEclipse, TheTriggerTakesTheMoonAcrossTheSun)
{
	const eclipse::Trigger total {.kind = eclipse::Kind::Total};
	const auto start = eclipse::TriggerAt(total, 0.0);
	const auto middle = eclipse::TriggerAt(total, 0.5);
	const auto end = eclipse::TriggerAt(total, 1.0);
	EXPECT_NEAR(std::hypot(start.along, start.across), 1.0 + start.moonRatio, 1e-9);
	EXPECT_NEAR(middle.along, 0.0, 1e-9);
	EXPECT_NEAR(end.along, -start.along, 1e-9);
	EXPECT_TRUE(eclipse::LocalFor(0.0, 1.0, middle.moonRatio).total);
	// A partial trigger reaches its magnitude at the middle
	const eclipse::Trigger partial {.kind = eclipse::Kind::Partial, .magnitude = 0.6};
	const auto most = eclipse::TriggerAt(partial, 0.5);
	EXPECT_NEAR(eclipse::LocalFor(std::hypot(most.along, most.across), 1.0, most.moonRatio).magnitude, 0.6, 1e-9);
	// The direction of the moon is that distance from the sun on the sky
	const glm::vec3 sun = glm::normalize(glm::vec3(0.3f, 0.4f, -0.8f));
	const auto moon = eclipse::TriggerMoonTowards(sun, most);
	const double angle = std::acos(std::clamp(static_cast<double>(glm::dot(sun, moon)), -1.0, 1.0));
	EXPECT_NEAR(angle, std::hypot(most.along, most.across) * eclipse::k_SunRadius, 2e-5);
}
