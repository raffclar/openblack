/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WaterLine.h"

#include <glm/geometric.hpp>

namespace openblack
{

water_line::Band water_line::WaveBand(float seaLevel, float highestCrest, float deepestTrough, float nearPlane)
{
	const float clearance = k_NearReach * nearPlane;
	return {.bottom = seaLevel - deepestTrough - clearance, .top = seaLevel + highestCrest + clearance};
}

std::optional<water_line::Moved> water_line::KeepOutOfBand(const Band& band, float floor, glm::vec3 originAtStart,
                                                           glm::vec3 origin, glm::vec3 focus, float zoom)
{
	if (floor >= band.top)
	{
		return std::nullopt;
	}
	const bool startAbove = originAtStart.y >= band.top;
	const bool startUnder = originAtStart.y <= band.bottom;
	const bool roomUnder = floor <= band.bottom;
	// The side of the band that the camera goes to, or none when it stays where it is
	bool toTop = false;
	if (origin.y >= band.top)
	{
		return std::nullopt;
	}
	if (origin.y <= band.bottom)
	{
		// Under the band: a camera that was over it comes back up, unless it dives
		if (!startAbove || zoom < 0.0f)
		{
			return std::nullopt;
		}
		toTop = true;
	}
	else if (startAbove)
	{
		toTop = zoom >= 0.0f || !roomUnder;
	}
	else if (startUnder)
	{
		toTop = zoom > 0.0f || !roomUnder;
	}
	else
	{
		toTop = originAtStart.y >= 0.5f * (band.bottom + band.top) || !roomUnder;
	}

	const float target = toTop ? band.top : band.bottom;
	glm::vec3 shift {0.0f, target - origin.y, 0.0f};
	const auto line = focus - origin;
	const float length = glm::length(line);
	if (length > 0.0f)
	{
		const auto sight = line / length;
		// A steep line of sight: the dive goes on along it, and the camera comes back up along it
		if (-sight.y >= k_SteepestSightShare)
		{
			shift = sight * ((origin.y - target) / -sight.y);
		}
	}
	return Moved {.origin = origin + shift, .focus = focus + shift};
}

} // namespace openblack
