/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GlowRings.h"

#include <cmath>

#include <algorithm>

#include "Common/X87.h"

namespace openblack::glow_rings
{

namespace
{
/// The rise of a ring takes 4096 milliseconds
constexpr float k_RisesPerMillisecond = 1.0f / 4096.0f;
/// How the size of a ring swings: with its place on the way up, and with the time
constexpr float k_SwingOfPlace = 7.0f;
constexpr float k_SwingOfTime = -12.3f;
constexpr float k_SwingShare = 0.25f;
constexpr float k_LeastSize = 0.0001f;
constexpr float k_FadeInEnd = 0.25f;
constexpr float k_FadeOutStart = 0.5f;

/// How much of its alpha a ring shows at its place on the way up, from 0 to 1
float Shown(float place)
{
	if (place < k_FadeInEnd)
	{
		return place / k_FadeInEnd;
	}
	return place > k_FadeOutStart ? (1.0f - place) / (1.0f - k_FadeOutStart) : 1.0f;
}
} // namespace

std::vector<Ring> RingsAt(const ecs::components::GlowRings& glow, uint32_t milliseconds)
{
	std::vector<Ring> rings;
	if (glow.count <= 0)
	{
		return rings;
	}
	rings.reserve(static_cast<size_t>(glow.count));
	const float time = static_cast<float>(milliseconds) * k_RisesPerMillisecond;
	const float swing = time * k_SwingOfTime;
	const float step = 1.0f / static_cast<float>(glow.count);
	const auto alpha = static_cast<float>(glow.colour >> 24u);
	float place = time - std::trunc(time);
	for (int32_t i = 0; i < glow.count; ++i)
	{
		const float size = (std::sin((place * k_SwingOfPlace) + swing) * k_SwingShare + (place + 1.0f)) * glow.ringSize;
		rings.push_back({.height = place * glow.riseHeight,
		                 .halfSize = std::max(size, k_LeastSize),
		                 .alpha = static_cast<uint8_t>(std::clamp(alpha * Shown(place), 0.0f, 255.0f))});
		place += step;
		if (place > 1.0f)
		{
			place -= 1.0f;
		}
	}
	return rings;
}

int32_t ScriptCount(float density)
{
	return x87::ToInteger(density);
}

float ScriptDensity(const ecs::components::GlowRings& glow)
{
	return static_cast<float>(glow.count);
}

uint32_t ScriptColour(float red, float green, float blue)
{
	const auto part = [](float value) { return static_cast<uint32_t>(static_cast<int32_t>(value)); };
	return 0xFF000000u | (part(red) << 16u) | (part(green) << 8u) | part(blue);
}

} // namespace openblack::glow_rings
