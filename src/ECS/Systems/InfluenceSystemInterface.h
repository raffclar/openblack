/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <span>

#include <entt/entity/fwd.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/InfluenceCircle.h"
#include "3D/MapCoords.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"
#include "PlayerSlots.h"

namespace openblack::ecs::systems
{

namespace influence_rules
{
/// A player's influence power: the reach of their citadel, then the reach of each of their towns, then the reach of
/// each of their other sources, added in this order. A source of anti-influence also adds its reach, as in the game.
[[nodiscard]] inline float InfluencePowerOf(float citadelReach, std::span<const float> towns, std::span<const float> sources)
{
	float power = citadelReach;
	for (const float town : towns)
	{
		power += town;
	}
	for (const float source : sources)
	{
		power += source;
	}
	return power;
}

/// A player's share of the influence power of all the players: their noted power over the sum of the noted powers.
/// The sum adds the powers of all the players in the order of their numbers, the neutral player last. Nothing when
/// the sum is 0.
[[nodiscard]] inline std::optional<float> RelativeInfluencePower(float own, std::span<const float> allPlayers)
{
	float total = 0.0f;
	for (const float power : allPlayers)
	{
		total += power;
	}
	if (total == 0.0f)
	{
		return std::nullopt;
	}
	return own / total;
}

/// A player's influence at a place
struct PlayerInfluenceAt
{
	PlayerNames player {PlayerNames::NEUTRAL};
	float influence {0.0f};
};
/// The player of most influence at a place, the players in their order: the neutral player until a player has more
/// than no influence there, and a later player must have more than an earlier one to take the place
[[nodiscard]] inline PlayerNames MostInfluentialPlayer(std::span<const PlayerInfluenceAt> players)
{
	float best = 0.0f;
	PlayerNames most = PlayerNames::NEUTRAL;
	for (const auto& player : players)
	{
		if (player.influence > best)
		{
			best = player.influence;
			most = player.player;
		}
	}
	return most;
}
/// Whether a player is the player of most influence at a place, as MostInfluentialPlayer finds it with the players in
/// their order. The function asks for the influence of the player first. It asks for the influence of another player
/// only while the answer can change.
template <typename InfluenceOf>
[[nodiscard]] bool IsMostInfluentialPlayer(PlayerNames player, std::span<const PlayerNames> players, InfluenceOf&& influenceOf)
{
	if (std::ranges::find(players, player) == players.end())
	{
		return false;
	}
	const float own = influenceOf(player);
	if (!(own > 0.0f))
	{
		return false;
	}
	// An earlier player with the same influence keeps the place. A later player must have more influence to take it.
	return std::ranges::none_of(players, [player, own, &influenceOf](PlayerNames other) {
		if (other == player)
		{
			return false;
		}
		const float influence = influenceOf(other);
		return other < player ? influence >= own : influence > own;
	});
}
} // namespace influence_rules

/// The players' influence: how far their citadels and towns reach, and the border drawn round it
class InfluenceSystemInterface: public SavedStateInterface
{
public:
	~InfluenceSystemInterface() override = default;

	/// As a new land opens: no border yet
	virtual void Reset() = 0;
	/// Once a game turn: the towns' and citadels' reach, and the border drawn again every ten turns once one has moved
	virtual void ProcessTurn(uint32_t turn) = 0;
	/// Once a game turn for each god, in the input of the players: the hand of the god keeps a share of the god's influence
	/// past the border. It comes before the players and the computer minds act. The neutral player has no share.
	virtual void ProcessVirtualInfluence(PlayerNames /*player*/, uint32_t /*turn*/) {}
	/// A town's turn starts: its influence goes back to its base influence. A town that a scaffold founded has none.
	virtual void StartTownInfluence(entt::entity /*town*/) {}
	/// After each building of a town takes its turn, the town adds the influence of that building to its sum. A town
	/// that a scaffold founded adds nothing.
	virtual void AddBuildingInfluence(entt::entity /*town*/, entt::entity /*building*/) {}
	/// The pass over the buildings of a town ends: the land's multiplier multiplies the sum
	virtual void FinishTownInfluence(entt::entity /*town*/) {}
	/// A town's turn ends: a change of the influence of a player's town marks the borders to be drawn again
	virtual void MarkTownInfluence(entt::entity /*town*/) {}
	/// A town has changed hands: the border is drawn again at its next turn for drawing
	virtual void BordersChanged() = 0;
	/// Once a frame: the border's texture scrolls with the game time, and while the game runs the hand crossing a border
	/// sends out a ripple and a sound, and the ripples grow and fade
	virtual void Update(std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Each frame this computer's hand is drawn: past the border, while it keeps some of its player's influence, it hums
	/// and lets out a mana path back towards the border; otherwise the hum is stopped. Neither changes while the hand is
	/// not drawn.
	virtual void ShowHandInfluence(std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Stops the hum of the hand past the border at once
	virtual void StopHandHum() = 0;

	/// How much a place is in a player's influence, from -1 to 1, as every rule of the game asks it: the player's own
	/// influence (see PlayerOwnInfluence). Where that is none or less, it is the own influence of the first ally, in the
	/// order of the player numbers, that lends its influence to the player and has some there, else none.
	[[nodiscard]] virtual float PlayerInfluence(PlayerNames player, const map_coords::MapCoords& position) const = 0;
	/// How much a place is in the influence of each player, by player number, as PlayerInfluence gives it
	[[nodiscard]] virtual std::array<float, player_slots::k_PlayerNumbers>
	PlayerInfluences(const map_coords::MapCoords& position) const
	{
		std::array<float, player_slots::k_PlayerNumbers> influences {};
		for (size_t index = 0; index < influences.size(); ++index)
		{
			influences.at(index) = PlayerInfluence(static_cast<PlayerNames>(index), position);
		}
		return influences;
	}
	/// How much a place is in a player's influence without the influence of allies. Near their hand it is what the hand
	/// keeps of their influence past the border, while it keeps any (see virtual_influence::Grant): the questions of a
	/// game turn measure from where the hand was at the turn, those asked between turns from where this computer's hand
	/// is now. Elsewhere it is their own influence (see PlayerRawInfluence).
	[[nodiscard]] virtual float PlayerOwnInfluence(PlayerNames player, const map_coords::MapCoords& position) const
	{
		return PlayerInfluence(player, position);
	}
	/// The same at a point, made a map position first
	[[nodiscard]] float PlayerInfluence(PlayerNames player, const glm::vec3& position) const
	{
		return PlayerInfluence(player, map_coords::FromMetres({position.x, position.z}));
	}
	/// How much the hand's own place is in its player's influence: while the hand keeps any of their influence past the
	/// border it counts as inside however far out it is, else it is their own influence there. Where that is none or
	/// less, an ally lends its influence as for PlayerInfluence. What the hand may do asks this.
	[[nodiscard]] virtual float HandPointInfluence(PlayerNames player, const map_coords::MapCoords& hand) const = 0;
	[[nodiscard]] bool IsHandInInfluence(PlayerNames player, const glm::vec3& hand) const
	{
		return HandPointInfluence(player, map_coords::FromMetres({hand.x, hand.z})) > 0.0f;
	}
	/// A player's own influence at a place, without what their hand keeps past the border: the reach of their citadel
	/// and of each of their towns and other sources whose reach it is within, measured as the game measures between map
	/// positions; none under another player's shield
	[[nodiscard]] virtual float PlayerRawInfluence(PlayerNames player, const map_coords::MapCoords& position) const = 0;
	[[nodiscard]] float PlayerRawInfluence(PlayerNames player, const glm::vec3& position) const
	{
		return PlayerRawInfluence(player, map_coords::FromMetres({position.x, position.z}));
	}
	/// The hand used what it holds on the land: what it keeps past the border wanes, or comes back, as for one more turn
	virtual void HeldThingUsedOnLand(PlayerNames player) = 0;
	/// Whether the game turn is being played: questions asked then measure from where the hands were at the turn
	virtual void SetInGameTurn(bool inGameTurn) = 0;
	/// The land is laid out: each player with a citadel has their influence power worked out once, before the first game
	/// turn, as a turn works it out. It sets the power and its running average, and puts one sample into the influence
	/// history.
	virtual void LandLaidOut() {}
	/// Fixes the reach of each citadel that has no fixed reach yet, in the order of the players. Only the game turn fixes
	/// the reaches, so every computer and the dedicated server keep them in the same order. A question does not fix them.
	virtual void FixCitadelReaches() = 0;
	/// The rings of influence that scripts made on things take the places of their things, and a ring whose thing is not
	/// there goes. The turn does this one time, before the players do their turns.
	virtual void ProcessRings() {}

	[[nodiscard]] virtual std::span<const influence::Circle> GetCircles() const = 0;
	/// Whether a player's border shows yet: from the first time their temple stands wholly built on the land
	[[nodiscard]] virtual bool IsBorderShown(PlayerNames player) const = 0;
	/// The turn of a player notes their influence power after their computer mind, as the game does. It sets the power
	/// and its running average, and puts one sample into the influence history.
	virtual void NoteInfluencePower(PlayerNames /*player*/) {}
	/// A player's influence power as their turn last noted it. All questions get this noted value. Thus a question before
	/// the turn of the player gets the power of the last turn.
	[[nodiscard]] virtual float InfluencePower(PlayerNames /*player*/) const { return 0.0f; }
	/// A player's share of the noted influence power of all the players, nothing when nobody has any power. In the
	/// turn of a player before the player notes the power, the share has the player's power of the last turn.
	[[nodiscard]] virtual std::optional<float> RelativeInfluencePower(PlayerNames /*player*/) const { return std::nullopt; }
	/// How far a player's citadel reaches with the land's multiplier, 0 when the player has no citadel
	[[nodiscard]] virtual float CitadelReachOf(PlayerNames /*player*/) const { return 0.0f; }
	[[nodiscard]] virtual glm::vec2 GetScrollOffset() const = 0;
	[[nodiscard]] virtual std::span<const influence::Ripple> GetRipples() const = 0;
	/// In Creature Isle, a script shows or hides the displays of influence on the land: the border outside the temple, the
	/// light columns of the towns and the temples, and the symbols of belief over the towns. They show when the game
	/// starts. A new land does not change this.
	virtual void SetDisplaysShown(bool /*shown*/) {}
	[[nodiscard]] virtual bool AreDisplaysShown() const { return true; }
};

} // namespace openblack::ecs::systems
