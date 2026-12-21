/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CannonAim.h"

#include "ScriptCameraModel.h"

namespace openblack::cannon_aim
{

namespace
{
/// The angle in its limits, after the wrap. An angle at a limit or past it is the limit.
float Limited(float angle, float lowest, float highest)
{
	const float wrapped = WrapAngle(angle);
	if (wrapped <= lowest)
	{
		return lowest;
	}
	return highest <= wrapped ? highest : wrapped;
}
} // namespace

float WrapAngle(float angle)
{
	constexpr float k_Half = std::numbers::pi_v<float>;
	constexpr float k_Full = 2.0f * std::numbers::pi_v<float>;
	if (angle > k_Half)
	{
		return angle - k_Full;
	}
	if (angle < -k_Half)
	{
		return angle + k_Full;
	}
	return angle;
}

Aim Start(const glm::vec3& origin, const glm::vec3& focus, const Limits& limits)
{
	const auto view = script_camera::HeadingAndPitchFromPoints(origin, focus);
	// The pitch goes into its limits with no wrap
	float pitch = view.pitch;
	if (pitch <= limits.lowestPitch)
	{
		pitch = limits.lowestPitch;
	}
	else if (!(pitch < limits.highestPitch))
	{
		pitch = limits.highestPitch;
	}
	return {.limits = limits, .startHeading = WrapAngle(view.heading), .heading = 0.0f, .pitch = pitch};
}

void Turn(Aim& aim, glm::ivec2 mouseMove)
{
	aim.pitch = Limited(static_cast<float>(mouseMove.y) * k_TurnPerMouseCount + aim.pitch, aim.limits.lowestPitch,
	                    aim.limits.highestPitch);
	aim.heading = Limited(static_cast<float>(mouseMove.x) * k_TurnPerMouseCount + aim.heading, aim.limits.lowestHeading,
	                      aim.limits.highestHeading);
}

glm::vec3 Focus(const Aim& aim, const glm::vec3& origin)
{
	// The point is behind the camera at a negative distance, so it is in front of the camera
	return script_camera::PointFromDistanceHeadingAndPitch(origin, -k_FocusDistance, aim.heading + aim.startHeading, aim.pitch);
}

float Strength(float value)
{
	if (value <= 0.0f)
	{
		return 0.0f;
	}
	return value >= 1.0f ? 1.0f : value;
}

} // namespace openblack::cannon_aim
