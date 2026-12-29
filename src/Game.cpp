/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Game.h"

#include <ctime>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>

#include <SDL.h>
#include <bgfx/bgfx.h>
#include <spdlog/spdlog.h>

#include "3D/DayNightClock.h"
#include "3D/GeneratedLand.h"
#include "3D/HandAnimation.h"
#include "3D/L3DMesh.h"
#include "3D/LandLightTable.h"
#include "3D/SkyFrame.h"
#include "3D/TempleInteriorInterface.h"
#include "3D/WaterRings.h"
#include "Audio/AudioManagerInterface.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/FightCameraModel.h"
#include "Commands/PlayerCommands.h"
#include "Common/BuildVersion.h"
#include "Common/PlayerProfiles.h"
#include "GameDetail.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/HelpSpeech.h"
#include "Sound/ScriptSoundEffect.h"
#include "Sound/SoundRequestInterface.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Common/DrawTrace.h"
#endif
#include "Common/DeveloperTools.h"
#include "Common/DeveloperToolsGate.h"
#include "Common/Edition.h"
#include "Common/ErrorReportsInterface.h"
#include "Common/ErrorReportsRules.h"
#include "Common/EventManager.h"
#include "Common/FatalMessage.h"
#include "Common/GameRandom.h"
#include "Common/MachineClock.h"
#include "Common/MainThreadQueue.h"
#include "Common/RandomNumberManager.h"
#include "Common/SideThread.h"
#include "Common/UserData.h"
#include "Common/X87Vector.h"
#include "Creature/CreatureRig.h"
#include "Creature/LeashOrders.h"
#include "Debug/DebugGuiInterface.h"
#include "Debug/FrameStatsLog.h"
#include "ECS/ChallengePictures.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/FloatingNumber.h"
#include "ECS/GamePlayers.h"
#include "ECS/LearningMarker.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/ComputerSettingsSystemInterface.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"
#include "ECS/Systems/CreatureCaveSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/CreatureWebPageSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/FilmCreatureSystemInterface.h"
#include "ECS/Systems/GatheringBoxSystemInterface.h"
#include "ECS/Systems/GestureEventsInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/IncomingMessageSystemInterface.h"
#include "ECS/Systems/InspectorLoading.h"
#include "ECS/Systems/InspectorSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/LoadFinishSystemInterface.h"
#include "ECS/Systems/LoadingScreenSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/MusicMoodSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/OwnReportSystemInterface.h"
#include "ECS/Systems/PauseTextSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/SimulationSystemInterface.h"
#include "ECS/Systems/SkySystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/SyncChecksumSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/TownDesireFlags.h"
#include "ECS/VillageTotem.h"
#include "ECS/VillagerLabelSource.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Graphics/FrameBuffer.h"
#include "Graphics/RendererInterface.h"
#include "Gui/Canvas.h"
#include "Gui/GameInterface.h"
#include "Gui/JoinOnlineEntry.h"
#include "Gui/MultiplayerFrontEnd.h"
#include "Gui/PingDisplay.h"
#include "Gui/StartupRules.h"
#include "Gui/StatisticsBoxRules.h"
#include "Hand/HandBlend.h"
#include "Hand/HandGrabRules.h"
#include "Hand/HandTrace.h"
#include "Hand/HandVisibility.h"
#include "Help/DialogueText.h"
#include "Help/HelpProfile.h"
#include "Help/SingAlong.h"
#include "Help/Spirits.h"
#include "Help/TurnCheer.h"
#include "Input/GameActionMapInterface.h"
#include "Input/LocalPlayer.h"
#include "Input/MouseWheel.h"
#include "LHScriptX/Script.h"
#include "LivingTurnOrder.h"
#include "Locator.h"
#include "Online/FirstStartRules.h"
#include "Online/HttpClientInterface.h"
#include "Online/LanDiscoveryInterface.h"
#include "Online/NetworkLand.h"
#include "Online/NetworkSession.h"
#include "Online/OnlineMapLand.h"
#include "Online/OnlineMapStoreInterface.h"
#include "Particles/LiquidParticles.h"
#include "PlayerSlots.h"
#include "Profiler.h"
#include "Resources/GameAssets.h"
#include "Resources/Loaders.h"
#include "Resources/ResourcesInterface.h"
#include "Serializer/FotFile.h"
#include "Simulation/ChecksumLog.h"
#include "Simulation/CommandLog.h"
#include "Simulation/FrameBody.h"
#include "Simulation/ProfileMenu.h"
#include "Simulation/TurnBody.h"
#include "Simulation/WorldStart.h"
#include "Temple/TempleHelp.h"
#include "Temple/TempleKeys.h"
#include "Video/VideoRules.h"
#include "Visual/DetailLevel.h"

#ifdef __ANDROID__
#include <spdlog/sinks/android_sink.h>
#endif
#if defined(OPENBLACK_INSPECTOR)
#include "Inspector/GameSeam.h"
#endif

using namespace openblack;
using namespace openblack::lhscriptx;
using namespace std::chrono_literals;
using namespace openblack::game_detail;

namespace
{

/// The window mode of a name in the settings of this computer
windowing::DisplayMode DisplayModeOf(std::string_view name, windowing::DisplayMode otherwise)
{
	if (name == "windowed")
	{
		return windowing::DisplayMode::Windowed;
	}
	if (name == "fullscreen")
	{
		return windowing::DisplayMode::Fullscreen;
	}
	if (name == "borderless")
	{
		return windowing::DisplayMode::Borderless;
	}
	return otherwise;
}

/// The game plays in a browser page
#if defined(__EMSCRIPTEN__)
constexpr bool k_Browser = true;
#else
constexpr bool k_Browser = false;
#endif

/// The player's creature in the falling spell's film and the film's effects, when the film shows them
std::optional<graphics::interface_creatures::FilmCreature> FilmCreatureShown()
{
	if (!Locator::filmCreatureSystem::has_value() || !Locator::windowing::has_value() ||
	    !Locator::videoSystem::value().HidesWorld())
	{
		return std::nullopt;
	}
	const auto shown = Locator::filmCreatureSystem::value().GetShown();
	if (!shown.has_value())
	{
		return std::nullopt;
	}
	// The renderer draws the creature over the film's picture, where the picture is on the window
	const auto size = Locator::windowing::value().GetSize();
	const auto rect = video::LetterboxRect(size.x, size.y);
	return graphics::interface_creatures::FilmCreature {
	    .copy = shown->copy,
	    .copyShown = shown->copyShown,
	    .view = shown->view,
	    .projection = shown->projection,
	    .viewOrigin = glm::vec2(static_cast<float>(rect.x), static_cast<float>(rect.y)),
	    .viewSize = glm::vec2(static_cast<float>(rect.width), static_cast<float>(rect.height)),
	    .light = shown->light,
	    .colour = shown->colour,
	    .added = shown->added,
	    .stars = shown->stars,
	    .fans = shown->fans,
	    .fanDepth = shown->fanDepth,
	};
}

} // namespace

namespace openblack::game_detail
{

PlayerNames LocalInputPlayer()
{
	return input::LocalPlayer(Locator::handSystem::has_value() ? &Locator::handSystem::value() : nullptr);
}

graphics::RendererInterface::DrawSceneDesc SceneDrawDesc(const EngineConfig& config, const graphics::DrawnFrame& frame,
                                                         bool drawHand)
{
	return {
	    .camera = frame.camera.get(),
	    .frameBuffer = nullptr,
	    .entities = Locator::entitiesRegistry::value(),
	    .time = frame.time,
	    .timeOfDay = config.timeOfDay,
	    .smallBumpMapStrength = graphics::detail_level::SmallBumpStrength(config.detail, config.smallBumpMapStrength),
	    .viewId = graphics::RenderPass::Main,
	    .drawSky = config.drawSky,
	    .drawWater = config.drawWater,
	    .drawIsland = config.drawIsland,
	    .drawEntities = config.drawEntities,
	    .drawSprites = config.drawSprites,
	    .drawVegetation = config.drawVegetation,
	    .drawBoundingBoxes = config.drawBoundingBoxes,
	    .cullBack = false,
	    .wireframe = config.wireframe,
	    .drawHand = drawHand,
	    .drawHandEffects = hand_visibility::ShowsMiracleEffects(drawHand, frame.templeActive),
	    .frame = &frame,
	};
}

bool InNetworkGame()
{
	return Locator::networkGame::has_value() && Locator::networkGame::value().Session() != nullptr &&
	       Locator::time::value().IsNetworkGame();
}

} // namespace openblack::game_detail

const std::string k_WindowTitle = "openblack";

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): the old callers find the game through this pointer
Game* Game::s_Instance = nullptr;

Game::Game(Arguments&& args) noexcept
    : _gamePath(args.gamePath)
    , _startMap(args.startLevel)
    , _playVideo(args.playVideo)
    , _filmSurface(args.filmSurface)
    , _preIntro(args.preIntro || args.launchSwitches.preIntroVideo)
    , _skipLogos(args.skipLogos)
    , _tipsScreenshot(args.tipsScreenshot)
    , _logoEffectAsked(args.logoEffect)
    , _newGameStart(args.newGameStart)
    , _newGameAsked(args.newGame || launch_switches::FirstGameOf(args.launchSwitches) == launch_switches::FirstGame::NewGame)
    , _continueAsked(args.continueGame)
    , _launchSwitches(args.launchSwitches)
    , _startTestbed(args.startTestbed || args.startGodsRingMap || args.scenario.has_value() ||
                    args.startGeneratedLand.has_value())
    , _startGodsRingMap(args.startGodsRingMap)
    , _leaveSlotsEmpty(args.leaveSlotsEmpty)
    , _startGeneratedLand(args.startGeneratedLand)
    , _scenarioRequest(args.scenario)
    , _inspectPort(args.inspectPort)
    , _simulation(args.simulation)
    , _profileFolder(args.profileFolder)
    // Any of these is a developer's or a tool's run; the game started plainly, or with only its window's size, mode,
    // backend, detail and logging chosen, is the player's
    , _automatedRun(args.startLevel != k_DefaultStartLevel || args.startTestbed || args.scenario.has_value() ||
                    args.newGameStart.has_value() || args.skipLogos || args.inspectPort.has_value() || args.seed.has_value() ||
                    !args.playVideo.empty() || args.numFramesToSimulate > 0 || args.requestScreenshot.has_value())
    , _screenshotRoot(args.screenshotRoot)
    , _seed(args.seed)
    , _networkGame(args.networkGame)
    , _throwLeadLatencyMs(args.throwLeadLatencyMs)
    , _networkJoin(args.networkJoin)
    , _networkLandPending(args.networkJoin.has_value())
    , _inspectInputLock(args.inspectInputLock)
#if defined(OPENBLACK_DEVELOPER_TOOLS)
    , _testbedWindow(!args.scenario.has_value() || !args.scenario->hideWindow)
#endif
    , _requestScreenshot(args.requestScreenshot)
    , _screenshotSeries(args.screenshotSeries)
    , _deviceRestoreFrame(args.deviceRestoreFrame)
    , _deviceLossFrame(args.deviceLossFrame)
    , _resizeWindow(args.resizeWindow)
    , _turnApiCheck(args.turnApiCheck)
    , _drawReadWatch(args.drawReadCheck)
    , _turnBesideDraw(args.turnBesideDraw)
    , _encodeOverlap(args.encodeOverlap)
{
	Locator::camera::emplace(glm::zero<glm::vec3>());
	_drawnFrame = std::make_unique<graphics::DrawnFrame>();
	// The screens of the start and of the loads, and the timers of the start
	InitializeLoadingScreens({
	    .quitRequested = [this]() { return _quitRequested; },
	    .requestQuit = [this]() { RequestQuit(); },
	    .followWindowSize = [this]() { FollowWindowSize(); },
	});
	// The work behind the loading screen at the end of a load
	InitializeLoadFinish({
	    .quitRequested = [this]() { return _quitRequested; },
	    .sizeSceneToWindow = [this]() { SizeSceneToWindow(); },
	    .handDrawn = [this]() { return IsHandDrawn(); },
	    .sceneDrawDesc =
	        [this](uint32_t time, bool drawHand) {
		        const auto& config = Locator::config::value();
		        game_detail::FillDrawnFrame(*_drawnFrame, config, time);
		        return game_detail::SceneDrawDesc(config, *_drawnFrame, drawHand);
	        },
	    .drawnFrame = [this]() -> graphics::DrawnFrame& { return *_drawnFrame; },
	});
	// The log of each part of the game
	simulation::StartLogs(args.logFile, args.logLevels);
	s_Instance = this;
	// The logs and tools of a tool's run read the request of the run, which the game keeps
	InitializeToolRun(_simulation, args.fightAutopilot, args.fightTranscriptFolder);
	for (const auto& ignored : args.ignoredDeveloperOptions)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "This build has no developer tools: it ignores the option {}", ignored);
	}
	StartEdition(args);

	auto& config = Locator::config::emplace();
	config.numFramesToSimulate = args.numFramesToSimulate;
	config.frameStatsInterval = args.frameStatsInterval;
	config.frameStatsViews = args.frameStatsViews;
	if (const auto lakeMirrors = graphics::lake_mirrors::ParseOptions(args.lakeMirrors))
	{
		config.lakeMirrors = *lakeMirrors;
	}
	else
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The lake mirror options \"{}\" are not known: the game uses the defaults",
		                   args.lakeMirrors);
	}
	config.aiTimesEvery = args.aiTimesEvery;
	config.turnStepTimesMs = args.turnStepTimesMs;
	// A tool's run with a fixed frame time draws the same frames each time, so its turns stop only on a budget asked for
	config.mindFrameBudgetMs = simulation::FrameBudgetMs(args.mindFrameBudgetMs,
	                                                     args.simulation.has_value() && args.simulation->frameTime.has_value());
	config.frameStatsOut = args.frameStatsOut;
	config.stageTimes = args.stageTimes;
	config.warmUpFirstFrame = args.warmUpFirstFrame;
	config.parallelDrawEncode = args.parallelDrawEncode;
	if (args.instanceWalk == "full")
	{
		config.instanceWalk = InstanceWalkMode::Full;
	}
	else if (args.instanceWalk == "check")
	{
		config.instanceWalk = InstanceWalkMode::Check;
	}
	else if (args.instanceWalk != "kept")
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The instance walk \"{}\" is not known: the game keeps the walk",
		                   args.instanceWalk);
	}
	config.lobbyOrigin = args.lobbyOrigin;
	config.lobbyTestAuthorities = args.lobbyTestAuthorities;
	config.useInternetWeather = args.useInternetWeather;
	config.simAccountEditor = args.simAccountEditor;
	config.simAccountDebugger = args.simAccountDebugger;
	config.showPing = args.showPing;
	config.mapPieceDelayMs = args.mapPieceDelayMs;
	config.dynamicTreeShadows = args.dynamicTreeShadows;
	config.maximumDetail = args.maximumDetail;
	config.unlockedBonusCreatures = args.unlockedBonusCreatures;
	config.footballAddOn = args.footballAddOn;
	// The settings of this computer give what the command line did not
	InitializeComputerSettings(player_profiles::SettingsFileFor(
	    {.profileFolder = _profileFolder, .userFolder = user_data::ProfileFolder(), .automated = _automatedRun},
	    user_data::SettingsFile()));
	const auto& kept = Locator::computerSettingsSystem::value().GetSettings();
	const auto start = computer_settings::Resolve({.width = static_cast<uint16_t>(args.windowWidth),
	                                               .height = static_cast<uint16_t>(args.windowHeight),
	                                               .vsync = args.vsync,
	                                               .detailLevel = args.detailLevel},
	                                              args.givenOnCommandLine, kept);
	config.resolution = {start.width, start.height};
	config.displayMode =
	    args.givenOnCommandLine.windowMode ? args.displayMode : DisplayModeOf(start.windowMode, args.displayMode);
	config.noDraw = args.noDraw;
	config.background = args.background;
	config.graphicsBackend = args.noDraw ? GraphicsBackend::Noop : args.graphicsBackend;
	config.vsync = start.vsync;
	config.clockedAudio = args.simulation.has_value() && args.simulation->frameTime.has_value();
	config.detailLevel = start.detailLevel;
	config.detail = graphics::detail_level::WithCustom(start.detailLevel, kept.customDetail);
	config.maxDetailLevel = start.maxDetailLevel;
	config.keptEffectsVolume = kept.effectsVolume;
	config.keptMusicVolume = kept.musicVolume;
	config.guiScale = args.guiScale;
}

Game::~Game() noexcept
{
	Locator::gameMusic::reset();
	// Its textures go before the renderer, and the temple's scrolls are written with its text
	if (Locator::temple::has_value())
	{
		Locator::temple::value().SetInterface(nullptr);
	}
	if (Locator::creatureCaveSystem::has_value())
	{
		Locator::creatureCaveSystem::value().SetInterface(nullptr);
	}
	if (Locator::miracleFxSystem::has_value())
	{
		Locator::miracleFxSystem::value().SetInterface(nullptr);
	}
	if (Locator::pauseTextSystem::has_value())
	{
		Locator::pauseTextSystem::value().SetInterface(nullptr);
	}
	if (Locator::incomingMessageSystem::has_value())
	{
		Locator::incomingMessageSystem::value().SetTexts(nullptr);
	}
	if (Locator::chatSystem::has_value())
	{
		Locator::chatSystem::value().SetTexts(nullptr);
	}
	if (Locator::gatheringBoxSystem::has_value())
	{
		Locator::gatheringBoxSystem::value().SetBox({});
	}
	if (Locator::saveGameSystem::has_value())
	{
		Locator::saveGameSystem::value().SetShowBox({});
		Locator::saveGameSystem::value().SetReportProblem({});
		Locator::saveGameSystem::value().SetHelpRecordFile({});
		Locator::saveGameSystem::value().SetStartFiles({});
	}
	Locator::screenFade::reset();
	Locator::gameInterface::reset();
	if (Locator::loadingScreenSystem::has_value())
	{
		Locator::loadingScreenSystem::value().ReleaseScreen();
	}
	// What the scripts asked of openblack that it can't do yet, for the natives to write next
	if (Locator::chlapi::has_value())
	{
		Locator::chlapi::value().LogStubCalls();
	}
	// The game keeps the help record of the player when it closes
	SaveHelpRecord();
	// The profile keeps the time played as the game closes
	if (Locator::playerProfileSystem::has_value())
	{
		Locator::playerProfileSystem::value().StopPlaying(static_cast<int64_t>(std::time(nullptr)));
	}
	if (Locator::landSystem::has_value())
	{
		Locator::landSystem::value().SetView(nullptr);
	}
	ReportTurnApiCheck();
	ReportDrawReadCheck();
	ShutDownServices();
	// A later caller of Instance must not get this game once it is gone
	if (s_Instance == this)
	{
		s_Instance = nullptr;
	}
	SDL_Quit(); // todo: move to GameWindow
	spdlog::shutdown();
	// The timers of the start that still run stop after the logs, so they write nothing
	Locator::loadingScreenSystem::reset();
	Locator::loadFinishSystem::reset();
	// A later game, or a test, must not find this one through the static pointer
	if (s_Instance == this)
	{
		s_Instance = nullptr;
	}
}

void Game::SetGameSpeed(float multiplier)
{
	Locator::time::value().SetSpeed(1.0f / multiplier);
}

float Game::GetGameSpeed() const
{
	return 1.0f / Locator::time::value().GetSpeed();
}

uint32_t Game::GetTurn() const
{
	return Locator::time::value().GetTurn();
}

bool Game::IsPaused() const
{
	return Locator::time::value().IsPaused();
}

bool Game::Update() noexcept
{
	// The frame's steps go in the game's order, because many systems depend on it (see game_frame::k_Frame)
	FrameState frame;
	// As the game stops for a minimised window, all sound stops. No sound starts again at the restore.
	const bool gameStops = game_frame::StopsGame(FrameGraphicsWindow());
	if (_frameLoop != nullptr && game_frame::StopsAllSound(std::exchange(_frameLoop->gameStopped, gameStops), gameStops) &&
	    Locator::sounds::has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("audio"), "The window is minimised: all sound stops");
		Locator::sounds::value().StopAllSounds();
	}
	auto& toolRun = Locator::toolRunSystem::value();
	if (!game_frame::PlayFrame([this, &frame, &toolRun](game_frame::Step step) {
		    return toolRun.PlayFrameStep(step, [this, &frame, step] { return PlayFrameStep(step, frame); });
	    }))
	{
		return false;
	}
	// A run ends after its last whole turn. A turn that waits to continue is not whole yet.
	if (sim_run::Finished(Locator::simulation::value().GetSettings(), simulation::WholeTurns()))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The simulation run is at its last turn, {}", Locator::time::value().GetTurn());
		LeaveAsObserverAtTheEndOfTheRun();
		return false;
	}
	// In a game alone, the temple holds the world. A run that stays there after the last input of its tool does not
	// come to its last turn. The tool gives a scenario, a file of recorded input or a file of commands.
	if (const auto& time = Locator::time::value(); sim_run::EndsHeldInTemple(
	        Locator::simulation::value().GetSettings(), time.IsHeld(), time.IsNetworkGame(),
	        !_scenarioRequest.has_value() &&
	            sim_run::ToolInputDone(_scenarioGaveAll && _scenarioGaveAll(),
	                                   _simulation.has_value() &&
	                                       (_simulation->inputPath.has_value() || _simulation->playCommandsPath.has_value()),
	                                   Locator::inspector::has_value() && Locator::inspector::value().InputWaits(),
	                                   _simulation.has_value() && _simulation->startPaused && Locator::inspector::has_value() &&
	                                       Locator::inspector::value().HoldsRun())))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "The temple holds the world after the last input of the tool: the simulation run ends at turn {}",
		                   time.GetTurn());
		return false;
	}
	// After the script of the game's end, the temple keeps the player in the save game room and holds the world. A run
	// that is there does not come to its last turn.
	if (const auto& time = Locator::time::value(); sim_run::EndsAtGameOver(
	        Locator::simulation::value().GetSettings(), time.IsHeld(), Locator::entitiesRegistry::value().Context().gameOver))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "The game is over and the temple holds the world: the simulation run ends at turn {}",
		                   time.GetTurn());
		return false;
	}
	// A game that joined from the command line stops when its network game ends: its world turns no more
	// After the out-of-sync box, the game stops on No and plays on with Yes
	if (_leaveNetworkGame)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The player left the network game: the game stops");
		return false;
	}
	// A run of the tools stops after the last turn of a decided network game: no turn comes after it
	if (Locator::simulation::value().GetSettings().untilTurn.has_value() && Locator::networkGame::has_value())
	{
		const auto* session = Locator::networkGame::value().Session();
		const auto last = session != nullptr ? session->StoppedAfter() : std::nullopt;
		if (last.has_value() && simulation::WholeTurns() > *last)
		{
			// The log names the last turn by the number of the world, as the line of the decision does
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The turns of the network game stopped after turn {}: the game stops",
			                   *last + 1);
			LeaveAsObserverAtTheEndOfTheRun();
			return false;
		}
	}
	if (_joinedFromCommandLine && Locator::networkGame::has_value() && !Locator::networkGame::value().InGame() &&
	    !_outOfSyncAsked && !_connectionLost.Told())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The network game ended: the game stops");
		return false;
	}
	// The browser gave no device that stays after a loss: the game stops with a message on the page
	if (Locator::rendererInterface::has_value() && Locator::rendererInterface::value().DeviceRecoveryFailed())
	{
		ShowFatalMessage("The graphics device is lost",
		                 "The browser lost the graphics device and did not give a new device that the game can use. "
		                 "Reload the page to start the game again.");
		return false;
	}
	const auto& config = Locator::config::value();
	return config.numFramesToSimulate == 0 || _frameCount < config.numFramesToSimulate;
}

void Game::StartFrame(FrameState& frame)
{
	auto& profiler = Locator::profiler::value();

	profiler.Frame();

	auto& config = Locator::config::value();

	auto previous = profiler.GetEntries().at(profiler.GetEntryIndex(-1)).frameStart;
	auto current = profiler.GetEntries().at(profiler.GetEntryIndex(0)).frameStart;
	// Prevent spike at first frame
	if (previous.time_since_epoch().count() == 0)
	{
		current = previous;
	}
	frame.deltaTime = std::chrono::duration_cast<std::chrono::microseconds>(current - previous);

	Locator::debugGui::value().SetScale(config.guiScale);
	// The clock of this frame moved on at the end of the last frame, when this frame's turns played beside its draw
	// A game that steps deterministically gives no time to a frame in which a turn waits between two players to continue.
	// Thus the frames after the turn get the same times as the frames of a turn that does not wait (deviation row 288).
	const bool stepWaits = Locator::time::value().GetFixedFrameTime().has_value() && Locator::landSystem::has_value() &&
	                       Locator::landSystem::value().IsTurnSplit();
	// A frame that plays while the tool holds the run after a fixed step only draws a picture of the last stepped frame.
	// The frame in which the step ends is such a frame too. When the inspector answered before this frame, its answer
	// already decided the frame.
	const bool holdsFixedStep =
	    Locator::inspector::has_value() && (_inspectorServedEarly ? Locator::inspector::value().HoldsFixedStep()
	                                                              : Locator::inspector::value().HoldsFixedStepAtService());
	_onlyDrawsHeldFrame = sim_run::OnlyDrawsHeldFrame(holdsFixedStep, _scenarioRequest.has_value());
	_frameWithoutTime = stepWaits || _onlyDrawsHeldFrame;
	const bool clockMovedBeside = _frameLoop != nullptr && _frameLoop->turnsPlayedBeside;
	if (!clockMovedBeside && !_frameWithoutTime)
	{
		Locator::time::value().Update();
	}
	// The debug inspector answers what was asked since the last frame, and holds or releases the game for stepping,
	// before the frame's input and turn. When it answered before this frame, it does not answer again.
	if (Locator::inspector::has_value() && !std::exchange(_inspectorServedEarly, false))
	{
		Locator::inspector::value().Service();
	}
	// A step or a resume that the inspector answered in this frame releases the run: the frame plays and its clock moves on
	if (_onlyDrawsHeldFrame &&
	    !sim_run::OnlyDrawsHeldFrame(Locator::inspector::value().HoldsFixedStep(), _scenarioRequest.has_value()))
	{
		_onlyDrawsHeldFrame = false;
		_frameWithoutTime = stepWaits;
		if (!clockMovedBeside && !_frameWithoutTime)
		{
			Locator::time::value().Update();
		}
	}
	// Stepped deterministically, a frame takes the fixed time the clock gives it, whatever the wall clock says. After
	// frames that the tool held, the frame takes the time of the last frame that played.
	frame.deltaTime = sim_run::FrameDeltaTime(frame.deltaTime, _lastFrameDeltaTime, std::exchange(_heldBefore, false),
	                                          Locator::time::value().GetFixedFrameTime());
	_lastFrameDeltaTime = frame.deltaTime;

	// The physics world isn't stepped: the game's objects don't move as rigid bodies, and the world only answers the
	// rays cast for the hand, the camera and the like. Stepping it let the features fall and lose their turn.
}

std::chrono::duration<float, std::milli> Game::GetDeltaTime() const
{
	return Locator::landSystem::value().GetTurnDeltaTime();
}

void Game::StartEdition(const Arguments& args) const
{
	const auto start = edition::StartOf(args.edition, args.creatureIslePath, args.gamePath, developer_tools::k_Built);
	if (start.choice.refusal.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The game does not start Creature Isle: {}. The base game starts.",
		                    edition::RefusalText(*start.choice.refusal));
		// The log is a file that the player does not see. Tell the player before the base game starts.
		const auto message = edition::RefusalMessage(*start.choice.refusal, start.refusedFolder);
		std::cerr << message << '\n';
		// A run that no person watches must not wait at a message box
		if (!_automatedRun && !args.background)
		{
			ShowFatalMessage("Creature Isle cannot start", message);
		}
	}
	const auto edition = start.choice.edition;
	InitializeEdition(edition, start.folder, start.speciesFolder);
	if (start.folder.has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "Edition: {} ({}). The game reads a file from \"{}\" first, then from the base game's folder.",
		                   edition::Name(edition), edition::Id(edition), player_profiles::PathForLog(*start.folder));
	}
	else
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Edition: {} ({})", edition::Name(edition), edition::Id(edition));
	}
	if (start.speciesFolder.has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "The base game reads the Chicken and the Crocodile of Creature Isle from \"{}\", for the creature "
		                   "files that Creature Isle saved.",
		                   player_profiles::PathForLog(*start.speciesFolder));
	}
	// Each error report and crash report names the game
	if (Locator::errorReports::has_value())
	{
		Locator::errorReports::value().SetTag(error_reports::k_EditionTagName, edition::Id(edition));
	}
}

bool Game::Initialize() noexcept
{
	auto& config = Locator::config::value();
	Locator::loadingScreenSystem::value().StartStartupTimer(_launchTime);

	if (config.graphicsBackend != GraphicsBackend::Noop || config.noDraw)
	{
		uint32_t extraFlags = 0;
		if (config.graphicsBackend == GraphicsBackend::Metal)
		{
			extraFlags |= SDL_WINDOW_METAL;
		}
		openblack::InitializeWindow(edition::WindowTitle(k_WindowTitle, Locator::edition::value().GetEdition()),
		                            config.resolution.x, config.resolution.y, config.displayMode, extraFlags,
		                            config.background);
	}

	using filesystem::Path;
	// The services that the game shares with the dedicated server come first, then the services that show the world
	InitializeSimulationCore();
	Locator::mainThreadQueue::value().SetCheck(_turnApiCheck);
	if (!InitializeEngine(config.graphicsBackend, config.vsync))
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("game"), "Failed to initialize engine services.");
		// A run that no person watches must not wait at a message box
		if (!_automatedRun && !config.background)
		{
			ShowFatalMessage("The game cannot start",
			                 "The graphics card could not start the game. The memory of the graphics card is possibly full. "
			                 "Close other programs that use the graphics card, then start the game again.");
		}
		return false;
	}
	// The sound starts at the volumes that this computer keeps
	if (config.keptEffectsVolume.has_value())
	{
		Locator::audio::value().SetSfxVolume(*config.keptEffectsVolume);
	}
	if (config.keptMusicVolume.has_value())
	{
		Locator::audio::value().SetMusicVolume(*config.keptMusicVolume);
	}
	// The renderer starts at the window's size
	if (Locator::windowing::has_value())
	{
		_windowSize = windowing::SizeFollower(glm::u16vec2(Locator::windowing::value().GetSize()));
	}
	Locator::loadingScreenSystem::value().StartupStep("window, renderer and audio device");
	auto& fileSystem = Locator::filesystem::value();
	_buildVersion = game_assets::ReadBuildVersion(fileSystem);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "openblack build {}", _buildVersion.Text());
	auto& events = Locator::events::value();

	events.AddHandler(std::function([this, &config](const SDL_Event& event) {
		// If gui captures this input, do not propagate
		if (!Locator::debugGui::value().ProcessEvents(event))
		{
			// In one frame, a key that goes down again with the same modifiers, and no other key down between, does
			// nothing. A repeat of a held key is a key down too.
			if (event.type == SDL_KEYDOWN && !Locator::gameActionSystem::value().KeepKeyDown(event))
			{
				return;
			}
			// At each key that goes down, a repeat of a held key too, the game finds again whether a box has the keyboard
			if (event.type == SDL_KEYDOWN)
			{
				// The scripts see each key that goes down, also a key that a box, a video or the menu takes
				Locator::gameActionSystem::value().HoldKey(static_cast<int>(event.key.keysym.scancode));
				Locator::gameActionSystem::value().BoxKeyDown(Locator::gameInterface::has_value() &&
				                                              Locator::gameInterface::value().BoxTakesKeyboard());
			}
			// A full-screen video takes Escape: it fades out, unless Shift or Ctrl is held. A held Escape repeats, and the
			// game counts each repeat: the first repeat during the fade ends the video at once
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE &&
			    Locator::videoSystem::value().Escape((event.key.keysym.mod & KMOD_SHIFT) != 0,
			                                         (event.key.keysym.mod & KMOD_CTRL) != 0))
			{
				return;
			}
			// The tattoo editor's dialog takes the keyboard and mouse while it is open, Escape and Enter included
			if (Locator::gameInterface::has_value() && Locator::gameInterface::value().GetTattooEditor().IsOpen() &&
			    Locator::windowing::has_value() &&
			    Locator::gameInterface::value().ProcessEvent(event,
			                                                 static_cast<glm::u16vec2>(Locator::windowing::value().GetSize())))
			{
				return;
			}
			// The multiplayer front end's boxes take the keyboard and the mouse while they are up, Escape too
			if (Locator::gameInterface::has_value() && Locator::gameInterface::value().GetMultiplayerBoxes().IsActive() &&
			    Locator::windowing::has_value() &&
			    Locator::gameInterface::value().ProcessEvent(event,
			                                                 static_cast<glm::u16vec2>(Locator::windowing::value().GetSize())))
			{
				return;
			}
			// The line of the chat takes the keyboard while it has the focus, Escape and Return too
			if (Locator::gameInterface::has_value() && Locator::gameInterface::value().ChatWantsKeys() &&
			    Locator::windowing::has_value() &&
			    Locator::gameInterface::value().ProcessEvent(event,
			                                                 static_cast<glm::u16vec2>(Locator::windowing::value().GetSize())))
			{
				return;
			}
			// Inside the temple, Escape goes back to its main room and out, as the temple's keys do. The temple keeps the
			// key also when Escape does not act.
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && event.key.repeat == 0 &&
			    Locator::temple::has_value() && Locator::temple::value().Active())
			{
				const auto& director = Locator::cinematicDirectorSystem::value();
				const openblack::temple::keys::EscapeFacts facts {
				    .modifierHeld = (event.key.keysym.mod & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT)) != 0,
				    .scriptBars = director.IsWideScreenOn() && director.GetWideScreenOwner() != 0,
				    .gameOver = Locator::entitiesRegistry::value().Context().gameOver,
				};
				if (openblack::temple::keys::EscapeLeavesRoom(facts))
				{
					Locator::temple::value().Escape();
				}
				else if (openblack::temple::keys::EscapeAsksNewGame(facts) && Locator::gameInterface::has_value())
				{
					Locator::gameInterface::value().AskNewGameQuestion();
				}
				return;
			}
			// The Creature Cave shown on its own closes on Escape
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && event.key.repeat == 0 &&
			    Locator::creatureCaveSystem::has_value() && Locator::creatureCaveSystem::value().Escape())
			{
				return;
			}
			// F2 in play asks the question of the trip to the Gods' Playground. The game takes the key, also when it asks
			// nothing.
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F2 && event.key.repeat == 0 &&
			    Locator::gameInterface::has_value())
			{
				HandleTripKey();
				return;
			}
			// Escape in play, with no dialog open. The box of a question of the trip takes Escape itself.
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && Locator::gameInterface::has_value() &&
			    !Locator::gameInterface::value().IsDialogOpen() &&
			    !Locator::gameInterface::value().GetTattooEditor().IsOpen() &&
			    !Locator::gameInterface::value().IsTripQuestionUp())
			{
				HandleEscapeInPlay(event.key.keysym.mod);
				return;
			}
			// The game's menu takes Escape, and the keyboard and mouse while it is open
			if (Locator::gameInterface::has_value() && Locator::windowing::has_value() &&
			    Locator::gameInterface::value().ProcessEvent(event,
			                                                 static_cast<glm::u16vec2>(Locator::windowing::value().GetSize())))
			{
				HandleInterfaceAction();
				return;
			}
			// An event that stops the game keeps it stopped, whatever the events after it in the same frame are
			if (!this->ProcessEvents(event))
			{
				config.running = false;
			}
			Locator::gameActionSystem::value().ProcessEvent(event);
		}
	}));

	if (!fileSystem.IsPathValid(_gamePath))
	{
		// The desktop game with no install gets the game files from the site (deviation 313)
		const online::first_start::StartFacts facts {
		    .web = online::first_start::k_WebBuild,
		    .window = Locator::windowing::has_value() && config.graphicsBackend != GraphicsBackend::Noop,
		    .gamePathValid = false,
		    .siteConfigured = config.lobbyOrigin.has_value(),
		    .automated = _automatedRun,
		};
		if (!online::first_start::ShowsWindow(facts))
		{
			// no key, don't guess, let the user know to set the command param
			ShowFatalMessage("Game Path missing", "Game path was not supplied, use the -g command parameter to set it.");
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to find the GameDir.");
			return false;
		}
		auto folder = RunFirstStartWindow();
		if (!folder.has_value())
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The player closed the first-start window: the game stops");
			_closedBeforeStart = true;
			return false;
		}
		_gamePath = std::move(*folder);
	}

	fileSystem.SetGamePath(_gamePath);
	// Creature Isle reads a file from its own folder first, then from the folder of the base game
	fileSystem.SetEditionFolder(Locator::edition::value().GetFolder());

	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "The GamePath is \"{}\".", player_profiles::PathForLog(fileSystem.GetGamePath()));
	Locator::config::value().language = game_assets::ReadGameLanguage(fileSystem);

	if (std::filesystem::path(_startMap).is_absolute())
	{
		if (std::find(_startMap.begin(), _startMap.end(), "Scripts") != _startMap.end())
		{
			auto p = _startMap;
			while (p.filename() != "Scripts" && p != p.parent_path())
			{
				p = p.parent_path();
			}
			fileSystem.AddAdditionalPath(p.parent_path());
		}
		else
		{
			fileSystem.AddAdditionalPath(_startMap.parent_path());
		}
	}
	else if (const auto land = _startMap == k_DefaultStartLevel ? MapScriptLand() : std::nullopt; land)
	{
		// With no land asked for, a new game starts on the land that the map script names
		_startMap = *land;
	}
	else if (online_map_land::IsOnlineMap(_startMap.generic_string()))
	{
		// A land of a network game is in the game's folder, such as "Online Maps/mpm_2p_1.map"
	}
	else
	{
		_startMap = fileSystem.GetPath<Path::Scripts>() / _startMap;
	}

	const auto profiles = ProfileStore();
	_developerProfile = profiles.developer;
	if (!InitializeGame(profiles))
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("game"), "Failed to initialize game services.");
		return false;
	}
	Locator::loadingScreenSystem::value().StartupStep("game services and shaders");
	// The game is the view of the land's loads
	Locator::landSystem::value().SetView(this);
	Locator::landSystem::value().SetNewGameStart(_newGameStart);
	// A game that joins a game server gets the humans of its land from the network session
	Locator::landSystem::value().SetHumansFromSession(_networkJoin.has_value());
	// A deterministic run: every random number from the seed, the date and the mouse that the view report gives pinned
	if (_seed.has_value())
	{
		Locator::rng::value().SetRunSeed(*_seed);
		Locator::time::value().RestartClock(ecs::systems::TimeSystemInterface::k_DeterministicDate);
		if (Locator::ownReportSystem::has_value())
		{
			Locator::ownReportSystem::value().PinSystemMouse(platform_mouse::k_DeterministicRunMouse);
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Seeded run: seed {}, date pinned", *_seed);
	}
	// A simulation run: each frame takes a fixed game time from the first, so that the run plays the same turns at any
	// speed
	if (_simulation.has_value())
	{
		Locator::simulation::value().SetSettings(_simulation->settings);
		if (const auto refusal = simulation::ApplySoakTools(_simulation->soak); refusal.has_value())
		{
			SPDLOG_LOGGER_CRITICAL(spdlog::get("game"), "The simulation run cannot start: {}", *refusal);
			return false;
		}
		// The computer gods of these slots start at a random alignment, for a tool run (deviation 280)
		if (!_simulation->randomAlignmentSlots.empty() && Locator::computerPlayerSystem::has_value())
		{
			Locator::computerPlayerSystem::value().SetStartAlignments(
			    computer_player::AlignmentsOfRandomSlots(_simulation->randomAlignmentSlots));
		}
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		if (_simulation->worldSeed.has_value())
		{
			Locator::gameRandom::value().SetMapStartSeed(*_simulation->worldSeed);
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Simulation run: each map starts the synced seed at {}",
			                   *_simulation->worldSeed);
		}
#endif
		if (_simulation->frameTime.has_value())
		{
			Locator::time::value().SetFixedFrameTime(*_simulation->frameTime);
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Simulation run: fast {}, frame time {} us, draw every {}, until turn {}",
		                   _simulation->settings.fast, _simulation->frameTime.value_or(std::chrono::microseconds {0}).count(),
		                   _simulation->settings.drawEvery, _simulation->settings.untilTurn.value_or(0));
	}
	if (_throwLeadLatencyMs.has_value())
	{
		Locator::handSystem::value().FixReportLatency(_throwLeadLatencyMs);
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The reports of the hand have a fixed latency of {} ms", *_throwLeadLatencyMs);
	}
	// A game that joins a server from the command line loads its land as a network game, as the server does
	if (_networkGame || _networkJoin.has_value())
	{
		Locator::time::value().SetNetworkGame(true);
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The world plays as a network game");
	}
	// The debug inspector answers from the first frame; the game carries on without it if it can't listen. Until then,
	// while the game's data loads, it answers that the game is loading
	std::optional<ecs::systems::InspectorLoading> loadingData;
	if (_inspectPort.has_value())
	{
		// An agent drives it: the player's mouse and keyboard are kept out while a client is connected, so that a knock
		// of the mouse doesn't spoil its tests; from the start for a headless run, or never when asked
#if defined(OPENBLACK_INSPECTOR)
		const bool started = StartInspector(*_inspectPort, inspector::MakeGameSeam());
#else
		const bool started = StartInspector(*_inspectPort);
#endif
		if (started)
		{
			loadingData.emplace("game data");
			Locator::gameActionSystem::value().SetInputLockMode(_inspectInputLock);
			Locator::toolRunSystem::value().StartFightTools(_networkLandPending);
		}
	}
	Locator::toolRunSystem::value().StartSimulationLogs();

	// The logos, the first run's pre-intro and the tips screen, which stays up while the rest loads. Closing the window
	// meanwhile ends the game at its first frame
	PlayStartupScreens();
	Locator::loadingScreenSystem::value().StartupStep("logos, pre-intro and tips screen");

	// Every resource of the game's data, as the dedicated server registers them too. The game is the view of the start.
	if (!simulation::RegisterWorldData(*this))
	{
		return false;
	}
	Locator::loadingScreenSystem::value().StartPrefetchTimer();
	return true;
}

void Game::StartupStep(std::string_view step)
{
	if (Locator::loadingScreenSystem::has_value())
	{
		Locator::loadingScreenSystem::value().StartupStep(step);
	}
}

bool Game::Run() noexcept
{
	switch (StartRun())
	{
	case RunStart::Failed:
		return false;
	case RunStart::Done:
		return true;
	case RunStart::Play:
		break;
	}
	// The game resets the input before the first frame: the typed characters that wait go
	if (Locator::gameInterface::has_value())
	{
		Locator::gameInterface::value().ClearTypedQueue();
	}
	while (RunFrame())
	{
	}
	EndRun();
	return true;
}

Game::RunStart Game::StartRun() noexcept
{
	auto& config = Locator::config::value();

	// The -SKIRMISH switch shows the skirmish box before the first land, when the player has a profile. The
	// -MULTIPLAYER switch opens the multiplayer front end before the first frame, in the temple of the land that
	// starts, when the player has a profile.
	auto start = game_session::Start::NewGame;
	// A network game's land starts from the state that every computer of the game starts it from
	if (_networkGame || _networkJoin.has_value())
	{
		simulation::PrepareNetworkLand(Locator::rng::value().GetRunSeed());
	}
	if (_leaveSlotsEmpty)
	{
		Locator::landSystem::value().SetLeaveSlotsEmpty(true);
	}
	if (_startGodsRingMap)
	{
		// The map for 32 gods, as a network game plays it
		if (!LoadGodsRingMap())
		{
			return RunStart::Failed;
		}
	}
	else if (_startGeneratedLand.has_value())
	{
		// A generated land is a developer tool for now, as the testbed is
		if (!developer_tools::Allowed(developer_tools::Action::ScenarioLoad) ||
		    !Locator::landSystem::value().LoadGeneratedLand(*_startGeneratedLand))
		{
			return RunStart::Failed;
		}
	}
	else if (_startTestbed)
	{
		LoadTestbed();
	}
	else
	{
		// A first start: the new player is asked their name before the first land; closing the window meanwhile ends
		// the game at its first frame. A first start always starts a new game.
		const bool hadProfile = HasPlayerProfiles();
		AskForNewPlayer();
		// The skirmish box comes only for a player who had a profile. Start Game starts the skirmish on the land picked;
		// Back continues as a plain start does, from the save on exit or with a new game.
		std::optional<std::filesystem::path> skirmishLand;
		bool skirmishBack = false;
		if (launch_switches::FirstGameOf(_launchSwitches) == launch_switches::FirstGame::Skirmish && hadProfile &&
		    !_newGameAsked)
		{
			skirmishLand = AskForSkirmishLand();
			skirmishBack = !skirmishLand.has_value();
			// The window closed, or the run reached its number of frames, while the box was up
			if (_quitRequested)
			{
				return RunStart::Done;
			}
		}
		// With no player profile, the -MULTIPLAYER switch starts a new game as with no switch. In a browser, the front
		// end opens after the new player's box.
		_frontEndOnStart = join_online_entry::FrontEndOnStart({
		    .multiplayerSwitch = launch_switches::FirstGameOf(_launchSwitches) == launch_switches::FirstGame::Multiplayer,
		    .hadProfile = hadProfile,
		    .hasProfile = HasPlayerProfiles(),
		    .browser = k_Browser,
		});
		// A plain start continues from the save on exit of the player. The continue loads the save once the scripts are
		// ready, because the save keeps the state of the scripts.
		start = game_session::FirstStart({.hadProfile = hadProfile,
		                                  .developerRun = _automatedRun,
		                                  .newGameAsked = _newGameAsked,
		                                  .continueAsked = _continueAsked});
		if (skirmishLand.has_value())
		{
			start = game_session::Start::Skirmish;
		}
		else if (skirmishBack)
		{
			start = game_session::Start::Continue;
		}
		start = game_session::Resolve(start,
		                              Locator::saveGameSystem::has_value() && Locator::saveGameSystem::value().HasExitSave());
		if (start == game_session::Start::Skirmish &&
		    !LoadMap(*skirmishLand, loading::LoadingClock::Mode::Tips, land_change::Kind::Skirmish))
		{
			return RunStart::Failed;
		}
		if (start == game_session::Start::NewGame &&
		    !LoadMap(_startMap, loading::LoadingClock::Mode::Tips, land_change::Kind::NewGame))
		{
			return RunStart::Failed;
		}
	}
	Locator::loadingScreenSystem::value().StartupStep("first land");
	// The time played that the save game room shows counts from here, by the system clock
	if (Locator::playerProfileSystem::has_value())
	{
		Locator::playerProfileSystem::value().StartPlaying(static_cast<int64_t>(std::time(nullptr)));
	}

	// The story's scripts run the first land; on the testbed they would set its time of day and stop its clock. A
	// playground starts as the playground menu starts one: the scripts are made ready, but no story begins and the
	// start-of-game question isn't asked. A network game starts no story either.
	auto& lands = Locator::landSystem::value();
	const bool startStory = !_startTestbed && start == game_session::Start::NewGame &&
	                        new_game_choice::FirstLandStartsStory(Locator::entitiesRegistry::value().Context().skirmish,
	                                                              Locator::time::value().IsNetworkGame());
	if (!lands.StartChallengeScripts(startStory))
	{
		return RunStart::Failed;
	}
	// A continue loads the save on exit, or starts a new game when it cannot
	bool continued = false;
	if (start == game_session::Start::Continue)
	{
		continued = ContinueGame();
		if (lands.GetLandPath().empty())
		{
			return RunStart::Failed;
		}
	}
	Locator::loadingScreenSystem::value().StartupStep("story scripts");
	// The -CONVERT switch: the game loads its first land and then closes before the first frame of play. The logo
	// effect does not play.
	if (_launchSwitches.convert && !_startTestbed)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The -CONVERT switch: the land is loaded, the game closes");
		return RunStart::Done;
	}
	// The world starts to play, with the game as its view
	// A run with a fixed frame time and a network game load every resource before the first frame, as the game server
	const bool loadAllFirst =
	    (_simulation.has_value() && _simulation->frameTime.has_value()) || _networkGame || _networkJoin.has_value();
	simulation::BeginPlay(continued, loadAllFirst, *this);
	_frameCount = 0;
	_frameLoop = std::make_unique<FrameLoop>();
	_frameLoop->startTicks = Locator::time::value().GetTicks();
	// The hash of the checksum of the last turn of a frame waits for the draw, and the threads make it while the draw
	// reads the world
	if (Locator::syncChecksumSystem::has_value())
	{
		Locator::syncChecksumSystem::value().SetHashBesideDraw(true);
	}
	if (config.aiTimesEvery > 0 && Locator::computerPlayerSystem::has_value())
	{
		Locator::computerPlayerSystem::value().SetTimesReport(config.aiTimesEvery);
	}
	// A tool option can keep the stage clock off for a measured run
	Locator::profiler::value().SetStageClockOff(!config.stageTimes);
	if (config.frameStatsInterval > 0)
	{
		_frameLoop->frameStats.emplace(config.frameStatsInterval, config.frameStatsViews,
		                               Locator::rendererInterface::value().GetPipelinesMade(),
		                               std::filesystem::path(config.frameStatsOut));
		if (config.frameStatsViews)
		{
			Locator::rendererInterface::value().SetProfile(true);
		}
		// The slow frames' lines tell the draws by group and by view
		Locator::rendererInterface::value().SetCountDraws(true);
		// The frame statistics log the stages of the frames
		Locator::profiler::value().SetReader(Profiler::Reader::FrameStats, true);
	}
	_frameLoop->frameStart = std::chrono::steady_clock::now();
	return RunStart::Play;
}

void Game::StartPlayView()
{
	if (_filmSurface == "555")
	{
		Locator::videoSystem::value().SetFilmSurface(graphics::film_surface::Format::Rgb555);
	}
	else if (_filmSurface == "565")
	{
		Locator::videoSystem::value().SetFilmSurface(graphics::film_surface::Format::Rgb565);
	}
	else if (_filmSurface == "none")
	{
		Locator::videoSystem::value().SetFilmSurface(std::nullopt);
	}
	if (_playVideo == "intro")
	{
		Locator::videoSystem::value().Play(ecs::systems::k_IntroFilm);
		Locator::videoSystem::value().ScheduleIntro();
	}
	else if (_playVideo == "fall")
	{
		Locator::videoSystem::value().StartFallingSpell();
	}
	else if (!_playVideo.empty())
	{
		Locator::videoSystem::value().Play(_playVideo);
	}

	// The custom music player gets the tracks of the custom music folder in the profile folder
	if (Locator::musicMoodSystem::has_value())
	{
		Locator::musicMoodSystem::value().LoadFolder();
	}
	// The game loop starts: the help record of the player comes from their profile, and the game writes it back at once
	LoadHelpRecord();
	SaveHelpRecord();
	// Each save writes the help record, and each load reads it again
	if (Locator::saveGameSystem::has_value())
	{
		Locator::saveGameSystem::value().SetHelpRecordFile(
		    {.write = [this]() { SaveHelpRecord(); }, .read = [this]() { LoadHelpRecord(); }});
	}
}

void Game::BeforeFirstFrame(bool continued)
{
	// A join from the command line: the land loaded, so the game joins the server and waits for its start
	if (auto join = std::exchange(_networkJoin, std::nullopt); join.has_value() && Locator::networkGame::has_value())
	{
		_joinedFromCommandLine = Locator::networkGame::value().Join(std::move(*join));
		if (!_joinedFromCommandLine)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The game cannot join the game server");
		}
		// The game is in a network game already, so the -MULTIPLAYER switch does not open the front end
		_frontEndOnStart = false;
	}
	// The first game of the program starts with the logo effect and its sound, before the menu shows
	if (startup::PlaysLogoEffect(_automatedRun, _logoEffectAsked, false))
	{
		Locator::loadingScreenSystem::value().PlayLogoEffect();
	}
	// The -MULTIPLAYER switch: the multiplayer front end opens in place of the menu
	if (std::exchange(_frontEndOnStart, false) && OpenFrontEndInPlaceOfMenu())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The -MULTIPLAYER switch: the multiplayer front end opens");
		return;
	}
	// A game that continued from the save on exit starts under the menu
	if (game_session::ShowsMenuOnStart(game_session::Start::Continue, continued))
	{
		ShowMenuOnStart();
	}
}

bool Game::ServeHeldRun()
{
	if (!Locator::inspector::has_value() || !Locator::time::has_value())
	{
		return false;
	}
	// A run that a tool started paused, or a run that the inspector holds after a step with a fixed frame time
	const bool steppedByTool =
	    (_simulation.has_value() && _simulation->startPaused) || Locator::inspector::value().HoldsFixedStep();
	// The frames that a picture of the inspector needs also play: they only draw while the run holds after a fixed step.
	// The inspector watches each picture until the renderer writes its file.
	const bool pictureWaits = Locator::inspector::value().HoldsFixedStep() && Locator::inspector::value().PictureWaits();
	const bool workWaits = _scenarioRequest.has_value() || _requestScreenshot.has_value() || pictureWaits;
	if (!sim_run::SkipsHeldFrame(steppedByTool, Locator::time::value().IsPaused(), workWaits))
	{
		return false;
	}
	// The tool can change what an encode beside the game's thread reads, thus that encode ends first
	FinishFrameBeside();
	Locator::inspector::value().ServiceHeld();
	// The window stays responsive. The events wait in the queue for the next frame that plays.
	SDL_PumpEvents();
	if (!Locator::time::value().IsPaused())
	{
		// The tool released the game: this frame plays, and it does not ask the inspector again
		_inspectorServedEarly = true;
		return false;
	}
	_heldBefore = true;
#if !defined(__EMSCRIPTEN__)
	// The tool holds the game: the loop waits a short time, so that it does not use all of the processor
	std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
	return true;
}

uint64_t Game::InspectorViewWrites()
{
	return Locator::inspector::has_value() ? Locator::inspector::value().ViewWrites() : 0;
}

bool Game::RunFrame() noexcept
{
	// A run that a tool steps plays no frame while the tool holds it. The wall clock sets the number of these frames.
	if (ServeHeldRun())
	{
		return true;
	}
	// The work of the frame starts here. In a web browser, the wait for the display frame is before this point.
	const auto workStart = std::chrono::steady_clock::now();
	const auto turnBefore = Locator::time::has_value() ? std::optional(Locator::time::value().GetTurn()) : std::nullopt;
	if (!Update())
	{
		// The frame that encoded beside the steps of this frame ends
		FinishFrameBeside();
		// The game ends with this frame: the checksum of its last turn does not wait for a draw
		Locator::syncChecksumSystem::value().FinishHash();
		return false;
	}
	// The encode of the last frame ran beside the steps of this frame (deviation row 294). It ends, and its frame goes to
	// the graphics, before this frame changes the caches and the drawn copy.
	FinishFrameBeside();
	auto& config = Locator::config::value();
	auto& profiler = Locator::profiler::value();
	const auto startTicks = _frameLoop->startTicks;
	auto& frameStats = _frameLoop->frameStats;
	auto& frameStart = _frameLoop->frameStart;
	{
		// What the loading threads finished goes into the caches, and they're given a little more
		auto& resources = Locator::resources::value();
		resources.UpdateLoading(k_FrameLoadBudget, k_FrameUploads);
		// The web game asks for the art of the species that the scripts which started can make
		if (Locator::creatureArtSystem::has_value())
		{
			auto& art = Locator::creatureArtSystem::value();
			art.Update();
			// The species whose art arrived get the spare textures for their painted skins before their first frame
			if (const auto skins = art.TakeSkinsToPrepare(); skins > 0 && Locator::rendererInterface::has_value())
			{
				Locator::rendererInterface::value().PrepareCreatureSkins(skins);
			}
		}
		if (auto& screens = Locator::loadingScreenSystem::value();
		    screens.TimesPrefetch() && resources.PendingCount() == resources.HeldCount())
		{
			screens.FinishPrefetchTimer();
		}

		// An entry into the temple from now on waits for the next frame, because it is too late for the picture of this one
		if (Locator::temple::has_value())
		{
			Locator::temple::value().FrameStarts();
		}

		// The time since the loop started, in milliseconds, by the game's clock
		const uint32_t drawMs = Locator::time::value().GetTicks() - startTicks;
		// The frame is drawn from where the inspector shows the camera (an override, a picture's), while everything the
		// game did this frame went by its own camera, which it gets back once the frame is drawn
		ShowInspectorCamera(true);
		// A held frame with a new camera, or after a tool changed a thing, first makes the things in view ready. A frame in
		// which the world of a game server loaded does this too.
		if (sim_run::RefreshesHeldView(_onlyDrawsHeldFrame, config.drawEntities, _entitiesReadyFor,
		                               Locator::camera::value().GetViewProjectionMatrix(),
		                               InspectorViewWrites() != _entitiesReadyAtWrites))
		{
			RefreshHeldView();
		}
		// The game's interface over the scene, its labels over things placed from the camera the scene is drawn from. It
		// is laid out before the scene, so that the creatures it shows over itself are drawn in the same frame as it.
		PlaceScreenLabels();
		PlaceLearningTexts();
		// In the fast simulation mode the game draws only some frames, or none. It also draws the frame of a picture
		// that a tool asks for.
		const bool pictureWanted = _requestScreenshot.has_value() && _requestScreenshot->first == _frameCount;
		const bool drawsFrame =
		    sim_run::DrawsFrame(Locator::simulation::value().GetSettings(), _frameCount, pictureWanted) && DoesFrameGraphics();
		// The turns of the next frame that play on their own thread, beside the encode or beside the end of the draw
		bool turnsBeside = false;
		// The encode of this frame runs on the encode thread, beside the steps of the next frame
		bool encodesBeside = false;
		bool screenShapesResolved = false;
		if (drawsFrame && Locator::gameInterface::has_value() && Locator::windowing::has_value())
		{
			const auto mouse = Locator::gameActionSystem::value().GetPointerPosition();
			Locator::gameInterface::value().Draw(static_cast<glm::u16vec2>(Locator::windowing::value().GetSize()), mouse,
			                                     machine_clock::Ticks(), Locator::debugGui::value().IsMouseOverWindow());
			ShowTattooMenuCreature();
		}
		if (drawsFrame)
		{
			// The sun, the moon and the dome's blend of this frame, for drawing it. Under a film that hides the world, the
			// dome does not follow the sky, thus the dome loses no rows.
			if (Locator::skySystem::has_value())
			{
				const auto& films = Locator::videoSystem::value();
				Locator::skySystem::value().UpdateFrame(
				    sky_frame::DrawsSky(config.drawSky, films.CoversScreen(), films.HidesWorld()));
			}
			// With the "maximum detail" option, the encode of this frame runs beside the steps of the next frame (deviation
			// row 294). The drawn copy then points to a copy of the models, which the steps of the next frame do not change.
			encodesBeside = EncodesFrameBeside(pictureWanted);
			// The draw reads the world only through the drawn copy
			FillDrawnFrame(*_drawnFrame, config, drawMs, encodesBeside);
			// A frame that only draws a picture of a held run gives no real time to the steps of the draw, so that the
			// next stepped frame shows the same as without the picture
			if (_onlyDrawsHeldFrame)
			{
				_drawnFrame->clock.frameRealTime = std::chrono::milliseconds(0);
				_drawnFrame->clock.framePaceTime = std::chrono::milliseconds(0);
			}
			auto section = profiler.BeginScoped(Profiler::Stage::SceneDraw);
			auto drawDesc = SceneDrawDesc(config, *_drawnFrame, IsHandDrawn());
			// The main pass submits the labels in the world among its draws, at the points where the game adds them
			if (Locator::gameInterface::has_value())
			{
				drawDesc.submitWorldLabels = [](graphics::WorldLabelGroup group) {
					Locator::gameInterface::value().SubmitWorldLabels(group);
				};
				drawDesc.submitLearningWords = [](uint32_t mark) { Locator::gameInterface::value().SubmitLearningWords(mark); };
			}
			// The effects over the stone hands read the light of the land of this frame
			if (Locator::spellIconSystem::has_value())
			{
				drawDesc.landShaded = [] { Locator::spellIconSystem::value().LightHandHolderEffects(); };
			}
			// Nothing of the world shows under a video that covers the screen, nor behind the falling spell's film
			const auto& videos = Locator::videoSystem::value();
			if (videos.CoversScreen() || videos.HidesWorld())
			{
				bgfx::touch(static_cast<bgfx::ViewId>(graphics::RenderPass::Main));
				// The interface's creatures of this frame are not shown, and are not kept for the next
				Locator::rendererInterface::value().ShowInterfaceCreatures({});
				// The film's copy of the creature and its motes go into the drawn copy before the draw
				const auto film = FilmCreatureShown();
				if (film.has_value())
				{
					Locator::rendererInterface::value().FillFilmCreature(*_drawnFrame, *film);
				}
				WatchDrawReads(true);
				if (film.has_value())
				{
					Locator::rendererInterface::value().DrawFilmCreature(drawDesc, *film);
				}
				WatchDrawReads(false);
			}
			else
			{
				// The effects step their walks and copy what they draw before the checksum reads the world beside the draw
				Locator::rendererInterface::value().FillDrawnEffects(*_drawnFrame, drawDesc);
				Locator::syncChecksumSystem::value().StartHashBesideDraw();
				if (encodesBeside)
				{
					// The encode thread draws the scene, then the labels that the scene did not draw. The steps of the next
					// frame start meanwhile.
					Locator::rendererInterface::value().DrawSceneBeside(
					    drawDesc,
					    [] {
						    if (Locator::gameInterface::has_value())
						    {
							    Locator::gameInterface::value().SubmitWaitingWorldLabels();
						    }
					    },
					    [this] { FinishFrameBeside(); });
					_frameLoop->frameBeside.emplace();
				}
				else
				{
					// The draw reads only the drawn copy now. Thus the turns of the next frame can play beside the encode of
					// the draw (deviation row 153). The pick's last step does not read the draw, so it goes before the
					// turns.
					if (TurnsPlayBesideDraw())
					{
						ResolveScreenShapes();
						screenShapesResolved = true;
						turnsBeside = StartTurnsBesideDraw(true);
					}
					WatchDrawReads(true);
					Locator::rendererInterface::value().DrawScene(drawDesc);
					WatchDrawReads(false);
				}
			}
			// The labels that the scene did not draw, such as in the temple, go after it. The encode thread draws them
			// after an encode beside the next frame.
			if (!encodesBeside && Locator::gameInterface::has_value())
			{
				Locator::gameInterface::value().SubmitWaitingWorldLabels();
			}
		}
		// The checksum of the turns of this frame is complete before anything changes the world again. The turns beside
		// the encode finish it on their thread before they start.
		if (!turnsBeside)
		{
			auto section = profiler.BeginScoped(Profiler::Stage::SyncChecksum);
			Locator::syncChecksumSystem::value().FinishHash();
		}

		if (!screenShapesResolved)
		{
			ResolveScreenShapes();
		}

		{
			auto section = profiler.BeginScoped(Profiler::Stage::GuiDraw);
			const bool screenshotThisFrame = _requestScreenshot.has_value() && _requestScreenshot->first == _frameCount;
			if (screenshotThisFrame)
			{
				Locator::rendererInterface::value().RequestScreenshot(_requestScreenshot->second);
			}
			if (_deviceRestoreFrame == _frameCount)
			{
				Locator::rendererInterface::value().RequestDeviceRestore(graphics::device_restore::Request::MakeAgain);
			}
			if (_deviceLossFrame == _frameCount)
			{
				Locator::rendererInterface::value().RequestDeviceRestore(graphics::device_restore::Request::Lose);
			}
			// The next frame finds the new size of the window and follows it, as when the player changes the size
			if (_resizeWindow.has_value() && _resizeWindow->first == _frameCount && Locator::windowing::has_value())
			{
				Locator::windowing::value().SetSize(_resizeWindow->second);
			}
			// The pictures of a challenge, of the creature's page and of a saved game are of the frame that the game draws
			// next, without the debug windows. The renderer draws that frame aside and shows it in the window, so the debug
			// windows stay on the screen.
			// After an encode beside the next frame, the end of that encode does these draws (see FinishFrameBeside)
			if (drawsFrame && !encodesBeside)
			{
				static_cast<void>(Locator::rendererInterface::value().ReleasePicturesForFrame());
			}
			const bool hiddenThisFrame = _debugGuiHiddenFrame == _frameCount;
			const bool drawsDebugGui = drawsFrame && (!screenshotThisFrame || !_screenshotHidesDebugGui) && !hiddenThisFrame;
			if (encodesBeside)
			{
				_frameLoop->frameBeside->drawsDebugGui = drawsDebugGui;
			}
			else if (drawsDebugGui)
			{
				// The debug windows draw after the scene. The check counts their reads with names of their own.
				WatchDrawReads(true, true);
				Locator::debugGui::value().Draw();
				WatchDrawReads(false);
			}
		}

		// The turns of the next frame may play beside the end of the draw (deviation row 153), when they did not start
		// beside the encode
		if (!turnsBeside)
		{
			turnsBeside = StartTurnsBesideDraw(false);
		}
		// After an encode beside the next frame, the frame goes to the graphics when that encode ends (see FinishFrameBeside)
		if (!encodesBeside)
		{
			auto section = profiler.BeginScoped(Profiler::Stage::RendererFrame);
			Locator::rendererInterface::value().Frame();
		}
		if (turnsBeside)
		{
			FinishTurnsBesideDraw();
		}
		// The challenges' pictures whose screens are back
		auto& renderer = Locator::rendererInterface::value();
		ecs::challenge_pictures::Collect(
		    Locator::entitiesRegistry::value(),
		    {.take = [&renderer](const std::string& name) { return renderer.TakeScreenPicture(name); },
		     .failed = [&renderer](const std::string& name) { return renderer.TakeScreenshotFailure(name).has_value(); }},
		    ecs::challenge_pictures::ProfileFiles());
		// The pictures of the saved games whose screens are back
		if (Locator::saveGameSystem::has_value())
		{
			Locator::saveGameSystem::value().CollectPictures(
			    {.take = [&renderer](const std::string& name) { return renderer.TakeScreenPicture(name); },
			     .failed = [&renderer](const std::string& name) { return renderer.TakeScreenshotFailure(name).has_value(); }});
			// The saves whose world files did not write completely are told to the player
			Locator::saveGameSystem::value().ReportWriteProblems();
		}
		// The player goes into the temple after the frame that the game took the picture of
		if (Locator::temple::has_value())
		{
			Locator::temple::value().FrameDrawn();
		}
		// The pictures of the player's creature whose screens are back
		// A frame that was not drawn gets no picture back
		if (drawsFrame && Locator::creatureWebPageSystem::has_value())
		{
			Locator::creatureWebPageSystem::value().CollectPictures(
			    {.take = [&renderer](const std::string& name) { return renderer.TakeScreenPicture(name); },
			     .failed = [&renderer](const std::string& name) { return renderer.TakeScreenshotFailure(name).has_value(); }});
		}
		// A quick load that a command of the turns asked for, a load from the save room, or the load as the player leaves
		// the Gods' Playground, loads after the draw of the frame, as the game does. The load keeps only the open block of the
		// commands of the old world.
		if (Locator::saveGameSystem::has_value())
		{
			std::ignore = Locator::saveGameSystem::value().LoadAskedSlot();
		}
		// The turns beside the draw had the camera of the game back before they started
		if (!turnsBeside)
		{
			ShowInspectorCamera(false);
		}

		// Clear the stale screenshot request
		if (_requestScreenshot.has_value())
		{
			if (_requestScreenshot->first <= _frameCount)
			{
				_requestScreenshot = std::nullopt;
			}
		}
		// A series of pictures asks for its next picture when no other picture waits
		if (_screenshotSeries.has_value() && !_requestScreenshot.has_value())
		{
			if (const auto next = screenshot_series::NextFrameAfter(*_screenshotSeries, _frameCount); next.has_value())
			{
				_requestScreenshot = std::make_pair(*next, screenshot_series::PathOf(*_screenshotSeries, *next));
			}
			else
			{
				_screenshotSeries.reset();
			}
		}

		_frameCount++;
		// The frame rate of the statistics uses the machine clock of the game. When each frame has a fixed time, each run
		// gets the same rate.
		_statisticsFrameRate.Frame(std::exchange(_frameLoop->statisticsTicks, std::nullopt).value_or(machine_clock::Ticks()),
		                           _frameCount);
		// The game is playable from its first frame drawn
		Locator::loadingScreenSystem::value().FinishStartupTimer("first frame");

		const auto workEnd = std::chrono::steady_clock::now();
#if !defined(__EMSCRIPTEN__)
		// While the game stops for a minimised window, the loop waits a short time, so that it does not use all of the
		// processor
		if (game_frame::StopsGame(FrameGraphicsWindow()))
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
#endif
		// A simulation run at the normal speed waits until the frame took its fixed game time in real time too
		auto& simulation = Locator::simulation::value();
		if (const auto wait = sim_run::PaceWait(
		        simulation.GetSettings(), Locator::time::value().GetFixedFrameTime(),
		        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - frameStart));
		    wait.count() > 0)
		{
			std::this_thread::sleep_for(wait);
		}
		const auto frameEnd = std::chrono::steady_clock::now();
		simulation.FrameEnded(std::chrono::duration<float, std::milli>(frameEnd - frameStart).count());
		// The run record keeps the time of each stage too, to find what costs more as a run goes on. A frame without stage
		// times adds nothing to them.
		if (const auto& entry = profiler.GetEntries().at(profiler.GetEntryIndex(0)); entry.stagesTimed)
		{
			std::array<float, static_cast<size_t>(Profiler::Stage::_count)> stageMs {};
			std::ranges::transform(entry.stages, stageMs.begin(), [](const Profiler::Scope& scope) {
				return std::chrono::duration<float, std::milli>(scope.total).count();
			});
			simulation.StagesEnded(stageMs);
		}
		if (frameStats.has_value())
		{
			frameStats->Frame({.milliseconds = std::chrono::duration<float, std::milli>(frameEnd - frameStart).count(),
			                   .workMilliseconds = std::chrono::duration<float, std::milli>(workEnd - workStart).count(),
			                   .playedTurn = Locator::time::has_value() && turnBefore != Locator::time::value().GetTurn(),
			                   .turn = Locator::time::value().GetTurn()},
			                  profiler, Locator::rendererInterface::value().GetPipelinesMade(),
			                  // While an encode runs beside the next frame, the counts are of the last encode that ended
			                  encodesBeside ? _frameLoop->besideDrawCounts
			                                : Locator::rendererInterface::value().TakeDrawCounts());
		}
		frameStart = frameEnd;
		// A close of the window ends the game here, at the end of the frame. The close waits while a script's cut scene
		// runs, and while the game stops for a minimised window.
		const auto& director = Locator::cinematicDirectorSystem::value();
		if (game_session::CloseEndsGame(_closeAsked, director.IsWideScreenOn() && director.GetWideScreenOwner() != 0,
		                                game_frame::StopsGame(FrameGraphicsWindow())))
		{
			return false;
		}
	}
	return true;
}

void Game::EndRun() noexcept
{
	// The last frame that encoded beside the game's thread ends before the end of the game reads the world
	FinishFrameBeside();
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	// A run that ends before its scenario is laid out, or before its checks are decided, still writes its report
	if (_scenarioRequest.has_value() && _scenarioRequest->checks)
	{
		fmt::print(stderr, "Scenario {}: the run ended before the scenario started\n", _scenarioRequest->id);
		_exitCode = testbed_scenarios::checks::ExitCodeOf(testbed_scenarios::checks::Verdict::Failed);
	}
	else if (_scenarioEnd)
	{
		_scenarioEnd();
	}
#endif
	// As the player leaves the game, the game saves it into the slot of the save on exit
	SaveAsGameEnds(game_session::End::Quit, true);
	// As the game ends, the player's creature is written to their files as it is now
	if (Locator::creatureCarryOverSystem::has_value())
	{
		Locator::creatureCarryOverSystem::value().EndGame();
	}
	// The last line of an orderly end: a log that stops without it, and without a crash report, was ended from outside
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game ends after {} frames, at turn {}", _frameCount,
	                   Locator::time::value().GetTurn());
	Locator::profiler::value().SetReader(Profiler::Reader::FrameStats, false);
	_frameLoop.reset();
}
