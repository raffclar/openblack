/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The steps of the game's frame: the turns, the interface, the entities, the screen marks, the labels, the temple and
// the draws before the first frame

#include <cstdlib>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include <spdlog/spdlog.h>

#include "3D/DayNightClock.h"
#include "3D/HandAnimation.h"
#include "3D/HandMorph.h"
#include "3D/L3DMesh.h"
#include "3D/TempleInteriorInterface.h"
#include "3D/WaterRings.h"
#include "Audio/AudioManagerInterface.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/CreatureCameraModel.h"
#include "Camera/ScriptCameraModel.h"
#include "Camera/WorldCamera.h"
#include "Common/BuildVersion.h"
#include "Game.h"
#include "GameDetail.h"
#include "Sound/AudioTurn.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/HelpSpeech.h"
#include "Sound/ScriptSoundEffect.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Common/DrawTrace.h"
#include "Common/FramePace.h"
#endif
#include "Common/GameLanguage.h"
#include "Common/GameRandom.h"
#include "Common/MachineClock.h"
#include "Common/MainThreadQueue.h"
#include "Common/RandomNumberManager.h"
#include "Common/SideThread.h"
#include "Creature/CreatureFightHud.h"
#include "Debug/DebugGuiInterface.h"
#include "Debug/FrameStatsLog.h"
#include "Debug/ThreadCpuTime.h"
#include "ECS/Archetypes/SkyArchetype.h"
#include "ECS/ChallengePictures.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/FloatingNumber.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/LearningMarker.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/DrawnOnScreen.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/FloatingNumber.h"
#include "ECS/GamePlayers.h"
#include "ECS/GameSpeed.h"
#include "ECS/LearningMarker.h"
#include "ECS/Map.h"
#include "ECS/OtherPlayerSparkles.h"
#include "ECS/ProfileAlignment.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/AbodeSoundSystemInterface.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimatedStaticSystemInterface.h"
#include "ECS/Systems/BoatLaunchSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CloudSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/CreatureWebPageSystemInterface.h"
#include "ECS/Systems/DesignedWaterfallSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/FloatingNumberSystemInterface.h"
#include "ECS/Systems/GameAudioSystemInterface.h"
#include "ECS/Systems/GameKeysSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandPressSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/HighDetailSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerDisciples.h"
#include "ECS/Systems/InspectorSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/MistSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/OwnReportSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/ParticleSystemInterface.h"
#include "ECS/Systems/PauseTextSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PuzzleTotemSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/RewardSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptControlSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/SyncChecksumSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TornadoSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/TurnCheerSystemInterface.h"
#include "ECS/Systems/VegetationInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/TownDesireFlags.h"
#include "ECS/TreeRoots.h"
#include "ECS/VillageTotem.h"
#include "ECS/VillagerLabelSource.h"
#include "EngineConfig.h"
#include "Graphics/FrameBuffer.h"
#include "Graphics/RendererInterface.h"
#include "Gui/GameInterface.h"
#include "Gui/HandToolTips.h"
#include "Gui/MultiplayerFrontEnd.h"
#include "Gui/PingDisplay.h"
#include "Gui/StartupRules.h"
#include "Gui/WorldToolTipRules.h"
#include "Gui/WorldToolTips.h"
#include "Hand/HandBlend.h"
#include "Hand/HandGrabRules.h"
#include "Hand/HandTrace.h"
#include "Help/DialogueText.h"
#include "Help/HelpProfile.h"
#include "Help/SingAlong.h"
#include "Help/Spirits.h"
#include "Help/TurnCheer.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"
#include "Magic/TownBelief.h"
#include "Online/HttpClientInterface.h"
#include "Online/NetworkSession.h"
#include "Particles/DrawnEffectSteps.h"
#include "Particles/LiquidParticles.h"
#include "Profiler.h"
#include "Resources/Loaders.h"
#include "Resources/ResourcesInterface.h"
#include "Serializer/FotFile.h"
#include "Simulation/ChecksumLog.h"
#include "Simulation/CommandLog.h"
#include "Simulation/FrameBody.h"
#include "Simulation/ProfileMenu.h"
#include "Simulation/TurnBody.h"
#include "Simulation/WorldStart.h"

#if defined(__EMSCRIPTEN__)
#include "Web/WebPlatform.h"
#endif

using namespace openblack;
using namespace openblack::game_detail;

namespace
{

/// The player of this computer is in the temple. In a network game the world's turns go on there, and their audio
/// plays the temple's sounds.
bool PlayerInTemple()
{
	return Locator::temple::has_value() && Locator::temple::value().Active();
}

} // namespace

bool Game::PlayFrameStep(game_frame::Step step, FrameState& frame)
{
	using game_frame::Step;
	// While the window is minimised, a desktop game with one player stops its turns, its keys and its input. A network game
	// and the web game continue their turns and their keys. In each case the camera, the start of the draw, the hand and
	// the world's draw stop, and the film's clock continues.
	if (const auto window = FrameGraphicsWindow(); !game_frame::DoesStep(step, window))
	{
		// The game reads the events of the window, so that it sees the restore and the request to close
		if (step == Step::Input && game_frame::StopsGame(window))
		{
			ReadWindowEvents();
		}
		return true;
	}
	// While a turn waits between two players to continue, the frame draws the world as the turn left it. The steps that
	// move the world between turns wait for the end of the turn (deviation row 288).
	const bool turnWaits = Locator::landSystem::has_value() && Locator::landSystem::value().IsTurnSplit();
	if (turnWaits && game_frame::WaitsForWholeTurn(step))
	{
		return true;
	}
	// A game that steps deterministically does the steps of one frame for each turn that waits. The steps before the
	// turns wait in each frame that started with a turn that waited, and the steps after the turns wait until the turn
	// ends. A frame that only draws a picture while the tool holds the run does none of these steps.
	if (Locator::time::value().GetFixedFrameTime().has_value() && game_frame::WaitsForWholeStepTurn(step) &&
	    (step < Step::Turns ? _frameWithoutTime : (turnWaits || _onlyDrawsHeldFrame)))
	{
		return true;
	}
	switch (step)
	{
	case Step::FrameClock:
		StartFrame(frame);
		break;
	case Step::Input:
		UpdateInput();
		break;
	case Step::KeyCommands:
		// During a silence of the game server no key sends a command
		if (!_serverSilent)
		{
			Locator::gameKeysSystem::value().SubmitKeyCommands();
		}
		break;
	case Step::ScreenMarks:
		UpdateScreenMarks();
		break;
	case Step::DebugGui:
		return UpdateDebugGui();
	case Step::Interface:
		UpdateInterfaceFrame(frame.deltaTime);
		break;
	case Step::Turns:
	{
		// A scenario asked for is laid out on a fresh testbed before the turns, as a load is
		if (_scenarioStager && _scenarioRequest.has_value())
		{
			// A turn that waits to continue ends before the scenario lays out its world. The encode beside this frame ends
			// before the scenario changes the world.
			FinishFrameBeside();
			Locator::landSystem::value().FinishSplitTurn();
			_scenarioStager();
		}
		// The turns of this frame played beside the draw of the last frame (deviation row 153)
		if (_frameLoop != nullptr && std::exchange(_frameLoop->turnsPlayedBeside, false))
		{
			return true;
		}
		// A turn can load a land or give work to the graphics, thus the encode beside this frame ends before it
		if (TurnCanPlay())
		{
			FinishFrameBeside();
		}
		return PlayTurns();
	}
	case Step::SendCommands:
		// A tool's run that plays the commands of a file does no command of its own player
		if (_simulation.has_value() && _simulation->playCommandsPath.has_value())
		{
			Locator::playerCommandSystem::value().Reset();
			if (Locator::helpProfileSystem::has_value())
			{
				std::ignore = Locator::helpProfileSystem::value().MakeReport(false, std::nullopt, false);
			}
			std::ignore = Locator::handPressSystem::value().TakeDialogueClick();
			break;
		}
		// A tool's run can keep the camera out of the commands, so that two runs give the same commands. During a silence
		// of the game server the hand and the camera do not move, so no report of them goes.
		if ((!_simulation.has_value() || !_simulation->settings.noHandReports) && !_serverSilent)
		{
			Locator::ownReportSystem::value().ReportHand(_cameraIcons);
		}
		// During a silence of the game server no report of the help and no dialogue click goes. The next report after the
		// silence tells the changes.
		if (!_serverSilent)
		{
			Locator::ownReportSystem::value().ReportHelp({
			    .frontEndBoxShows = [this] { return FrontEndBoxShows(); },
			    .worldCameraView = &Game::HelpWorldCameraView,
			});
			SendDialogueClick();
		}
		Locator::playerCommandSystem::value().SendOpenBlock();
		if (Locator::saveGameSystem::has_value())
		{
			Locator::saveGameSystem::value().SendAskedSlotSaves();
		}
		break;
	case Step::FrameTime:
		// The frame's game time: none while paused, quicker or slower with the game speed
		Locator::time::value().UpdateFrame();
		// The steps of a sixtieth of a second that the hand, the strokes, the throws and the camera take in this frame
		Locator::time::value().StepInput(InputStepTime(frame.deltaTime));
		// The camera reads the mouse of the frame divided across these steps
		Locator::gameActionSystem::value().SplitInput(Locator::time::value().GetInputSteps());
		break;
	case Step::FilmClock:
		// The clock of a full-screen video counts the frames that are due by the real clock
		Locator::videoSystem::value().CountDueFrames(machine_clock::Now());
		break;
	case Step::DrawClock:
		// The real time since the last draw, which the steps of the draw go by
		Locator::time::value().StartDraw();
		break;
	case Step::Video:
		// A full-screen video shows the frames that are due, fades, and ends
		Locator::videoSystem::value().Update(machine_clock::Now());
		break;
	case Step::PauseText:
		// The words of the pause and the speed, as the draw finishes
		UpdatePauseText();
		break;
	case Step::ScreenFade:
		// The colour over the screen fades by the real time of the draw
		if (Locator::gameInterface::has_value())
		{
			const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
			Locator::gameInterface::value().GetScreenFade().Update(
			    static_cast<uint32_t>(Locator::time::value().GetFrameRealTime().count()), inTemple);
		}
		break;
	case Step::CameraMouse:
		// The camera reads the movement of the mouse and of the hand of this frame as it moves, after the turns
		// The first step of the input reads its part of the mouse. A frame with no step keeps the mouse for the next step.
		// During a silence of the game server the camera does not read the mouse.
		if (const auto& steps = Locator::time::value().GetInputSteps(); steps.count > 0 && !_serverSilent)
		{
			// The world's camera behind the temple reads the mouse too
			auto* world = world_camera::BehindTemple();
			const bool player = !Locator::cameraPathSystem::value().HoldsCamera();
			if (player || world != nullptr)
			{
				auto& actions = Locator::gameActionSystem::value();
				actions.UseInputStep(0);
				const auto time = std::chrono::duration_cast<std::chrono::microseconds>(steps.Time(0));
				if (player)
				{
					Locator::camera::value().HandleActions(time);
				}
				if (world != nullptr)
				{
					world->HandleActions(time);
				}
				actions.UseInputStep(std::nullopt);
			}
		}
		break;
	case Step::CameraPaths:
		Locator::cameraPathSystem::value().Update(frame.deltaTime, Locator::time::value().GetFrameGameTime());
		break;
	case Step::CameraControllers:
		UpdateCameraControllers(frame.deltaTime);
		break;
	case Step::Camera:
		UpdateCamera();
		break;
	case Step::CameraShake:
	{
		// The blasts' rubble lies and fades, their dust flies and the camera shakes
		auto explosions = Locator::profiler::value().BeginScoped(Profiler::Stage::ExplosionUpdate);
		Locator::explosionSystem::value().Update(
		    std::chrono::duration<float, std::milli>(Locator::time::value().GetFrameGameTime()).count());
		// The camera keeps this view, with the shake of this frame, for its rays to the land on the next frame. A command
		// of this frame that puts the camera does not change the view of these rays.
		Locator::camera::value().KeepDrawnView();
		break;
	}
	case Step::Temple:
		UpdateTemple(frame.deltaTime);
		break;
	case Step::Bookmarks:
	{
		// The markers of the bookmarks throb on, only on a frame that draws the land
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		const bool landHidden = Locator::videoSystem::has_value() &&
		                        (Locator::videoSystem::value().CoversScreen() || Locator::videoSystem::value().HidesWorld());
		Locator::cameraBookmarkSystem::value().Update(Locator::time::value().GetFrameGameTime(), !inTemple && !landHidden);
		break;
	}
	case Step::HighDetail:
		// The villagers a script draws in high detail are drawn as usual once its cinema bars are gone
		Locator::highDetailSystem::value().Update();
		break;
	case Step::CreaturePoses:
		UpdateCreaturePoses();
		break;
	case Step::FrameEffects:
		UpdateFrameEffects();
		break;
	case Step::Hand:
		UpdateHandFrame(frame.deltaTime);
		break;
	case Step::Entities:
		UpdateEntitiesFrame(frame.deltaTime);
		break;
	case Step::Audio:
	{
		// The frame stats show the time of the audio, with the music, as a stage of its own
		auto audio = Locator::profiler::value().BeginScoped(Profiler::Stage::UpdateAudio);
		Locator::audio::value().Update();
		break;
	}
	case Step::Online:
		UpdateOnline();
		FollowGameEnd();
		TellLeaves();
		TellEditorRefusals();
		TellTimeNotices();
		break;
	case Step::CameraKeys:
		UpdateCameraKeys(frame.deltaTime);
		break;
	case Step::ProfileAlignment:
		Locator::landSystem::value().KeepAlignmentInProfile();
		break;
	case Step::_Count:
		break;
	}
	return true;
}

bool Game::PlayTurns()
{
	// The game is the view of the turns
	Locator::landSystem::value().PlayTurns(*this);
	// A turn that stops in the turns step continues in the turns step of the next frame
	if (_frameLoop != nullptr)
	{
		_frameLoop->turnStoppedBeside = false;
	}
	return true;
}

bool Game::TurnsPlayBesideDraw() const
{
	// The encode beside the next frame takes the place of the turns beside the draw
	if (EncodeOverlapOn())
	{
		return false;
	}
	// With the switch "auto", only the turns of the map for 32 gods play beside the draw
	const bool landPlaysBeside = _turnBesideDraw == turn_beside_draw::Mode::ByLand && Locator::landSystem::has_value() &&
	                             turn_beside_draw::LandPlaysBeside(Locator::landSystem::value().GetLandPath());
	return turn_beside_draw::PlaysBeside(_turnBesideDraw, landPlaysBeside);
}

bool Game::StartTurnsBesideDraw(bool besideEncode)
{
	if (_frameLoop == nullptr || !Locator::mainThreadQueue::has_value() || !TurnsPlayBesideDraw())
	{
		return false;
	}
	// The turns start early only when the end of this frame changes nothing that they read: no scenario waits to be laid
	// out, the player does not go into the temple after this frame, no picture waits for its screen and the game does not
	// close. Else they play in the next frame, as usual.
	const bool templeEntry = Locator::temple::has_value() && Locator::temple::value().GoesInAfterFrame();
	const bool pictureWaits =
	    ecs::challenge_pictures::AnyWaiting(Locator::entitiesRegistry::value()) ||
	    (Locator::creatureWebPageSystem::has_value() && Locator::creatureWebPageSystem::value().AnyPictureWaiting()) ||
	    (Locator::saveGameSystem::has_value() && Locator::saveGameSystem::value().AnyPictureWaiting());
	// A quick load, a load from the save room or the load as the player leaves the Playground waits for the end of this
	// frame. The next turns play in the world that
	// it loads.
	const bool loadAsked = Locator::saveGameSystem::has_value() && Locator::saveGameSystem::value().LoadAsked();
	// The draw blocks the loads of its own thread only while it encodes. A turn beside the encode that needs a load waits
	// until that block ends (see ResourceManager::BlockLoads). A block that did not end before the turns start is not of
	// this encode. Thus the turns then play in the next frame.
	const bool loadsBlocked = Locator::resources::has_value() && Locator::resources::value().LoadsBlocked();
	auto& loop = *_frameLoop;
	// A turn that waits between two players to continue (deviation row 288) continues beside the draw when it stopped
	// beside the draw. A turn that stopped in the turns step of a frame continues in the turns step of the next frame.
	const bool turnWaits = Locator::landSystem::has_value() && Locator::landSystem::value().IsTurnSplit();
	// While the game stops for a minimised window, no turn plays
	const bool gameStops = game_frame::StopsGame(FrameGraphicsWindow());
	// A picture that a tool takes after a step with a fixed frame time shows the last stepped frame again. A turn beside
	// the draw of that frame moves the bodies of the creatures but not their eyes, so the turn plays in the next frame. The
	// held frames start no turn also, because the next stepped frame would then get no time.
	const bool toolSteps = Locator::inspector::has_value() && Locator::inspector::value().InFixedStep();
	if (toolSteps || _scenarioRequest.has_value() || templeEntry || pictureWaits || loadAsked || loadsBlocked || _closeAsked ||
	    gameStops || !turn_beside_draw::PlaysBesideWhileTurnWaits(turnWaits, loop.turnStoppedBeside))
	{
		return false;
	}
	if (!loop.turnThread)
	{
		loop.turnThread = std::make_unique<SideThread>();
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The turns play on their own thread, beside the draw of the frame before "
		                                        "(deviation row 153)");
	}
	// The turns read the camera of the game, not the camera that the inspector shows
	ShowInspectorCamera(false);
	// The clock of the next frame moves on now, so that the turns that are due in the next frame play now. The statistics
	// of this frame keep the clock of this frame.
	loop.statisticsTicks = machine_clock::Ticks();
	auto& time = Locator::time::value();
	if (turn_beside_draw::ClockMovesBeside(turnWaits, time.GetFixedFrameTime().has_value()))
	{
		time.Update();
	}
	loop.turnsPlayedBeside = true;
	loop.turnBefore = simulation::WholeTurns();
	loop.turnsStart = std::chrono::steady_clock::now();
	auto& queue = Locator::mainThreadQueue::value();
	loop.turnsElsewhere.emplace(queue);
	loop.turnThread->Start(
	    [this, &loop, besideEncode] {
		    const auto cpuStart = debug::ThreadCpuMilliseconds();
		    // The checksum of the last turn reads the world. Thus it ends before the next turn changes the world.
		    if (besideEncode)
		    {
			    Locator::syncChecksumSystem::value().FinishHash();
		    }
		    Locator::landSystem::value().PlayTurnSteps(*this);
		    loop.turnsEnd = std::chrono::steady_clock::now();
		    loop.turnsCpuMs = debug::CpuMillisecondsBetween(cpuStart, debug::ThreadCpuMilliseconds());
	    },
	    [&queue] { queue.Wake(); });
	return true;
}

bool Game::EncodeOverlapOn() const
{
#if defined(__EMSCRIPTEN__)
	// The web game has no encode thread
	return false;
#else
	return _encodeOverlap && Locator::config::has_value() && Locator::config::value().maximumDetail &&
	       Locator::rendererInterface::has_value();
#endif
}

bool Game::EncodesFrameBeside(bool pictureWanted) const
{
	if (_frameLoop == nullptr || !EncodeOverlapOn() || pictureWanted || _drawReadWatch.GetCheck() != ecs::DrawReadCheck::Off)
	{
		return false;
	}
	// A frame that changes the device or the window draws in its own frame
	if (_deviceRestoreFrame == _frameCount || _deviceLossFrame == _frameCount ||
	    (_resizeWindow.has_value() && _resizeWindow->first == _frameCount))
	{
		return false;
	}
	// A video over the screen or the falling spell's film draws no scene
	if (const auto& videos = Locator::videoSystem::value(); videos.CoversScreen() || videos.HidesWorld())
	{
		return false;
	}
	// The end of the frame then reads the picture of the frame, loads a world or goes into the temple
	const bool templeEntry = Locator::temple::has_value() && Locator::temple::value().GoesInAfterFrame();
	const bool pictureWaits =
	    ecs::challenge_pictures::AnyWaiting(Locator::entitiesRegistry::value()) ||
	    (Locator::creatureWebPageSystem::has_value() && Locator::creatureWebPageSystem::value().AnyPictureWaiting()) ||
	    (Locator::saveGameSystem::has_value() && Locator::saveGameSystem::value().AnyPictureWaiting());
	const bool loadAsked = Locator::saveGameSystem::has_value() && Locator::saveGameSystem::value().LoadAsked();
	return !_scenarioRequest.has_value() && !templeEntry && !pictureWaits && !loadAsked && !_closeAsked &&
	       !game_frame::StopsGame(FrameGraphicsWindow());
}

void Game::FinishFrameBeside()
{
	if (_frameLoop == nullptr || !_frameLoop->frameBeside.has_value())
	{
		return;
	}
	const auto beside = *std::exchange(_frameLoop->frameBeside, std::nullopt);
	auto& renderer = Locator::rendererInterface::value();
	auto& profiler = Locator::profiler::value();
	renderer.WaitForDrawBeside();
	// The scopes of the encode go into this frame's entry of the profiler
	profiler.MergeThreads();
	_frameLoop->besideDrawCounts = renderer.TakeDrawCounts();
	static_cast<void>(renderer.ReleasePicturesForFrame());
	// The debug windows show as the steps of this frame left them
	if (beside.drawsDebugGui)
	{
		WatchDrawReads(true, true);
		Locator::debugGui::value().Draw();
		WatchDrawReads(false);
	}
	auto section = profiler.BeginScoped(Profiler::Stage::RendererFrame);
	renderer.Frame();
}

bool Game::TurnCanPlay() const
{
	if (_frameLoop == nullptr || !_frameLoop->frameBeside.has_value())
	{
		return false;
	}
	// A turn that waits to continue, the turns of the temple, a network game, or a turn that the clock gives now
	const auto& time = Locator::time::value();
	const bool templeTurns = Locator::temple::has_value() && Locator::temple::value().Active();
	return Locator::landSystem::value().IsTurnSplit() || templeTurns || time.IsNetworkGame() || time.MayPlayTurn();
}

void Game::FinishTurnsBesideDraw()
{
	auto& loop = *_frameLoop;
	auto& queue = Locator::mainThreadQueue::value();
	// Meanwhile the main thread does the calls that the turns wait for, such as the load of the next land
	queue.ServeUntil([&loop] { return loop.turnThread->Done(); });
	loop.turnsElsewhere.reset();
	try
	{
		loop.turnThread->Wait();
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("game"), "The turns beside the draw stopped: {}", e.what());
		std::abort();
	}
	Locator::landSystem::value().FinishTurns(loop.turnBefore, loop.turnsStart, loop.turnsEnd, loop.turnsCpuMs);
	loop.turnStoppedBeside = Locator::landSystem::value().IsTurnSplit();
	// The scopes of the turns go into this frame's entry of the profiler
	Locator::profiler::value().MergeThreads();
}

game_frame::GraphicsWindow Game::FrameGraphicsWindow() const
{
#if defined(__EMSCRIPTEN__)
	// The web game continues in a hidden tab (deviation row 305)
	constexpr bool k_WebGame = true;
#else
	constexpr bool k_WebGame = false;
#endif
	game_frame::GraphicsWindow window {
	    .minimised = Locator::windowing::has_value() && Locator::windowing::value().IsMinimised(),
	    .fixedFrameTime = Locator::time::has_value() && Locator::time::value().GetFixedFrameTime().has_value(),
	    // A network game continues while its window is minimised, because the other players continue (deviation row 315)
	    .stopsWhenMinimised = !k_WebGame && !(Locator::time::has_value() && Locator::time::value().IsNetworkGame()),
	};
	if (window.minimised)
	{
		// The pictures that the debug inspector, a challenge, the creature's page or a saved game wait for
		window.pictureWanted =
		    (_requestScreenshot.has_value() && _requestScreenshot->first == _frameCount) ||
		    ecs::challenge_pictures::AnyWaiting(Locator::entitiesRegistry::value()) ||
		    (Locator::creatureWebPageSystem::has_value() && Locator::creatureWebPageSystem::value().AnyPictureWaiting()) ||
		    (Locator::saveGameSystem::has_value() && Locator::saveGameSystem::value().AnyPictureWaiting());
	}
	return window;
}

bool Game::DoesFrameGraphics() const
{
	const auto window = FrameGraphicsWindow();
	return game_frame::DoesGraphics(window.minimised, window.pictureWanted, window.fixedFrameTime);
}

void Game::UpdateFloatingNumbers(float seconds)
{
	if (Locator::floatingNumberSystem::has_value())
	{
		Locator::floatingNumberSystem::value().Step(seconds);
	}
}

void Game::UpdateLearningMarks(float milliseconds)
{
	auto& registry = Locator::entitiesRegistry::value();
	ecs::learning_marker::StepAll(registry, milliseconds);
	if (!Locator::particleSystem::has_value())
	{
		return;
	}
	// The bulbs and glows are drawn with the world's effects, in the order that the game draws the marks
	std::vector<particles::draw::LearningMark> marks;
	for (const auto entity : ecs::learning_marker::InDrawOrder(registry))
	{
		const auto look = ecs::learning_marker::LookOf(registry.Get<const ecs::components::LearningMarker>(entity));
		marks.push_back({.glow = look.glow,
		                 .glowHalfSize = look.glowHalfSize,
		                 .glowColour = look.glowColour,
		                 .bulb = look.bulb,
		                 .bulbScale = look.bulbScale,
		                 .bulbColour = look.bulbColour,
		                 .bulbMesh = resources::HashIdentifier(MeshId::ObjectLightBulb)});
	}
	Locator::particleSystem::value().SetLearningMarks(std::move(marks));
}

void Game::PlaceLearningTexts()
{
	if (!Locator::gameInterface::has_value())
	{
		return;
	}
	std::vector<gui::GameInterface::LearningText> texts;
	if (!Locator::windowing::has_value() || !Locator::camera::has_value())
	{
		Locator::gameInterface::value().SetLearningTexts(std::move(texts));
		return;
	}
	const auto& camera = Locator::camera::value();
	const auto viewProjection = camera.GetViewProjectionMatrix();
	const float nearClip = camera.GetNearClip();
	const auto halfScreen = glm::vec2(Locator::windowing::value().GetSize()) * 0.5f;
	// Each text keeps the place of its mark in the order that the game draws the marks, which the bulbs have too
	const auto& registry = Locator::entitiesRegistry::value();
	const auto order = ecs::learning_marker::InDrawOrder(registry);
	for (uint32_t mark = 0; mark < order.size(); ++mark)
	{
		const auto& marker = registry.Get<const ecs::components::LearningMarker>(order[mark]);
		if (marker.text.empty())
		{
			continue;
		}
		const auto look = ecs::learning_marker::LookOf(marker);
		const auto clip = viewProjection * glm::vec4(look.textPoint, 1.0f);
		if (const auto place = ecs::learning_marker::PlaceText(clip, nearClip, halfScreen); place.has_value())
		{
			texts.push_back({.screen = place->screen,
			                 .text = gui::ToUtf16(marker.text),
			                 .alpha = look.textAlpha,
			                 .depth = place->depth,
			                 .mark = mark,
			                 .colour = marker.textColour});
		}
	}
	Locator::gameInterface::value().SetLearningTexts(std::move(texts));
}

void Game::PlaceScreenLabels()
{
	if (!Locator::gameInterface::has_value())
	{
		return;
	}
	// Those on the screen, the furthest first so the nearer are drawn over them
	struct Placed
	{
		float distance;
		gui::GameInterface::FloatingNumber number;
	};
	std::vector<Placed> placed;
	const auto& camera = Locator::camera::value();
	const auto eye = camera.GetOrigin();
	const auto viewProjection = camera.GetViewProjectionMatrix();
	const auto floating = Locator::floatingNumberSystem::has_value() ? Locator::floatingNumberSystem::value().Numbers()
	                                                                 : std::span<const ecs::components::FloatingNumber> {};
	std::ranges::for_each(floating, [this, &placed, eye, &viewProjection](const ecs::components::FloatingNumber& number) {
		const auto alpha = ecs::floating_number::Alpha(number.life);
		const auto screen = OnScreen(number.position);
		if (!alpha.has_value() || !screen.has_value())
		{
			return;
		}
		placed.push_back({.distance = glm::distance(eye, number.position),
		                  .number = {.screen = *screen,
		                             .text = gui::ToUtf16(number.text),
		                             .colour = number.colour,
		                             .alpha = *alpha,
		                             .point = number.position,
		                             .depth = (viewProjection * glm::vec4(number.position, 1.0f)).w}});
	});
	std::ranges::sort(placed, std::ranges::greater {}, &Placed::distance);
	std::vector<gui::GameInterface::FloatingNumber> numbers;
	numbers.reserve(placed.size());
	for (auto& each : placed)
	{
		numbers.push_back(std::move(each.number));
	}
	Locator::gameInterface::value().SetFloatingNumbers(std::move(numbers));

	if (!Locator::windowing::has_value())
	{
		return;
	}
	// Inside the temple the land's villagers aren't drawn, nor their labels
	if (Locator::temple::has_value() && Locator::temple::value().Active())
	{
		Locator::gameInterface::value().SetVillagerLabels({});
		return;
	}
	Locator::gameInterface::value().SetVillagerLabels(ecs::villager_label_source::Gather({
	    .screen = Locator::windowing::value().GetSize(),
	    .nameFade = _villagerNameFadeDrawn,
	    .texts = &Locator::gameInterface::value().GetTexts(),
	}));
}

void Game::UpdateVillagerLabels(float milliseconds)
{
	// The names display changes size only on a frame that draws the land
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool landHidden = Locator::videoSystem::has_value() &&
	                        (Locator::videoSystem::value().CoversScreen() || Locator::videoSystem::value().HidesWorld());
	const auto frame = gui::villager_labels::StepNameFadeFrame(_villagerNameFade,
	                                                           Locator::entitiesRegistry::value().Context().villagerNamesShown,
	                                                           milliseconds, !inTemple && !landHidden);
	_villagerNameFadeDrawn = frame.drawn;
	_villagerNameFade = frame.next;
}

void Game::ShowBeliefGained()
{
	const auto shown = Locator::reactionSystem::has_value() ? Locator::reactionSystem::value().TakeGainShown(LocalInputPlayer())
	                                                        : std::nullopt;
	if (!shown.has_value())
	{
		return;
	}
	// The hand shows the belief gained at once, over anything else
	if (Locator::gameInterface::has_value())
	{
		Locator::gameInterface::value().GetToolTips().Force(gui::world_tooltip::k_GotBelief, *shown);
	}
	// The number also floats up from the thing under the hand, or else from the point on the land under the hand
	if (!Locator::pickingSystem::has_value() || !Locator::floatingNumberSystem::has_value())
	{
		return;
	}
	const auto pick = Locator::pickingSystem::value().GetPick();
	std::optional<glm::vec3> place = pick.point;
	const auto& registry = Locator::entitiesRegistry::value();
	if (pick.object.has_value() && registry.Valid(*pick.object))
	{
		if (const auto* transform = registry.TryGet<const ecs::components::Transform>(*pick.object))
		{
			place = transform->position;
		}
	}
	if (place.has_value())
	{
		namespace belief = magic::town_belief;
		Locator::floatingNumberSystem::value().AddWide(*place, *shown, belief::k_GainShownColour, belief::k_GainShownWidth);
	}
}

void Game::ProcessTurnCheering()
{
	// While the turning lesson asks for it, the advisors cheer the player's turning of the camera on
	if (!Locator::turnCheerSystem::has_value() || !Locator::gameRandom::has_value() || !Locator::chlapi::has_value())
	{
		return;
	}
	auto& random = Locator::gameRandom::value();
	const help::turn_cheer::Random draws {
	    .upTo = [&random](float x) { return random.LocalFloatRand(x); },
	    .below = [&random](int32_t n) { return random.LocalRand(n); },
	};
	if (const auto line = Locator::turnCheerSystem::value().ProcessTurn(GetTurn(), draws))
	{
		Locator::chlapi::value().PlayBankSoundEffect(static_cast<int32_t>(audio::ScriptSoundBank::HelpSprites), *line, {});
	}
}

void Game::PlayViewStep(game_turn::Step step, glm::vec3 cameraPosition)
{
	using game_turn::Step;
	switch (step)
	{
	case Step::HandInterface:
		GestureTurn();
		break;
	case Step::TurnCheering:
		ProcessTurnCheering();
		break;
	case Step::HandToolTips:
		ProcessHandToolTipTurn();
		break;
	case Step::PlayerSparkles:
		ecs::other_player_sparkles::AddAtCameras();
		break;
	case Step::BeliefGained:
		ShowBeliefGained();
		break;
	case Step::Ambience:
		if (Locator::gameAudioSystem::has_value())
		{
			Locator::gameAudioSystem::value().ProcessAmbienceTurn(cameraPosition, PlayerInTemple());
		}
		break;
	case Step::Music:
		// The first turns of a land do not choose the music
		if (Locator::gameAudioSystem::has_value() && audio::AudioTurnRuns(GetTurn()))
		{
			Locator::gameAudioSystem::value().ProcessMusicTurn(cameraPosition, PlayerInTemple());
		}
		break;
	default:
		// The world does the other steps (see simulation::PlayTurnStep)
		break;
	}
}

void Game::UpdatePauseText()
{
	if (!Locator::pauseTextSystem::has_value() || !Locator::gameInterface::has_value())
	{
		return;
	}
	const auto& clock = Locator::time::value();
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool scriptHasSpeed =
	    Locator::scriptControlSystem::has_value() && Locator::scriptControlSystem::value().HidesSpeedWords();
	Locator::pauseTextSystem::value().Update(
	    {
	        .paused = clock.IsPaused(),
	        .speed = ecs::game_speed::Get(),
	        .started = true,
	        .insideTemple = inTemple,
	        .scriptHasSpeed = scriptHasSpeed,
	        .editing = false,
	        .videoPlaying = Locator::videoSystem::value().IsPlaying(),
	        .boxWithBackground = Locator::gameInterface::value().IsBoxWithBackgroundActive(),
	    },
	    static_cast<uint32_t>(clock.GetFrameRealTime().count()));
}

void Game::PlayTempleAudioTurn()
{
	if (Locator::gameAudioSystem::has_value())
	{
		Locator::gameAudioSystem::value().ProcessTempleAudioTurn();
	}
}

void Game::UpdateTemple(std::chrono::microseconds deltaTime)
{
	// The temple's camera may have taken the player out of the temple
	if (Locator::temple::has_value())
	{
		Locator::temple::value().Update(deltaTime);
		// When the player leaves the save game room after the game is over, the game stops. The program closes. It
		// does not go back to a front end. Because the game is over, it does not write an autosave and does not draw
		// black frames before it closes.
		if (Locator::temple::value().TakeGameEnded())
		{
			RequestQuit();
		}
	}
}

void Game::UpdateInterfaceFrame(std::chrono::microseconds deltaTime)
{
	// A release of a creature that waited for the hold of the world lets go now, before the turns
	if (Locator::creatureHandSystem::has_value())
	{
		Locator::creatureHandSystem::value().InterfaceFrame();
	}
	// The interface reads the places of the pointer that came in, and the help counts each movement of the mouse
	if (Locator::gameActionSystem::has_value())
	{
		const auto moves = Locator::gameActionSystem::value().TakeMouseMoves();
		for (uint32_t i = 0; i < moves && Locator::helpProfileSystem::has_value(); ++i)
		{
			Locator::helpProfileSystem::value().Report(help::profile::k_MouseMoved);
		}
	}
	if (Locator::gameInterface::has_value())
	{
		// The fighters' health and stamina while a fight is on, wanted afresh every frame whether or not the hand is out
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		const bool scriptHasCamera =
		    Locator::scriptControlSystem::has_value() && Locator::scriptControlSystem::value().GetCameraOwner() != 0;
		Locator::gameInterface::value().SetFightPanel(creature_fight_hud::PanelAllowed(inTemple, scriptHasCamera)
		                                                  ? Locator::creatureFightSystem::value().GetPanel()
		                                                  : std::nullopt);
		// The player's own ping, with --show-ping in a network game (deviation 143)
		std::optional<uint64_t> roundTrip = _demoRoundTrip;
		if (!roundTrip.has_value() && Locator::config::value().showPing && Locator::networkGame::has_value() &&
		    Locator::networkGame::value().InGame())
		{
			const auto* session = Locator::networkGame::value().Session();
			roundTrip = session != nullptr ? session->RoundTrip() : std::nullopt;
		}
		Locator::gameInterface::value().SetPingLine(gui::ping_display::Text(roundTrip));
		// The boxes, the tooltips and the creature of the main menu move by the whole milliseconds of the frame's real
		// time, also while the game is paused
		const auto realTime = Locator::time::has_value() ? Locator::time::value().GetFrameRealTime()
		                                                 : std::chrono::duration_cast<std::chrono::milliseconds>(deltaTime);
		Locator::gameInterface::value().Update(frame_pace::Seconds(realTime));
		HandleInterfaceAction();
		FollowPlaygroundTrip();
		FollowNewGameQuestion();
		UpdateTattooMenu(static_cast<float>(realTime.count()));
#if defined(__EMSCRIPTEN__)
		if (web::TakeJoinOnlineRequest())
		{
			RequestJoinOnline();
		}
#endif
		AnswerJoinOnline();
		UpdateMultiplayerFrontEnd();
		if (const auto end = std::exchange(_gameEndAsked, std::nullopt); end.has_value())
		{
			EndGame(*end);
		}
		FollowLandInfoBox();
		StartNextGameWhenSaved();
		FollowSkirmishBox();
	}
}

void Game::ReportTurnApiCheck() const
{
	if (!Locator::mainThreadQueue::has_value() || _turnApiCheck == TurnApiCheck::Off)
	{
		return;
	}
	const auto calls = Locator::mainThreadQueue::value().GetDirectCalls();
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The check of the turn's calls found {} places that use a service directly",
	                   calls.size());
	for (const auto& call : calls)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Turn check: step {} {} {} {} calls ({})",
		                   call.turnStep.has_value() ? std::to_string(*call.turnStep) : std::string("?"), Name(call.api),
		                   call.what, call.count, call.where);
	}
}

void Game::WatchDrawReads(bool drawing, bool debugWindows)
{
	if (_drawReadWatch.GetCheck() == ecs::DrawReadCheck::Off)
	{
		return;
	}
	auto* watch = drawing ? &_drawReadWatch : nullptr;
	if (Locator::entitiesRegistry::has_value())
	{
		Locator::entitiesRegistry::value().WatchReads(watch, debugWindows ? "land registry (debug windows)" : "land registry");
	}
	if (Locator::drawnRegistry::has_value())
	{
		Locator::drawnRegistry::value().WatchReads(watch, debugWindows ? "drawn registry (debug windows)" : "drawn registry");
	}
	if (drawing)
	{
		_drawReadWatch.Start();
	}
	else
	{
		_drawReadWatch.Stop();
	}
}

void Game::ReportDrawReadCheck() const
{
	if (_drawReadWatch.GetCheck() == ecs::DrawReadCheck::Off)
	{
		return;
	}
	const auto reads = _drawReadWatch.GetReads();
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The check of the draw's reads found {} kinds of reads of the registries",
	                   reads.size());
	for (const auto& read : reads)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Draw check: {} {} {} reads", read.registry, read.what, read.count);
		// The calls of the first read of this kind, without the calls of the watch and of the registry
		for (const auto& call : ecs::DrawReadWatch::DescribeStack(read.stack))
		{
			if (call.find("DrawReadWatch") == std::string::npos && call.find("Registry::Note") == std::string::npos &&
			    call.find("CaptureStack") == std::string::npos)
			{
				SPDLOG_LOGGER_INFO(spdlog::get("game"), "Draw check:   at {}", call);
			}
		}
	}
}

void Game::UpdateCreaturePoses()
{
	simulation::PlayCreaturePoses();
}

void Game::UpdateScreenMarks()
{
	// The numbers and the marks rise and fade only on a frame that draws the land, by the game time of the frame. They
	// stand still while the game pauses.
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool landHidden = Locator::videoSystem::has_value() &&
	                        (Locator::videoSystem::value().CoversScreen() || Locator::videoSystem::value().HidesWorld());
	if (inTemple || landHidden)
	{
		return;
	}
	const auto milliseconds = static_cast<float>(Locator::time::value().GetFrameGameTime().count());
	// The marks over creatures that learn rise, blink and fade
	UpdateLearningMarks(milliseconds);
	// The numbers floating up from things rise and fade
	UpdateFloatingNumbers(milliseconds * 0.001f);
}

void Game::UpdateFrameEffects()
{
	// The game is the view of the effects of the frame
	simulation::PlayFrameEffects(*this);
}

void Game::UpdateAdvisors()
{
	if (!Locator::windowing::has_value())
	{
		return;
	}
	auto& camera = Locator::camera::value();
	auto& clock = Locator::time::value();
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const auto realMs = static_cast<int32_t>(clock.GetFrameRealTime().count());
	const auto gameMs = static_cast<int32_t>(clock.GetFrameGameTime().count());
	const auto screenSize = glm::max(Locator::windowing::value().GetSize(), glm::ivec2(1));
	Locator::advisorSystem::value().Update({
	    .camera = &camera,
	    .screen = static_cast<glm::u16vec2>(screenSize),
	    .mouse = Locator::handPressSystem::value().GetMousePosition(),
	    .frameMs = static_cast<uint32_t>(std::max(realMs, 1)),
	    .stepMs = std::clamp(inTemple ? realMs : gameMs, 0, 500),
	    .tickMs = machine_clock::Ticks(),
	    .wideScreen = Locator::cinematicDirectorSystem::value().IsWideScreenOn(),
	});
}

void Game::UpdateSingAlong(bool inTemple)
{
	if (!Locator::gameInterface::has_value())
	{
		return;
	}
	const auto& clock = Locator::time::value();
	std::optional<int32_t> word;
	if (Locator::scriptMusicSystem::has_value())
	{
		const auto& script = Locator::scriptMusicSystem::value().GetMusic();
		// Some languages show no glow under the words of a sung verse
		const bool shown = game_language::ShowsSingAlong(Locator::config::value().language);
		if (shown && help::sing_along::IsSungVerse(static_cast<int32_t>(script.GetType())))
		{
			word = script.GetLyrics().word;
		}
	}
	Locator::gameInterface::value().SetSingAlong(
	    word, help::sing_along::StepMilliseconds(inTemple, static_cast<int32_t>(clock.GetFrameRealTime().count()),
	                                             static_cast<int32_t>(clock.GetFrameGameTime().count())));
}

bool Game::DialogueWordsDrawn() const
{
	return Locator::gameInterface::has_value() && Locator::gameInterface::value().WereDialogueWordsDrawn();
}

void Game::CloseMenuForCinema()
{
	if (Locator::gameInterface::has_value() && Locator::gameInterface::value().GetMenu().IsOpen())
	{
		Locator::gameInterface::value().GetMenu().Close();
	}
	// The cinema bars close every box of the game, also the land information box
	if (Locator::gameInterface::has_value() && Locator::gameInterface::value().GetLandInfoBox().IsActive())
	{
		Locator::gameInterface::value().GetLandInfoBox().Close();
	}
	if (Locator::gameInterface::has_value())
	{
		Locator::gameInterface::value().GetHelpPageBox().Close();
	}
}

void Game::RefreshHeldView()
{
	auto& config = Locator::config::value();
	_entitiesReadyFor = Locator::camera::value().GetViewProjectionMatrix();
	_entitiesReadyAtWrites = InspectorViewWrites();
	// The villagers in view get the poses of the held frame again, for this camera
	Locator::livingActionSystem::value().PoseVillagersInView(*_entitiesReadyFor);
	// The land's draw list goes by this camera, at the same turn
	if (Locator::objectDrawListSystem::has_value())
	{
		Locator::objectDrawListSystem::value().Update(Locator::time::value().GetTurn(), simulation::LandDrawn());
		ecs::villager_disciple::KeepDrawnGlows();
	}
	// The draw lists of the renderer follow. Nothing moved since the last stepped frame, thus the renderer keeps its lists
	// if the frame does not ask for new ones. Each thing in a hand keeps its light, as in a draw before the first frame.
	Locator::rendereringSystem::value().SetDirty();
	Locator::rendereringSystem::value().PrepareDraw(config.drawBoundingBoxes, config.drawFootpaths, config.drawStreams,
	                                                ecs::systems::DrawUse::WarmUp);
}

void Game::UpdateEntitiesFrame(std::chrono::microseconds deltaTime)
{
	auto& profiler = Locator::profiler::value();
	auto& config = Locator::config::value();
	auto& clock = Locator::time::value();
	const auto gameTime = std::chrono::duration<float, std::milli>(clock.GetFrameGameTime());
	{
		// Update Entities
		{
			auto updateEntities = profiler.BeginScoped(Profiler::Stage::UpdateEntities);
			// The scrolls and signs spin, scale and glow towards the camera, and their glints play. The gates and the other
			// scenery that the scripts open and close play on, and the stones of the plinths sit or sink. The town totems
			// that the list draws move to their shares by the real clock, also while the game is paused. All use the draw
			// list of this frame.
			const auto updateDrawnScenery = [&clock, &gameTime]() {
				if (Locator::scriptHighlightSystem::has_value())
				{
					Locator::scriptHighlightSystem::value().UpdateFrame(
					    std::chrono::duration<float, std::milli>(gameTime).count(), clock.GetTurnFraction(),
					    Locator::camera::value().GetOrigin(), clock.GetFramePaceTime(), simulation::LandDrawn());
				}
				Locator::animatedStaticSystem::value().Update(clock.GetFrameGameTime());
				if (Locator::villageTotemSystem::has_value())
				{
					Locator::villageTotemSystem::value().Update(static_cast<uint32_t>(clock.GetElapsedTime().count()));
				}
				// The puzzle totems that the list draws take the steps of their slides
				if (Locator::puzzleTotemSystem::has_value())
				{
					Locator::puzzleTotemSystem::value().UpdateFrame(clock.GetFramePaceTime());
				}
			};
			// The mists, the sky's clouds and the storms' clouds animate only in a frame that draws them on the screen
			const auto animateMists = [&clock](const std::optional<object_draw_list::View>& view) {
				const bool landDrawn = simulation::LandDrawn();
				if (Locator::mistSystem::has_value())
				{
					Locator::mistSystem::value().UpdateDrawnFrame(view, clock.GetFramePaceTime(), clock.GetFrameGameTime(),
					                                              landDrawn);
				}
				if (Locator::cloudSystem::has_value())
				{
					Locator::cloudSystem::value().AnimateStormClouds(view, clock.GetFramePaceTime(), clock.GetFrameGameTime(),
					                                                 landDrawn);
				}
				// The puffs of mist of the particle effects animate the same way. In the temple, the camera of the temple
				// tests the screen.
				if (Locator::particleRuleSystem::has_value())
				{
					const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
					const bool templeDrawn =
					    inTemple && !(Locator::videoSystem::has_value() && (Locator::videoSystem::value().CoversScreen() ||
					                                                        Locator::videoSystem::value().HidesWorld()));
					const auto puffView = templeDrawn && view.has_value() ? ecs::CameraView() : view;
					const auto onScreen = [&puffView](const glm::vec3& position, float size) {
						return ecs::MistOnScreen(puffView, position, size);
					};
					Locator::particleRuleSystem::value().AnimateMists(onScreen, clock.GetTurnFraction(),
					                                                  clock.GetFramePaceTime(), clock.GetFrameGameTime(),
					                                                  landDrawn, templeDrawn);
				}
			};
			if (config.drawEntities)
			{
				// The draws that the game sorts by depth give their steps to this pass. It does them after the other draws of
				// the frame.
				ecs::local_draw_walk::SortedPass sortedPass;
				// The villagers in view are posed for the camera the frame is drawn from
				ShowInspectorCamera(true);
				_entitiesReadyFor = Locator::camera::value().GetViewProjectionMatrix();
				_entitiesReadyAtWrites = InspectorViewWrites();
				Locator::livingActionSystem::value().PoseVillagersInView(*_entitiesReadyFor);
				// The eyes of the villagers in high detail blink and turn by the game time of the frame, once each frame
				Locator::highDetailSystem::value().PlaceEyes(static_cast<uint32_t>(clock.GetFrameGameTime().count()),
				                                             Locator::camera::value().GetViewProjectionMatrix());
				// The villagers that swim in high detail leave rings on the water, on a frame that draws the land
				if (!Locator::temple::has_value() || !Locator::temple::value().Active())
				{
					Locator::highDetailSystem::value().LeaveSwimmingRings(
					    static_cast<uint32_t>(clock.GetFrameGameTime().count()));
				}
				// The trees out of the land and the crops that move in the physics show their roots, as each now is
				ecs::tree_roots::Show(Locator::entitiesRegistry::value(), Locator::infoConstants::value());
				// The land's draw list, from the camera the frame is drawn from, is made again when it is due: what stands
				// on the blocks beyond it isn't drawn. A frame that does not draw the land keeps the list.
				if (Locator::objectDrawListSystem::has_value())
				{
					Locator::objectDrawListSystem::value().Update(clock.GetTurn(), simulation::LandDrawn());
					// The disciples glow only where the list draws their bodies, at most 1024 in the frame
					ecs::villager_disciple::KeepDrawnGlows();
					animateMists(Locator::objectDrawListSystem::value().GetView());
					// The things that the list draws show a little more or less of the snow where they stand
					if (Locator::snowSystem::has_value())
					{
						Locator::snowSystem::value().StepObjects(Locator::entitiesRegistry::value(),
						                                         Locator::objectDrawListSystem::value(),
						                                         clock.GetFramePaceTime(), clock.GetFrameGameTime());
					}
					// The own draw of each thing takes its local random numbers in the order of the draw. The systems give
					// their steps to one walk, and the walk does them thing by thing.
					ecs::local_draw_walk::Walk drawnWalk;
					const bool landDrawn = simulation::LandDrawn();
					auto& drawList = Locator::objectDrawListSystem::value();
					// The flames, steam and smoke of what burns move on as the frame draws it
					{
						auto fire = profiler.BeginScoped(Profiler::Stage::FireUpdate);
						Locator::fireSystem::value().Update(clock.GetFramePaceTime(), clock.GetFrameGameTime(), drawnWalk);
					}
					// The trees that the land draws crash about where they bend, and rustle now and then
					Locator::vegetation::value().Rustle(gameTime, drawnWalk);
					// The towns' buildings that the list draws can make their sounds
					if (Locator::abodeSoundSystem::has_value())
					{
						Locator::abodeSoundSystem::value().Update(
						    std::chrono::duration<float, std::milli>(clock.GetFrameGameTime()), drawnWalk);
					}
					// The pools of the teleport stones and the swirls of the dispensers show only while the list draws their
					// things, and move on only in a frame that draws the land
					if (Locator::teleportSystem::has_value())
					{
						Locator::teleportSystem::value().UpdateFrame(drawList, clock.GetFramePaceTime(),
						                                             clock.GetFrameGameTime(), landDrawn, drawnWalk);
					}
					if (Locator::magicSystem::has_value())
					{
						Locator::magicSystem::value().UpdateDispenserFrame(drawList, clock.GetFramePaceTime(),
						                                                   clock.GetFrameGameTime(), landDrawn, drawnWalk);
					}
					// The chains of the creatures that draw a gesture move on only in the frames that draw the creatures
					if (Locator::creatureMindSystem::has_value())
					{
						Locator::creatureMindSystem::value().UpdateDrawnGestureChains(
						    drawList, clock.GetFramePaceTime(), clock.GetFrameGameTime(), landDrawn, drawnWalk);
					}
					// The village centres and the icons of the worship sites step the effects of the holders of their seeds as
					// the land draws them. The globes step the miracles in them, and the scrolls and signs step their effects.
					if (Locator::spellIconSystem::has_value())
					{
						Locator::spellIconSystem::value().AddHolderSteps(drawnWalk);
					}
					if (Locator::miracleFxSystem::has_value())
					{
						Locator::miracleFxSystem::value().AddGlobeSteps(drawnWalk);
					}
					if (Locator::scriptHighlightSystem::has_value())
					{
						Locator::scriptHighlightSystem::value().AddDrawSteps(
						    drawnWalk, sortedPass, std::chrono::duration<float, std::milli>(gameTime).count(),
						    Locator::camera::value().GetOrigin(), clock.GetFramePaceTime(), landDrawn);
					}
					// The vortices show their effects over the land only while the list draws them. Their effects step in the
					// sorted pass.
					if (Locator::vortexSystem::has_value())
					{
						Locator::vortexSystem::value().AddDrawSteps(
						    drawList, drawnWalk, sortedPass, Locator::camera::value().GetOrigin(), clock.GetFramePaceTime(),
						    clock.GetFrameGameTime(), landDrawn);
					}
					{
						auto vegetation = profiler.BeginScoped(Profiler::Stage::VegetationUpdate);
						auto& registry = Locator::entitiesRegistry::value();
						drawnWalk.Run(drawList.GetList(), ecs::local_draw_walk::TrackThings(registry),
						              drawList.GetView().has_value(),
						              [&registry, &drawList](entt::entity thing) { return drawList.Decides(registry, thing); });
					}
					// The globes that the list draws run their glint on
					if (Locator::miracleFxSystem::has_value())
					{
						Locator::miracleFxSystem::value().UpdateDrawnGlobes(drawList, clock.GetFrameGameTime());
					}
				}
				// The draw of the land makes the waterfall of the third land, slides its water and makes its spray
				if (Locator::designedWaterfallSystem::has_value())
				{
					Locator::designedWaterfallSystem::value().UpdateFrame(
					    Locator::entitiesRegistry::value().Context().mapScriptGlobals.landNumber, clock.GetFramePaceTime(),
					    clock.GetFrameGameTime(), simulation::LandDrawn());
				}
				updateDrawnScenery();
				// The static of each fizzing creature slides only when the frame draws its body on the screen
				Locator::creatureFizzSystem::value().SlideDrawnStatic(frame_pace::Seconds(clock.GetFrameGameTime()));
				// The hand's draw goes to the sorted pass after the draws of the land, and the miracle in the hand steps
				// there. The hand shows its effects only while it shows and the frame draws the land.
				const bool landDrawn = simulation::LandDrawn();
				if (Locator::magicSystem::has_value())
				{
					const auto hand = Locator::handSystem::value()
					                      .GetOwnHands()[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Left)];
					if (const auto* handTransform =
					        Locator::entitiesRegistry::value().TryGet<const ecs::components::Transform>(hand))
					{
						Locator::magicSystem::value().AddHandEffectStep(sortedPass, handTransform->position,
						                                                Locator::camera::value().GetOrigin(),
						                                                IsHandDrawn() && landDrawn);
					}
				}
				// Then the effects draw: the showers of sparks over objects make their sparks and move on
				if (Locator::particleRuleSystem::has_value())
				{
					Locator::particleRuleSystem::value().AddShowerSteps(
					    sortedPass, Locator::camera::value().GetOrigin(),
					    particles::drawn_steps::FrameSeconds(
					        std::chrono::duration<float, std::milli>(clock.GetFrameGameTime())),
					    landDrawn);
				}
				// The pass that the game sorts by depth comes after the other draws: the farthest thing steps first
				sortedPass.Run();
				// The fast simulation mode makes every frame ready, also the ones it does not draw: the game's things go
				// by what the frames make ready, so a frame left out would change the run
				Locator::rendereringSystem::value().PrepareDraw(config.drawBoundingBoxes, config.drawFootpaths,
				                                                config.drawStreams, ecs::systems::DrawUse::Frame);
				ShowInspectorCamera(false);
				// The interface picks what is under the cursor as the frame is drawn, for the next frame to go by: through
				// an inspector's override while one is shown, as the frame is seen
				ShowInspectorOverride(true);
				PickUnderCursor(std::chrono::duration<float>(deltaTime).count());
				ShowInspectorOverride(false);
			}
			else
			{
				updateDrawnScenery();
				// With no things drawn, no draw list tests the screen
				animateMists(std::nullopt);
			}
		}
	}
}
