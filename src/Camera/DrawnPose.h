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

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

/// The eye and the focus that the world camera draws from. These can be different from where the camera is: the frame
/// does not draw from an eye on its focus or below the land.
namespace openblack::camera_drawn
{

struct Pose
{
	glm::vec3 eye;
	glm::vec3 focus;
	/// The direction of the top of the screen. It is the world's up, except for the experiment's camera over the planet.
	glm::vec3 up {0.0f, 1.0f, 0.0f};
};

/// An eye nearer to its focus than this square of the distance moves away from the focus
inline constexpr float k_SmallestGapSquared = 0.001f;
/// How the eye moves away from a focus that is too near
inline constexpr glm::vec3 k_GapStep {-1.0f, 1.0f, 0.0f};
/// The eye stays this height above the land below it
inline constexpr float k_HeightAboveLand = 1.0f;

/// The eye and the focus that the view uses before the camera has a correct eye or focus
inline constexpr glm::vec3 k_FirstCorrectPoint {1000.0f, 0.0f, 1000.0f};

/// True when one or more of the coordinates of the point is not a number
[[nodiscard]] inline bool HasNaN(const glm::vec3& point)
{
	return std::isnan(point.x) || std::isnan(point.y) || std::isnan(point.z);
}

/// An eye or a focus with a coordinate that is not a number changes to the last correct one. The other point stays.
[[nodiscard]] inline Pose WithoutNaN(Pose pose, const Pose& lastCorrect)
{
	if (HasNaN(pose.eye))
	{
		pose.eye = lastCorrect.eye;
	}
	if (HasNaN(pose.focus))
	{
		pose.focus = lastCorrect.focus;
	}
	return pose;
}

/// The eye moves away from a focus that is almost at the same point, so that the view has a direction
[[nodiscard]] inline Pose Separate(Pose pose)
{
	const auto gap = pose.eye - pose.focus;
	// The game adds the squares in this order: y and z first, then x. Near the limit, a different order can give a
	// different result.
	const float gapSquared = ((gap.y * gap.y) + (gap.z * gap.z)) + (gap.x * gap.x);
	if (gapSquared < k_SmallestGapSquared)
	{
		pose.eye += k_GapStep;
	}
	return pose;
}

/// When the eye is lower than the height above the land, the eye moves vertically to that height. The focus moves the same
/// distance, thus the view keeps its direction. `land` is the height of the land below the eye.
[[nodiscard]] inline Pose AboveLand(Pose pose, float land)
{
	const float lift = land + k_HeightAboveLand - pose.eye.y;
	if (lift > 0.0f)
	{
		pose.eye.y += lift;
		pose.focus.y += lift;
	}
	return pose;
}

} // namespace openblack::camera_drawn
