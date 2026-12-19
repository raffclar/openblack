/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DaySky.h"

#include <cmath>

#include <algorithm>
#include <array>

namespace openblack::graphics::day_sky
{

namespace
{
constexpr float k_DegreesPerRadian = 180.0f / k_Pi;

[[nodiscard]] float Smoothstep(float low, float high, float x)
{
	const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
	return t * t * (3.0f - (2.0f * t));
}

/// A number from 0 to 1 that is the same for each whole number and each salt
[[nodiscard]] float Hash(int64_t value, uint32_t salt)
{
	auto x = static_cast<uint64_t>(value) * 0x9E3779B97F4A7C15ULL + salt * 0xBF58476D1CE4E5B9ULL;
	x ^= x >> 30u;
	x *= 0xBF58476D1CE4E5B9ULL;
	x ^= x >> 27u;
	x *= 0x94D049BB133111EBULL;
	x ^= x >> 31u;
	return static_cast<float>(x >> 40u) / static_cast<float>(1u << 24u);
}

/// The day on which the front with a number comes over the island
[[nodiscard]] double FrontDay(int64_t front)
{
	return (static_cast<double>(front) * k_FrontDays) + (1.5 * static_cast<double>(Hash(front, 17u)));
}

/// The height of the sun in degrees from the sine of that height
[[nodiscard]] float Degrees(float sine)
{
	return std::asin(std::clamp(sine, -1.0f, 1.0f)) * k_DegreesPerRadian;
}
} // namespace

float HeatOf(float hour, int dayOfYear, float sunHeight, float wetness, float cloudCover)
{
	// The warmest days are in the middle of July, and the coldest in the middle of January
	const float season = 0.5f + (0.5f * std::cos(2.0f * k_Pi * (static_cast<float>(dayOfYear) - 197.0f) / 365.0f));
	// The land is warmest at about 15:00, and it holds some of the heat into the evening
	const float afternoon = std::max(std::cos((hour - 15.0f) * k_Pi / 18.0f), 0.0f);
	const float day = Smoothstep(-0.15f, 0.25f, sunHeight);
	const float dry = 1.0f - (0.8f * std::clamp(wetness, 0.0f, 1.0f));
	const float sunny = 1.0f - (0.6f * std::clamp(cloudCover, 0.0f, 1.0f));
	return std::clamp(std::pow(season, 0.8f) * afternoon * day * dry * sunny, 0.0f, 1.0f);
}

float ClearAfterRain(float hoursSinceRain, float rain)
{
	if (rain > 0.05f)
	{
		return 0.0f;
	}
	return std::exp(-std::max(hoursSinceRain, 0.0f) / 4.0f);
}

float RainMist(float hoursSinceRain, float wetness, float sunHeight, float rain)
{
	const float h = std::max(hoursSinceRain, 0.0f);
	const float window = Smoothstep(0.0f, 0.3f, h) * (1.0f - Smoothstep(1.0f, 3.0f, h));
	const float sun = Smoothstep(0.0f, 0.3f, sunHeight);
	const float dry = 1.0f - Smoothstep(0.05f, 0.3f, rain);
	return std::clamp(window * std::clamp(wetness * 1.5f, 0.0f, 1.0f) * sun * dry, 0.0f, 1.0f);
}

float ValleyFog(float sunHeight, float hour, float wetness, float cloudCover)
{
	const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
	float fog = 0.0f;
	if (h >= 12.0f)
	{
		// The fog starts to build late in the evening
		fog = 0.6f * Smoothstep(20.0f, 24.0f, h);
	}
	else
	{
		// It is thickest at sunrise, and the sun burns it off as it climbs to about 20 degrees
		const float built = 0.6f + (0.4f * Smoothstep(0.0f, 4.0f, h));
		fog = built * (1.0f - Smoothstep(0.05f, 0.34f, sunHeight));
	}
	// Clouds keep the land warm in the night, so the fog needs a clear night. Wet land gives more fog.
	const float clearNight = 1.0f - (0.7f * std::clamp(cloudCover, 0.0f, 1.0f));
	const float wet = 0.6f + (0.6f * std::clamp(wetness, 0.0f, 1.0f));
	return std::clamp(fog * clearNight * wet, 0.0f, 1.0f);
}

float HoursToFront(double day)
{
	// A front stays the front for six hours after it comes. After that the next front is the one that counts.
	constexpr double k_Over = 0.25;
	const auto first = static_cast<int64_t>(std::floor(day / k_FrontDays)) - 1;
	double next = FrontDay(first + 3);
	for (int64_t front = first; front <= first + 3; ++front)
	{
		const double at = FrontDay(front);
		if (at > day - k_Over)
		{
			next = std::min(next, at);
		}
	}
	return static_cast<float>((next - day) * 24.0);
}

float CirrusBefore(float hoursToFront)
{
	// Hooks and threads of cirrus come first, and they thicken to a veil as the front comes near
	const float coming = Smoothstep(k_CirrusLeadHours, k_CirrusLeadHours - 14.0f, hoursToFront);
	const float gone = Smoothstep(-2.0f, 3.0f, hoursToFront);
	return std::clamp(coming * gone, 0.0f, 1.0f);
}

float MackerelBefore(float hoursToFront)
{
	const float coming = Smoothstep(k_MackerelLeadHours, k_MackerelLeadHours - 6.0f, hoursToFront);
	const float gone = Smoothstep(2.0f, 5.0f, hoursToFront);
	return std::clamp(coming * gone, 0.0f, 1.0f);
}

glm::vec2 FarStormOf(double day, float hour, float heat, float hoursToFront)
{
	const auto whole = static_cast<int64_t>(std::floor(day));
	// About one day in three has a thunderstorm somewhere in view
	const bool stormDay = Hash(whole, 41u) < 0.35f;
	const float bearing = Hash(whole, 43u) * 2.0f * k_Pi;
	if (!stormDay)
	{
		return {0.0f, bearing};
	}
	const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
	// Heat storms grow in the afternoon and last into the night
	const float afternoon = Smoothstep(13.0f, 16.0f, h) * (1.0f - Smoothstep(23.0f, 24.0f, h));
	const float front = Smoothstep(10.0f, 3.0f, hoursToFront) * Smoothstep(-3.0f, 0.0f, hoursToFront);
	const float strength = std::max(afternoon * Smoothstep(0.25f, 0.6f, heat), front);
	return {std::clamp(strength, 0.0f, 1.0f), bearing};
}

float RainbowStrength(float rain, float sunHeight, float cloudCover)
{
	const float wet = Smoothstep(0.02f, 0.25f, rain);
	const float degrees = Degrees(sunHeight);
	// Over 42 degrees the bow is under the horizon, and a sun under the horizon gives no bow
	const float low = Smoothstep(0.0f, 2.0f, degrees) * (1.0f - Smoothstep(32.0f, k_PrimaryRedDegrees, degrees));
	// The sun must shine through a gap in the clouds
	const float gap = 1.0f - Smoothstep(0.6f, 0.95f, cloudCover);
	return std::clamp(wet * low * gap, 0.0f, 1.0f);
}

Weather WeatherFor(const Inputs& inputs, const Controls& controls)
{
	Weather weather;
	const float hoursSinceRain = controls.hoursSinceRain.value_or(inputs.hoursSinceRain);
	weather.heat =
	    controls.heat.value_or(HeatOf(inputs.hour, inputs.dayOfYear, inputs.sunHeight, inputs.wetness, inputs.cloudCover));
	weather.clear = ClearAfterRain(hoursSinceRain, inputs.rain);
	// The scenarios give the hours since rain with no wet land, so the land is as wet as the hours say
	const float wetness = controls.hoursSinceRain.has_value()
	                          ? std::max(inputs.wetness, std::exp(-std::max(hoursSinceRain, 0.0f) / 1.5f))
	                          : inputs.wetness;
	weather.rainMist = RainMist(hoursSinceRain, wetness, inputs.sunHeight, inputs.rain);
	weather.valleyFog = controls.valleyFog.value_or(ValleyFog(inputs.sunHeight, inputs.hour, wetness, inputs.cloudCover));
	const float hoursToFront = controls.hoursToFront.value_or(HoursToFront(inputs.day));
	weather.cirrus = CirrusBefore(hoursToFront);
	weather.mackerel = MackerelBefore(hoursToFront);
	const glm::vec2 storm = FarStormOf(inputs.day, inputs.hour, weather.heat, hoursToFront);
	weather.farStorm = controls.farStorm.value_or(storm.x);
	weather.farStormBearing = storm.y;
	// A rainbow shows in a shower, and in the first minutes after the rain stops as the shower moves away
	const float shower =
	    controls.showerRain.value_or(std::max(inputs.rain, 0.6f * std::exp(-std::max(hoursSinceRain, 0.0f) * 4.0f)));
	weather.rainbow = RainbowStrength(shower, inputs.sunHeight, controls.showerRain.has_value() ? 0.0f : inputs.cloudCover);
	return weather;
}

float TurbidityChange(const Weather& weather)
{
	return (1.8f * weather.heat) - (1.4f * weather.clear);
}

float PrimaryBowDegrees(float red)
{
	return k_PrimaryVioletDegrees + ((k_PrimaryRedDegrees - k_PrimaryVioletDegrees) * std::clamp(red, 0.0f, 1.0f));
}

float SecondaryBowDegrees(float red)
{
	return k_SecondaryVioletDegrees + ((k_SecondaryRedDegrees - k_SecondaryVioletDegrees) * std::clamp(red, 0.0f, 1.0f));
}

Controls ShowcaseStep(uint8_t step)
{
	Controls controls {.showcase = static_cast<uint8_t>(step % k_ShowcaseSteps)};
	switch (controls.showcase)
	{
	case 1:
		controls.showerRain = 0.8f;
		break;
	case 2:
		controls.hoursToFront = 22.0f;
		break;
	case 3:
		controls.hoursToFront = 9.0f;
		break;
	case 4:
		controls.farStorm = 1.0f;
		break;
	case 5:
		controls.valleyFog = 1.0f;
		break;
	case 6:
		controls.heat = 1.0f;
		controls.hoursSinceRain = 72.0f;
		break;
	case 7:
		controls.heat = 0.0f;
		controls.hoursSinceRain = 0.66f;
		break;
	default:
		break;
	}
	return controls;
}

const char* ShowcaseName(uint8_t step)
{
	static constexpr std::array<const char*, k_ShowcaseSteps> k_Names {"the day's own weather",
	                                                                   "a shower for a rainbow",
	                                                                   "cirrus before a front",
	                                                                   "a mackerel sky",
	                                                                   "a far thunderstorm",
	                                                                   "the valley fog",
	                                                                   "a hot haze",
	                                                                   "the clear air after rain"};
	return k_Names.at(step % k_ShowcaseSteps);
}

float FarFlash(double seconds)
{
	constexpr double k_Slot = 2.5;
	constexpr double k_PulseWidth = 0.035;
	float light = 0.0f;
	const auto slot = static_cast<int64_t>(std::floor(seconds / k_Slot));
	// A group of pulses can go on past the end of its slot, so look at the slot before too
	for (int64_t s = slot - 1; s <= slot; ++s)
	{
		if (Hash(s, 61u) > 0.55f)
		{
			continue;
		}
		const double start = (static_cast<double>(s) * k_Slot) + (1.8 * static_cast<double>(Hash(s, 67u)));
		const int pulses = 2 + static_cast<int>(Hash(s, 71u) * 2.99f);
		for (int k = 0; k < pulses; ++k)
		{
			const double at = start + (0.09 * k) + (0.05 * static_cast<double>(Hash(s * 8 + k, 73u)));
			const double x = (seconds - at) / k_PulseWidth;
			const float amplitude = 1.0f - (0.25f * static_cast<float>(k));
			light = std::max(light, amplitude * static_cast<float>(std::exp(-0.5 * x * x)));
		}
	}
	return light;
}

glm::vec3 SunDiscColour(float sunHeight)
{
	// The light that the air takes for each length of the path straight up: the molecules take most of the blue, and the
	// sea air's dust and the ozone take a little of each colour
	constexpr glm::vec3 k_Depth {0.13f, 0.20f, 0.36f};
	const float degrees = std::max(Degrees(sunHeight), -0.5f);
	// The length of the path through the air, in lengths of the path straight up (Kasten and Young)
	const float airMass =
	    1.0f / (std::max(std::sin(degrees / k_DegreesPerRadian), 0.0f) + (0.50572f * std::pow(degrees + 6.07995f, -1.6364f)));
	const glm::vec3 through {std::exp(-k_Depth.x * airMass), std::exp(-k_Depth.y * airMass), std::exp(-k_Depth.z * airMass)};
	return through / std::max(through.x, 1e-6f);
}

float EclipseSunHeight(float sunHeight, float darkness)
{
	// At totality the land is about as dark as at the end of the civil dusk, 6 degrees under the horizon
	constexpr float k_TotalityHeight = -0.1f;
	const float d = std::clamp(darkness, 0.0f, 1.0f);
	return sunHeight + ((std::min(k_TotalityHeight, sunHeight) - sunHeight) * d * d);
}

float GodRays(float sunHeight, float cloudCover)
{
	// The long path of a low sun through the mist makes the shafts bright. They need the sun over the horizon.
	const float low = (1.0f - Smoothstep(0.05f, 0.5f, sunHeight)) * Smoothstep(-0.04f, 0.02f, sunHeight);
	// Broken clouds give the most shafts: a clear sky has no gaps and a full cover has no sun
	const float broken = Smoothstep(0.15f, 0.45f, cloudCover) * (1.0f - Smoothstep(0.8f, 0.98f, cloudCover));
	return 1.0f + (1.5f * low) + (0.8f * broken * (0.5f + low));
}

} // namespace openblack::graphics::day_sky
