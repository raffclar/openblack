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

#include <memory>
#include <optional>

#include <entt/entity/entity.hpp>

#include "Debug/ComputerGodTimes.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::ecs::systems
{

class ComputerPlayerSystem final: public ComputerPlayerSystemInterface
{
public:
	/// In the game's own world
	ComputerPlayerSystem();
	/// In a world of its own, as tests give it
	explicit ComputerPlayerSystem(std::unique_ptr<computer_player::World> world);
	~ComputerPlayerSystem() override;

	void SwitchOn(PlayerNames player, bool on) override;
	void SetCreatureLike(PlayerNames player, PlayerNames like) override;
	void SetActive(PlayerNames player, bool on) override;
	void SetPaused(PlayerNames player, bool paused) override;
	void SetPersonality(PlayerNames player, std::string_view name, float weight) override;
	void SetSuppression(PlayerNames player, std::string_view name, float suppression) override;
	[[nodiscard]] bool Ready(PlayerNames player) override;
	bool ForceAction(PlayerNames player, std::string_view name, entt::entity first, entt::entity second) override;
	void QueueAction(PlayerNames player, std::string_view name, entt::entity first, entt::entity second) override;
	void ClearActions(PlayerNames player) override;
	void SetSpeed(PlayerNames player, float speed) override;
	void MoveHand(PlayerNames player, glm::vec3 place, float speed, bool fixedHeight) override;
	void SetHand(PlayerNames player, glm::vec3 place, bool fixedHeight) override;
	[[nodiscard]] std::optional<glm::vec3> HandPosition(PlayerNames player) override;
	[[nodiscard]] std::optional<glm::vec3> HandPositionForView(PlayerNames player) const override;
	void SetAttitude(PlayerNames player, PlayerNames other, float attitude) override;
	[[nodiscard]] float Attitude(PlayerNames player, PlayerNames other) const override;
	bool SavePersonality(PlayerNames player, std::string_view file) override;
	bool LoadPersonality(PlayerNames player, std::string_view file) override;
	void PlayerTurn(PlayerNames name) override;
	void ProcessTurn() override;
	void FillEmptySlots(std::span<const PlayerNames> gods, std::span<const PlayerNames> humans) override;
	void WaitForHumans(std::span<const uint8_t> closedSlots) override;
	void AskForCreatureChoices(CreatureArtSystemInterface& art) override;
	void CloseSlots(std::span<const uint8_t> closedSlots) override;
	void HumansJoined(std::span<const PlayerNames> humans) override;
	void SetSessionHumans(std::span<const PlayerNames> humans) override;
	void GiveToHuman(PlayerNames player) override;
	void FillSlotOf(PlayerNames player, bool makeCreature) override;
	void SetAiSeed(std::optional<uint32_t> seed) override { _aiSeed = seed; }
	void SetStartAlignments(const computer_player::StartAlignments& alignments) override { _startAlignments = alignments; }
	[[nodiscard]] const computer_player::StartAlignments& GetStartAlignments() const override { return _startAlignments; }
	void SetTimesReport(uint32_t everyTurns) override { _timesEvery = everyTurns; }

private:
	/// The computer mind of the player, made with the player when the land has none
	components::ComputerPlayer& MindOf(PlayerNames player);
	/// The computer mind of the player, none when the player has none
	components::ComputerPlayer* FindMind(PlayerNames player);
	/// A land script gives the hand of the god one step to a place, and holds the hand
	void ScriptHandStep(PlayerNames player, computer_hand::StepKind kind, glm::vec3 place, float speed);
	/// The turn of the mind of one player, when the player has a mind. True when the mind did its turn.
	bool MindTurn(PlayerNames name, entt::entity entity, uint32_t turn);
	/// The gods of the slots of the game that the lobby did not close, in the order of the players
	[[nodiscard]] std::vector<PlayerNames> GodsOfGame() const;
	/// While the land waits for its humans: asks the art system for the species that ForecastSlotSpecies gives
	void AskForSlotSpecies(CreatureArtSystemInterface& art);
	/// As the humans join: logs a warning when ForecastSlotSpecies started from another seed or other humans
	void CheckSlotForecast(std::span<const PlayerNames> humans);

	/// What ForecastSlotSpecies started from
	struct SlotForecast
	{
		uint32_t seed {0};
		std::vector<PlayerNames> humans;
	};

	std::unique_ptr<computer_player::World> _world;
	std::optional<uint32_t> _aiSeed;
	computer_player::StartAlignments _startAlignments {};
	/// The humans of the network session, from the start of the game. ForecastSlotSpecies reads them.
	std::vector<PlayerNames> _sessionHumans;
	std::optional<SlotForecast> _slotForecast;
	/// Tools: the times of the gods, for the developer log
	uint32_t _timesEvery {0};
	computer_god_times::Times _times;
	double _seeMs {0.0};
	double _handMs {0.0};
};

} // namespace openblack::ecs::systems
