/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include <glm/vec3.hpp>

/// EXPERIMENT (not for merge): the camera at the water line. The waves move up and down past the sea's level. When the
/// surface cuts the near plane of the view, part of the screen shows the view under the water and part the view above
/// it. Thus the camera stays out of the band where the waves can cut the near plane. It goes through the band only when
/// the player zooms through it on purpose: a zoom in dives under the water and a zoom out comes back up.
namespace openblack::water_line
{

/// The water's pass tests the surface at this many times the near plane's distance from the eye, so the band keeps
/// that much clearance from the waves
inline constexpr float k_NearReach = 1.5f;
/// The camera goes along its line of sight through the band only when the line goes down at least this steeply (the
/// sine of the angle). A flatter line would move the camera too far across the sea.
inline constexpr float k_SteepestSightShare = 0.3f;

/// The heights round the sea's level where the waves can cut the near plane of the view
struct Band
{
	float bottom {0.0f};
	float top {0.0f};
};

/// The band for a sea at `seaLevel`, with crests at most `highestCrest` over it and troughs at most `deepestTrough` under
/// it, and a near plane at most `nearPlane` from the eye
[[nodiscard]] Band WaveBand(float seaLevel, float highestCrest, float deepestTrough, float nearPlane);

/// A camera put out of the band
struct Moved
{
	glm::vec3 origin;
	glm::vec3 focus;
};

/// Keeps the camera out of the band, from where it was at the start of the frame (`originAtStart`) to where the step put
/// it (`origin`, looking at `focus`). `floor` is the lowest that the camera can go there, and `zoom` is the zoom of the
/// step (less than 0 to go nearer). None when the camera can stay where it is:
/// - Over land higher than the band, the band does not apply.
/// - A camera above the band stays above it, but a zoom in takes it under the band (a dive).
/// - A camera under the band stays under it, but a zoom out takes it over the band. A camera that the floor holds in
///   the band goes over it.
/// - A camera in the band at the start of the frame goes to the nearer side.
/// The camera goes through the band along its line of sight when the line is steep, else straight up or down. What it
/// looks at moves with it, so the view does not turn.
[[nodiscard]] std::optional<Moved> KeepOutOfBand(const Band& band, float floor, glm::vec3 originAtStart, glm::vec3 origin,
                                                 glm::vec3 focus, float zoom);

} // namespace openblack::water_line
