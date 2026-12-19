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

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <entt/locator/locator.hpp>

#include "EngineConfig.h"

namespace openblack
{
struct EngineConfig;
namespace edition
{
enum class Edition : uint8_t;
}
class Camera;
class EventManager;
class LandIslandInterface;
struct LandData;
class MainThreadQueue;
class WorkerPools;
class OceanInterface;
class Profiler;
class GameRandomInterface;
class RandomNumberManagerInterface;
class TempleInteriorInterface;
struct FightAutopilotRequest;

namespace player_profiles
{
struct Store;
}
namespace sim_run
{
struct Request;
}

namespace info
{
class InfoExtras;
} // namespace info
namespace v120
{
struct InfoConstants;
}
using InfoConstants = v120::InfoConstants;

namespace audio
{
class AudioManagerInterface;
class GameMusic;
class SoundRequestInterface;
} // namespace audio

namespace chlapi
{
class CHLApi;
}

namespace error_reports
{
class ErrorReportsInterface;
enum class Role : uint8_t;
struct DesyncReport;
} // namespace error_reports

namespace online
{
class HttpClientInterface;
class OnlineMapStoreInterface;
class WebSocketClientInterface;
} // namespace online

namespace gui
{
class GameInterface;
class ScreenFade;
} // namespace gui

namespace debug::gui
{
class DebugGuiInterface;
}

namespace filesystem
{
class FileSystemInterface;
}

namespace graphics
{
class GraphicsDeviceInterface;
class RendererInterface;
class RendererRequestsInterface;
} // namespace graphics

namespace input
{
class GameActionInterface;
class InputDeviceInterface;
} // namespace input

namespace lhvm
{
class LHVM;
}

namespace resources
{
class ResourcesInterface;
}

namespace windowing
{
enum class DisplayMode : std::uint8_t;
class WindowingInterface;
} // namespace windowing

namespace ecs
{
class Registry;
class DrawnRegistry;
class MapInterface;
} // namespace ecs

namespace ecs::systems
{
class CameraBookmarkSystemInterface;
class CameraZoneSystemInterface;
class DynamicsSystemInterface;
class PickingSystemInterface;
class HandSystemInterface;
class HandGrabSystemInterface;
class HandPressSystemInterface;
class GameKeysSystemInterface;
class CameraPathSystemInterface;
class LivingActionSystemInterface;
class MistSystemInterface;
class CloudSystemInterface;
class VillageLightSystemInterface;
class AbodeSoundSystemInterface;
class VillageTotemSystemInterface;
class SpellIconSystemInterface;
class ArtefactSystemInterface;
class HeartbeatSystemInterface;
class GameEndSystemInterface;
class FieldSystemInterface;
class FishFarmSystemInterface;
class WorkshopSystemInterface;
class AnimalSystemInterface;
class SnowSystemInterface;
class SnowfallSystemInterface;
class WaterRingSystemInterface;
class DesignedWaterfallSystemInterface;
class UnderwaterSystemInterface;
class NightSkySystemInterface;
class WindSystemInterface;
class WaterWakeSystemInterface;
class StreamWaterSystemInterface;
class CreatureAnimationSystemInterface;
class CreatureMindSystemInterface;
class CreatureLocomotionSystemInterface;
class CreatureHairSystemInterface;
class CreatureAudioSystemInterface;
class CreatureArtSystemInterface;
class CreatureObjectActionSystemInterface;
class CreatureHandSystemInterface;
class FootprintSystemInterface;
class FootpathSystemInterface;
class CreatureSkinSystemInterface;
class EditorSystemInterface;
class CreaturePhysiologySystemInterface;
class CreaturePenSystemInterface;
class LeashSystemInterface;
class CreatureFightSystemInterface;
class FightTranscriptSystemInterface;
class CreatureAnimationLogSystemInterface;
class CreatureMindLogSystemInterface;
class CreatureModeSystemInterface;
class CreatureCaveSystemInterface;
class TattooEditorSystemInterface;
class TattooMenuSystemInterface;
class FilmCreatureSystemInterface;
class CinematicDirectorSystemInterface;
class ScriptControlSystemInterface;
class DialogueControlSystemInterface;
class HelpSpeechSystemInterface;
class HighDetailSystemInterface;
class IntroSystemInterface;
class BoatLaunchSystemInterface;
class WalkPathSystemInterface;
class PuzzleGameSystemInterface;
class PuzzleTotemSystemInterface;
class WonderSystemInterface;
class DanceSystemInterface;
class FootballSystemInterface;
class SharkSystemInterface;
class VideoSystemInterface;
class LoadingScreenSystemInterface;
struct LoadingScreenHooks;
class LoadFinishSystemInterface;
struct LoadFinishHooks;
class HelpTextSystemInterface;
class TurnCheerSystemInterface;
class GameAudioSystemInterface;
class AdvisorVoiceSystemInterface;
class HelpProfileSystemInterface;
class ComputerSettingsSystemInterface;
class CreatureHelpSystemInterface;
class GuidanceSystemInterface;
class HelpMessageSystemInterface;
class TipBubbleSystemInterface;
class HandDemoSystemInterface;
class PlayerCommandSystemInterface;
class OwnReportSystemInterface;
class SyncChecksumSystemInterface;
class AdvisorSystemInterface;
class SoundTagSystemInterface;
class RainSystemInterface;
class ChimneySmokeSystemInterface;
class ThingsMadeSystemInterface;
class AbodeKnockSystemInterface;
class InfluenceSystemInterface;
class TownDesireSystemInterface;
class PathfindingSystemInterface;
class AlignmentSystemInterface;
class CameraHelpSystemInterface;
class TutorialSkipSystemInterface;
class PlaygroundTripSystemInterface;
class PlayerProfileSystemInterface;
class ProfileFolderSystemInterface;
class EditionSystemInterface;
class MusicMoodSystemInterface;
class DebugCheatSystemInterface;
class ScriptMusicSystemInterface;
class TempleExteriorSystemInterface;
class TempleDestructionSystemInterface;
class ComputerPlayerSystemInterface;
class PlayerSystemInterface;
class RenderingSystemInterface;
class TownSystemInterface;
class WorshipSiteSystemInterface;
class ResourceStoreSystemInterface;
class AnimatedStaticSystemInterface;
class ObjectDrawListSystemInterface;
class LandDetailSystemInterface;
class AppleBarrelSystemInterface;
class TimeSystemInterface;
class SimulationSystemInterface;
class VegetationInterface;
class SkyClockSystemInterface;
class SkySystemInterface;
class WeatherSystemInterface;
class ParticleRuleSystemInterface;
class ParticleSystemInterface;
class EffectRequestSystemInterface;
class MagicSystemInterface;
class GestureEventsInterface;
class ReactionSystemInterface;
class TeleportSystemInterface;
class VortexSystemInterface;
class FixedOutlineSystemInterface;
class CreatureFizzSystemInterface;
class LiquidParticleSystemInterface;
class LandShadeSystemInterface;
class CreatureCarryOverSystemInterface;
class SaveGameSystemInterface;
class CreatureWebPageSystemInterface;
class LobbyClientSystemInterface;
class LobbyRoomSystemInterface;
class ClanCreatureSystemInterface;
class NetworkGameSystemInterface;
class RealWeatherSystemInterface;
class TornadoSystemInterface;
class MagicShieldSystemInterface;
class ForestSystemInterface;
class FireflySystemInterface;
class GestureSystemInterface;
class MiracleFxSystemInterface;
class PauseTextSystemInterface;
class IncomingMessageSystemInterface;
class ChatSystemInterface;
class GatheringBoxSystemInterface;
class LandSystemInterface;
class FireSystemInterface;
class ExplosionSystemInterface;
class FloatingNumberSystemInterface;
class RewardSystemInterface;
class ScriptObjectsSystemInterface;
class BuildingDamageSystemInterface;
class ScriptHighlightSystemInterface;
class InspectorSystemInterface;
class ToolRunSystemInterface;
} // namespace ecs::systems

void InitializeWindow(const std::string& title, int width, int height, windowing::DisplayMode displayMode, uint32_t extraFlags,
                      bool background = false);
/// The game that the program plays, with the folder of the files of Creature Isle. The program calls it one time, before
/// the other services.
void InitializeEdition(edition::Edition edition, std::optional<std::filesystem::path> folder = std::nullopt);
/// The services that the game and the dedicated server share, first of all: the profiler, the events, the files and the
/// random numbers
void InitializeSimulationCore();
/// The services that show the world: the graphics device, the renderer, the debug GUI and the audio. Call it after the
/// core services. Only the game's library has this function.
bool InitializeEngine(GraphicsBackend backend, bool vsync) noexcept;
/// The services of a world that nobody sees or hears, such as the dedicated server: a renderer that does not start the
/// graphics library, no debug GUI and no audio device. Call it after the core services. Only the library of the devices
/// with no hardware (openblack_headless) has this function.
bool InitializeHeadlessEngine() noexcept;
/// Makes the renderer the renderer of the game and the receiver of the world's requests to the renderer
/// (Locator::rendererRequests). Only the library of the devices with no hardware has this function.
void EmplaceRenderer(std::unique_ptr<graphics::RendererInterface> renderer);
/// The script machine and the systems of the world, which the game and the dedicated server share. The players' profiles
/// are kept as the store says.
bool InitializeSimulation(const player_profiles::Store& profiles) noexcept;
/// The systems that only show the world, which no turn and no script reads. The dedicated server does not make them.
/// Call it after the simulation. Only the game's library has this function.
void InitializePresentation();
/// The input of the player. The game and the dedicated server both make it. Call it after the simulation. When the
/// system says that the mouse has no wheel, the key bindings start with the defaults for a mouse with no wheel.
void InitializePlayerInput(bool systemSaysWheel = true);
/// The online services, the editor and the videos. The game and the dedicated server both make them. Call it after the
/// input of the player.
void InitializeOnlineAndTools(const player_profiles::Store& profiles);
/// The web clients and the lobby client only, for the first-start window of the desktop game with no install, before the
/// game files are there. Call ResetFirstStartOnline before InitializeOnlineAndTools.
void InitializeFirstStartOnline(const player_profiles::Store& profiles);
/// Removes the services of InitializeFirstStartOnline. The refresh token stays in its store for the next session.
void ResetFirstStartOnline();
/// The services of the game on the player's computer: the input, the drawing of the world, the editor, the videos and
/// the online services. Call it after the simulation. Only the game's library has this function.
void InitializeClient(const player_profiles::Store& profiles);
/// The simulation, the systems that show the world, then the services of the game on the player's computer
bool InitializeGame(const player_profiles::Store& profiles) noexcept;
/// The screens of the start and of the loads of the game. Only the game's library has this function.
void InitializeLoadingScreens(ecs::systems::LoadingScreenHooks hooks);
/// The work behind the loading screen at the end of a load. Only the game's library has this function.
void InitializeLoadFinish(ecs::systems::LoadFinishHooks hooks);
/// The logs and tools of a tool's run. The caller keeps the request of the run until the services shut down. Only the
/// game's library has this function.
void InitializeToolRun(const std::optional<sim_run::Request>& simulation, std::optional<FightAutopilotRequest> fightAutopilot,
                       std::optional<std::filesystem::path> fightTranscriptFolder);
void InitializeLevel(const std::filesystem::path& path);
/// Starts a level on land that is generated rather than read from a file, as the flat testbed is
void InitializeLevel(const LandData& land);
/// What a level that starts on the land that is open does with the altitudes of the land's cells
enum class OpenLandAltitudes : uint8_t
{
	/// The cells go back to the altitudes of the land's build
	Built,
	/// The cells keep the altitudes that they have now
	Kept,
};
/// Starts a level on the land that is open: the land keeps its blocks. Only the blocks that change are made again.
void InitializeLevelOnOpenLand(OpenLandAltitudes altitudes = OpenLandAltitudes::Built);
/// The settings of this computer, read from the file when there is one (see computer_settings)
void InitializeComputerSettings(std::optional<std::filesystem::path> file);
void ShutDownServices();
/// Makes the error and crash reports of this program (Locator::errorReports), with the log file that each report
/// attaches. The service does not start here: the game starts it when the player turns on the option, and the game
/// server starts it at once. A build with no reports makes no service.
void InitializeErrorReports(error_reports::Role role, std::string_view logFile);
/// Stops the error reports, sends the reports that wait, and removes the service
void ShutDownErrorReports();
/// Writes a line for a desync event in the game log, and gives the event to the error reports when there are reports
void SendDesyncReport(const error_reports::DesyncReport& report);
/// Keeps the error reports from its construction to its destruction. ShutDownServices does not remove them, so that
/// a crash or an exception while the services stop still gives a report.
class ErrorReportsScope
{
public:
	ErrorReportsScope(error_reports::Role role, std::string_view logFile) { InitializeErrorReports(role, logFile); }
	~ErrorReportsScope() { ShutDownErrorReports(); }
	ErrorReportsScope(const ErrorReportsScope&) = delete;
	ErrorReportsScope& operator=(const ErrorReportsScope&) = delete;
	ErrorReportsScope(ErrorReportsScope&&) = delete;
	ErrorReportsScope& operator=(ErrorReportsScope&&) = delete;
};
/// Starts the debug inspector's server on a port of 127.0.0.1 (any free one for 0): false, with why in the log, if it
/// can't listen. Only in builds with the inspector. The inspector has no parts of the game on the player's computer, as
/// on the dedicated server.
bool StartInspector(uint16_t port);
#if defined(OPENBLACK_INSPECTOR)
namespace inspector
{
class GameSeamInterface;
}
/// Starts the debug inspector as above, with the parts of the game on the player's computer that the seam gives
bool StartInspector(uint16_t port, std::unique_ptr<inspector::GameSeamInterface> seam);
#endif

struct Locator
{
	using config = entt::locator<EngineConfig>;
	/// The game that the program plays: the base game or Creature Isle. The game and the dedicated server make it first.
	using edition = entt::locator<ecs::systems::EditionSystemInterface>;
	using infoConstants = entt::locator<const InfoConstants>;
	/// The rows and columns of the info file that the info struct does not have. They are empty in the base game.
	using infoExtras = entt::locator<const info::InfoExtras>;
	using profiler = entt::locator<Profiler>;
	/// The error and crash reports to Sentry. Only in builds with the reports (OPENBLACK_SENTRY).
	using errorReports = entt::locator<error_reports::ErrorReportsInterface>;
	/// The work that a game turn gives to the main thread: the graphics, the renderer and the audio
	using mainThreadQueue = entt::locator<MainThreadQueue>;
	using workerPools = entt::locator<WorkerPools>;
	using events = entt::locator<EventManager>;
	using windowing = entt::locator<windowing::WindowingInterface>;
	using debugGui = entt::locator<debug::gui::DebugGuiInterface>;
	using filesystem = entt::locator<filesystem::FileSystemInterface>;
	using resources = entt::locator<resources::ResourcesInterface>;
	using rng = entt::locator<RandomNumberManagerInterface>;
	using gameRandom = entt::locator<GameRandomInterface>;
	using terrainSystem = entt::locator<LandIslandInterface>;
	using oceanSystem = entt::locator<OceanInterface>;
	using skyClockSystem = entt::locator<ecs::systems::SkyClockSystemInterface>;
	using skySystem = entt::locator<ecs::systems::SkySystemInterface>;
	using audio = entt::locator<audio::AudioManagerInterface>;
	/// The sounds that the world asks for. The audio library plays them through the audio manager.
	using sounds = entt::locator<openblack::audio::SoundRequestInterface>;
	/// The game's music, which the game's audio system makes and owns. The dedicated server has no music.
	using gameMusic = entt::locator<openblack::audio::GameMusic>;
	/// The music and the ambience of the land that this computer plays. The dedicated server does not make them.
	using gameAudioSystem = entt::locator<ecs::systems::GameAudioSystemInterface>;
	/// The fade of the whole screen, which the game's interface makes and owns. The dedicated server has no fade.
	using screenFade = entt::locator<openblack::gui::ScreenFade>;
	/// The game's interface: its menu, its boxes and its texts. The game makes it when the world starts and removes it
	/// when the game closes. Without the game files for it, the locator has no interface. The dedicated server has none.
	using gameInterface = entt::locator<openblack::gui::GameInterface>;
	/// The logs and tools of a tool's run on this computer. The game makes it. The dedicated server has none.
	using toolRunSystem = entt::locator<ecs::systems::ToolRunSystemInterface>;
	using camera = entt::locator<Camera>;
	using gameActionSystem = entt::locator<input::GameActionInterface>;
	/// The keyboard, the mouse and the event queue of the window system. The dedicated server has no device (see
	/// input::Device).
	using inputDevice = entt::locator<input::InputDeviceInterface>;
	using rendereringSystem = entt::locator<ecs::systems::RenderingSystemInterface>;
	using rendererInterface = entt::locator<graphics::RendererInterface>;
	/// The requests of the world and the tools to the renderer. It is the same object as rendererInterface.
	using rendererRequests = entt::locator<graphics::RendererRequestsInterface>;
	/// The device that makes the textures and buffers of the world. The dedicated server has no device.
	using graphicsDevice = entt::locator<graphics::GraphicsDeviceInterface>;
	using dynamicsSystem = entt::locator<ecs::systems::DynamicsSystemInterface>;
	using pickingSystem = entt::locator<ecs::systems::PickingSystemInterface>;
	using cameraBookmarkSystem = entt::locator<ecs::systems::CameraBookmarkSystemInterface>;
	using cameraZoneSystem = entt::locator<ecs::systems::CameraZoneSystemInterface>;
	using cameraPathSystem = entt::locator<ecs::systems::CameraPathSystemInterface>;
	using livingActionSystem = entt::locator<ecs::systems::LivingActionSystemInterface>;
	using townSystem = entt::locator<ecs::systems::TownSystemInterface>;
	using worshipSiteSystem = entt::locator<ecs::systems::WorshipSiteSystemInterface>;
	using resourceStoreSystem = entt::locator<ecs::systems::ResourceStoreSystemInterface>;
	using animatedStaticSystem = entt::locator<ecs::systems::AnimatedStaticSystemInterface>;
	using objectDrawListSystem = entt::locator<ecs::systems::ObjectDrawListSystemInterface>;
	using landDetailSystem = entt::locator<ecs::systems::LandDetailSystemInterface>;
	using appleBarrelSystem = entt::locator<ecs::systems::AppleBarrelSystemInterface>;
	using weatherSystem = entt::locator<ecs::systems::WeatherSystemInterface>;
	using pathfindingSystem = entt::locator<ecs::systems::PathfindingSystemInterface>;
	using entitiesRegistry = entt::locator<ecs::Registry>;
	/// The things that only the frames make and draw, out of the synced world
	using drawnRegistry = entt::locator<ecs::DrawnRegistry>;
	using entitiesMap = entt::locator<ecs::MapInterface>;
	using playerSystem = entt::locator<ecs::systems::PlayerSystemInterface>;
	using alignmentSystem = entt::locator<ecs::systems::AlignmentSystemInterface>;
	using cameraHelpSystem = entt::locator<ecs::systems::CameraHelpSystemInterface>;
	/// The advisors' cheers as this computer's camera turns. The dedicated server does not make them.
	using turnCheerSystem = entt::locator<ecs::systems::TurnCheerSystemInterface>;
	using tutorialSkipSystem = entt::locator<ecs::systems::TutorialSkipSystemInterface>;
	/// The trip to the Gods' Playground and back, and whether a lesson of the Playground runs
	using playgroundTripSystem = entt::locator<ecs::systems::PlaygroundTripSystemInterface>;
	using playerProfileSystem = entt::locator<ecs::systems::PlayerProfileSystemInterface>;
	using profileFolderSystem = entt::locator<ecs::systems::ProfileFolderSystemInterface>;
	using musicMoodSystem = entt::locator<ecs::systems::MusicMoodSystemInterface>;
	/// The debug cheats of the players, which the editor turns on and off
	using debugCheatSystem = entt::locator<ecs::systems::DebugCheatSystemInterface>;
	using scriptMusicSystem = entt::locator<ecs::systems::ScriptMusicSystemInterface>;
	using templeExteriorSystem = entt::locator<ecs::systems::TempleExteriorSystemInterface>;
	using templeDestructionSystem = entt::locator<ecs::systems::TempleDestructionSystemInterface>;
	using computerPlayerSystem = entt::locator<ecs::systems::ComputerPlayerSystemInterface>;
	using handSystem = entt::locator<ecs::systems::HandSystemInterface>;
	using handGrabSystem = entt::locator<ecs::systems::HandGrabSystemInterface>;
	/// The buttons of the mouse, the pointer of the hand and the routing of the presses on this computer. Only the client
	/// makes it.
	using handPressSystem = entt::locator<ecs::systems::HandPressSystemInterface>;
	/// The keys of the game on this computer. Only the client makes it.
	using gameKeysSystem = entt::locator<ecs::systems::GameKeysSystemInterface>;
	using temple = entt::locator<TempleInteriorInterface>;
	using time = entt::locator<ecs::systems::TimeSystemInterface>;
	using simulation = entt::locator<ecs::systems::SimulationSystemInterface>;
	using vegetation = entt::locator<ecs::systems::VegetationInterface>;
	using mistSystem = entt::locator<ecs::systems::MistSystemInterface>;
	using cloudSystem = entt::locator<ecs::systems::CloudSystemInterface>;
	using villageLightSystem = entt::locator<ecs::systems::VillageLightSystemInterface>;
	using abodeSoundSystem = entt::locator<ecs::systems::AbodeSoundSystemInterface>;
	using villageTotemSystem = entt::locator<ecs::systems::VillageTotemSystemInterface>;
	using spellIconSystem = entt::locator<ecs::systems::SpellIconSystemInterface>;
	using artefactSystem = entt::locator<ecs::systems::ArtefactSystemInterface>;
	using heartbeatSystem = entt::locator<ecs::systems::HeartbeatSystemInterface>;
	using gameEndSystem = entt::locator<ecs::systems::GameEndSystemInterface>;
	using fieldSystem = entt::locator<ecs::systems::FieldSystemInterface>;
	using fishFarmSystem = entt::locator<ecs::systems::FishFarmSystemInterface>;
	using workshopSystem = entt::locator<ecs::systems::WorkshopSystemInterface>;
	using animalSystem = entt::locator<ecs::systems::AnimalSystemInterface>;
	using snowSystem = entt::locator<ecs::systems::SnowSystemInterface>;
	using snowfallSystem = entt::locator<ecs::systems::SnowfallSystemInterface>;
	using waterRingSystem = entt::locator<ecs::systems::WaterRingSystemInterface>;
	using designedWaterfallSystem = entt::locator<ecs::systems::DesignedWaterfallSystemInterface>;
	/// EXPERIMENT (not for merge): the view under the sea
	using underwaterSystem = entt::locator<ecs::systems::UnderwaterSystemInterface>;
	/// EXPERIMENT (not for merge): the events and the faint lights of the night sky
	using nightSkySystem = entt::locator<ecs::systems::NightSkySystemInterface>;
	/// EXPERIMENT (not for merge): the one wind of the experiment
	using windSystem = entt::locator<ecs::systems::WindSystemInterface>;
	using waterWakeSystem = entt::locator<ecs::systems::WaterWakeSystemInterface>;
	using streamWaterSystem = entt::locator<ecs::systems::StreamWaterSystemInterface>;
	using creatureAnimationSystem = entt::locator<ecs::systems::CreatureAnimationSystemInterface>;
	using creatureMindSystem = entt::locator<ecs::systems::CreatureMindSystemInterface>;
	using creatureLocomotionSystem = entt::locator<ecs::systems::CreatureLocomotionSystemInterface>;
	using creatureHairSystem = entt::locator<ecs::systems::CreatureHairSystemInterface>;
	using creatureAudioSystem = entt::locator<ecs::systems::CreatureAudioSystemInterface>;
	using creatureArtSystem = entt::locator<ecs::systems::CreatureArtSystemInterface>;
	using creatureObjectActionSystem = entt::locator<ecs::systems::CreatureObjectActionSystemInterface>;
	using creatureHandSystem = entt::locator<ecs::systems::CreatureHandSystemInterface>;
	using footprintSystem = entt::locator<ecs::systems::FootprintSystemInterface>;
	using footpathSystem = entt::locator<ecs::systems::FootpathSystemInterface>;
	using creatureSkinSystem = entt::locator<ecs::systems::CreatureSkinSystemInterface>;
	using editorSystem = entt::locator<ecs::systems::EditorSystemInterface>;
	using creaturePhysiologySystem = entt::locator<ecs::systems::CreaturePhysiologySystemInterface>;
	using creaturePenSystem = entt::locator<ecs::systems::CreaturePenSystemInterface>;
	using leashSystem = entt::locator<ecs::systems::LeashSystemInterface>;
	using creatureFightSystem = entt::locator<ecs::systems::CreatureFightSystemInterface>;
	/// Only in builds with the inspector, and only once the inspector started
	using fightTranscript = entt::locator<ecs::systems::FightTranscriptSystemInterface>;
	/// Only in builds with the inspector, and only once the inspector started
	using creatureAnimationLog = entt::locator<ecs::systems::CreatureAnimationLogSystemInterface>;
	/// Only in builds with the developer tools
	using creatureMindLog = entt::locator<ecs::systems::CreatureMindLogSystemInterface>;
	using creatureModeSystem = entt::locator<ecs::systems::CreatureModeSystemInterface>;
	using creatureCaveSystem = entt::locator<ecs::systems::CreatureCaveSystemInterface>;
	using tattooEditorSystem = entt::locator<ecs::systems::TattooEditorSystemInterface>;
	using tattooMenuSystem = entt::locator<ecs::systems::TattooMenuSystemInterface>;
	using filmCreatureSystem = entt::locator<ecs::systems::FilmCreatureSystemInterface>;
	using cinematicDirectorSystem = entt::locator<ecs::systems::CinematicDirectorSystemInterface>;
	using scriptControlSystem = entt::locator<ecs::systems::ScriptControlSystemInterface>;
	using dialogueControlSystem = entt::locator<ecs::systems::DialogueControlSystemInterface>;
	using helpSpeechSystem = entt::locator<ecs::systems::HelpSpeechSystemInterface>;
	using highDetailSystem = entt::locator<ecs::systems::HighDetailSystemInterface>;
	using introSystem = entt::locator<ecs::systems::IntroSystemInterface>;
	using boatLaunchSystem = entt::locator<ecs::systems::BoatLaunchSystemInterface>;
	using walkPathSystem = entt::locator<ecs::systems::WalkPathSystemInterface>;
	using puzzleGameSystem = entt::locator<ecs::systems::PuzzleGameSystemInterface>;
	using puzzleTotemSystem = entt::locator<ecs::systems::PuzzleTotemSystemInterface>;
	using wonderSystem = entt::locator<ecs::systems::WonderSystemInterface>;
	using danceSystem = entt::locator<ecs::systems::DanceSystemInterface>;
	using footballSystem = entt::locator<ecs::systems::FootballSystemInterface>;
	using sharkSystem = entt::locator<ecs::systems::SharkSystemInterface>;
	using videoSystem = entt::locator<ecs::systems::VideoSystemInterface>;
	/// The screens that the game shows as it starts and while a land loads, and the timers of the start. The game makes
	/// it. The dedicated server has none.
	using loadingScreenSystem = entt::locator<ecs::systems::LoadingScreenSystemInterface>;
	/// The work behind the loading screen that makes the first frames of a land fast. The game makes it. The dedicated
	/// server has none.
	using loadFinishSystem = entt::locator<ecs::systems::LoadFinishSystemInterface>;
	using helpTextSystem = entt::locator<ecs::systems::HelpTextSystemInterface>;
	/// The advisors' voices that this computer plays. The dedicated server does not make them.
	using advisorVoiceSystem = entt::locator<ecs::systems::AdvisorVoiceSystemInterface>;
	using helpProfileSystem = entt::locator<ecs::systems::HelpProfileSystemInterface>;
	using computerSettingsSystem = entt::locator<ecs::systems::ComputerSettingsSystemInterface>;
	using creatureHelpSystem = entt::locator<ecs::systems::CreatureHelpSystemInterface>;
	using helpMessageSystem = entt::locator<ecs::systems::HelpMessageSystemInterface>;
	using guidanceSystem = entt::locator<ecs::systems::GuidanceSystemInterface>;
	using tipBubbleSystem = entt::locator<ecs::systems::TipBubbleSystemInterface>;
	using handDemoSystem = entt::locator<ecs::systems::HandDemoSystemInterface>;
	using playerCommandSystem = entt::locator<ecs::systems::PlayerCommandSystemInterface>;
	/// The reports of the hand, the view and the help that this computer sends. Only the client makes it.
	using ownReportSystem = entt::locator<ecs::systems::OwnReportSystemInterface>;
	using syncChecksumSystem = entt::locator<ecs::systems::SyncChecksumSystemInterface>;
	using advisorSystem = entt::locator<ecs::systems::AdvisorSystemInterface>;
	using soundTagSystem = entt::locator<ecs::systems::SoundTagSystemInterface>;
	using rainSystem = entt::locator<ecs::systems::RainSystemInterface>;
	using chimneySmokeSystem = entt::locator<ecs::systems::ChimneySmokeSystemInterface>;
	using thingsMadeSystem = entt::locator<ecs::systems::ThingsMadeSystemInterface>;
	using abodeKnockSystem = entt::locator<ecs::systems::AbodeKnockSystemInterface>;
	using influenceSystem = entt::locator<ecs::systems::InfluenceSystemInterface>;
	using townDesireSystem = entt::locator<ecs::systems::TownDesireSystemInterface>;
	/// The rules of the particle effects, which the simulation steps
	using particleRuleSystem = entt::locator<ecs::systems::ParticleRuleSystemInterface>;
	/// The draw of the particle effects, in the presentation
	using particleSystem = entt::locator<ecs::systems::ParticleSystemInterface>;
	/// The particle effects that the turns and the scripts ask for, by numbers that the simulation gives
	using effectRequestSystem = entt::locator<ecs::systems::EffectRequestSystemInterface>;
	using magicSystem = entt::locator<ecs::systems::MagicSystemInterface>;
	using gestureEvents = entt::locator<ecs::systems::GestureEventsInterface>;
	using reactionSystem = entt::locator<ecs::systems::ReactionSystemInterface>;
	using teleportSystem = entt::locator<ecs::systems::TeleportSystemInterface>;
	using vortexSystem = entt::locator<ecs::systems::VortexSystemInterface>;
	using fixedOutlineSystem = entt::locator<ecs::systems::FixedOutlineSystemInterface>;
	using creatureFizzSystem = entt::locator<ecs::systems::CreatureFizzSystemInterface>;
	using liquidParticleSystem = entt::locator<ecs::systems::LiquidParticleSystemInterface>;
	using landShadeSystem = entt::locator<ecs::systems::LandShadeSystemInterface>;
	using creatureCarryOverSystem = entt::locator<ecs::systems::CreatureCarryOverSystemInterface>;
	using saveGameSystem = entt::locator<ecs::systems::SaveGameSystemInterface>;
	using creatureWebPageSystem = entt::locator<ecs::systems::CreatureWebPageSystemInterface>;
	/// The HTTPS client of the web calls of the game
	using httpClient = entt::locator<online::HttpClientInterface>;
	/// The WSS client of the push channel of the lobby and of the sockets of the game servers
	using webSocketClient = entt::locator<online::WebSocketClientInterface>;
	/// The store of the lands of network games that the player got from the lobby
	using onlineMapStore = entt::locator<online::OnlineMapStoreInterface>;
	/// The client of the lobby (bwgame-service)
	using lobbyClient = entt::locator<ecs::systems::LobbyClientSystemInterface>;
	/// The lobby list and the lobby room of the player, through the lobby client
	using lobbyRoom = entt::locator<ecs::systems::LobbyRoomSystemInterface>;
	/// The clan creature of a network game on the internet: the fetch before the start and the upload at the end
	using clanCreatureSystem = entt::locator<ecs::systems::ClanCreatureSystemInterface>;
	/// The network game of this computer: the session with a game server, which gives the turns of the world
	using networkGame = entt::locator<ecs::systems::NetworkGameSystemInterface>;
	/// The real-world weather of a single-player game, off unless the player turns it on
	using realWeatherSystem = entt::locator<ecs::systems::RealWeatherSystemInterface>;
	using tornadoSystem = entt::locator<ecs::systems::TornadoSystemInterface>;
	using magicShieldSystem = entt::locator<ecs::systems::MagicShieldSystemInterface>;
	using forestSystem = entt::locator<ecs::systems::ForestSystemInterface>;
	using fireflySystem = entt::locator<ecs::systems::FireflySystemInterface>;
	using gestureSystem = entt::locator<ecs::systems::GestureSystemInterface>;
	using miracleFxSystem = entt::locator<ecs::systems::MiracleFxSystemInterface>;
	using pauseTextSystem = entt::locator<ecs::systems::PauseTextSystemInterface>;
	using incomingMessageSystem = entt::locator<ecs::systems::IncomingMessageSystemInterface>;
	using chatSystem = entt::locator<ecs::systems::ChatSystemInterface>;
	using gatheringBoxSystem = entt::locator<ecs::systems::GatheringBoxSystemInterface>;
	using landSystem = entt::locator<ecs::systems::LandSystemInterface>;
	using fireSystem = entt::locator<ecs::systems::FireSystemInterface>;
	using explosionSystem = entt::locator<ecs::systems::ExplosionSystemInterface>;
	using floatingNumberSystem = entt::locator<ecs::systems::FloatingNumberSystemInterface>;
	using rewardSystem = entt::locator<ecs::systems::RewardSystemInterface>;
	using scriptObjects = entt::locator<ecs::systems::ScriptObjectsSystemInterface>;
	using buildingDamageSystem = entt::locator<ecs::systems::BuildingDamageSystemInterface>;
	using scriptHighlightSystem = entt::locator<ecs::systems::ScriptHighlightSystemInterface>;
	/// Only in builds with the inspector, and only once --inspect-port started it
	using inspector = entt::locator<ecs::systems::InspectorSystemInterface>;
	using vm = entt::locator<lhvm::LHVM>;
	using chlapi = entt::locator<chlapi::CHLApi>;
};
} // namespace openblack
