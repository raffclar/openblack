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

#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ComputerSettings.h>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <spdlog/common.h>

#include "3D/GeneratedLandChoices.h"
#include "3D/HandAnimation.h"
#include "3D/HandCrossFade.h"
#include "3D/HandNavigationPose.h"
#include "Common/BuildVersion.h"
#include "Common/Edition.h"
#include "Common/LoadTimer.h"
#include "Common/PlayerProfiles.h"
#include "Common/Zoomer.h"
#include "Creature/BonusCreatures.h"
#include "Creature/CreatureFight.h"
#include "Debug/ScreenshotSeries.h"
#include "Debug/SimRun.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Debug/TestbedScenarioChecks.h"
#endif
#include "ECS/DrawReadWatch.h"
#include "ECS/StatisticsRules.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/ToolRunSystemInterface.h"
#include "EngineConfig.h"
#include "GameFrameOrder.h"
#include "GameSession.h"
#include "GameTurnOrder.h"
#include "Gui/EndGameBoxRules.h"
#include "Gui/EscapeKeyRules.h"
#include "Gui/LoadingScreenRules.h"
#include "Gui/MenuPause.h"
#include "Gui/SkirmishBox.h"
#include "Gui/SkirmishBoxRules.h"
#include "Hand/HandFeel.h"
#include "Hand/HandKnock.h"
#include "Input/ControllerDevices.h"
#include "Input/InputLock.h"
#include "LandChange.h"
#include "LaunchSwitches.h"
#include "Magic/HandHoldPoser.h"
#include "Online/ConnectionLostNotice.h"
#include "Simulation/FrameBody.h"
#include "Simulation/MindFrameBudget.h"
#include "Simulation/TurnBesideDraw.h"
#include "Simulation/TurnBody.h"
#include "Simulation/WorldStart.h"
#include "Story/NewGameChoice.h"
#include "Story/PlaygroundTrip.h"
#include "Visual/UploadPacer.h"
#include "Windowing/SizeFollower.h"
#include "Windowing/WindowingInterface.h" // For DisplayMode

union SDL_Event;

namespace openblack
{
enum class TurnApiCheck : uint8_t;

class Camera;
class Profiler;
namespace gui
{
class MultiplayerFrontEnd;
class ToolTips;
} // namespace gui
namespace ecs::components
{
struct Transform;
} // namespace ecs::components
namespace ecs::systems
{
class HandGrabSystemInterface;
} // namespace ecs::systems
namespace map_coords
{
struct MapCoords;
}
namespace help::profile
{
struct WorldCameraView;
}
namespace graphics
{
struct DrawnFrame;
}
namespace gamesave
{
struct StartFileNames;
}
namespace online
{
class LanDiscoveryInterface;
}
namespace game_socket
{
struct Start;
}

/// A testbed scenario asked for on the command line: its id, and for a benchmark the frames to let settle, the frames to
/// measure and where to write the results, after which the game quits
struct ScenarioRequest
{
	std::string id;
	uint32_t warmUpFrames {120};
	uint32_t frames {600};
	std::optional<std::filesystem::path> results;
	/// Without the testbed's window of scenarios over the view, as for screenshots of what a scenario shows
	bool hideWindow {false};
	/// A benchmark's crowd is measured, its results written and the game quit, as the command line asks; a scenario
	/// asked for while the game runs (from the debug inspector) only runs
	bool benchmark {true};
	/// The command line asked for the scenario's checks: the game reports their verdict, then quits with an exit code
	/// that tells it (0 passed, 1 failed, 2 the scenario states no checks)
	bool checks {false};
};

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): the fields stay in the order of their meaning
struct Arguments
{
	std::string executablePath;
	int windowWidth;
	int windowHeight;
	bool vsync;
	/// The game's graphics detail level, 0 to 6
	uint8_t detailLevel {4};
	openblack::windowing::DisplayMode displayMode;
	/// Which of the window's size and mode, the vertical sync and the detail level the command line gave: the others
	/// come from the settings of this computer when it keeps them
	computer_settings::GivenOnCommandLine givenOnCommandLine;
	GraphicsBackend graphicsBackend;
	std::string gamePath;
	/// The game that the player asks for: the base game (the default) or Creature Isle
	edition::Edition edition {edition::Edition::Base};
	/// The folder of the files of Creature Isle that the player gives. Without it, the game looks in the sub-folder
	/// CreatureIsle of the base game, as the original installer puts it.
	std::optional<std::filesystem::path> creatureIslePath;
	float guiScale;
	uint32_t numFramesToSimulate;
	std::string logFile;
	std::array<spdlog::level::level_enum, k_LoggingSubsystemStrs.size()> logLevels;
	std::string startLevel;
	/// Start on the flat creature testbed rather than startLevel
	bool startTestbed {false};
	/// Start on the network map for 32 gods rather than startLevel
	bool startGodsRingMap {false};
	/// Tools: the god slots that no player holds stay empty (--no-computer-gods)
	bool leaveSlotsEmpty {false};
	/// Start on the land that the land generator makes from these choices rather than startLevel
	std::optional<generated_land::Choices> startGeneratedLand;
	/// Log frame time statistics every so many frames, never when 0
	uint32_t frameStatsInterval {0};
	/// With the frame statistics, the GPU time of each render view
	bool frameStatsViews {false};
	/// Developer switch: how the lakes above the sea draw their mirrors (see graphics::lake_mirrors::ParseOptions)
	std::string lakeMirrors;
	/// Tools: log the times of the computer gods each time this many turns go by, never when 0
	uint32_t aiTimesEvery {0};
	/// Tools: log the time of each step of each turn that takes this many milliseconds or more, never when none
	std::optional<float> turnStepTimesMs;
	/// For developers: the time in milliseconds that the computer minds can use in one frame before a turn stops between
	/// two players (deviation row 288), 0 for never. None: the game decides the budget (simulation::FrameBudgetMs).
	std::optional<float> mindFrameBudgetMs;
	/// With the frame statistics, the file that gets each frame of the run when the game ends; none when empty
	std::string frameStatsOut;
	/// Tools: the profiler times its stages while a tool reads them. When false, it never times them.
	bool stageTimes {true};
	/// Draw the first frame of a land once behind the loading screen, to make the renderer's pipelines there
	bool warmUpFirstFrame {true};
	/// Encode some of the draws on worker threads at the same time as the game's thread
	bool parallelDrawEncode {false};
	/// How the renderer walks the things with a model: kept, full or check
	std::string instanceWalk {"kept"};
	/// The https:// origin of the lobby, none for no online services
	std::optional<std::string> lobbyOrigin;
	std::optional<std::string> lobbyTestAuthorities;
	/// The game asks the lobby for the real-world weather. The setting of the lobby account decides if it comes.
	bool useInternetWeather {true};
	/// Tools: the editor rule of a build that players get, with this editor right of a signed-in account
	std::optional<bool> simAccountEditor;
	/// Tools: the rule of the debug menu bar of a build that players get, with this debugger right of a signed-in account
	std::optional<bool> simAccountDebugger;
	/// A network game shows the player's own ping (off by default)
	bool showPing {false};
	/// Tests: the wait before each request of a piece of a map that the lobby room downloads
	uint32_t mapPieceDelayMs {0};
	bool dynamicTreeShadows {false};
	/// The player's "maximum detail" option is on from the start (see EngineConfig::maximumDetail)
	bool maximumDetail {false};
	/// Tools: open the window but draw nothing on the graphics card (the no-renderer backend), so that a long run driven
	/// through the inspector does not wait on a busy graphics card
	bool noDraw {false};
	/// Tools: the window never takes the focus, the front or the mouse, and stays in a window
	bool background {false};
	/// The Creature Breeder's bonus creatures taken as unlocked (all five by default; a debug option can change the set)
	creature_swap::Unlocked unlockedBonusCreatures {creature_swap::k_DefaultUnlocked};
	/// Debug: the switch of the free Soccer Add-On (off by default, as on a normal install)
	bool footballAddOn {false};
	/// A full-screen video to play once the land is loaded: "intro", "fall" or a path under the game's folder
	std::string playVideo;
	/// Debug: the 16-bit surface of the films, "555", "565" or "none". Empty keeps the surface of the display cards of
	/// today
	std::string filmSurface;
	/// Play the pre-intro film at start-up, as on a first run
	bool preIntro {false};
	/// Leave out the logo pictures at start-up
	bool skipLogos {false};
	/// Developers: save a picture of the tips screen at full fade, through the renderer, to this file
	std::optional<std::filesystem::path> tipsScreenshot;
	/// Developers: throw a test error after the start, to test the error reports
	bool sentryTestError {false};
	/// Developers: stop with a trap after the start, to test the crash reports
	bool sentryTestTrap {false};
	/// Play the logo effect of the first game, a run of a developer or a tool too
	bool logoEffect {false};
	/// Start a new game rather than continue from the save on exit
	bool newGame {false};
	/// Start as a plain start does, a run of a developer or a tool too: continue from the save on exit
	bool continueGame {false};
	/// The switches of the original game's command line, such as -NEWGAME
	launch_switches::Switches launchSwitches;
	/// The developer options that a build without the developer tools ignored, with their values, for the log
	std::vector<std::string> ignoredDeveloperOptions;
	/// For developers and agents: how a new game on the first land starts, asked the start-of-game question whatever
	/// the player's profiles, or with it answered at once; as the game decides when none
	std::optional<new_game_choice::NewGameStart> newGameStart;
	/// A testbed scenario to run as the game starts, by its id, and how to measure its crowd if it has one
	std::optional<ScenarioRequest> scenario;
	std::optional<std::pair</* frame number */ uint32_t, /* output */ std::filesystem::path>> requestScreenshot;
	/// For tools: more pictures after the first picture of requestScreenshot, to record the game in motion
	std::optional<screenshot_series::Series> screenshotSeries;
	/// For tests: the frame at which the renderer makes the graphics device again, as after a lost device
	std::optional<uint32_t> deviceRestoreFrame;
	/// For tests: the frame at which the renderer loses the graphics device, finds the loss and makes the device again
	std::optional<uint32_t> deviceLossFrame;
	/// For tests: the frame after which the window gets a new size, and that size, so that two runs change the size at
	/// the same frame
	std::optional<std::pair</* frame number */ uint32_t, /* size */ glm::ivec2>> resizeWindow;
	/// For developers: what the check does when turn code uses the graphics, the renderer or the audio directly (see
	/// MainThreadQueue). Off by default.
	TurnApiCheck turnApiCheck {};
	/// For developers: what the check does when the draw reads the registries of the world, not the drawn copy (see
	/// ecs::DrawReadWatch). Off by default.
	ecs::DrawReadCheck drawReadCheck {};
	/// When the turns of the next frame play on another thread beside the draw of this frame (deviation row 153). By
	/// default on all lands. Developers can make it never, or only on the map for 32 gods.
	turn_beside_draw::Mode turnBesideDraw {turn_beside_draw::Mode::On};
	/// With the "maximum detail" option on, the encode of a frame runs beside the steps of the next frame (deviation row
	/// 294). Developers can turn it off.
	bool encodeOverlap {true};
	/// The port of 127.0.0.1 the debug inspector's server listens on, in builds with it; none to not start it
	std::optional<uint16_t> inspectPort;
	/// The fight autopilot to start with the inspector, and the folder for the files of the fight transcript
	std::optional<FightAutopilotRequest> fightAutopilot;
	std::optional<std::filesystem::path> fightTranscriptFolder;
	/// A tool run in the fast simulation mode, or with a run record; none for the usual game
	std::optional<sim_run::Request> simulation;
	/// Where the inspector keeps pictures by feature, with their catalogue; OPENBLACK_SCREENSHOT_ROOT's or
	/// E:/openblack/screenshots when not given
	std::optional<std::filesystem::path> screenshotRoot;
	/// The seed of every random number the game draws, and the date pinned, for a deterministic run; none for a seed of
	/// the machine's and the wall clock's date
	std::optional<uint32_t> seed;
	/// Tools: play the world as a network game does, with no network: the clock never stops for the player, and the
	/// turns read no part of a frame
	bool networkGame {false};
	/// Tools: a fixed latency in milliseconds for the reports of the hand, so that the lead of each throw is the same in
	/// each run. None measures the latency on the clock.
	std::optional<uint32_t> throwLeadLatencyMs;
	/// Join a game server once the land loaded: the world then turns only with the turns of the server
	std::optional<ecs::systems::NetworkJoin> networkJoin;
	/// How the player's mouse and keyboard are kept out while the inspector drives the game: while a client is
	/// connected, from the start, or never
	input::LockMode inspectInputLock {input::LockMode::Auto};
	/// Where the players' profiles and their creatures are kept instead of the game's own folder, as for a first start on
	/// a clean folder; none for the game's own (or, for a developer's or a tool's run, a profile of its own)
	std::optional<std::filesystem::path> profileFolder;
};

/// The game on this computer: the window, the view of the player and the loop of the frames. The world turns in the
/// simulation, with the game as the view of its turns and of the land's loads.
class Game:
    public simulation::TurnViewInterface,
    public ecs::systems::LandViewInterface,
    public simulation::FrameViewInterface,
    public simulation::WorldDataViewInterface,
    public simulation::PlayStartViewInterface
{
public:
	/// Makes the sheet of the players' symbols that the world shows, with the symbol of the player's profile. Each
	/// computer player shows the picture of its god. A testbed scenario can give another symbol in place of the
	/// profile's.
	void MakePlayersSymbols(std::optional<uint32_t> symbol = std::nullopt);
	static constexpr auto k_TurnDuration = std::chrono::milliseconds(100);
	/// About how many bytes of files the loading threads read at a time, and how much of what they make may reach the
	/// graphics card each frame, so no frame waits long for it: sixteen buffers or textures keep the renderer's share of a
	/// loading frame to about 6 ms on Vulkan, where some models' hundreds of small parts made it 17 ms
	static constexpr size_t k_FrameLoadBudget = simulation::k_FrameLoadBudget;
	static constexpr graphics::UploadPacer::Allowance k_FrameUploads = simulation::k_FrameUploads;
	static constexpr float k_TurnDurationMultiplierSlow = 2.0f;
	static constexpr float k_TurnDurationMultiplierNormal = 1.0f;
	static constexpr float k_TurnDurationMultiplierFast = 0.5f;
	/// The height of the hand at standard size, which the game pulls the hovering hand back from the land by
	static constexpr float k_HandHeight = 3.2f;
	/// The game's limits on how far the hand is from the camera
	static constexpr float k_HandMinDistance = 2.0f;
	/// Inside the temple: how long the hand takes to turn to the surface the cursor is on
	static constexpr float k_HandTempleTurnTime = 0.4f;
	/// Land lower than this is the sea, which the hand rests on
	static constexpr float k_HandSeaAltitude = 0.1f;
	/// Seconds the hand takes to hold its distance from the camera as it drags by the edge of the screen
	static constexpr float k_HandHoldTime = 0.4f;

	explicit Game(Arguments&& args) noexcept;
	~Game() noexcept override;

	bool ProcessEvents(const SDL_Event& event) noexcept;
	/// The steps of the game turn that the view of the player does: the sounds, the music, the tooltips and the help
	void PlayViewStep(game_turn::Step step, glm::vec3 cameraPosition) override;
	/// The frames each second that the statistics of the game keep
	[[nodiscard]] int32_t FrameRate() const override { return _statisticsFrameRate.Rate(); }
	/// The audio of a turn of the temple
	void PlayTempleAudioTurn() override;
	/// The tools that act before each turn: the testbed scenario of a network game. An encode beside the game's thread
	/// ends first, because a turn changes the world that the encode reads.
	void BeforeTurn() override
	{
		FinishFrameBeside();
		if (_scenarioTurn)
		{
			_scenarioTurn();
		}
	}
	/// The parts of the land's loads that the view of the player does
	void ShowLoadingFrame() override;
	bool WithdrawSkipBox() override;
	void MakeSymbolSheet() override;
	void StartLandAudio() override;
	void TestbedLoaded() override;
	void StartCameraAtTemple() override;
	bool AskStartQuestion(bool hasCreature) override;
	[[nodiscard]] std::optional<std::filesystem::path> ChallengeFile() override;
	[[nodiscard]] std::optional<std::filesystem::path> MapScriptFile() override;
	void ShowLandMessage(const land_message::Message& message) override;
	void ContinueAfterLoad() override;
	/// The parts of the effects of a frame that the view of the player does
	void UpdateAdvisors() override;
	void UpdateSingAlong(bool inTemple) override;
	[[nodiscard]] bool DialogueWordsDrawn() const override;
	void CloseMenuForCinema() override;
	/// The parts of the start of the world that the view of the player does
	void StartupStep(std::string_view step) override;
	[[nodiscard]] const gui::TextDatabase* MakeInterface() override;
	[[nodiscard]] bool PlaysSoundSamples() const override { return true; }
	void StartPlayView() override;
	void BeforeFirstFrame(bool continued) override;
	/// What the steps of one frame share
	struct FrameState
	{
		/// The real time of the frame, or the fixed time of a frame that the inspector steps
		std::chrono::microseconds deltaTime {0};
	};
	/// One step of the frame. It returns false when the game must stop.
	bool PlayFrameStep(game_frame::Step step, FrameState& frame);
	/// Whether this frame moves the camera, puts the hand under the cursor and draws the world: not while the window is
	/// minimised, unless a picture of the frame is necessary
	/// The state of the window and the run for the steps of the graphics in this frame
	[[nodiscard]] game_frame::GraphicsWindow FrameGraphicsWindow() const;
	[[nodiscard]] bool DoesFrameGraphics() const;
	/// The clock of the frame, the debug inspector and the time that the frame takes
	void StartFrame(FrameState& frame);
	/// The keys, the mouse buttons and the pointer of the frame
	void UpdateInput();
	/// While the game stops for a minimised window, it reads only the events of the window and the request to close. The
	/// other events go away, because a minimised window gets no input.
	void ReadWindowEvents();
	/// The debug windows. It returns false when the game must stop.
	bool UpdateDebugGui();
	/// The editor's camera, the creature's camera and the creature's cave
	void UpdateCameraControllers(std::chrono::microseconds deltaTime);
	/// The step of the camera after the turns, and the views that put it
	void UpdateCamera();
	/// Writes a log line when the eye of the camera jumped since `from`, with the part of the frame that moved it
	static void NoteCameraJump(const glm::vec3& from, const glm::vec3& to, std::string_view mover);
	/// The temple, whose camera can take the player out of it
	void UpdateTemple(std::chrono::microseconds deltaTime);
	/// The menus and the dialogs of the interface take the input of the frame
	void UpdateInterfaceFrame(std::chrono::microseconds deltaTime);
	/// The turn of the game when one is due. It returns false when the game must stop.
	bool PlayTurns();
	/// The draw starts: the creatures get their poses, before the hand moves
	void UpdateCreaturePoses();
	/// The effects of the frame that the draw moves on, by the frame's game time, after the hand moved
	void UpdateFrameEffects();
	/// The web client and the lobby client do their work of the frame
	void UpdateOnline();
	/// The end of a skirmish or a network game: the boxes that the turns of the frame open, and the player's choice in the
	/// end box
	void FollowGameEnd();
	/// A human of another computer left the network game: the advisors can remark on it, and a box tells the name
	void TellLeaves();
	/// The game server refused edits of the editor or debug cheats of this player: the player sees the refusal line
	void TellEditorRefusals();
	/// The editor of a player changed the clock of the room: every player sees a line, such as "alice paused the game"
	void TellTimeNotices();
	/// The player asks to leave the network game: the end box asks the question to leave
	void AskToLeaveNetworkGame();
	/// Exit Online Game of the menu: the question to leave, or a leave at once when the god of the player is out
	void ExitOnlineGame();
	/// The player leaves the network game. The game server makes the god of the player a leaver. A join from the command
	/// line and a run of the tools stop the game. A join from the front end goes to the box that the control gives: the
	/// multiplayer front end after Leave Game, the skirmish box after Back in the land information box.
	void LeaveNetworkGame(game_session::NetworkLeave leave = game_session::NetworkLeave::LeaveGame);
	/// The player leaves the lobby room of the network game that the player left. A new front end then shows the lobby
	/// list and asks for no ticket of that game.
	void LeaveLobbyGame();
	/// Tests: the player leaves the network game through the menu and the question to leave, as a player does
	void LeaveAsAPlayerDoes();
	/// A run of the tools that stops: an observer leaves the network game at once, so that the server does not wait
	/// for it to come back
	void LeaveAsObserverAtTheEndOfTheRun();
	/// The god of this computer for the end of the game: player seven for a looker-on of a network game
	[[nodiscard]] PlayerNames LocalGodForGameEnd() const;
	/// After the player left a network game: the start land loads as a plain start does, and the multiplayer front end
	/// opens in place of the menu
	void StartAfterNetworkGame();
	/// Opens the multiplayer front end in place of the menu. When it cannot open, the start-of-game question that waited
	/// for it shows.
	bool OpenFrontEndInPlaceOfMenu();
	/// The numbers and the marks that rise over things
	void UpdateScreenMarks();
	/// The hand goes under the cursor, as the camera of this frame sees it, before the draw
	void UpdateHandFrame(std::chrono::microseconds deltaTime);
	/// At the start of a frame, before the hand acts on the input of the frame: the interface lock of the hand of this
	/// computer ends when a box takes the interface, the interface is off, both buttons end the action, or the held thing
	/// went (see hand_send_wait::FrameEndsLock)
	void EndHandLockForFrame();
	/// Before the block of commands goes: sends the player's click of the dialogue and the key that cuts a text short
	void SendDialogueClick();
	/// Whether the player holds the key that cuts a text short
	[[nodiscard]] bool DialogueSkipKeyDown() const;
	/// The things in view are made ready for the draw of this frame
	void UpdateEntitiesFrame(std::chrono::microseconds deltaTime);
	/// A held frame makes the things in view ready again for the camera that it draws from. It does again only the parts
	/// that depend on the camera: the animations get no time, and no thing of the world changes. A frame in which the
	/// world of a game server loaded does the same before its draw.
	void RefreshHeldView();
	/// The count of the inspector's queries that can change what a held frame draws: zero without the inspector
	[[nodiscard]] static uint64_t InspectorViewWrites();
	/// The keys of the camera, after the camera moved. They move the camera in the next frame.
	void UpdateCameraKeys(std::chrono::microseconds deltaTime);
	/// Whether the camera reads its keys in this frame. In the temple, without the interface or while a box has the
	/// keyboard, it does not.
	[[nodiscard]] static bool CameraReadsKeys();
	/// The paused, slower and quicker words at the top of the screen, a frame on by the real time
	void UpdatePauseText();
	bool Update() noexcept;
	bool Initialize() noexcept;
	/// Runs the game to its end: the start, the frames, and the end
	bool Run() noexcept;

	/// What the start of a run gives
	enum class RunStart
	{
		Play,   ///< The game is ready for its frames
		Done,   ///< The game did all of its work before its first frame, with no error
		Failed, ///< The game cannot start
	};
	/// The part of Run before the first frame: the first land, the scripts and the start of the game loop
	[[nodiscard]] RunStart StartRun() noexcept;
	/// One frame of the game loop. Returns false when the game ends after this frame.
	[[nodiscard]] bool RunFrame() noexcept;
	/// The part of Run after the last frame, as the player leaves the game
	void EndRun() noexcept;

	/// Loads a land's map script, keeping the challenge's scripts running, as the story's own change of land does. The
	/// tips screen shows while it loads, as for a new game; a script's own map command shows the "please wait" banner
	/// instead, after five seconds
	bool LoadMap(const std::filesystem::path& path, loading::LoadingClock::Mode look = loading::LoadingClock::Mode::Tips,
	             land_change::Kind change = land_change::Kind::Story) noexcept;
	/// Loads a land as the land menu does: the challenge's scripts start again from scratch before the land loads
	bool LoadMapWithFreshScripts(const std::filesystem::path& path,
	                             land_change::Kind change = land_change::Kind::FreshScripts) noexcept;
	/// A land picked from the land menu: a playground land starts a skirmish, a new game on it; any other land is loaded
	/// with the challenge's scripts started again
	bool LoadFromLandMenu(const std::filesystem::path& path) noexcept;
	/// Whether a land's script is one of the playground lands, played as a skirmish
	[[nodiscard]] static bool IsPlaygroundLand(const std::filesystem::path& path);
	/// Loads the testbed: a flat plane over the whole map, with a lake north of the middle and nothing on it, for trying
	/// out creatures
	void LoadTestbed() noexcept;
	/// Loads the network map for 32 gods on this computer alone, for tests: a round island with a citadel and a village
	/// in each slot. The village comes from a land of the game for network play. Returns false when that land is not there.
	bool LoadGodsRingMap() noexcept;
	/// Starts a new game on the first land from scratch, as the game's new game does, the story's scripts starting
	/// again; for developers and agents, `start` asks the start-of-game question or answers it at once
	bool StartNewGame(std::optional<new_game_choice::NewGameStart> start) noexcept;
	/// The land script that a new game starts on: the first LOAD_FEATURE_SCRIPT of the map script in the Scripts folder,
	/// as the game reads it. Gives nothing when the map script or its land script is not there.
	[[nodiscard]] std::optional<std::filesystem::path> MapScriptLand();
	/// Starts the game as a plain start of the program does: the save on exit of the profile loads, and the menu shows
	/// over it. With no save on exit, a new game starts. Returns whether the save loaded.
	bool ContinueFromExitSave() noexcept;
	/// The skirmish box shows over the game, with the lands of the playground folder, as after Start Skirmish Game.
	/// Returns false when the game has no interface.
	bool OpenSkirmishBoxOverGame();
	/// The lands that the skirmish box shows now, in the order of its list
	[[nodiscard]] const std::vector<gui::skirmish_box::Land>& GetSkirmishLands() const noexcept { return _skirmishLands; }

	void SetTime(float time) noexcept;
	/// How many times longer a turn takes: 2 is half speed
	void SetGameSpeed(float multiplier);
	[[nodiscard]] float GetGameSpeed() const;

	[[nodiscard]] uint32_t GetTurn() const;
	[[nodiscard]] bool IsPaused() const;
	/// The game's window shows the world and its audio plays the sounds
	[[nodiscard]] bool ShowsWorld() const override { return true; }
	/// This computer's hand is drawn this frame: no menu is open over the game and the interface is not given over to a
	/// cinematic
	[[nodiscard]] bool IsHandDrawn() const override;
	/// The scenario asked for on the command line, once: the scenarios' window runs it as the game starts
	/// The game ends after this frame. Unlike the window's events, which say each time whether to go on, nothing takes
	/// it back
	void RequestQuit() { _quitRequested = true; }
	/// The code that the program ends with. A run of a scenario's checks sets it from the verdict.
	void SetExitCode(int code) { _exitCode = code; }
	[[nodiscard]] int GetExitCode() const { return _exitCode; }
	/// True when Initialize stopped because the player closed the first-start window, and not because of a failure
	[[nodiscard]] bool ClosedBeforeStart() const noexcept { return _closedBeforeStart; }
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	/// The verdict of the scenario that ran last, as the inspector tells it. None until a scenario has a verdict.
	void SetScenarioChecks(testbed_scenarios::checks::Report report) { _scenarioChecks = std::move(report); }
	[[nodiscard]] const std::optional<testbed_scenarios::checks::Report>& GetScenarioChecks() const { return _scenarioChecks; }
#endif
	[[nodiscard]] std::optional<ScenarioRequest> TakeScenarioRequest() { return std::exchange(_scenarioRequest, std::nullopt); }
	/// The scenarios' window sets the work that lays out a scenario asked for. The frame does it as the turns step
	/// starts, so that only a load or a turn changes the world. None: the window is gone.
	void SetScenarioStager(std::function<void()> stager) { _scenarioStager = std::move(stager); }
	/// The scenarios' window sets the work that a scenario does before each turn of a network game. None: the window is
	/// gone.
	void SetScenarioTurn(std::function<void()> turn) { _scenarioTurn = std::move(turn); }
	/// The scenarios' window sets the question whether the scenario of the run gave all its commands. A turn-limited run
	/// ends when the temple then holds the world (see sim_run::EndsHeldInTemple). None: the window is gone.
	void SetScenarioGaveAll(std::function<bool()> gaveAll) { _scenarioGaveAll = std::move(gaveAll); }
	/// The scenarios' window sets the work that reports the checks of the scenario as the game ends, also when the run
	/// ends before all checks are decided. None: the window is gone.
	void SetScenarioEnd(std::function<void()> end) { _scenarioEnd = std::move(end); }
	/// A scenario asked for that the scenarios' window hasn't started yet
	[[nodiscard]] const std::optional<ScenarioRequest>& PendingScenario() const { return _scenarioRequest; }
	/// True when the game steps deterministically and this frame started while a turn waited between two players to
	/// continue. The frame gets no time, and its steps before the turns wait (deviation row 288). Also true for a frame
	/// that only draws a picture while the tool holds the run after a step with a fixed frame time.
	[[nodiscard]] bool IsFrameWithoutTime() const { return _frameWithoutTime; }
	/// Asks for a scenario while the game runs: the scenarios' window runs it on a fresh testbed next frame. A build
	/// without the developer tools, and a live network game, refuse it: then the result is false.
	bool RequestScenario(ScenarioRequest request);
	[[nodiscard]] std::chrono::duration<float, std::milli> GetDeltaTime() const;

	/// The frame being made is written to a PNG once drawn, without the debug windows if asked
	void RequestScreenshot(const std::filesystem::path& path, bool hideDebugGui = false) noexcept;
	/// The frame being made leaves the debug windows out, as a picture without them does, for the frames around one
	void HideDebugGuiThisFrame() noexcept { _debugGuiHiddenFrame = _frameCount; }
	/// Where the inspector keeps pictures, when given on the command line
	[[nodiscard]] const std::optional<std::filesystem::path>& GetScreenshotRoot() const noexcept { return _screenshotRoot; }
	/// For the testbed: the ping line shows this round trip in microseconds, as --show-ping does in a network game.
	/// None gives the line back to the network game.
	void SetDemoRoundTrip(std::optional<uint64_t> microseconds) noexcept { _demoRoundTrip = microseconds; }
	/// The multiplayer front end with the game's own services: the lobby client, the game socket and the search of
	/// the local network
	[[nodiscard]] std::unique_ptr<gui::MultiplayerFrontEnd> MakeMultiplayerFrontEnd();
	/// Join Online Game: the player goes into the temple's future room, and the front end's first box shows over
	/// it. Returns false when the game has no interface or no temple.
	bool OpenMultiplayerFrontEnd(std::unique_ptr<gui::MultiplayerFrontEnd> frontEnd);
	/// The Join Online Game button of the browser page: the multiplayer front end opens at the next frame that it may
	/// open in. Tools and the testbed use this request too.
	void RequestJoinOnline() noexcept { _joinOnlineAsked = true; }
	/// The size of the villagers' names display, 0 to 1
	[[nodiscard]] float GetVillagerNameFade() const noexcept { return _villagerNameFade; }
	static Game* Instance() { return s_Instance; }

	/// The situation that Escape in play finds now, with these modifier keys held
	[[nodiscard]] escape_key::Situation EscapeSituation(uint16_t keyModifiers) const;

private:
	// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): the old callers find the game through this pointer
	static Game* s_Instance;

	/// Selects the game that this program plays, one time: the game that the player asks for, or the base game when the
	/// game cannot start Creature Isle. Then a message tells the player why. The log and the error reports name the game.
	void StartEdition(const Arguments& args) const;
	/// What the game shows as it starts, before it loads the rest. The loading screen system shows the screens with the
	/// choices of the command line.
	void PlayStartupScreens();
	/// The tips screen, or the banner, shows while a land loads, drawn again at the loading's redraw points
	void BeginLoadingScreen(loading::LoadingClock::Mode look) override;
	/// The loading is over: its tip goes before the first frame of the game
	void EndLoadingScreen() override;
	/// A load that showed no loading screen ends: the load finish system does the work of the first frames
	void EndLoadWithoutScreen() override;
	/// Draws at the window's size from this frame on if it changed: the back buffer, the views over the whole screen,
	/// the sea's reflection and the camera's shape follow it, on whichever screen is up
	void FollowWindowSize();
	/// Sets the scene's view and the sea's reflection to the window's size, as the game's frames draw them
	void SizeSceneToWindow() override;
	/// Whether the player has a profile. A first start has none: the pre-intro plays, the tips start from the first, an
	/// intro that cannot play ends at once and the new player's box asks for a name before the first land
	[[nodiscard]] static bool HasPlayerProfiles() noexcept;
	/// Where the players' profiles are kept for this run
	[[nodiscard]] player_profiles::Store ProfileStore() const;
	/// A first start: the new player's box asks for the player's name before the first land loads. False when the
	/// window was closed meanwhile
	bool AskForNewPlayer();
	/// The desktop game with no install: the first-start window signs in to the site and gets the game files (deviation
	/// 313). Gives the folder of the game files, or nothing when the player closed the window.
	std::optional<std::filesystem::path> RunFirstStartWindow();
	/// Gives the current profile of the new player to the game interface and to its page of players
	void ShowNewPlayerProfile();
	/// The -SKIRMISH switch: the skirmish box asks for the land before the first land loads. Gives the land picked, or
	/// nothing when the player went back or closed the window.
	std::optional<std::filesystem::path> AskForSkirmishLand();
	/// The lands of the playground folder, in the order of the skirmish box's list
	[[nodiscard]] static std::vector<gui::skirmish_box::Land> ReadSkirmishLands();
	/// Whether the profile keeps a tyke that the player can bring into a skirmish
	[[nodiscard]] static bool SkirmishTykeKept();
	/// The answer of the skirmish box about the tyke goes to the start of the skirmish
	static void AskForSkirmishTyke(const gui::SkirmishBox::Answer& answer);
	/// The answer of the skirmish box over the game: Start Game starts the skirmish, Back continues the story
	void FollowSkirmishBox();
	/// The choice in the land information box: Back ends the skirmish or leaves the network game, and the skirmish box
	/// shows again
	void FollowLandInfoBox();
	/// Tests: the player presses Back in the land information box of a network game at the turn of the command line
	void PressLandInfoBoxBackForTests();
	/// The menu shows the buttons of the game that plays: a network game, a skirmish or the story
	void TellMenuTheGame();
	/// The name of the profile played, for the files that the game keeps for its player. There is no name on a run of a
	/// developer, which keeps no files for its player.
	[[nodiscard]] std::optional<std::u16string> PlayerForProfileFiles() const;
	/// The help record of the player comes from their folder in the profile folder
	void LoadHelpRecord();
	/// The game writes the help record of the player to their folder in the profile folder
	void SaveHelpRecord();
	/// The log gets each place where turn code used the graphics, the renderer or the audio directly, when the check is on
	void ReportTurnApiCheck() const;
	/// The draw starts or stops: the watch of the draw's reads starts or stops on both registries. The reads of the debug
	/// windows have names of their own.
	void WatchDrawReads(bool drawing, bool debugWindows = false);
	void ReportDrawReadCheck() const;
	/// The switch and the land let the turns of the next frame play beside the draw of this frame
	[[nodiscard]] bool TurnsPlayBesideDraw() const;
	/// The turns of the next frame start on another thread, beside the draw of this frame, when nothing that the end of
	/// the frame does changes what they read. Gives true when they started. Beside the encode, the draw reads only the
	/// drawn copy, and the thread of the turns first finishes the checksum that waits for the draw.
	bool StartTurnsBesideDraw(bool besideEncode);
	/// The main thread waits for the turns that started beside the draw, and does the work that they gave it
	void FinishTurnsBesideDraw();
	/// The switch and the "maximum detail" option let the encode of a frame run beside the steps of the next frame
	/// (deviation row 294). Then the turns do not play beside the draw.
	[[nodiscard]] bool EncodeOverlapOn() const;
	/// The encode of this frame runs on the encode thread, beside the steps of the next frame, when the end of this frame
	/// reads nothing of the encode: no picture, no load, no temple entry and no change of the window or the device.
	[[nodiscard]] bool EncodesFrameBeside(bool pictureWanted) const;
	/// The game's thread waits for the encode that runs beside it, draws the debug windows and ends the frame of that
	/// encode. It does nothing when no encode runs beside it. Call it before a change of what that encode reads.
	void FinishFrameBeside();
	/// A turn can play in the turns step of this frame. A turn changes the world that the encode beside the game's
	/// thread does not read, but it can load a land or give work to the graphics. Thus that encode ends first.
	[[nodiscard]] bool TurnCanPlay() const;
	/// In a run that a tool steps, a frame while the tool holds the game only gives the answers to the tool. Gives true
	/// when the game skips the rest of the frame.
	bool ServeHeldRun();

	/// When the game was launched
	const LoadTimer::Clock::time_point _launchTime {LoadTimer::Clock::now()};
	/// The size drawn at, following the window's
	windowing::SizeFollower _windowSize;
	/// Whether the window is an icon, for the log
	windowing::IconFollower _windowIcon;
	/// The openblack commit of this build, from the version file next to the game
	build_version::BuildVersion _buildVersion;

	/// path to Lionhead Studios Ltd/Black & White folder, or the folder of the game files that the first-start window got
	std::filesystem::path _gamePath;

	std::filesystem::path _startMap;
	std::string _playVideo;
	std::string _filmSurface;
	bool _preIntro {false};
	bool _skipLogos {false};
	std::optional<std::filesystem::path> _tipsScreenshot;
	bool _logoEffectAsked {false};
	std::optional<new_game_choice::NewGameStart> _newGameStart;
	/// The command line asked for a new game, or to continue as a plain start does
	bool _newGameAsked {false};
	bool _continueAsked {false};
	/// The switches of the original game's command line
	launch_switches::Switches _launchSwitches;
	/// The names of the start files that the settings file or a loaded game gives. None for the usual files.
	launch_switches::SettingsFile _namedStartFiles;
	std::optional<std::filesystem::path> _challengePath;
	/// The map script that the settings file names. None for the map script of the edition.
	std::optional<std::filesystem::path> _mapScriptFile;
	bool _startTestbed {false};
	bool _startGodsRingMap {false};
	bool _leaveSlotsEmpty {false};
	std::optional<generated_land::Choices> _startGeneratedLand;
	std::optional<ScenarioRequest> _scenarioRequest;
	/// The frame started while a turn waited, in a game that steps deterministically
	bool _frameWithoutTime {false};
	/// The frame only draws a picture while the tool holds the run after a step with a fixed frame time
	bool _onlyDrawsHeldFrame {false};
	/// The view and projection of the camera that last made the things in view ready for a draw. None after a load that
	/// showed no loading screen, because the draw lists are then of the old world.
	std::optional<glm::mat4> _entitiesReadyFor;
	/// The count of the inspector's queries that change the view when the things in view were last made ready
	uint64_t _entitiesReadyAtWrites {0};
	/// The tool held the run in the frames before this frame, so they did not play
	bool _heldBefore {false};
	/// The time that the last frame that played gave to the animations of the frames
	std::chrono::microseconds _lastFrameDeltaTime {0};
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	std::optional<testbed_scenarios::checks::Report> _scenarioChecks;
#endif
	int _exitCode {0};
	std::function<void()> _scenarioStager;
	std::function<void()> _scenarioTurn;
	std::function<bool()> _scenarioGaveAll;
	std::function<void()> _scenarioEnd;
	/// The port the debug inspector is to listen on, if it is to start
	std::optional<uint16_t> _inspectPort;
	/// The request of a tool's run. The tool run system reads it until the services shut down.
	std::optional<sim_run::Request> _simulation;
	/// Where the players' profiles are kept instead of the game's own folder
	std::optional<std::filesystem::path> _profileFolder;
	/// Started by a developer or a tool, which plays as a profile of its own and never sees the new player's box
	bool _automatedRun {false};
	/// A run of a developer plays as a profile that the game does not keep
	bool _developerProfile {false};
	std::optional<std::filesystem::path> _screenshotRoot;
	std::optional<uint32_t> _seed;
	bool _networkGame {false};
	std::optional<uint32_t> _throwLeadLatencyMs;
	std::optional<ecs::systems::NetworkJoin> _networkJoin;
	/// The game joined a game server from the command line, and stops when that network game ends
	bool _joinedFromCommandLine {false};
	/// A join from the command line waits for the server's land: the land of the start of the game only stands in for it
	bool _networkLandPending {false};
	std::optional<uint64_t> _demoRoundTrip;
	/// The out-of-sync box was asked; the player answered No to it
	bool _outOfSyncAsked {false};
	/// The box that tells that the connection to the network game is lost: it shows once for each network session
	online::ConnectionLostNotice _connectionLost;
	bool _leaveNetworkGame {false};
	/// No message came from the game server for a short time while the world waits for its turns: the hand, the camera
	/// and the inputs that send commands stop (online::server_silence)
	bool _serverSilent {false};
	/// The releases of the buttons of the hand during the silence. The hand gets them when the silence ends.
	std::vector<SDL_Event> _heldHandReleases;
	/// The controllers that the player plugs in
	input::ControllerDevices _controllers;
	bool _controllersOpened {false};
	/// What the end boxes of this computer keep between turns
	end_game_box::State _endGameBoxState;
	/// Tests: the player pressed Back in the land information box at the turn that the command line gives
	bool _testLandInfoBoxBackDone {false};
	/// The -MULTIPLAYER switch opens the multiplayer front end before the first frame
	bool _frontEndOnStart {false};
	/// The lands that the skirmish box shows, in the order of its list
	std::vector<gui::skirmish_box::Land> _skirmishLands;
	/// The answer of the skirmish box over the game, until the screen is black after the box
	std::optional<gui::SkirmishBox::Answer> _skirmishAnswer;
	input::LockMode _inspectInputLock {input::LockMode::Auto};
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	/// Whether the testbed opens its window of scenarios
	bool _testbedWindow {true};
#endif
	bool _quitRequested {false};
	/// The player closed the first-start window, so the game stops with no failure
	bool _closedBeforeStart {false};
	/// The player closed the window. The game ends at the end of a frame outside a script's cut scene.
	bool _closeAsked {false};

	uint32_t _frameCount {0};
	/// The frame rate the game's statistics take, over a few seconds of frames drawn
	statistics::FrameRateMeter _statisticsFrameRate;
	/// The state that the frames of the game loop keep from one frame to the next, from the start of the loop to its end
	struct FrameLoop;
	std::unique_ptr<FrameLoop> _frameLoop;
	/// The hand sits on the line of sight through the cursor, this far from the camera
	glm::vec3 _handRayDirection {0.0f, -1.0f, 0.0f};
	float _handDistance {k_HandMinDistance};
	Zoomer _handHoverZoomer;
	bool _handWasGripping {false};
	/// Where the hand is, before it is faded from where it was
	glm::vec3 _handPosition {0.0f, 0.0f, 0.0f};
	/// Dragging the land, and the pose the camera's hints give the hand
	bool _handCameraState {false};
	/// The hand grips the land for its tooltips: from the start of a drag of the land until the Move button is let go,
	/// also while the Action button is held too
	bool _tipsLandGrip {false};
	hand_navigation_pose::Pose _handPose {hand_navigation_pose::Pose::Idle};
	/// The rotate arrow's turn, kept from frame to frame, which a demonstration's recording sets too
	float _triconAngle {0.0f};
	/// The camera icons of the world camera's last frame or of a demonstration's recording, before the draw takes away
	/// the camera icons that the hand does not show (hand_tricons::icon)
	uint32_t _cameraIcons {0};
	/// How many milliseconds more the red cross stays hidden after the interface last hid it
	int32_t _crossHideMs {0};
	/// How far from the camera the hand holds while it drags by the edge of the screen
	Zoomer _handHoldZoomer;
	/// The land the hand grips while it drags it, and where the hand was when it gripped
	glm::vec3 _handGripPoint {0.0f, 0.0f, 0.0f};
	/// The fade from where the hand was to where it is now held, as it grips the land or lets go
	HandCrossFade _handCrossFade;
	/// The hand's tap after it knocked on a house
	hand_knock::Tap _handKnock;
	/// The hand plays its tap this frame
	bool _handKnocking {false};
	/// The way the surface the cursor is on in the temple faces, which the hand turns to
	Zoomer3 _handTempleNormal {glm::vec3(0.0f, 1.0f, 0.0f)};
	/// The hand was in the temple in the last frame
	bool _handInTemple {false};
	/// The hand went into the normal mode, so it ignores the next sparkle of a fight
	bool _handDropsSparkle {false};
	/// Which way the hand faces across the land, and its up, easing to the slope under it
	glm::vec3 _handHeading {0.0f, 0.0f, 1.0f};
	/// The same heading as an angle about the up axis, from -z towards +x, which turns the frame of a held thing and the
	/// hand that holds a totem
	float _handHeadingAngle {std::numbers::pi_v<float>};
	Zoomer3 _handUp {glm::vec3(0.0f, 1.0f, 0.0f)};
	/// How the hand stands facing along its heading on level land, from which it is stood on a slope or a creature's body
	glm::mat3 _handOnLevelLand {1.0f};
	int _handLastCursorX {0};
	/// Whether the hand held its up last frame, gripping the land
	bool _handUpWasHeld {false};
	/// Whether the cursor is on a thing rather than the land or the sea
	bool _cursorOnObject {false};
	/// How far the villagers' names display has grown in, 0 to 1
	float _villagerNameFade {0.0f};
	/// The size of the names display that the labels of this frame use: the size before the step of this frame
	float _villagerNameFadeDrawn {0.0f};
	/// The up of the face of a model the hand rests on, none over the land or what the hand doesn't feel
	std::optional<glm::vec3> _handSurfaceUp;
	/// The hand rests over a thing picked under the cursor
	bool _handOverObject {false};
	/// Where the cursor points at in the world, on the landscape or the sea
	std::optional<glm::vec3> _cursorWorldPosition;
	/// Where the hand started, where a tool's run can keep it (sim_run::Settings::stillHand)
	std::optional<glm::vec3> _stillHandAt;
	/// The land or sea under the cursor, whatever thing is in front of it
	std::optional<glm::vec3> _cursorLand;
	/// Where the hand rests on or before the thing under the cursor, which it hovers at rather than over the land
	std::optional<glm::vec3> _handRestOnThing;
	/// How much nearer to the camera than its resting point the hand stays, for a miracle's icon
	float _handRestNearer {0.0f};
	/// The cursor is on a miracle's icon: the hand opens to take it
	bool _handOverSpellIcon {false};
	/// How far along the line of sight the help's text bubble is, while the bubble has the cursor
	std::optional<float> _handBubbleDistance;
	/// The help's text bubble or the tied leash's rope has the cursor: the hand stands straight up
	bool _handStandsStraight {false};
	/// Nothing is under the cursor but the land or the sea, so the hand may stand towards the camera's focus to offer to
	/// turn the camera
	bool _handMayOfferTurn {false};
	/// The cursor's point at the furthest the hand may be this frame, which the hand stands towards the camera's focus
	/// from when it offers to turn the camera
	std::optional<glm::vec3> _handLimitPoint;
	/// The eye of the camera at the end of the last camera update, for the log of a jump of the camera
	std::optional<glm::vec3> _cameraEyeAfterUpdate;
	/// Where the hand is and how it is posed while it is held to a creature
	std::optional<ecs::systems::CreatureHandSystemInterface::HandPose> _handOnCreature;
	/// The creature the hand is over this frame, if any
	std::optional<entt::entity> _creatureUnderHand;
	/// Grabbing the sea plays G_HandInWater_01 to _10 in turn
	uint32_t _handInWaterSample {0};
	/// Plays the sound of the hand grabbing the land or the sea at the grab point, as the game does
	void PlayHandGrabSound();
	/// What the drawn fades of the hand step by this frame, in seconds
	[[nodiscard]] float HandStepSeconds() const;
	/// What the camera and the hand step by this frame: the frame's real time in whole milliseconds, or the game's time
	/// while a script holds the widescreen
	[[nodiscard]] std::chrono::milliseconds CameraStepTime() const;
	/// Whether a script holds the widescreen for a cut scene, when the camera and the hand keep to the game's time
	[[nodiscard]] bool ScriptHoldsCamera() const;
	/// The time that the steps of the input go by in this frame (see input_steps), from the real time of the frame
	[[nodiscard]] std::chrono::microseconds InputStepTime(std::chrono::microseconds frameTime) const;
	/// The miracles hear where the hand and cursor are, and the held miracle follows the hand
	void UpdateMagicHand(const glm::vec3& handPosition, float deltaSeconds);
	/// The hand's debugging trace keeps the frame: where the hand was placed and drawn, where it shows, on the screen
	/// too, and what it was doing
	void EndHandTrace(const glm::vec3& placed, const ecs::components::Transform& hand, hand_blend::HandMode mode,
	                  const ecs::systems::HandGrabSystemInterface* grab);
	/// The gestures drawn with the cursor this frame, through the gesture system
	void UpdateGestures(const Camera& camera, glm::ivec2 screenSize, float deltaSeconds);
	/// The pass of the interface in the turn: the gestures sample the places that came since the last pass and look at
	/// the path once
	void GestureTurn();
	/// Turns the hand to face along the line of sight through the cursor and stands it on the slope under it. Its up
	/// eases at the fixed steps of the input.
	void OrientHand(ecs::components::Transform& handTransform, const glm::mat3& facingCamera, glm::vec3 surfaceUp);
	/// Decides how the hand moves this frame, gripping the land, held as it drags by the edge, or hovering, and its pose
	void UpdateHandNavigation(const ecs::components::Transform& handTransform);
	/// The camera's helper icons by the hand while a tutorial demonstration plays, from where the hand is drawn; none
	/// while the hand is put away
	void UpdateHandTricons(bool handDrawn, float seconds, hand_blend::HandMode mode);
	/// The part of the hand's frame that reads what is under the cursor: the gestures, the input of the leash, and the
	/// place where the hand rests
	void UpdateHandCursor(Profiler& profiler, Camera& camera, ecs::components::Transform& intersectionTransform,
	                      std::optional<map_coords::MapCoords>& handPick);
	/// The part of the hand's frame that puts the drawn hand at its place, or keeps it away
	void UpdateDrawnHand(std::chrono::microseconds deltaTime, Profiler& profiler, Camera& camera,
	                     const std::chrono::duration<float, std::milli>& gameTime,
	                     const ecs::components::Transform& intersectionTransform);
	/// The part of the hand's frame that poses the hand with the seed or the thing that it holds
	void PoseHeldThing(std::chrono::microseconds deltaTime, const Camera& camera, const EngineConfig& config,
	                   const std::optional<magic::HandHoldPoser::HeldSeed>& heldSeed,
	                   const std::optional<magic::HandHoldPoser::HeldSeed>& heldThing, bool& holdingSeed);
	/// The part of the hand's frame that animates the hand and finds what is below it, for the blend of the drawn hand
	void AnimateHand(std::chrono::microseconds deltaTime, const Camera& camera, const EngineConfig& config,
	                 const std::optional<magic::HandHoldPoser::HeldSeed>& heldThing, bool holdingSeed,
	                 HandAnimation::Cycle& handCycle, bool& nothingUnderHand, bool& gripsTotem, bool& pulls);
	/// The part of the hand's frame that blends the drawn hand when it takes or lets go of a seed, and puts the effect of
	/// the seed in its fingers
	void BlendHeldSeed(const Camera& camera, const std::chrono::duration<float, std::milli>& gameTime,
	                   const std::optional<magic::HandHoldPoser::HeldSeed>& heldSeed,
	                   const std::optional<magic::HandHoldPoser::HeldSeed>& heldThing, HandAnimation::Cycle handCycle,
	                   bool nothingUnderHand, hand_blend::HandMode mode);
	/// Places the hand on the line of sight through the cursor the way the game does
	void PlaceHand(ecs::components::Transform& handTransform, float deltaSeconds);
	/// What sets how far from the camera the hand may hover this frame, without where it rests
	[[nodiscard]] hand_feel::Hover HandHoverInputs(glm::vec3 eye) const;
	/// The drawn size of the hand at a place, from its distance to the camera, larger on a creature
	[[nodiscard]] float HandDrawnScale(glm::vec3 eye, glm::vec3 handPosition, bool holding) const;
	/// A knock on a house: the hand's tap starts, waits while the hand holds something, and the houses' read-out runs
	void UpdateHandKnock(const ecs::components::Transform& handTransform);
	/// Loads the hand animations of Data/CTR/hh.hbn for the hand mesh
	void LoadHandAnimation() override;
	/// Acts on what the player chose in the game's menu: continuing restores the pause it had before it opened
	/// Finds the challenge file and the map script: the usual files of the edition, or the files that the settings file of
	/// the -SETTINGS: switch names. The game reads the settings file one time, at the first call.
	void ReadStartFiles();
	/// The next new game starts from the named files, and from the usual file of the edition for each name that is none
	void UseStartFiles(launch_switches::SettingsFile named);
	/// The names of the start files for a saved game, and the names that a loaded game puts back
	[[nodiscard]] gamesave::StartFileNames StartFilesToSave();
	void TakeSavedStartFiles(const gamesave::StartFileNames& names);
	/// The challenge file: in its usual folder, or in the folder that the settings file names
	[[nodiscard]] const std::filesystem::path& ChallengePath();
	void HandleInterfaceAction();
	/// The main menu's tattoo editor: its button shows while it may, and the creature it shows is posed each frame
	void UpdateTattooMenu(float milliseconds);
	/// The multiplayer front end ends when the player leaves its first box, or when the temple closes. When the game
	/// server starts the game that the player joined, the front end closes and the server's land loads.
	void UpdateMultiplayerFrontEnd();
	/// Loads the land of a network game's start with the server's seed, as the game server loaded it
	bool StartNetworkLand(const game_socket::Start& start);
	/// The land's start-of-game question that waits while the multiplayer front end is open: whether the profile has a
	/// creature
	std::optional<bool> _startQuestionAfterFrontEnd;
	/// Opens the multiplayer front end for a request of the page, when the situation lets it open
	void AnswerJoinOnline();
	/// The page asked for the multiplayer front end, and the front end did not open yet
	bool _joinOnlineAsked {false};
	/// The front end opened over a cut scene: the land stops until the player leaves the front end
	bool _frontEndHoldsLand {false};
	/// The renderer draws the creature that the main menu's tattoo editor shows, in the next frame of the scene
	void ShowTattooMenuCreature() const;
	/// Closes the menu before a land change. The game then gets the pause that it had before the menu opened.
	void CloseMenuForNewLand() override;
	/// The options the player keeps with their profile take effect: the hand, the help, the texts and the tooltips
	void ApplyPlayerSettings(const player_profiles::Settings& settings);
	/// The game and the Controls page take the bindings of the profile played
	void LoadProfileKeys();
	/// The profile played keeps the game's bindings
	void KeepProfileKeys();
	/// The Players page lists the profiles, the one played picked
	void RefreshPlayersPage();
	/// Another profile is played: the menu and the options follow it
	void PlayerProfileChanged();
	/// The player's creature takes the name the profile played gives it
	void NameCreatureAfterProfile();
	/// Reads the current profile's own pictures for the designs of the symbols and the tattoos into the tattoo editor
	void ReadTattooPictures();
	/// The new player's box over the game, from the Players page
	void AskForAnotherPlayer(bool canCancel);
	/// The menu ended this game. The save on exit goes to its profile, and the next game starts once the save has its
	/// picture.
	void EndGame(game_session::End end);
	/// Once a frame, after the pictures of the saves came back: the next game starts when the game that ended has its
	/// save on exit complete
	void StartNextGameWhenSaved();
	/// The profile that the save on exit goes to as this game ends
	[[nodiscard]] game_session::ExitSave ExitSaveAsGameEnds(game_session::End end) const;
	/// The save on exit into the profile that the rules give. With the previous profile, the game plays as it while it
	/// saves, and keeps the profile picked in _profileAfterSave. Returns whether the game saved.
	bool SaveAsGameEnds(game_session::End end, bool quitting);
	/// A game starts as a continue: the save on exit of the profile loads, and the menu shows over it. With no save on
	/// exit that the game can open, or a load that fails, a new game starts. Returns whether a land is open.
	bool ContinueGame();
	/// The menu shows over a game that continued, which pauses the game, as Escape opens it
	void ShowMenuOnStart();
	/// Escape in play with no dialog open: the menu opens, unless a script's cut scene is on, and a help script holding
	/// the dialogue stops
	void HandleEscapeInPlay(uint16_t keyModifiers);
	/// F2 in play asks whether the player wants to go to the Gods' Playground, when the game may ask it. In Creature Isle,
	/// F2 shows the help page.
	void HandleTripKey();
	/// Once a frame: the answer to a question of the trip to the Gods' Playground, and what the answer starts
	void FollowPlaygroundTrip();
	/// The answer to the question about a new game, which Escape asks once the game is over
	void FollowNewGameQuestion();
	/// Once a frame outside the temple: where the hand's tooltip is drawn, and the status panel of the creature the hand
	/// is held to, or over
	void UpdateHandInterface();
	/// The interface's pick of what is under the cursor, at the frame as it is about to be drawn
	void PickUnderCursor(float seconds);
	/// The pick's last step, once the frame's interface is drawn
	void ResolveScreenShapes();
	/// The box of a save or a load, drawn and shown at once as a frame of its own over the last picture
	void ShowSavingBox(bool loading, bool darken);
	/// Whether the hand hovers over a thing: a one-shot bubble, or anything with a model that the cursor picks
	[[nodiscard]] bool HandOverThing() const;
	/// Whether a front-end box shows over the game: the game's menu, the question at the start of a new game, or the
	/// tattoo editor
	[[nodiscard]] bool FrontEndBoxShows() const;
	/// The view of the player's world camera for the help, none when the world camera does not show the world. The
	/// camera that watches a creature fight is part of the world camera.
	[[nodiscard]] static std::optional<help::profile::WorldCameraView> HelpWorldCameraView();
	/// The near plane for the camera at the height of `eye` above the land
	void FitNearClip(const glm::vec3& eye);
	/// The near plane for a view that the inspector shows, from the eye of that view. When the inspector gives the camera
	/// back, the camera gets its near plane back.
	void FitInspectorNearClip(bool shown, const glm::vec3& eyeBefore, const glm::vec3& focusBefore);
	/// Shows the camera where the inspector wants the frame drawn from (an override, a picture's), or gives the camera
	/// back its own place: the game's own frame (the hand, picking, the sound) goes by its own camera, only the drawing
	/// by the shown one
	void ShowInspectorCamera(bool shown);
	/// The inspector's override, while one is shown, for the pointer's work (the hand's ray, picking under the cursor)
	void ShowInspectorOverride(bool shown);
	/// Once a game turn outside the temple: the hand's tooltip for what it is over, "Interact" over the player's own
	/// creature
	void ProcessHandToolTipTurn();
	/// Each tenth turn: the hand shows the belief that the towns gained in the player at this computer
	void ShowBeliefGained();
	/// The tooltips that the hand submits this turn for what it holds and what is under the pointer
	void SubmitHandToolTips(gui::ToolTips& toolTips, std::optional<entt::entity> pointed);
	void ProcessTurnCheering();
	/// Where a point of the world is on the screen, in whole pixels, when it is on it
	/// Hangs the hand's tooltip by the hand as drawn this frame
	void UpdateHandToolTipAnchor();
	[[nodiscard]] std::optional<glm::vec2> OnScreen(glm::vec3 point) const;
	/// The floating numbers move on by some seconds
	void UpdateFloatingNumbers(float seconds);
	/// The marks over creatures that learn move on, and their bulbs and glows go to the effects to be drawn
	void UpdateLearningMarks(float milliseconds);
	/// The words of the marks over creatures that learn, placed on the screen for the interface
	void PlaceLearningTexts();
	/// The names display grows in or out over a frame of so many milliseconds of game time
	void UpdateVillagerLabels(float milliseconds) override;
	/// The floating numbers and the villagers' labels are given to the interface where they show from the camera the
	/// frame is drawn from, which is the inspector's while it shows one (a held camera, a picture's)
	void PlaceScreenLabels();

	std::optional<std::pair</* frame number */ uint32_t, /* output */ std::filesystem::path>> _requestScreenshot;
	/// For tools: the series of pictures that gives the next picture after each picture of it
	std::optional<screenshot_series::Series> _screenshotSeries;
	/// For tests: the frame at which the renderer makes the graphics device again
	std::optional<uint32_t> _deviceRestoreFrame;
	/// For tests: the frame at which the renderer loses the graphics device
	std::optional<uint32_t> _deviceLossFrame;
	/// For tests: the frame after which the window gets a new size, and that size
	std::optional<std::pair<uint32_t, glm::ivec2>> _resizeWindow;
	/// What the check of the turn's calls does
	TurnApiCheck _turnApiCheck {};
	/// Counts the reads of the registries that the draw makes (see ecs::DrawReadWatch)
	ecs::DrawReadWatch _drawReadWatch;
	/// When the turns of the next frame play beside the draw of this frame (deviation row 153)
	turn_beside_draw::Mode _turnBesideDraw {turn_beside_draw::Mode::On};
	/// With the "maximum detail" option on, the encode of a frame runs beside the steps of the next frame (deviation row
	/// 294)
	bool _encodeOverlap {true};
	/// The inspector gave its answers before this frame, while the tool held the game, so the frame does not ask it again
	bool _inspectorServedEarly {false};
	/// The requested screenshot leaves the debug windows out
	bool _screenshotHidesDebugGui {false};
	/// The near plane of the game's camera while the inspector shows a different view
	std::optional<float> _nearClipUnderInspector;
	/// A frame drawn without the debug windows though no picture is taken of it
	std::optional<uint32_t> _debugGuiHiddenFrame;
	std::unique_ptr<HandAnimation> _handAnimation;
	/// What the frame draws, as the steps of the frame left it before the draw
	std::unique_ptr<graphics::DrawnFrame> _drawnFrame;
	/// Poses the hand around the miracle seed it holds
	magic::HandHoldPoser _handHold;
	/// The changes of the hand that start a blend of the drawn hand
	hand_blend::ChangeTracker _handBlend;
	/// The search of the local network for game servers, for the multiplayer front end
	std::unique_ptr<online::LanDiscoveryInterface> _lanDiscovery;
	/// The pause that the menu holds while it is open
	gui::MenuPause _menuPause;
	/// Whether the menu was open in the last frame
	bool _menuWasOpen {false};
	/// Whether the main menu was the box that took the input in the last frame
	bool _mainMenuWasActive {false};
	/// The menu asked for this game to end and the next one to start: a new game, or a continue as the profile played
	std::optional<game_session::End> _gameEndAsked;
	/// The game ends and waits for the picture of its save on exit before the next game starts
	std::optional<game_session::End> _gameEnding;
	/// While the save on exit goes to the previous profile: the profile that the player picked, played again once the
	/// save is complete
	std::optional<std::u16string> _profileAfterSave;
	/// The question of the trip to the Gods' Playground that is on the screen
	std::optional<playground_trip::Question> _tripQuestion;
	/// Yes to the trip: the menu and the land information box stay as they are while the land of the Playground loads
	bool _boxesStayForTrip {false};
};
} // namespace openblack
