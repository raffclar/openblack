/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptDolphin.h"

#include "Common/GUtilsAngle.h"

using namespace openblack;
using namespace openblack::animals;

namespace
{
/// The constants of the rolls, as floats
constexpr float k_WaitSpread = -180.0f;
constexpr int32_t k_ShortestWait = 50;
constexpr float k_SpeedSpread = -16000.0f;
constexpr int32_t k_SlowestSpeed = 16000;
constexpr float k_HalfTurn = 3.14159274f;
constexpr float k_QuarterTurn = 1.57079637f;
} // namespace

int32_t script_dolphin::WaitTurns(float drawn, float waitScale)
{
	// The square makes the small numbers more probable. Each product rounds as a float, and each integer is truncated.
	const float squared = drawn * drawn;
	const auto spread = static_cast<int32_t>(squared * k_WaitSpread);
	return static_cast<int32_t>(static_cast<float>(k_ShortestWait - spread) * waitScale);
}

int32_t script_dolphin::TripSpeed(float drawn, float speedScale)
{
	const auto spread = static_cast<int32_t>(drawn * k_SpeedSpread);
	return static_cast<int32_t>(static_cast<float>(k_SlowestSpeed - spread) * speedScale);
}

bool script_dolphin::Arrived(glm::ivec2 position, glm::ivec2 place, int32_t speed)
{
	// The differences and the reach are floats, and the squares are compared
	const auto dx = static_cast<float>(position.x - place.x);
	const auto dz = static_cast<float>(position.y - place.y);
	const auto reach = static_cast<float>(speed);
	return reach * reach > (dz * dz) + (dx * dx);
}

script_dolphin::Step script_dolphin::StepTowards(glm::ivec2 position, glm::ivec2 destination, int32_t speed)
{
	// The step comes from the game's sine table, one sixteenth of the speed at a time
	const auto angle = gutils::GetAngleFromXZ(position, destination);
	const int32_t dx = ((speed >> 4) * gutils::Cos(angle)) >> 12;
	const int32_t dz = ((speed >> 4) * gutils::Sin(angle)) >> 12;
	if (Arrived(position, destination, speed))
	{
		return {.position = destination, .arrived = true};
	}
	return {.position = {position.x + dx, position.y + dz}, .arrived = false};
}

float script_dolphin::Facing(glm::ivec2 position, glm::ivec2 place, dolphin_moves::Move move)
{
	const float angle = gutils::ConvertGameAngleTo3D(gutils::GetAngleFromXZ(position, place));
	return move == dolphin_moves::Move::OnTail ? angle + k_HalfTurn : angle;
}

float script_dolphin::DrawnAngle(float angle)
{
	return angle + k_QuarterTurn;
}
