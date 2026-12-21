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

#include <optional>

#include <glm/vec3.hpp>

/// The rule of GET_LANDING_POS in Creature Isle: where a thing lands when a throw sends it from where it is to a
/// target at a speed. The rule takes values only, so that a test needs no game.
namespace openblack::script::landing_pos
{

/// The time of one step of the throw, in seconds
constexpr float k_StepSeconds = 0.01f;
/// The fall speed that each step adds, gravity of 9.81 a second for one step
constexpr float k_GravityStep = 0.0981f;
/// The highest speed of the throw. Each step cuts a faster speed to this.
constexpr float k_HighestSpeed = 124.0f;
/// The throw stops after this time with no landing
constexpr float k_LongestSeconds = 60.0f;
/// The first test of the land comes after the throw has flown longer than this
constexpr float k_FirstTestSeconds = 1.0f;
/// The tests of the land come after a gap longer than this
constexpr float k_TestGapSeconds = 0.05f;

/// The speed at which the throw starts: toward the target at the speed. A target at the start gives no speed.
[[nodiscard]] inline glm::vec3 StartSpeed(const glm::vec3& start, const glm::vec3& target, float speed)
{
	const glm::vec3 way = target - start;
	if (way.x == 0.0f && way.y == 0.0f && way.z == 0.0f)
	{
		return way;
	}
	const float scale = speed / std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
	return way * scale;
}

/// Where the throw lands. The throw moves in steps. After the first test time, and then after each test gap, it
/// tests the land: when the land with the half height of the thing is above the thing, the thing lands there, at the
/// height of the land. A throw that comes down before the first test lands at the first test, under the land. Nothing
/// when the throw does not land in the longest time.
template <typename GroundAt>
[[nodiscard]] std::optional<glm::vec3> Landing(const glm::vec3& start, const glm::vec3& target, float speed, float halfHeight,
                                               GroundAt&& groundAt)
{
	glm::vec3 velocity = StartSpeed(start, target, speed);
	glm::vec3 position = start;
	constexpr float k_HighestSpeedSquared = k_HighestSpeed * k_HighestSpeed;
	float lastTest = k_FirstTestSeconds;
	float seconds = 0.0f;
	do
	{
		const float speedSquared = velocity.y * velocity.y + velocity.x * velocity.x + velocity.z * velocity.z;
		if (k_HighestSpeedSquared < speedSquared)
		{
			const float scale = k_HighestSpeed / std::sqrt(speedSquared);
			velocity.x = scale * velocity.x;
			velocity.y = scale * velocity.y;
			velocity.z = velocity.z * scale;
		}
		position += velocity * k_StepSeconds;
		velocity.y -= k_GravityStep;
		if (lastTest + k_TestGapSeconds < seconds)
		{
			lastTest = seconds;
			const float ground = groundAt(position.x, position.z);
			if (position.y < ground + halfHeight)
			{
				return glm::vec3(position.x, ground, position.z);
			}
		}
		seconds += k_StepSeconds;
	} while (seconds < k_LongestSeconds);
	return std::nullopt;
}

} // namespace openblack::script::landing_pos
