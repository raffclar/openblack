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
#include <cstdint>

#include <string>

#include <fmt/format.h>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include "Common/GUtilsDistance.h"

/// Rules of new script functions of Creature Isle. Each rule takes values only, so that a test needs no game.
namespace openblack::script::isle_native_rules
{

/// The lowest number that a score board keeps
constexpr int32_t k_LowestScore = -1;

/// The number that a score board keeps for a value of a script: the whole part of the value, and -1 at the lowest
[[nodiscard]] inline int32_t ScoreboardScore(float value) noexcept
{
	// The program cuts the value to a whole number toward zero
	const auto whole = static_cast<int32_t>(value);
	return whole < k_LowestScore ? k_LowestScore : whole;
}

/// Whether a fire on an object at a place is in the radius of a point. The distance is across the ground: the height
/// does not count. A fire at exactly the radius is not in it.
[[nodiscard]] inline bool InFireRadius(const glm::vec3& point, const glm::vec3& place, float radius)
{
	return gutils::Hypotenuse(place.x - point.x, place.z - point.z) < radius;
}

/// Whether a piece broken off a building is in the sphere of a radius round a point. The height counts. A piece at
/// exactly the radius is in it.
[[nodiscard]] inline bool InFragmentRadius(const glm::vec3& point, const glm::vec3& place, float radius)
{
	return glm::distance(place, point) <= radius;
}

/// The buttons of the mouse as the masks of SDL give them
constexpr uint32_t k_LeftButtonMask = 1U;
constexpr uint32_t k_RightButtonMask = 4U;

/// The value of MOUSE_DOWN. A left button that is down gives 1. A right button that is down gives 2, not 1. A script
/// that compares the value with 1 for the right button thus finds it up.
[[nodiscard]] constexpr uint32_t MouseDownValue(uint32_t buttonMasks, bool left) noexcept
{
	if (left)
	{
		return (buttonMasks & k_LeftButtonMask) != 0 ? 1U : 0U;
	}
	return (buttonMasks & k_RightButtonMask) != 0 ? 2U : 0U;
}

/// The place of the cursor as a share of the window, as GET_MOUSE_ACROSS and GET_MOUSE_DOWN give it: the place in pixels
/// over the size of the window. The left edge and the top edge give 0. A window of no size gives 0.
[[nodiscard]] constexpr float PointerShare(int32_t place, int32_t size) noexcept
{
	if (size <= 0)
	{
		return 0.0f;
	}
	return static_cast<float>(static_cast<double>(place) / static_cast<double>(size));
}

/// In Creature Isle, a creature can know the miracles below this number
constexpr uint32_t k_IsleMiracleCount = 44;
/// A tyke needs this share of the sightings of a miracle that needs no other miracle first
constexpr float k_TykeShareOfSightings = 0.3f;

/// What decides the sightings that a creature of Creature Isle needs to know a miracle
struct MiracleNeeds
{
	uint32_t miracle {0};
	/// The times to see the miracle, from the table of the miracles
	uint32_t timesToSee {0};
	/// The multiplier of the species of the creature
	float speciesMultiplier {1.0f};
	/// The creature is a tyke
	bool tyke {false};
	/// The miracle teaches nothing until the creature knows another miracle, as a power-up does
	bool needsAnotherMiracle {false};
};

/// The sightings that a creature of Creature Isle needs to know a miracle. The count is a float with no fraction.
/// - A miracle at or past k_IsleMiracleCount needs none.
/// - A grown creature needs the times to see by the multiplier of its species, rounded down.
/// - A tyke needs 30 percent of the times to see, rounded down, if the miracle needs no other miracle first. Else it
///   needs all of the times to see. The species does not count for a tyke.
[[nodiscard]] inline float IsleMiracleSightingsNeeded(const MiracleNeeds& needs)
{
	if (needs.miracle >= k_IsleMiracleCount)
	{
		return 0.0f;
	}
	const auto times = static_cast<float>(needs.timesToSee);
	float product = times * needs.speciesMultiplier;
	if (needs.tyke)
	{
		product = needs.needsAnotherMiracle ? times : times * k_TykeShareOfSightings;
	}
	return std::floor(product);
}

/// The skill of a creature in a miracle, from 0 to 1: the sightings so far over the sightings needed, at most 1. With no
/// sightings needed, the division gives the result of a float division by zero, which is then at most 1.
[[nodiscard]] inline float SpellSkill(uint32_t sightings, float needed)
{
	const float skill = static_cast<float>(sightings) / needed;
	return 1.0f < skill ? 1.0f : skill;
}

/// The light bulb number of a creature shows only after more than this many game turns since the last one
constexpr uint32_t k_LightbulbTurns = 100;

/// Whether the light bulb number shows at this turn, after the last one at another turn. The count of the turns has no
/// sign, so a turn before the last one also lets it show.
[[nodiscard]] constexpr bool LightbulbShows(uint32_t turn, uint32_t lastTurn) noexcept
{
	return turn - lastTurn > k_LightbulbTurns;
}

/// The text of the light bulb number: the value as a percent with no fraction, as "75%"
[[nodiscard]] inline std::string LightbulbText(float value)
{
	return fmt::format("{:.0f}%", static_cast<double>(value * 100.0f));
}

} // namespace openblack::script::isle_native_rules
