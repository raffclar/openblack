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
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "Gui/LogoEffect.h"

/// The view from an eye to a focus, also when the eye is exactly above or below the focus. The usual matrix has no
/// direction to the right there, so its values are not numbers. The game moves such a direction a little to the side, and
/// the view stays a view of numbers.
namespace openblack::camera_look
{

/// The direction is vertical when it goes less than this far along each axis of the ground
inline constexpr float k_VerticalLimit = 0.0001f;

/// Whether the eye looks straight up or straight down at the focus, or is on it
[[nodiscard]] inline bool IsVertical(const glm::vec3& eye, const glm::vec3& focus)
{
	return std::abs(focus.x - eye.x) < k_VerticalLimit && std::abs(focus.z - eye.z) < k_VerticalLimit;
}

/// The matrix from the world to the camera, with the up of the world up on the screen
[[nodiscard]] inline glm::mat4 LookAt(const glm::vec3& eye, const glm::vec3& focus)
{
	if (!IsVertical(eye, focus))
	{
		return glm::lookAt(eye, focus, glm::vec3(0.0f, 1.0f, 0.0f));
	}
	const auto view = logo_effect::LookAt(eye, focus);
	return {
	    glm::vec4(view.right.x, view.up.x, view.forward.x, 0.0f),
	    glm::vec4(view.right.y, view.up.y, view.forward.y, 0.0f),
	    glm::vec4(view.right.z, view.up.z, view.forward.z, 0.0f),
	    glm::vec4(view.offset, 1.0f),
	};
}

/// The direction of a vector. A vector with no length has no direction and stays zero, as in the game.
[[nodiscard]] inline glm::vec3 UnitOrZero(const glm::vec3& vector)
{
	return glm::dot(vector, vector) == 0.0f ? glm::vec3(0.0f) : glm::normalize(vector);
}

} // namespace openblack::camera_look
