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
#include <string_view>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "ECS/ComputerStartAlignment.h"
#include "Enums.h"

namespace openblack::ecs::systems
{

class CreatureArtSystemInterface;

/// The computer minds of the players. A land script switches a mind on. At its first turn after that, the mind starts on
/// the land: it gives the player a creature when the player has none, sizes the creature and teaches it its miracles.
class ComputerPlayerSystemInterface
{
public:
	virtual ~ComputerPlayerSystemInterface() = default;

	/// A land script switches the mind of the player on or off. The game makes the player when the land has none yet.
	virtual void SwitchOn(PlayerNames player, bool on) = 0;
	/// A human plays the god of the player now: the mind of the player switches off, and the player is no longer marked as
	/// a computer player
	virtual void GiveToHuman([[maybe_unused]] PlayerNames player) {}
	/// A land script names the player whose creature gives the size of this player's creature
	virtual void SetCreatureLike(PlayerNames player, PlayerNames like) = 0;
	/// A land script switches the mind of the player on or off, and leaves the mark of a computer player as it is
	virtual void SetActive(PlayerNames player, bool on) = 0;
	/// A land script pauses the mind of the player, or lets it go on. A paused mind also holds its hand.
	virtual void SetPaused(PlayerNames player, bool paused) = 0;
	/// A land script sets the weight of each need of the mind that has the name
	virtual void SetPersonality(PlayerNames player, std::string_view name, float weight) = 0;
	/// A land script sets the suppression of each need of the mind that has the name
	virtual void SetSuppression(PlayerNames player, std::string_view name, float suppression) = 0;
	/// The hand of the god has no action to do
	[[nodiscard]] virtual bool Ready(PlayerNames player) = 0;
	/// A land script makes the god do the action of a node of its mind with two things. False when it cannot start.
	virtual bool ForceAction(PlayerNames player, std::string_view name, entt::entity first, entt::entity second) = 0;
	/// A land script puts an action at the end of the queue of the god
	virtual void QueueAction(PlayerNames player, std::string_view name, entt::entity first, entt::entity second) = 0;
	/// A land script stops the action of the hand and empties the queue of the god
	virtual void ClearActions(PlayerNames player) = 0;
	/// A land script sets the speed of the hand of the god, in metres a second
	virtual void SetSpeed(PlayerNames player, float speed) = 0;
	/// A land script moves the hand of the god to a place at a speed, and holds the hand there. The script switches the
	/// mind on and starts a paused mind again. With a fixed height the hand floats over the land, else it goes straight.
	virtual void MoveHand(PlayerNames player, glm::vec3 place, float speed, bool fixedHeight) = 0;
	/// A land script puts the hand of the god at a place at once, and holds the hand there. With a fixed height the
	/// hand floats over the land.
	virtual void SetHand(PlayerNames player, glm::vec3 place, bool fixedHeight) = 0;
	/// Where the hand of the god is, at the height of the land under it. None for a player with no computer mind.
	[[nodiscard]] virtual std::optional<glm::vec3> HandPosition(PlayerNames player) = 0;
	/// Where the hand of the god is, as HandPosition gives it, for a view that reads it in a frame. It changes nothing.
	[[nodiscard]] virtual std::optional<glm::vec3> HandPositionForView(PlayerNames /*player*/) const { return std::nullopt; }
	/// A land script sets what the mind of the player thinks of another player. The mind keeps two times the value. The
	/// game makes the player when the land has none yet.
	virtual void SetAttitude(PlayerNames /*player*/, PlayerNames /*other*/, float /*attitude*/) {}
	/// What the mind of the player thinks of another player, as a land script reads it: half of the kept value
	[[nodiscard]] virtual float Attitude(PlayerNames /*player*/, PlayerNames /*other*/) const { return 0.0f; }
	/// A land script saves the weights of the mind of the player in a personality file. A relative name is in the
	/// profile folder. The save makes the file or writes over it. Returns true when it wrote the whole file.
	virtual bool SavePersonality(PlayerNames /*player*/, std::string_view /*file*/) { return false; }
	/// A land script loads the weights of a personality file into the mind of the player. The load looks for a relative
	/// name in the profile folder first, then in the game folder. Returns true when it found the file.
	virtual bool LoadPersonality(PlayerNames /*player*/, std::string_view /*file*/) { return false; }
	/// In the turn of the player, after its towns, its stones and its alignment: the mind of the player takes its turn when
	/// it is switched on, and starts when it did not start on the land yet
	virtual void PlayerTurn(PlayerNames player) = 0;
	/// After the turns of all the players: the report of the times of the minds, when a report is asked
	virtual void ProcessTurn() = 0;
	/// At the start of a network game, in the order of the gods of the slots: each god with a citadel that no human and
	/// no computer mind plays gets a computer god. Its mind switches on, and it gets a fully grown creature of a random
	/// species at the creature home of its citadel. The game makes the player when the land has none yet.
	virtual void FillEmptySlots(std::span<const PlayerNames> gods, std::span<const PlayerNames> humans) = 0;
	/// The land of a network game waits for the humans of the network session before it fills its slots with no player.
	/// No computer god takes the closed slots (from 0).
	virtual void WaitForHumans(std::span<const uint8_t> closedSlots) = 0;
	/// Behind the loading screen of a land or a saved game: asks the art system for the art of each species that the start
	/// of a computer god can choose, when the start will make a creature for the god (see computer_player::Start)
	virtual void AskForCreatureChoices(CreatureArtSystemInterface& art) = 0;
	/// While the land of a network game waits for its humans: no computer god takes the closed slots (from 0). The game
	/// server's world gets them from the start of the game.
	virtual void CloseSlots(std::span<const uint8_t> closedSlots) = 0;
	/// In the turn of the start of a network game: the humans of the network session join. The game makes the player of
	/// each human when the land has none. Then, when the land waits for its humans, the slots with no player fill.
	virtual void HumansJoined(std::span<const PlayerNames> humans) = 0;
	/// The humans of the network session, from the start of the game, before the land loads. ForecastSlotSpecies
	/// with no player reads them while the land waits for its humans. The world does not keep them.
	virtual void SetSessionHumans([[maybe_unused]] std::span<const PlayerNames> humans) {}
	/// The god of the player gets a computer god, as a slot with no player at the start of a network game. Its mind
	/// switches on. With makeCreature, the god also gets a fully grown creature of a random species at its citadel.
	virtual void FillSlotOf([[maybe_unused]] PlayerNames player, [[maybe_unused]] bool makeCreature) {}
	/// Tools only: the seed of the personalities of the computer gods. The mind of each god gets the weights of that seed
	/// as it starts. None: each god keeps its built-in personality. The seed is not part of the saved world: every
	/// computer of a network game sets it before its land loads.
	virtual void SetAiSeed(std::optional<uint32_t> seed) = 0;
	/// The start alignment of each computer god of the next skirmish or network game (deviation 280). The skirmish box
	/// or the start of the network game sets them before the land loads, on every computer. The saved world does not
	/// keep them: each mind starts one time on a land, and a mind that started does not start again after a load.
	virtual void SetStartAlignments(const computer_player::StartAlignments& alignments) = 0;
	[[nodiscard]] virtual const computer_player::StartAlignments& GetStartAlignments() const = 0;
	/// Tools: log the time of the mind and the hand of each computer god each time this many turns go by (0 for never)
	virtual void SetTimesReport(uint32_t /*everyTurns*/) {}
};

} // namespace openblack::ecs::systems
