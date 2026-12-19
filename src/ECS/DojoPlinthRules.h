/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <algorithm>
#include <array>
#include <numbers>

// In Creature Isle, the Dojo shows a plinth with the head of a species for each member of the Brotherhood whose trial the
// player finished. A script raises a plinth: the plinth comes up out of the land in 3 seconds of game time. A plinth that
// did not rise is not shown. Pure rules, tested on their own.

namespace openblack::dojo_plinths
{

/// The Dojo has 18 plinths on a circle round its centre
constexpr uint32_t k_PlinthCount = 18;

/// The model of the head on each plinth, by its number in the model pack of Creature Isle: cow, wolf, gorilla, polar
/// bear, chicken, lion, sheep, ape, tiger, tortoise, rhino, mandrill, zebra, crocodile, bear, leopard, chimp, horse
constexpr std::array<uint32_t, k_PlinthCount> k_PackModels {13, 25, 15, 20, 11, 18, 22, 9,  23,
                                                            24, 21, 19, 26, 14, 10, 17, 12, 16};

/// The model pack number of the Dojo. Only a building with this model shows the plinths.
constexpr uint32_t k_DojoPackModel = 5;

/// The plinth that a script asks for: a number below 0 gives the first plinth, and a number after the last gives the
/// last plinth
[[nodiscard]] constexpr uint32_t PlinthOf(int32_t asked) noexcept
{
	if (asked < 0)
	{
		return 0;
	}
	return static_cast<uint32_t>(std::min(asked, static_cast<int32_t>(k_PlinthCount - 1)));
}

/// How far up a plinth is, from 0 (not shown) to 1 (all the way up). The raise starts it at this small value.
constexpr float k_StartRise = 0.0001f;
/// A plinth rises by this much in each millisecond of game time: all the way up in 3 seconds
constexpr float k_RisePerMs = 0.00033333333f;

/// The rise of a plinth after some milliseconds of game time. A plinth that did not start to rise stays down, and a
/// plinth stops at the top.
[[nodiscard]] constexpr float Rise(float rise, uint32_t frameMs) noexcept
{
	if (rise == 0.0f)
	{
		return rise;
	}
	const float next = (static_cast<float>(frameMs) * k_RisePerMs) + rise;
	return next < 1.0f ? next : 1.0f;
}

/// The plinths stand on a circle of this radius round the centre of the Dojo, each 20 degrees from the one before, the
/// first along the Dojo's own x axis
constexpr float k_Radius = 65.0f;
constexpr float k_AngleStep = 0.34906587f;

/// The angle of a plinth round the centre, in the Dojo's own axes. The game adds the step to the angle one plinth at a
/// time.
[[nodiscard]] constexpr float AngleOf(uint32_t plinth) noexcept
{
	float angle = 0.0f;
	for (uint32_t i = 0; i < plinth; ++i)
	{
		angle += k_AngleStep;
	}
	return angle;
}

/// The top of a plinth that is all the way up is this high above the land, and a plinth comes up from this far below
/// that height. The two heights change with the size of the Dojo.
constexpr float k_TopHeight = 4.0f;
constexpr float k_RiseHeight = 11.0f;

/// The height of the head's model above the land at a rise
[[nodiscard]] constexpr float HeightOf(float rise, float scale) noexcept
{
	return (k_TopHeight - ((1.0f - rise) * k_RiseHeight)) * scale;
}

/// The angle about the upright axis of the head on a plinth: the angle of the Dojo, plus the angle of the plinth, less
/// a quarter turn
[[nodiscard]] constexpr float HeadingOf(float dojoAngle, uint32_t plinth) noexcept
{
	return (dojoAngle + AngleOf(plinth)) - (std::numbers::pi_v<float> / 2.0f);
}

} // namespace openblack::dojo_plinths
