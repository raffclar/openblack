/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HandLight.h"

#include <cmath>

#include <algorithm>
#include <array>

namespace openblack::graphics
{

namespace
{

/// The number of the island of Creature Isle
constexpr int32_t k_IslandNumber = 10;
/// The places of the fixed lights of the island, in the order that the game casts them
constexpr std::array<glm::vec2, 9> k_IslandLights {{
    {1261.49f, 1032.73f},
    {668.15f, 1445.0f},
    {759.0f, 1343.0f},
    {3455.19f, 2673.49f},
    {3663.35f, 3017.39f},
    {3423.42f, 2779.24f},
    {3415.58f, 2910.63f},
    {3355.29f, 2881.53f},
    {3581.06f, 2770.4f},
}};

} // namespace

glm::vec2 HandLight::GetOrigin(glm::vec3 handPosition)
{
	constexpr auto k_HalfWidth = static_cast<float>(k_Size - 1) * k_Spacing * 0.5f;
	return glm::vec2(handPosition.x, handPosition.z) - k_HalfWidth;
}

std::span<const glm::vec2> HandLight::FixedLights(edition::Edition edition, int32_t landNumber) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return landNumber == k_IslandNumber ? std::span<const glm::vec2>(k_IslandLights) : std::span<const glm::vec2> {};
	}
	return {};
}

float HandLight::GetStrength(uint32_t landColour)
{
	// The mean is a whole number, rounded down
	const auto mean =
	    static_cast<int32_t>(((landColour >> 16) & 0xFFu) + ((landColour >> 8) & 0xFFu) + (landColour & 0xFFu)) / 3;
	if (mean >= 120)
	{
		return 0.0f;
	}
	return std::clamp(static_cast<float>(120 - mean) * (1.0f / 15.0f), 0.0f, 1.0f);
}

} // namespace openblack::graphics
