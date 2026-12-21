/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cmath>
#include <cstdint>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include "Common/GUtilsDistance.h"

/// Rules of new script functions of Creature Isle. Each rule takes values only, so that a test needs no game.
namespace openblack::script::isle_native_rules
{

/// The lowest number that a score board keeps
constexpr int32_t k_LowestScore = -1;

/// The number that a score board keeps for a value of a script: the whole part of the value, and -1 at the lowest
[[nodiscard]] inline int32_t ScoreboardScore(float value) noexcept
{
	// The program cuts the value to a whole number toward zero
	const auto whole = static_cast<int32_t>(value);
	return whole < k_LowestScore ? k_LowestScore : whole;
}

/// Whether a fire on an object at a place is in the radius of a point. The distance is across the ground: the height
/// does not count. A fire at exactly the radius is not in it.
[[nodiscard]] inline bool InFireRadius(const glm::vec3& point, const glm::vec3& place, float radius)
{
	return gutils::Hypotenuse(place.x - point.x, place.z - point.z) < radius;
}

/// Whether a piece broken off a building is in the sphere of a radius round a point. The height counts. A piece at
/// exactly the radius is in it.
[[nodiscard]] inline bool InFragmentRadius(const glm::vec3& point, const glm::vec3& place, float radius)
{
	return glm::distance(place, point) <= radius;
}

} // namespace openblack::script::isle_native_rules
