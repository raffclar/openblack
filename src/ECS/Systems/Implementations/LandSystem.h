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

#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "ECS/ProfileAlignment.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "Enums.h"
#include "Simulation/MindFrameBudget.h"
#include "Simulation/TurnBody.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class LandSystem final: public LandSystemInterface
{
public:
	void SetView(LandViewInterface* view) override { _view = view; }

	bool LoadMap(const std::filesystem::path& path, loading::LoadingClock::Mode look, land_change::Kind change) override;
	bool LoadMapWithFreshScripts(const std::filesystem::path& path, land_change::Kind change) override;
	bool LoadNetworkMapFile(const std::filesystem::path& path, std::span<const uint8_t> file,
	                        ChallengeScripts scripts) override;
	bool LoadTestbed() override;
	bool LoadGeneratedLand(const generated_land::Choices& choices) override;
	[[nodiscard]] std::optional<uint64_t> GeneratedLandHash() const override;
	bool LoadGodsRingMap() override;
	bool LoadGodsRingMapFile(std::span<const uint8_t> file) override;
	bool LoadSavedLand(const std::filesystem::path& landPath, const std::filesystem::path& landscape,
	                   const std::function<bool()>& restore, SavedLandUse use) override;
	void LoadLandscape(const std::filesystem::path& path) override;
	void SetStartCameraPlace(glm::vec2 focus, const map_coords::MapCoords& place) override
	{
		_startCameraFocus = focus;
		_startCameraPlace = place;
	}
	[[nodiscard]] std::optional<glm::ivec2> GetStartCameraPlace() const override
	{
		if (!_startCameraPlace.has_value())
		{
			return std::nullopt;
		}
		return glm::ivec2 {_startCameraPlace->x, _startCameraPlace->z};
	}
	void SetFlyByFile(std::string path) override { _flyByFile = std::move(path); }
	[[nodiscard]] const std::string& GetFlyByFile() const override { return _flyByFile; }
	void PutCameraAtStartPlace() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	void ShowLandMessage(const land_message::Message& message) override { View().ShowLandMessage(message); }
	void ContinueViewAfterLoad() override { View().ContinueAfterLoad(); }
	void MakeSymbolSheetAgain() override { View().MakeSymbolSheet(); }

	[[nodiscard]] bool IsPlaygroundLand(const std::filesystem::path& path) const override;
	[[nodiscard]] uint32_t LandLoads() const override { return _landLoads; }
	[[nodiscard]] const std::filesystem::path& GetLandPath() const override { return _landPath; }
	[[nodiscard]] const std::filesystem::path& GetLandscapePath() const override { return _landscapePath; }
	[[nodiscard]] std::filesystem::path ChallengePath() override;

	void SetNewGameStart(std::optional<new_game_choice::NewGameStart> start) override { _newGameStart = start; }
	[[nodiscard]] const std::optional<new_game_choice::NewGameStart>& GetNewGameStart() const override { return _newGameStart; }
	void SetHumansFromSession(bool fromSession) override { _humansFromSession = fromSession; }
	void SetClosedSlots(std::vector<uint8_t> slots) override { _closedSlots = std::move(slots); }
	[[nodiscard]] bool RunsNetworkMapScript() const override { return _runsNetworkMapScript; }
	void SetAllComputerGods(bool allComputer) override { _allComputerGods = allComputer; }
	void SetLeaveSlotsEmpty(bool leaveEmpty) override { _leaveSlotsEmpty = leaveEmpty; }
	bool StartChallengeScripts(bool startStory) override;
	void StartStoryScripts() override;
	bool StartStoryAtLand(int32_t land) override;

	void PlayTurns(simulation::TurnViewInterface& view) override;
	void PlayTurnSteps(simulation::TurnViewInterface& view) override;
	void FinishTurns(uint32_t turnBefore, std::chrono::steady_clock::time_point start,
	                 std::optional<std::chrono::steady_clock::time_point> end, std::optional<float> cpuMs) override;
	[[nodiscard]] std::chrono::steady_clock::duration GetTurnDeltaTime() const override { return _turnDeltaTime; }
	[[nodiscard]] bool IsTurnSplit() const override { return _splitTurn.has_value(); }
	void FinishSplitTurn() override;
	void KeepAlignmentInProfile() override;
	[[nodiscard]] lhscriptx::ScriptLineValues& GetScriptLineValues() override { return _scriptLineValues; }

private:
	/// Loads the map script of a land from the bytes of its file. The path names the land.
	bool LoadMapBytes(const std::filesystem::path& path, std::span<const uint8_t> data, loading::LoadingClock::Mode look,
	                  land_change::Kind change);
	/// Starts the scripts of the challenge again from the start
	void StartChallengeScriptsAgain();
	/// The view of the player, or a view that does nothing
	[[nodiscard]] LandViewInterface& View() { return _view != nullptr ? *_view : _noView; }

	/// Clears the last land for the next, and keeps what the reason for the change keeps. Nothing goes onto the
	/// testbed or off it.
	void PrepareNewLand(land_change::Kind change);
	/// What every land starts with when its landscape is loaded: the clock of the sky, a player and the land's physics
	void SetUpLandscape();
	/// After a load, the models that the game made during play are made again for the loaded things
	void RemakeModelsAfterLoad();
	/// Starts the game clock and the sounds of the new land. The story's next land keeps the clock and starts only its
	/// turns again.
	void StartNewLand(land_change::Kind change);
	/// The player of a new game starts as good or evil as the profile last kept them
	void StartPlayerAtProfileAlignment();
	/// The player is as good or evil as the profile keeps them
	void SetPlayerAlignmentFromProfile();
	/// As a new game starts, asks the player what to skip. Gives whether the question was put or answered at once.
	bool AskNewGameChoice();
	/// The turn of the world when it is due, and the temple's own turns
	void GameLogicLoop(simulation::TurnViewInterface& view);
	/// The turns that are due, with the queue of the main thread told that this thread does them
	void PlayDueTurns(simulation::TurnViewInterface& view);
	/// The turn that waits continues, with the budget or with none. Gives true when the turn did all of its steps.
	bool ContinueSplitTurn(simulation::MindFrameBudget* budget);

	LandViewInterface* _view {nullptr};
	NoLandView _noView;
	std::filesystem::path _landPath;
	std::filesystem::path _landscapePath;
	/// The hash of the last generated land that LoadGeneratedLand made, and the path of that land
	std::optional<std::pair<std::filesystem::path, uint64_t>> _generatedLandHash;
	/// The landscape of the land of a network game whose script runs now, empty for any other land
	std::vector<uint8_t> _mapLandscape;
	/// The start place of the camera that the map script of the land gave, in metres along the two map axes
	std::optional<glm::vec2> _startCameraFocus;
	/// The same start place in map units, with its height above the land
	std::optional<map_coords::MapCoords> _startCameraPlace;
	/// The name of the fly-by file that a map script gave last. A load of a land does not clear it.
	std::string _flyByFile;
	std::optional<new_game_choice::NewGameStart> _newGameStart;
	/// The humans of a land of a network game come from the network session
	bool _humansFromSession {false};
	/// The god slots of the network game that the lobby closed, from 0
	std::vector<uint8_t> _closedSlots;
	/// The count of the lands that started to load
	uint32_t _landLoads {0};
	/// The map script of a land of a network game runs now
	bool _runsNetworkMapScript {false};
	/// Whether the land that is loaded now is the land of a network game, also after the player left the game
	profile_alignment::NetworkLand _networkLand;
	bool _allComputerGods {false};
	bool _leaveSlotsEmpty {false};
	/// A load of a land does not clear them
	lhscriptx::ScriptLineValues _scriptLineValues;
	/// The ticks of the machine at the last turn, as the game reads them
	uint32_t _lastGameLoopTime {0};
	/// When the scripts last took a turn in the temple, in real time
	std::optional<uint32_t> _lastTempleTurnTime;
	std::chrono::steady_clock::duration _turnDeltaTime {0};
	/// The time that the computer minds can use in this frame before a turn stops between two players
	simulation::MindFrameBudget _mindBudget;
	/// The turn that stopped between two players, and the view that it plays for, until the turn continues
	std::optional<simulation::SplitTurn> _splitTurn;
	simulation::TurnViewInterface* _splitView {nullptr};
	/// The log told of the first turn that continued in the next frame
	bool _splitTurnTold {false};

	/// The steps that lay out a new land after its map script, in their order (land_laid_out::k_Order). The footpaths
	/// load from the file of the land at the path, when there is a path. The slots of the gods fill last, when there
	/// are gods.
	void LayOutLand(const std::optional<std::filesystem::path>& footpathsOf,
	                std::optional<std::span<const PlayerNames>> slotGods);
	void LoadFootpathFile(const std::filesystem::path& landPath);
	/// When a land of a network game is laid out: each slot whose god no human plays gets a computer god. With a
	/// network session, the land waits for its humans until the start of the game. Without one, the player of this
	/// computer is the one human.
	void FillSlotsOfNetworkLand(std::span<const PlayerNames> gods);
};

} // namespace openblack::ecs::systems
