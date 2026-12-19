/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DaySkyFrame.h"

#include <cmath>

#include <algorithm>
#include <utility>

#include <glm/geometric.hpp>

namespace openblack::graphics
{

namespace
{
/// The world units for each kilometre (atmosphere::k_UnitsPerKilometre)
constexpr float k_UnitsPerKilometre = 949.0f;
/// Rain over this share counts as rain for the hours since the last rain
constexpr float k_RainThreshold = 0.05f;
/// The far storm stands this far round the horizon from the sun's side at most, in radians
constexpr float k_StormFromSun = 2.0f;

/// The eclipse that a debug control started, at the seconds of the game, with the moon's direction for the sun's
std::optional<std::pair<solar_eclipse::Local, glm::vec3>> StartedEclipseNow(const solar_eclipse::Started& started,
                                                                            float seconds, glm::vec3 sunTowards)
{
	const double progress = started.trigger.hold.value_or(
	    (static_cast<double>(seconds) - static_cast<double>(started.startSeconds)) / std::max(started.trigger.seconds, 1.0));
	if (progress < 0.0 || progress > 1.0)
	{
		return std::nullopt;
	}
	const auto place = solar_eclipse::TriggerAt(started.trigger, progress);
	const double separation = std::hypot(place.along, place.across);
	const auto local = solar_eclipse::LocalFor(separation, 1.0, place.moonRatio);
	return std::pair {local, solar_eclipse::TriggerMoonTowards(sunTowards, place)};
}
} // namespace

DaySkyFrame UpdateDaySky(DaySkyState& state, const DaySkyInputs& inputs, const day_sky::Controls& controls,
                         const std::optional<solar_eclipse::Started>& started, const std::optional<EclipseBodies>& bodies)
{
	DaySkyFrame frame;
	const glm::vec3 sun = glm::length(inputs.sunTowards) > 0.0f ? glm::normalize(inputs.sunTowards) : glm::vec3(0, 1, 0);

	// The hours since the last rain over the camera
	if (inputs.rain > k_RainThreshold || !state.lastRainDay.has_value())
	{
		state.lastRainDay = inputs.rain > k_RainThreshold ? inputs.day : inputs.day - 2.0;
	}
	const auto hoursSinceRain = static_cast<float>(std::max(inputs.day - *state.lastRainDay, 0.0) * 24.0);

	const day_sky::Inputs weatherInputs {
	    .hour = inputs.hour,
	    .dayOfYear = inputs.dayOfYear,
	    .day = inputs.day,
	    .rain = inputs.rain,
	    .wetness = inputs.wetness,
	    .sunHeight = sun.y,
	    .cloudCover = inputs.cloudCover,
	    .hoursSinceRain = hoursSinceRain,
	};
	frame.weather = day_sky::WeatherFor(weatherInputs, controls);
	state.weather = frame.weather;

	// The high wind moves the high clouds
	const glm::vec2 wind = glm::length(inputs.wind) > 1e-4f ? glm::normalize(inputs.wind) : glm::vec2(1.0f, 0.0f);
	state.drift -= wind * (k_HighWindSpeed * inputs.elapsed);
	frame.wind = {wind, state.drift};
	frame.cloudHigh = {frame.weather.cirrus, std::max(frame.weather.rainMist, frame.weather.valleyFog),
	                   inputs.seaLevel + (k_CirrusHeightKm * k_UnitsPerKilometre), frame.weather.mackerel};

	// The far storm stands on the side away from the sun so that the sun lights it, or across from it
	const float bearing = frame.weather.farStormBearing;
	const float sunBearing = std::atan2(sun.x, sun.z);
	// A storm that a control gives stands straight across from the sun
	const float turn = controls.farStorm.has_value() ? 0.0f : (bearing / (2.0f * day_sky::k_Pi)) - 0.5f;
	const float storm = sunBearing + day_sky::k_Pi + (k_StormFromSun * turn);
	const float flash = frame.weather.farStorm > 0.0f ? day_sky::FarFlash(inputs.seconds) : 0.0f;
	frame.storm = {std::sin(storm), 0.0f, std::cos(storm), flash * frame.weather.farStorm};
	frame.sky = {frame.weather.rainbow, frame.weather.farStorm, inputs.seconds, frame.weather.heat};
	frame.sunColour = {inputs.sunColour, 0.0f};
	frame.godRays = day_sky::GodRays(inputs.sunTowards.y, inputs.cloudCover);

	// The eclipse of the sun: the one that a debug control started, else the real one from the places of the sun and
	// the moon
	std::optional<std::pair<solar_eclipse::Local, glm::vec3>> eclipse;
	double sunRadius = solar_eclipse::k_SunRadius;
	double moonRatio = 1.0;
	if (started.has_value())
	{
		eclipse = StartedEclipseNow(*started, inputs.seconds, sun);
		if (eclipse.has_value())
		{
			moonRatio = solar_eclipse::TriggerAt(started->trigger, 0.5).moonRatio;
		}
	}
	if (!eclipse.has_value() && bodies.has_value())
	{
		const glm::vec3 moon = glm::normalize(bodies->moonTowards);
		// The chord between the two directions keeps its precision at the small angles of an eclipse
		const double chord = static_cast<double>(glm::length(sun - moon));
		const double separation = 2.0 * std::asin(std::clamp(chord * 0.5, 0.0, 1.0));
		if (separation < bodies->sunRadius + bodies->moonRadius)
		{
			eclipse = std::pair {solar_eclipse::LocalFor(separation, bodies->sunRadius, bodies->moonRadius), moon};
			sunRadius = bodies->sunRadius;
			moonRatio = bodies->moonRadius / bodies->sunRadius;
		}
	}
	if (eclipse.has_value())
	{
		// The sky goes dark only while the sun is up
		const float up = std::clamp((sun.y + 0.02f) / 0.06f, 0.0f, 1.0f);
		frame.eclipse = eclipse->first;
		frame.skyEclipse = {static_cast<float>(eclipse->first.darkness) * up, static_cast<float>(eclipse->first.corona) * up,
		                    static_cast<float>(moonRatio), 1.0f};
		frame.moon = {eclipse->second, static_cast<float>(sunRadius)};
	}
	return frame;
}

} // namespace openblack::graphics
