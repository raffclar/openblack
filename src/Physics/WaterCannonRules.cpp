/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WaterCannonRules.h"

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>

#include "Common/X87Angle.h"

using namespace openblack;

namespace
{
constexpr float k_QuarterTurn = 1.5707964f;
constexpr float k_SixthOfTurn = 1.0471976f;
/// The speeds in metres a second of a shot: along the land, and up for an aim of 1
constexpr float k_SpeedAlong = 80.0f;
constexpr float k_SpeedUp = 45.0f;
/// The place of the pivot in metres along the x and y axes of the cannon, before its scale
constexpr float k_PivotAlong = 2.0f;
constexpr float k_PivotUp = 4.2f;
/// The distance in metres from its cannon in which a shot that does not fly stays
constexpr float k_AtCannon = 1.0f;
} // namespace

water_cannon::Aim water_cannon::AimAt(float across, float down)
{
	return {.across = (0.5f - std::clamp(across, 0.0f, 1.0f)) * 2.0f, .up = 0.5f - std::clamp(down, 0.0f, 1.0f)};
}

float water_cannon::BarrelAngle(float cannonAngle, const Aim& aim)
{
	return cannonAngle + (k_SixthOfTurn * aim.across);
}

glm::mat3 water_cannon::BarrelTurn(float cannonAngle, const Aim& aim)
{
	return x87::GameTurnMatrix(-aim.up, BarrelAngle(cannonAngle, aim) + k_QuarterTurn, 0.0f);
}

glm::mat3 water_cannon::BaseTurn(const glm::mat3& cannonTurn)
{
	return cannonTurn * x87::GameUprightTurn(k_QuarterTurn);
}

glm::vec3 water_cannon::BarrelPivot(const glm::vec3& position, const glm::mat3& turn, float scale)
{
	return position + (turn * (glm::vec3(k_PivotAlong, k_PivotUp, 0.0f) * scale));
}

glm::vec3 water_cannon::ShotVelocity(float cannonAngle, const Aim& aim)
{
	const float angle = BarrelAngle(cannonAngle, aim);
	return {k_SpeedAlong * std::cos(angle), k_SpeedUp * aim.up, k_SpeedAlong * std::sin(angle)};
}

std::optional<water_cannon::Burst> water_cannon::Fire(const Burst& burst, uint32_t turn)
{
	if (turn - burst.pauseTurn <= k_PauseTurns)
	{
		return std::nullopt;
	}
	if (burst.shots + 1 == k_ShotsBeforePause)
	{
		return Burst {.pauseTurn = turn, .shots = 0};
	}
	return Burst {.pauseTurn = burst.pauseTurn, .shots = burst.shots + 1};
}

bool water_cannon::ShotStays(bool flying, float altitude, float distanceFromCannon)
{
	return (flying && altitude > 0.0f) || distanceFromCannon <= k_AtCannon;
}

bool water_cannon::Hits(const glm::vec3& shot, const glm::vec3& dolphin)
{
	return glm::distance(shot, dolphin) < k_HitDistance;
}
