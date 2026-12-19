/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS

#include <cstdint>

#include "ECS/Systems/NightSkySystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "Graphics/ShaderProgram.h"
#include "Locator.h"
#include "Renderer.h"

using namespace openblack;
using namespace openblack::graphics;

void Renderer::BindNightSky(const ShaderProgram& program) const
{
	// EXPERIMENT (not for merge): the night sky shows only with the experiment's stars on
	if (!Locator::nightSkySystem::has_value() || !program.FindUniform("u_nightSun").has_value())
	{
		return;
	}
	const bool shown =
	    !Locator::underwaterSystem::has_value() || Locator::underwaterSystem::value().IsEffectOn(underwater::Effect::Stars);
	ecs::systems::NightSkyFrame frame = Locator::nightSkySystem::value().GetFrame();
	if (!shown)
	{
		frame = {};
		for (auto& meteor : frame.meteors)
		{
			meteor.w = 99.0f;
		}
		for (auto& satellite : frame.satellites)
		{
			satellite.w = 99.0f;
		}
		for (auto& planet : frame.planets)
		{
			planet.w = 2000.0f;
		}
	}
	program.SetUniformValue("u_nightSun", &frame.sun);
	program.SetUniformArray("u_planets", frame.planets.data(), static_cast<uint16_t>(frame.planets.size()));
	program.SetUniformArray("u_meteors", frame.meteors.data(), static_cast<uint16_t>(frame.meteors.size()));
	program.SetUniformArray("u_satellites", frame.satellites.data(), static_cast<uint16_t>(frame.satellites.size()));
	program.SetUniformValue("u_moonOptics", &frame.moonOptics);
	program.SetUniformValue("u_nightGlow", &frame.glow);
}
