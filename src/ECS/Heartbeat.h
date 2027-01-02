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

#include <optional>
#include <span>
#include <unordered_map>

#include <glm/vec2.hpp>

#include "Common/Edition.h"
#include "Enums.h"

/// A player's heartbeat: how fast their god's heart beats, quickening with the danger their people are in. The beat's
/// pulse makes the temple's column of light throb; while the temple is destroyed a clock of its own drives it instead.
namespace openblack::ecs::heartbeat
{

/// The danger is measured afresh every this many turns
inline constexpr uint32_t k_MeasureEveryTurns = 10;
/// The rate the beat eases to: this much with no danger, and this much more at the most
inline constexpr float k_CalmRate = 30.0f;
inline constexpr float k_DangerRate = 70.0f;
/// Each turn the rate goes this share of the way to where the danger puts it
inline constexpr float k_RateEase = 0.1f;
/// Beats a second for each unit of rate
inline constexpr float k_BeatsPerRate = 0.025f;
/// The smoothed shares of the world's people and of the players' influence go this share of the way each measure
inline constexpr float k_ShareEase = 0.1f;
/// Kept from dividing by nothing
inline constexpr float k_ShareFloor = 0.001f;
/// An enemy creature this many cells from the nearest town, when that town is the player's, adds to the danger: all
/// it can within the near distance, less beyond, and nothing from the far distance on
inline constexpr uint32_t k_CreatureNearCells = 100;
inline constexpr uint32_t k_CreatureFarCells = 400;
/// A destruction clock turns to beats a second through these two rates per beat a second. The game multiplies by the
/// first as a float and then by the second as a double, in this sequence.
inline constexpr float k_OverrideRateFirst = 100.0f;
inline constexpr double k_OverrideRateSecond = 0.4;

struct State
{
	/// The danger last measured, 0 to 1
	float stress {0.0f};
	/// How fast it beats, against k_BeatsPerRate
	float rate {k_CalmRate};
	/// How far through a beat it is, 0 to 1
	float phase {0.0f};
	/// The beat's swell this turn and the last: 0 between beats, 1 at the top
	float pulse {0.0f};
	float previousPulse {0.0f};
	/// The smoothed share of the world's people who believe in the player, and of all influence over the player's
	float believerShare {0.0f};
	float influenceShare {0.0f};
	/// Beats a second the temple's destruction holds it at, none (0) when it beats as the danger has it
	float destructionBeats {0.0f};
};

/// What the danger is measured from
struct Danger
{
	/// The player's towns' raw desires for protection, added up
	float protectionDesire {0.0f};
	/// The share of the world's people who believe in the player now
	float believerShare {0.0f};
	/// All the players' influence over the player's own, none when the player has none
	float influenceShare {0.0f};
	/// For each other player's creature whose nearest town is the player's, how many cells it is from that town
	std::span<const uint32_t> creatureDistances;
};

/// Whether the danger is measured this turn
[[nodiscard]] bool IsMeasureTurn(uint32_t turn);

/// How far apart two cells are as the game measures a creature from a town: the longer way across plus half the
/// shorter, in whole cells
[[nodiscard]] uint32_t CellDistance(glm::ivec2 a, glm::ivec2 b);

/// What an enemy creature this many cells from one of the player's towns adds to the danger
[[nodiscard]] float CreatureDanger(uint32_t cells);

/// Measures the danger: the protection the towns want, the falls of the player's share of the people and of the
/// influence since the last measures, and the enemy creatures near the player's towns, kept between 0 and 1. The
/// smoothed shares move towards the new ones.
void Measure(State& state, const Danger& danger);

/// A turn of the beat: the rate eases towards the danger's (or is held by the destruction), the beat goes on by the
/// turn's length in milliseconds and the pulse is taken
void Step(State& state, uint32_t turnMilliseconds);

/// The pulse between the last turn and this one, a fraction of the way through the turn
[[nodiscard]] float Pulse(const State& state, float turnFraction);

/// The beats a second the temple's destruction holds the heart at, by how far into it the clock is: quickening from
/// about 0.64 to 1.27 over nineteen seconds, and to about 3.98 at twenty-five
[[nodiscard]] float DestructionBeats(float clock);

/// The heartbeat of this computer's player is heard from their temple, to this distance
inline constexpr float k_SoundReach = 500.0f;

/// The land on which no heartbeat is heard: the island of Creature Isle. Each land of the base game has the sound.
[[nodiscard]] constexpr std::optional<int32_t> SilentLandOf(edition::Edition edition) noexcept
{
	constexpr int32_t k_IslandNumber = 10;
	switch (edition)
	{
	case edition::Edition::Base:
		return std::nullopt;
	case edition::Edition::CreatureIsle:
		return k_IslandNumber;
	}
	return std::nullopt;
}

/// The playback rate of the heartbeat sound, in percent, after a turn of the beat: the beat's rate, cut to a whole
/// number. The sound plays only while the player's temple is built and its heart has life. In other conditions it is
/// none, and a sound that plays already continues as it is.
[[nodiscard]] std::optional<uint32_t> SoundPitchPercent(const State& state, bool templeBuilt, float heartLife);

/// The beats a second the heart is held at this turn: those of the temple being destroyed, else those it was held at
/// already. Only the destruction's end lets the heart go, so a temple that goes with its land while it is destroyed
/// leaves the heart held at its last beats on the next land, as in Black & White
[[nodiscard]] constexpr float HeldBeats(float held, std::optional<float> destruction)
{
	return destruction.value_or(held);
}

/// The players' hearts kept while one land goes, each to beat on as it was on the next land. Black & White's hearts
/// are the players', which outlast their lands: only a new game starts them calm
class KeptHearts
{
public:
	void Keep(PlayerNames player, const State& state) { _hearts.insert_or_assign(player, state); }
	/// A player's kept heart, handed over once; none when nothing was kept for them
	[[nodiscard]] std::optional<State> Take(PlayerNames player)
	{
		const auto found = _hearts.find(player);
		if (found == _hearts.end())
		{
			return std::nullopt;
		}
		const auto state = found->second;
		_hearts.erase(found);
		return state;
	}
	void Forget() { _hearts.clear(); }

private:
	std::unordered_map<PlayerNames, State> _hearts;
};

} // namespace openblack::ecs::heartbeat
