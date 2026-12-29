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

#include <glm/vec3.hpp>

#include "3D/TempleInteriorInterface.h"
#include "Camera/DrawnPose.h"
#include "Camera/StartCamera.h"

/// The camera of a saved game. A save never keeps a point that is not made of numbers. An older save can have such a
/// point, and the load then gives the player a camera that works.
namespace openblack::camera_saved
{

/// Whether each coordinate of the point is a number that has an end
[[nodiscard]] inline bool IsUsable(const glm::vec3& point)
{
	return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

[[nodiscard]] inline bool IsUsable(const OutsideCamera& camera)
{
	return IsUsable(camera.origin) && IsUsable(camera.focus);
}

/// The camera that a save keeps. A point that is not usable changes to the last correct one, from which the player saw
/// the world.
[[nodiscard]] inline OutsideCamera ToSave(OutsideCamera camera, const camera_drawn::Pose& lastCorrect)
{
	if (!IsUsable(camera.origin))
	{
		camera.origin = lastCorrect.eye;
	}
	if (!IsUsable(camera.focus))
	{
		camera.focus = lastCorrect.focus;
	}
	return camera;
}

/// The camera over a place, as at the start of a land
[[nodiscard]] inline OutsideCamera Over(const glm::vec3& place)
{
	return {.origin = start_camera::OriginOver(place), .focus = place};
}

} // namespace openblack::camera_saved
