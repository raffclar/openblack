/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

/// EXPERIMENT (not for merge): the one clock and calendar of the real sky of the water experiment. The sun, the moon,
/// the planets and the stars all take their places from one date and time.
/// - The date is the date of the computer, as the original game's moon has it, plus the days that passed in the game.
/// - The hour of script time is the universal time at the island, which stands on the meridian of Greenwich. Thus
///   the sun is in the south near 12 of script time, but the equation of time moves it by up to 16 minutes.
/// - The formulas are the low precision methods of Jean Meeus, "Astronomical Algorithms" (2nd edition, 1998).
namespace openblack::graphics::sky_calendar
{

/// The Julian day of the start of the Unix time (1970-01-01 00:00 UTC)
inline constexpr double k_UnixEpochJulianDay = 2440587.5;
/// The Julian day of the standard epoch J2000.0 (2000-01-01 12:00)
inline constexpr double k_J2000 = 2451545.0;
inline constexpr double k_DaysPerCentury = 36525.0;
inline constexpr int64_t k_SecondsPerDay = 86400;
/// The mean radius of the earth and the astronomical unit, in kilometres
inline constexpr double k_EarthRadiusKm = 6371.0;
inline constexpr double k_AstronomicalUnitKm = 149597870.7;
/// The radii of the sun and the moon in kilometres
inline constexpr double k_SunRadiusKm = 696000.0;
inline constexpr double k_MoonRadiusKm = 1737.4;

/// A moment on the sky's clock and the place of the eye on the earth
struct SkyTime
{
	/// The Julian day of the moment (universal time)
	double julianDay {k_J2000};
	/// The latitude of the island in degrees, north is positive
	float latitudeDegrees {40.0f};
	/// The longitude of the island in degrees, east is positive
	float longitudeDegrees {0.0f};
};

/// The Julian day of an hour of script time on the date of the computer's clock, after some days of the game. The
/// whole days of `unixTime` give the date. The hour (0 to 24) gives the time of that day.
[[nodiscard]] double JulianDay(int64_t unixTime, int32_t passedDays, float scriptHour);

/// The Unix time of the start of the day of a Julian day
[[nodiscard]] int64_t UnixDay(double julianDay);

/// The number of Julian centuries from J2000.0
[[nodiscard]] double Centuries(double julianDay);

/// The Greenwich mean sidereal time as an angle in degrees, 0 to 360 (Meeus 12.4)
[[nodiscard]] double GreenwichSiderealDegrees(double julianDay);

/// The local sidereal time of the island as an angle in radians, 0 to 2 pi
[[nodiscard]] double LocalSiderealRadians(const SkyTime& time);

/// The angle between the equator and the sun's yearly path in degrees, with the nutation (Meeus 22.2)
[[nodiscard]] double ObliquityDegrees(double julianDay);

/// A place on the sky's sphere of the date: right ascension and declination in radians
struct Equatorial
{
	double rightAscension {0.0};
	double declination {0.0};
};

/// The right ascension and the declination of a point of the sun's yearly path with a longitude and a latitude in
/// degrees
[[nodiscard]] Equatorial FromEcliptic(double longitudeDegrees, double latitudeDegrees, double obliquityDegrees);

/// The unit direction of a place on the sky's sphere: x towards a right ascension of 0, y towards 6 hours and z towards
/// the north pole
[[nodiscard]] glm::dvec3 SphereDirection(const Equatorial& place);

/// The place of the sun as the earth sees it, to about 0.01 degrees (Meeus chapter 25)
struct SunPlace
{
	/// The apparent longitude on the sun's yearly path, in degrees, 0 to 360
	double longitudeDegrees {0.0};
	/// The distance from the earth in astronomical units
	double distanceAu {1.0};
	Equatorial equatorial;
};
[[nodiscard]] SunPlace SunAt(double julianDay);

/// The place of the moon as the middle of the earth sees it, to about 0.05 degrees (Meeus chapter 47, the larger
/// terms)
struct MoonPlace
{
	/// The apparent longitude and latitude on the sun's yearly path, in degrees
	double longitudeDegrees {0.0};
	double latitudeDegrees {0.0};
	/// The distance between the middles of the earth and the moon, in kilometres
	double distanceKm {385000.0};
	Equatorial equatorial;
};
[[nodiscard]] MoonPlace MoonAt(double julianDay);

/// The moon's place on the sky's sphere of the date as the island sees it, in kilometres from the island. The island
/// is one earth radius from the earth's middle, so the moon is up to one degree lower than the middle of the earth
/// sees it.
[[nodiscard]] glm::dvec3 MoonFromIsland(const SkyTime& time);

/// The turn of the sky's sphere from the standard epoch J2000.0 to the date (precession, Meeus 21.2 and 21.4). The
/// star catalogue gives the places for J2000.0.
[[nodiscard]] glm::dmat3 PrecessionFromJ2000(double julianDay);

/// The directions of the world: north points away from the noon sun, and east is on the right of north
inline constexpr glm::vec3 k_WorldNorth {0.70710678f, 0.0f, 0.70710678f};
inline constexpr glm::vec3 k_WorldEast {0.70710678f, 0.0f, -0.70710678f};

/// The direction in the world from the island towards a direction of the sky's sphere of the date
[[nodiscard]] glm::vec3 WorldTowards(const SkyTime& time, glm::dvec3 sphereDirection);

/// The turn from the world's frame to the frame of the star catalogue (J2000.0) at a moment. The result has x towards
/// a right ascension of 0, y towards 6 hours and z towards the north pole of the sky.
[[nodiscard]] glm::mat3 WorldToCatalogue(const SkyTime& time);

/// The direction from the island towards the sun and the moon at a moment
[[nodiscard]] glm::vec3 SunTowards(const SkyTime& time);
[[nodiscard]] glm::vec3 MoonTowards(const SkyTime& time);

/// How far through its month the moon is, 0 at a new moon and 0.5 at a full moon, from the angle between the moon and
/// the sun along the sun's yearly path
[[nodiscard]] double MoonMonthFraction(double julianDay);

/// The part of the moon's disc that the sun lights, 0 to 1, from the angle between the sun and the moon as the earth
/// sees them (Meeus 48.1 and 48.2)
[[nodiscard]] double MoonLitFraction(double julianDay);

/// The angle across the moon's disc and the sun's disc as the island sees them, in radians
[[nodiscard]] double MoonDiameter(const SkyTime& time);
[[nodiscard]] double SunDiameter(double julianDay);

} // namespace openblack::graphics::sky_calendar
