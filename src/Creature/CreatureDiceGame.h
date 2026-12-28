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

#include <vector>

#include <glm/vec2.hpp>

#include "Creature/CreatureIdleMind.h"

/// How a creature of Creature Isle plays dice, on its own or with another creature. It throws a die some times, and it
/// shows after each throw whether it likes the face.
namespace openblack::creature_dice_game
{

/// The creature throws the die from one time to this many times
constexpr uint32_t k_MostThrows = 4;
/// The creature throws the die this many times its own height further along each of the two axes of the land
constexpr float k_ThrowHeights = 0.8f;
/// The face that makes the creature happy
constexpr int32_t k_BestFace = 6;
/// The number of equal chances from which the creature picks its move after a throw
constexpr uint32_t k_ReactionLots = 10;

/// How many times the creature throws the die in one game, from one draw
[[nodiscard]] uint32_t Throws(const creature_mind::Random& random);

/// The animation that the creature plays after a throw, from one draw. The best face has three happy moves. Each other
/// face has three sad moves, and so has a die that shows no face.
[[nodiscard]] size_t ReactionTo(int32_t face, const creature_mind::Random& random);

/// A creature that plays
struct Player
{
	uint32_t creature {0};
	/// Where it stands on the land as it starts the game
	glm::vec2 point {0.0f};
	float height {0.0f};
	/// Its hand holds something as it starts the game
	bool handFull {false};
};

/// The game of one creature. Each throw has these steps:
/// 1. It picks up the die, as it looks at it. It does not do this step when its hand was full at the start of the game.
/// 2. It throws what it holds to a place near the place where it stood at the start.
/// 3. It watches the die fly, amazed. In the last throw, this is the main step.
/// 4. It waits until the die is on the map, as it looks at it.
/// 5. It shows whether it likes the face.
[[nodiscard]] std::vector<creature_mind::Step> PlayAlone(const Player& self, uint32_t die, const creature_mind::Random& random);

/// The game of two creatures. After each throw of its own, the creature orders the friend to do the same steps, one order
/// in each turn. It does not ask the friend first, and it does not wait for the friend. Each order stops the order before
/// it, so the friend does only the last one to its end: it shows whether it likes the face.
[[nodiscard]] std::vector<creature_mind::Step> PlayWithFriend(const Player& self, const Player& friendly, uint32_t die,
                                                              const creature_mind::Random& random);

} // namespace openblack::creature_dice_game
