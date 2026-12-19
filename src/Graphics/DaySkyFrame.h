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

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Graphics/DaySky.h"
#include "Graphics/SolarEclipse.h"

namespace openblack::graphics
{

/// EXPERIMENT (not for merge): the day sky of a frame, as the shaders take it (day_sky.sh)
struct DaySkyFrame
{
	day_sky::Weather weather;
	/// The eclipse of the sun that the eye sees now
	solar_eclipse::Local eclipse;
	/// x the cirrus, y the mist over the land, z the cirrus's height over the sea, w the mackerel sky
	glm::vec4 cloudHigh {0.0f};
	/// x the darkness of an eclipse, y the corona, z the moon's radius over the sun's, w 1 while the moon covers the sun
	glm::vec4 skyEclipse {0.0f};
	/// xyz the direction to the moon in an eclipse, w the sun's radius in radians
	glm::vec4 moon {0.0f, 1.0f, 0.0f, static_cast<float>(solar_eclipse::k_SunRadius)};
	/// x the rainbow, y the far storm, z the seconds of the game, w the heat haze
	glm::vec4 sky {0.0f};
	/// xyz the direction of the far storm, w the light of its flash
	glm::vec4 storm {1.0f, 0.0f, 0.0f, 0.0f};
	/// rgb the sun's light on the screen
	glm::vec4 sunColour {0.0f};
	/// xy the direction of the high wind, zw how far it has moved the high clouds
	glm::vec4 wind {1.0f, 0.0f, 0.0f, 0.0f};
	/// How strong the shafts of the sun's light through the clouds are, 1 at a high sun in a clear sky
	float godRays {1.0f};
};

/// EXPERIMENT (not for merge): what the renderer keeps of the day sky from frame to frame
struct DaySkyState
{
	/// The day (with its fraction) when it last rained over the camera
	std::optional<double> lastRainDay;
	/// How far the high wind has moved the high clouds
	glm::vec2 drift {0.0f};
	/// The last frame's weather, which sets the dust in the air of the next frame
	day_sky::Weather weather;
};

/// EXPERIMENT (not for merge): the places of the sun and the moon on the sky for the real eclipses, as the eye sees them
struct EclipseBodies
{
	/// The direction to the middle of the moon from the eye, with the moon's parallax
	glm::vec3 moonTowards {0.0f, 1.0f, 0.0f};
	/// The radii of the sun and the moon on the sky, in radians
	double sunRadius {solar_eclipse::k_SunRadius};
	double moonRadius {solar_eclipse::k_SunRadius};
};

/// EXPERIMENT (not for merge): what a frame of the day sky is worked out from
struct DaySkyInputs
{
	/// The hour, the day of the year, and the days since the start of the calendar with their fraction
	float hour {12.0f};
	int dayOfYear {79};
	double day {0.0};
	/// The rain over the camera and how wet the land is, 0 to 1
	float rain {0.0f};
	float wetness {0.0f};
	/// The direction to the sun
	glm::vec3 sunTowards {0.0f, 1.0f, 0.0f};
	/// The cover of the clouds, 0 to 1
	float cloudCover {0.0f};
	/// The seconds of the game, and the seconds since the last frame
	float seconds {0.0f};
	float elapsed {0.0f};
	/// The colour and strength of the sun's light on the screen
	glm::vec3 sunColour {1.0f};
	/// The direction in which the wind blows over the land
	glm::vec2 wind {1.0f, 0.0f};
	/// The height of the sea
	float seaLevel {0.0f};
};

/// The world units for each kilometre of height, and the height of the cirrus
inline constexpr float k_CirrusHeightKm = 9.0f;
/// The high wind moves the high clouds this many world units each second
inline constexpr float k_HighWindSpeed = 25.0f;

/// Works out the day sky of a frame. `started` is an eclipse that a debug control started, and `bodies` the sun and the
/// moon for the real eclipses (none when the calendar gives no moon).
[[nodiscard]] DaySkyFrame UpdateDaySky(DaySkyState& state, const DaySkyInputs& inputs, const day_sky::Controls& controls,
                                       const std::optional<solar_eclipse::Started>& started,
                                       const std::optional<EclipseBodies>& bodies);

} // namespace openblack::graphics
