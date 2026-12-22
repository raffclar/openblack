/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <functional>
#include <span>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

/// The band of chevrons along a race track of Creature Isle, free of the game so that it can be tested alone. The file of
/// a track gives a loop of points. The band leaves the longest gap of the loop open, lies a little over the land and
/// its chevrons run along it.
namespace openblack::track_ribbon
{

/// Gives the height of the land at a place
using HeightAt = std::function<float(glm::vec2)>;

/// One corner of the band
struct Corner
{
	glm::vec3 position;
	glm::vec2 uv;
};

/// The middle of the band from the points of the track's loop. It starts after the longest gap between two points and
/// has one point less than the loop. Each point is on the land.
[[nodiscard]] std::vector<glm::vec3> Lay(std::span<const glm::vec3> loop, const HeightAt& heightAt);

/// The strips of the band at a time of the computer's clock. Each strip is pairs of corners, the left edge then the
/// right edge. A long track has more than one strip, and the picture starts again with each.
[[nodiscard]] std::vector<std::vector<Corner>> StripsAt(std::span<const glm::vec3> points, float width, uint32_t milliseconds);

} // namespace openblack::track_ribbon
