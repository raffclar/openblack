/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <vector>

#include <glm/vec3.hpp>

namespace openblack::ecs::components
{

/// The band of chevrons that a script of Creature Isle lays on the land along a race track (see track_ribbon)
struct TrackRibbon
{
	/// The points of the middle of the band, on the land
	std::vector<glm::vec3> points;
	/// The distance from the middle of the band to each of its edges
	float width {3.0f};
};

} // namespace openblack::ecs::components
