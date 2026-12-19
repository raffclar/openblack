/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "SkySystem.h"

#include <chrono>

#include "3D/LandLightFrame.h"
#include "3D/LandLightTable.h"
#include "3D/SkyFrame.h"
#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Common/MachineClock.h"
#include "ECS/Components/Sky.h"
#include "ECS/Registry.h"
#include "ECS/Systems/NightSkySystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "EngineConfig.h"
#include "Graphics/Atmosphere.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Visual/DetailLevel.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

glm::quat SkySystem::Observer()
{
	// EXPERIMENT (not for merge): far round the planet the sky is the sky over that place
	return Locator::camera::has_value() ? glm::conjugate(Locator::camera::value().GetPlanetFrame())
	                                    : glm::identity<glm::quat>();
}

void SkySystem::UpdateFrame(bool skyDrawn)
{
	// The temple hides the sun while the player is in it, and after that the sun shows again
	if (Locator::temple::has_value() && Locator::temple::value().Active())
	{
		_sunHidden = false;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto& skyClock = Locator::skyClockSystem::value();
	const auto& entities = skyClock.GetEntities();
	auto& dome = registry.Get<SkyDome>(entities.dome);
	const auto& clock = skyClock.GetClock();

	// The land's light of the frame, which the renderer builds its light table from, and its palette, which gives the
	// moon its colour
	const LandLightPalette* palette = nullptr;
	if (const auto& palettes = Locator::resources::value().GetLandLightPalettes();
	    palettes.Contains(LandLightPalette::k_Id.value()))
	{
		palette = &*palettes.Handle(LandLightPalette::k_Id.value());
	}
	// The date as the game reads it: the wall clock's, or the one a seeded run pinned
	const auto now = std::chrono::seconds(machine_clock::UnixTime());
	sky_frame::Update(
	    {
	        .scriptHour = clock.GetScriptTime(),
	        .unixTime = now.count(),
	        .ticks = machine_clock::Ticks(),
	        .landLight = FrameLandLightInputs(),
	        .palette = palette,
	        .fog = Locator::config::value().detail.fog,
	        .solarPath = Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled(),
	        .observer = Observer(),
	    },
	    dome, registry.Get<Sun>(entities.sun), registry.Get<Moon>(entities.moon));
	// EXPERIMENT (not for merge): the earth's shadow takes the moon's light in an eclipse of the moon
	if (Locator::nightSkySystem::has_value() && Locator::underwaterSystem::has_value() &&
	    Locator::underwaterSystem::value().IsEnabled())
	{
		registry.Get<Moon>(entities.moon).strength *= Locator::nightSkySystem::value().GetFrame().eclipseLight;
	}
	sky_frame::AdvanceDome(dome, skyClock.GetCurrentNightSkyType(), skyDrawn);
}

void SkySystem::JumpToClock()
{
	const auto& skyClock = Locator::skyClockSystem::value();
	Locator::entitiesRegistry::value().Get<SkyDome>(skyClock.GetEntities().dome).follow.Jump(skyClock.GetCurrentNightSkyType());
}

entt::entity SkySystem::GetDome() const
{
	return Locator::skyClockSystem::value().GetEntities().dome;
}

entt::entity SkySystem::GetSun() const
{
	return Locator::skyClockSystem::value().GetEntities().sun;
}

entt::entity SkySystem::GetMoon() const
{
	return Locator::skyClockSystem::value().GetEntities().moon;
}

graphics::sky_calendar::SkyTime SkySystem::GetSkyTime() const
{
	const float hour = Locator::skyClockSystem::value().GetClock().GetScriptTime();
	const auto* moon = Locator::entitiesRegistry::value().TryGet<const Moon>(GetMoon());
	if (moon != nullptr)
	{
		return sky_frame::SkyTimeOf(*moon, hour);
	}
	// Before the moon has an entity, the sky takes the date as the game reads it
	return {.julianDay = graphics::sky_calendar::JulianDay(machine_clock::UnixTime(), 0, hour),
	        .latitudeDegrees = graphics::atmosphere::k_LatitudeDegrees};
}
