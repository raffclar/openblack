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

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

/// EXPERIMENT (not for merge): the events and the faint lights of the night sky of the water experiment. The sky's
/// calendar (SkyCalendar.h) gives the date. Each function here is pure, so the tests check the rules with real dates.
/// - the planets at their real places, with their real brightness and colour;
/// - the eclipses of the moon on their real dates, and an eclipse that a debug key starts;
/// - the names of the autumn full moons (the harvest moon and the hunter's moon);
/// - the shooting stars of each night and of the yearly showers, at their real rates;
/// - the satellites that cross the sky after dusk and before dawn;
/// - the zodiacal light and the halos and coronae round the moon.
namespace openblack::graphics::night_sky
{

// ---------------------------------------------------------------------------------------------------------------------
// The planets

/// The planets that the eye can see
enum class Planet : uint8_t
{
	Mercury,
	Venus,
	Mars,
	Jupiter,
	Saturn,
};
inline constexpr size_t k_PlanetCount = 5;

[[nodiscard]] std::string_view PlanetName(Planet planet);

/// A planet as the earth sees it
struct PlanetView
{
	Planet planet {Planet::Mercury};
	/// The direction from the earth on the sky's sphere of the star catalogue (J2000.0)
	glm::dvec3 direction {1.0, 0.0, 0.0};
	/// The distances from the earth and from the sun, in astronomical units
	double distanceAu {1.0};
	double sunDistanceAu {1.0};
	/// The angle sun, planet and earth, in degrees
	double phaseAngleDegrees {0.0};
	/// The angle between the planet and the sun as the earth sees them, in degrees
	double elongationDegrees {0.0};
	/// The visual magnitude
	double magnitude {0.0};
	/// The B-V colour index, which gives the colour of the point
	double colourIndex {0.0};
};

/// The heliocentric place of the earth (the middle of the earth and the moon) on the J2000.0 ecliptic, in astronomical
/// units
[[nodiscard]] glm::dvec3 EarthFromSun(double julianDay);

/// The planets at a Julian day. The orbits come from the Keplerian elements of E. M. Standish, "Keplerian Elements for
/// Approximate Positions of the Major Planets" (JPL, table 1, for 1800 to 2050), to about 0.1 degrees. The magnitudes
/// come from the formulas of Mallama and Hilton (2018).
[[nodiscard]] std::array<PlanetView, k_PlanetCount> PlanetsAt(double julianDay);

// ---------------------------------------------------------------------------------------------------------------------
// The eclipses of the moon

/// The shadow of the earth at the moon's distance, as the earth's middle sees it. The radii follow the rule of Danjon
/// that the Five Millennium Canon of Espenak and Meeus uses: the earth's air makes the shadow 1 percent larger.
struct EarthShadow
{
	/// The angle between the middle of the shadow and the middle of the moon, and the radii, all in radians
	double separation {1.0};
	double umbraRadius {0.0};
	double penumbraRadius {0.0};
	double moonRadius {0.0045};
	/// The middle of the shadow on the moon's face, in numbers of the moon's radius, along the moon's east and north on
	/// the sky's sphere of the date
	double shadowEast {100.0};
	double shadowNorth {0.0};
	/// Over 1: a total eclipse; over 0: a partial eclipse
	double umbralMagnitude {-1.0};
	/// Over 0: the moon is in the penumbra
	double penumbralMagnitude {-1.0};
	[[nodiscard]] bool InShadow() const { return penumbralMagnitude > 0.0; }
};

/// The shadow of the earth for the moon at a Julian day
[[nodiscard]] EarthShadow EarthShadowAt(double julianDay);

/// The light in the umbra as a share of the light of the full moon: a deep copper red (Danjon 2 to 3)
inline constexpr double k_UmbraLight = 0.004;

/// The light at a point of the moon, as a share of its light out of the shadow, from the angle in radians between
/// the point and the middle of the shadow. In the penumbra the earth hides a part of the sun's disc.
[[nodiscard]] double ShadowLight(double fromShadowMiddle, double umbraRadius, double penumbraRadius);

/// The mean light of the moon's disc in the shadow, as a share of its light with no eclipse
[[nodiscard]] double EclipsedMoonLight(const EarthShadow& shadow);

enum class LunarEclipseType : uint8_t
{
	Penumbral,
	Partial,
	Total,
};
[[nodiscard]] std::string_view LunarEclipseTypeName(LunarEclipseType type);

/// An eclipse of the moon at its greatest
struct LunarEclipse
{
	LunarEclipseType type {LunarEclipseType::Penumbral};
	double greatestJulianDay {0.0};
	double umbralMagnitude {0.0};
	double penumbralMagnitude {0.0};
};

/// The eclipses of the moon between two Julian days
[[nodiscard]] std::vector<LunarEclipse> FindLunarEclipses(double fromJulianDay, double toJulianDay);

/// The Julian day of the full moon nearest to a Julian day, to about a minute
[[nodiscard]] double NearestFullMoon(double julianDay);

/// The debug eclipse: the shadow crosses the moon in `seconds`, with the totality in the middle. The middle of the
/// shadow passes 0.3 of the moon's radius north of the moon's middle. Nothing when the time is outside the eclipse.
inline constexpr double k_TriggeredEclipseSeconds = 120.0;
[[nodiscard]] std::optional<EarthShadow> TriggeredShadow(double secondsFromStart, double seconds = k_TriggeredEclipseSeconds);

// ---------------------------------------------------------------------------------------------------------------------
// The full moons of the autumn

enum class FullMoonName : uint8_t
{
	None,
	/// The full moon nearest to the autumn equinox
	Harvest,
	/// The full moon after the harvest moon
	Hunters,
};
[[nodiscard]] std::string_view FullMoonNameText(FullMoonName name);

/// The name of the full moon nearest to a Julian day, for the northern half of the earth
[[nodiscard]] FullMoonName NameOfFullMoon(double julianDay);

/// How much larger the eye sees the moon near the horizon than high in the sky (the moon illusion), from the sine of
/// its height: 1 high up, up to k_HorizonMoonScale at the horizon. The experiment draws it, so that the low full moon
/// of the autumn looks as big as people see it.
inline constexpr float k_HorizonMoonScale = 1.6f;
[[nodiscard]] float MoonIllusionScale(float elevationSine);

// ---------------------------------------------------------------------------------------------------------------------
// The shooting stars

/// A yearly meteor shower. The values come from the working list of the International Meteor Organization (Meteor
/// Shower Calendar 2026). The activity falls off as ZHR = peak * 10^(-B |dL|), with dL the solar longitude from the
/// peak (Jenniskens, 1994).
struct MeteorShower
{
	std::string_view code;
	std::string_view name;
	/// The peak's solar longitude (J2000.0), in degrees
	double peakSolarLongitude;
	double peakZhr;
	/// The radiant at the peak (J2000.0) in degrees, and how many degrees it moves for each degree of solar longitude
	double rightAscension;
	double declination;
	double driftRightAscension;
	double driftDeclination;
	/// The speed in the air in km/s
	double speed;
	/// The ratio of the counts of meteors one magnitude apart
	double populationIndex;
	/// The slopes B before and after the peak
	double riseSlope;
	double fallSlope;
	/// The first and the last solar longitude of the activity
	double first;
	double last;
};
[[nodiscard]] std::span<const MeteorShower> MeteorShowers();
[[nodiscard]] const MeteorShower* FindShower(std::string_view code);

/// The solar longitude for the equinox J2000.0, in degrees, which the tables of the showers use
[[nodiscard]] double SolarLongitudeJ2000(double julianDay);

/// The zenithal hourly rate of a shower at a solar longitude: 0 outside its activity
[[nodiscard]] double ShowerZhr(const MeteorShower& shower, double solarLongitude);

/// The direction of a shower's radiant on the sky's sphere of the catalogue at a solar longitude
[[nodiscard]] glm::dvec3 ShowerRadiant(const MeteorShower& shower, double solarLongitude);

/// The meteors in each hour that one person sees: ZHR * sin(radiant height) / r^(6.5 - limiting magnitude). None
/// while the radiant is under the horizon.
[[nodiscard]] double ObservedHourlyRate(double zhr, double radiantSine, double populationIndex, double limitingMagnitude);

/// The rate of the meteors that come from no shower, for a limiting magnitude of 6.5
inline constexpr double k_SporadicHourlyRate = 10.0;
inline constexpr double k_SporadicPopulationIndex = 3.0;
inline constexpr double k_SporadicSpeed = 40.0;

/// A meteor on the sky, with the directions in the world's frame
struct Meteor
{
	glm::vec3 start {0.0f, 1.0f, 0.0f};
	glm::vec3 end {0.0f, 1.0f, 0.0f};
	double startSeconds {0.0};
	double seconds {0.5};
	/// The magnitude at its brightest
	double magnitude {3.0};
	double speed {40.0};
	/// How long the glow on its path stays after a bright fast meteor
	double trainSeconds {0.0};
	/// The index in MeteorShowers, or -1 for a meteor of no shower
	int shower {-1};
};

/// What the meteors of a moment come from
struct MeteorSkyInput
{
	double julianDay {0.0};
	/// The turn from the sky's sphere of the catalogue to the world's frame
	glm::mat3 catalogueToWorld {1.0f};
	/// The faintest star that shows now
	double limitingMagnitude {6.5};
	/// The rate of a burst of the debug key (ZHR), or 0
	double burstZhr {0.0};
	/// False by day: no meteor starts
	bool dark {true};
};

/// The length of time of one chance for a meteor to start, in seconds. Each chance takes its numbers from a hash of
/// its number and the seed, so the meteors of a moment are always the same and need no memory.
inline constexpr double k_MeteorSlotSeconds = 0.05;
/// The longest that a meteor and its train show, in seconds
inline constexpr double k_MeteorLongest = 6.0;

/// The meteors that show at a time in seconds
[[nodiscard]] std::vector<Meteor> MeteorsAt(double seconds, const MeteorSkyInput& input, uint64_t seed = 1);

/// The hourly rate of all the meteors at a moment (the showers and the others)
[[nodiscard]] double MeteorRate(const MeteorSkyInput& input);

/// The colour of a meteor from its speed: slow meteors are yellow to orange, fast meteors white with a little green
/// and blue (the light of sodium, magnesium and the hot air)
[[nodiscard]] glm::vec3 MeteorColour(double speed);

/// The magnitude of a meteor at a time from its start, as a part of its flight from 0 to 1: it grows, then fades fast
/// at the end. Nothing before the start and after the end.
[[nodiscard]] std::optional<double> MeteorMagnitudeAt(const Meteor& meteor, double seconds);

// ---------------------------------------------------------------------------------------------------------------------
// The satellites

/// A satellite in a circular orbit round the middle of the earth. The directions are in the world's frame, with the
/// island at one earth radius over the earth's middle.
struct SatellitePass
{
	/// The orbit is (R + h) (cos(a) u + sin(a) v), with a = rate * (t - middle). At a = 0 it is nearest to the island.
	glm::dvec3 u {0.0, 1.0, 0.0};
	glm::dvec3 v {1.0, 0.0, 0.0};
	double heightKm {550.0};
	double middleSeconds {0.0};
	double radiansPerSecond {0.0011};
	/// The magnitude at 1000 km when it is half lit
	double standardMagnitude {4.0};
};

/// What a satellite shows
struct SatelliteLook
{
	glm::vec3 direction {0.0f, 1.0f, 0.0f};
	/// The magnitude, when the sun lights it and it is over the horizon
	std::optional<double> magnitude;
};

/// The place of a satellite from the island at a time, in kilometres
[[nodiscard]] glm::dvec3 SatelliteFromIsland(const SatellitePass& pass, double seconds);

/// True when the sun lights a point (kilometres from the earth's middle, the world's axes): the earth's shadow is a
/// cylinder
[[nodiscard]] bool Sunlit(glm::dvec3 fromEarthMiddle, glm::dvec3 sunTowards);

/// How many satellites the eye sees cross the sky in an hour, when the sky is dark and the satellites are lit
inline constexpr double k_SatellitesPerHour = 12.0;
/// The length of time of one chance for a satellite to come over the horizon
inline constexpr double k_SatelliteSlotSeconds = 30.0;
/// The satellites at a time, from a hash of the time, as the meteors
[[nodiscard]] std::vector<SatelliteLook> SatellitesAt(double seconds, glm::vec3 sunTowards,
                                                      double perHour = k_SatellitesPerHour, uint64_t seed = 7);

// ---------------------------------------------------------------------------------------------------------------------
// The faint lights of the sky

/// The obliquity of the ecliptic for J2000.0 in degrees, which turns the catalogue's frame to the ecliptic's frame
inline constexpr double k_EclipticTiltJ2000 = 23.4392911;

/// The pole of the ecliptic on the sky's sphere of the catalogue
[[nodiscard]] glm::dvec3 EclipticPole();

/// The brightness of the zodiacal light, on the scale of the band of the Milky Way, from the angle from the sun along
/// the ecliptic and the angle from the ecliptic, both in degrees. It is brightest near the sun and narrow far from it,
/// with the faint gegenschein opposite the sun. The shader (night_sky.sh) uses the same rule.
[[nodiscard]] float ZodiacalLight(float fromSunDegrees, float fromEclipticDegrees);

/// The 22 degree halo of ice crystals in thin high clouds round the moon (or the sun), from the angle from the middle
/// in degrees: a sharp red inside edge at 22 degrees, a soft white fade out, and a darker sky inside the ring
[[nodiscard]] float HaloRing(float degrees);

/// The coronae of water drops in mist round the moon: rings of colour a few degrees across (blue inside, red
/// outside), for one colour's wavelength in micrometres and the drop's radius in micrometres
[[nodiscard]] float CoronaRing(float degrees, float wavelength, float dropRadius);

// ---------------------------------------------------------------------------------------------------------------------
// The nights to show

/// A night that the debug key goes to: a date (the Unix time of its start) and an hour of script time. The island is on
/// the meridian of Greenwich at 40 degrees north, so each event shows from there.
struct Showcase
{
	std::string_view name;
	int64_t unixDay;
	float hour;
};
/// The first night is the computer's own date
[[nodiscard]] std::span<const Showcase> Showcases();

} // namespace openblack::graphics::night_sky
