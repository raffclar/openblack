/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "NightSkySystem.h"

#include <cmath>

#include <algorithm>
#include <numbers>

#include <glm/geometric.hpp>
#include <spdlog/spdlog.h>

#include "Graphics/Atmosphere.h"
#include "Graphics/NightSky.h"
#include "Graphics/RealMoon.h"
#include "Graphics/Stars.h"

using namespace openblack;
using namespace openblack::ecs::systems;
namespace night = openblack::graphics::night_sky;
namespace stars = openblack::graphics::stars;

namespace
{
/// A magnitude that no star or meteor has: the shader draws nothing for it
constexpr float k_None = 99.0f;
/// The rate of the debug storm of meteors, and how long it lasts. The rate is that of a strong storm, less than the
/// great storm of the Leonids in 1966.
constexpr double k_BurstZhr = 20000.0;
constexpr double k_BurstSeconds = 60.0;
/// The time that the eye keeps the light of a meteor's head, which draws its streak
constexpr double k_StreakSeconds = 0.12;

/// The point on the great circle from `a` to `b` at a part of the way
glm::vec3 Along(glm::vec3 a, glm::vec3 b, float part)
{
	const float angle = std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f));
	if (angle < 1e-5f)
	{
		return a;
	}
	return glm::normalize(((std::sin((1.0f - part) * angle) * a) + (std::sin(part * angle) * b)) / std::sin(angle));
}

float PackPlanet(const night::PlanetView& planet)
{
	const int entry = stars::ColourEntry(stars::TemperatureFromColourIndex(static_cast<float>(planet.colourIndex)));
	const float magnitude = std::clamp(static_cast<float>(planet.magnitude) + 6.0f, 0.0f, 20.0f);
	return (static_cast<float>(entry) * 2048.0f) + std::round(magnitude * 100.0f);
}
} // namespace

void NightSkySystem::UpdateFrame(const NightSkyInputs& inputs)
{
	NightSkyFrame frame;
	const double jd = inputs.time.julianDay;
	const glm::mat3& toCatalogue = inputs.worldToCatalogue;
	const glm::mat3 toWorld = glm::transpose(toCatalogue);
	const float sunSine = inputs.sunTowards.y;
	const float moonSine = inputs.moonTowards.y;

	// The eclipse of the moon: the debug eclipse, else the real shadow of the earth on this date
	if (_eclipseAsked)
	{
		_eclipseAsked = false;
		_eclipseStart = inputs.seconds;
	}
	std::optional<night::EarthShadow> shadow;
	if (_eclipseStart.has_value())
	{
		shadow = night::TriggeredShadow(inputs.seconds - *_eclipseStart);
		if (!shadow.has_value())
		{
			_eclipseStart.reset();
		}
	}
	if (!shadow.has_value())
	{
		shadow = night::EarthShadowAt(jd);
	}
	if (shadow->InShadow())
	{
		// The shader's axes are the moon's own east, which is the west of the sky, and the north
		frame.eclipse = {static_cast<float>(-shadow->shadowEast), static_cast<float>(shadow->shadowNorth),
		                 static_cast<float>(shadow->umbraRadius / shadow->moonRadius),
		                 static_cast<float>(shadow->penumbraRadius / shadow->moonRadius)};
		frame.eclipseLight = static_cast<float>(night::EclipsedMoonLight(*shadow));
	}

	// The moon's light on the sky, which hides the faint stars and the meteors, and lights the halo and the coronae
	const float moonLight =
	    inputs.moonPhaseLight * graphics::atmosphere::MoonThroughAir(moonSine) * inputs.clearSky * frame.eclipseLight;
	const float limit = stars::LimitingMagnitude(
	    {.sunSine = sunSine,
	     .moonLight = stars::MoonLight(inputs.moonPhaseLight * frame.eclipseLight, moonSine, inputs.clearSky),
	     .skyLuminance = stars::k_DarkSky,
	     .aboveAir = 0.0f});

	// The zodiacal light shows in a dark sky
	frame.sun = {toCatalogue * inputs.sunTowards, 1.0f};

	// The planets at their real places
	const auto planets = night::PlanetsAt(jd);
	for (size_t i = 0; i < planets.size(); ++i)
	{
		frame.planets.at(i) = {glm::vec3(planets.at(i).direction), PackPlanet(planets.at(i))};
	}

	// The meteors: the brightest first
	if (_burstAsked)
	{
		_burstAsked = false;
		_burstEnd = inputs.seconds + k_BurstSeconds;
	}
	const night::MeteorSkyInput meteorSky {
	    .julianDay = jd,
	    .catalogueToWorld = toWorld,
	    .limitingMagnitude = limit,
	    .burstZhr = inputs.seconds < _burstEnd ? k_BurstZhr : 0.0,
	    .dark = sunSine < std::sin(-10.0f * std::numbers::pi_v<float> / 180.0f),
	};
	frame.meteorRate = night::MeteorRate(meteorSky);
	auto meteors = night::MeteorsAt(inputs.seconds, meteorSky);
	std::ranges::sort(meteors, {}, &night::Meteor::magnitude);
	for (size_t i = 0; i < NightSkyFrame::k_Meteors; ++i)
	{
		auto& head = frame.meteors.at(2 * i);
		auto& tail = frame.meteors.at((2 * i) + 1);
		head = {0.0f, 0.0f, 1.0f, k_None};
		tail = {0.0f, 0.0f, 1.0f, 0.0f};
		if (i >= meteors.size())
		{
			continue;
		}
		const auto& meteor = meteors.at(i);
		const glm::vec3 start = toCatalogue * meteor.start;
		const glm::vec3 end = toCatalogue * meteor.end;
		const auto magnitude = night::MeteorMagnitudeAt(meteor, inputs.seconds);
		if (magnitude.has_value())
		{
			const auto part = static_cast<float>((inputs.seconds - meteor.startSeconds) / meteor.seconds);
			const auto behind =
			    static_cast<float>(std::max((inputs.seconds - k_StreakSeconds - meteor.startSeconds) / meteor.seconds, 0.0));
			head = {Along(start, end, part), static_cast<float>(*magnitude)};
			tail = {Along(start, end, std::min(behind, part)), static_cast<float>(meteor.speed)};
		}
		else if (meteor.trainSeconds > 0.0)
		{
			// The train glows on the whole path, and fades and spreads as the wind of the upper air takes it
			const double age = (inputs.seconds - meteor.startSeconds - meteor.seconds) / meteor.trainSeconds;
			head = {end, static_cast<float>(meteor.magnitude + 3.5 + (5.0 * age))};
			tail = {start, static_cast<float>(meteor.speed + 1000.0)};
		}
	}

	// The satellites that the sun lights
	const auto satellites =
	    night::SatellitesAt(inputs.seconds, inputs.sunTowards, night::k_SatellitesPerHour * (_manySatellites ? 10.0 : 1.0));
	size_t shown = 0;
	for (auto& satellite : frame.satellites)
	{
		satellite = {0.0f, 0.0f, 1.0f, k_None};
	}
	for (const auto& look : satellites)
	{
		if (look.magnitude.has_value() && shown < frame.satellites.size())
		{
			frame.satellites.at(shown++) = {toCatalogue * look.direction, static_cast<float>(*look.magnitude)};
		}
	}

	// The halo of the thin high cloud and the coronae of the mist round the moon
	const bool haloForced = _optics == MoonOpticsChoice::Halo || _optics == MoonOpticsChoice::Both;
	const bool coronaForced = _optics == MoonOpticsChoice::Corona || _optics == MoonOpticsChoice::Both;
	frame.moonOptics = {haloForced ? 1.0f : _thinHighCloud, coronaForced ? 1.0f : _mist, moonSine > 0.0f ? moonLight : 0.0f,
	                    10.0f};
	// The brightest planet shows only after the sun is 4 degrees under the horizon
	constexpr float k_NightSunSine = -0.07f;
	frame.glow = {_townGlow, sunSine < k_NightSunSine ? 1.0f : 0.0f, 0.0f, 0.0f};

	// The moon's size: its real distance, and the moon illusion near the horizon that makes the low autumn moon big
	const double meanDiameter = graphics::real_moon::k_ApparentDegrees * std::numbers::pi / 180.0;
	frame.moonScale = static_cast<float>(graphics::sky_calendar::MoonDiameter(inputs.time) / meanDiameter) *
	                  night::MoonIllusionScale(moonSine);
	_frame = frame;
}

void NightSkySystem::TriggerLunarEclipse()
{
	_eclipseAsked = true;
	SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Night sky: an eclipse of the moon starts (two minutes)");
}

void NightSkySystem::StartMeteorBurst()
{
	_burstAsked = true;
	SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Night sky: a storm of meteors starts (one minute)");
}

void NightSkySystem::SetWeather(float thinHighCloud, float mist)
{
	_thinHighCloud = std::clamp(thinHighCloud, 0.0f, 1.0f);
	_mist = std::clamp(mist, 0.0f, 1.0f);
}

size_t NightSkySystem::NextShowcase()
{
	_showcase = (_showcase + 1) % night::Showcases().size();
	return _showcase;
}

void NightSkySystem::Reset()
{
	_showcase = 0;
	_eclipseAsked = false;
	_eclipseStart.reset();
	_burstAsked = false;
	_burstEnd = -1.0;
	_optics = MoonOpticsChoice::Weather;
	_townGlow = 0.0f;
	_manySatellites = false;
}
