/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "SkyClockSystem.h"

#include <utility>

#include "Camera/Camera.h"
#include "ECS/Registry.h"
#include "ECS/Systems/SkySystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "Graphics/Atmosphere.h"
#include "Graphics/DaySky.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

SkyClockSystem::SkyClockSystem()
{
	Initialize();
}

void SkyClockSystem::Initialize()
{
	_entities = archetypes::SkyArchetype::Create();
	if (!_kept.has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	registry.Get<SkyDome>(_entities.dome) = _kept->dome;
	registry.Get<DayNightCycle>(_entities.dome) = _kept->cycle;
	registry.Get<Sun>(_entities.sun) = _kept->sun;
	registry.Get<Moon>(_entities.moon) = _kept->moon;
	_kept.reset();
}

void SkyClockSystem::KeepForNextLand()
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(_entities.dome) || !registry.Valid(_entities.sun) || !registry.Valid(_entities.moon))
	{
		return;
	}
	_kept = Kept {
	    .dome = registry.Get<SkyDome>(_entities.dome),
	    .cycle = registry.Get<DayNightCycle>(_entities.dome),
	    .sun = registry.Get<Sun>(_entities.sun),
	    .moon = registry.Get<Moon>(_entities.moon),
	};
}

void SkyClockSystem::KeepShownDome()
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(_entities.dome))
	{
		_shownDome.reset();
		return;
	}
	const auto& dome = registry.Get<SkyDome>(_entities.dome);
	_shownDome = ShownDome {.follow = dome.follow, .frameRows = dome.frameRows};
}

void SkyClockSystem::FindAfterLoad()
{
	auto& registry = Locator::entitiesRegistry::value();
	_entities = {};
	_kept.reset();
	registry.Each<const SkyDome>([this](entt::entity entity, const SkyDome& /*dome*/) { _entities.dome = entity; });
	registry.Each<const Sun>([this](entt::entity entity, const Sun& /*sun*/) { _entities.sun = entity; });
	registry.Each<const Moon>([this](entt::entity entity, const Moon& /*moon*/) { _entities.moon = entity; });

	// The save keeps how far the dome of the computer that saved followed the sky, but not its picture. The picture
	// on this computer is the one that it drew before the load. Thus the dome continues as it was before the load.
	// With no dome before the load, the dome builds all of its picture again for the sky of the loaded clock.
	const auto shown = std::exchange(_shownDome, std::nullopt);
	if (!registry.Valid(_entities.dome))
	{
		return;
	}
	auto& dome = registry.Get<SkyDome>(_entities.dome);
	if (shown.has_value())
	{
		dome.follow = shown->follow;
		dome.frameRows = shown->frameRows;
		return;
	}
	dome.follow.Jump(GetCurrentNightSkyType());
	dome.frameRows = {};
}

void SkyClockSystem::ForceLoadedTime(const std::array<float, 4>& turnHoursBefore)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(_entities.dome))
	{
		return;
	}
	auto& clock = GetClock();
	clock.ForceVisualTime(clock.GetVisualTime());
	auto& dome = registry.Get<SkyDome>(_entities.dome);
	dome.follow.Jump(DayNightClock::NightSkyType(clock.GetVisualTime(), turnHoursBefore));
	dome.frameRows = {};
}

void SkyClockSystem::StartLandClock()
{
	if (std::exchange(_landClockStarted, true))
	{
		return;
	}
	GetClock().Reset();
	SetCycle({
	    .duration = DayNightClock::k_DefaultDuration,
	    .night = DayNightClock::k_DefaultNight,
	    .change = DayNightClock::k_DefaultChange,
	});
	SetTime(GetClock().GetScriptTime());
}

void SkyClockSystem::ProcessTurn()
{
	GetClock().ProcessTurn();
}

void SkyClockSystem::PlaceMoon()
{
	Locator::entitiesRegistry::value().Get<Moon>(_entities.moon).turnOffset =
	    graphics::moon::Offset(GetClock().GetScriptTime());
}

void SkyClockSystem::SetTime(float time)
{
	GetClock().SetScriptTime(time);
	// The shown dome jumps to the new sky at once. A computer that does not show the sky has no dome to build.
	if (Locator::skySystem::has_value())
	{
		Locator::skySystem::value().JumpToClock();
	}
}

float SkyClockSystem::GetCurrentSkyType() const
{
	const auto& clock = GetClock();
	// EXPERIMENT (not for merge): with the water experiment on, the sky's type follows the height of the sun on its real
	// path
	if (Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled())
	{
		// Far round the planet the sky is the sky over that place
		const auto observer = Locator::camera::has_value() ? glm::conjugate(Locator::camera::value().GetPlanetFrame())
		                                                   : glm::identity<glm::quat>();
		const auto time =
		    Locator::skySystem::has_value()
		        ? Locator::skySystem::value().GetSkyTime()
		        : graphics::sky_calendar::SkyTime {.julianDay = graphics::sky_calendar::JulianDay(0, 0, clock.GetScriptTime())};
		// An eclipse of the sun darkens the land as a dusk does
		const float sunHeight = (observer * graphics::atmosphere::SunTowards(time)).y;
		const float darkness = Locator::underwaterSystem::value().GetEclipseDarkness();
		return graphics::atmosphere::SkyTypeFromSun(graphics::day_sky::EclipseSunHeight(sunHeight, darkness));
	}
	return clock.SkyType(clock.GetVisualTime());
}

float SkyClockSystem::GetCurrentNightSkyType() const
{
	const auto& clock = GetClock();
	return clock.NightSkyType(clock.GetVisualTime());
}

DayNightClock& SkyClockSystem::GetClock()
{
	return Locator::entitiesRegistry::value().Get<DayNightCycle>(_entities.dome).clock;
}

const DayNightClock& SkyClockSystem::GetClock() const
{
	const auto& registry = Locator::entitiesRegistry::value();
	return registry.Get<DayNightCycle>(_entities.dome).clock;
}

void SkyClockSystem::SetCycle(DayCycle cycle)
{
	auto& dayNight = Locator::entitiesRegistry::value().Get<DayNightCycle>(_entities.dome);
	dayNight.cycle = cycle;
	dayNight.clock.SetCycle(cycle.duration, cycle.night, cycle.change);
}

DayCycle SkyClockSystem::GetCycle() const
{
	return Locator::entitiesRegistry::value().Get<DayNightCycle>(_entities.dome).cycle;
}
