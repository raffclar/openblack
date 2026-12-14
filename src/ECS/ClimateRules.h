/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>

#include "3D/MapCoords.h"

/// The formulas of the climates and of the storms that they make, with the float steps of the game
namespace openblack::ecs::climate_rules
{

/// The raining days of a climate as a share of rain, which the climate compares with the limits of its season
[[nodiscard]] float RainedFor(int32_t rainingDays);

/// The wind of a climate (x, z) along its angle in radians. Usually the wind is the sum of the two limits of the season.
/// When the desire to rain is at half way or very near it, the wind is two times the lower limit.
[[nodiscard]] glm::vec2 Wind(float minimum, float maximum, float angle, float rainDesire);

/// How cloudy a new storm is, from 0 to 1, by its temperature: 1 at 30 degrees and less above and below it
[[nodiscard]] float StormCloud(int8_t temperature);

/// A share from 0 to 1 in whole percent, cut towards zero
[[nodiscard]] int8_t Percent(float share);

/// The snow percentage of a new storm with a temperature of 0 or more: all snow at 0, less snow as it gets warmer
[[nodiscard]] int8_t StormSnow(int8_t temperature);

/// The cell at a distance in cells and an angle in radians from the middle cell of a climate, cut towards zero
[[nodiscard]] glm::ivec2 CellNearMiddle(float angle, float distance, uint16_t middleX, uint16_t middleZ);

/// The radius of a new storm of a local climate before its limits: the distance along the ground from the corner of the
/// storm's cell to the exact middle of the climate, with the fraction of its cell, cut towards zero
[[nodiscard]] uint32_t LocalStormRadius(glm::ivec2 cell, const map_coords::MapCoords& centre);

/// The target temperature of a climate: the range of its season times the hour factor and the month factor. The game
/// multiplies the two factors first.
[[nodiscard]] float TargetTemperature(float minimum, float maximum, float hourFactor, float monthFactor);

/// The speed of the storms of a climate from the most wind of its season
[[nodiscard]] float StormSpeed(float mostWind);

/// The serial of a new climate: one more than the largest serial of the climates that exist. The first climate has the
/// serial 1. A climate from a save that has no serials has the serial 0.
[[nodiscard]] constexpr uint32_t NextClimateSerial(std::span<const uint32_t> serials)
{
	return (serials.empty() ? 0u : std::ranges::max(serials)) + 1u;
}

/// Puts the climates in the order of the list of the game, the newest first, by the serial of each climate. Climates
/// with the same serial keep the order that they had before.
template <typename T>
void SortClimatesNewestFirst(std::vector<std::pair<uint32_t, T>>& climates)
{
	std::ranges::stable_sort(climates, std::greater {}, &std::pair<uint32_t, T>::first);
}

/// Whether a new climate removes the climate that has the same index. Only a new global climate removes the old one,
/// with its storms. A new local climate does not remove an old local climate with the same index. The two climates
/// then both take their turns.
[[nodiscard]] constexpr bool NewClimateRemovesOld(int32_t index)
{
	return index == 0;
}

/// Finds the climate that has an index, in climates in the order of the list of the game, the newest first. The game
/// takes the first climate with the index, thus the newest climate with the index.
template <typename T, typename IndexOf>
[[nodiscard]] std::optional<T> FindNewestWithIndex(std::span<const std::pair<uint32_t, T>> newestFirst, int32_t index,
                                                   IndexOf&& indexOf)
{
	const auto found =
	    std::ranges::find_if(newestFirst, [index, &indexOf](const auto& entry) { return indexOf(entry.second) == index; });
	return found != newestFirst.end() ? std::optional<T> {found->second} : std::nullopt;
}

/// Walks the list of the storms of a climate in the order of the game, the newest first, and returns true when the
/// walk removed the last storm of the list. A storm that is not alive goes off the list. After a removal the walk
/// starts again at the second storm of the list. Thus the first storm does not get its turn when the removed storm was
/// first, and the storms between the first one and the removed one get a second turn.
template <typename Storm, typename Alive, typename Visit>
bool WalkClimateStorms(std::vector<Storm>& storms, Alive&& alive, Visit&& visit)
{
	std::size_t index = 0;
	while (index < storms.size())
	{
		if (!alive(storms[index]))
		{
			storms.erase(storms.begin() + static_cast<std::ptrdiff_t>(index));
			if (storms.empty())
			{
				return true;
			}
			index = 1;
			continue;
		}
		visit(storms[index]);
		++index;
	}
	return false;
}

/// The day of the year after each month ends, as the game counts its months: September, October and November have 30
/// days each, so the year has 364 days in its months
inline constexpr std::array<uint16_t, 12> k_MonthEnds = {31, 59, 90, 120, 151, 181, 212, 243, 273, 303, 333, 364};

/// The calendar of the game: the turn of 5 May 1998 at 18:05:30, counted from the year 0, and the seconds of one turn
struct Calendar
{
	double startTurn;
	float secondsPerTurn;
};

/// The calendar of the game, with the constants of the game
[[nodiscard]] Calendar MakeCalendar();

/// The days from the year 0 to a turn. The game adds the turn to the start in float precision, thus the days move on
/// in steps of some turns.
[[nodiscard]] float DaysFromStart(const Calendar& calendar, uint32_t turn);

/// The day of the month from the day of the year. A day of the year after the end of the last month counts from that
/// end, thus the last day and a quarter of the year are the days 0 and 1.
[[nodiscard]] float DayOfMonth(float dayOfYear);

} // namespace openblack::ecs::climate_rules
