/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SkyCalendar.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <numbers>

#include <glm/geometric.hpp>

namespace calendar = openblack::graphics::sky_calendar;

namespace
{
constexpr double k_Radians = std::numbers::pi / 180.0;
constexpr double k_Degrees = 180.0 / std::numbers::pi;
constexpr double k_ArcSeconds = 1.0 / 3600.0;

[[nodiscard]] double WrapDegrees(double degrees)
{
	const double wrapped = std::fmod(degrees, 360.0);
	return wrapped < 0.0 ? wrapped + 360.0 : wrapped;
}

/// The longitude of the moon's rising node in degrees, which gives the larger nutation terms
[[nodiscard]] double NodeDegrees(double t)
{
	return 125.04452 - (1934.136261 * t);
}

/// The nutation in longitude in degrees, from its two largest terms
[[nodiscard]] double NutationDegrees(double t)
{
	const double node = NodeDegrees(t) * k_Radians;
	const double sunMean = (280.4665 + (36000.7698 * t)) * k_Radians;
	return ((-17.20 * std::sin(node)) - (1.32 * std::sin(2.0 * sunMean))) * k_ArcSeconds;
}

/// A periodic term of the moon (Meeus table 47.A and 47.B): the multiples of D, M, M' and F and the size of the term
struct MoonTerm
{
	int d;
	int m;
	int mPrime;
	int f;
	double size;
};

// The longitude (sine, millionths of a degree) and the distance (cosine, metres) terms of table 47.A
constexpr std::array<MoonTerm, 30> k_LongitudeTerms {{
    {0, 0, 1, 0, 6288774}, {2, 0, -1, 0, 1274027}, {2, 0, 0, 0, 658314},  {0, 0, 2, 0, 213618}, {0, 1, 0, 0, -185116},
    {0, 0, 0, 2, -114332}, {2, 0, -2, 0, 58793},   {2, -1, -1, 0, 57066}, {2, 0, 1, 0, 53322},  {2, -1, 0, 0, 45758},
    {0, 1, -1, 0, -40923}, {1, 0, 0, 0, -34720},   {0, 1, 1, 0, -30383},  {2, 0, 0, -2, 15327}, {0, 0, 1, 2, -12528},
    {0, 0, 1, -2, 10980},  {4, 0, -1, 0, 10675},   {0, 0, 3, 0, 10034},   {4, 0, -2, 0, 8548},  {2, 1, -1, 0, -7888},
    {2, 1, 0, 0, -6766},   {1, 0, -1, 0, -5163},   {1, 1, 0, 0, 4987},    {2, -1, 1, 0, 4036},  {2, 0, 2, 0, 3994},
    {4, 0, 0, 0, 3861},    {2, 0, -3, 0, 3665},    {0, 1, -2, 0, -2689},  {2, 0, -1, 2, -2602}, {2, -1, -2, 0, 2390},
}};
constexpr std::array<MoonTerm, 26> k_DistanceTerms {{
    {0, 0, 1, 0, -20905355}, {2, 0, -1, 0, -3699111}, {2, 0, 0, 0, -2955968},  {0, 0, 2, 0, -569925}, {0, 1, 0, 0, 48888},
    {0, 0, 0, 2, -3149},     {2, 0, -2, 0, 246158},   {2, -1, -1, 0, -152138}, {2, 0, 1, 0, -170733}, {2, -1, 0, 0, -204586},
    {0, 1, -1, 0, -129620},  {1, 0, 0, 0, 108743},    {0, 1, 1, 0, 104755},    {2, 0, 0, -2, 10321},  {0, 0, 1, -2, 79661},
    {4, 0, -1, 0, -34782},   {0, 0, 3, 0, -23210},    {4, 0, -2, 0, -21636},   {2, 1, -1, 0, 24208},  {2, 1, 0, 0, 30824},
    {1, 0, -1, 0, -8379},    {1, 1, 0, 0, -16675},    {2, -1, 1, 0, -12831},   {2, 0, 2, 0, -10445},  {4, 0, 0, 0, -11650},
    {2, 0, -3, 0, 14403},
}};
// The latitude terms (sine, millionths of a degree) of table 47.B
constexpr std::array<MoonTerm, 30> k_LatitudeTerms {{
    {0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602},  {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237}, {2, 0, -1, 1, 55413},
    {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573},   {0, 0, 2, 1, 17198},   {2, 0, 1, -1, 9266},   {0, 0, 2, -1, 8822},
    {2, -1, 0, -1, 8216},  {2, 0, -2, -1, 4324},  {2, 0, 1, 1, 4200},    {2, 1, 0, -1, -3359},  {2, -1, -1, 1, 2463},
    {2, -1, 0, 1, 2211},   {2, -1, -1, -1, 2065}, {0, 1, -1, -1, -1870}, {4, 0, -1, -1, 1828},  {0, 1, 0, 1, -1794},
    {0, 0, 0, 3, -1749},   {0, 1, -1, 1, -1565},  {1, 0, 0, 1, -1491},   {0, 1, 1, 1, -1475},   {0, 1, 1, -1, -1410},
    {0, 1, 0, -1, -1344},  {1, 0, 0, -1, -1335},  {0, 0, 3, 1, 1107},    {4, 0, 0, -1, 1021},   {4, 0, -1, 1, 833},
}};

/// The fundamental angles of the moon's theory, in radians
struct MoonAngles
{
	double meanLongitude;
	double elongation;
	double sunAnomaly;
	double moonAnomaly;
	double fromNode;
	double eccentricity;
};

[[nodiscard]] MoonAngles MoonAnglesAt(double t)
{
	return {
	    .meanLongitude = WrapDegrees(218.3164477 + (481267.88123421 * t)) * k_Radians,
	    .elongation = WrapDegrees(297.8501921 + (445267.1114034 * t)) * k_Radians,
	    .sunAnomaly = WrapDegrees(357.5291092 + (35999.0502909 * t)) * k_Radians,
	    .moonAnomaly = WrapDegrees(134.9633964 + (477198.8675055 * t)) * k_Radians,
	    .fromNode = WrapDegrees(93.2720950 + (483202.0175233 * t)) * k_Radians,
	    .eccentricity = 1.0 - (0.002516 * t) - (0.0000074 * t * t),
	};
}

/// The argument of a term and the factor that the earth's changing orbit gives the terms with the sun's anomaly
[[nodiscard]] double TermArgument(const MoonTerm& term, const MoonAngles& angles)
{
	return (term.d * angles.elongation) + (term.m * angles.sunAnomaly) + (term.mPrime * angles.moonAnomaly) +
	       (term.f * angles.fromNode);
}

[[nodiscard]] double TermFactor(const MoonTerm& term, const MoonAngles& angles)
{
	const int m = std::abs(term.m);
	return m == 0 ? 1.0 : (m == 1 ? angles.eccentricity : angles.eccentricity * angles.eccentricity);
}

/// A turn about one axis of the sky's sphere, as a turn of the frame (Meeus's rotation of the coordinates)
[[nodiscard]] glm::dmat3 TurnAboutZ(double angle)
{
	const double c = std::cos(angle);
	const double s = std::sin(angle);
	// glm matrices take their columns first
	return {c, -s, 0.0, s, c, 0.0, 0.0, 0.0, 1.0};
}

[[nodiscard]] glm::dmat3 TurnAboutY(double angle)
{
	const double c = std::cos(angle);
	const double s = std::sin(angle);
	return {c, 0.0, s, 0.0, 1.0, 0.0, -s, 0.0, c};
}

/// The direction in the world towards a body from its hour angle west of the south and its declination, in radians
[[nodiscard]] glm::dvec3 FromHourAngle(double hourAngle, double declination, double latitude)
{
	const double east = -std::cos(declination) * std::sin(hourAngle);
	const double north =
	    (std::cos(latitude) * std::sin(declination)) - (std::sin(latitude) * std::cos(declination) * std::cos(hourAngle));
	const double up =
	    (std::sin(latitude) * std::sin(declination)) + (std::cos(latitude) * std::cos(declination) * std::cos(hourAngle));
	return (east * glm::dvec3(calendar::k_WorldEast)) + (north * glm::dvec3(calendar::k_WorldNorth)) + glm::dvec3(0.0, up, 0.0);
}

/// The columns of the result are the axes of the sky's sphere of the date in the world's frame
[[nodiscard]] glm::dmat3 SphereToWorld(const calendar::SkyTime& time)
{
	const double sidereal = calendar::LocalSiderealRadians(time);
	const double latitude = time.latitudeDegrees * k_Radians;
	return {FromHourAngle(sidereal, 0.0, latitude), FromHourAngle(sidereal - (std::numbers::pi * 0.5), 0.0, latitude),
	        FromHourAngle(0.0, std::numbers::pi * 0.5, latitude)};
}
} // namespace

double calendar::JulianDay(int64_t unixTime, int32_t passedDays, float scriptHour)
{
	const int64_t wholeDays = (unixTime / k_SecondsPerDay) + passedDays;
	const double hour = std::clamp(static_cast<double>(scriptHour), 0.0, 24.0);
	return k_UnixEpochJulianDay + static_cast<double>(wholeDays) + (hour / 24.0);
}

int64_t calendar::UnixDay(double julianDay)
{
	return static_cast<int64_t>(std::floor(julianDay - k_UnixEpochJulianDay)) * k_SecondsPerDay;
}

double calendar::Centuries(double julianDay)
{
	return (julianDay - k_J2000) / k_DaysPerCentury;
}

double calendar::GreenwichSiderealDegrees(double julianDay)
{
	const double t = Centuries(julianDay);
	return WrapDegrees(280.46061837 + (360.98564736629 * (julianDay - k_J2000)) + (0.000387933 * t * t) -
	                   (t * t * t / 38710000.0));
}

double calendar::LocalSiderealRadians(const SkyTime& time)
{
	return WrapDegrees(GreenwichSiderealDegrees(time.julianDay) + time.longitudeDegrees) * k_Radians;
}

double calendar::ObliquityDegrees(double julianDay)
{
	const double t = Centuries(julianDay);
	const double mean = 23.0 + (26.0 / 60.0) + ((21.448 - (46.8150 * t) - (0.00059 * t * t) + (0.001813 * t * t * t)) / 3600.0);
	return mean + (0.00256 * std::cos(NodeDegrees(t) * k_Radians));
}

calendar::Equatorial calendar::FromEcliptic(double longitudeDegrees, double latitudeDegrees, double obliquityDegrees)
{
	const double lambda = longitudeDegrees * k_Radians;
	const double beta = latitudeDegrees * k_Radians;
	const double epsilon = obliquityDegrees * k_Radians;
	const double rightAscension =
	    std::atan2((std::sin(lambda) * std::cos(epsilon)) - (std::tan(beta) * std::sin(epsilon)), std::cos(lambda));
	const double declination =
	    std::asin((std::sin(beta) * std::cos(epsilon)) + (std::cos(beta) * std::sin(epsilon) * std::sin(lambda)));
	return {.rightAscension = rightAscension < 0.0 ? rightAscension + (2.0 * std::numbers::pi) : rightAscension,
	        .declination = declination};
}

glm::dvec3 calendar::SphereDirection(const Equatorial& place)
{
	const double c = std::cos(place.declination);
	return {c * std::cos(place.rightAscension), c * std::sin(place.rightAscension), std::sin(place.declination)};
}

calendar::SunPlace calendar::SunAt(double julianDay)
{
	const double t = Centuries(julianDay);
	const double meanLongitude = 280.46646 + (36000.76983 * t) + (0.0003032 * t * t);
	const double anomaly = (357.52911 + (35999.05029 * t) - (0.0001537 * t * t)) * k_Radians;
	const double eccentricity = 0.016708634 - (0.000042037 * t) - (0.0000001267 * t * t);
	const double centre = ((1.914602 - (0.004817 * t) - (0.000014 * t * t)) * std::sin(anomaly)) +
	                      ((0.019993 - (0.000101 * t)) * std::sin(2.0 * anomaly)) + (0.000289 * std::sin(3.0 * anomaly));
	const double trueLongitude = meanLongitude + centre;
	const double trueAnomaly = anomaly + (centre * k_Radians);
	const double distance =
	    1.000001018 * (1.0 - (eccentricity * eccentricity)) / (1.0 + (eccentricity * std::cos(trueAnomaly)));
	// The aberration and the nutation give the place that the eye sees
	const double apparent = WrapDegrees(trueLongitude - 0.00569 - (0.00478 * std::sin(NodeDegrees(t) * k_Radians)));
	return {.longitudeDegrees = apparent,
	        .distanceAu = distance,
	        .equatorial = FromEcliptic(apparent, 0.0, ObliquityDegrees(julianDay))};
}

calendar::MoonPlace calendar::MoonAt(double julianDay)
{
	const double t = Centuries(julianDay);
	const MoonAngles angles = MoonAnglesAt(t);
	double longitude = 0.0;
	double distance = 0.0;
	double latitude = 0.0;
	for (const auto& term : k_LongitudeTerms)
	{
		longitude += term.size * TermFactor(term, angles) * std::sin(TermArgument(term, angles));
	}
	for (const auto& term : k_DistanceTerms)
	{
		distance += term.size * TermFactor(term, angles) * std::cos(TermArgument(term, angles));
	}
	for (const auto& term : k_LatitudeTerms)
	{
		latitude += term.size * TermFactor(term, angles) * std::sin(TermArgument(term, angles));
	}
	// The terms of Venus, Jupiter and the earth's flattening
	const double a1 = (119.75 + (131.849 * t)) * k_Radians;
	const double a2 = (53.09 + (479264.290 * t)) * k_Radians;
	const double a3 = (313.45 + (481266.484 * t)) * k_Radians;
	const double l = angles.meanLongitude;
	const double f = angles.fromNode;
	const double mPrime = angles.moonAnomaly;
	longitude += (3958.0 * std::sin(a1)) + (1962.0 * std::sin(l - f)) + (318.0 * std::sin(a2));
	latitude += (-2235.0 * std::sin(l)) + (382.0 * std::sin(a3)) + (175.0 * std::sin(a1 - f)) + (175.0 * std::sin(a1 + f)) +
	            (127.0 * std::sin(l - mPrime)) - (115.0 * std::sin(l + mPrime));

	const double apparent = WrapDegrees((l * k_Degrees) + (longitude / 1e6) + NutationDegrees(t));
	const double beta = latitude / 1e6;
	return {.longitudeDegrees = apparent,
	        .latitudeDegrees = beta,
	        .distanceKm = 385000.56 + (distance / 1000.0),
	        .equatorial = FromEcliptic(apparent, beta, ObliquityDegrees(julianDay))};
}

glm::dvec3 calendar::MoonFromIsland(const SkyTime& time)
{
	const MoonPlace moon = MoonAt(time.julianDay);
	const double latitude = time.latitudeDegrees * k_Radians;
	const double sidereal = LocalSiderealRadians(time);
	const glm::dvec3 island = k_EarthRadiusKm * glm::dvec3(std::cos(latitude) * std::cos(sidereal),
	                                                       std::cos(latitude) * std::sin(sidereal), std::sin(latitude));
	return (SphereDirection(moon.equatorial) * moon.distanceKm) - island;
}

glm::dmat3 calendar::PrecessionFromJ2000(double julianDay)
{
	const double t = Centuries(julianDay);
	const double zeta = ((2306.2181 * t) + (0.30188 * t * t) + (0.017998 * t * t * t)) * k_ArcSeconds * k_Radians;
	const double z = ((2306.2181 * t) + (1.09468 * t * t) + (0.018203 * t * t * t)) * k_ArcSeconds * k_Radians;
	const double theta = ((2004.3109 * t) - (0.42665 * t * t) - (0.041833 * t * t * t)) * k_ArcSeconds * k_Radians;
	return TurnAboutZ(-z) * TurnAboutY(theta) * TurnAboutZ(-zeta);
}

glm::vec3 calendar::WorldTowards(const SkyTime& time, glm::dvec3 sphereDirection)
{
	return {glm::normalize(SphereToWorld(time) * sphereDirection)};
}

glm::mat3 calendar::WorldToCatalogue(const SkyTime& time)
{
	// A catalogue direction turns to the date, then to the world. The turns are orthonormal, so the transpose undoes
	// them.
	return {glm::transpose(SphereToWorld(time) * PrecessionFromJ2000(time.julianDay))};
}

glm::vec3 calendar::SunTowards(const SkyTime& time)
{
	return WorldTowards(time, SphereDirection(SunAt(time.julianDay).equatorial));
}

glm::vec3 calendar::MoonTowards(const SkyTime& time)
{
	return WorldTowards(time, MoonFromIsland(time));
}

double calendar::MoonMonthFraction(double julianDay)
{
	return WrapDegrees(MoonAt(julianDay).longitudeDegrees - SunAt(julianDay).longitudeDegrees) / 360.0;
}

double calendar::MoonLitFraction(double julianDay)
{
	const MoonPlace moon = MoonAt(julianDay);
	const SunPlace sun = SunAt(julianDay);
	const double elongation =
	    std::acos(std::clamp(glm::dot(SphereDirection(moon.equatorial), SphereDirection(sun.equatorial)), -1.0, 1.0));
	const double sunKm = sun.distanceAu * k_AstronomicalUnitKm;
	const double phaseAngle = std::atan2(sunKm * std::sin(elongation), moon.distanceKm - (sunKm * std::cos(elongation)));
	return (1.0 + std::cos(phaseAngle)) * 0.5;
}

double calendar::MoonDiameter(const SkyTime& time)
{
	return 2.0 * std::asin(k_MoonRadiusKm / glm::length(MoonFromIsland(time)));
}

double calendar::SunDiameter(double julianDay)
{
	return 2.0 * std::asin(k_SunRadiusKm / (SunAt(julianDay).distanceAu * k_AstronomicalUnitKm));
}
