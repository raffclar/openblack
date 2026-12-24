/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TykeFollow.h"

#include <algorithm>
#include <limits>

using namespace openblack;
using namespace openblack::creature_tyke;
using creature_desires::Desire;

bool creature_tyke::HasBodyProblem(const Body& body)
{
	return static_cast<double>(body.life) < k_ProblemLowest || static_cast<double>(body.energy) < k_ProblemLowest ||
	       body.exhaustion > k_ProblemExhaustion;
}

std::optional<Desire> creature_tyke::BodyDesire(const Body& body)
{
	if (body.life < k_DesireLowest)
	{
		return Desire::RestoreHealth;
	}
	if (body.energy < k_DesireLowest)
	{
		return Desire::Hunger;
	}
	// The game takes the limit from 1 without a round to a float
	if (static_cast<double>(body.exhaustion) > 1.0 - static_cast<double>(k_DesireLowest))
	{
		return Desire::Tiredness;
	}
	return std::nullopt;
}

float creature_tyke::KeptEnergy(float energy)
{
	return std::clamp(energy, 0.0f, 1.0f);
}

bool creature_tyke::Follows(const Follow& follow)
{
	return follow.follow && !follow.mimicking && follow.masterFromHome < follow.largestFromHome && !follow.partner &&
	       !follow.planForced;
}

float creature_tyke::AreaRadius(uint32_t age)
{
	return static_cast<float>(std::min(age, k_OldestAge)) + k_LeastRadius;
}

bool creature_tyke::WalksHome(const Home& home)
{
	return !home.walking && !home.teleporting && home.fromHome > home.largestFromHome && home.region == home.homeRegion;
}

std::optional<size_t> creature_tyke::TeleportStone(const RegionTeleport& teleport)
{
	if (teleport.teleporting || teleport.region == teleport.masterRegion)
	{
		return std::nullopt;
	}
	std::optional<size_t> nearest;
	float best = std::numeric_limits<float>::max();
	bool stoneAtMaster = false;
	for (size_t i = 0; i < teleport.stones.size(); ++i)
	{
		const auto& stone = teleport.stones[i];
		if (stone.region == teleport.region)
		{
			if (stone.distance < best)
			{
				best = stone.distance;
				nearest = i;
			}
		}
		else if (stone.region == teleport.masterRegion)
		{
			stoneAtMaster = true;
		}
	}
	return stoneAtMaster ? nearest : std::nullopt;
}

bool creature_tyke::ReturnsToTykeStage(const creature_desires::Desires& desires)
{
	for (size_t desire = 0; desire < creature_desires::k_DesireCount; ++desire)
	{
		if (desires.IsActivated(desire))
		{
			return false;
		}
	}
	return true;
}

bool creature_tyke::StopsForcedMove(bool bodyProblem, bool planForced, std::string_view action)
{
	return bodyProblem && planForced && action == k_StoppedMoveAction;
}
