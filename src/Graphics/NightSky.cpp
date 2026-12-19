/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "NightSky.h"

#include <cmath>

#include <algorithm>
#include <numbers>

#include <glm/geometric.hpp>

#include "SkyCalendar.h"

namespace night = openblack::graphics::night_sky;
namespace calendar = openblack::graphics::sky_calendar;

namespace
{
constexpr double k_Radians = std::numbers::pi / 180.0;
constexpr double k_Degrees = 180.0 / std::numbers::pi;
constexpr double k_MonthDays = 29.530588853;
/// The equatorial radius of the earth, which the parallaxes use, in kilometres
constexpr double k_EquatorRadiusKm = 6378.14;

[[nodiscard]] double Wrap180(double degrees)
{
	double value = std::fmod(degrees + 180.0, 360.0);
	if (value < 0.0)
	{
		value += 360.0;
	}
	return value - 180.0;
}

[[nodiscard]] double AngleBetween(glm::dvec3 a, glm::dvec3 b)
{
	return std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0, 1.0));
}

// ---------------------------------------------------------------------------------------------------------------------
// The orbits

/// The Keplerian elements of an orbit and their change in each Julian century (Standish, table 1)
struct Elements
{
	double a;
	double e;
	double inclination;
	double meanLongitude;
	double perihelion;
	double node;
	double aRate;
	double eRate;
	double inclinationRate;
	double meanLongitudeRate;
	double perihelionRate;
	double nodeRate;
};

constexpr Elements k_Earth {1.00000261, 0.01671123,  -0.00001531, 100.46457166,   102.93768193, 0.0,
                            0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364,   0.0};
constexpr std::array<Elements, night::k_PlanetCount> k_Planets {{
    {0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593, 0.00000037, 0.00001906, -0.00594749,
     149472.67411175, 0.16047689, -0.12534081},
    {0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255, 0.00000390, -0.00004107, -0.00078890,
     58517.81538729, 0.00268329, -0.27769418},
    {1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891, 0.00001847, 0.00007882, -0.00813131,
     19140.30268499, 0.44441088, -0.29257343},
    {5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909, -0.00011607, -0.00013253, -0.00183714,
     3034.74612775, 0.21252668, 0.20469106},
    {9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448, -0.00125060, -0.00050991, 0.00193609,
     1222.49362201, -0.41897216, -0.28867794},
}};

/// The B-V colour indices of the planets
constexpr std::array<double, night::k_PlanetCount> k_ColourIndices {0.93, 0.82, 1.36, 0.83, 1.04};

/// The place on the J2000.0 ecliptic, in astronomical units from the sun
[[nodiscard]] glm::dvec3 FromSun(const Elements& el, double t)
{
	const double a = el.a + (el.aRate * t);
	const double e = el.e + (el.eRate * t);
	const double inclination = (el.inclination + (el.inclinationRate * t)) * k_Radians;
	const double meanLongitude = el.meanLongitude + (el.meanLongitudeRate * t);
	const double perihelion = el.perihelion + (el.perihelionRate * t);
	const double node = (el.node + (el.nodeRate * t)) * k_Radians;
	const double argument = (perihelion * k_Radians) - node;
	const double anomaly = Wrap180(meanLongitude - perihelion) * k_Radians;
	// Kepler's equation by Newton's method
	double eccentric = anomaly + (e * std::sin(anomaly));
	for (int i = 0; i < 8; ++i)
	{
		eccentric -= (eccentric - (e * std::sin(eccentric)) - anomaly) / (1.0 - (e * std::cos(eccentric)));
	}
	const double x = a * (std::cos(eccentric) - e);
	const double y = a * std::sqrt(1.0 - (e * e)) * std::sin(eccentric);
	const double cw = std::cos(argument);
	const double sw = std::sin(argument);
	const double cn = std::cos(node);
	const double sn = std::sin(node);
	const double ci = std::cos(inclination);
	const double si = std::sin(inclination);
	return {(((cw * cn) - (sw * sn * ci)) * x) + (((-sw * cn) - (cw * sn * ci)) * y),
	        (((cw * sn) + (sw * cn * ci)) * x) + (((-sw * sn) + (cw * cn * ci)) * y), (sw * si * x) + (cw * si * y)};
}

/// A direction of the J2000.0 ecliptic on the sky's sphere of the catalogue (the J2000.0 equator)
[[nodiscard]] glm::dvec3 EclipticToEquator(glm::dvec3 ecliptic)
{
	const double tilt = night::k_EclipticTiltJ2000 * k_Radians;
	return {ecliptic.x, (ecliptic.y * std::cos(tilt)) - (ecliptic.z * std::sin(tilt)),
	        (ecliptic.y * std::sin(tilt)) + (ecliptic.z * std::cos(tilt))};
}

/// The magnitude of a planet from its distances and its phase angle (Mallama and Hilton, 2018)
[[nodiscard]] double Magnitude(night::Planet planet, double r, double delta, double alpha, double ringSine)
{
	const double distance = 5.0 * std::log10(r * delta);
	switch (planet)
	{
	case night::Planet::Mercury:
		return -0.613 + distance + (6.3280e-02 * alpha) - (1.6336e-03 * std::pow(alpha, 2)) +
		       (3.3644e-05 * std::pow(alpha, 3)) - (3.4265e-07 * std::pow(alpha, 4)) + (1.6893e-09 * std::pow(alpha, 5)) -
		       (3.0334e-12 * std::pow(alpha, 6));
	case night::Planet::Venus:
		return -4.384 + distance - (1.044e-03 * alpha) + (3.687e-04 * std::pow(alpha, 2)) - (2.814e-06 * std::pow(alpha, 3)) +
		       (8.938e-09 * std::pow(alpha, 4));
	case night::Planet::Mars:
		return -1.601 + distance + (2.267e-02 * alpha) - (1.302e-04 * std::pow(alpha, 2));
	case night::Planet::Jupiter:
		return -9.395 + distance - (3.7e-04 * alpha) + (6.16e-04 * std::pow(alpha, 2));
	case night::Planet::Saturn:
		// The rings add their light when they are open to the earth
		return -8.88 + distance + (0.044 * alpha) - (2.60 * std::abs(ringSine)) + (1.25 * ringSine * ringSine);
	}
	return 99.0;
}

// ---------------------------------------------------------------------------------------------------------------------
// The hashes of the meteors and the satellites

[[nodiscard]] uint64_t SplitMix(uint64_t x)
{
	x += 0x9E3779B97F4A7C15ull;
	x = (x ^ (x >> 30u)) * 0xBF58476D1CE4E5B9ull;
	x = (x ^ (x >> 27u)) * 0x94D049BB133111EBull;
	return x ^ (x >> 31u);
}

/// A row of numbers from 0 to 1 from one seed
class Draws
{
public:
	explicit Draws(uint64_t seed)
	    : _state(seed)
	{
	}
	[[nodiscard]] double Next()
	{
		_state = SplitMix(_state);
		return static_cast<double>(_state >> 11u) * (1.0 / 9007199254740992.0);
	}

private:
	uint64_t _state;
};

[[nodiscard]] glm::dvec3 RandomDirection(Draws& draws)
{
	const double z = (2.0 * draws.Next()) - 1.0;
	const double angle = 2.0 * std::numbers::pi * draws.Next();
	const double across = std::sqrt(std::max(1.0 - (z * z), 0.0));
	return {across * std::cos(angle), z, across * std::sin(angle)};
}

// IMO Meteor Shower Calendar 2026 (working list): the peak, the ZHR, the radiant and its drift, the speed and r. The
// slopes B are those of Jenniskens (1994) where he gives them, else a value that gives the length of the activity.
constexpr std::array<night::MeteorShower, 13> k_Showers {{
    {"QUA", "Quadrantids", 283.15, 80.0, 230.0, 49.0, 0.8, -0.2, 41.0, 2.1, 2.5, 2.5, 276.0, 292.0},
    {"LYR", "Lyrids", 32.32, 18.0, 271.0, 34.0, 1.1, 0.0, 49.0, 2.1, 0.30, 0.30, 25.0, 40.0},
    {"ETA", "Eta Aquariids", 45.5, 50.0, 338.0, -1.0, 0.9, 0.4, 66.0, 2.4, 0.08, 0.08, 10.0, 75.0},
    {"SDA", "Southern Delta Aquariids", 127.0, 25.0, 340.0, -16.0, 0.8, 0.2, 41.0, 2.5, 0.09, 0.09, 105.0, 148.0},
    {"CAP", "Alpha Capricornids", 127.0, 5.0, 306.0, -8.0, 0.9, 0.3, 23.0, 2.5, 0.10, 0.10, 98.0, 154.0},
    {"PER", "Perseids", 140.0, 100.0, 48.0, 58.0, 1.35, 0.12, 59.0, 2.2, 0.20, 0.35, 106.0, 150.0},
    {"DRA", "Draconids", 195.4, 10.0, 262.0, 54.0, 0.0, 0.0, 20.0, 2.6, 3.0, 3.0, 194.5, 196.5},
    {"STA", "Southern Taurids", 197.0, 5.0, 32.0, 9.0, 0.8, 0.3, 27.0, 2.3, 0.03, 0.03, 160.0, 240.0},
    {"ORI", "Orionids", 208.0, 20.0, 95.0, 16.0, 0.7, 0.1, 66.0, 2.5, 0.12, 0.12, 188.0, 237.0},
    {"NTA", "Northern Taurids", 230.0, 5.0, 58.0, 22.0, 0.8, 0.2, 29.0, 2.3, 0.03, 0.03, 199.0, 259.0},
    {"LEO", "Leonids", 235.27, 15.0, 152.0, 22.0, 0.7, -0.4, 71.0, 2.5, 0.40, 0.40, 225.0, 245.0},
    {"GEM", "Geminids", 262.2, 150.0, 112.0, 33.0, 1.0, -0.15, 35.0, 2.6, 0.39, 0.81, 252.0, 266.0},
    {"URS", "Ursids", 270.7, 10.0, 217.0, 76.0, 0.0, 0.0, 33.0, 3.0, 0.90, 0.90, 266.0, 273.0},
}};

/// The rates of the sources of meteors now: the meteors of no shower first, then each shower
struct Source
{
	int shower;
	double rate;
	glm::dvec3 radiantInWorld;
};

[[nodiscard]] std::vector<Source> Sources(const night::MeteorSkyInput& input)
{
	std::vector<Source> sources;
	const double sporadic =
	    night::k_SporadicHourlyRate * std::pow(night::k_SporadicPopulationIndex, std::min(input.limitingMagnitude, 7.5) - 6.5);
	sources.push_back({.shower = -1, .rate = sporadic, .radiantInWorld = {0.0, 1.0, 0.0}});
	const double solarLongitude = night::SolarLongitudeJ2000(input.julianDay);
	const glm::dmat3 toWorld(input.catalogueToWorld);
	for (size_t i = 0; i < k_Showers.size(); ++i)
	{
		const auto& shower = k_Showers.at(i);
		const glm::dvec3 radiant = glm::normalize(toWorld * night::ShowerRadiant(shower, solarLongitude));
		const double rate = night::ObservedHourlyRate(night::ShowerZhr(shower, solarLongitude), radiant.y,
		                                              shower.populationIndex, input.limitingMagnitude);
		if (rate > 0.0)
		{
			sources.push_back({.shower = static_cast<int>(i), .rate = rate, .radiantInWorld = radiant});
		}
	}
	// The debug burst takes the radiant of the strongest shower of the season, or of the Perseids
	if (input.burstZhr > 0.0)
	{
		const auto strongest = std::ranges::max_element(sources.begin() + 1, sources.end(), {}, &Source::rate);
		const int index = strongest != sources.end() ? strongest->shower : 5;
		const auto& shower = k_Showers.at(static_cast<size_t>(index));
		glm::dvec3 radiant = glm::normalize(toWorld * night::ShowerRadiant(shower, shower.peakSolarLongitude));
		// Under the horizon the burst comes from high in the sky
		if (radiant.y < 0.3)
		{
			radiant = glm::normalize(glm::dvec3(radiant.x, 0.6, radiant.z));
		}
		sources.push_back(
		    {.shower = index,
		     .rate = night::ObservedHourlyRate(input.burstZhr, radiant.y, shower.populationIndex, input.limitingMagnitude),
		     .radiantInWorld = radiant});
	}
	return sources;
}

[[nodiscard]] night::Meteor MakeMeteor(const Source& source, double startSeconds, double limitingMagnitude, Draws& draws)
{
	const bool sporadic = source.shower < 0;
	const glm::dvec3 radiant = sporadic ? RandomDirection(draws) : source.radiantInWorld;
	const double speed = sporadic ? 15.0 + (55.0 * draws.Next()) : k_Showers.at(static_cast<size_t>(source.shower)).speed;
	const double r =
	    sporadic ? night::k_SporadicPopulationIndex : k_Showers.at(static_cast<size_t>(source.shower)).populationIndex;
	// A place over the horizon, each part of the sky with the same chance
	glm::dvec3 place {};
	double fromRadiant = 0.0;
	for (int attempt = 0; attempt < 8; ++attempt)
	{
		const double up = 0.12 + (0.85 * draws.Next());
		const double around = 2.0 * std::numbers::pi * draws.Next();
		const double across = std::sqrt(1.0 - (up * up));
		place = {across * std::cos(around), up, across * std::sin(around)};
		fromRadiant = AngleBetween(place, radiant);
		if (fromRadiant > 3.0 * k_Radians)
		{
			break;
		}
	}
	// It moves on the great circle from the radiant, away from it. Far from the radiant its path is longer.
	const glm::dvec3 away = glm::normalize((place * glm::dot(place, radiant)) - radiant);
	const double length = std::max((5.0 + (20.0 * draws.Next())) * k_Radians * std::sin(fromRadiant), 1.0 * k_Radians);
	const glm::dvec3 end = (place * std::cos(length)) + (away * std::sin(length));
	// The meteor burns about 150 km from the eye
	const double seconds = std::clamp(((length / std::max(std::sin(fromRadiant), 0.2)) * 150.0) / speed, 0.15, 3.0);
	const double magnitude = std::max(limitingMagnitude + (std::log(std::max(draws.Next(), 1e-9)) / std::log(r)), -8.0);
	const double train = speed > 45.0 && magnitude < -1.0 ? std::min(1.0 + ((-1.0 - magnitude) * 1.5), 5.0) : 0.0;
	return {.start = glm::vec3(place),
	        .end = glm::vec3(end),
	        .startSeconds = startSeconds,
	        .seconds = seconds,
	        .magnitude = magnitude,
	        .speed = speed,
	        .trainSeconds = train,
	        .shower = source.shower};
}

/// The Bessel function J1, with the rational fits of "Numerical Recipes". The shader uses the same fits.
[[nodiscard]] double BesselJ1(double x)
{
	const double ax = std::abs(x);
	if (ax < 8.0)
	{
		const double y = x * x;
		const double top =
		    x * (72362614232.0 +
		         y * (-7895059235.0 + y * (242396853.1 + y * (-2972611.439 + y * (15704.48260 + y * (-30.16036606))))));
		const double bottom =
		    144725228442.0 + y * (2300535178.0 + y * (18583304.74 + y * (99447.43394 + y * (376.9991397 + y))));
		return top / bottom;
	}
	const double z = 8.0 / ax;
	const double y = z * z;
	const double xx = ax - 2.356194491;
	const double a = 1.0 + y * (0.183105e-2 + y * (-0.3516396496e-4 + y * (0.2457520174e-5 + y * (-0.240337019e-6))));
	const double b = 0.04687499995 + y * (-0.2002690873e-3 + y * (0.8449199096e-5 + y * (-0.88228987e-6 + y * 0.105787412e-6)));
	const double value = std::sqrt(0.636619772 / ax) * ((std::cos(xx) * a) - (z * std::sin(xx) * b));
	return x < 0.0 ? -value : value;
}
} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// The planets

std::string_view night::PlanetName(Planet planet)
{
	switch (planet)
	{
	case Planet::Mercury:
		return "Mercury";
	case Planet::Venus:
		return "Venus";
	case Planet::Mars:
		return "Mars";
	case Planet::Jupiter:
		return "Jupiter";
	case Planet::Saturn:
		return "Saturn";
	}
	return "";
}

glm::dvec3 night::EarthFromSun(double julianDay)
{
	return FromSun(k_Earth, calendar::Centuries(julianDay));
}

std::array<night::PlanetView, night::k_PlanetCount> night::PlanetsAt(double julianDay)
{
	const double t = calendar::Centuries(julianDay);
	const glm::dvec3 earth = FromSun(k_Earth, t);
	// The pole of Saturn's rings on the sky's sphere of the catalogue
	const calendar::Equatorial ringPole {.rightAscension = 40.589 * k_Radians, .declination = 83.537 * k_Radians};
	std::array<PlanetView, k_PlanetCount> views {};
	for (size_t i = 0; i < k_PlanetCount; ++i)
	{
		const glm::dvec3 planet = FromSun(k_Planets.at(i), t);
		const glm::dvec3 fromEarth = planet - earth;
		const double delta = glm::length(fromEarth);
		const double r = glm::length(planet);
		const double big = glm::length(earth);
		const double cosAlpha = std::clamp(((r * r) + (delta * delta) - (big * big)) / (2.0 * r * delta), -1.0, 1.0);
		const double alpha = std::acos(cosAlpha) * k_Degrees;
		const glm::dvec3 direction = EclipticToEquator(fromEarth / delta);
		const auto which = static_cast<Planet>(i);
		const double ringSine = which == Planet::Saturn ? glm::dot(calendar::SphereDirection(ringPole), direction) : 0.0;
		views.at(i) = {
		    .planet = which,
		    .direction = direction,
		    .distanceAu = delta,
		    .sunDistanceAu = r,
		    .phaseAngleDegrees = alpha,
		    .elongationDegrees = AngleBetween(fromEarth, -earth) * k_Degrees,
		    .magnitude = Magnitude(which, r, delta, alpha, ringSine),
		    .colourIndex = k_ColourIndices.at(i),
		};
	}
	return views;
}

// ---------------------------------------------------------------------------------------------------------------------
// The eclipses of the moon

night::EarthShadow night::EarthShadowAt(double julianDay)
{
	const auto moon = calendar::MoonAt(julianDay);
	const auto sun = calendar::SunAt(julianDay);
	const glm::dvec3 m = calendar::SphereDirection(moon.equatorial);
	const glm::dvec3 shadow = -calendar::SphereDirection(sun.equatorial);
	const double sunKm = sun.distanceAu * calendar::k_AstronomicalUnitKm;
	const double moonParallax = std::asin(k_EquatorRadiusKm / moon.distanceKm);
	const double sunParallax = std::asin(k_EquatorRadiusKm / sunKm);
	const double sunRadius = std::asin(calendar::k_SunRadiusKm / sunKm);
	const double moonRadius = std::asin(calendar::k_MoonRadiusKm / moon.distanceKm);

	EarthShadow result;
	result.separation = AngleBetween(m, shadow);
	result.umbraRadius = (1.01 * moonParallax) - sunRadius + sunParallax;
	result.penumbraRadius = (1.01 * moonParallax) + sunRadius + sunParallax;
	result.moonRadius = moonRadius;
	// The moon's east and north on the sky's sphere: east is towards a larger right ascension
	const glm::dvec3 east = glm::normalize(glm::dvec3(-m.y, m.x, 0.0));
	const glm::dvec3 north = glm::cross(m, east);
	const glm::dvec3 offset = shadow - m;
	result.shadowEast = glm::dot(offset, east) / moonRadius;
	result.shadowNorth = glm::dot(offset, north) / moonRadius;
	result.umbralMagnitude = (result.umbraRadius + moonRadius - result.separation) / (2.0 * moonRadius);
	result.penumbralMagnitude = (result.penumbraRadius + moonRadius - result.separation) / (2.0 * moonRadius);
	return result;
}

double night::ShadowLight(double fromShadowMiddle, double umbraRadius, double penumbraRadius)
{
	if (fromShadowMiddle >= penumbraRadius)
	{
		return 1.0;
	}
	if (fromShadowMiddle <= umbraRadius)
	{
		return k_UmbraLight;
	}
	// The earth's edge covers a part of the sun's disc. The part that shows is a segment of a circle.
	const double q = (fromShadowMiddle - umbraRadius) / (penumbraRadius - umbraRadius);
	const double theta = 2.0 * std::acos(std::clamp(1.0 - (2.0 * q), -1.0, 1.0));
	return std::max((theta - std::sin(theta)) / (2.0 * std::numbers::pi), k_UmbraLight);
}

double night::EclipsedMoonLight(const EarthShadow& shadow)
{
	if (!shadow.InShadow())
	{
		return 1.0;
	}
	constexpr int k_Steps = 12;
	double sum = 0.0;
	int count = 0;
	for (int row = 0; row < k_Steps; ++row)
	{
		for (int column = 0; column < k_Steps; ++column)
		{
			const double x = (((column + 0.5) / k_Steps) * 2.0) - 1.0;
			const double y = (((row + 0.5) / k_Steps) * 2.0) - 1.0;
			if ((x * x) + (y * y) > 1.0)
			{
				continue;
			}
			const double apart = std::hypot(shadow.shadowEast - x, shadow.shadowNorth - y) * shadow.moonRadius;
			sum += ShadowLight(apart, shadow.umbraRadius, shadow.penumbraRadius);
			++count;
		}
	}
	return count > 0 ? sum / count : 1.0;
}

std::string_view night::LunarEclipseTypeName(LunarEclipseType type)
{
	switch (type)
	{
	case LunarEclipseType::Penumbral:
		return "penumbral";
	case LunarEclipseType::Partial:
		return "partial";
	case LunarEclipseType::Total:
		return "total";
	}
	return "";
}

double night::NearestFullMoon(double julianDay)
{
	double day = julianDay;
	for (int i = 0; i < 6; ++i)
	{
		const double fraction = calendar::MoonMonthFraction(day);
		double step = (0.5 - fraction) * k_MonthDays;
		// The moon goes round in about 29.5 days: take the nearer full moon
		step -= k_MonthDays * std::round(step / k_MonthDays);
		day += step;
	}
	return day;
}

std::vector<night::LunarEclipse> night::FindLunarEclipses(double fromJulianDay, double toJulianDay)
{
	std::vector<LunarEclipse> eclipses;
	const auto months = static_cast<int>(std::ceil((toJulianDay - fromJulianDay) / k_MonthDays)) + 1;
	for (int month = 0; month <= months; ++month)
	{
		const double full = NearestFullMoon(fromJulianDay + (month * k_MonthDays));
		if (full < fromJulianDay || full > toJulianDay ||
		    (!eclipses.empty() && std::abs(full - eclipses.back().greatestJulianDay) < 1.0))
		{
			continue;
		}
		// The greatest eclipse is where the moon is nearest the shadow's middle: search 4 hours round the full moon
		double low = full - (4.0 / 24.0);
		double high = full + (4.0 / 24.0);
		for (int i = 0; i < 40; ++i)
		{
			const double a = low + ((high - low) / 3.0);
			const double b = high - ((high - low) / 3.0);
			if (EarthShadowAt(a).separation < EarthShadowAt(b).separation)
			{
				high = b;
			}
			else
			{
				low = a;
			}
		}
		const double greatest = 0.5 * (low + high);
		const auto shadow = EarthShadowAt(greatest);
		if (!shadow.InShadow())
		{
			continue;
		}
		const LunarEclipseType type = shadow.umbralMagnitude >= 1.0  ? LunarEclipseType::Total
		                              : shadow.umbralMagnitude > 0.0 ? LunarEclipseType::Partial
		                                                             : LunarEclipseType::Penumbral;
		eclipses.push_back({.type = type,
		                    .greatestJulianDay = greatest,
		                    .umbralMagnitude = shadow.umbralMagnitude,
		                    .penumbralMagnitude = shadow.penumbralMagnitude});
	}
	return eclipses;
}

std::optional<night::EarthShadow> night::TriggeredShadow(double secondsFromStart, double seconds)
{
	if (secondsFromStart < 0.0 || secondsFromStart > seconds || seconds <= 0.0)
	{
		return std::nullopt;
	}
	// A moon at its mean distance: its radius and the radii of the shadow
	EarthShadow shadow;
	shadow.moonRadius = 0.259 * k_Radians;
	shadow.umbraRadius = 0.70 * k_Radians;
	shadow.penumbraRadius = 1.24 * k_Radians;
	const double reach = ((shadow.penumbraRadius / shadow.moonRadius) + 1.0) * 1.02;
	const double through = secondsFromStart / seconds;
	shadow.shadowEast = reach * ((2.0 * through) - 1.0);
	shadow.shadowNorth = 0.3;
	shadow.separation = std::hypot(shadow.shadowEast, shadow.shadowNorth) * shadow.moonRadius;
	shadow.umbralMagnitude = (shadow.umbraRadius + shadow.moonRadius - shadow.separation) / (2.0 * shadow.moonRadius);
	shadow.penumbralMagnitude = (shadow.penumbraRadius + shadow.moonRadius - shadow.separation) / (2.0 * shadow.moonRadius);
	return shadow;
}

// ---------------------------------------------------------------------------------------------------------------------
// The full moons of the autumn

std::string_view night::FullMoonNameText(FullMoonName name)
{
	switch (name)
	{
	case FullMoonName::None:
		return "";
	case FullMoonName::Harvest:
		return "harvest moon";
	case FullMoonName::Hunters:
		return "hunter's moon";
	}
	return "";
}

night::FullMoonName night::NameOfFullMoon(double julianDay)
{
	// The sun moves about 29.1 degrees along its path in a moon month, so the full moon nearest the equinox is within
	// half of that of it
	constexpr double k_HalfMonthDegrees = 14.56;
	const double full = NearestFullMoon(julianDay);
	const double fromEquinox = Wrap180(calendar::SunAt(full).longitudeDegrees - 180.0);
	if (std::abs(fromEquinox) <= k_HalfMonthDegrees)
	{
		return FullMoonName::Harvest;
	}
	const double before = NearestFullMoon(full - k_MonthDays);
	if (std::abs(Wrap180(calendar::SunAt(before).longitudeDegrees - 180.0)) <= k_HalfMonthDegrees)
	{
		return FullMoonName::Hunters;
	}
	return FullMoonName::None;
}

float night::MoonIllusionScale(float elevationSine)
{
	const float high = std::clamp(elevationSine / 0.35f, 0.0f, 1.0f);
	const float smooth = high * high * (3.0f - (2.0f * high));
	return k_HorizonMoonScale + ((1.0f - k_HorizonMoonScale) * smooth);
}

// ---------------------------------------------------------------------------------------------------------------------
// The shooting stars

std::span<const night::MeteorShower> night::MeteorShowers()
{
	return k_Showers;
}

const night::MeteorShower* night::FindShower(std::string_view code)
{
	const auto* const found = std::ranges::find(k_Showers, code, &MeteorShower::code);
	return found != k_Showers.end() ? &*found : nullptr;
}

double night::SolarLongitudeJ2000(double julianDay)
{
	// The precession moves the equinox about 1.397 degrees in each century
	const double longitude = calendar::SunAt(julianDay).longitudeDegrees - (1.397 * calendar::Centuries(julianDay));
	return longitude - (360.0 * std::floor(longitude / 360.0));
}

double night::ShowerZhr(const MeteorShower& shower, double solarLongitude)
{
	const double fromFirst = Wrap180(solarLongitude - shower.first);
	const double toLast = Wrap180(shower.last - solarLongitude);
	const double length = Wrap180(shower.last - shower.first);
	if (fromFirst < 0.0 || toLast < 0.0 || fromFirst > length + 1e-9)
	{
		return 0.0;
	}
	const double fromPeak = Wrap180(solarLongitude - shower.peakSolarLongitude);
	const double slope = fromPeak < 0.0 ? shower.riseSlope : shower.fallSlope;
	return shower.peakZhr * std::pow(10.0, -slope * std::abs(fromPeak));
}

glm::dvec3 night::ShowerRadiant(const MeteorShower& shower, double solarLongitude)
{
	const double fromPeak = Wrap180(solarLongitude - shower.peakSolarLongitude);
	const calendar::Equatorial place {
	    .rightAscension = (shower.rightAscension + (shower.driftRightAscension * fromPeak)) * k_Radians,
	    .declination = std::clamp(shower.declination + (shower.driftDeclination * fromPeak), -90.0, 90.0) * k_Radians};
	return calendar::SphereDirection(place);
}

double night::ObservedHourlyRate(double zhr, double radiantSine, double populationIndex, double limitingMagnitude)
{
	if (zhr <= 0.0 || radiantSine <= 0.0)
	{
		return 0.0;
	}
	return zhr * radiantSine / std::pow(populationIndex, 6.5 - std::min(limitingMagnitude, 7.5));
}

double night::MeteorRate(const MeteorSkyInput& input)
{
	if (!input.dark)
	{
		return 0.0;
	}
	double rate = 0.0;
	for (const auto& source : Sources(input))
	{
		rate += source.rate;
	}
	return rate;
}

std::vector<night::Meteor> night::MeteorsAt(double seconds, const MeteorSkyInput& input, uint64_t seed)
{
	std::vector<Meteor> meteors;
	if (!input.dark)
	{
		return meteors;
	}
	const auto sources = Sources(input);
	double total = 0.0;
	for (const auto& source : sources)
	{
		total += source.rate;
	}
	const double chance = total / 3600.0 * k_MeteorSlotSeconds;
	const auto first = static_cast<int64_t>(std::floor((seconds - k_MeteorLongest) / k_MeteorSlotSeconds));
	const auto last = static_cast<int64_t>(std::floor(seconds / k_MeteorSlotSeconds));
	for (int64_t slot = first; slot <= last; ++slot)
	{
		Draws draws(SplitMix(seed ^ (static_cast<uint64_t>(slot) * 0x9E3779B97F4A7C15ull)));
		if (draws.Next() >= chance)
		{
			continue;
		}
		// The source of this meteor, by the share of each source in the rate
		double pick = draws.Next() * total;
		const Source* source = &sources.front();
		for (const auto& candidate : sources)
		{
			source = &candidate;
			pick -= candidate.rate;
			if (pick <= 0.0)
			{
				break;
			}
		}
		const double start = (static_cast<double>(slot) + draws.Next()) * k_MeteorSlotSeconds;
		const Meteor meteor = MakeMeteor(*source, start, input.limitingMagnitude, draws);
		if (seconds >= meteor.startSeconds && seconds <= meteor.startSeconds + meteor.seconds + meteor.trainSeconds)
		{
			meteors.push_back(meteor);
		}
	}
	return meteors;
}

glm::vec3 night::MeteorColour(double speed)
{
	const float fast = std::clamp(static_cast<float>((speed - 20.0) / 50.0), 0.0f, 1.0f);
	return glm::mix(glm::vec3(1.0f, 0.72f, 0.42f), glm::vec3(0.82f, 1.0f, 0.92f), fast);
}

std::optional<double> night::MeteorMagnitudeAt(const Meteor& meteor, double seconds)
{
	const double through = (seconds - meteor.startSeconds) / meteor.seconds;
	if (through < 0.0 || through > 1.0)
	{
		return std::nullopt;
	}
	// The light grows as the meteor goes into denser air, is brightest at two thirds of its path, then goes out fast
	const double shape = 6.75 * through * through * (1.0 - through);
	return meteor.magnitude - (2.5 * std::log10(std::max(shape, 1e-3)));
}

// ---------------------------------------------------------------------------------------------------------------------
// The satellites

glm::dvec3 night::SatelliteFromIsland(const SatellitePass& pass, double seconds)
{
	const double angle = pass.radiansPerSecond * (seconds - pass.middleSeconds);
	const double radius = calendar::k_EarthRadiusKm + pass.heightKm;
	return (radius * ((std::cos(angle) * pass.u) + (std::sin(angle) * pass.v))) -
	       glm::dvec3(0.0, calendar::k_EarthRadiusKm, 0.0);
}

bool night::Sunlit(glm::dvec3 fromEarthMiddle, glm::dvec3 sunTowards)
{
	const glm::dvec3 sun = glm::normalize(sunTowards);
	const double along = glm::dot(fromEarthMiddle, sun);
	return along > 0.0 || glm::length(fromEarthMiddle - (sun * along)) > calendar::k_EarthRadiusKm;
}

std::vector<night::SatelliteLook> night::SatellitesAt(double seconds, glm::vec3 sunTowards, double perHour, uint64_t seed)
{
	constexpr double k_EarthMass = 398600.4418;
	constexpr double k_LongestPass = 900.0;
	std::vector<SatelliteLook> looks;
	const double chance = perHour / 3600.0 * k_SatelliteSlotSeconds;
	const auto first = static_cast<int64_t>(std::floor((seconds - k_LongestPass) / k_SatelliteSlotSeconds));
	const auto last = static_cast<int64_t>(std::floor(seconds / k_SatelliteSlotSeconds));
	for (int64_t slot = first; slot <= last; ++slot)
	{
		Draws draws(SplitMix((seed * 0xD1B54A32D192ED03ull) ^ (static_cast<uint64_t>(slot) * 0x9E3779B97F4A7C15ull)));
		if (draws.Next() >= chance)
		{
			continue;
		}
		const double height = 400.0 + (800.0 * draws.Next());
		const double radius = calendar::k_EarthRadiusKm + height;
		// The plane of the orbit goes near the island: its pole is almost level
		const double poleUp = (draws.Next() - 0.5) * 0.4;
		const double around = 2.0 * std::numbers::pi * draws.Next();
		const double level = std::sqrt(1.0 - (poleUp * poleUp));
		const glm::dvec3 pole {level * std::cos(around), poleUp, level * std::sin(around)};
		const glm::dvec3 up {0.0, 1.0, 0.0};
		SatellitePass pass;
		pass.heightKm = height;
		pass.u = glm::normalize(up - (pole * glm::dot(pole, up)));
		pass.v = glm::cross(pole, pass.u) * (draws.Next() < 0.5 ? 1.0 : -1.0);
		pass.radiansPerSecond = std::sqrt(k_EarthMass / (radius * radius * radius));
		pass.standardMagnitude = 2.5 + (3.0 * draws.Next());
		// It comes over the horizon in this slot
		const double halfArc = std::acos(calendar::k_EarthRadiusKm / radius);
		const double halfSeconds = halfArc / pass.radiansPerSecond;
		pass.middleSeconds = ((static_cast<double>(slot) + draws.Next()) * k_SatelliteSlotSeconds) + halfSeconds;
		if (std::abs(seconds - pass.middleSeconds) > halfSeconds)
		{
			continue;
		}
		const glm::dvec3 fromIsland = SatelliteFromIsland(pass, seconds);
		const glm::dvec3 fromMiddle = fromIsland + glm::dvec3(0.0, calendar::k_EarthRadiusKm, 0.0);
		const double range = glm::length(fromIsland);
		SatelliteLook look {.direction = glm::vec3(fromIsland / range), .magnitude = std::nullopt};
		if (fromIsland.y > 0.0 && Sunlit(fromMiddle, glm::dvec3(sunTowards)))
		{
			look.magnitude = pass.standardMagnitude + (5.0 * std::log10(range / 1000.0));
		}
		looks.push_back(look);
	}
	return looks;
}

// ---------------------------------------------------------------------------------------------------------------------
// The faint lights of the sky

glm::dvec3 night::EclipticPole()
{
	const double tilt = k_EclipticTiltJ2000 * k_Radians;
	return {0.0, -std::sin(tilt), std::cos(tilt)};
}

float night::ZodiacalLight(float fromSunDegrees, float fromEclipticDegrees)
{
	const float elongation = std::clamp(fromSunDegrees, 15.0f, 180.0f);
	const float beta = fromEclipticDegrees;
	// The cone of the dust is bright and wide near the sun, faint and narrow far from it
	const float cone = 0.9f * std::pow(30.0f / elongation, 2.2f);
	const float spread = 7.0f + (0.18f * elongation);
	const float zodiacal = cone * std::exp(-(beta * beta) / (2.0f * spread * spread));
	// The faint band along the whole ecliptic and the gegenschein opposite the sun
	const float band = 0.025f * std::exp(-(beta * beta) / (2.0f * 25.0f));
	const float opposite = 180.0f - elongation;
	const float gegenschein = 0.05f * std::exp(-((opposite * opposite) + (beta * beta)) / (2.0f * 36.0f));
	return zodiacal + band + gegenschein;
}

float night::HaloRing(float degrees)
{
	// Ice crystals bend no light less than 21.8 degrees, and most of it just past that angle
	const float rise = std::clamp((degrees - 21.6f) / 0.6f, 0.0f, 1.0f);
	const float edge = rise * rise * (3.0f - (2.0f * rise));
	return edge * std::exp(-std::max(degrees - 22.2f, 0.0f) / 3.5f);
}

float night::CoronaRing(float degrees, float wavelength, float dropRadius)
{
	const double x = 2.0 * std::numbers::pi * dropRadius * std::sin(degrees * k_Radians) / wavelength;
	if (std::abs(x) < 1e-4)
	{
		return 1.0f;
	}
	const double airy = 2.0 * BesselJ1(x) / x;
	return static_cast<float>(airy * airy);
}

// ---------------------------------------------------------------------------------------------------------------------
// The nights to show

std::span<const night::Showcase> night::Showcases()
{
	static constexpr std::array<Showcase, 8> k_Showcases {{
	    {"the date of the computer", 0, 22.0f},
	    {"the total eclipse of the moon of 2029-12-20", 1892419200, 22.7f},
	    {"the partial eclipse of the moon of 2026-08-28, low in the west", 1787875200, 4.2f},
	    {"the peak of the Perseids on 2026-08-12, with no moon", 1786492800, 23.5f},
	    {"the hunter's moon of 2026-10-26 as it rises", 1792972800, 17.9f},
	    {"the Geminids on 2026-12-14", 1797206400, 1.0f},
	    {"the zodiacal light on a spring evening, 2026-03-19", 1773878400, 20.5f},
	    {"Venus at dusk, 2026-08-15", 1786752000, 20.0f},
	}};
	return k_Showcases;
}
