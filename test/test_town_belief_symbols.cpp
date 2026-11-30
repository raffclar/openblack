/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <array>
#include <bit>
#include <initializer_list>
#include <numbers>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "Particles/TownBeliefMaths.h"

using namespace openblack::particles::town_belief;

namespace
{
/// The numbers of the game's own effect file
Params FileParams()
{
	return {.radiusAt0 = 0.3f,
	        .radiusAt1 = 0.6f,
	        .speedAt0 = 1.0f,
	        .speedAt1 = 2.0f,
	        .scaleAt0 = 0.5f,
	        .scaleAt1 = 1.0f,
	        .heightAt1 = 2.0f,
	        .heightPerLevel = 2.5f,
	        .useFixedScale = true,
	        .fixedScale = 0.01f,
	        .timeBetweenFightsAt0 = 10.0f,
	        .timeBetweenFightsAt1 = 3.0f,
	        .fightDurationAt0 = 1.5f,
	        .fightDurationAt1 = 3.0f,
	        .speedUpDuringFight = 2.0f,
	        .fightFracWhenEmitting = 0.2f,
	        .angleSpeedPhaseSpeed = 0.2f};
}

/// Always the middle of the range asked for
float Middle(float min, float max)
{
	return (min + max) * 0.5f;
}
} // namespace

TEST(TownBeliefSymbols, BeliefIsShownBetweenNoneAndAll)
{
	EXPECT_FLOAT_EQ(Shown(-0.5f), 0.0f);
	EXPECT_FLOAT_EQ(Shown(0.4f), 0.4f);
	EXPECT_FLOAT_EQ(Shown(9.2f), 1.0f);
}

TEST(TownBeliefSymbols, RankCountsThePlayersBelievedInMoreTiesGoingToTheLater)
{
	std::array<float, k_PlayerCount> beliefs {};
	beliefs[0] = 0.1f;
	beliefs[7] = 0.3f;
	EXPECT_EQ(Rank(beliefs, 7), 0);
	EXPECT_EQ(Rank(beliefs, 0), 1);
	// Six players believed in as little as player two (nothing): all later ones rank above, and players one and eight
	EXPECT_EQ(Rank(beliefs, 1), 7);
	// Over all, belief is capped at one: two players over it tie, the later first
	beliefs[0] = 4.0f;
	beliefs[7] = 2.0f;
	EXPECT_EQ(Rank(beliefs, 7), 0);
	EXPECT_EQ(Rank(beliefs, 0), 1);
}

// A land ranks its 8 players only. The places of the later gods count only in a game that has them.
TEST(TownBeliefSymbols, RankCountsOnlyThePlayersOfTheGame)
{
	constexpr size_t k_GameOf32Gods = 33;
	std::array<float, k_GameOf32Gods> beliefs {};
	beliefs[0] = 0.1f;
	beliefs[7] = 0.3f;
	const std::span<const float> land = std::span<const float>(beliefs).first(k_PlayerCount);
	// The ranks of a land are the same as with a table of 8 places
	EXPECT_EQ(Rank(land, 7), 0);
	EXPECT_EQ(Rank(land, 0), 1);
	EXPECT_EQ(Rank(land, 1), 7);
	// With 33 players, the 31 players with no belief all rank below player one and the neutral player
	EXPECT_EQ(Rank(beliefs, 0), 1);
	// Player two ties with the 30 later players that have no belief, and each later one ranks above it
	EXPECT_EQ(Rank(beliefs, 1), 32);
	// A later god believed in most has its symbol over the totem
	beliefs[20] = 0.9f;
	EXPECT_EQ(Rank(beliefs, 20), 0);
	EXPECT_EQ(Rank(beliefs, 7), 1);
	EXPECT_EQ(Rank(beliefs, 2), 31);
}

// The ranks of all players from one sort are the ranks of each player alone, with ties, beliefs over one and no belief
TEST(TownBeliefSymbols, RanksGiveTheRankOfEachPlayer)
{
	constexpr size_t k_GameOf32Gods = 33;
	std::array<float, k_GameOf32Gods> beliefs {};
	for (size_t player = 0; player < beliefs.size(); ++player)
	{
		beliefs[player] = static_cast<float>((player * 7) % 5) * 0.3f;
	}
	beliefs[3] = -1.0f;
	beliefs[30] = 0.45f;
	for (const auto players : {size_t {0}, size_t {1}, static_cast<size_t>(k_PlayerCount), k_GameOf32Gods})
	{
		const auto some = std::span<const float>(beliefs).first(players);
		const auto ranks = Ranks(some);
		for (size_t player = 0; player < players; ++player)
		{
			EXPECT_EQ(ranks.at(player), Rank(some, player)) << "player " << player << " of " << players;
		}
		// The places after the players of the game hold no rank
		for (size_t player = players; player < ranks.size(); ++player)
		{
			EXPECT_EQ(ranks.at(player), 0) << "player " << player << " of " << players;
		}
	}
	// A belief that is not a number gives the same ranks as each rank found alone
	beliefs[5] = std::nanf("");
	const auto ranks = Ranks(beliefs);
	for (size_t player = 0; player < beliefs.size(); ++player)
	{
		EXPECT_EQ(ranks[player], Rank(beliefs, player)) << "player " << player;
	}
}

// Most players of a village have no belief. The ranks of the players with no belief, with a belief of minus zero or
// less than zero, are the ranks of each player alone.
TEST(TownBeliefSymbols, RanksOfPlayersWithNoBeliefGiveTheRankOfEachPlayer)
{
	constexpr size_t k_GameOf32Gods = 33;
	std::array<float, k_GameOf32Gods> beliefs {};
	beliefs[4] = -0.0f;
	beliefs[9] = -0.5f;
	beliefs[17] = -0.0f;
	beliefs[32] = -2.0f;
	// No player with a belief, then players with a belief after and between the players with none
	struct Believed
	{
		size_t player;
		float belief;
	};
	const std::array<std::vector<Believed>, 3> cases = {{
	    {},
	    {{.player = 31, .belief = 0.25f}, {.player = 2, .belief = 1.5f}},
	    {{.player = 0, .belief = 0.25f}, {.player = 17, .belief = 1.0f}, {.player = 32, .belief = 0.25f}},
	}};
	for (const auto& believed : cases)
	{
		auto some = beliefs;
		for (const auto& [player, belief] : believed)
		{
			some.at(player) = belief;
		}
		const auto ranks = Ranks(some);
		for (size_t player = 0; player < some.size(); ++player)
		{
			EXPECT_EQ(ranks.at(player), Rank(some, player)) << "player " << player;
		}
	}
}

TEST(TownBeliefSymbols, TheWayRoundGrowsWithTheCameraDistanceUpToTenTimes)
{
	const auto params = FileParams();
	EXPECT_FLOAT_EQ(DistanceScale(params, 40.0f), 1.0f);
	EXPECT_FLOAT_EQ(DistanceScale(params, 350.0f), 3.5f);
	EXPECT_FLOAT_EQ(DistanceScale(params, 5000.0f), 10.0f);
	auto unfixed = params;
	unfixed.useFixedScale = false;
	EXPECT_FLOAT_EQ(DistanceScale(unfixed, 5000.0f), 1.0f);
}

TEST(TownBeliefSymbols, TheMostBelievedSitsStillOverTheTotemSizedByItsBelief)
{
	const auto params = FileParams();
	Symbol symbol {.around = 1.0f, .tilt = 0.5f};
	const auto look = Step(symbol, params, 0.6f, 0, 0.1f, 1.0f, Middle);
	EXPECT_FLOAT_EQ(look.scale, 0.5f + 0.5f * 0.6f);
	EXPECT_FLOAT_EQ(look.offset.x, 0.0f);
	EXPECT_FLOAT_EQ(look.offset.y, 0.0f);
	EXPECT_FLOAT_EQ(look.offset.z, 0.0f);
	EXPECT_FLOAT_EQ(symbol.around, 1.0f);
	EXPECT_FLOAT_EQ(look.fight, 0.0f);
}

TEST(TownBeliefSymbols, ASymbolOfNoBeliefIsNotSeen)
{
	Symbol symbol;
	EXPECT_FLOAT_EQ(Step(symbol, FileParams(), 0.0f, 0, 0.1f, 1.0f, Middle).scale, 0.0f);
	EXPECT_FLOAT_EQ(Step(symbol, FileParams(), 0.0f, 3, 0.1f, 1.0f, Middle).scale, 0.0f);
}

TEST(TownBeliefSymbols, AnotherCirclesALevelUpForEachPlayerBelievedInMore)
{
	const auto params = FileParams();
	Symbol symbol;
	const float dt = 0.1f;
	const auto look = Step(symbol, params, 0.5f, 2, dt, 2.0f, Middle);
	const float radius = 0.45f;
	const float speed = 1.5f / radius;
	EXPECT_FLOAT_EQ(symbol.around, speed * dt);
	EXPECT_FLOAT_EQ(symbol.sway, dt * 0.2f);
	const float swayed = (std::cos(dt * 0.2f) + 1.0f) * 0.25f + 0.5f;
	EXPECT_NEAR(symbol.tilt, swayed * speed * dt * k_TiltShare, 1e-6f);
	EXPECT_NEAR(look.offset.x, std::cos(symbol.around) * std::cos(symbol.tilt) * radius * 2.0f, 1e-5f);
	EXPECT_NEAR(look.offset.y, (2.0f * 2.5f + std::sin(symbol.tilt) * radius) * 2.0f, 1e-5f);
	EXPECT_NEAR(look.offset.z, std::sin(symbol.around) * std::cos(symbol.tilt) * radius * 2.0f, 1e-5f);
}

TEST(TownBeliefSymbols, TheSecondFightsTheFirstNowAndThenComingDownToItsLevel)
{
	const auto params = FileParams();
	Symbol symbol;
	// The first step sets the clock: the wait and the length, each the usual times the random share
	auto look = Step(symbol, params, 0.0f, 1, 0.1f, 1.0f, Middle);
	EXPECT_FLOAT_EQ(symbol.untilFight, 10.0f);
	EXPECT_FLOAT_EQ(symbol.fightLength, 1.5f);
	EXPECT_FLOAT_EQ(look.fight, 0.0f);
	// Waiting out the next fight
	symbol.untilFight = 0.05f;
	look = Step(symbol, params, 0.0f, 1, 0.1f, 1.0f, Middle);
	EXPECT_FLOAT_EQ(look.fight, 0.0f);
	EXPECT_LE(symbol.untilFight, 0.0f);
	// Halfway into the fight it is at its height, down at the first's level
	symbol.intoFight = 0.65f;
	look = Step(symbol, params, 0.0f, 1, 0.1f, 1.0f, Middle);
	EXPECT_NEAR(look.fight, 1.0f - std::pow(0.75f / 1.5f * 2.0f - 1.0f, 2.0f), 1e-5f);
	EXPECT_NEAR(look.fight, 1.0f, 1e-5f);
	EXPECT_NEAR(look.offset.y, std::sin(symbol.tilt) * 0.3f, 1e-5f);
	EXPECT_TRUE(Sparking(params, look.fight));
	EXPECT_FALSE(Sparking(params, 0.2f));
	// The sparks swell again over the fight's swell: strongest on its way up and down, gone at its height
	EXPECT_EQ(SparkAlpha(0.5f), 255);
	EXPECT_EQ(SparkAlpha(look.fight), 0);
	EXPECT_EQ(SparkAlpha(0.0f), 0);
}

TEST(TownBeliefSymbols, AFightingSymbolCirclesFaster)
{
	const auto params = FileParams();
	Symbol calm {.untilFight = 5.0f};
	Symbol fighting {.untilFight = 0.0f, .intoFight = 0.65f, .fightLength = 1.5f};
	const auto calmLook = Step(calm, params, 0.0f, 1, 0.1f, 1.0f, Middle);
	EXPECT_FLOAT_EQ(calmLook.fight, 0.0f);
	const auto look = Step(fighting, params, 0.0f, 1, 0.1f, 1.0f, Middle);
	EXPECT_NEAR(fighting.around, calm.around * ((2.0f - 1.0f) * look.fight + 1.0f), 1e-5f);
}

// The symbols of a centre share one sway. Symbols with the same phase and symbols with other phases get the same
// bits as symbols that each find their own sway.
TEST(TownBeliefSymbols, ASharedSwayGivesTheSameBitsAsASwayForEachSymbol)
{
	const auto params = FileParams();
	constexpr int k_Symbols = 12;
	constexpr int k_Steps = 300;
	std::array<Symbol, k_Symbols> alone {};
	for (int s = 0; s < k_Symbols; ++s)
	{
		// The last symbols start at other phases, as after the start of a symbol for a later god
		alone.at(static_cast<size_t>(s)) = {.around = 0.4f * static_cast<float>(s),
		                                    .tilt = 0.3f * static_cast<float>(s),
		                                    .sway = s < 8 ? 0.0f : 0.7f * static_cast<float>(s),
		                                    .untilFight = 0.5f * static_cast<float>(s)};
	}
	auto shared = alone;
	for (int step = 0; step < k_Steps; ++step)
	{
		Sway sway;
		const float dt = 0.01f + 0.001f * static_cast<float>(step % 7);
		for (size_t s = 0; s < alone.size(); ++s)
		{
			const float belief = 0.1f * static_cast<float>(s % 10);
			const int rank = static_cast<int>(s % 4);
			const auto expected = Step(alone.at(s), params, belief, rank, dt, 1.5f, Middle);
			const auto actual = Step(shared.at(s), params, belief, rank, dt, 1.5f, Middle, sway);
			ASSERT_EQ(std::bit_cast<uint32_t>(actual.offset.x), std::bit_cast<uint32_t>(expected.offset.x)) << step;
			ASSERT_EQ(std::bit_cast<uint32_t>(actual.offset.y), std::bit_cast<uint32_t>(expected.offset.y)) << step;
			ASSERT_EQ(std::bit_cast<uint32_t>(actual.offset.z), std::bit_cast<uint32_t>(expected.offset.z)) << step;
			ASSERT_EQ(std::bit_cast<uint32_t>(actual.scale), std::bit_cast<uint32_t>(expected.scale)) << step;
			ASSERT_EQ(std::bit_cast<uint32_t>(actual.fight), std::bit_cast<uint32_t>(expected.fight)) << step;
			ASSERT_EQ(std::bit_cast<uint32_t>(shared.at(s).tilt), std::bit_cast<uint32_t>(alone.at(s).tilt)) << step;
			ASSERT_EQ(std::bit_cast<uint32_t>(shared.at(s).sway), std::bit_cast<uint32_t>(alone.at(s).sway)) << step;
		}
	}
}
