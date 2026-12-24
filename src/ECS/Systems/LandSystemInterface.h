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
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>

#include "3D/MapCoords.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Gui/LoadingScreenRules.h"
#include "LHScriptX/ScriptLineValues.h"
#include "LandChange.h"
#include "LandMessage.h"
#include "Simulation/TurnBody.h"
#include "Story/NewGameChoice.h"

namespace openblack::generated_land
{
struct Choices;
}

namespace openblack::ecs::systems
{

/// What the path of the land reads while the testbed is loaded
inline constexpr std::string_view k_TestbedLandPath = "testbed";

/// The path is the path of the testbed. The test reads the characters of the path as they are and makes no copy of the
/// path as other text, because the influence questions of each turn ask it.
[[nodiscard]] inline bool IsTestbedPath(const std::filesystem::path& path)
{
	return std::ranges::equal(path.native(), k_TestbedLandPath, [](auto own, char wanted) {
		return own == static_cast<std::filesystem::path::value_type>(wanted);
	});
}

/// The parts of a change of land that belong to the view of one player: the loading screen, the menu and its boxes,
/// the sheet of the players' symbols and the sounds of the land. The game's client does them. A server has no view.
class LandViewInterface
{
public:
	virtual ~LandViewInterface() = default;

	/// The loading screen starts to show, with this look
	virtual void BeginLoadingScreen(loading::LoadingClock::Mode look) = 0;
	/// A point in the load where the loading screen can show a new frame
	virtual void ShowLoadingFrame() = 0;
	/// The load is complete and the loading screen goes
	virtual void EndLoadingScreen() = 0;
	/// A load with no loading screen is complete: the view prepares the work of the first frame, as at the end of a
	/// loading screen, but draws no frame
	virtual void EndLoadWithoutScreen() = 0;
	/// Closes the start-of-game question with no answer. Gives true when the question was open.
	virtual bool WithdrawSkipBox() = 0;
	/// Closes the menu before the land changes
	virtual void CloseMenuForNewLand() = 0;
	/// Makes the sheet of the players' symbols, with the symbol of the player's profile
	virtual void MakeSymbolSheet() = 0;
	/// Starts the sounds of the atmosphere and the music on the new land
	virtual void StartLandAudio() = 0;
	/// The testbed is ready for play
	virtual void TestbedLoaded() = 0;
	/// A game starts on the land: the camera starts at the temple of the player and flies to it, as the temple key
	/// makes it fly. Without a temple of the player, the camera stays where it is.
	virtual void StartCameraAtTemple() = 0;
	/// Pauses the game and asks the start-of-game question. Gives false when the view cannot ask it.
	virtual bool AskStartQuestion(bool hasCreature) = 0;
	/// The challenge file of the scripts. None for the file in its usual folder.
	[[nodiscard]] virtual std::optional<std::filesystem::path> ChallengeFile() = 0;
	/// The map script that a settings file names, relative to the game's folder. None for the map script of the edition.
	[[nodiscard]] virtual std::optional<std::filesystem::path> MapScriptFile() { return std::nullopt; }
	/// The script of the land gives a command for the land information box
	virtual void ShowLandMessage(const land_message::Message& /*message*/) {}
	/// A world loaded, before the next report of the hand and the view of this computer. The view keeps the camera as the
	/// drawn view, with its near plane and its distance from the fence. The reports continue from the hand and the view
	/// that the loaded world keeps.
	virtual void ContinueAfterLoad() {}
};

/// A view that does nothing, for a world with no player in front of it
class NoLandView: public LandViewInterface
{
public:
	void BeginLoadingScreen(loading::LoadingClock::Mode /*look*/) override {}
	void ShowLoadingFrame() override {}
	void EndLoadingScreen() override {}
	void EndLoadWithoutScreen() override {}
	bool WithdrawSkipBox() override { return false; }
	void CloseMenuForNewLand() override {}
	void MakeSymbolSheet() override {}
	void StartLandAudio() override {}
	void TestbedLoaded() override {}
	void StartCameraAtTemple() override {}
	bool AskStartQuestion(bool /*hasCreature*/) override { return false; }
	[[nodiscard]] std::optional<std::filesystem::path> ChallengeFile() override { return std::nullopt; }
};

/// The land of the world: it loads a land, the testbed or a saved land, starts the scripts of the challenge and plays
/// the turns that are due. The game and the dedicated server use it both. The view of a player does its own parts. A
/// save keeps the start place of the camera that the map script gave.
class LandSystemInterface: public SavedStateInterface
{
public:
	~LandSystemInterface() override = default;

	/// The view that does the parts of the player. With none, the land does no part of a view.
	virtual void SetView(LandViewInterface* view) = 0;

	/// Loads the map script of a land, and keeps the scripts of the challenge as they are. Gives false when the script
	/// is not there.
	virtual bool LoadMap(const std::filesystem::path& path, loading::LoadingClock::Mode look, land_change::Kind change) = 0;
	/// Starts the scripts of the challenge again from the start, then loads the map script of a land
	virtual bool LoadMapWithFreshScripts(const std::filesystem::path& path, land_change::Kind change) = 0;
	/// What a load of a land of a network game does with the scripts of the challenge
	enum class ChallengeScripts : uint8_t
	{
		/// The scripts stay as they are, as LoadMap does
		Kept,
		/// The scripts start again from the start, as LoadMapWithFreshScripts does
		StartedAgain,
	};
	/// Loads a land of a network game from the bytes of its file, as LoadMap loads the file at the path. The bytes come
	/// from the lobby or from the game server's own file, so the game folder does not need the land. Gives false when
	/// the path or the bytes are not a land of a network game.
	virtual bool LoadNetworkMapFile(const std::filesystem::path& path, std::span<const uint8_t> file,
	                                ChallengeScripts scripts) = 0;
	/// Loads the testbed: a flat land over the whole map with a lake, a dispenser of each miracle and no script. Gives
	/// false, and loads nothing, in a build without the developer tools.
	virtual bool LoadTestbed() = 0;
	/// Loads a land that the land generator makes from the seed and the other choices: an island with mountains, rivers,
	/// lakes and biomes, with its trees and rocks and no script. Gives false, and loads nothing, in a build without the
	/// developer tools or when the game folder does not have the landscapes whose materials the land takes.
	virtual bool LoadGeneratedLand([[maybe_unused]] const generated_land::Choices& choices) { return false; }
	/// The hash of all the parts of the generated land that LoadGeneratedLand made last. Nothing when the open land is not
	/// a generated land. The computers of a network game compare it at the start.
	[[nodiscard]] virtual std::optional<uint64_t> GeneratedLandHash() const { return std::nullopt; }
	/// Loads the network map for 32 gods on this computer alone, for tests: a round island with a citadel and a village in
	/// each slot. The village comes from a land of the game for network play. Gives false when that land is not there.
	/// The game makes the file of the map and loads it as LoadGodsRingMapFile does.
	virtual bool LoadGodsRingMap() = 0;
	/// Loads the network map for 32 gods from the bytes of its file (gods_ring_map_file). Gives false when the bytes are
	/// not a file of the map.
	virtual bool LoadGodsRingMapFile(std::span<const uint8_t> file) = 0;
	/// What the load of a saved land is for
	enum class SavedLandUse : uint8_t
	{
		/// A saved game: the load starts a game. The players take their alignments from their profiles, and their
		/// statistics note the alignments at the start.
		SavedGame,
		/// The world state of a game server: the world continues exactly as the server has it
		WorldState,
	};
	/// Loads a saved game: the landscape of the saved land, then `restore` puts the saved entities in place of the land's
	/// own. Gives whether the landscape loaded and `restore` gave true. After a false the world in play is gone and the
	/// open land is the land from before the load, so the caller must start a land.
	virtual bool LoadSavedLand(const std::filesystem::path& landPath, const std::filesystem::path& landscape,
	                           const std::function<bool()>& restore, SavedLandUse use) = 0;
	/// Loads the landscape that the map script of the land names
	virtual void LoadLandscape(const std::filesystem::path& path) = 0;
	/// The map script of the land gives the start place of the camera: the point it looks at in metres along the two map
	/// axes, and the same point in map units with its height above the land. The camera goes there when the script has
	/// run.
	virtual void SetStartCameraPlace(glm::vec2 focus, const map_coords::MapCoords& place) = 0;
	/// The start place of the camera in map units that the map script of the land gave. None when the script gave no
	/// place.
	[[nodiscard]] virtual std::optional<glm::ivec2> GetStartCameraPlace() const = 0;
	/// A map script gives the name of a fly-by file. The land keeps the name only for a map save. The name stays until
	/// the next script that gives a name, also through a load of a land.
	virtual void SetFlyByFile(std::string path) = 0;
	/// The name of the fly-by file that a map script gave last, empty when no script gave a name
	[[nodiscard]] virtual const std::string& GetFlyByFile() const = 0;
	/// Puts the camera at the start place that the map script gave, on the land that the script loaded. Does nothing when
	/// the script gave no place. A land load does this when its map script has run.
	virtual void PutCameraAtStartPlace() = 0;
	/// The map script of the land gives a command for the land information box. The view of the player shows it.
	virtual void ShowLandMessage(const land_message::Message& message) = 0;
	/// A world loaded: the view of this computer continues from it (LandViewInterface::ContinueAfterLoad)
	virtual void ContinueViewAfterLoad() = 0;
	/// The gods of the slots of a network game changed after the land loaded. The view of this computer makes the sheet of
	/// the players' symbols again, so that each new computer god shows the picture of its god.
	virtual void MakeSymbolSheetAgain() = 0;

	/// Whether the script of a land is one of the playground lands, which the game plays as a skirmish
	[[nodiscard]] virtual bool IsPlaygroundLand(const std::filesystem::path& path) const = 0;
	/// The count of the lands that started to load since the start: a map, the testbed, the map for 32 gods, a saved game
	/// or a world state. A tool can see from a change of the count that a step loaded a land.
	[[nodiscard]] virtual uint32_t LandLoads() const = 0;
	/// The map script of the land that loaded last, or the path of the testbed. Empty before a land loads.
	[[nodiscard]] virtual const std::filesystem::path& GetLandPath() const = 0;
	/// The land is the testbed. It has no temples, so a developer tool's network game on it asks for none.
	[[nodiscard]] bool OnTestbed() const { return IsTestbedPath(GetLandPath()); }
	/// The landscape file of the land, as the map script of the land gave it
	[[nodiscard]] virtual const std::filesystem::path& GetLandscapePath() const = 0;
	/// The challenge file of the scripts
	[[nodiscard]] virtual std::filesystem::path ChallengePath() = 0;

	/// How a new game on the first land starts: the start-of-game question, or its answer at once
	virtual void SetNewGameStart(std::optional<new_game_choice::NewGameStart> start) = 0;
	/// For developers: how the new game was started, which says whether a direct start of a later land makes a creature
	[[nodiscard]] virtual const std::optional<new_game_choice::NewGameStart>& GetNewGameStart() const = 0;
	/// The humans of a land of a network game come from the network session at the start of the game. Without a session,
	/// the player of this computer is the one human when the land loads.
	virtual void SetHumansFromSession(bool fromSession) = 0;
	/// The god slots of a network game that the lobby closed, from 0. When the humans of the session join, no computer
	/// god takes these slots.
	virtual void SetClosedSlots(std::vector<uint8_t> slots) = 0;
	/// The map script of a land of a network game runs now. While it runs, its lines do not switch a computer mind on or
	/// off: the slots with no human get their computer gods after the script.
	[[nodiscard]] virtual bool RunsNetworkMapScript() const = 0;

	/// Tools only (the AI soak): every god with a citadel is a computer god when the land loads, also the god of this
	/// computer. The slots fill then, and no human joins.
	virtual void SetAllComputerGods(bool allComputer) = 0;
	/// Tools only (--no-computer-gods): on this computer alone, the god slots that no player holds stay empty when the
	/// land loads. A network session ignores it.
	virtual void SetLeaveSlotsEmpty(bool leaveEmpty) = 0;
	/// Starts the scripts of the challenge: the script machine reads the challenge file, and the story starts if asked.
	/// Gives false when the challenge file is not there.
	virtual bool StartChallengeScripts(bool startStory) = 0;
	/// Starts the scripts of the story of a new game on the first land, and asks the player what to skip
	virtual void StartStoryScripts() = 0;
	/// For the debug cheat of the editor: the top script of the story starts again at its change to a land after the first
	/// (story_land_skip). The script then stops the scripts of the land, loads the next land and runs its control script, as
	/// in the story. Gives false when the challenge has no such change of land.
	virtual bool StartStoryAtLand(int32_t land) = 0;

	/// Plays the turn of the world when it is due, and the own turns of the temple while the player is in it
	virtual void PlayTurns(simulation::TurnViewInterface& view) = 0;
	/// The turns of PlayTurns without the work after them, on the calling thread. That thread can be another thread than
	/// the main thread, while the main thread does no turn and does not change the world. Then the main thread calls
	/// FinishTurns.
	virtual void PlayTurnSteps(simulation::TurnViewInterface& view) = 0;
	/// On the main thread after PlayTurnSteps: the main thread does the work that the turns gave it, and the run record
	/// keeps the time of the turns played since `turnBefore`, from `start` to `end` (with no end, to now), and the
	/// processor time of the thread that played them (`cpuMs`) when it is known
	virtual void FinishTurns(uint32_t turnBefore, std::chrono::steady_clock::time_point start,
	                         std::optional<std::chrono::steady_clock::time_point> end, std::optional<float> cpuMs) = 0;
	/// The real time between the last two turns
	[[nodiscard]] virtual std::chrono::steady_clock::duration GetTurnDeltaTime() const = 0;
	/// True while a turn stopped between two players and waits for the next frame to continue (deviation row 288). Until
	/// then, nothing of the world changes, and the frames do not move the world between turns.
	[[nodiscard]] virtual bool IsTurnSplit() const { return false; }
	/// A turn that waits to continue does the rest of its steps now. A save, a load, a scenario, an edit of the inspector
	/// and the end of the game see only whole turns, so they call this first. With no such turn, it does nothing.
	virtual void FinishSplitTurn() {}
	/// Every some turns, the profile of the player keeps the alignment of the player, but not on the testbed
	virtual void KeepAlignmentInProfile() = 0;
	/// The values that the reader of the land scripts keeps from the lines that it read. They stay while the game runs.
	[[nodiscard]] virtual lhscriptx::ScriptLineValues& GetScriptLineValues() = 0;
};

/// The land script that a new game starts on: the first land script of the map script. None when the map script or its
/// land script is not there. The map script is the given file, or with none, the map script of the edition.
[[nodiscard]] std::optional<std::filesystem::path>
MapScriptLand(const std::optional<std::filesystem::path>& mapScript = std::nullopt);

/// The start mode that the map script selects: the given file, or with none, the map script of the edition. Default when
/// the map reader of the edition does not know SET_STARTUP, or when the map script is not there.
[[nodiscard]] lhscriptx::map_script::StartupMode
MapScriptStartup(const std::optional<std::filesystem::path>& mapScript = std::nullopt);

/// Both advisors go home, the good advisor first. The advisors of a help script go from view and do not fly home.
void SendAdvisorsHome(bool helpScript);

} // namespace openblack::ecs::systems
