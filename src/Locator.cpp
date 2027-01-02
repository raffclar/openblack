/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdlib>
#include <ctime>

#include <chrono>
#include <exception>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <spdlog/spdlog.h>

#include "3D/Implementations/LandIsland.h"
#include "3D/Implementations/TempleInterior.h"
#include "3D/Implementations/UnloadedIsland.h"
#include "3D/LandData.h"
#include "3D/LandMask.h"
#include "3D/PlayersSymbols.h"
#include "CHLApi.h"
#include "Common/BuildVersion.h"
#include "Common/DesyncReports.h"
#include "Common/DeveloperTools.h"
#include "Common/ErrorReportsInterface.h"
#include "Common/ErrorReportsRules.h"
#include "Common/EventManager.h"
#include "Common/GameRandomProduction.h"
#include "Common/MainThreadQueue.h"
#include "Common/PlayerProfiles.h"
#include "Common/RandomNumberManagerProduction.h"
#include "Common/WorkerPools.h"
#include "Creature/CreatureCastMoves.h"
#include "Creature/CreatureClearWay.h"
#include "Creature/CreatureEmoteAgendas.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureMeals.h"
#include "Creature/CreaturePhysiology.h"
#include "Creature/CreatureSpellCasting.h"
#if defined(OPENBLACK_SENTRY) && defined(__EMSCRIPTEN__)
#include "Common/BrowserErrorReports.h"
#elif defined(OPENBLACK_SENTRY)
#include "Common/SentryErrorReports.h"
#endif
#include "Creature/CreatureTurnOrder.h"
#include "ECS/Archetypes/PlayerArchetype.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/MapProduction.h"
#include "ECS/PhysicsGameHooks.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/AbodeKnockSystem.h"
#include "ECS/Systems/Implementations/AdvisorSystem.h"
#include "ECS/Systems/Implementations/AlignmentSystem.h"
#include "ECS/Systems/Implementations/AnimalSystem.h"
#include "ECS/Systems/Implementations/AnimatedStaticSystem.h"
#include "ECS/Systems/Implementations/AppleBarrelSystem.h"
#include "ECS/Systems/Implementations/BoatLaunchSystem.h"
#include "ECS/Systems/Implementations/BuildingDamageSystem.h"
#include "ECS/Systems/Implementations/CameraBookmarkSystem.h"
#include "ECS/Systems/Implementations/CameraHelpSystem.h"
#include "ECS/Systems/Implementations/CameraPathSystem.h"
#include "ECS/Systems/Implementations/CameraZoneSystem.h"
#include "ECS/Systems/Implementations/ChimneySmokeSystem.h"
#include "ECS/Systems/Implementations/CinematicDirectorSystem.h"
#include "ECS/Systems/Implementations/ClanCreatureSystem.h"
#include "ECS/Systems/Implementations/ComputerSettingsSystem.h"
#include "ECS/Systems/Implementations/CreatureAnimationLogSystem.h"
#include "ECS/Systems/Implementations/CreatureAnimationSystem.h"
#include "ECS/Systems/Implementations/CreatureArtSystem.h"
#include "ECS/Systems/Implementations/CreatureAudioSystem.h"
#include "ECS/Systems/Implementations/CreatureCarryOverSystem.h"
#include "ECS/Systems/Implementations/CreatureCaveSystem.h"
#include "ECS/Systems/Implementations/CreatureFightSystem.h"
#include "ECS/Systems/Implementations/CreatureFizzSystem.h"
#include "ECS/Systems/Implementations/CreatureHandSystem.h"
#include "ECS/Systems/Implementations/CreatureHelpSystem.h"
#include "ECS/Systems/Implementations/CreatureLocomotionSystem.h"
#include "ECS/Systems/Implementations/CreatureMindLogSystem.h"
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/CreatureModeSystem.h"
#include "ECS/Systems/Implementations/CreatureObjectActionSystem.h"
#include "ECS/Systems/Implementations/CreaturePenSystem.h"
#include "ECS/Systems/Implementations/CreaturePhysiologySystem.h"
#include "ECS/Systems/Implementations/CreatureSkinSystem.h"
#include "ECS/Systems/Implementations/CreatureWebPageSystem.h"
#include "ECS/Systems/Implementations/DialogueControlSystem.h"
#include "ECS/Systems/Implementations/DojoPlinthSystem.h"
#include "ECS/Systems/Implementations/DolphinSystem.h"
#include "ECS/Systems/Implementations/DynamicsSystem.h"
#include "ECS/Systems/Implementations/EditorSystem.h"
#include "ECS/Systems/Implementations/EffectRequestSystem.h"
#include "ECS/Systems/Implementations/ExplosionSystem.h"
#include "ECS/Systems/Implementations/FieldSystem.h"
#include "ECS/Systems/Implementations/FightTranscriptSystem.h"
#include "ECS/Systems/Implementations/FireSystem.h"
#include "ECS/Systems/Implementations/FireflySystem.h"
#include "ECS/Systems/Implementations/FishFarmSystem.h"
#include "ECS/Systems/Implementations/FootpathSystem.h"
#include "ECS/Systems/Implementations/FootprintSystem.h"
#include "ECS/Systems/Implementations/ForestSystem.h"
#include "ECS/Systems/Implementations/GestureSystem.h"
#include "ECS/Systems/Implementations/GuidanceSystem.h"
#include "ECS/Systems/Implementations/HandDemoSystem.h"
#include "ECS/Systems/Implementations/HandGrabSystem.h"
#include "ECS/Systems/Implementations/HandSystem.h"
#include "ECS/Systems/Implementations/HelpMessageSystem.h"
#include "ECS/Systems/Implementations/HelpProfileSystem.h"
#include "ECS/Systems/Implementations/HelpSpeechSystem.h"
#include "ECS/Systems/Implementations/HelpTextSystem.h"
#include "ECS/Systems/Implementations/HighDetailSystem.h"
#include "ECS/Systems/Implementations/InfluenceSystem.h"
#include "ECS/Systems/Implementations/IntroSystem.h"
#include "ECS/Systems/Implementations/LandDetailSystem.h"
#include "ECS/Systems/Implementations/LobbyClientSystem.h"
#include "ECS/Systems/Implementations/LobbyRoomSystem.h"
#include "ECS/Systems/Implementations/NetworkGameSystem.h"
#include "ECS/Systems/Implementations/ObjectDrawListSystem.h"
#include "ECS/Systems/Implementations/PlayerCommandSystem.h"
#include "ECS/Systems/Implementations/PlaygroundTripSystem.h"
#include "ECS/Systems/Implementations/RealWeatherSystem.h"
#include "ECS/Systems/Implementations/SaveGameSystem.h"
#include "ECS/Systems/Implementations/ScriptHighlightSystem.h"
#include "ECS/Systems/Implementations/SyncChecksumSystem.h"
#include "ECS/Systems/Implementations/ThingsMadeSystem.h"
#include "ECS/Systems/Implementations/TipBubbleSystem.h"
#include "ECS/Systems/Implementations/WaterCannonSystem.h"
#include "ECS/Systems/Implementations/WorkshopSystem.h"
#if defined(OPENBLACK_INSPECTOR)
#include "ECS/Systems/Implementations/InspectorSystem.h"
#include "Inspector/GameSeamInterface.h"
#endif
#include "ECS/Components/ObserverInterfaces.h"
#include "ECS/IncomingMessageRules.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/Implementations/ArtefactSystem.h"
#include "ECS/Systems/Implementations/ChatSystem.h"
#include "ECS/Systems/Implementations/ComputerPlayerSystem.h"
#include "ECS/Systems/Implementations/DanceSystem.h"
#include "ECS/Systems/Implementations/DebugCheatSystem.h"
#include "ECS/Systems/Implementations/EditionSystem.h"
#include "ECS/Systems/Implementations/FilmCreatureSystem.h"
#include "ECS/Systems/Implementations/FixedOutlineSystem.h"
#include "ECS/Systems/Implementations/FootballSystem.h"
#include "ECS/Systems/Implementations/GameEndSystem.h"
#include "ECS/Systems/Implementations/GatheringBoxSystem.h"
#include "ECS/Systems/Implementations/HeartbeatSystem.h"
#include "ECS/Systems/Implementations/LandSystem.h"
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "ECS/Systems/Implementations/LivingActionSystem.h"
#include "ECS/Systems/Implementations/MagicShieldSystem.h"
#include "ECS/Systems/Implementations/MagicSystem.h"
#include "ECS/Systems/Implementations/MiracleFxSystem.h"
#include "ECS/Systems/Implementations/MistSystem.h"
#include "ECS/Systems/Implementations/MusicMoodSystem.h"
#include "ECS/Systems/Implementations/ParticleRuleSystem.h"
#include "ECS/Systems/Implementations/PathfindingSystem.h"
#include "ECS/Systems/Implementations/PickingSystem.h"
#include "ECS/Systems/Implementations/PlayerProfileSystem.h"
#include "ECS/Systems/Implementations/PlayerSystem.h"
#include "ECS/Systems/Implementations/ProfileFolderSystem.h"
#include "ECS/Systems/Implementations/PuzzleGameSystem.h"
#include "ECS/Systems/Implementations/PuzzleTotemSystem.h"
#include "ECS/Systems/Implementations/ReactionSystem.h"
#include "ECS/Systems/Implementations/ResourceStoreSystem.h"
#include "ECS/Systems/Implementations/RewardSystem.h"
#include "ECS/Systems/Implementations/ScriptControlSystem.h"
#include "ECS/Systems/Implementations/ScriptMusicSystem.h"
#include "ECS/Systems/Implementations/ScriptObjectsSystem.h"
#include "ECS/Systems/Implementations/SharkSystem.h"
#include "ECS/Systems/Implementations/SimulationSystem.h"
#include "ECS/Systems/Implementations/SkyClockSystem.h"
#include "ECS/Systems/Implementations/SnowSystem.h"
#include "ECS/Systems/Implementations/SoundTagSystem.h"
#include "ECS/Systems/Implementations/SpellIconSystem.h"
#include "ECS/Systems/Implementations/TattooEditorSystem.h"
#include "ECS/Systems/Implementations/TattooMenuSystem.h"
#include "ECS/Systems/Implementations/TeleportSystem.h"
#include "ECS/Systems/Implementations/TempleDestructionSystem.h"
#include "ECS/Systems/Implementations/TempleExteriorSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"
#include "ECS/Systems/Implementations/TornadoSystem.h"
#include "ECS/Systems/Implementations/TownDesireSystem.h"
#include "ECS/Systems/Implementations/TownSystem.h"
#include "ECS/Systems/Implementations/TutorialSkipSystem.h"
#include "ECS/Systems/Implementations/VegetationSystem.h"
#include "ECS/Systems/Implementations/VideoSystem.h"
#include "ECS/Systems/Implementations/VillageTotemSystem.h"
#include "ECS/Systems/Implementations/VortexSystem.h"
#include "ECS/Systems/Implementations/WalkPathSystem.h"
#include "ECS/Systems/Implementations/WeatherSystem.h"
#include "ECS/Systems/Implementations/WonderSystem.h"
#include "ECS/Systems/Implementations/WorshipSiteSystem.h"
#include "ECS/Systems/IncomingMessageSystemInterface.h"
#include "ECS/Systems/InspectorSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/OwnReportSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ProfileFolderSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Gui/TextDatabase.h"
#include "Help/GuidanceRules.h"
#include "Input/GameActionMap.h"
#include "Input/InputDeviceInterface.h"
#include "LHVM.h"
#include "Online/CreatureMindSend.h"
#include "Online/FriendList.h"
#include "Online/GameBuildHash.h"
#include "Online/GameBuildId.h"
#include "Online/HttpClientInterface.h"
#include "Online/LobbyPingServer.h"
#include "Online/NetworkSession.h"
#include "Online/OnlineMapStoreInterface.h"
#include "Online/ProfileRecord.h"
#include "Online/PushChannelInterface.h"
#include "Online/TokenStoreInterface.h"
#include "Online/WebSocketInterface.h"
#include "Online/WebSocketPushChannel.h"
#include "PlayerSlots.h"
#include "Profiler.h"
#include "Visual/UploadMode.h"
#if defined(__EMSCRIPTEN__)
#include "Web/BrowserWebSocketClient.h"
#include "Web/FetchHttpClient.h"
#include "Web/IndexedDbMapStore.h"
#include "Web/PageSiteSession.h"
#else
#include "Online/Desktop/CurlHttpClient.h"
#include "Online/Desktop/CurlWebSocketClient.h"
#endif
#include "Resources/Resources.h"
#include "Sound/SoundRequestInterface.h"
#if __ANDROID__
#include "FileSystem/AndroidFileSystem.h"
#else
#include "FileSystem/DefaultFileSystem.h"
#endif

using namespace openblack::audio;
using namespace openblack::filesystem;
using openblack::GameRandomProduction;
using openblack::LandIsland;
using openblack::RandomNumberManagerProduction;
using openblack::TempleInterior;
using openblack::UnloadedIsland;
using openblack::chlapi::CHLApi;
using openblack::ecs::DrawnRegistry;
using openblack::ecs::MapProduction;
using openblack::ecs::Registry;
using openblack::ecs::systems::AbodeKnockSystem;
using openblack::ecs::systems::AdvisorSystem;
using openblack::ecs::systems::AlignmentSystem;
using openblack::ecs::systems::AnimalSystem;
using openblack::ecs::systems::AnimatedStaticSystem;
using openblack::ecs::systems::AppleBarrelSystem;
using openblack::ecs::systems::ArtefactSystem;
using openblack::ecs::systems::BoatLaunchSystem;
using openblack::ecs::systems::CameraBookmarkSystem;
using openblack::ecs::systems::CameraHelpSystem;
using openblack::ecs::systems::CameraPathSystem;
using openblack::ecs::systems::CameraZoneSystem;
using openblack::ecs::systems::ChatSystem;
using openblack::ecs::systems::ChimneySmokeSystem;
using openblack::ecs::systems::CinematicDirectorSystem;
using openblack::ecs::systems::ClanCreatureSystem;
using openblack::ecs::systems::ComputerPlayerSystem;
using openblack::ecs::systems::ComputerSettingsSystem;
using openblack::ecs::systems::CreatureAnimationSystem;
using openblack::ecs::systems::CreatureArtSystem;
using openblack::ecs::systems::CreatureAudioSystem;
using openblack::ecs::systems::CreatureCarryOverSystem;
using openblack::ecs::systems::CreatureCaveSystem;
using openblack::ecs::systems::CreatureFightSystem;
using openblack::ecs::systems::CreatureFizzSystem;
using openblack::ecs::systems::CreatureHandSystem;
using openblack::ecs::systems::CreatureHelpSystem;
using openblack::ecs::systems::CreatureLocomotionSystem;
using openblack::ecs::systems::CreatureMindSystem;
using openblack::ecs::systems::CreatureModeSystem;
using openblack::ecs::systems::CreatureObjectActionSystem;
using openblack::ecs::systems::CreaturePenSystem;
using openblack::ecs::systems::CreaturePhysiologySystem;
using openblack::ecs::systems::CreatureSkinSystem;
using openblack::ecs::systems::CreatureWebPageSystem;
using openblack::ecs::systems::DanceSystem;
using openblack::ecs::systems::DebugCheatSystem;
using openblack::ecs::systems::DialogueControlSystem;
using openblack::ecs::systems::DojoPlinthSystem;
using openblack::ecs::systems::DolphinSystem;
using openblack::ecs::systems::DynamicsSystem;
using openblack::ecs::systems::EditorSystem;
using openblack::ecs::systems::FieldSystem;
using openblack::ecs::systems::FilmCreatureSystem;
using openblack::ecs::systems::FireflySystem;
using openblack::ecs::systems::FishFarmSystem;
using openblack::ecs::systems::FixedOutlineSystem;
using openblack::ecs::systems::FootballSystem;
using openblack::ecs::systems::FootpathSystem;
using openblack::ecs::systems::FootprintSystem;
using openblack::ecs::systems::ForestSystem;
using openblack::ecs::systems::GameEndSystem;
using openblack::ecs::systems::GatheringBoxSystem;
using openblack::ecs::systems::GestureEventsInterface;
using openblack::ecs::systems::GestureSystem;
using openblack::ecs::systems::GuidanceSystem;
using openblack::ecs::systems::HandDemoSystem;
using openblack::ecs::systems::HandGrabSystem;
using openblack::ecs::systems::HandSystem;
using openblack::ecs::systems::HeartbeatSystem;
using openblack::ecs::systems::HelpMessageSystem;
using openblack::ecs::systems::HelpProfileSystem;
using openblack::ecs::systems::HelpSpeechSystem;
using openblack::ecs::systems::HelpTextSystem;
using openblack::ecs::systems::HighDetailSystem;
using openblack::ecs::systems::InfluenceSystem;
using openblack::ecs::systems::IntroSystem;
using openblack::ecs::systems::LandDetailSystem;
using openblack::ecs::systems::LandSystem;
using openblack::ecs::systems::LeashSystem;
using openblack::ecs::systems::LivingActionSystem;
using openblack::ecs::systems::LobbyClientConfig;
using openblack::ecs::systems::LobbyClientSystem;
using openblack::ecs::systems::LobbyClientSystemInterface;
using openblack::ecs::systems::LobbyRoomSystem;
using openblack::ecs::systems::MagicShieldSystem;
using openblack::ecs::systems::MagicSystem;
using openblack::ecs::systems::MiracleFxSystem;
using openblack::ecs::systems::MistSystem;
using openblack::ecs::systems::MusicMoodSystem;
using openblack::ecs::systems::NetworkGameSystem;
using openblack::ecs::systems::ObjectDrawListSystem;
using openblack::ecs::systems::ParticleRuleSystem;
using openblack::ecs::systems::PathfindingSystem;
using openblack::ecs::systems::PickingSystem;
using openblack::ecs::systems::PlayerCommandSystem;
using openblack::ecs::systems::PlayerProfileSystem;
using openblack::ecs::systems::PlayerSystem;
using openblack::ecs::systems::PlaygroundTripSystem;
using openblack::ecs::systems::ProfileFolderSystem;
using openblack::ecs::systems::PuzzleGameSystem;
using openblack::ecs::systems::PuzzleTotemSystem;
using openblack::ecs::systems::ReactionSystem;
using openblack::ecs::systems::RealWeatherSystem;
using openblack::ecs::systems::ResourceStoreSystem;
using openblack::ecs::systems::SaveGameSystem;
using openblack::ecs::systems::ScriptControlSystem;
using openblack::ecs::systems::ScriptMusicSystem;
using openblack::ecs::systems::SharkSystem;
using openblack::ecs::systems::SnowSystem;
using openblack::ecs::systems::SoundTagSystem;
using openblack::ecs::systems::SpellIconSystem;
using openblack::ecs::systems::SyncChecksumSystem;
using openblack::ecs::systems::TattooEditorSystem;
using openblack::ecs::systems::TattooMenuSystem;
using openblack::ecs::systems::TeleportSystem;
using openblack::ecs::systems::TempleDestructionSystem;
using openblack::ecs::systems::TempleExteriorSystem;
using openblack::ecs::systems::ThingsMadeSystem;
using openblack::ecs::systems::TimeSystem;
using openblack::ecs::systems::TipBubbleSystem;
using openblack::ecs::systems::TornadoSystem;
using openblack::ecs::systems::TownDesireSystem;
using openblack::ecs::systems::TownSystem;
using openblack::ecs::systems::TutorialSkipSystem;
using openblack::ecs::systems::VegetationSystem;
using openblack::ecs::systems::VideoSystem;
using openblack::ecs::systems::VillageTotemSystem;
using openblack::ecs::systems::VortexSystem;
using openblack::ecs::systems::WalkPathSystem;
using openblack::ecs::systems::WaterCannonSystem;
using openblack::ecs::systems::WeatherSystem;
using openblack::ecs::systems::WonderSystem;
using openblack::ecs::systems::WorkshopSystem;
using openblack::ecs::systems::WorshipSiteSystem;
using openblack::input::GameActionMap;
using openblack::lhvm::LHVM;
using openblack::resources::Resources;

void openblack::InitializeEdition(edition::Edition edition, std::optional<std::filesystem::path> folder,
                                  std::optional<std::filesystem::path> speciesFolder)
{
	Locator::edition::emplace<ecs::systems::EditionSystem>(edition, std::move(folder), std::move(speciesFolder));
}

void openblack::InitializeSimulationCore()
{
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "EnTT version: {}", ENTT_VERSION);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), GLM_VERSION_COMPLETE);

	Locator::profiler::emplace();
	Locator::mainThreadQueue::emplace();
	Locator::workerPools::emplace(WorkerPools::SharedThreadCount());
	Locator::events::emplace<EventManager>();
#if __ANDROID__
	Locator::filesystem::emplace<AndroidFileSystem>();
#else
	Locator::filesystem::emplace<DefaultFileSystem>();
#endif
	Locator::rng::emplace<RandomNumberManagerProduction>();
	Locator::gameRandom::emplace<GameRandomProduction>();
}

namespace openblack
{
namespace
{

/// The rules of the save slots of the edition
gamesave::SlotRules SlotRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return gamesave::k_BaseSlotRules;
	case edition::Edition::CreatureIsle:
		return gamesave::k_IsleSlotRules;
	}
	return gamesave::k_BaseSlotRules;
}

/// The profile record of the player, which goes to the lobby with a new clan creature. Empty without a profile. The name
/// of the lobby account and the name of the computer's account do not go in it.
std::vector<uint8_t> ProfileRecordOfPlayer()
{
	const auto profile =
	    Locator::playerProfileSystem::has_value() ? Locator::playerProfileSystem::value().GetCurrentProfile() : std::nullopt;
	if (!profile.has_value())
	{
		return {};
	}
	std::vector<std::u16string> loginNames {PlayerProfileSystem::ThisMachine().accountName()};
	if (Locator::lobbyClient::has_value())
	{
		if (const auto account = Locator::lobbyClient::value().GetAccount(); account.has_value())
		{
			loginNames.push_back(gui::ToUtf16(account->name));
		}
	}
	std::vector<uint8_t> picture;
	if (Locator::tattooEditorSystem::has_value() && profile->symbol >= 0 && profile->symbol < player_profiles::k_SymbolCount)
	{
		const auto& own = Locator::tattooEditorSystem::value().GetPictures().at(static_cast<size_t>(profile->symbol));
		if (own.has_value())
		{
			picture = players_symbols::PackPicture(*own);
		}
	}
	return profile_record::Write(*profile, picture, loginNames);
}

/// Gives the name of a player to the error reports, which keep it out of the log that they attach. Nothing when the
/// program has no error reports.
void HideNameInReports(std::string_view name)
{
	if (Locator::errorReports::has_value())
	{
		Locator::errorReports::value().HideName(name);
	}
}

/// The lobby of the config, if the game has one
std::optional<LobbyClientConfig> LobbyConfig()
{
	if (!Locator::config::has_value() || !Locator::config::value().lobbyOrigin.has_value())
	{
		return std::nullopt;
	}
#if defined(__EMSCRIPTEN__)
	// The web build calls the lobby on the origin of the page
	return LobbyClientConfig {.origin = {}, .client = lobby_api::ClientKind::Browser};
#else
	auto origin = *Locator::config::value().lobbyOrigin;
	while (!origin.empty() && origin.back() == '/')
	{
		origin.pop_back();
	}
	constexpr std::string_view k_Https = "https://";
	if (!online::http_policy::IsHttpsAddress(origin) || origin.find('/', k_Https.size()) != std::string::npos ||
	    origin.find_first_of("?#", k_Https.size()) != std::string::npos)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The lobby must be an https:// origin with no path: {}", origin);
		return std::nullopt;
	}
	return LobbyClientConfig {.origin = std::move(origin), .client = lobby_api::ClientKind::Desktop};
#endif
}

/// The date of the computer's calendar at a time
lobby_api::Date LocalDate(int64_t unixTime)
{
	const auto time = static_cast<std::time_t>(unixTime);
	std::tm local {};
#if defined(_WIN32)
	localtime_s(&local, &time);
#else
	localtime_r(&time, &local);
#endif
	return {.year = local.tm_year + 1900, .month = local.tm_mon + 1, .day = local.tm_mday};
}

/// The web client and the WSS client of this platform. Gives how the push channel of the lobby sends the access token.
online::PushAuth EmplaceWebClients()
{
#if defined(__EMSCRIPTEN__)
	Locator::httpClient::emplace<web::FetchHttpClient>();
	Locator::webSocketClient::emplace<web::BrowserWebSocketClient>();
	// The browser cannot send headers in the handshake
	constexpr auto k_PushAuth = online::PushAuth::Subprotocol;
#else
	// Tests on this computer only: a lobby on a loopback address with a certificate of a test authority
	const auto testAuthorities = Locator::config::has_value() ? Locator::config::value().lobbyTestAuthorities : std::nullopt;
	const bool loopbackLobby = Locator::config::has_value() && Locator::config::value().lobbyOrigin.has_value() &&
	                           online::http_policy::IsLoopbackAddress(*Locator::config::value().lobbyOrigin);
	if (testAuthorities.has_value() && loopbackLobby)
	{
		Locator::httpClient::emplace<online::CurlHttpClient>(std::nullopt, std::filesystem::path(*testAuthorities));
		Locator::webSocketClient::emplace<online::CurlWebSocketClient>(*testAuthorities);
	}
	else
	{
		if (testAuthorities.has_value())
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The test authorities are only for a lobby on a loopback address");
		}
		Locator::httpClient::emplace<online::CurlHttpClient>();
		Locator::webSocketClient::emplace<online::CurlWebSocketClient>();
	}
	constexpr auto k_PushAuth = online::PushAuth::Header;
#endif
	return k_PushAuth;
}

/// The lobby client. It keeps the refresh token of the desktop in the store of the profile folder.
void EmplaceLobbyClient(const player_profiles::Store& profiles, online::PushAuth pushAuth)
{
	Locator::lobbyClient::emplace<LobbyClientSystem>(
	    LobbyConfig(), Locator::httpClient::value(),
	    std::make_unique<online::WebSocketPushChannel>(Locator::webSocketClient::value(), pushAuth),
	    online::MakeTokenStore(Locator::filesystem::value(), profiles.folder),
	    []() { return std::chrono::system_clock::now(); },
#if defined(__EMSCRIPTEN__)
	    // The browser game logs in as the account that is signed in on the site of the page
	    std::make_unique<web::PageSiteSession>(),
#else
	    nullptr,
#endif
	    // The error reports hide the names of the players that the rankings and the pages of the lobby give
	    HideNameInReports);
}

/// The web client, the WSS client, the lobby client and the real-world weather. They make no call and open no socket
/// until the game asks for one.
void InitializeOnline(const player_profiles::Store& profiles)
{
	const auto pushAuth = EmplaceWebClients();
	Locator::networkGame::emplace<NetworkGameSystem>(
	    Locator::webSocketClient::value(),
	    [](const std::string& authorities) -> std::unique_ptr<online::WebSocketClientInterface> {
#if defined(__EMSCRIPTEN__)
		    static_cast<void>(authorities);
		    return nullptr;
#else
		    return std::make_unique<online::CurlWebSocketClient>(authorities);
#endif
	    },
	    [creatureMinds = profiles.creatureMinds]() -> std::vector<uint8_t> {
		    // The creature of the player's profile goes to the other players before a network game starts
		    const auto file =
		        Locator::playerProfileSystem::has_value() ? Locator::playerProfileSystem::value().CreatureFile() : std::nullopt;
		    if (!file.has_value() || !creatureMinds.has_value())
		    {
			    return {};
		    }
		    auto& fileSystem = Locator::filesystem::value();
		    const auto path = *creatureMinds / *file;
		    return fileSystem.Exists(path) ? fileSystem.ReadAll(path) : std::vector<uint8_t> {};
	    });
	// The lands of network games that the player gets from the lobby (deviation 170)
#if defined(__EMSCRIPTEN__)
	Locator::onlineMapStore::emplace<web::IndexedDbMapStore>();
#else
	Locator::onlineMapStore::emplace<online::FolderMapStore>(Locator::filesystem::value(), profiles.folder);
#endif
	EmplaceLobbyClient(profiles, pushAuth);
	Locator::lobbyRoom::emplace<LobbyRoomSystem>(
	    Locator::lobbyClient::value(), online::build_id::Own(),
	    []() {
		    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
		        .count();
	    },
	    &online::build_hash::OwnLater);
	Locator::clanCreatureSystem::emplace<ClanCreatureSystem>(
	    []() -> LobbyClientSystemInterface* {
		    return Locator::lobbyClient::has_value() ? &Locator::lobbyClient::value() : nullptr;
	    },
	    &ProfileRecordOfPlayer);
	const bool internetWeather = Locator::config::has_value() && Locator::config::value().useInternetWeather;
	const auto readScript = [](std::string_view file) -> std::optional<std::vector<uint8_t>> {
		auto& files = Locator::filesystem::value();
		const auto path = files.GetPath<filesystem::Path::Scripts>() / file;
		try
		{
			if (!files.Exists(path))
			{
				return std::nullopt;
			}
			return files.ReadAll(path);
		}
		catch (const std::exception& error)
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "Could not read {}: {}", player_profiles::PathForLog(file), error.what());
			return std::nullopt;
		}
	};
	Locator::realWeatherSystem::emplace<RealWeatherSystem>(
	    internetWeather, Locator::lobbyClient::value(), [readScript]() { return readScript("weatherinfo.lhw"); },
	    []() { return LocalDate(Locator::time::has_value() ? Locator::time::value().GetUnixTime() : std::time(nullptr)); },
	    []() { return std::chrono::steady_clock::now(); }, [readScript]() { return readScript("country.lhw"); },
	    // The days of weather go to the folder of the current profile. A developer's run keeps no files for its player.
	    [developer = profiles.developer](std::span<const uint8_t> bytes) {
		    if (developer || !Locator::playerProfileSystem::has_value() || !Locator::profileFolderSystem::has_value())
		    {
			    return;
		    }
		    const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
		    if (profile.has_value() &&
		        !Locator::profileFolderSystem::value().WritePlayerFile(gui::ToUtf16(profile->name), "weather.dat", bytes))
		    {
			    SPDLOG_LOGGER_WARN(spdlog::get("game"), "Could not write the days of the real weather");
		    }
	    },
	    // The message of the real weather goes into the list of incoming messages
	    [](std::string_view place, uint8_t picture) {
		    if (Locator::incomingMessageSystem::has_value())
		    {
			    Locator::incomingMessageSystem::value().AddWeather(gui::ToUtf16(place), picture);
		    }
	    });
}

/// The chat of a network game, and what it asks of the rest of the game
/// The human gods of the network game, as the game started or as the player joined. None out of a network game.
const std::vector<game_socket::God>* NetworkGods()
{
	if (!Locator::networkGame::has_value() || Locator::networkGame::value().Session() == nullptr)
	{
		return nullptr;
	}
	const auto& session = *Locator::networkGame::value().Session();
	const auto& start = session.GetStart();
	const auto& joined = session.GetJoined();
	return start.has_value() ? &start->gods : joined.has_value() && joined->start.has_value() ? &joined->start->gods : nullptr;
}

void EmplaceChat(bool developer)
{
	ChatSystem::Services services;
	services.submit = [](player_commands::Action action) {
		if (Locator::playerCommandSystem::has_value())
		{
			Locator::playerCommandSystem::value().Submit(std::move(action));
		}
	};
	services.localPlayer = []() -> std::optional<PlayerNames> {
		if (!Locator::handSystem::has_value())
		{
			return std::nullopt;
		}
		const auto& hands = Locator::handSystem::value();
		const auto own = hands.GetOwnPlayer();
		return hands.IsOwnPlayer(own) ? std::optional(own) : std::nullopt;
	};
	services.creatureOf = [](PlayerNames player) -> std::optional<entt::entity> {
		return Locator::playerSystem::has_value() ? Locator::playerSystem::value().GetPrimaryCreature(player) : std::nullopt;
	};
	services.players = []() {
		std::vector<PlayerNames> players;
		for (size_t slot = 0; slot < player_slots::k_MaxPlayers; ++slot)
		{
			if (const auto player = player_slots::PlayerOfSlot(slot))
			{
				players.push_back(*player);
			}
		}
		return players;
	};
	services.incoming = [](std::u16string_view line) {
		if (Locator::incomingMessageSystem::has_value())
		{
			Locator::incomingMessageSystem::value().Add(incoming_messages::Kind::Chat, line, 0);
		}
	};
	// A taunt is said as the remark of the first kind, as the original game does
	services.advisorsSay = [](uint32_t text) {
		if (Locator::guidanceSystem::has_value())
		{
			Locator::guidanceSystem::value().SayText(text, guidance::Kind::TownDesireSound);
		}
	};
	services.yackingRemark = []() {
		if (Locator::guidanceSystem::has_value())
		{
			Locator::guidanceSystem::value().SayOneOff(guidance::OneOff::QuitTheYacking);
		}
	};
	// The lines go to the chat log in the folder of the current profile. A developer's run keeps no files for its player.
	services.log = [developer](std::string_view line) {
		if (developer || !Locator::playerProfileSystem::has_value() || !Locator::profileFolderSystem::has_value())
		{
			return;
		}
		const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
		if (profile.has_value())
		{
			const auto* bytes = reinterpret_cast<const uint8_t*>(line.data());
			Locator::profileFolderSystem::value().AppendPlayerFile(gui::ToUtf16(profile->name), "chat.log",
			                                                       {bytes, line.size()});
		}
	};
	services.names = []() {
		std::map<PlayerNames, std::u16string> names;
		if (const auto* gods = NetworkGods(); gods != nullptr)
		{
			for (const auto& god : *gods)
			{
				if (const auto player = player_slots::PlayerOfSlot(god.slot))
				{
					names[*player] = gui::ToUtf16(god.name);
				}
			}
		}
		// The god of the observers has the name of the last observer that came in, so the lines of each observer have it
		if (Locator::gameEndSystem::has_value() && Locator::playerSystem::has_value())
		{
			const auto god = Locator::gameEndSystem::value().ObserversGod();
			const auto player = god.has_value() ? Locator::playerSystem::value().FindPlayer(*god) : std::nullopt;
			const auto* observers =
			    player.has_value()
			        ? Locator::entitiesRegistry::value().TryGet<const ecs::components::ObserverInterfaces>(*player)
			        : nullptr;
			if (observers != nullptr && !observers->name.empty())
			{
				names[*god] = observers->name;
			}
		}
		return names;
	};
	// The ids of the lobby accounts of the gods are their lasting numbers (deviation 220)
	services.accounts = []() {
		std::map<PlayerNames, chat::people::UserId> accounts;
		if (const auto* gods = NetworkGods(); gods != nullptr)
		{
			for (const auto& god : *gods)
			{
				const auto player = player_slots::PlayerOfSlot(god.slot);
				const auto user = god.account.has_value() ? online::lobby_ping::UserOf(*god.account) : std::nullopt;
				if (player.has_value() && user.has_value())
				{
					accounts[*player] = *user;
				}
			}
		}
		return accounts;
	};
	services.turn = []() { return Locator::time::has_value() ? Locator::time::value().GetTurn() : 0u; };
	Locator::chatSystem::emplace<ChatSystem>(std::move(services));
}

/// The gathering box talks to the ping server through the lobby (deviation 220). The number of the player is the id of
/// its lobby account. A game is not the host of a network game, so it makes no report of a host.
void EmplaceGatheringBox(bool developer)
{
	GatheringBoxSystem::Services services;
	services.ownUser = []() -> std::optional<gathering_box::UserId> {
		if (!Locator::lobbyClient::has_value())
		{
			return std::nullopt;
		}
		const auto account = Locator::lobbyClient::value().GetAccount();
		return account.has_value() ? online::lobby_ping::UserOf(account->id) : std::nullopt;
	};
	// The friends go in a file in the folder of the current profile. A developer's run keeps no files for its player.
	services.readFriends = []() -> std::vector<chat::people::FriendRecord> {
		if (!Locator::playerProfileSystem::has_value() || !Locator::profileFolderSystem::has_value())
		{
			return {};
		}
		const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
		if (!profile.has_value())
		{
			return {};
		}
		const auto bytes =
		    Locator::profileFolderSystem::value().ReadPlayerFile(gui::ToUtf16(profile->name), online::friend_list::k_FileName);
		return bytes.has_value() ? online::friend_list::Decode(*bytes) : std::vector<chat::people::FriendRecord> {};
	};
	services.writeFriends = [developer](std::span<const chat::people::FriendRecord> friends) {
		if (developer || !Locator::playerProfileSystem::has_value() || !Locator::profileFolderSystem::has_value())
		{
			return;
		}
		const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
		if (profile.has_value())
		{
			const auto text = online::friend_list::Encode(friends);
			const auto* bytes = reinterpret_cast<const uint8_t*>(text.data());
			Locator::profileFolderSystem::value().WritePlayerFile(gui::ToUtf16(profile->name), online::friend_list::k_FileName,
			                                                      {bytes, text.size()});
		}
	};
	// The error reports hide the names of the friends and of the people that the ping server tells
	services.hideName = [](std::u16string_view name) { HideNameInReports(gui::ToUtf8(name)); };
	services.showLine = [](std::u16string_view name, std::u16string_view text) {
		if (Locator::chatSystem::has_value())
		{
			Locator::chatSystem::value().ReceiveFromPingServer(name, text);
		}
	};
	// The setting of this computer makes the questions of the staff plain lines of the chat
	services.plainChat = []() {
		return Locator::computerSettingsSystem::has_value() &&
		       gathering_box::question::IsPlainChat(Locator::computerSettingsSystem::value().GetSettings().ignoreSpecial);
	};
	// The name of the player on the lobby, which is the ping server
	services.ownName = []() -> std::u16string {
		if (!Locator::lobbyClient::has_value())
		{
			return {};
		}
		const auto account = Locator::lobbyClient::value().GetAccount();
		return account.has_value() ? gui::ToUtf16(account->name) : std::u16string {};
	};
	Locator::gatheringBoxSystem::emplace<GatheringBoxSystem>(std::move(services));
	// With the address of a lobby, the lobby is the ping server
	if (Locator::lobbyClient::has_value() && Locator::lobbyClient::value().IsConfigured())
	{
		Locator::gatheringBoxSystem::value().SetPingServer(
		    std::make_unique<online::LobbyPingServer>([]() -> ecs::systems::LobbyClientSystemInterface* {
			    return Locator::lobbyClient::has_value() ? &Locator::lobbyClient::value() : nullptr;
		    }));
	}
}

} // namespace
} // namespace openblack

bool openblack::InitializeSimulation(const player_profiles::Store& profiles) noexcept
{
	// The script machine and its natives
	Locator::chlapi::emplace<CHLApi>(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                               : edition::Edition::Base);
	Locator::vm::emplace<LHVM>();
	Locator::terrainSystem::emplace<UnloadedIsland>();
	Locator::resources::emplace<Resources>();
	Locator::playerSystem::emplace<PlayerSystem>();
	Locator::entitiesRegistry::emplace<Registry>();
	Locator::drawnRegistry::emplace<DrawnRegistry>();
	Locator::handSystem::emplace<HandSystem>();
	Locator::handGrabSystem::emplace<HandGrabSystem>();
	Locator::temple::emplace<TempleInterior>();
	// The clock of day and night, and the entities of the sky, which every computer makes at this place in the order
	Locator::skyClockSystem::emplace<ecs::systems::SkyClockSystem>();
	// The mists that the scripts make and fade, whose size the turns change on every computer
	Locator::mistSystem::emplace<MistSystem>();
	Locator::alignmentSystem::emplace<AlignmentSystem>();
	Locator::cameraHelpSystem::emplace<CameraHelpSystem>();
	Locator::tutorialSkipSystem::emplace<TutorialSkipSystem>();
	Locator::playgroundTripSystem::emplace<PlaygroundTripSystem>();
	Locator::playerProfileSystem::emplace<PlayerProfileSystem>(profiles);
	Locator::profileFolderSystem::emplace<ProfileFolderSystem>(Locator::filesystem::value(), profiles.folder);
	Locator::musicMoodSystem::emplace<MusicMoodSystem>();
	// The music that the scripts start, which the world times by its turns. The scripts of each edition start the types
	// of its own table.
	Locator::scriptMusicSystem::emplace<ScriptMusicSystem>(audio::MusicTypeCountOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::templeExteriorSystem::emplace<TempleExteriorSystem>();
	Locator::templeDestructionSystem::emplace<TempleDestructionSystem>();
	Locator::computerPlayerSystem::emplace<ComputerPlayerSystem>();
	Locator::time::emplace<TimeSystem>();
	Locator::simulation::emplace<ecs::systems::SimulationSystem>();
	Locator::vegetation::emplace<VegetationSystem>();
	Locator::villageTotemSystem::emplace<VillageTotemSystem>();
	Locator::spellIconSystem::emplace<SpellIconSystem>();
	Locator::artefactSystem::emplace<ArtefactSystem>();
	// The heart of a temple makes no sound on the island of Creature Isle
	Locator::heartbeatSystem::emplace<HeartbeatSystem>(ecs::heartbeat::SilentLandOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::gameEndSystem::emplace<GameEndSystem>();
	// Each game has its own rule about the fields that can grow their crop
	Locator::fieldSystem::emplace<FieldSystem>(field_crop::WorkRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::fishFarmSystem::emplace<FishFarmSystem>();
	// Each game has its own test of the land under a building that a scaffold offers
	Locator::workshopSystem::emplace<WorkshopSystem>(ecs::scaffold_offer::LandRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// Each game has its own rule for whether an animal has played what a script gave it, and for the needs of an animal
	// that a script controls
	const auto animalEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::animalSystem::emplace<AnimalSystem>(animals::script_play::PlayedRuleOf(animalEdition),
	                                             animals::script_play::NeedsRuleOf(animalEdition));
	Locator::snowSystem::emplace<SnowSystem>();
	Locator::creatureAnimationSystem::emplace<CreatureAnimationSystem>();
	// Creature Isle has its own agenda for the help to build a house, its own rule for the actions that plan a building,
	// its own rule for the fight miracles that the hand waits for, and its own agenda for the action that starts a fire
	const auto mindEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	// In Creature Isle, a walk to a point of a creature that a script controls ignores a search that finds no route and
	// a start that fails. An eat from a food pile with food in the hand fails. The act on a thing in the hand sets the
	// mark that the creature fainted. A fight step fails while the creature is much taller or much smaller than the
	// other creature. The meal that a stroke makes the creature eat is a forced plan. A creature does not cast a creature
	// miracle at a creature in a fight. A forced plan that starts again after a hold stays forced, and a
	// creature that takes a thing from the hand does not faint. A creature that casts on itself does not walk away
	// first. In a fight, a try that fizzles costs no stamina. A walk near a fixed thing ends by the
	// distance only. A creature that is shut in tells another creature to go away. Compassion is
	// not about a town where nobody can live.
	Locator::creatureMindSystem::emplace<CreatureMindSystem>(
	    creature_build_help::RuleOf(mindEdition), creature_planned_build::RuleOf(mindEdition),
	    creature_tyke::SightingRuleOf(mindEdition), creature_friendship::FriendRuleOf(mindEdition),
	    creature_mind::FoodMiracleFeedsCreatures(mindEdition), creature_meals::HandfulExtraFood(mindEdition),
	    creature_self_fast::RuleOf(mindEdition), creature_spell_casting::FightGestureRuleOf(mindEdition),
	    creature_mind::StartFireAgendaOf(mindEdition), creature_emote::SleepWalksToClearPlace(mindEdition),
	    creature_mind::ScriptedWalkIgnoresNoRoute(mindEdition), creature_plan_actions::HeldFoodFailsEatFromPile(mindEdition),
	    creature_mind::ScriptedWalkIgnoresFailedStart(mindEdition), creature_mind::HeldActSetsFaintMark(mindEdition),
	    creature_mind::FightSizeLimitsOf(mindEdition), creature_learning::StrokeMealIsForced(mindEdition),
	    creature_plan_actions::CastSkipsFighters(mindEdition), creature_turn_order::HoldAndFaintRuleOf(mindEdition),
	    creature_mind::StaysToCastOnItself(mindEdition), creature_spell_casting::FizzlesBeforeItPays(mindEdition),
	    creature_cast_moves::StillBodyEndsWalkToFixedThing(mindEdition),
	    creature_clear_way::TellsCreaturesToGoAway(mindEdition), creature_activity::CompassionTownsOf(mindEdition));
	// In Creature Isle, the body uses no energy while the plan is to sleep at home or to rest
	Locator::creaturePhysiologySystem::emplace<CreaturePhysiologySystem>(creature_physiology::RestUsesNoEnergy(mindEdition));
	// In Creature Isle, in a cut scene only the creatures that a script controls are heard
	Locator::creatureAudioSystem::emplace<CreatureAudioSystem>(creature_audio::EditionRulesOf(mindEdition));
	Locator::creatureArtSystem::emplace<CreatureArtSystem>();
	// In Creature Isle, a kick needs the thing low and a toy ball near, and the creature knows a toy ball by its kind
	Locator::creatureObjectActionSystem::emplace<CreatureObjectActionSystem>(
	    creature_object_actions::EditionRulesOf(mindEdition));
	Locator::creatureHandSystem::emplace<CreatureHandSystem>();
	Locator::footprintSystem::emplace<FootprintSystem>();
	Locator::footpathSystem::emplace<FootpathSystem>();
	Locator::creatureSkinSystem::emplace<CreatureSkinSystem>();
	Locator::creaturePenSystem::emplace<CreaturePenSystem>();
	// The walk back into the area of a creature follows the rules of the game that the program plays
	Locator::leashSystem::emplace<LeashSystem>(creature_leash::WalkBackRulesOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// A script counts the queued hits of a fighting creature, the fighters fight, and the fight view acts, by the rules
	// of the game that the program plays
	const auto fightEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::creatureFightSystem::emplace<CreatureFightSystem>(creature_fight::HitCountOf(fightEdition),
	                                                           creature_fight::FightRulesOf(fightEdition),
	                                                           fight_view::EditionRulesOf(fightEdition));
	Locator::creatureModeSystem::emplace<CreatureModeSystem>();
	// The scrolls of the creature's room follow the rules of the game that the program plays
	Locator::creatureCaveSystem::emplace<CreatureCaveSystem>(creature_cave::ScrollRulesOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::tattooEditorSystem::emplace<TattooEditorSystem>();
	Locator::tattooMenuSystem::emplace<TattooMenuSystem>();
	Locator::filmCreatureSystem::emplace<FilmCreatureSystem>();
	Locator::cinematicDirectorSystem::emplace<CinematicDirectorSystem>(gui::ScriptFadeRulesOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::scriptControlSystem::emplace<ScriptControlSystem>();
	// In Creature Isle, the cinema bars of a task do not keep the dialogue from another task
	Locator::dialogueControlSystem::emplace<DialogueControlSystem>(ecs::systems::DialogueRulesOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::helpSpeechSystem::emplace<HelpSpeechSystem>();
	Locator::highDetailSystem::emplace<HighDetailSystem>();
	Locator::introSystem::emplace<IntroSystem>();
	Locator::boatLaunchSystem::emplace<BoatLaunchSystem>();
	Locator::walkPathSystem::emplace<WalkPathSystem>();
	Locator::puzzleGameSystem::emplace<PuzzleGameSystem>();
	Locator::puzzleTotemSystem::emplace<PuzzleTotemSystem>();
	Locator::wonderSystem::emplace<WonderSystem>();
	Locator::danceSystem::emplace<DanceSystem>();
	Locator::footballSystem::emplace<FootballSystem>();
	Locator::sharkSystem::emplace<SharkSystem>();
	Locator::dolphinSystem::emplace<DolphinSystem>();
	Locator::waterCannonSystem::emplace<WaterCannonSystem>();
	// The scripts of each edition refer to the help texts of its own text file, which has its own count. The code gives
	// the numbers of the base game, and the numbers of the edition move them to its own text file. The edition also
	// gives the time that the line of a text may fall silent before the text counts as read.
	const auto textEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	const auto helpNumbers = help_numbers::NumbersOf(textEdition);
	Locator::helpTextSystem::emplace<HelpTextSystem>(help::HelpTextCountOf(textEdition), helpNumbers,
	                                                 help::NarrationGapMsOf(textEdition));
	Locator::helpProfileSystem::emplace<HelpProfileSystem>();
	Locator::creatureHelpSystem::emplace<CreatureHelpSystem>(helpNumbers, creature_help::QuietRulesOf(textEdition));
	Locator::helpMessageSystem::emplace<HelpMessageSystem>(help_messages::SetsOf(textEdition), helpNumbers);
	Locator::guidanceSystem::emplace<GuidanceSystem>(helpNumbers);
	// In Creature Isle, the pointer does not keep a bubble that is almost gone
	Locator::tipBubbleSystem::emplace<TipBubbleSystem>(help::tip_bubble::PointerLimitOf(textEdition));
	Locator::handDemoSystem::emplace<HandDemoSystem>();
	Locator::playerCommandSystem::emplace<PlayerCommandSystem>();
	Locator::syncChecksumSystem::emplace<SyncChecksumSystem>();
	Locator::advisorSystem::emplace<AdvisorSystem>();
	Locator::soundTagSystem::emplace<SoundTagSystem>();
	Locator::chimneySmokeSystem::emplace<ChimneySmokeSystem>();
	// The count of things made goes with the world: a new land starts it again and a saved game keeps it
	Locator::thingsMadeSystem::emplace<ThingsMadeSystem>(
	    []() -> uint32_t& { return Locator::entitiesRegistry::value().Context().thingsMade; });
	Locator::abodeKnockSystem::emplace<AbodeKnockSystem>();
	// Creature Isle gives each town its own multiplier of its base influence. Also, the heart of a temple on its island
	// has the usual influence.
	const auto influenceEdition =
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::influenceSystem::emplace<InfluenceSystem>(influence_rules::TownBaseRuleOf(influenceEdition),
	                                                   influence_rules::HeartLandRuleOf(influenceEdition));
	Locator::debugCheatSystem::emplace<DebugCheatSystem>();
	Locator::townDesireSystem::emplace<TownDesireSystem>();
	// The rules of the particle effects step in the turns on every computer, also on the dedicated server
	Locator::particleRuleSystem::emplace<ParticleRuleSystem>();
	// The turns and the scripts ask for effects here. The rules of the particles serve them.
	Locator::effectRequestSystem::emplace<ecs::systems::EffectRequestSystem>([]() -> ecs::systems::EffectServerInterface* {
		return Locator::particleRuleSystem::has_value() ? &Locator::particleRuleSystem::value() : nullptr;
	});
	Locator::reactionSystem::emplace<ReactionSystem>(creature_reaction::LookOverRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// Each game has its own test of a villager that the hand drops onto a teleport stone, and of the place of a new stone
	const auto teleportEdition =
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::teleportSystem::emplace<TeleportSystem>(magic::teleport::DropRuleOf(teleportEdition),
	                                                 magic::teleport::PlaceRuleOf(teleportEdition));
	Locator::vortexSystem::emplace<VortexSystem>();
	Locator::fixedOutlineSystem::emplace<FixedOutlineSystem>();
	Locator::creatureFizzSystem::emplace<CreatureFizzSystem>();
	// The player's creature is kept under their profile's file
	// The desktop game sends each mind file that it writes to the account's files on the lobby. The page of the web game
	// sends the files of its Profiles folder itself.
	CreatureCarryOverSystem::MindWritten mindWritten;
#if !defined(__EMSCRIPTEN__)
	mindWritten = [](std::string fileName, const std::shared_ptr<const creaturemind::MindFileData>& mind) {
		if (mind == nullptr || !Locator::lobbyClient::has_value())
		{
			return;
		}
		online::creature_mind_send::SendWritten(Locator::lobbyClient::value(), std::move(fileName), *mind);
	};
#endif
	Locator::creatureCarryOverSystem::emplace<CreatureCarryOverSystem>(
	    profiles.creatureMinds, []() { return Locator::playerProfileSystem::value().CreatureFile(); }, std::move(mindWritten),
	    creature_carry_over::SkirmishTakesTyke(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                                         : edition::Edition::Base));
	// Each game has its own autosave slots, and only the base game has the slots of the previous land and the next land
	Locator::saveGameSystem::emplace<SaveGameSystem>(
	    SlotRulesOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// The creature's web page and its pictures go to the folder of the profile picked now
	Locator::creatureWebPageSystem::emplace<CreatureWebPageSystem>([]() -> std::optional<std::u16string> {
		if (!Locator::playerProfileSystem::has_value())
		{
			return std::nullopt;
		}
		const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
		return profile.has_value() ? std::optional(gui::ToUtf16(profile->name)) : std::nullopt;
	});
	Locator::tornadoSystem::emplace<TornadoSystem>();
	Locator::magicShieldSystem::emplace<MagicShieldSystem>();
	// Each game has its own test of the spot where a shrinking big forest plants a pine
	Locator::forestSystem::emplace<ForestSystem>(big_forest::PineSpotRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// Each game has its own rule for when the fireflies go out and home
	Locator::fireflySystem::emplace<FireflySystem>(fireflies::NightRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// Each game has its own rules for the hints. Creature Isle lets the player shake a seed off the hand at each place.
	const auto gestureEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::gestureSystem::emplace<GestureSystem>(gesture_hints::EditionRulesOf(gestureEdition),
	                                               gesture::SeedShakeRuleOf(gestureEdition));
	// The miracles take the gestures the gesture system recognises; the system stays the owner
	Locator::gestureEvents::reset(static_cast<GestureEventsInterface*>(&Locator::gestureSystem::value()),
	                              [](GestureEventsInterface* /*unowned*/) {});
	// Each game has its own rule about a flock miracle that lost its flock
	Locator::magicSystem::emplace<MagicSystem>(magic::flock::LostFlockRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::miracleFxSystem::emplace<MiracleFxSystem>();
	EmplaceChat(profiles.developer);
	EmplaceGatheringBox(profiles.developer);
	// Each game has its own rules about the life of a burning field and about a thing with no life in a cool fire
	const auto fireEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::fireSystem::emplace<ecs::systems::FireSystem>(fire::FieldLifeRuleOf(fireEdition),
	                                                       fire::CoolFireRuleOf(fireEdition));
	Locator::explosionSystem::emplace<ecs::systems::ExplosionSystem>();
	Locator::rewardSystem::emplace<ecs::systems::RewardSystem>();
	// In Creature Isle, the table of the script objects is larger, and a creature that a script lets go of takes notice
	// of reactions again
	const auto scriptEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::scriptObjects::emplace<ecs::systems::ScriptObjectsSystem>(
	    ecs::script_objects::PlacesOf(scriptEdition), ecs::script_objects::ReleaseRestoresNotice(scriptEdition));
	// In Creature Isle, a rock does not break an indestructible building
	Locator::buildingDamageSystem::emplace<ecs::systems::BuildingDamageSystem>(
	    ecs::building_damage_edition::EditionRulesOf(scriptEdition));
	Locator::scriptHighlightSystem::emplace<ecs::systems::ScriptHighlightSystem>();
	// The land loads and plays its turns for the game and for the dedicated server both
	Locator::landSystem::emplace<LandSystem>();
	return true;
}

void openblack::InitializePlayerInput(bool systemSaysWheel)
{
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::gameActionSystem::emplace<GameActionMap>(systemSaysWheel, edition);
}

void openblack::InitializeFirstStartOnline(const player_profiles::Store& profiles)
{
	EmplaceLobbyClient(profiles, EmplaceWebClients());
}

void openblack::ResetFirstStartOnline()
{
	// The lobby client goes before the web clients that it uses
	Locator::lobbyClient::reset();
	Locator::webSocketClient::reset();
	Locator::httpClient::reset();
}

void openblack::InitializeOnlineAndTools(const player_profiles::Store& profiles)
{
	InitializeOnline(profiles);
	// Every build has the editor: a player with the editor claim opens it in a network game. Outside a network game, a
	// developer build always opens it, and a build that players get opens it for an account with the editor right.
	Locator::editorSystem::emplace<EditorSystem>();
	if constexpr (!developer_tools::k_Built)
	{
		// A single player game must know the editor right of the account, thus the game asks the lobby for a session now
		Locator::lobbyClient::value().SignInAtStart();
	}
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	// The record of the creature minds that the developer view watches
	Locator::creatureMindLog::emplace<ecs::systems::CreatureMindLogSystem>();
#endif
	Locator::videoSystem::emplace<VideoSystem>();
}

namespace openblack
{
namespace
{
/// Starts the services of a new level. makeLand gives the level its land, at the place in the order where the land
/// changes.
template <typename MakeLand>
void InitializeLevelWith(MakeLand&& makeLand)
{
	// An encode on the encode thread reads the level that goes, thus it ends first
	if (Locator::graphicsDevice::has_value())
	{
		Locator::graphicsDevice::value().FinishWorkBeside();
	}
	// Both seeds go to 0 with every map, as the game clears them. Only a tool run can start the synced seed at another
	// value.
	Locator::gameRandom::value().SetSeeds({.synced = Locator::gameRandom::value().GetMapStartSeed(), .local = 0});
	// The game's own streams start again from the run's seed with every map too, so that the same land loaded with the
	// same seed draws the same numbers
	auto& rng = Locator::rng::value();
	rng.SetRunSeed(rng.GetRunSeed());
	// In a seeded run the machine's clock, as the game reads it, counts from 0 again with every map, from the pinned date
	if (Locator::time::has_value())
	{
		if (const auto date = Locator::time::value().GetPinnedDate(); date.has_value())
		{
			Locator::time::value().RestartClock(*date);
		}
	}
	Locator::entitiesMap::emplace<MapProduction>();
	Locator::dynamicsSystem::emplace<DynamicsSystem>();
	// What lines and the cursor meet, as the game finds them
	Locator::pickingSystem::emplace<PickingSystem>();
	// The game's own kinds of thing in the physics
	Locator::dynamicsSystem::value().SetClassHooks(std::make_unique<openblack::ecs::PhysicsGameHooks>());
	// Creature Isle has its own rules for the script states of a villager, and for the turn of a villager in high detail
	const auto villagerEdition =
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::livingActionSystem::emplace<LivingActionSystem>(ecs::villager_script_rules::EditionRulesOf(villagerEdition),
	                                                         ecs::villager_draw::HighDetailTurnOf(villagerEdition));
	// Creature Isle has its own rules for a storage pit that leaves a town, and for the fish farms of a town that goes
	Locator::townSystem::emplace<TownSystem>(ecs::town_edition::EditionRulesOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	Locator::worshipSiteSystem::emplace<WorshipSiteSystem>();
	Locator::resourceStoreSystem::emplace<ResourceStoreSystem>();
	Locator::animatedStaticSystem::emplace<AnimatedStaticSystem>();
	// The apple barrel with its worm beside the local player's storage pit
	Locator::appleBarrelSystem::emplace<AppleBarrelSystem>();
	Locator::dojoPlinthSystem::emplace<DojoPlinthSystem>();
	Locator::weatherSystem::emplace<WeatherSystem>();
	Locator::pathfindingSystem::emplace<PathfindingSystem>();
	// Where creatures can walk is sorted anew for each land, and a walk changes its speed, by the rules of the game that
	// the program plays
	const auto walkEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	Locator::creatureLocomotionSystem::emplace<CreatureLocomotionSystem>(creature_route::WalkMapRulesOf(walkEdition),
	                                                                     creature_walk_planner::SpeedRuleOf(walkEdition));
	Locator::cameraBookmarkSystem::emplace<CameraBookmarkSystem>();
	// A land starts with no camera zones
	Locator::cameraZoneSystem::emplace<CameraZoneSystem>();
	makeLand();
	// The things on the land's blocks that are drawn, near to far. The game that the program plays decides when the things
	// on open sea are drawn.
	Locator::objectDrawListSystem::emplace<ObjectDrawListSystem>(object_draw_list::OffBlockRuleOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base));
	// How the land's blocks are drawn in each frame, for the land's draw and the draw list
	Locator::landDetailSystem::emplace<LandDetailSystem>();
	Locator::cameraPathSystem::emplace<CameraPathSystem>();
}
} // namespace
} // namespace openblack

void openblack::InitializeLevel(const std::filesystem::path& path)
{
	// The mask of the land goes on its cells before the land is built. Only Creature Isle has masks.
	const auto mask = land_mask::Load(land_mask::FileOf(
	    Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base, path));
	InitializeLevelWith([&path, &mask] { Locator::terrainSystem::emplace<LandIsland>(path, mask.get()); });
}

void openblack::InitializeLevel(const LandData& land)
{
	InitializeLevelWith([&land] { Locator::terrainSystem::emplace<LandIsland>(land); });
}

void openblack::InitializeLevelOnOpenLand(OpenLandAltitudes altitudes)
{
	InitializeLevelWith([altitudes] {
		if (altitudes == OpenLandAltitudes::Kept)
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The level keeps its land with the altitudes that it has now");
			return;
		}
		const auto restored = Locator::terrainSystem::value().RestoreBuiltAltitudes();
		const auto countries = Locator::terrainSystem::value().RestoreBuiltCountries();
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "The level keeps its land: {} cells went back to their built altitude and {} to their built country",
		                   restored, countries);
	});
}

void openblack::InitializeComputerSettings(std::optional<std::filesystem::path> file)
{
	Locator::computerSettingsSystem::emplace<ComputerSettingsSystem>(std::move(file));
}

namespace
{
/// The home folder of the user, from the environment, or empty
std::string HomeFolder()
{
#if defined(_WIN32)
	const char* home = std::getenv("USERPROFILE");
#else
	const char* home = std::getenv("HOME");
#endif
	return home != nullptr ? std::string(home) : std::string {};
}
} // namespace

void openblack::InitializeErrorReports([[maybe_unused]] error_reports::Role role, [[maybe_unused]] std::string_view logFile)
{
#if defined(OPENBLACK_SENTRY)
	using namespace error_reports;
	const char* environment = std::getenv("SENTRY_DSN");
	auto dsn = ChooseDsn(environment != nullptr ? std::optional<std::string_view>(environment) : std::nullopt, BuildDsn());
#if defined(__EMSCRIPTEN__)
	// The page sends the reports with the game log that it keeps, thus the web game gives no log file
	Locator::errorReports::emplace<BrowserErrorReports>(BrowserReportSettings {
	    .dsn = dsn.value_or(std::string {}),
	    .release = ReleaseName(build_version::Semantic(), build_version::Commit()),
	    .environment = std::string(EnvironmentName(developer_tools::k_Built)),
	    .role = role,
	});
#else
	Locator::errorReports::emplace<SentryErrorReports>(SentrySettings {
	    .dsn = dsn.value_or(std::string {}),
	    .release = ReleaseName(build_version::Semantic(), build_version::Commit()),
	    .environment = std::string(EnvironmentName(developer_tools::k_Built)),
	    .role = role,
	    .attachment = LogAttachmentOf(role, logFile),
	    .databaseFolder = DatabaseFolder(logFile),
	    .homeFolder = HomeFolder(),
	});
#endif
#endif
}

void openblack::ShutDownErrorReports()
{
	Locator::errorReports::reset();
}

void openblack::SendDesyncReport(const error_reports::DesyncReport& report)
{
	// The tools find the line by its words
	if (auto logger = spdlog::get("game"))
	{
		if (report.kind == error_reports::DesyncReport::Kind::Summary)
		{
			logger->info("Desync report: summary of game {}, {} desyncs, {} not sent", report.game, report.desyncsInGame,
			             report.notSent);
		}
		else
		{
			logger->info("Desync report: key {} of game {} at turn {}, desync {} of the game", report.key, report.game,
			             report.facts.turn, report.desyncsInGame);
		}
	}
	if (Locator::errorReports::has_value())
	{
		Locator::errorReports::value().SendDesync(report);
	}
}

void openblack::ShutDownServices()
{
	// An encode on the encode thread reads the services, thus it ends first
	if (Locator::graphicsDevice::has_value())
	{
		Locator::graphicsDevice::value().FinishWorkBeside();
	}
	// The files of the creature that wait go to the disk while the services that write them are still there
	if (Locator::creatureCarryOverSystem::has_value())
	{
		Locator::creatureCarryOverSystem::value().FinishWrites();
	}
	if (Locator::creatureWebPageSystem::has_value())
	{
		Locator::creatureWebPageSystem::value().FinishWrites();
	}

	// Stop all sounds
	if (Locator::sounds::has_value())
	{
		Locator::sounds::value().StopAllSounds();
	}

	// Manually delete the assets here before BGFX renderer clears its buffers resulting in invalid handles in our assets
	if (Locator::resources::has_value())
	{
		auto& resources = Locator::resources::value();
		// Nothing more may be made on the loading threads once the renderer goes
		resources.StopLoading();
		resources.GetMeshes().Clear();
		resources.GetTextures().Clear();
		resources.GetAnimations().Clear();
		resources.GetSounds().Clear();
		// The advisors' models hold meshes of their own
		resources.GetAdvisorModels().Clear();
		// The thumbnails of the network lands hold textures of their own
		resources.GetLandThumbnails().Clear();
	}
	Locator::advisorSystem::reset();

	// The audio resources have been cleared and all sounds have been stopped. It is now safe to reset audio
	Locator::sounds::reset();
	if (Locator::audio::has_value())
	{
		Locator::audio::reset();
	}

	// The inspector goes first: its providers read the services below
	Locator::inspector::reset();
	Locator::landSystem::reset();
	// The lobby client goes before the web client that it uses, and the real-world weather before the lobby client
	Locator::realWeatherSystem::reset();
	Locator::clanCreatureSystem::reset();
	Locator::lobbyRoom::reset();
	Locator::lobbyClient::reset();
	Locator::onlineMapStore::reset();
	Locator::networkGame::reset();
	Locator::webSocketClient::reset();
	Locator::httpClient::reset();
	Locator::fightTranscript::reset();
	Locator::creatureAnimationLog::reset();
	Locator::creatureMindLog::reset();
	Locator::rendereringSystem::reset();
	Locator::dynamicsSystem::reset();
	Locator::templeDestructionSystem::reset();
	Locator::computerPlayerSystem::reset();
	Locator::pickingSystem::reset();
	Locator::editorSystem::reset();
	Locator::cameraBookmarkSystem::reset();
	Locator::cameraZoneSystem::reset();
	Locator::livingActionSystem::reset();
	Locator::townSystem::reset();
	Locator::worshipSiteSystem::reset();
	Locator::resourceStoreSystem::reset();
	Locator::animatedStaticSystem::reset();
	Locator::objectDrawListSystem::reset();
	Locator::landDetailSystem::reset();
	Locator::abodeSoundSystem::reset();
	Locator::appleBarrelSystem::reset();
	Locator::dojoPlinthSystem::reset();
	Locator::weatherSystem::reset();
	Locator::handGrabSystem::reset();
	Locator::handPressSystem::reset();
	Locator::gameKeysSystem::reset();
	Locator::handSystem::reset();
	Locator::pathfindingSystem::reset();
	Locator::creatureLocomotionSystem::reset();
	Locator::cinematicDirectorSystem::reset();
	Locator::scriptControlSystem::reset();
	Locator::dialogueControlSystem::reset();
	Locator::helpSpeechSystem::reset();
	Locator::highDetailSystem::reset();
	Locator::introSystem::reset();
	Locator::boatLaunchSystem::reset();
	Locator::walkPathSystem::reset();
	Locator::puzzleGameSystem::reset();
	Locator::puzzleTotemSystem::reset();
	Locator::wonderSystem::reset();
	Locator::danceSystem::reset();
	Locator::footballSystem::reset();
	Locator::sharkSystem::reset();
	Locator::dolphinSystem::reset();
	Locator::waterCannonSystem::reset();
	Locator::videoSystem::reset();
	Locator::helpTextSystem::reset();
	Locator::advisorVoiceSystem::reset();
	Locator::helpProfileSystem::reset();
	Locator::computerSettingsSystem::reset();
	Locator::musicMoodSystem::reset();
	Locator::scriptMusicSystem::reset();
	Locator::simulation::reset();
	Locator::profileFolderSystem::reset();
	Locator::creatureHelpSystem::reset();
	Locator::guidanceSystem::reset();
	Locator::helpMessageSystem::reset();
	Locator::tipBubbleSystem::reset();
	Locator::handDemoSystem::reset();
	Locator::playerCommandSystem::reset();
	Locator::syncChecksumSystem::reset();
	Locator::influenceSystem::reset();
	Locator::debugCheatSystem::reset();
	Locator::chimneySmokeSystem::reset();
	Locator::thingsMadeSystem::reset();
	Locator::abodeKnockSystem::reset();
	Locator::rainSystem::reset();
	Locator::snowfallSystem::reset();
	Locator::waterRingSystem::reset();
	Locator::designedWaterfallSystem::reset();
	Locator::filmCreatureSystem::reset();
	Locator::tattooMenuSystem::reset();
	Locator::tattooEditorSystem::reset();
	Locator::creatureCaveSystem::reset();
	Locator::creatureModeSystem::reset();
	Locator::creatureFightSystem::reset();
	Locator::leashSystem::reset();
	Locator::creatureMindSystem::reset();
	Locator::creaturePhysiologySystem::reset();
	Locator::creaturePenSystem::reset();
	Locator::creatureSkinSystem::reset();
	Locator::creatureHairSystem::reset();
	Locator::footprintSystem::reset();
	Locator::footpathSystem::reset();
	Locator::creatureAudioSystem::reset();
	Locator::creatureArtSystem::reset();
	Locator::creatureObjectActionSystem::reset();
	Locator::creatureHandSystem::reset();
	Locator::creatureAnimationSystem::reset();
	Locator::snowSystem::reset();
	Locator::fieldSystem::reset();
	Locator::fishFarmSystem::reset();
	Locator::workshopSystem::reset();
	Locator::animalSystem::reset();
	Locator::soundTagSystem::reset();
	Locator::villageTotemSystem::reset();
	Locator::spellIconSystem::reset();
	Locator::artefactSystem::reset();
	Locator::heartbeatSystem::reset();
	Locator::gameEndSystem::reset();
	Locator::townDesireSystem::reset();
	Locator::miracleFxSystem::reset();
	Locator::pauseTextSystem::reset();
	Locator::incomingMessageSystem::reset();
	Locator::chatSystem::reset();
	Locator::gatheringBoxSystem::reset();
	Locator::fireSystem::reset();
	Locator::explosionSystem::reset();
	Locator::floatingNumberSystem::reset();
	Locator::rewardSystem::reset();
	Locator::scriptObjects::reset();
	Locator::buildingDamageSystem::reset();
	Locator::scriptHighlightSystem::reset();
	Locator::magicSystem::reset();
	Locator::gestureEvents::reset();
	Locator::reactionSystem::reset();
	Locator::teleportSystem::reset();
	Locator::vortexSystem::reset();
	Locator::fixedOutlineSystem::reset();
	Locator::creatureFizzSystem::reset();
	Locator::liquidParticleSystem::reset();
	Locator::landShadeSystem::reset();
	Locator::creatureWebPageSystem::reset();
	Locator::creatureCarryOverSystem::reset();
	Locator::saveGameSystem::reset();
	Locator::tornadoSystem::reset();
	Locator::magicShieldSystem::reset();
	Locator::forestSystem::reset();
	Locator::fireflySystem::reset();
	Locator::gestureSystem::reset();
	Locator::effectRequestSystem::reset();
	Locator::particleSystem::reset();
	Locator::particleRuleSystem::reset();
	Locator::terrainSystem::reset();
	Locator::filesystem::reset();
	Locator::gameActionSystem::reset();

	Locator::oceanSystem::reset();
	Locator::skySystem::reset();
	Locator::skyClockSystem::reset();
	Locator::cameraHelpSystem::reset();
	Locator::turnCheerSystem::reset();
	Locator::ownReportSystem::reset();
	Locator::cameraPathSystem::reset();
	Locator::cloudSystem::reset();
	Locator::mistSystem::reset();
	Locator::villageLightSystem::reset();
	Locator::tutorialSkipSystem::reset();
	Locator::playgroundTripSystem::reset();
	Locator::templeExteriorSystem::reset();
	Locator::temple::reset();
	Locator::vegetation::reset();
	Locator::alignmentSystem::reset();
	Locator::playerProfileSystem::reset();
	Locator::playerSystem::reset();
	Locator::debugGui::reset();
	// The map listens to the registry's signals, so it goes first: a map left behind would later let go of signals of a
	// registry that is gone
	Locator::entitiesMap::reset();
	Locator::drawnRegistry::reset();
	Locator::entitiesRegistry::reset();
	Locator::rendererRequests::reset();
	Locator::rendererInterface::reset();
	Locator::windowing::reset();
	Locator::inputDevice::reset();
	Locator::events::reset();
	Locator::camera::reset();
	Locator::config::reset();
	Locator::edition::reset();
	Locator::infoConstants::reset();
	Locator::infoExtras::reset();
	Locator::profiler::reset();
	Locator::mainThreadQueue::reset();
	Locator::workerPools::reset();

	Locator::vm::reset();
	Locator::gameRandom::reset();
	Locator::rng::reset();
	// The music and the ambience of the land go last. The sounds are gone, so the music does not stop again.
	Locator::gameAudioSystem::reset();
	// The logs of a tool's run go last, because the systems above can write to them until they go
	Locator::toolRunSystem::reset();
}

bool openblack::StartInspector([[maybe_unused]] uint16_t port)
{
#if defined(OPENBLACK_INSPECTOR)
	return StartInspector(port, nullptr);
#else
	SPDLOG_LOGGER_ERROR(spdlog::get("game"), "This build has no inspector: configure with OPENBLACK_INSPECTOR on");
	return false;
#endif
}

#if defined(OPENBLACK_INSPECTOR)
bool openblack::StartInspector(uint16_t port, std::unique_ptr<inspector::GameSeamInterface> seam)
{
	std::string error;
	auto server = inspector::Server::Listen(port, error);
	if (server == nullptr)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The inspector couldn't start: {}", error);
		return false;
	}
	// The fights keep a transcript for the inspector's tools
	Locator::fightTranscript::emplace<ecs::systems::FightTranscriptSystem>();
	// The creatures' bodies keep a log of their clips for the inspector's tools
	Locator::creatureAnimationLog::emplace<ecs::systems::CreatureAnimationLogSystem>();
	Locator::inspector::emplace<ecs::systems::InspectorSystem>(std::move(server), std::move(seam));
	return true;
}
#endif
