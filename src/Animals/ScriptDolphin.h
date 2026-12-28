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

#include <array>

#include <glm/vec2.hpp>

#include "Animals/DolphinMoves.h"

// The trip of a dolphin that a script of Creature Isle makes. The script gives the dolphin two places. The dolphin swims
// from one place to the other and back, and it waits at each place. Pure functions, tested on their own. A place is a map
// position (x, z) in the fixed units of the map.

namespace openblack::animals::script_dolphin
{

/// The row of the dolphin in the mobile objects of Creature Isle. The dolphin takes its model and its help texts from it.
inline constexpr uint32_t k_InfoRow = 32;

/// The map units that a new dolphin swims in one turn
inline constexpr int32_t k_StartSpeed = 18000;

/// How often a trip picks each move, in the order of dolphin_moves::Move. The dolphin swims one time in four, and it
/// moves on its tail three times in four. A trip never picks the other moves.
inline constexpr std::array<uint32_t, 6> k_MoveWeights {0, 1, 0, 3, 0, 0};

/// The sum of the weights of the moves: the range of the random number that picks a move
[[nodiscard]] constexpr uint32_t MoveWeightSum()
{
	uint32_t sum = 0;
	for (const auto weight : k_MoveWeights)
	{
		sum += weight;
	}
	return sum;
}

/// The move that a random number from 0 to MoveWeightSum() - 1 picks. A number past all the weights picks the swim.
[[nodiscard]] constexpr dolphin_moves::Move PickMove(uint32_t drawn)
{
	auto left = static_cast<int64_t>(drawn);
	for (size_t i = 0; i < k_MoveWeights.size(); ++i)
	{
		left -= k_MoveWeights.at(i);
		if (left < 0)
		{
			return static_cast<dolphin_moves::Move>(i);
		}
	}
	return dolphin_moves::Move::Swim;
}

/// The turns that a dolphin waits at the end of its trip, from a random number from 0 to 1 and the wait multiplier of
/// the scripts. Small numbers are more probable: 50 turns is the shortest wait and 229 turns the longest.
[[nodiscard]] int32_t WaitTurns(float drawn, float waitScale);

/// The speed of the next trip in map units a turn, from a random number from 0 to 1 and the speed multiplier of the
/// scripts. Without a multiplier, it is from 16000 to 31999.
[[nodiscard]] int32_t TripSpeed(float drawn, float speedScale);

/// Whether the dolphin is at the place: the flat distance is less than the speed of the dolphin
[[nodiscard]] bool Arrived(glm::ivec2 position, glm::ivec2 place, int32_t speed);

/// Whether the move takes the dolphin to its destination. The dolphin swims, moves on its tail or does a somersault. In
/// the other moves it stays where it is.
[[nodiscard]] constexpr bool Travels(dolphin_moves::Move move)
{
	return move == dolphin_moves::Move::Swim || move == dolphin_moves::Move::OnTail || move == dolphin_moves::Move::Somersault;
}

/// Whether the clip of the move plays by the ground that the speed of the dolphin covers. The clips of the head bob and
/// of the turn play by the clock.
[[nodiscard]] constexpr bool PlaysBySpeed(dolphin_moves::Move move)
{
	return move != dolphin_moves::Move::HeadBob && move != dolphin_moves::Move::TurnRound;
}

/// One turn of a move that travels
struct Step
{
	glm::ivec2 position;
	/// The dolphin got to its destination at the start of the turn. Then it stands on the destination.
	bool arrived;
};

/// One turn of a move that travels. The dolphin goes its speed in a straight line to the destination. When it is
/// already near the destination, it goes onto the destination.
[[nodiscard]] Step StepTowards(glm::ivec2 position, glm::ivec2 destination, int32_t speed);

/// The angle in radians that the dolphin faces when it starts a move to the place. On its tail, the dolphin faces away
/// from the place, so that it moves backwards.
[[nodiscard]] float Facing(glm::ivec2 position, glm::ivec2 place, dolphin_moves::Move move);

/// The angle about y with which the game draws a dolphin of this angle
[[nodiscard]] float DrawnAngle(float angle);

/// The colour that multiplies the light of a drawn dolphin, 0xRRGGBB, in steps of 1/256. The model has no texture. It has
/// only a colour, the grey 7F7F7F, which multiplies the light in steps of 1/255. This value gives the same grey in white
/// light.
inline constexpr uint32_t k_DrawnColour = 0x808080;

} // namespace openblack::animals::script_dolphin
