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
/// The steps in seconds of the flight that the mark uses, and the speed in metres a second that a step takes off
constexpr float k_FlightStep = 0.01f;
constexpr float k_FallOfStep = 0.0981f;
/// The largest speed of a thing that flies, in metres a second
constexpr float k_MostSpeed = 124.0f;
/// The flight looks for the land after this time, then each time after a pause, and it ends after the last time
constexpr float k_FirstLook = 1.0f;
constexpr float k_LookPause = 0.05f;
constexpr float k_LongestFlight = 60.0f;
/// The arrows of the mark: the size when they start to close, and the opacity that they get to. No picture is smaller
/// than the smallest size.
constexpr float k_ArrowSize = 15.0f;
constexpr float k_SmallestPicture = 0.0001f;
constexpr float k_ArrowFade = 250.0f;
constexpr float k_WholeByte = 255.0f;
/// The fall of a drop in metres a second for each second, its jump from the land, and its opacity
constexpr float k_DropFall = 9.8f;
constexpr float k_DropJump = -0.5f;
constexpr float k_DropFade = 64.0f;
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

glm::vec3 water_cannon::LandingPoint(glm::vec3 position, glm::vec3 velocity, const std::function<float(glm::vec2)>& landAt)
{
	float looked = k_FirstLook;
	float flown = 0.0f;
	while (flown < k_LongestFlight)
	{
		if (const float speed = glm::length(velocity); speed > k_MostSpeed)
		{
			velocity *= k_MostSpeed / speed;
		}
		position += velocity * k_FlightStep;
		velocity.y -= k_FallOfStep;
		if (looked + k_LookPause < flown)
		{
			looked = flown;
			if (const float land = landAt({position.x, position.z}); position.y < land)
			{
				return {position.x, land, position.z};
			}
		}
		flown += k_FlightStep;
	}
	return position;
}

water_cannon::Mark water_cannon::MarkAt(int32_t left)
{
	const float part = static_cast<float>(left) / static_cast<float>(Mark::k_Period);
	return {.arrowSize = std::max(part * k_ArrowSize, k_SmallestPicture),
	        .arrowOpacity = (k_WholeByte - std::trunc(part * k_ArrowFade)) / k_WholeByte};
}

water_cannon::Drop water_cannon::StepDrop(Drop drop, float seconds, const std::function<float(glm::vec2)>& landAt)
{
	drop.velocity.y -= seconds * k_DropFall;
	drop.position += drop.velocity * seconds;
	if (const float land = landAt({drop.position.x, drop.position.z}); land > drop.position.y && drop.velocity.y < 0.0f)
	{
		drop.velocity.y *= k_DropJump;
		drop.position.y = land;
	}
	drop.life -= seconds;
	return drop;
}

float water_cannon::DropSize(const Drop& drop)
{
	return std::max(std::clamp(drop.life, 0.0f, 1.0f) * drop.size, k_SmallestPicture);
}

float water_cannon::DropOpacity(float life)
{
	return std::clamp(std::trunc(life * k_DropFade), 0.0f, k_WholeByte) / k_WholeByte;
}
