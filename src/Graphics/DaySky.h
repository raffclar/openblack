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

#include <optional>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

/// EXPERIMENT (not for merge): the rules of the day sky. They give the weather of the day sky from the hour, the date,
/// the rain and the sun:
/// - the warm haze of a hot afternoon, and the clear air after rain;
/// - the mist over the wet, warm land after rain, and the valley fog of the morning that the sun burns off;
/// - the high clouds: the thin cirrus a day before a front, and the mackerel sky some hours before it;
/// - a far thunderstorm on the horizon, which flashes with no thunder;
/// - the rainbow, opposite a low sun while rain falls.
/// The functions are pure, so that the tests can give them each value.
namespace openblack::graphics::day_sky
{

inline constexpr float k_Pi = 3.14159265358979f;

/// The radius of the primary bow round the point opposite the sun, for red and for violet light, in degrees
inline constexpr float k_PrimaryRedDegrees = 42.3f;
inline constexpr float k_PrimaryVioletDegrees = 40.6f;
/// The radius of the secondary bow, for red and for violet light, in degrees. Its colours are in the other order.
inline constexpr float k_SecondaryRedDegrees = 50.4f;
inline constexpr float k_SecondaryVioletDegrees = 53.4f;
/// The secondary bow has about this share of the light of the primary bow
inline constexpr float k_SecondaryShare = 0.43f;

/// A front comes over the island about this often, in days
inline constexpr double k_FrontDays = 4.0;
/// The cirrus shows from this many hours before the front, and the mackerel sky from this many
inline constexpr float k_CirrusLeadHours = 36.0f;
inline constexpr float k_MackerelLeadHours = 16.0f;

/// The settings that a debug control or a testbed scenario gives in place of the day's own weather. A value that is not
/// given keeps the day's own.
struct Controls
{
	/// The heat of the day, 0 cool to 1 a hot summer afternoon
	std::optional<float> heat;
	/// The hours since the last rain stopped
	std::optional<float> hoursSinceRain;
	/// The hours until the next front comes, which sets the high clouds (negative: the front went over)
	std::optional<float> hoursToFront;
	/// The valley fog, 0 to 1
	std::optional<float> valleyFog;
	/// The rain of a shower that makes a rainbow, 0 to 1
	std::optional<float> showerRain;
	/// A far thunderstorm on the horizon, 0 to 1
	std::optional<float> farStorm;
	/// The step of the debug key that shows each part of the day sky in turn (see ShowcaseStep), 0 for none
	uint8_t showcase {0};
};

/// The steps of the debug key that shows each part of the day sky in turn: none, a shower for a rainbow, the cirrus,
/// the mackerel sky, a far storm, the valley fog, a hot haze and the clear air after rain
inline constexpr uint8_t k_ShowcaseSteps = 8;

/// The controls of a step of the debug key, and the name of the step for the log
[[nodiscard]] Controls ShowcaseStep(uint8_t step);
[[nodiscard]] const char* ShowcaseName(uint8_t step);

/// What the weather of the day sky is worked out from
struct Inputs
{
	/// The hour of the day, 0 to 24
	float hour {12.0f};
	/// The day of the year, 0 to 365
	int dayOfYear {79};
	/// The days since the start of the calendar, with the fraction of the day, which sets the fronts
	double day {0.0};
	/// The rain over the camera now, 0 to 1
	float rain {0.0f};
	/// How wet the land is, 0 to 1
	float wetness {0.0f};
	/// The sine of the sun's height over the horizon
	float sunHeight {1.0f};
	/// The cover of the clouds, 0 to 1
	float cloudCover {0.0f};
	/// The hours since the last rain stopped, as the renderer counts them
	float hoursSinceRain {48.0f};
};

/// The weather of the day sky
struct Weather
{
	/// The warm haze of a hot day, 0 to 1
	float heat {0.0f};
	/// The clear air after rain, 0 to 1
	float clear {0.0f};
	/// The mist over the wet, warm land after rain, 0 to 1
	float rainMist {0.0f};
	/// The valley fog of the morning, 0 to 1
	float valleyFog {0.0f};
	/// The cover of the thin cirrus high up, 0 to 1
	float cirrus {0.0f};
	/// The cover of the mackerel sky (small high cloudlets in rows), 0 to 1
	float mackerel {0.0f};
	/// How strong the rainbow is, 0 to 1
	float rainbow {0.0f};
	/// How strong a far thunderstorm on the horizon is, 0 to 1
	float farStorm {0.0f};
	/// The direction of the far thunderstorm, in radians round the horizon from the north to the east
	float farStormBearing {0.0f};
};

/// The heat of a day: highest in the afternoon of a summer day with a high sun, less on a wet day or with clouds
[[nodiscard]] float HeatOf(float hour, int dayOfYear, float sunHeight, float wetness, float cloudCover);

/// The clear air after rain: full when the rain stops and gone after about 10 hours
[[nodiscard]] float ClearAfterRain(float hoursSinceRain, float rain);

/// The mist that comes off the wet land after rain while the sun warms it. It shows in the first two hours after the rain
/// and needs the sun.
[[nodiscard]] float RainMist(float hoursSinceRain, float wetness, float sunHeight, float rain);

/// The valley fog: it builds through a clear, calm night and is thickest at sunrise. It burns off as the sun climbs to
/// about 20 degrees.
[[nodiscard]] float ValleyFog(float sunHeight, float hour, float wetness, float cloudCover);

/// The hours to the next front from a day count (negative for some hours after a front)
[[nodiscard]] float HoursToFront(double day);

/// The cirrus and the mackerel sky for the hours to the next front
[[nodiscard]] float CirrusBefore(float hoursToFront);
[[nodiscard]] float MackerelBefore(float hoursToFront);

/// The far thunderstorm of a day: on some warm afternoons and evenings, and near a front. Gives its strength and
/// its bearing.
[[nodiscard]] glm::vec2 FarStormOf(double day, float hour, float heat, float hoursToFront);

/// How strong the rainbow is: it needs rain, a sun under 42 degrees and over the horizon, and a gap in the clouds
[[nodiscard]] float RainbowStrength(float rain, float sunHeight, float cloudCover);

/// The day sky's weather for the inputs, with the controls laid over it
[[nodiscard]] Weather WeatherFor(const Inputs& inputs, const Controls& controls);

/// How the day sky's weather changes the dust in the air: more on a hot day, less in the clear air after rain
[[nodiscard]] float TurbidityChange(const Weather& weather);

/// The angle from the point opposite the sun where a bow is, in degrees, for a share of the spectrum from 0 (violet)
/// to 1 (red)
[[nodiscard]] float PrimaryBowDegrees(float red);
[[nodiscard]] float SecondaryBowDegrees(float red);

/// The light of the flashes in a far storm at a time, 0 to 1: groups of two to four quick pulses some seconds apart
[[nodiscard]] float FarFlash(double seconds);

/// The colour of the sun's disc for the sine of its height: white-yellow high up, gold low in the morning, and a deep
/// orange-red at the horizon. The air takes more blue than red along the long path of a low sun. The brightest of the
/// three parts is 1.
[[nodiscard]] glm::vec3 SunDiscColour(float sunHeight);

/// The sun's height that the land's light takes in an eclipse of the sun: a dark eclipse gives the light of a deep
/// dusk
[[nodiscard]] float EclipseSunHeight(float sunHeight, float darkness);

/// How much god rays show: most at dawn and dusk, when the light comes low through the gaps in the clouds and the mist
[[nodiscard]] float GodRays(float sunHeight, float cloudCover);

} // namespace openblack::graphics::day_sky
