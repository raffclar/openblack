/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <numbers>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

/// The aim of the cannon camera of Creature Isle, free of the game so that it can be tested alone. The camera stays
/// where it is. The mouse turns the view about the camera, in the limits of the heading and the pitch, and the camera
/// looks at a point in front of it.
namespace openblack::cannon_aim
{

/// The turn of the view for one count of the mouse's movement
constexpr float k_TurnPerMouseCount = 0.001f;
/// The camera looks at a point this far in front of it
constexpr float k_FocusDistance = 20.0f;

/// The limits of the aim. The heading is from the heading at the start.
struct Limits
{
	float lowestPitch {0.0f};
	float highestPitch {0.0f};
	float lowestHeading {0.0f};
	float highestHeading {0.0f};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.lowestPitch, self.highestPitch, self.lowestHeading, self.highestHeading);
	}
};

/// The limits that START_CANNON_CAMERA gives: 60 degrees up to 1.5 down, and a half turn to each side
constexpr Limits k_ScriptLimits {
    .lowestPitch = -1.04719758f,
    .highestPitch = 1.5f,
    .lowestHeading = -std::numbers::pi_v<float>,
    .highestHeading = std::numbers::pi_v<float>,
};

/// The aim of the camera
struct Aim
{
	Limits limits;
	/// The heading of the camera when the aim started
	float startHeading {0.0f};
	/// The heading from the start heading
	float heading {0.0f};
	float pitch {0.0f};
	/// The power of the shot on the power bar, from 0 to 1
	float strength {0.0f};
	/// The part of the power bar that a script can fill. No script of Creature Isle changes it from 1.
	float percentage {1.0f};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.limits, self.startHeading, self.heading, self.pitch, self.strength, self.percentage);
	}
};

/// An angle in one half turn to each side: an angle out of it moves by one full turn
[[nodiscard]] float WrapAngle(float angle);

/// The aim starts from the heading and the pitch of the camera's view. The heading from the start is zero, and the
/// pitch goes into its limits.
[[nodiscard]] Aim Start(const glm::vec3& origin, const glm::vec3& focus, const Limits& limits);

/// The mouse's movement turns the view. A move to the right turns the heading and a move down turns the pitch. Each
/// angle goes into its limits.
void Turn(Aim& aim, glm::ivec2 mouseMove);

/// The point that the camera looks at, in front of the camera
[[nodiscard]] glm::vec3 Focus(const Aim& aim, const glm::vec3& origin);

/// The power of the shot: the value in 0 to 1
[[nodiscard]] float Strength(float value);

} // namespace openblack::cannon_aim
