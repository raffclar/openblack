/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <vector>

#include <glm/mat4x4.hpp>

namespace openblack::ecs::components
{

/// In Creature Isle, the mouth of a creature that says a line. Only this computer shows it: the mouth moves with the
/// sound that this computer plays. The world does not read it. The drawn body shows the mouth in place of the face.
/// The component goes when the line ends.
struct CreatureMouth
{
	/// The world save and the world parts that the server sends do not keep it, as the game does not save the mouth
	static constexpr bool k_LocalOnly = true;

	/// How far the mouth opens, from 0 to 1. The drawn body shows the frame of the mouth clip for it.
	float opening {0.0f};
	/// The bones in the world of the body with no face, posed at the end of each of the last two game turns, the older
	/// pose first. They are empty until a turn poses them.
	std::vector<glm::mat4> olderTurnPose;
	std::vector<glm::mat4> newerTurnPose;
};

} // namespace openblack::ecs::components
