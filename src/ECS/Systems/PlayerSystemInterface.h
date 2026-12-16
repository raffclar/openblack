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

#include <array>
#include <optional>

#include <entt/fwd.hpp>

#include "ECS/PlayerKind.h"
#include "Enums.h"
#include "PlayerSlots.h"

namespace openblack::ecs::systems
{
class PlayerSystemInterface
{
public:
	virtual ~PlayerSystemInterface() = default;

	virtual void RegisterPlayers() = 0;
	virtual void AddPlayer(entt::entity playerEntity) = 0;
	/// The entity of the player, if the player is in the game. In a network game, the player of each human comes in the
	/// first turn, so the input of this computer can come before its own player.
	[[nodiscard]] virtual std::optional<entt::entity> FindPlayer(PlayerNames name) const = 0;
	/// The entity of the player. The game makes the player when the land has none yet. Every god slot and the neutral
	/// player have a player from the start of the game, also before the humans of a network game join.
	virtual entt::entity EnsurePlayer(PlayerNames name) = 0;
	/// The count of the player numbers of this game: one more than the largest number of a player that the game has, and
	/// at least the player slots of a land. Every land and every game of up to 7 gods has 8. The walks of each player use
	/// this count, so a table for each player has places for more players than the game has.
	[[nodiscard]] virtual size_t PlayerNumbersInGame() const { return player_slots::k_LandSlots; }
	/// Makes the player of each god slot and the neutral player, in the order of their numbers, when the land has none of
	/// that name. Each land has all eight players from its start, also when nobody plays a slot.
	void EnsureAllPlayers()
	{
		for (uint8_t number = 0; number < static_cast<uint8_t>(PlayerNames::_COUNT); ++number)
		{
			EnsurePlayer(static_cast<PlayerNames>(number));
		}
	}
	/// Remembers that the owner of a newly made creature got it, after the creatures they got before
	virtual void AddCreature(entt::entity creature) = 0;
	/// Makes the creature the primary creature of its owner, before the creatures that the owner got before
	virtual void MakePrimaryCreature(entt::entity creature) { AddCreature(creature); }
	/// The player's primary creature: the earliest they got that is still theirs. Every part of the game that asks for
	/// "the player's creature" (scripts, the story, the leash, fights, the advisors, the Creature Cave) uses this one.
	[[nodiscard]] virtual std::optional<entt::entity> GetPrimaryCreature(PlayerNames name) const = 0;
	/// As a land is cleared: each player keeps what is theirs rather than the land's, their alignment, the harm others did
	/// them, how the things their hand throws fly and what their hand keeps of their influence past the border, for when
	/// they are made again on a later land
	virtual void KeepForNextLand() = 0;
	/// Every player forgets what they kept, so that the next players made start as on a first land, as in a new game
	virtual void ForgetKept() = 0;
	/// Whether the local player's alignment is due to be kept with their profile at this game turn; when it is, the turn
	/// is noted as the last it was kept at. That goes on from land to land and starts again from nothing in a new game
	[[nodiscard]] virtual bool KeepAlignmentAt(uint32_t turn) = 0;
	/// A player made on a land takes up what they kept from the lands before
	virtual void TakeUpKept(entt::entity playerEntity) = 0;
	/// A land script sets the strength of the alliance of two players, for each of them. The game makes a player when the
	/// land has none yet.
	virtual void SetAlly(PlayerNames /*player*/, PlayerNames /*other*/, float /*strength*/) {}
	/// How strongly the player is the ally of the other player; 0 when the land has no such player
	[[nodiscard]] virtual float AllyStrength(PlayerNames /*player*/, PlayerNames /*other*/) const { return 0.0f; }
	/// How strongly the player is the ally of each player, by player number: the AllyStrength of each. A question about
	/// many players finds the alliances of the player one time.
	[[nodiscard]] virtual std::array<float, player_slots::k_PlayerNumbers> AllyStrengths(PlayerNames player) const
	{
		std::array<float, player_slots::k_PlayerNumbers> strengths {};
		for (size_t other = 0; other < strengths.size(); ++other)
		{
			strengths.at(other) = AllyStrength(player, static_cast<PlayerNames>(other));
		}
		return strengths;
	}
	/// The first player: the player that the scripts and the turns take as the player of a game alone. It is the same on
	/// every computer of a network game. The frames, the input and the sounds of a computer use the player of that
	/// computer instead (see HandSystemInterface::GetOwnPlayer).
	[[nodiscard]] virtual PlayerNames GetLocalPlayer() const { return PlayerNames::PLAYER_ONE; }
	/// Whether a computer mind plays a player (see player_kind::IsComputer). A player that nobody plays is not a computer
	/// player.
	[[nodiscard]] virtual bool IsComputerPlayer(PlayerNames name) const
	{
		return player_kind::IsComputer({.player = name, .networkGame = false, .computerMind = false});
	}
	/// Whether a person plays a player (see player_kind::IsHuman). A computer god is not a human player, also when it
	/// has hands.
	[[nodiscard]] virtual bool IsHumanPlayer(PlayerNames name) const
	{
		return player_kind::IsHuman({.player = name, .networkGame = false, .computerMind = false});
	}
	/// Whether a person or a computer mind plays the player. Every land has all the players, so many walks of the players
	/// look only at the players that play. The neutral player and a player that nobody plays do not play.
	[[nodiscard]] bool PlaysInGame(PlayerNames name) const { return IsHumanPlayer(name) || IsComputerPlayer(name); }
};
} // namespace openblack::ecs::systems
