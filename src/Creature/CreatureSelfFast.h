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
#include <optional>
#include <span>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Creature/CreatureIdleMind.h"

/// In Creature Isle, a creature casts the Fast miracle on itself before a long walk. The rules take values only, so that
/// a test needs no game.
namespace openblack::creature_self_fast
{

/// Whether the creatures of an edition cast Fast on themselves before a long walk
struct Rule
{
	bool castsBeforeLongWalk {false};

	bool operator==(const Rule&) const = default;
};
/// The rule of the edition
[[nodiscard]] constexpr Rule RuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.castsBeforeLongWalk = false};
	case edition::Edition::CreatureIsle:
		return {.castsBeforeLongWalk = true};
	}
	return {};
}

/// A walk is long when its end is more than this distance from the creature
inline constexpr float k_LongWalk = 800.0f;
/// The creature does not cast Fast on itself again before this time in seconds
inline constexpr uint32_t k_SecondsBetweenCasts = 60;

/// The game turns in the time between two casts, for turns of a length in milliseconds. The game counts whole turns in
/// a second.
[[nodiscard]] constexpr uint32_t TurnsBetweenCasts(uint32_t turnMilliseconds) noexcept
{
	return turnMilliseconds == 0 ? 0 : (1000 / turnMilliseconds) * k_SecondsBetweenCasts;
}

/// What the creature is when a new step of its agenda is a walk
struct Gate
{
	/// The creature is a tyke, or a player owns it
	bool tykeOrOwned {false};
	/// The game turn when it last cast Fast on itself before a walk, 0 for never, and the game turn now
	uint32_t lastCast {0};
	uint32_t turnNow {0};
	uint32_t turnMilliseconds {100};
	/// It knows the Fast miracle
	bool knowsFast {false};
	/// It holds nothing in its hand, and no script controls it
	bool holdsNothing {true};
	bool scriptControlled {false};
	/// Its sightings of the Fast miracle, and the sightings that it needs to know the miracle
	float seen {0.0f};
	float needed {0.0f};
	/// Its body can pay for the miracle
	bool canPay {false};
};

/// Whether the sightings are enough: at least the sightings needed less one, and at least one
[[nodiscard]] bool SeenEnough(float seen, float needed);

/// Whether the creature may cast Fast on itself before a long walk:
/// - it is a tyke, or a player owns it;
/// - it never did it, or it did it more than TurnsBetweenCasts ago;
/// - it knows Fast, it holds nothing, no script controls it, it saw Fast enough times, and it can pay for the miracle.
[[nodiscard]] bool MayCast(const Gate& gate);

/// What the rule must know of the world to measure a walk
struct Places
{
	/// The place of the creature
	glm::vec3 creature {0.0f};
	/// The height of the land at a point
	std::function<float(glm::vec2)> landHeight;
	/// The place of an object on the land, by its entity's number. None when the object is not there.
	std::function<std::optional<glm::vec2>(uint32_t)> objectPlace;
};

/// The first step of the agenda that is a long walk. Two sorts of walk count:
/// - a walk to a point, by the distance in three dimensions from the creature to the point on the land;
/// - a walk near an object, by the distance on the land from the creature to the object.
/// A walk to a point near the creature starts from the place of the creature.
[[nodiscard]] std::optional<size_t> FirstLongWalk(std::span<const creature_mind::Step> agenda, const Places& places);

/// Puts the step of the cast before the walk at the index. In an agenda with no main step, the last step stays the main
/// step. A cast counts as a main step, so in an agenda whose main step comes before the walk, the cast becomes the main
/// step.
void CastBefore(std::vector<creature_mind::Step>& agenda, size_t walk, creature_mind::Step cast);

} // namespace openblack::creature_self_fast
