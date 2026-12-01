/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TownBeliefMaths.h"

#include <cmath>

#include <algorithm>
#include <bit>
#include <numbers>

#include "Common/ExactRemainder.h"
#include "Common/PortableMath.h"

namespace openblack::particles::town_belief
{

namespace
{
constexpr float k_TwoPi = 2.0f * std::numbers::pi_v<float>;
/// A fight's next wait and length are its usual ones times a random share between these
constexpr float k_RandomShareMin = 0.5f;
constexpr float k_RandomShareMax = 1.5f;

float Lerp(float at0, float at1, float belief)
{
	return (at1 - at0) * belief + at0;
}

/// Rises from 0 to 1 halfway through and falls back to 0 at the end
float Swell(float t)
{
	const float centred = std::clamp(t, 0.0f, 1.0f) * 2.0f - 1.0f;
	return 1.0f - centred * centred;
}

float Wrapped(float angle)
{
	return exact_remainder::Fmod(angle, k_TwoPi);
}
} // namespace

float Shown(float belief)
{
	return std::clamp(belief, 0.0f, 1.0f);
}

int Rank(std::span<const float> beliefs, size_t player)
{
	// A player that the game does not have has no place among the players
	if (player >= beliefs.size())
	{
		return 0;
	}
	const float mine = Shown(beliefs[player]);
	int rank = 0;
	for (size_t other = 0; other < beliefs.size(); ++other)
	{
		if (other == player)
		{
			continue;
		}
		const float theirs = Shown(beliefs[other]);
		if (mine < theirs || (mine == theirs && player < other))
		{
			++rank;
		}
	}
	return rank;
}

RankList Ranks(std::span<const float> beliefs)
{
	RankList ranks {};
	const size_t count = std::min(beliefs.size(), k_MostPlayers);
	std::array<float, k_MostPlayers> shownOf {};
	const auto shown = std::span(shownOf).first(count);
	std::ranges::transform(beliefs.first(count), shown.begin(), Shown);
	// A belief that is not a number does not order with the others, so each rank is then found alone. So is each rank of
	// more players than the list holds.
	if (beliefs.size() > k_MostPlayers || std::ranges::any_of(shown, [](float belief) { return std::isnan(belief); }))
	{
		for (size_t player = 0; player < count; ++player)
		{
			ranks.at(player) = Rank(beliefs, player);
		}
		return ranks;
	}
	// The most believed first, and of equal beliefs the later player first: a player's place in this order is the
	// count of players that rank above it. A village believes in most players not at all. Thus only the players with a
	// belief go through the sort. All the others share the belief 0, so they come after them, the later player first.
	std::array<size_t, k_MostPlayers> orderOf {};
	size_t believed = 0;
	for (size_t player = 0; player < count; ++player)
	{
		if (shown[player] > 0.0f)
		{
			orderOf.at(believed) = player;
			++believed;
		}
	}
	const auto order = std::span(orderOf).first(believed);
	std::ranges::sort(order, [&shown](size_t a, size_t b) { return shown[a] > shown[b] || (shown[a] == shown[b] && a > b); });
	for (size_t place = 0; place < believed; ++place)
	{
		ranks.at(order[place]) = static_cast<int>(place);
	}
	auto place = static_cast<int>(believed);
	for (size_t player = count; player > 0; --player)
	{
		if (!(shown[player - 1] > 0.0f))
		{
			ranks.at(player - 1) = place;
			++place;
		}
	}
	return ranks;
}

float DistanceScale(const Params& params, float distance)
{
	if (!params.useFixedScale)
	{
		return 1.0f;
	}
	const float scale = distance * params.fixedScale;
	if (scale <= 1.0f)
	{
		return 1.0f;
	}
	return std::min(scale, k_MaximumDistanceScale);
}

float Sway::Of(float phase)
{
	const auto bits = std::bit_cast<uint32_t>(phase);
	if (_phaseBits != bits)
	{
		_phaseBits = bits;
		_share = (portable_math::Cos(phase) + 1.0f) * 0.25f + 0.5f;
	}
	return _share;
}

Look Step(Symbol& symbol, const Params& params, float belief, int rank, float dt, float distanceScale,
          const std::function<float(float, float)>& random)
{
	Sway sway;
	return Step(symbol, params, belief, rank, dt, distanceScale, random, sway);
}

Look Step(Symbol& symbol, const Params& params, float belief, int rank, float dt, float distanceScale,
          const std::function<float(float, float)>& random, Sway& sway)
{
	const float shown = Shown(belief);
	Look look;
	look.scale = shown == 0.0f ? 0.0f : Lerp(params.scaleAt0, params.scaleAt1, shown);
	// The most believed sits still over the totem; the others circle at a speed across the ground
	float radius = 0.0f;
	float speed = 0.0f;
	if (rank != 0)
	{
		radius = Lerp(params.radiusAt0, params.radiusAt1, shown);
		speed = Lerp(params.speedAt0, params.speedAt1, shown) / radius;
		// The second most believed fights the first now and then
		if (rank == 1)
		{
			if (symbol.untilFight > 0.0f)
			{
				symbol.untilFight -= dt;
			}
			else
			{
				symbol.intoFight += dt;
				if (symbol.intoFight > symbol.fightLength)
				{
					symbol.untilFight = random(k_RandomShareMin, k_RandomShareMax) *
					                    Lerp(params.timeBetweenFightsAt0, params.timeBetweenFightsAt1, shown);
					symbol.intoFight = 0.0f;
					symbol.fightLength = random(k_RandomShareMin, k_RandomShareMax) *
					                     Lerp(params.fightDurationAt0, params.fightDurationAt1, shown);
				}
				look.fight = Swell(symbol.intoFight / symbol.fightLength);
			}
			speed *= (params.speedUpDuringFight - 1.0f) * look.fight + 1.0f;
		}
	}
	const float level = static_cast<float>(rank) * params.heightPerLevel;
	symbol.sway = Wrapped(symbol.sway + dt * params.angleSpeedPhaseSpeed);
	const float swayed = sway.Of(symbol.sway);
	symbol.tilt = Wrapped(symbol.tilt + swayed * speed * dt * k_TiltShare);
	symbol.around = Wrapped(symbol.around + speed * dt);
	const auto tilt = portable_math::SinCos(symbol.tilt);
	const auto around = portable_math::SinCos(symbol.around);
	const float flat = tilt.cos * radius;
	// Fighting, it comes down to the first's level
	look.offset =
	    glm::vec3(around.cos * flat, (1.0f - look.fight) * level + tilt.sin * radius, around.sin * flat) * distanceScale;
	return look;
}

uint8_t SparkAlpha(float fight)
{
	constexpr float k_ByteMax = 255.0f;
	return static_cast<uint8_t>(Swell(fight) * k_ByteMax);
}

bool Sparking(const Params& params, float fight)
{
	return fight > params.fightFracWhenEmitting;
}

} // namespace openblack::particles::town_belief
