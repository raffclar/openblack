/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <span>

#include "Creature/CreatureObstacles.h"
#include "Enums.h"

/// In Creature Isle, some things have circles of their own for the route of a creature, in place of the circle of their
/// model. A creature can go into these things. The circles are the same for each creature.
namespace openblack::isle_obstacles
{

/// The row of the Dojo in the table of the island's buildings
constexpr uint32_t k_DojoRow = 0;

/// The four trees of the egg. A creature goes up to the trunk, so their width is this.
constexpr float k_EggTreeWidth = 1.0f;
[[nodiscard]] constexpr bool IsEggTree(FeatureInfo type) noexcept
{
	const auto row = static_cast<uint32_t>(type);
	return row == 89 || row == 91 || row == 92 || row == 93;
}

/// The end of the lane where the creature throws the ball
[[nodiscard]] constexpr bool IsBowlingEnd(FeatureInfo type) noexcept
{
	return static_cast<uint32_t>(type) == 95;
}

/// A small circle for each of the 18 plinths of the Dojo, with a way through between them, and the parts at its back
[[nodiscard]] std::span<const creature_obstacles::OutlineCircle> DojoOutline();
/// The ring of the stadium with its two ways in, the wall along its middle, and the four corners
[[nodiscard]] std::span<const creature_obstacles::OutlineCircle> StadiumOutline();
/// A back wall and two side walls, open at the front
[[nodiscard]] std::span<const creature_obstacles::OutlineCircle> BowlingEndOutline();

} // namespace openblack::isle_obstacles
