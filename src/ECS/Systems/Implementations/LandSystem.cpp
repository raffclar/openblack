/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "LandSystem.h"

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <LNDFile.h>
#include <OnlineMapFile.h>
#include <fmt/format.h>
#include <glm/gtx/vec_swizzle.hpp>
#include <glm/mat3x3.hpp>
#include <landgen/LandHash.h>
#include <spdlog/spdlog.h>

#include "3D/FlatLand.h"
#include "3D/GeneratedLand.h"
#include "3D/GodsRingLand.h"
#include "3D/L3DMesh.h"
#include "3D/LandData.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandReuse.h"
#include "3D/TempleInteriorInterface.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/StartCamera.h"
#include "Common/DeveloperTools.h"
#include "Common/LoadTimer.h"
#include "Common/MachineClock.h"
#include "Common/MainThreadQueue.h"
#include "Common/PortableRotations.h"
#include "Common/StringUtils.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Debug/TestbedDispenserGrid.h"
#endif
#include "Debug/ThreadCpuTime.h"
#include "ECS/Archetypes/BigForestArchetype.h"
#include "ECS/Archetypes/CloudArchetype.h"
#include "ECS/Archetypes/DeadTreeArchetype.h"
#include "ECS/Archetypes/FeatureArchetype.h"
#include "ECS/Archetypes/MistArchetype.h"
#include "ECS/Archetypes/MobileObjectArchetype.h"
#include "ECS/Archetypes/MobileStaticArchetype.h"
#include "ECS/Archetypes/PlayerArchetype.h"
#include "ECS/Archetypes/StreamSegmentArchetype.h"
#include "ECS/Archetypes/StreetLanternArchetype.h"
#include "ECS/Archetypes/TreeArchetype.h"
#include "ECS/Components/Indestructible.h"
#include "ECS/Components/Influence.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PrayerPower.h"
#include "ECS/Components/Stream.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/CreatureExplorationLand.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Map.h"
#include "ECS/MobileObjectRecord.h"
#include "ECS/ProfileAlignment.h"
#include "ECS/RealWeatherLand.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/AppleBarrelSystemInterface.h"
#include "ECS/Systems/BoatLaunchSystemInterface.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CloudSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/ComputerSettingsSystemInterface.h"
#include "ECS/Systems/CreatureAnimationLogSystemInterface.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"
#include "ECS/Systems/CreatureCaveSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/DesignedWaterfallSystemInterface.h"
#include "ECS/Systems/DialogueControlSystemInterface.h"
#include "ECS/Systems/DojoPlinthSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/EditorSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FightTranscriptSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/FireflySystemInterface.h"
#include "ECS/Systems/FishFarmSystemInterface.h"
#include "ECS/Systems/FloatingNumberSystemInterface.h"
#include "ECS/Systems/FootballSystemInterface.h"
#include "ECS/Systems/FootpathSystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/GestureEventsInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/HandDemoSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HeartbeatSystemInterface.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/HighDetailSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerDisciples.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/InspectorLoading.h"
#include "ECS/Systems/IntroSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/OwnReportSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PuzzleGameSystemInterface.h"
#include "ECS/Systems/PuzzleTotemSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/RealWeatherSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptControlSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "ECS/Systems/SimulationSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "ECS/Systems/SyncChecksumSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TempleExteriorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TipBubbleSystemInterface.h"
#include "ECS/Systems/TurnCheerSystemInterface.h"
#include "ECS/Systems/TutorialSkipSystemInterface.h"
#include "ECS/Systems/WaterRingSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Hand/OwnHandReport.h"
#include "Help/HelpProfile.h"
#include "Help/Spirits.h"
#include "InfoConstants.h"
#include "LHScriptX/MapScript.h"
#include "LHScriptX/Script.h"
#include "LandLaidOutOrder.h"
#include "Level.h"
#include "Locator.h"
#include "MainThreadWork.h"
#include "Online/GodsRingMap.h"
#include "Online/GodsRingMapFile.h"
#include "Online/OnlineMapLand.h"
#include "Online/OnlineMapStoreInterface.h"
#include "Profiler.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/ScriptStart.h"
#include "Serializer/FotFile.h"
#include "Sound/SoundRequestInterface.h"
#include "Story/StoryLandSkip.h"
#include "Temple/TempleHelp.h"
#include "Windowing/WindowingInterface.h"

namespace openblack::ecs::systems
{
namespace
{

/// The edition that the game plays. A program with no edition service plays the base game.
edition::Edition GameEdition()
{
	return Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
}

/// How far the influence of the player of the testbed or of a generated land reaches from its middle
constexpr float k_TestbedInfluenceRadius = 400.0f;
#if defined(OPENBLACK_DEVELOPER_TOOLS)
/// The prayer power that the worship of the player of the testbed has stored
constexpr float k_TestbedPrayer = 1.0e6f;
#endif
/// The camera over the start area of a generated land: this high above it and this far to the south
constexpr float k_GeneratedCameraHeight = 220.0f;
constexpr float k_GeneratedCameraBack = 320.0f;
/// How many times longer a turn takes than at the normal speed, at the normal speed
constexpr float k_NormalTurnDurationMultiplier = 1.0f;

/// The landscape that the file of a land of a network game holds
std::vector<uint8_t> LandscapeBytes(const onlinemap::OnlineMapFile& file)
{
	std::vector<uint8_t> bytes(file.landscape.size());
	std::ranges::transform(file.landscape, bytes.begin(), [](std::byte b) { return static_cast<uint8_t>(b); });
	return bytes;
}

} // namespace

void SendAdvisorsHome(bool helpScript)
{
	if (!Locator::advisorSystem::has_value() || !Locator::advisorSystem::value().IsLoaded())
	{
		return;
	}
	auto& advisors = Locator::advisorSystem::value().GetController();
	advisors.SpiritHome(1, helpScript);
	advisors.SpiritHome(2, helpScript);
}

std::filesystem::path LandSystem::ChallengePath()
{
	if (auto path = View().ChallengeFile(); path.has_value())
	{
		return *path;
	}
	return Locator::filesystem::value().GetPath<filesystem::Path::Scripts>() /
	       edition::StartFilesOf(GameEdition()).questFolder / "challenge.chl";
}

bool LandSystem::LoadMap(const std::filesystem::path& path, loading::LoadingClock::Mode look, land_change::Kind change)
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	// A land loads on the main thread. A turn on another thread, such as a script of the story that goes to the next land,
	// waits while the main thread loads it, and then goes on as it does on the main thread.
	if (InTurnOnOtherThread())
	{
		return CallOnMainThread(MainThreadApi::Renderer, [this, &path, look, change] { return LoadMap(path, look, change); });
	}
	auto& fileSystem = Locator::filesystem::value();
	if (!fileSystem.Exists(path))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Could not find script {}", path.generic_string());
		return false;
	}
	return LoadMapBytes(path, fileSystem.ReadAll(path), look, change);
}

bool LandSystem::LoadMapBytes(const std::filesystem::path& path, std::span<const uint8_t> data,
                              loading::LoadingClock::Mode look, land_change::Kind change)
{
	// An encode on the encode thread reads the land that goes, thus its frame ends first
	if (Locator::graphicsDevice::has_value())
	{
		Locator::graphicsDevice::value().FinishWorkBeside();
	}
	const InspectorLoading loading(path.filename().generic_string());
	LoadTimer timer(fmt::format("land {}", path.stem().string()));
	View().BeginLoadingScreen(look);
	auto source = std::string(reinterpret_cast<const char*>(data.data()), data.size());
	// A land of a network game holds its script and its landscape in one file. Its script loads the landscape that it
	// holds.
	_mapLandscape.clear();
	if (online_map_land::IsOnlineMap(path.generic_string()))
	{
		const auto file = onlinemap::Parse(std::as_bytes(data));
		if (!file.has_value())
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The land {} is not a land of a network game", path.generic_string());
			View().EndLoadingScreen();
			return false;
		}
		source = std::string(file->script);
		_mapLandscape = LandscapeBytes(*file);
	}

	// A script with no landscape line puts the land's things on the landscape that is open. If no landscape is open,
	// the land cannot load.
	const bool loadsLandscape = lhscriptx::LoadsLandscape(lhscriptx::Script::Read(source));
	const bool landOpen = Locator::terrainSystem::value().IsLoaded();
	if (!loadsLandscape && !landOpen)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The map script {} loads no landscape, and no landscape is open",
		                    path.generic_string());
		View().EndLoadingScreen();
		return false;
	}

	PrepareNewLand(change);
	// The land keeps the landscape that is open, with its altitudes as they are now. The services of the level start
	// again, because the land's things go away with the last land.
	if (!loadsLandscape)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The map script {} loads no landscape: the land keeps the open landscape",
		                   path.generic_string());
		InitializeLevelOnOpenLand(OpenLandAltitudes::Kept);
		SetUpLandscape();
	}
	// The script of the land gives the start place of the camera again, if it gives one
	_startCameraFocus.reset();
	_startCameraPlace.reset();
	timer.Step("reset");
	View().ShowLoadingFrame();

	// A playground land is played as a skirmish, in which losing a temple doesn't end the game. A land of a network game
	// is played the same way: no story starts on it and losing a temple does not end the game.
	Locator::entitiesRegistry::value().Context().skirmish =
	    IsPlaygroundLand(path) || online_map_land::IsOnlineMap(path.generic_string());
	_landPath = path;

	lhscriptx::Script script;
	_runsNetworkMapScript = _humansFromSession;
	try
	{
		// The tips screen is drawn again as the map's commands are carried out, when it is due
		script.Load(source, [this]() { View().ShowLoadingFrame(); });
	}
	catch (const std::exception& e)
	{
		// A script that can't be read leaves the land as far as it got, rather than ending the game
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Error in the map script {}: {}", path.generic_string(), e.what());
	}
	_runsNetworkMapScript = false;
	_mapLandscape.clear();

	timer.Step("map script");
	// A script that loads no landscape leaves no land to lay out
	if (!Locator::terrainSystem::value().IsLoaded())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The map script {} loads no landscape", path.generic_string());
		View().EndLoadingScreen();
		return false;
	}
	// The camera goes to the start place of the script when the whole script has run, on the land that it loaded
	PutCameraAtStartPlace();
	// Every land of a network game fills its slots with no human when the land is laid out. Without a network session,
	// only a land made for network play does.
	const bool fillsSlots = _humansFromSession || _allComputerGods || online_map_land::IsOnlineMap(path.generic_string());
	LayOutLand(path, fillsSlots ? std::optional<std::span<const PlayerNames>>(computer_player::k_SlotGods) : std::nullopt);

	timer.Step("laid out");
	// A new game starts the player as good or evil as their profile last kept them, once the land is set up
	if (land_change::RulesFor(change).alignmentFromProfile)
	{
		StartPlayerAtProfileAlignment();
	}
	// The square of the player of this computer in the sheet of the players' symbols takes the profile's symbol
	View().MakeSymbolSheet();
	// A game that starts here can start with the camera at the player's temple
	if (start_camera::StartsAtTemple(
	        {.change = change, .networkGame = Locator::time::value().IsNetworkGame(), .scriptPlace = _startCameraPlace}))
	{
		View().StartCameraAtTemple();
	}
	View().ShowLoadingFrame();
	StartNewLand(change);
	timer.Step("start");
	View().EndLoadingScreen();
	return true;
}

void LandSystem::PutCameraAtStartPlace()
{
	if (!_startCameraFocus.has_value() || !Locator::camera::has_value() || !Locator::terrainSystem::value().IsLoaded())
	{
		return;
	}
	const auto focus =
	    start_camera::FocusOnLand(*_startCameraFocus, Locator::terrainSystem::value().GetHeightAt(*_startCameraFocus),
	                              _startCameraPlace.has_value() ? _startCameraPlace->altitude : 0.0f);
	Locator::camera::value().SetFocus(focus).SetOrigin(start_camera::OriginOver(focus));
}

void LandSystem::SaveState(reflection::BinaryWriter& out) const
{
	// A save keeps the start place of the camera, as the game does. A map save of the loaded game writes it.
	reflection::Save(out, _startCameraFocus);
	reflection::Save(out, _startCameraPlace);
}

bool LandSystem::LoadState(reflection::BinaryReader& in)
{
	// The camera does not go to the start place: the save keeps the camera
	reflection::Load(in, _startCameraFocus);
	reflection::Load(in, _startCameraPlace);
	return true;
}

bool LandSystem::IsPlaygroundLand(const std::filesystem::path& path) const
{
	// The script is matched by where its file is found, however its path was given
	const auto scriptFile = Level::ResolveScriptPath(path);
	bool playground = false;
	Locator::resources::value().GetLevels().Each([&scriptFile, &playground](entt::id_type /*id*/, const Level& level) {
		playground = playground || (level.GetType() == Level::LandType::Skirmish &&
		                            Level::IsSameScript(Level::ResolveScriptPath(level.GetScriptPath()), scriptFile));
	});
	return playground;
}

bool LandSystem::LoadMapWithFreshScripts(const std::filesystem::path& path, land_change::Kind change)
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	if (InTurnOnOtherThread())
	{
		return CallOnMainThread(MainThreadApi::Renderer,
		                        [this, &path, change] { return LoadMapWithFreshScripts(path, change); });
	}
	StartChallengeScriptsAgain();
	return LoadMap(path, loading::LoadingClock::Mode::Tips, change);
}

bool LandSystem::LoadNetworkMapFile(const std::filesystem::path& path, std::span<const uint8_t> file, ChallengeScripts scripts)
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	if (InTurnOnOtherThread())
	{
		return CallOnMainThread(MainThreadApi::Renderer,
		                        [this, &path, file, scripts] { return LoadNetworkMapFile(path, file, scripts); });
	}
	if (!online_map_land::IsOnlineMap(path.generic_string()))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The land {} is not a land of a network game", path.generic_string());
		return false;
	}
	if (scripts == ChallengeScripts::StartedAgain)
	{
		StartChallengeScriptsAgain();
	}
	return LoadMapBytes(path, file, loading::LoadingClock::Mode::Tips, land_change::Kind::NewGame);
}

void LandSystem::StartChallengeScriptsAgain()
{
	// Outside the story, a land is loaded with the challenge's scripts started again from scratch: every task of the
	// last land stops, the scripts' variables are cleared and the challenge's scripts that start by themselves start
	// again. None of the last land's scripts go on running on the new land.
	if (Locator::vm::has_value())
	{
		// The program starting again frees every place of the scripts' objects, while the last land's objects are still
		// there to be let go back into the game
		if (Locator::scriptObjects::has_value())
		{
			Locator::scriptObjects::value().Reset();
		}
		if (Locator::chlapi::has_value())
		{
			Locator::chlapi::value().ResetSwitches();
		}
		// The help forgets the sets that it said and the banter that it used in the last game
		if (Locator::helpMessageSystem::has_value())
		{
			Locator::helpMessageSystem::value().ClearRecord();
		}
		auto& fileSystem = Locator::filesystem::value();
		const auto challengePath = ChallengePath();
		try
		{
			Locator::vm::value().LoadBinary(fileSystem.ReadAll(challengePath));
		}
		catch (const std::exception& err)
		{
			Locator::vm::value().StopAllTasks();
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to read challenge file at {}: {}", challengePath.generic_string(),
			                    err.what());
		}
	}
}

#if defined(OPENBLACK_DEVELOPER_TOOLS)
bool LandSystem::LoadTestbed()
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	// A land loads on the main thread, because the end of the load draws the first frame
	if (InTurnOnOtherThread())
	{
		return CallOnMainThread(MainThreadApi::Renderer, [this] { return LoadTestbed(); });
	}
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "LandSystem::LoadTestbed");
	const InspectorLoading loading("testbed");
	// No script runs on the testbed: the story's would set its time of day and stop its clock a few turns in
	if (Locator::vm::has_value())
	{
		Locator::vm::value().StopAllTasks();
	}
	View().BeginLoadingScreen(loading::LoadingClock::Mode::Tips);
	PrepareNewLand(land_change::Kind::Testbed);
	_landPath = k_TestbedLandPath;
	// The game builds the flat land, so it has no landscape file. The name of the last landscape does not stay.
	_landscapePath.clear();
	View().ShowLoadingFrame();
	InitializeLevel(flat_land::Build());
	SetUpLandscape();
	View().ShowLoadingFrame();

	// Looking down over the middle of the map, from the south, a little to its east
	const auto& land = Locator::terrainSystem::value();
	const auto middle = (land.GetExtent().minimum + land.GetExtent().maximum) * 0.5f;
	const auto ground = land.GetHeightAt(middle);
	const float x = middle.x + flat_land::k_CameraAside;
	Locator::camera::value()
	    .SetOrigin({x, ground + flat_land::k_CameraHeight, middle.y - flat_land::k_CameraBack})
	    .SetFocus({x, ground, middle.y});

	// The testbed has no temple to give its player influence, so a source of influence over its middle gives them the
	// reach a citadel would: the miracles cast only in influence may be cast there, and nowhere beyond. Their worship
	// stands behind them with prayer power to spare, which the miracles still draw from. A dispenser of every miracle
	// stands in a grid in front of the camera.
	auto& registry = Locator::entitiesRegistry::value();
	const auto influence = registry.Create();
	registry.Assign<components::Transform>(influence, glm::vec3(middle.x, ground, middle.y), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(influence, PlayerNames::PLAYER_ONE, k_TestbedInfluenceRadius);
	// A script ring has no border. This debug source has a border, so with a temple the border shows at its edge.
	registry.Assign<components::TestbedBorder>(influence);
	registry.Each<const components::Player>([&registry](entt::entity entity, const components::Player& player) {
		if (player.name == PlayerNames::PLAYER_ONE)
		{
			registry.AssignOrReplace<components::PrayerPower>(entity, k_TestbedPrayer, false);
		}
	});
	testbed_dispensers::PlaceGrid(middle);
	// The loading screen ends with the camera and the testbed's things in place, so that the first frame drawn behind
	// it draws what the game's first frames draw
	View().EndLoadingScreen();

	StartNewLand(land_change::Kind::Testbed);

	// The testbed comes with its window of scenarios to try out on it
	View().TestbedLoaded();
	return true;
}
#else
bool LandSystem::LoadTestbed()
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	// The testbed is a developer tool: a build for players has none
	return false;
}
#endif

// The editor makes generated lands in every build, for each player who can open the editor
namespace
{
// The generator gives the game's numbers of the kinds of tree and rock
static_assert(static_cast<int>(landgen::features::Tree::Burnt) == static_cast<int>(TreeInfo::Burnt));
static_assert(static_cast<int>(landgen::features::Tree::CypressA) == static_cast<int>(TreeInfo::CypressA));
static_assert(landgen::features::k_DeadTreeStatic == static_cast<uint8_t>(MobileStaticInfo::DeadTree));
static_assert(static_cast<int>(BigForestInfo::Info4) == 3);
static_assert(landgen::features::RockType(landgen::features::RockShape::Square, landgen::features::Stone::Volcanic) ==
              static_cast<uint8_t>(MobileStaticInfo::SquarerockVolcanic));
static_assert(landgen::features::k_PlainRockStatic == static_cast<uint8_t>(MobileStaticInfo::Rock));
static_assert(landgen::features::k_SpikyPillarFeature == static_cast<uint8_t>(FeatureInfo::SpikeyPilarChalk));
static_assert(landgen::features::k_SpikyPillarFeature + static_cast<uint8_t>(landgen::features::Stone::Limestone) ==
              static_cast<uint8_t>(FeatureInfo::SpikeyPilarLime));
static_assert(landgen::cursed::k_CraterFeature == static_cast<uint8_t>(FeatureInfo::Crater));
static_assert(landgen::formations::k_ChampiObject == static_cast<uint8_t>(MobileObjectInfo::Champi));
static_assert(landgen::formations::k_MagicMushroomObject == static_cast<uint8_t>(MobileObjectInfo::MagicMushroom));
static_assert(landgen::formations::k_ToadstoolObject == static_cast<uint8_t>(MobileObjectInfo::Toadstool));
static_assert(landgen::formations::k_FatPillarLime == static_cast<uint8_t>(FeatureInfo::FatPilarLime));
static_assert(landgen::formations::k_Pillar2Lime == static_cast<uint8_t>(FeatureInfo::Pilar2Lime));
static_assert(landgen::formations::k_Pillar3Lime == static_cast<uint8_t>(FeatureInfo::Pilar3Lime));
static_assert(static_cast<int>(landgen::features::Tree::Copse) == static_cast<int>(TreeInfo::Copse));
static_assert(landgen::shrines::k_AztecStatueFeature == static_cast<uint8_t>(FeatureInfo::AztcStatue));
static_assert(landgen::shrines::k_AztecSunTempleFeature == static_cast<uint8_t>(FeatureInfo::AztcSuntemple));
static_assert(landgen::shrines::k_EgyptianNeedleFeature == static_cast<uint8_t>(FeatureInfo::EgptNeedle));
static_assert(landgen::shrines::k_TibetanLargePillarFeature == static_cast<uint8_t>(FeatureInfo::TibtLargePiller));

/// Puts the trees, rocks, mists and rivers of a generated land on the land, as the land script of a land of the story does
void PlaceGeneratedThings(const landgen::GeneratedLand& land)
{
	constexpr float k_MetresPerCorner = 10.0f;
	const auto& terrain = Locator::terrainSystem::value();
	const auto onLand = [&terrain](float x, float z) { return glm::vec3(x, terrain.GetHeightAt({x, z}), z); };
	// Each forest is made at its first tree before its trees, as a land script of the story makes a forest
	std::unordered_set<uint32_t> forests;
	if (Locator::forestSystem::has_value())
	{
		auto& forestSystem = Locator::forestSystem::value();
		for (const auto& forest : land.forests)
		{
			forests.insert(forestSystem.MakeLandForest(forest.id, onLand(forest.x, forest.z), entt::null, false));
		}
	}
	for (const auto& feature : land.features)
	{
		const auto position = onLand(feature.x, feature.z);
		if (feature.kind == landgen::features::Kind::Tree)
		{
			// A tree of the scenery, in its forest or in no forest, as the trees of the land scripts of the story are
			const auto forest = forests.contains(feature.forest) ? feature.forest : 0;
			archetypes::TreeArchetype::Create(forest, position, static_cast<TreeInfo>(feature.type), true, feature.angle,
			                                  feature.maxSize, feature.size);
		}
		else if (feature.kind == landgen::features::Kind::BigForest)
		{
			// A big forest makes its own forest, as a big forest of a land script of the story does
			archetypes::BigForestArchetype::Create(position, static_cast<BigForestInfo>(feature.type), 0, feature.angle,
			                                       feature.size);
		}
		else if (feature.kind == landgen::features::Kind::Feature)
		{
			const auto made = archetypes::FeatureArchetype::Create(position, static_cast<FeatureInfo>(feature.type),
			                                                       feature.angle, feature.size);
			// The generator marks a feature indestructible as a land script does, such as a crater of the fifth land
			if (feature.indestructible)
			{
				Locator::entitiesRegistry::value().AssignOrReplace<components::Indestructible>(made);
			}
		}
		else if (feature.kind == landgen::features::Kind::DeadTree)
		{
			// A standing dead tree has the size of its model and a full life, as CREATE_DEAD_TREE of a land script makes it
			const auto deadTree = archetypes::DeadTreeArchetype::Create(position, static_cast<TreeInfo>(feature.type),
			                                                            feature.xAngle, feature.angle, feature.zAngle, 1.0f);
			world_objects::SetLife(deadTree, 1.0f);
		}
		else if (feature.kind == landgen::features::Kind::Mobile)
		{
			// A mushroom or a toadstool is a loose object of its row, as a loose object of a land script of the story is
			const auto type = static_cast<MobileObjectInfo>(feature.type);
			const auto kind = ecs::mobile_object_record::FromRow(Locator::infoConstants::value(), static_cast<int32_t>(type))
			                      .value_or(components::MobileObject {.type = type});
			archetypes::MobileObjectArchetype::Create(position, kind, feature.angle, feature.size);
		}
		else
		{
			// A rock leans and stands at a height above the land, as a rock of a land script of the story does
			archetypes::MobileStaticArchetype::Create(position, static_cast<MobileStaticInfo>(feature.type), feature.altitude,
			                                          feature.xAngle, feature.angle, feature.zAngle, feature.size);
		}
	}

	// Each lantern beside a path is a street lantern or a country lantern, as a land script of the story makes it
	for (const auto& lantern : land.lanterns)
	{
		const auto kind = lantern.kind == landgen::paths::LanternKind::Street ? MobileStaticInfo::StreetLantern
		                                                                      : MobileStaticInfo::CountryLantern;
		archetypes::StreetLanternArchetype::Create(onLand(lantern.x, lantern.z), kind);
	}

	// Each puff of mist or smoke of a cursed place is a mist of the land, as a land script makes it
	for (const auto& mist : land.mists)
	{
		archetypes::MistArchetype::Create(glm::vec3(mist.x, 0.0f, mist.z), mist.altitude, mist.colour, mist.size,
		                                  mist.edgeShrink);
	}

	// Each river is a stream of the game, which lets the sea show through the land along its points
	auto& registry = Locator::entitiesRegistry::value();
	auto& context = registry.Context();
	components::Stream::Id id = 0;
	for (const auto& river : land.rivers)
	{
		while (context.streams.contains(id))
		{
			++id;
		}
		const auto entity = registry.Create();
		auto& stream = registry.Assign<components::Stream>(entity, id);
		context.streams.insert({id, entity});
		for (const auto& point : river.points)
		{
			stream.points.push_back(onLand(point.x * k_MetresPerCorner, point.z * k_MetresPerCorner));
			if (stream.points.size() >= 2)
			{
				archetypes::StreamSegmentArchetype::Create(stream.points[stream.points.size() - 2], stream.points.back());
			}
		}
	}
}

/// The door of a building that a land script makes at its full size, in metres, as the building gives it when it
/// stands: the place, plus the door of its model turned by the turn of the line. No value for a name that the game does
/// not know, or for a model with no door.
std::optional<glm::vec2> GeneratedDoorOf(std::string_view building, glm::vec2 place, int32_t rotation)
{
	const auto type = GAbodeInfo::Find(std::string(building));
	if (type == AbodeInfo::None || !Locator::infoConstants::has_value() || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value().abode.at(static_cast<size_t>(type));
	const auto model = resources::HashIdentifier(info.meshId);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(model))
	{
		return std::nullopt;
	}
	const auto& door = meshes.Handle(model)->GetDoorPos();
	if (!door.has_value())
	{
		return std::nullopt;
	}
	// The same sums as the building that stands: the turn and the size of the line in thousandths
	constexpr int32_t k_FullSize = 1000;
	const glm::mat3 turn(portable_math::EulerAngleY(-(static_cast<float>(rotation) * 0.001f)));
	const glm::vec3 scale(static_cast<float>(k_FullSize) * 0.001f);
	return glm::xz(glm::vec3(place.x, 0.0f, place.y) + turn * (scale * *door));
}
} // namespace

bool LandSystem::LoadGeneratedLand(const generated_land::Choices& choices)
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	// A land loads on the main thread, because the end of the load draws the first frame. A turn on another thread, such
	// as a testbed scenario, waits while the main thread loads the land.
	if (InTurnOnOtherThread())
	{
		return CallOnMainThread(MainThreadApi::Renderer, [this, &choices] { return LoadGeneratedLand(choices); });
	}
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "LandSystem::LoadGeneratedLand");
	const InspectorLoading loading("generated land");
	const auto parts = generated_land::ReadStoryParts(Locator::filesystem::value());
	if (!parts.has_value())
	{
		return false;
	}
	// No script runs on a generated land, as on the testbed
	if (Locator::vm::has_value())
	{
		Locator::vm::value().StopAllTasks();
	}
	View().BeginLoadingScreen(loading::LoadingClock::Mode::Tips);
	// A land for more than one player plays as a skirmish. A network game fills the slots with no human, as on a
	// skirmish land.
	const auto playerStart = generated_land::PlayerStartOf(
	    choices.players, Locator::time::value().IsNetworkGame() || _humansFromSession, _allComputerGods);
	PrepareNewLand(playerStart.change);
	Locator::entitiesRegistry::value().Context().skirmish = playerStart.skirmish;
	_landPath = generated_land::PathOf(choices);
	// The generator makes the land, so it has no landscape file
	_landscapePath.clear();
	View().ShowLoadingFrame();
	const auto land = landgen::Generate(generated_land::SettingsOf(choices));
	for (const auto& time : land.times)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Generated land {}: {} took {:.1f} ms", choices.seed, time.stage,
		                   time.milliseconds);
	}
	// The hashes let two computers find the first part of the land that is not the same
	const auto hashes = landgen::HashesOf(land);
	_generatedLandHash = std::pair(_landPath, hashes.All());
	SPDLOG_LOGGER_INFO(spdlog::get("game"),
	                   "Generated land {}: hash {} (heights {:016x}, cells {:016x}, water {:016x}, features {:016x}, cursed "
	                   "{:016x}, towns {:016x}, paths {:016x})",
	                   _landPath.generic_string(), generated_land::HashText(hashes.All()), hashes.heights, hashes.cells,
	                   hashes.water, hashes.features, hashes.cursed, hashes.towns, hashes.paths);
	InitializeLevel(generated_land::Build(land, *parts));
	SetUpLandscape();
	View().ShowLoadingFrame();
	PlaceGeneratedThings(land);
	// The temple and the first town of the player come from the lines of a land script, as on a land of the story
	// In a network game, the lines run as the map script of a network game. Thus they start no computer mind for a god
	// that a human plays.
	_runsNetworkMapScript = _humansFromSession;
	try
	{
		lhscriptx::Script script;
		script.Load(generated_land::SettlementScript(land.settlement, land.otherPlayers, GeneratedDoorOf));
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Error in the script of the town of generated land {}: {}", choices.seed,
		                    e.what());
	}
	_runsNetworkMapScript = false;
	// As on a land: the land is laid out. A generated land has no footpath file.
	LayOutLand(std::nullopt, playerStart.slotsFilled ? std::optional<std::span<const PlayerNames>>(computer_player::k_SlotGods)
	                                                 : std::nullopt);
	// A new game starts the player as good or evil as their profile last kept them, once the land is set up
	if (land_change::RulesFor(playerStart.change).alignmentFromProfile)
	{
		StartPlayerAtProfileAlignment();
	}

	// The camera looks down over the start area from the south
	constexpr float k_MetresPerCorner = 10.0f;
	const glm::vec2 start {land.start.x * k_MetresPerCorner, land.start.z * k_MetresPerCorner};
	const auto ground = Locator::terrainSystem::value().GetHeightAt(start);
	Locator::camera::value()
	    .SetOrigin({start.x, ground + k_GeneratedCameraHeight, start.y - k_GeneratedCameraBack})
	    .SetFocus({start.x, ground, start.y});

	// When the temple did not fit, a source of influence over the start area gives the player the reach of a citadel, as
	// on the testbed
	auto& registry = Locator::entitiesRegistry::value();
	bool hasTemple = false;
	registry.Each<const components::Temple>(
	    [&hasTemple](const components::Temple& temple) { hasTemple = hasTemple || temple.owner == PlayerNames::PLAYER_ONE; });
	if (!hasTemple)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "Generated land {}: the temple did not fit on the start area", choices.seed);
		const auto influence = registry.Create();
		registry.Assign<components::Transform>(influence, glm::vec3(start.x, ground, start.y), glm::mat3(1.0f),
		                                       glm::vec3(1.0f));
		registry.Assign<components::InfluenceSource>(influence, PlayerNames::PLAYER_ONE, k_TestbedInfluenceRadius);
	}
	// A skirmish starts with the camera at the temple of the player, as on a skirmish land. The camera then flies to the
	// temple. A generated land gives no start place for the camera. A land for one player keeps the camera over its
	// start area.
	if (start_camera::StartsAtTemple(
	        {.change = playerStart.change, .networkGame = Locator::time::value().IsNetworkGame(), .scriptPlace = std::nullopt}))
	{
		View().StartCameraAtTemple();
	}
	View().EndLoadingScreen();

	// A skirmish starts: in the first turn the god of the player brings the creature that the profile keeps. The computer
	// gods start after it.
	StartNewLand(playerStart.change);
	return true;
}

std::optional<uint64_t> LandSystem::GeneratedLandHash() const
{
	// Another land that loaded after the generated land has no hash
	if (!_generatedLandHash.has_value() || _generatedLandHash->first != _landPath)
	{
		return std::nullopt;
	}
	return _generatedLandHash->second;
}

bool LandSystem::LoadGodsRingMap()
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	// The village of each slot comes from a land of the game for network play, which the player has. The game makes the
	// map's file from it, and loads the file as a player loads the file from the lobby.
	const auto file = gods_ring_map_file::MakeFromGameFolder(Locator::filesystem::value());
	return file.has_value() && LoadGodsRingMapFile(*file);
}

bool LandSystem::LoadGodsRingMapFile(std::span<const uint8_t> file)
{
	// A turn that waits to continue ends in the land that it started in
	FinishSplitTurn();
	// A land loads on the main thread, because the end of the load draws the first frame
	if (InTurnOnOtherThread())
	{
		return CallOnMainThread(MainThreadApi::Renderer, [this, file] { return LoadGodsRingMapFile(file); });
	}
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "LandSystem::LoadGodsRingMapFile");
	const InspectorLoading loading {std::string(gods_ring_map::k_File)};
	// The log names the map at each step of the load, as for a land. The web page reads the log, because no file of the
	// game folder tells it that this map loads.
	LoadTimer timer(fmt::format("land {}", gods_ring_map::k_File));
	auto parts = gods_ring_map_file::Read(file);
	if (!parts.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The file of the map for 32 gods does not read");
		return false;
	}
	timer.Step("map file");

	// No script of the story runs on the map, as on the testbed
	if (Locator::vm::has_value())
	{
		Locator::vm::value().StopAllTasks();
	}
	View().BeginLoadingScreen(loading::LoadingClock::Mode::Tips);
	PrepareNewLand(land_change::Kind::Testbed);
	_landPath = gods_ring_map::k_File;
	// The game builds this land too, so it has no landscape file
	_landscapePath.clear();
	View().ShowLoadingFrame();
	InitializeLevel(parts->land);
	SetUpLandscape();
	View().ShowLoadingFrame();

	const auto slots = gods_ring_map::LayOutSlots(gods_ring_land::k_MapMiddle);
	// The map has a god in each of its 32 slots (deviation 166). The land has the 8 players of a land; the gods after the
	// seventh get their players before the script, in the order of their numbers, as each slot of a land has its player.
	for (const auto& slot : slots)
	{
		if (slot.god.has_value() && !player_slots::IsLandPlayer(*slot.god))
		{
			Locator::playerSystem::value().EnsurePlayer(*slot.god);
		}
	}
	try
	{
		lhscriptx::Script script;
		script.Load(parts->script, [this]() { View().ShowLoadingFrame(); });
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Error in the script of the map for 32 gods: {}", e.what());
	}
	timer.Step("map script");
	std::vector<PlayerNames> gods;
	for (const auto& slot : slots)
	{
		if (slot.god.has_value())
		{
			gods.push_back(*slot.god);
		}
	}
	// As on a land: the land is laid out, then the slots fill. The map has no footpath file.
	LayOutLand(std::nullopt, std::span<const PlayerNames>(gods));
	View().MakeSymbolSheet();

	// The camera looks at the first slot's village from beyond its citadel
	const auto& first = slots.front();
	const glm::vec2 outward {std::cos(first.outward), std::sin(first.outward)};
	const auto& land = Locator::terrainSystem::value();
	const auto eye = first.citadel + (outward * gods_ring_map::k_StartCameraBack);
	const auto focus = first.citadel - (outward * gods_ring_map::k_StartCameraAhead);
	Locator::camera::value()
	    .SetOrigin({eye.x, land.GetHeightAt(eye) + gods_ring_map::k_StartCameraHeight, eye.y})
	    .SetFocus({focus.x, land.GetHeightAt(focus), focus.y});
	// A network game on the map starts with the camera at the player's temple, as on every land of a network game
	if (Locator::time::value().IsNetworkGame())
	{
		View().StartCameraAtTemple();
	}
	View().EndLoadingScreen();
	StartNewLand(land_change::Kind::Testbed);
	timer.Step("start");
	return true;
}

void LandSystem::LayOutLand(const std::optional<std::filesystem::path>& footpathsOf,
                            std::optional<std::span<const PlayerNames>> slotGods)
{
	for (const auto step : land_laid_out::k_Order)
	{
		switch (step)
		{
		case land_laid_out::Step::PlaceThings:
			// The game puts each thing on the map as the script makes it: the things go into their map cells now
			Locator::entitiesMap::value().Sync();
			break;
		case land_laid_out::Step::FootpathObstacles:
			// No footpath goes round the things in the map cells
			if (Locator::footpathSystem::has_value())
			{
				Locator::footpathSystem::value().ProcessObstacleChanges();
			}
			break;
		case land_laid_out::Step::ScenicForests:
			if (Locator::forestSystem::has_value())
			{
				Locator::forestSystem::value().MakeScenicForests();
			}
			break;
		case land_laid_out::Step::ForestsToTowns:
			if (Locator::forestSystem::has_value())
			{
				Locator::forestSystem::value().AssignForestsToTowns();
			}
			break;
		case land_laid_out::Step::WorshipSites:
			if (Locator::worshipSiteSystem::has_value())
			{
				Locator::worshipSiteSystem::value().LandLaidOut();
			}
			break;
		case land_laid_out::Step::InfluencePower:
			if (Locator::influenceSystem::has_value())
			{
				Locator::influenceSystem::value().LandLaidOut();
			}
			break;
		case land_laid_out::Step::FootpathFile:
			if (footpathsOf.has_value())
			{
				LoadFootpathFile(*footpathsOf);
			}
			break;
		case land_laid_out::Step::FillSlots:
			if (slotGods.has_value())
			{
				FillSlotsOfNetworkLand(*slotGods);
			}
			break;
		}
	}
}

void LandSystem::LoadFootpathFile(const std::filesystem::path& landPath)
{
	// Each released map comes with an optional .fot file which contains the footpath information for the map
	auto& fileSystem = Locator::filesystem::value();
	const auto stem = string_utils::LowerCase(landPath.stem().generic_string());
	const auto fotPath = fileSystem.GetPath<filesystem::Path::Landscape>() / fmt::format("{}.fot", stem);
	if (fileSystem.Exists(fotPath))
	{
		FotFile fotFile;
		fotFile.Load(fotPath);
	}
	else
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The map at {} does not come with a footpath file. Expected {}",
		                   landPath.generic_string(), fotPath.generic_string());
	}
}

void LandSystem::FillSlotsOfNetworkLand(std::span<const PlayerNames> gods)
{
	if (!Locator::computerPlayerSystem::has_value() || !Locator::playerSystem::has_value())
	{
		return;
	}
	auto& minds = Locator::computerPlayerSystem::value();
	switch (developer_tools::EmptySlotFillOf(developer_tools::k_Built, _leaveSlotsEmpty, _allComputerGods, _humansFromSession))
	{
	case developer_tools::EmptySlotFill::LeaveEmpty:
		return;
	case developer_tools::EmptySlotFill::WaitForHumans:
		minds.WaitForHumans(_closedSlots);
		return;
	case developer_tools::EmptySlotFill::ComputerGods:
		break;
	}
	if (_allComputerGods)
	{
		// The AI soak: no human plays, so every god with a citadel gets a computer god as the land loads
		minds.FillEmptySlots(gods, {});
		return;
	}
	// On this computer alone, the local player is the one human
	const std::array humans {Locator::playerSystem::value().GetLocalPlayer()};
	minds.FillEmptySlots(gods, humans);
}

bool LandSystem::LoadSavedLand(const std::filesystem::path& landPath, const std::filesystem::path& landscape,
                               const std::function<bool()>& restore, SavedLandUse use)
{
	const InspectorLoading loading(landPath.filename().generic_string());
	LoadTimer timer(fmt::format("saved land {}", landPath.stem().string()));
	// A world state of the land that is open keeps the land: the landscape is the same, so only the altitudes that the
	// world changed go back. The world loads its own changes after. The load is short and shows no loading screen.
	const bool builtByGame = landPath == k_TestbedLandPath || gods_ring_map::IsThisMap(landPath.generic_string()) ||
	                         generated_land::ChoicesOf(landPath.generic_string()).has_value();
	const bool keepsLand = land_reuse::KeepsLand({
	    .worldState = use == SavedLandUse::WorldState,
	    .landLoaded = Locator::terrainSystem::has_value() && Locator::terrainSystem::value().IsLoaded(),
	    .openLand = _landPath,
	    .openLandscape = _landscapePath,
	    .savedLand = landPath,
	    .savedLandscape = landscape,
	    .builtByGame = builtByGame,
	});
	if (!keepsLand)
	{
		View().BeginLoadingScreen(loading::LoadingClock::Mode::Tips);
	}
	// The renderer keeps the picture of the sky's dome through the load, so the dome keeps how far it follows the sky.
	// Keep the dome before the start of the land, because the start can put the clock at noon and build the dome again.
	Locator::skyClockSystem::value().KeepShownDome();
	PrepareNewLand(land_change::Kind::SavedGame);
	// A load that fails gives the path of the open land back, so that the caller can start that land again
	const auto landBefore = std::exchange(_landPath, landPath);
	// The saved world gives the start place of the camera again. A save from an older version does not keep it, so the
	// land then has no start place. The name of the fly-by file stays, because the save does not keep it.
	_startCameraFocus.reset();
	_startCameraPlace.reset();
	timer.Step("reset");
	View().ShowLoadingFrame();
	try
	{
		if (keepsLand)
		{
			InitializeLevelOnOpenLand();
			SetUpLandscape();
		}
		// The testbed's flat land comes from no file: it is built again
		else if (landPath == k_TestbedLandPath)
		{
			_landscapePath.clear();
			InitializeLevel(flat_land::Build());
			SetUpLandscape();
		}
		else if (gods_ring_map::IsThisMap(landPath.generic_string()))
		{
			_landscapePath.clear();
			InitializeLevel(gods_ring_land::Build());
			SetUpLandscape();
		}
		// A generated land comes from no file: the generator makes it again from its seed
		else if (const auto choices = generated_land::ChoicesOf(landPath.generic_string()); choices.has_value())
		{
			const auto parts = generated_land::ReadStoryParts(Locator::filesystem::value());
			if (!parts.has_value())
			{
				throw std::runtime_error("The landscapes of a generated land are not in the game folder");
			}
			_landscapePath.clear();
			InitializeLevel(generated_land::Build(landgen::Generate(generated_land::SettingsOf(*choices)), *parts));
			SetUpLandscape();
		}
		else if (online_map_land::IsOnlineMap(landPath.generic_string()))
		{
			// The landscape of a land of a network game is in the land's own file, as when its script loaded it. A land
			// that the player got from the lobby is in the store, else the land is in the game folder.
			std::optional<std::vector<uint8_t>> kept;
			if (Locator::onlineMapStore::has_value())
			{
				kept = Locator::onlineMapStore::value().Read(landPath.filename().generic_string());
			}
			const auto data = kept.has_value() ? std::move(*kept) : Locator::filesystem::value().ReadAll(landPath);
			const auto file = onlinemap::Parse(std::as_bytes(std::span(data)));
			if (!file.has_value())
			{
				throw std::runtime_error("the land is not a land of a network game");
			}
			_mapLandscape = LandscapeBytes(*file);
			LoadLandscape(landscape);
			_mapLandscape.clear();
		}
		else
		{
			LoadLandscape(landscape);
		}
	}
	catch (const std::exception& e)
	{
		_mapLandscape.clear();
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The landscape {} of the saved game does not load: {}",
		                    landscape.generic_string(), e.what());
		_landPath = landBefore;
		View().EndLoadingScreen();
		return false;
	}
	timer.Step("landscape");

	// The saved world takes the place of every entity that the land made, the hand and the sky included. The players
	// that go with them are forgotten.
	auto& registry = Locator::entitiesRegistry::value();
	// A saved game sets the hour before the cycle. Thus the dome jumps to the sky of the hours of the open land.
	const auto turnHoursBefore = Locator::skyClockSystem::value().GetClock().GetVisualTimes();
	// The store of the ids starts again, so that it keeps only the saved entities and the places that they had at the
	// save. The entities that the world makes after the load then get the ids that they got after the save.
	registry.SetFreshIdsAtNextReset();
	registry.Reset();
	// The things that only the frames make go with the things of the land that they go with. The sky's clouds stay, as
	// the land laid them out when it loaded: a save does not keep the clouds.
	if (Locator::drawnRegistry::has_value())
	{
		archetypes::CloudArchetype::RemoveAllButTheSky(Locator::drawnRegistry::value());
	}
	Locator::playerSystem::value().RegisterPlayers();
	bool restored = false;
	try
	{
		restored = restore();
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The saved world does not load: {}", e.what());
	}
	if (!restored)
	{
		// The registry has no world that a frame can draw: not even a sky. The loading screen stays for the land that the
		// caller starts, because its end draws the first frames.
		registry.Reset();
		Locator::playerSystem::value().RegisterPlayers();
		Locator::skyClockSystem::value().FindAfterLoad();
		_landPath = landBefore;
		return false;
	}
	timer.Step("saved world");

	// The systems find their entities among the loaded ones, and the things go back into the map's cells. A world that
	// was saved with fewer players gets the players that it did not keep.
	Locator::playerSystem::value().RegisterPlayers();
	Locator::playerSystem::value().EnsureAllPlayers();
	Locator::handSystem::value().FindAfterLoad();
	Locator::skyClockSystem::value().FindAfterLoad();
	if (use == SavedLandUse::SavedGame)
	{
		Locator::skyClockSystem::value().ForceLoadedTime(turnHoursBefore);
	}
	Locator::cameraBookmarkSystem::value().FindAfterLoad();
	// The puzzle games of a saved game lose the state that a save does not keep. The world of a game server continues
	// as the server has it.
	if (use == SavedLandUse::SavedGame && Locator::puzzleGameSystem::has_value())
	{
		Locator::puzzleGameSystem::value().AfterLoad();
	}
	// A saved game keeps no slide of a puzzle totem
	if (use == SavedLandUse::SavedGame && Locator::puzzleTotemSystem::has_value())
	{
		Locator::puzzleTotemSystem::value().AfterLoad();
	}
	if (Locator::appleBarrelSystem::has_value())
	{
		Locator::appleBarrelSystem::value().FindAfterLoad();
	}
	if (Locator::dojoPlinthSystem::has_value())
	{
		Locator::dojoPlinthSystem::value().FindAfterLoad();
	}
	if (Locator::templeExteriorSystem::has_value())
	{
		Locator::templeExteriorSystem::value().FindAfterLoad();
	}
	if (Locator::entitiesMap::has_value())
	{
		Locator::entitiesMap::value().FileResidents();
	}
	// The game gives the glow of the work to each follower that its load finds
	villager_disciple::GlowFollowersAfterLoad();
	if (Locator::objectDrawListSystem::has_value())
	{
		Locator::objectDrawListSystem::value().Reset();
	}
	RemakeModelsAfterLoad();
	registry.SetDirty();
	timer.Step("found again");
	// Each load of a saved game starts a game. The world of a game server continues as the server has it.
	if (use == SavedLandUse::SavedGame)
	{
		// The player is as good or evil as their profile keeps them, not as the save keeps them. A network game does not
		// use the profile of this computer, so that each computer loads the same world. In the AI soak a computer god
		// plays the god of this computer, and that god keeps the alignment of the save.
		if (land_change::LoadTakesProfileAlignment(Locator::time::value().IsNetworkGame()) &&
		    profile_alignment::ProfilePlaysHere(_allComputerGods))
		{
			SetPlayerAlignmentFromProfile();
		}
		// The players' statistics note the alignments they start the loaded game at, and the towns on the land
		player_statistics::GameStarts(registry);
	}
	// Each load starts a game: the square of the player of this computer takes the symbol of the profile played now. The
	// save keeps no symbol.
	View().MakeSymbolSheet();
	View().ShowLoadingFrame();
	// The creatures' map of the land that the saved world brings stays: the start of the land makes the map from the towns
	// of now, but the saved world made it from the towns at the start. A save with no map gets the map of now.
	auto exploration = std::move(registry.Context().explorationMap);
	StartNewLand(land_change::Kind::SavedGame);
	if (exploration.has_value())
	{
		registry.Context().explorationMap = std::move(exploration);
	}
	// A loaded skirmish starts as a skirmish starts: in the first turn the god of the player tries to bring the creature
	// that the profile keeps. When the save kept the creature of the god, the god brings no second creature. The world
	// of a game server continues and brings no creature.
	if (use == SavedLandUse::SavedGame &&
	    land_change::LoadBringsProfileCreature(registry.Context().skirmish, Locator::time::value().IsNetworkGame()))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "A saved skirmish loads: the god of the player tries to bring the creature again");
		Locator::playerCommandSystem::value().SetPlayersCreatureDue(true);
	}
	timer.Step("start");
	if (keepsLand)
	{
		View().EndLoadWithoutScreen();
	}
	else
	{
		View().EndLoadingScreen();
	}
	timer.Step("first frames");
	return true;
}

void LandSystem::RemakeModelsAfterLoad()
{
	// The game made some models while it played: the worship sites' with their temple's skin, the
	// broken buildings' and the models of things in high detail. A load in a game that did not make them makes them again.
	if (Locator::worshipSiteSystem::has_value())
	{
		Locator::worshipSiteSystem::value().RemakeModelsAfterLoad();
	}
	if (Locator::buildingDamageSystem::has_value())
	{
		Locator::buildingDamageSystem::value().RemakeModelsAfterLoad();
	}
	if (Locator::highDetailSystem::has_value())
	{
		Locator::highDetailSystem::value().RemakeModelsAfterLoad();
	}
	// The log tells of the models that are still not there, so that the code that makes each one can make it again too
	const auto& meshes = Locator::resources::value().GetMeshes();
	size_t missing = 0;
	entt::id_type first = 0;
	Locator::entitiesRegistry::value().Each<const components::Mesh>([&](const components::Mesh& mesh) {
		if (!meshes.Contains(mesh.id))
		{
			first = missing == 0 ? mesh.id : first;
			++missing;
		}
	});
	if (missing > 0)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "After the load, {} things have a model that is not there, the first {}",
		                   missing, first);
	}
}

void LandSystem::PrepareNewLand(land_change::Kind change)
{
	++_landLoads;
	_networkLand.StartLand(Locator::time::value().IsNetworkGame());
	const bool toTestbed = change == land_change::Kind::Testbed;
	const auto rules = land_change::RulesFor(change);
	// The resets below give the entities, the reactions and the particle rules the ids of a new program. Thus two loads
	// of a testbed scenario in one program make the same world, with the same ids, as a load in a new program. The count
	// of the synced draws also starts again, as the checksum of each turn mixes it. The C runtime's numbers start again
	// from the seed of a new program, so that the flicker of the lights and the clouds also start as in a new program.
	if (rules.freshIds)
	{
		Locator::entitiesRegistry::value().SetFreshIdsAtNextReset();
		// The clock of the sky starts at noon again, as on the first land of a new program
		Locator::skyClockSystem::value().ForgetLandClock();
		if (Locator::gameRandom::has_value())
		{
			Locator::gameRandom::value().SetSyncedDraws(0);
			Locator::gameRandom::value().CrtSrand(1);
		}
		if (Locator::particleRuleSystem::has_value())
		{
			Locator::particleRuleSystem::value().SetFreshIdsAtNextReset();
		}
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().SetFreshIdsAtNextReset();
		}
	}
	// The start-of-game question is about the land that goes now. Close the question with no answer. Then release the
	// pause that the question holds. If the question stays open, the hand stays hidden on the next land. A new game
	// asks the question again.
	if (View().WithdrawSkipBox())
	{
		Locator::time::value().SetPaused(false);
	}
	View().CloseMenuForNewLand();
	// A land that goes while the player is in the temple closes it first, so that nothing of its rooms, such as the
	// creature's room's flames and smoke, keeps entities of the land after they have gone. The start of a game and a
	// load also make a new temple.
	if (Locator::temple::has_value())
	{
		Locator::temple::value().CloseForNewLand(rules.newTemple);
	}
	// The creature room shows the creature again on each land, until a script of the land tells it not to. A load then
	// takes the switch of the save.
	if (Locator::creatureCaveSystem::has_value())
	{
		Locator::creatureCaveSystem::value().Reset();
	}
	// The player's creature is kept with its mind and body before anything of the land goes, for a later land's script
	// to load it again, a new game's included: it is the creature the profile keeps. The players keep what is theirs
	// rather than the land's, such as their alignment, from one land to the next of a game; a new game makes them
	// afresh. Nothing is carried onto the testbed or off it: its creatures never replace the player's own kept creature,
	// and its players start afresh each time, with none of the last scenario's alignment, miracles or statistics.
	const bool carryOver = !toTestbed && _landPath != k_TestbedLandPath;
	if (Locator::creatureCarryOverSystem::has_value())
	{
		if (carryOver)
		{
			Locator::creatureCarryOverSystem::value().KeepPlayersCreature();
		}
		Locator::creatureCarryOverSystem::value().Reset();
		// The land to come keeps the player's creature in their files as it lives, but for the testbed
		Locator::creatureCarryOverSystem::value().SetLandKeepsCreatures(!toTestbed);
		// A new game is played as the profile picked now: the profile picked during the last game took over only now,
		// once that game's creature was kept for the profile it was played as
		if (rules.gameStarts)
		{
			Locator::creatureCarryOverSystem::value().StartGame();
		}
	}
	// As a game starts, the real-world weather asks the lobby for the weather of today, when the player turned it on
	if (rules.gameStarts && !toTestbed && Locator::realWeatherSystem::has_value())
	{
		ecs::RealWeatherLand land;
		Locator::realWeatherSystem::value().StartGame(land);
	}
	if (Locator::playerSystem::has_value())
	{
		if (carryOver && rules.playersCarried)
		{
			Locator::playerSystem::value().KeepForNextLand();
		}
		else
		{
			Locator::playerSystem::value().ForgetKept();
		}
	}
	// The reward table of the fireflies keeps its running totals from land to land. Nothing comes onto the testbed, so
	// its table starts empty, as on a computer that loaded no land before.
	if (toTestbed && Locator::fireflySystem::has_value())
	{
		Locator::fireflySystem::value().ForgetRewards();
	}
	// The players' hearts beat on from land to land; a new game starts them calm
	if (Locator::heartbeatSystem::has_value())
	{
		if (carryOver && rules.heartbeatsCarried)
		{
			Locator::heartbeatSystem::value().KeepForNextLand();
		}
		else
		{
			Locator::heartbeatSystem::value().ForgetKept();
		}
	}
	// The last land's scripts forget what they held: the land's objects go with it before anything could be let go back
	// into the game
	if (Locator::scriptObjects::has_value())
	{
		Locator::scriptObjects::value().ClearForNewLand();
	}
	// A new land has no weather of the last one
	if (Locator::weatherSystem::has_value())
	{
		Locator::weatherSystem::value().Reset();
		Locator::snowSystem::value().Reset();
	}
	if (Locator::waterRingSystem::has_value())
	{
		Locator::waterRingSystem::value().Reset();
	}
	// The game reads the switch of the Soccer Add-On each time that a game starts. The settings file of the computer
	// or the developer switch turns it on.
	if (Locator::footballSystem::has_value())
	{
		const bool setting = Locator::computerSettingsSystem::has_value() &&
		                     Locator::computerSettingsSystem::value().GetSettings().footballAddOn.value_or(false);
		Locator::footballSystem::value().StartGame(Locator::config::value().footballAddOn || setting,
		                                           Locator::time::value().IsNetworkGame());
	}
	// The scripts' hold on the screen goes on through the story's change of land: a fade to black made on the last land
	// stays black while the next loads, for that land's scripts to fade in. It goes when the scripts start again
	if (!rules.scriptScreenKept)
	{
		Locator::cinematicDirectorSystem::value().Reset();
	}
	// The scripts start again on each change of land but the story's. Then the advisors stop their cheer of the turn of
	// the camera, also when a script did not stop it. On the story's change of land, the cheer continues.
	if (!rules.scriptScreenKept && Locator::turnCheerSystem::has_value())
	{
		Locator::turnCheerSystem::value().Stop();
	}
	// The opening's light and hand go
	Locator::introSystem::value().ReleaseAll();
	// Nor the explorers' boat
	Locator::boatLaunchSystem::value().Stop();
	// Nor does any script keep the camera, the game's speed, the countdown timer or the dialogue. A computer with no
	// camera also resets the rest, so that every computer has the same world.
	auto& scriptControl = Locator::scriptControlSystem::value();
	if (Locator::camera::has_value())
	{
		if (const auto owner = scriptControl.GetCameraOwner(); owner != 0)
		{
			scriptControl.EndCameraControl(Locator::camera::value(), owner);
		}
		// Each land starts with a new camera, which keeps its eye above the land
		Locator::camera::value().SetEyeMayGoBelowLand(false);
		// The editor gives back the player's camera model first, so that the new model below replaces that model
		if (Locator::editorSystem::has_value() &&
		    Locator::editorSystem::value().GetCameraMode() != ecs::systems::EditorSystemInterface::CameraMode::Free)
		{
			Locator::editorSystem::value().SetCameraMode(ecs::systems::EditorSystemInterface::CameraMode::Free);
		}
		// Each land gives the camera a new world model, as the game does: the model forgets its glides, its flight and
		// any view that followed a thing. The camera stays where it is, for the land to put it. The testbed starts the
		// whole camera as a new program does, so that a load in a running program moves the camera and the hand as the
		// first load of a new program does.
		if (rules.cameraAfresh)
		{
			Locator::camera::value().StartAfresh(glm::zero<glm::vec3>());
		}
		else
		{
			auto& camera = Locator::camera::value();
			std::ignore = camera.SetModel(std::make_unique<DefaultWorldCameraModel>(camera.GetOrigin(), camera.GetFocus()));
		}
	}
	// The testbed's hands get the ids of the last load's hands, so the reports cannot see a new hand there. Thus the
	// reports of the hand and the view also start again as in a new program.
	if (rules.cameraAfresh)
	{
		if (auto* reporter = Locator::handSystem::value().GetOwnReporter(); reporter != nullptr)
		{
			*reporter = hand_report::OwnReporter {};
		}
		if (Locator::ownReportSystem::has_value())
		{
			Locator::ownReportSystem::value().StartAfresh();
		}
	}
	scriptControl.Reset();
	Locator::dialogueControlSystem::value().Reset();
	// The camera's bookmarks a script put away come back (a land's first load makes them anew)
	if (Locator::cameraBookmarkSystem::has_value())
	{
		Locator::cameraBookmarkSystem::value().SetEnabled(true);
	}
	// The advisors carry on through the story's change of land, out or on their way home as they were. The land menu
	// starting the scripts again sends them home, and a new game starts them at home, out of sight
	if (Locator::advisorSystem::has_value())
	{
		switch (rules.advisors)
		{
		case land_change::Advisors::CarryOn:
			break;
		case land_change::Advisors::SentHome:
			SendAdvisorsHome(false);
			break;
		case land_change::Advisors::Afresh:
			Locator::advisorSystem::value().Reset();
			break;
		}
	}
	// The help's texts stay through the story's change of land, still to be read: the game's turns start again from
	// nothing on the next land, so a text timed by turns reads as read only once they pass its end on the last land, and
	// is clicked away only once they pass when it came. Its voices stop with every other sound. When the scripts start
	// again, the texts go with them
	if (rules.helpTextsKept)
	{
		Locator::helpTextSystem::value().StopVoices();
	}
	else
	{
		Locator::helpTextSystem::value().Reset();
	}
	Locator::guidanceSystem::value().Reset();
	Locator::cameraHelpSystem::value().Get().ResetForNewLand();
	// The help's clock, which times what the player did, starts again at 0 with the land. The counts stay.
	if (Locator::helpProfileSystem::has_value())
	{
		Locator::helpProfileSystem::value().Get().ResetClock();
	}
	// Nor do the camera's places to keep out of, its fence or its height limits
	if (Locator::cameraZoneSystem::has_value())
	{
		Locator::cameraZoneSystem::value().Reset();
	}
	// The turns of a new land start from zero, and so does the turn of the last autosave
	if (Locator::saveGameSystem::has_value())
	{
		Locator::saveGameSystem::value().NewLand();
	}
	Locator::influenceSystem::value().Reset();
	// Nor a scare of its fish. The creatures' footprints stay and fade on the new land, as in the game.
	Locator::fishFarmSystem::value().Reset();
	// Nor its miracles, nor their particle effects, nor its fires
	Locator::magicSystem::value().Reset();
	Locator::miracleFxSystem::value().Reset();
	Locator::fireSystem::value().Reset();
	// Nor the beat of its scrolls
	Locator::scriptHighlightSystem::value().Reset();
	// A new game starts with no tips read. The tips stay through the other changes of land.
	if (rules.gameStarts || toTestbed)
	{
		Locator::scriptHighlightSystem::value().ForgetTipsRead();
	}
	Locator::tipBubbleSystem::value().Reset();
	if (Locator::chatSystem::has_value())
	{
		Locator::chatSystem::value().Reset();
	}
	Locator::handDemoSystem::value().Reset();
	// The blocks of commands that went before the change do nothing on the new land. The open block can stay for the
	// first turn of the new land, as in the game. No creature of a skirmish is due.
	auto& commands = Locator::playerCommandSystem::value();
	const auto waiting = commands.GetWaiting();
	commands.Reset();
	switch (rules.commands)
	{
	case land_change::Commands::Removed:
		break;
	case land_change::Commands::OpenBlockStays:
		commands.PutBackWaiting(player_commands::KeptByLandChange(waiting));
		break;
	case land_change::Commands::OpenBlockSent:
		commands.PutBackWaiting(player_commands::KeptByLoad(waiting));
		break;
	}
	commands.SetPlayersCreatureDue(false);
	Locator::creatureFightSystem::value().Reset();
	// The new land's temples get their own leash posts
	if (Locator::leashSystem::has_value())
	{
		Locator::leashSystem::value().Reset();
	}
	Locator::explosionSystem::value().Reset();
	if (Locator::floatingNumberSystem::has_value())
	{
		Locator::floatingNumberSystem::value().Reset();
	}
	Locator::magicSystem::value().SetIgnoreInfluence(false);
	Locator::animalSystem::value().Reset();
	if (Locator::appleBarrelSystem::has_value())
	{
		Locator::appleBarrelSystem::value().Reset();
	}
	if (Locator::dojoPlinthSystem::has_value())
	{
		Locator::dojoPlinthSystem::value().Reset();
	}
	Locator::magicShieldSystem::value().Reset();
	Locator::forestSystem::value().Reset();
	// Nor its fireflies, nor what they give
	Locator::fireflySystem::value().Reset();
	Locator::reactionSystem::value().Reset();
	Locator::teleportSystem::value().Reset();
	Locator::gestureEvents::value().Reset();
	Locator::particleRuleSystem::value().Reset();
	// The effects that the turns and the scripts ask for take numbers from the first again, on every computer
	if (Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Reset();
	}
	// Nor its bodies in the physics
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().ResetSimulation();
	}
	// Nor its drops, dust, smoke and motes
	if (Locator::liquidParticleSystem::has_value())
	{
		Locator::liquidParticleSystem::value().Clear();
	}
	// Nor its broken buildings and their pieces
	if (Locator::buildingDamageSystem::has_value())
	{
		Locator::buildingDamageSystem::value().Reset();
	}
	// Nor anything in the hand
	if (Locator::handGrabSystem::has_value())
	{
		Locator::handGrabSystem::value().Reset();
	}
	// Nor the logs of the animations of its creatures, which the next land's creatures do not continue
	if (Locator::creatureAnimationLog::has_value())
	{
		Locator::creatureAnimationLog::value().Clear();
	}
	// Nor the transcripts of the fights of its creatures (the inspector's record). A fight that a folder keeps stays in
	// its file.
	if (Locator::fightTranscript::has_value())
	{
		Locator::fightTranscript::value().Clear();
	}
	// Nor the meshes made for its temples. A saved game keeps them, because the save can bring the same temples again.
	if (change != land_change::Kind::SavedGame && Locator::templeExteriorSystem::has_value())
	{
		Locator::templeExteriorSystem::value().ForgetLand();
	}

	// Every sound stops as the land goes, however it changes: the music at once, without fading, the atmosphere, and
	// every sound and voice still playing. They go before their entities do, which would leave them playing on
	if (Locator::sounds::has_value())
	{
		Locator::sounds::value().StopAllSounds();
	}

	// The sky goes on as it was: it is kept while every entity goes, and made again after
	Locator::skyClockSystem::value().KeepForNextLand();
	// The hand keeps its look of alignment while the game continues, because the game keeps its one hand from land to
	// land. A new game and a load make a new hand, which starts neutral.
	if (carryOver && rules.handLookCarried)
	{
		Locator::handSystem::value().KeepLooksForNextLand();
	}
	else
	{
		Locator::handSystem::value().ForgetKeptLooks();
	}
	// The turns go back to 0 as the land clears, before the script of the next land starts. Thus the buildings that the
	// script makes are not made in play, and they get no path from their storage pit, as on the first land of a game.
	Locator::time::value().RestartTurns();
	// Reset everything. Deletes all entities and their components, and the things that only the frames make
	Locator::entitiesRegistry::value().Reset();
	if (Locator::drawnRegistry::has_value())
	{
		Locator::drawnRegistry::value().Reset();
	}
	// The new land makes the draw list again on its first frame only. Thus reset the draw list after the entities go:
	// a thing that the hand held asks for two frames when it goes.
	if (Locator::objectDrawListSystem::has_value())
	{
		Locator::objectDrawListSystem::value().Reset();
	}
	Locator::skyClockSystem::value().Initialize();
	// TODO(#661): split entities that are permanent from map entities and move hand and camera to init
	// We need a hand for the player
	Locator::handSystem::value().Initialize();

	// create our camera
	auto& config = Locator::config::value();
	const auto aspect = Locator::windowing::has_value() ? Locator::windowing::value().GetAspectRatio() : 1.0f;
	Locator::camera::value().SetProjectionMatrixPerspective(config.cameraXFov, aspect, config.cameraNearClip);
}

void LandSystem::StartPlayerAtProfileAlignment()
{
	if (!Locator::playerProfileSystem::has_value() || !Locator::playerSystem::has_value())
	{
		return;
	}
	// A network game does not use the profile of this computer, so that each computer starts the same world. Each god
	// of a network game starts at the alignment that its player sent with the start, at the first turn.
	if (profile_alignment::StartsFromOwnProfile(Locator::time::value().IsNetworkGame()))
	{
		SetPlayerAlignmentFromProfile();
	}
	// The players' statistics note the alignments they start the game at, and the towns on the land
	player_statistics::GameStarts(Locator::entitiesRegistry::value());
}

void LandSystem::SetPlayerAlignmentFromProfile()
{
	if (!Locator::playerProfileSystem::has_value() || !Locator::playerSystem::has_value())
	{
		return;
	}
	const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
	const auto alignment = profile_alignment::Starting(profile.has_value() ? profile->alignment : 0.0);
	Locator::alignmentSystem::value().SetPlayerAlignment(Locator::playerSystem::value().GetLocalPlayer(), alignment);
}

void LandSystem::KeepAlignmentInProfile()
{
	// The player's alignment is kept with their profile every so often as they play, never the testbed's. A generated
	// land for one player loads as the testbed, so it does not change the profile. A land of a network game never
	// changes the profile, also after the player left the network game.
	_networkLand.See(Locator::time::value().IsNetworkGame());
	if (_landPath.empty() || _landPath == k_TestbedLandPath || !Locator::playerProfileSystem::has_value() ||
	    !Locator::playerSystem::has_value() || !profile_alignment::KeptInOwnProfile(_networkLand.Is()) ||
	    !profile_alignment::ProfilePlaysHere(_allComputerGods))
	{
		return;
	}
	auto& players = Locator::playerSystem::value();
	if (players.KeepAlignmentAt(Locator::time::value().GetTurn()) &&
	    generated_land::KeepsProfileAlignment(_landPath.generic_string()))
	{
		Locator::playerProfileSystem::value().SetCurrentAlignment(
		    Locator::alignmentSystem::value().GetPlayerAlignment(players.GetLocalPlayer()));
	}
}

void LandSystem::StartNewLand(land_change::Kind change)
{
	// A turn of the last land that waited to continue does not continue in the new land
	if (std::exchange(_splitTurn, std::nullopt).has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "A new land starts while a turn of the last land waits to continue");
	}
	_splitView = nullptr;
	// With the land and its towns ready, the creatures' map of the land gets its regions
	creature_exploration_land::MakeMap();
	_lastGameLoopTime = machine_clock::Ticks();
	_turnDeltaTime = std::chrono::steady_clock::duration::zero();
	auto& clock = Locator::time::value();
	if (land_change::RulesFor(change).gameClockRunsOn)
	{
		// The story's next land counts its turns from 0 again, but the game's clock runs on through the change at the
		// speed it had. The clock is then far ahead of the new turns, and the next turn gives that time up as it does
		// whenever the game falls more than two seconds behind
		clock.RestartTurns();
	}
	else
	{
		// The game starts running, at the normal speed, as Black & White does
		clock.StartGameClock(false);
		clock.SetSpeed(1.0f / k_NormalTurnDurationMultiplier);
	}
	// A new land starts with no music of the scripts
	if (Locator::scriptMusicSystem::has_value())
	{
		Locator::scriptMusicSystem::value().Reset();
	}
	// The things of the last land went, and the sound of the waterfall or the ark with them. The new land has no print of
	// the dinosaur.
	if (Locator::designedWaterfallSystem::has_value())
	{
		Locator::designedWaterfallSystem::value().Reset();
	}
	View().StartLandAudio();
	// A skirmish starts: in the first turn the god of the player brings the creature that the profile keeps. The commands
	// of that turn come first, and the computer gods start after it.
	if (land_change::RulesFor(change).profileCreatureBrought && !clock.IsNetworkGame())
	{
		Locator::playerCommandSystem::value().SetPlayersCreatureDue(true);
	}
}

void LandSystem::LoadLandscape(const std::filesystem::path& path)
{
	// The script of a land of a network game loads the landscape that the land's file holds
	if (!_mapLandscape.empty() && online_map_land::IsOwnLandscape(_landPath.generic_string(), path.generic_string()))
	{
		lnd::LNDFile lnd;
		if (const auto result = lnd.Open(_mapLandscape); result != lnd::LNDResult::Success)
		{
			throw std::runtime_error("Could not read the landscape of " + _landPath.generic_string() + ": " +
			                         std::string(lnd::ResultToStr(result)));
		}
		const LoadTimer timer(fmt::format("landscape {}", path.stem().string()));
		_landscapePath = path;
		InitializeLevel(LandData::FromLnd(lnd));
		SetUpLandscape();
		return;
	}
	auto& fileSystem = Locator::filesystem::value();

	auto fixedName = fileSystem.FindPath(filesystem::FileSystemInterface::FixPath(path));

	if (!fileSystem.Exists(fixedName))
	{
		throw std::runtime_error("Could not find landscape " + path.generic_string());
	}
	const LoadTimer timer(fmt::format("landscape {}", path.stem().string()));
	_landscapePath = path;
	InitializeLevel(fixedName);
	SetUpLandscape();
}

void LandSystem::SetUpLandscape()
{
	// The first land since the program started puts the clock at noon on the game's cycle of day and night. A later land
	// keeps the hour, the cycle and the speed of the clock of the land before it. Its script can change them. Every land
	// gets new clouds.
	Locator::skyClockSystem::value().StartLandClock();
	archetypes::CloudArchetype::CreateSky();
	if (Locator::cloudSystem::has_value())
	{
		Locator::cloudSystem::value().Reset();
	}

	// Before the land script runs, the land has the player of each of the seven god slots and the neutral player, in the
	// order of their numbers. A slot that nobody plays has its player too, so the scripts and the turns find it.
	for (uint8_t number = 0; number < static_cast<uint8_t>(PlayerNames::_COUNT); ++number)
	{
		Locator::playerSystem::value().AddPlayer(archetypes::PlayerArchetype::Create(static_cast<PlayerNames>(number)));
	}

	Locator::cameraBookmarkSystem::value().Initialize();
	Locator::playerSystem::value().RegisterPlayers();
	if (Locator::cameraPathSystem::value().IsPathing())
	{
		Locator::cameraPathSystem::value().Stop();
	}
}

namespace
{
/// The given map script, or the map script of the edition
std::filesystem::path MapScriptPath(const std::optional<std::filesystem::path>& mapScript)
{
	// Each edition starts a new game from its own map script, unless a settings file names another
	return mapScript.has_value() ? *mapScript
	                             : Locator::filesystem::value().GetPath<filesystem::Path::Scripts>() /
	                                   edition::StartFilesOf(GameEdition()).mapScript;
}
} // namespace

std::optional<std::filesystem::path> MapScriptLand(const std::optional<std::filesystem::path>& mapScriptFile)
{
	auto& fileSystem = Locator::filesystem::value();
	const auto mapScript = MapScriptPath(mapScriptFile);
	if (!fileSystem.Exists(mapScript))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Could not find the map script {}", mapScript.generic_string());
		return std::nullopt;
	}
	const auto data = fileSystem.ReadAll(mapScript);
	std::vector<std::string> lands;
	try
	{
		lands = lhscriptx::map_script::FeatureScripts(std::string(reinterpret_cast<const char*>(data.data()), data.size()));
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Error in the map script {}: {}", mapScript.generic_string(), e.what());
		return std::nullopt;
	}
	if (lands.empty())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The map script {} names no land script", mapScript.generic_string());
		return std::nullopt;
	}
	const auto land = filesystem::FileSystemInterface::FixPath(lands.front());
	if (!fileSystem.Exists(land))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Could not find the land script {}", lands.front());
		return std::nullopt;
	}
	// The map script writes the path in lower case. Use the name of the file as it is on the disk where the system
	// can give it.
	const auto found = fileSystem.FindPath(land);
	std::error_code error;
	auto onDisk = std::filesystem::canonical(found, error);
	return error ? found : onDisk;
}

lhscriptx::map_script::StartupMode MapScriptStartup(const std::optional<std::filesystem::path>& mapScriptFile)
{
	const auto files = edition::StartFilesOf(GameEdition());
	auto& fileSystem = Locator::filesystem::value();
	const auto mapScript = MapScriptPath(mapScriptFile);
	if (!files.startupCommand || !fileSystem.Exists(mapScript))
	{
		return lhscriptx::map_script::StartupMode::Default;
	}
	const auto data = fileSystem.ReadAll(mapScript);
	try
	{
		return lhscriptx::map_script::Startup(std::string(reinterpret_cast<const char*>(data.data()), data.size()));
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Error in the map script {}: {}", mapScript.generic_string(), e.what());
		return lhscriptx::map_script::StartupMode::Default;
	}
}

bool LandSystem::StartChallengeScripts(bool startStory)
{
	auto& fileSystem = Locator::filesystem::value();
	const auto challengePath = ChallengePath();
	const bool found = fileSystem.Exists(challengePath);
	if (!found)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Challenge file not found at {}",
		                    (fileSystem.GetGamePath() / challengePath).generic_string());
		// Creature Isle continues with no script. The base game ends the start.
		if (!edition::StartFilesOf(GameEdition()).playsWithNoChallengeFile)
		{
			return false;
		}
	}
	auto& chlapi = Locator::chlapi::value();
	auto& lhvm = Locator::vm::value();
	// The virtual machine's errors go to the scripting log, where the editor's Scripts panel shows them
	// The land's scripts start with every place of the scripts' object table free; each native tells the table
	// whether it takes control of what it is given, and the scripts' variables keep their objects' references
	Locator::scriptObjects::value().Reset();
	chlapi.ResetSwitches();
	lhvm.Initialise(
	    &chlapi.GetFunctionsTable(),
	    [](uint32_t func) {
		    // The table of the functions of the edition tells whether the function takes control of its things
		    Locator::scriptObjects::value().EnterNative(Locator::chlapi::value().TakesControl(func));
		    Locator::chlapi::value().EnterNative(func);
	    },
	    nullptr, [](uint32_t task) { chlapi::CHLApi::TaskStopped(task); },
	    [](lhvm::ErrorCode code, const std::string& text, uint32_t number) {
		    SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Script error: {} ({} {})",
		                        lhvm::k_ErrorMsg.at(static_cast<size_t>(code)), text, number);
	    },
	    [](uint32_t object) { Locator::scriptObjects::value().AddReference(static_cast<entt::entity>(object)); },
	    [](uint32_t object) { Locator::scriptObjects::value().RemoveReference(static_cast<entt::entity>(object)); });
	if (!found)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The game continues with no script");
		return true;
	}
	try
	{
		lhvm.LoadBinary(fileSystem.ReadAll(challengePath));
		if (startStory)
		{
			StartStoryScripts();
		}
	}
	catch (const std::runtime_error& err)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to read challenge file at {}: {}",
		                    (fileSystem.GetGamePath() / challengePath).generic_string(), err.what());
	}
	return true;
}

void LandSystem::StartStoryScripts()
{
	// Only the first land of the story starts the story. On another land the scripts stay ready, but none runs. Creature
	// Isle starts its own control script on its island.
	const auto landNumber = Locator::entitiesRegistry::value().Context().mapScriptGlobals.landNumber;
	const auto control = new_game_choice::ControlScriptOf(new_game_choice::LandControlsOf(GameEdition()), landNumber);
	const bool started =
	    control.has_value() && Locator::vm::value().StartScript(std::string(*control), script::start::StartableScripts()) != 0;
	// The question comes whether or not the story started
	const bool asked = AskNewGameChoice();
	// The story opens on a black screen: its first land comes up at noon, and its scripts set the dawn of the opening
	// scene and fade the picture in from black some turns later. When the game was held for the question, the land is
	// left as it is: the scripts that skip the opening fade it themselves.
	if (started && !asked)
	{
		Locator::cinematicDirectorSystem::value().StartStory();
	}
	// Not in the original game: a developer's direct start of a later land starts the story's top script at the step
	// that runs the control script of that land. The game comes to this step only after the last land is left. When the
	// control script ends, the top script loads the next land, as in the story.
	if (const auto land = new_game_choice::DirectStartLand(_newGameStart, landNumber); land.has_value())
	{
		auto& vm = Locator::vm::value();
		const auto script = "LandControl" + std::to_string(*land);
		const auto step = vm.FindRunOfScript("LandControlAll", script);
		if (!step.has_value() || vm.StartScriptAt("LandControlAll", script::start::StartableScripts(), *step) == 0)
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "The direct start could not start the story at the script {}", script);
		}
	}
}

bool LandSystem::StartStoryAtLand(int32_t land)
{
	const auto before = story_land_skip::ControlScriptBefore(land);
	if (!before.has_value() || !Locator::vm::has_value())
	{
		return false;
	}
	auto& vm = Locator::vm::value();
	const std::string top(story_land_skip::k_TopScript);
	const auto run = vm.FindRunOfScript(top, *before);
	if (!run.has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The skip to land {} found no run of {} in the script {}", land, *before, top);
		return false;
	}
	// The change of land of the top script stops all the scripts but the scripts of its own file. Thus stop the top script
	// that runs now first, so that only the new top script continues.
	vm.StopScripts([&top](const std::string& name, [[maybe_unused]] const std::string& filename) { return name == top; });
	if (vm.StartScriptAt(top, script::start::StartableScripts(), story_land_skip::StartAfterRun(*run)) == 0)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The skip to land {} could not start the script {}", land, top);
		return false;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The skip to land {} starts the script {} after its run of {}", land, top, *before);
	return true;
}

bool LandSystem::AskNewGameChoice()
{
	// Every new game starts with nothing skipped, and every player is asked
	auto& skip = Locator::tutorialSkipSystem::value();
	skip.Set({});
	const bool hasCreature = Locator::playerProfileSystem::value().CurrentProfileHasCreature();
	// For developers and agents: the question answered at once, as though the player had answered it before the
	// story's first turn. Keeping the old creature without one is an answer the box doesn't offer.
	if (const auto answer = new_game_choice::AnswerAtOnce(_newGameStart, hasCreature); answer.has_value())
	{
		if (*answer != _newGameStart->answer)
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"),
			                   "The current profile has no creature to keep: skipping all of the creature tutorial instead");
		}
		skip.Set(new_game_choice::SkipFor(*answer));
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "New game started with the start-of-game question answered {}",
		                   static_cast<int>(*answer));
		return true;
	}
	// Creature Isle never asks, and a map script that forces the intro stops the question. Then nothing is skipped.
	if (!new_game_choice::AsksStartQuestion(edition::StartFilesOf(GameEdition()).startQuestion,
	                                        MapScriptStartup(View().MapScriptFile())))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game does not ask the start-of-game question: the intro plays");
		return false;
	}
	// The game waits, paused, for the answer
	return View().AskStartQuestion(hasCreature);
}

void LandSystem::GameLogicLoop(simulation::TurnViewInterface& view)
{
	const auto currentTime = machine_clock::Ticks();
	const auto delta = std::chrono::milliseconds(currentTime - _lastGameLoopTime);
	auto& clock = Locator::time::value();

	// Each frame gives the computer minds a budget of time. A turn whose minds use it stops between two players, and the
	// frame draws. The game server has no budget, so its turns never stop (deviation row 288).
	_mindBudget.StartFrame(Locator::config::has_value() ? Locator::config::value().mindFrameBudgetMs : std::nullopt);
	auto* budget = _mindBudget.HasBudget() ? &_mindBudget : nullptr;
	// A turn that stopped continues first, before the temple, the pause and the next commands. Nothing of the world comes
	// between its parts, so the turn gives the same world as a turn that did not stop.
	bool turnEnded = _splitTurn.has_value();
	if (turnEnded)
	{
		// A computer that is behind the server ends the turn in this frame
		const bool behind = Locator::playerCommandSystem::value().IsBehind(clock.GetTurn());
		if (!ContinueSplitTurn(behind ? nullptr : budget))
		{
			return;
		}
		_lastGameLoopTime = currentTime;
		_turnDeltaTime = delta;
	}

	// The game pauses the world while the player is in the temple. The temple's own turns, by real time whatever the
	// game's speed, run the temple's scripts and its help scripts, keep the audio going and have the advisors follow
	// what they point at. A network game does not pause: the world's turns go on while the player is in the temple.
	if (!clock.IsNetworkGame() && Locator::temple::has_value() && Locator::temple::value().Active())
	{
		if (temple_help::TurnDue(_lastTempleTurnTime, currentTime))
		{
			// The scripts' clock moves on by the temple's turn, and the dialogue takes the player's clicks
			if (Locator::helpTextSystem::has_value())
			{
				Locator::helpTextSystem::value().ProcessTurn(temple_help::k_TurnMilliseconds);
			}
			Locator::vm::value().LookIn(lhvm::ScriptType::TempleHelp | lhvm::ScriptType::TempleSpecial);
			// The bars that the temple's scripts wait for slide by the real time of the temple's turn, as the game's draw
			// slides them by real time in the temple
			Locator::cinematicDirectorSystem::value().ProcessTempleTurn();
			view.PlayTempleAudioTurn();
			Locator::advisorSystem::value().ProcessTurn();
			// The tooltip that the hand shows steps with the temple's turn, not with the time of the frames
			Locator::temple::value().ProcessToolTipTurn();
			// The help's banter check runs in the temple too. The help's clock stands still there, so the banter starts
			// only when it is already due.
			if (Locator::helpMessageSystem::has_value())
			{
				Locator::helpMessageSystem::value().ProcessTurn();
			}
			_lastGameLoopTime = currentTime;
		}
		return;
	}

	if (clock.IsPaused())
	{
		// The ambience is silent while the game is paused
		Locator::sounds::value().ProcessAtmosphere(false);
		return;
	}

	// A network game waits for the commands of the turn from the game server. A computer that is behind the server's
	// turns catches up, up to 10 turns a frame: when the next turn is there too, the clock of this computer follows the
	// server's and the turn is due.
	const auto& commands = Locator::playerCommandSystem::value();
	while (commands.TurnReady(clock.GetTurn()))
	{
		// A computer that is behind the server plays whole turns, so that it catches up
		const bool behind = commands.IsBehind(clock.GetTurn());
		// The next turn can stop only when it has a budget. Then the frame first draws the end of the turn before it.
		const bool canStop = budget != nullptr && !behind && !clock.GetFixedFrameTime().has_value();
		if (!simulation::NextTurnStartsInFrame(turnEnded, canStop))
		{
			return;
		}
		if (behind)
		{
			clock.ResetTimerToTurn();
		}
		if (!clock.IsTurnDue())
		{
			return;
		}
		// The turn's steps go in the game's order, because many systems depend on it (see game_turn::k_Turn). A second
		// turn in the frame follows the turn before it at once: the frame steps only draw, so none come between them.
		// The tools that act by the turns act first, so that each computer of a network game does them before the same
		// turn.
		const auto turn = clock.GetTurn();
		// The checksum of the last turn takes the world as that turn left it, before the tools of this turn change it. The
		// game server takes it at the end of the turn, and a hash that waits for the draw must give the same value.
		Locator::syncChecksumSystem::value().FinishHash();
		view.BeforeTurn();
		// A command of a testbed scenario can load a land before the turn. The turns of the new land start again, and the
		// source of the commands of a network game follows them.
		if (const auto again = clock.GetTurn(); again != turn)
		{
			// NOLINTNEXTLINE(readability-suspicious-call-argument): the argument order is correct
			Locator::playerCommandSystem::value().TurnsStartAgain(turn, again);
		}
		_splitTurn = simulation::StartTurn(view, behind ? nullptr : budget);
		if (_splitTurn.has_value())
		{
			// The turn continues in the next frame. No other turn starts before it ends.
			_splitView = &view;
			if (!std::exchange(_splitTurnTold, true))
			{
				SPDLOG_LOGGER_INFO(spdlog::get("game"),
				                   "Turn {} continues in the next frame: the computer minds used the {:.1f} ms of the frame "
				                   "(deviation row 288)",
				                   _splitTurn->number, _mindBudget.UsedMs());
			}
			return;
		}

		turnEnded = true;
		_lastGameLoopTime = currentTime;
		_turnDeltaTime = delta;
	}
}

bool LandSystem::ContinueSplitTurn(simulation::MindFrameBudget* budget)
{
	// The turn is not split while it plays, so a save or a load that the turn does itself finds no turn to finish
	auto turn = std::exchange(_splitTurn, std::nullopt);
	auto* view = std::exchange(_splitView, nullptr);
	_splitTurn = simulation::ContinueTurn(*view, *turn, budget);
	if (_splitTurn.has_value())
	{
		_splitView = view;
		return false;
	}
	return true;
}

void LandSystem::FinishSplitTurn()
{
	if (!_splitTurn.has_value())
	{
		return;
	}
	// The queue knows that this thread does the turn, as it knows for each turn
	auto* queue = Locator::mainThreadQueue::has_value() ? &Locator::mainThreadQueue::value() : nullptr;
	{
		std::optional<MainThreadQueue::TurnScope> turnScope;
		if (queue != nullptr)
		{
			turnScope.emplace(*queue);
		}
		std::ignore = ContinueSplitTurn(nullptr);
	}
	// The main thread does the work that the turn gave it
	if (queue != nullptr)
	{
		queue->RunPending();
	}
}

void LandSystem::PlayTurns(simulation::TurnViewInterface& view)
{
	auto& profiler = Locator::profiler::value();
	auto gameLogic = profiler.BeginScoped(Profiler::Stage::GameLogic);
	const auto turnBefore = simulation::WholeTurns();
	const auto logicStart = std::chrono::steady_clock::now();
	const auto cpuStart = debug::ThreadCpuMilliseconds();
	PlayDueTurns(view);
	FinishTurns(turnBefore, logicStart, std::nullopt, debug::CpuMillisecondsBetween(cpuStart, debug::ThreadCpuMilliseconds()));
}

void LandSystem::PlayTurnSteps(simulation::TurnViewInterface& view)
{
	auto gameLogic = Locator::profiler::value().BeginScoped(Profiler::Stage::GameLogic);
	PlayDueTurns(view);
}

void LandSystem::PlayDueTurns(simulation::TurnViewInterface& view)
{
	// The queue knows that this thread does the turns, so that the check can find turn code that uses the services of the
	// main thread directly
	auto* queue = Locator::mainThreadQueue::has_value() ? &Locator::mainThreadQueue::value() : nullptr;
	std::optional<MainThreadQueue::TurnScope> turnScope;
	if (queue != nullptr)
	{
		turnScope.emplace(*queue);
	}
	GameLogicLoop(view);
}

void LandSystem::FinishTurns(uint32_t turnBefore, std::chrono::steady_clock::time_point start,
                             std::optional<std::chrono::steady_clock::time_point> end, std::optional<float> cpuMs)
{
	// The main thread does the work that the turns gave it. Turns on the main thread do their work at once, so then no
	// work waits here.
	if (Locator::mainThreadQueue::has_value())
	{
		Locator::mainThreadQueue::value().RunPending();
	}
	// The run record keeps the time of each turn. A turn that continues in the next frame counts when it ends.
	if (simulation::WholeTurns() != turnBefore)
	{
		Locator::simulation::value().TurnPlayed(
		    std::chrono::duration<float, std::milli>(end.value_or(std::chrono::steady_clock::now()) - start).count(), cpuMs);
	}
}

} // namespace openblack::ecs::systems
