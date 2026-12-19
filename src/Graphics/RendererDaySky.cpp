/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "RendererDaySky.h"

#include <cmath>
#include <cstdint>

#include <algorithm>

#include "ECS/Components/Sky.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/Systems/WindSystemInterface.h"
#include "Graphics/Atmosphere.h"
#include "Graphics/Moon.h"
#include "Graphics/ShaderProgram.h"
#include "Locator.h"

namespace openblack::graphics
{

DaySkyInputs DaySkyInputsFor(float hour, const ecs::components::Moon* moon, glm::vec3 eye, float wetness, float cloudCover)
{
	DaySkyInputs inputs;
	inputs.hour = hour;
	inputs.wetness = wetness;
	inputs.cloudCover = cloudCover;
	if (moon != nullptr)
	{
		const int64_t date = moon->dateOverride.value_or(moon->date);
		inputs.dayOfYear = atmosphere::DayOfYear(date, moon->passedDays);
		// The count of whole days since 1970, and the part of the day that the hour gives
		const auto wholeDays = static_cast<int64_t>(std::floor(static_cast<double>(date) / moon::k_SecondsPerDay));
		inputs.day =
		    static_cast<double>(wholeDays + moon->passedDays) + (static_cast<double>(std::clamp(hour, 0.0f, 24.0f)) / 24.0);
	}
	if (Locator::weatherSystem::has_value())
	{
		inputs.rain = static_cast<float>(Locator::weatherSystem::value().GetWeatherSmooth(eye).rain) / 100.0f;
	}
	if (Locator::windSystem::has_value())
	{
		inputs.wind = Locator::windSystem::value().VelocityAt({eye.x, eye.z});
	}
	return inputs;
}

void BindDaySky(const ShaderProgram& program, const DaySkyFrame& frame)
{
	if (!program.FindUniform("u_cloudHigh").has_value())
	{
		return;
	}
	program.SetUniformValue("u_cloudHigh", &frame.cloudHigh);
	program.SetUniformValue("u_skyEclipse", &frame.skyEclipse);
	program.SetUniformValue("u_dayMoon", &frame.moon);
	program.SetUniformValue("u_daySky", &frame.sky);
	program.SetUniformValue("u_dayStorm", &frame.storm);
	program.SetUniformValue("u_daySunColour", &frame.sunColour);
	program.SetUniformValue("u_dayWind", &frame.wind);
}

} // namespace openblack::graphics
