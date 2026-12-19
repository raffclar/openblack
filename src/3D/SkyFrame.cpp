/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SkyFrame.h"

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>

#include "3D/LandLightTable.h"
#include "Graphics/Atmosphere.h"
#include "Graphics/DaySky.h"

namespace openblack::sky_frame
{

namespace
{
/// EXPERIMENT (not for merge): the sun on its real path at an hour. None while it is too far under the horizon.
std::optional<graphics::sun::Placement> SunOnPath(const graphics::sky_calendar::SkyTime& time, const glm::quat& observer)
{
	const glm::vec3 towards = observer * graphics::atmosphere::SunTowards(time);
	const float alpha = graphics::atmosphere::SunStrength(towards.y);
	if (alpha <= 0.0f)
	{
		return std::nullopt;
	}
	return graphics::sun::Placement {.position = towards * graphics::atmosphere::k_SunDistance, .alpha = alpha};
}

/// EXPERIMENT (not for merge): the moon at its real place on the sky's calendar. Its light shows as the original game's
/// moon shows at the same height. It has a place down to a little under the horizon, so that the moon that looks like
/// the real moon can rise and set; its strength there is 0.
std::optional<graphics::moon::Placement> MoonOnPath(const graphics::sky_calendar::SkyTime& time, const glm::quat& observer)
{
	const glm::vec3 towards = observer * graphics::atmosphere::MoonTowards(time);
	if (towards.y < k_MoonSetSine)
	{
		return std::nullopt;
	}
	const glm::vec3 offset = towards * graphics::atmosphere::k_MoonDistance;
	const float alpha = std::clamp(std::floor((0.5f * offset.y) - 110.0f), 0.0f, 200.0f);
	return graphics::moon::Placement {.offset = offset, .alpha = alpha};
}

/// Reads the date for the moon's phase again once two seconds have gone by, or before it was ever read
void ReadMoonDate(ecs::components::Moon& moon, const Inputs& inputs)
{
	if (static_cast<int32_t>(inputs.ticks - moon.dateReadAt) > k_MoonDateReadInterval)
	{
		moon.dateReadAt = inputs.ticks;
		moon.date = 0;
	}
	if (moon.date == 0)
	{
		moon.date = inputs.unixTime;
	}
}
} // namespace

glm::vec3 Colour(uint32_t rgb)
{
	return glm::vec3(static_cast<float>((rgb >> 16u) & 0xFFu), static_cast<float>((rgb >> 8u) & 0xFFu),
	                 static_cast<float>(rgb & 0xFFu)) /
	       255.0f;
}

ecs::components::Moon MoonAt(float scriptHour, int64_t unixTime)
{
	return {
	    .phase = graphics::moon::Phase(unixTime),
	    .placement = graphics::moon::Place(scriptHour),
	};
}

void Update(const Inputs& inputs, ecs::components::SkyDome& dome, ecs::components::Sun& sun, ecs::components::Moon& moon)
{
	dome.landLight = inputs.landLight;
	if (inputs.palette != nullptr)
	{
		dome.overcast = inputs.landLight.overcast;
	}

	// EXPERIMENT (not for merge): count the days of the game, which move the sun and the moon forward on their real paths
	moon.passedDays += graphics::atmosphere::DaysStarted(moon.lastHour, inputs.scriptHour);
	moon.lastHour = inputs.scriptHour;
	// EXPERIMENT (not for merge): the sun stands at its real place on the date and the days that passed in the game
	if (inputs.solarPath)
	{
		ReadMoonDate(moon, inputs);
	}
	sun.placement = inputs.solarPath ? SunOnPath(SkyTimeOf(moon, inputs.scriptHour), inputs.observer)
	                                 : graphics::sun::Place(inputs.scriptHour);
	sun.strength =
	    sun.placement.has_value() ? sky_dome::ThroughOvercast(sun.placement->alpha, dome.overcast, inputs.fog) : 0.0f;
	// EXPERIMENT (not for merge): the sun on its real path takes the colour of its light through the air: gold low in
	// the morning and red at sunset. The original sun keeps its one warm colour.
	sun.colour = inputs.solarPath && sun.placement.has_value()
	                 ? graphics::day_sky::SunDiscColour(glm::normalize(sun.placement->position).y) * k_SunDiscBrightness
	                 : ecs::components::Sun {}.colour;

	const double monthFraction = inputs.solarPath ? MoonMonthFraction(moon, inputs.scriptHour) : 0.0;

	// The moon stands where the last turn put it
	moon.placement = inputs.solarPath ? MoonOnPath(SkyTimeOf(moon, inputs.scriptHour), inputs.observer)
	                                  : graphics::moon::PlaceAt(moon.turnOffset);
	moon.colour = Colour(inputs.palette != nullptr
	                         ? LandLightTable::GetMoonColour(*inputs.palette, inputs.landLight.skyType, inputs.landLight.sky)
	                         : 0xFFFFFFu);
	moon.strength =
	    moon.placement.has_value() ? sky_dome::ThroughOvercast(moon.placement->alpha, dome.overcast, inputs.fog) : 0.0f;
	if (inputs.solarPath)
	{
		moon.clearSky = sky_dome::ThroughOvercast(255.0f, dome.overcast, inputs.fog) / 255.0f;
		// The phase that shows is the phase of the moon's place on its path
		moon.phase = graphics::atmosphere::MoonPhase(monthFraction);
		return;
	}
	if (moon.strength <= 0.0f)
	{
		return;
	}
	ReadMoonDate(moon, inputs);
	moon.phase = graphics::moon::Phase(MoonDate(moon));
}

int64_t MoonDate(const ecs::components::Moon& moon)
{
	return moon.dateOverride.value_or(moon.date);
}

double MoonMonthFraction(const ecs::components::Moon& moon, float scriptHour)
{
	return graphics::atmosphere::MoonMonthFraction(MoonDate(moon), moon.passedDays, scriptHour);
}

graphics::sky_calendar::SkyTime SkyTimeOf(const ecs::components::Moon& moon, float scriptHour)
{
	return {.julianDay = graphics::sky_calendar::JulianDay(MoonDate(moon), moon.passedDays, scriptHour),
	        .latitudeDegrees = graphics::atmosphere::k_LatitudeDegrees};
}

glm::vec3 MoonTowards(const ecs::components::Moon& moon, float scriptHour)
{
	return graphics::atmosphere::MoonTowards(SkyTimeOf(moon, scriptHour));
}

void AdvanceDome(ecs::components::SkyDome& dome, float skyType, bool drawn)
{
	dome.frameRows = drawn ? dome.follow.Advance(skyType) : sky_dome::FrameRows {};
}

} // namespace openblack::sky_frame
