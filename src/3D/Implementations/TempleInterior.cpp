/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "TempleInterior.h"

#include <cmath>
#include <cstdio>
#include <ctime>

#include <array>
#include <chrono>
#include <unordered_map>
#include <utility>

#include <InstantSaves.h>
#include <PackFile.h>
#include <SaveSlots.h>
#include <fmt/format.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <spdlog/spdlog.h>

#include "3D/CameraPath.h"
#include "3D/CreatureCaveEffects.h"
#include "3D/CreatureCaveTrophies.h"
#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/TempleChallengeRoom.h"
#include "3D/TempleSaveGameRoom.h"
#include "3D/TempleScreenInterface.h"
#include "3D/TempleScrolls.h"
#include "3D/TempleSigns.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/FightCameraModel.h"
#include "Camera/ScriptCameraModel.h"
#include "Camera/TempleCameraModel.h"
#include "Camera/TemplePress.h"
#include "Camera/WorldCamera.h"
#include "Common/EventManager.h"
#include "Common/MachineClock.h"
#include "Common/PortableRotations.h"
#include "Creature/CreatureCave.h"
#include "ECS/Archetypes/GlowArchetype.h"
#include "ECS/ChallengeRecords.h"
#include "ECS/Components/ChallengeRecord.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureCaveSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/GameKeysSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/Implementations/CameraPathSystem.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gui/GameFont.h"
#include "Gui/ScreenFade.h"
#include "Gui/TextDatabase.h"
#include "Gui/ToolTips.h"
#include "InfoConstants.h"
#include "Input/GameActionMapInterface.h"
#include "Input/InputDeviceInterface.h"
#include "Locator.h"
#include "Magic/DispenserRules.h"
#include "Magic/MagicTables.h"
#include "Magic/MiracleVisuals.h"
#include "Particles/DrawnEffectSteps.h"
#include "Resources/RawSources.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"
#include "Temple/TempleControlNames.h"
#include "Temple/TempleHelpScripts.h"
#include "Temple/TempleRoomAccess.h"
#include "Temple/TempleRoomSave.h"
#include "Visual/DetailLevel.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack;

using Indoors = TempleRoom;
const std::unordered_multimap<Indoors, std::string_view> k_TempleInteriorParts {
    {Indoors::Challenge, "challenge_l3d"},
    // {"challengelo_l3d", Indoors::ChallengeLO},
    {Indoors::Challenge, "challengedome_l3d"},
    {Indoors::Challenge, "challengefloor_l3d"},
    // {"challengefloorlo_l3d", Indoors::ChallengeFloorLO},
    {
        Indoors::CreatureCave,
        "creature_l3d",
    },
    // {"creaturelo_l3d", Indoors::CreatureCaveLO},
    {Indoors::CreatureCave, "creaturewater_l3d"},
    // {"creaturewaterlo_l3d", Indoors::CreatureCaveWaterLO},
    {Indoors::Credits, "credits_l3d"},
    // {"creditslo_l3d", Indoors::CreditsLO},
    {Indoors::Credits, "creditsdome_l3d"},
    {Indoors::Credits, "creditsfloor_l3d"},
    // {"creditsfloorlo_l3d", Indoors::CreditsFloorLO},
    {Indoors::Main, "main_l3d"},
    // {"mainlo_l3d", Indoors::MainLO},
    {Indoors::Main, "mainfloor_l3d"},
    // {"mainfloorlo_l3d", Indoors::MainFloorLO},
    {Indoors::Main, "mainwater_l3d"},
    // {"mainwaterlo_l3d", Indoors::MainWaterLO},
    // {"movement_l3d", Indoors::Movement}, // Navmesh
    {Indoors::Multi, "multi_l3d"},
    // {"multilo_l3d", Indoors::MultiLO},
    {Indoors::Multi, "multidome_l3d"},
    {Indoors::Multi, "multifloor_l3d"},
    // {"multifloorlo_l3d", Indoors::MultiFloorLO},
    {Indoors::Options, "options_l3d"},
    // {"optionslo_l3d", Indoors::OptionsLO},
    {Indoors::Options, "optionsdome_l3d"},
    {Indoors::Options, "optionsfloor_l3d"},
    // {"optionsfloorlo_l3d", Indoors::OptionsFloorLO},
    {Indoors::SaveGame, "savegame_l3d"},
    // {"savegamelo_l3d", Indoors::SaveGameLO},
    {Indoors::SaveGame, "savegamedome_l3d"},
    {Indoors::SaveGame, "savegamefloor_l3d"},
    // {"savegamefloorlo_l3d", Indoors::SaveGameFloorLO},
};

const std::unordered_map<Indoors, std::string_view> k_TempleInteriorGlows {
    {Indoors::Challenge, "challenge"},   //
    {Indoors::CreatureCave, "creature"}, //
    {Indoors::Credits, "credits"},       //
    {Indoors::Main, "main"},             //
    {Indoors::Multi, "multi"},           //
    {Indoors::Options, "options"},       //
    {Indoors::SaveGame, "savegame"},     //
};

inline void addRoomToRegistry(ecs::Registry& registry, std::string_view assetName, Indoors templeRoom, glm::vec3 position,
                              glm::mat3 rotation, glm::vec3 scale)
{
	auto meshId = entt::hashed_string(fmt::format("temple/interior/{}", assetName).c_str());
	// "<room>_l3d" is the room itself and "<room>floor_l3d" its floor
	const auto roomName = k_TempleInteriorGlows.at(templeRoom);
	auto mesh = ecs::components::TempleInteriorMesh::Other;
	if (assetName == fmt::format("{}_l3d", roomName))
	{
		mesh = ecs::components::TempleInteriorMesh::Room;
	}
	else if (assetName == fmt::format("{}floor_l3d", roomName))
	{
		mesh = ecs::components::TempleInteriorMesh::Floor;
	}
	else if (assetName == fmt::format("{}water_l3d", roomName) && templeRoom == Indoors::CreatureCave)
	{
		mesh = ecs::components::TempleInteriorMesh::Water;
	}
	else if (assetName == fmt::format("{}water_l3d", roomName) && templeRoom == Indoors::Main)
	{
		mesh = ecs::components::TempleInteriorMesh::Pool;
	}
	auto entity = registry.Create();
	registry.Assign<ecs::components::TempleInteriorPart>(entity, templeRoom, mesh);
	registry.Assign<ecs::components::Transform>(entity, position, rotation, scale);
	registry.Assign<ecs::components::Mesh>(entity, meshId, static_cast<int8_t>(0), static_cast<int8_t>(0));
}

inline void addGlowsToRegistry(ecs::Registry& registry, Indoors templeRoom)
{
	const auto& glowManager = Locator::resources::value().GetGlows();
	const auto glowId =
	    entt::hashed_string(fmt::format("temple/interior/glow/{}", k_TempleInteriorGlows.at(templeRoom)).c_str());
	const auto glows = glowManager.Handle(glowId);
	for (const auto& glow : glows->emitters)
	{
		ecs::archetypes::GlowArchetype::Create(registry, glow, templeRoom);
	}
}

namespace
{
/// The interface lock of the hand of this computer ends (see hand_send_wait::LockEnd)
void EndHandInterfaceLock()
{
	if (Locator::handSystem::has_value())
	{
		Locator::handSystem::value().EndOwnInterfaceLock();
	}
}

/// All the boxes of the game close, and the interface comes back. This ends the action of the hand.
void CloseAllBoxes()
{
	if (Locator::cinematicDirectorSystem::has_value())
	{
		Locator::cinematicDirectorSystem::value().AllBoxesClosed();
	}
	else
	{
		EndHandInterfaceLock();
	}
}

/// How far through its swing the main room's door is before the room behind it is drawn
constexpr float k_MainRoomOpenSwing = 0.01f;

/// The creature's room slides the waterfall's texture through this much of a slide each millisecond, and the slide
/// across ten of the texture
constexpr float k_WaterfallSlidePerMillisecond = 2.1e-5f;
constexpr float k_WaterfallSlideLength = -10.0f;
/// The creature's room's sounds: the water at the waterfall's foot, and the fire where the creature stands, the
/// second place movement.l3d marks
constexpr glm::vec3 k_CreatureCaveWaterSound {160.0f, -45.0f, -30.0f};
constexpr size_t k_CreatureCaveFirePlace = 1;

/// The fire of the creature's room, the second place movement.l3d marks
std::optional<glm::vec3> CreatureCaveFire()
{
	const entt::id_type movement = entt::hashed_string("temple/interior/movement_l3d").value();
	auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(movement) || meshes.Handle(movement)->GetExtraMetrics().size() <= k_CreatureCaveFirePlace)
	{
		return std::nullopt;
	}
	return glm::vec3(meshes.Handle(movement)->GetExtraMetrics()[k_CreatureCaveFirePlace][3]);
}

void PlayDoorSound(entt::id_type sound)
{
	// The game plays the doors' sounds without a place. A door sound does not start again while it plays.
	if (Locator::sounds::has_value())
	{
		audio::StartGameSoundEffect(sound, {.voicePlayType = pack::AudioBankLoop::Once});
	}
}

void PlayToggleSound(entt::id_type sound, uint32_t pitchPercent, uint32_t ownerNumber)
{
	// The game plays the buttons' sounds without a place
	if (Locator::sounds::has_value())
	{
		audio::StartGameSoundEffect(
		    sound, {.pitchPercent = pitchPercent, .voiceOwner = audio::VoiceOwner::Number, .ownerNumber = ownerNumber});
	}
}
} // namespace

TempleInterior::TempleInterior()
    : _rooms(std::make_unique<ecs::Registry>())
    , _doors(PlayDoorSound)
    , _toggles(PlayToggleSound)
{
}

namespace
{
/// A file of the saved games' pictures in the player's folder
std::optional<std::vector<uint8_t>> ReadSavedGamePicture(std::string_view fileName)
{
	return Locator::saveGameSystem::has_value() ? Locator::saveGameSystem::value().ReadPictureFile(fileName) : std::nullopt;
}

/// The saved games of the player's folder, as the save game room's scroll lists them
std::vector<TempleScrolls::SavedGame> ReadScrollSavedGames()
{
	std::vector<TempleScrolls::SavedGame> savedGames;
	for (const auto& saved : Locator::saveGameSystem::value().Slots())
	{
		savedGames.push_back({.date = saved.date, .name = saved.name});
	}
	return savedGames;
}

/// What the rooms' scrolls tell of the game: the world's statistics, the time played and the creature, and made up for
/// the rest
TempleScrolls::Facts GatherScrollFacts(std::span<const TempleScrolls::SavedGame> savedGames)
{
	auto facts = TempleScrolls::Facts::Mock();
	if (Locator::gameActionSystem::has_value())
	{
		const auto bindings = Locator::gameActionSystem::value().GetKeyBindings();
		facts.bindings.assign(bindings.begin(), bindings.end());
	}
	// The world scroll tells the player at this machine of the world and their people
	const auto local = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	const auto world = player_statistics::World(local);
	facts.population = world.population;
	facts.believersPercent = world.believersPercent;
	facts.malePercent = world.malePercent;
	facts.deaths = world.deaths;
	facts.births = world.births;
	facts.sacrifices = world.sacrifices;
	facts.buildings = world.buildings;
	facts.wonders = world.wonders;
	facts.disciples = world.disciples;
	facts.discipleKinds = world.discipleKinds;
	// The challenge room's scroll lists the player's challenges as their scripts recorded them
	if (Locator::entitiesRegistry::has_value())
	{
		auto listing = ecs::challenge_records::List(Locator::entitiesRegistry::value());
		facts.challengesDiscovered = listing.discovered;
		facts.challengesCompleted = listing.completed;
		facts.challenges = std::move(listing.titles);
	}
	// The save game room's scroll: the time the player played in all their games, how many times they saved and loaded
	// in the room, and the saved games the room lists
	if (Locator::playerProfileSystem::has_value())
	{
		auto& profiles = Locator::playerProfileSystem::value();
		facts.timePlayed = std::chrono::seconds(profiles.TimePlayed(static_cast<int64_t>(std::time(nullptr))));
		if (const auto profile = profiles.GetCurrentProfile(); profile.has_value())
		{
			facts.saveCount = static_cast<int32_t>(profile->statistics.saves);
			facts.loadCount = static_cast<int32_t>(profile->statistics.loads);
		}
	}
	facts.savedGames.assign(savedGames.begin(), savedGames.end());
	// The creature's scrolls tell of the player's own creature, and are blank without one
	if (Locator::creatureCaveSystem::has_value())
	{
		const auto snapshot = Locator::creatureCaveSystem::value().Snapshot();
		facts.creature = snapshot.has_value() ? std::optional(creature_cave::FactsOf(*snapshot)) : std::nullopt;
		// What the creature counts of its life: the people, animals and creatures it killed, its fights and the fights it
		// won, its poos and the mushrooms it ate
		if (facts.creature.has_value())
		{
			const auto tallies = player_statistics::CreatureTalliesOf(local);
			facts.creature->tallies = {
			    static_cast<int32_t>(tallies.peopleKilled),    static_cast<int32_t>(tallies.animalsKilled),
			    static_cast<int32_t>(tallies.creaturesKilled), static_cast<int32_t>(tallies.battlesFought),
			    static_cast<int32_t>(tallies.battlesWon),      static_cast<int32_t>(tallies.poos),
			    static_cast<int32_t>(tallies.mushroomsEaten),
			};
			// In Creature Isle, the scrolls also tell of the first tyke of the creature, with the tyke's own counts
			const auto tyke = Locator::creatureCaveSystem::value().TykeSnapshot();
			facts.tyke = tyke.has_value() ? std::optional(creature_cave::FactsOf(*tyke)) : std::nullopt;
		}
	}
	// The library's help scrolls list the tips that the player read on the signs, by their categories
	if (Locator::scriptHighlightSystem::has_value())
	{
		const auto& tips = Locator::scriptHighlightSystem::value().GetTipsRead();
		for (uint32_t category = 0; category < facts.libraryHelp.size(); ++category)
		{
			const auto read = tips.In(category);
			facts.libraryHelp.at(category).assign(read.begin(), read.end());
		}
	}
	// The library's last scroll shows the help texts that the scripts showed
	if (Locator::helpTextSystem::has_value())
	{
		facts.history = &Locator::helpTextSystem::value().GetStoryHistory();
	}
	return facts;
}
} // namespace

const std::vector<TemplePerson>& TempleInterior::GetPeople() const
{
	static const std::vector<TemplePerson> k_Nobody;
	// The lowest detail levels draw no worshippers
	const bool shown = Locator::config::value().detail.templePeople;
	return _people != nullptr && shown ? _people->GetDrawn() : k_Nobody;
}

glm::mat4 TempleInterior::GetPlacement() const
{
	return glm::translate(glm::mat4(1.0f), _templePosition) * portable_math::EulerAngleY(_templeRotation.y);
}

void TempleInterior::SetInterface(TempleScreenInterface* interface)
{
	_interface = interface;
	_scrolls.reset();
	// The texts and the font of another interface write the scrolls differently
	_keptScrolls = {};
	_signs.reset();
	_challengeRoom.reset();
	_saveGameRoom.reset();
	_savedGamesRead.reset();
	_saveGameQuestion.reset();
	_text.clear();
	if (_active)
	{
		CreateScrolls();
	}
}

void TempleInterior::CreateScrolls()
{
	if (_interface == nullptr)
	{
		return;
	}
	ReadRoomPictures();
	// Each visit reads the saved games of the player's folder again
	_scrollSavedGames.Forget();
	_scrolls = std::make_unique<TempleScrolls>(_interface->GetTexts(), _interface->GetFont(), _roomPictures->parchment);
	_scrolls->Create(ScrollFacts(), std::move(_keptScrolls), _keptScrollPositions);
	_signs = std::make_unique<TempleSigns>(_interface->GetTexts(), _interface->GetFont());

	// The main room finds the buttons of what the map shows as it is set up
	auto& meshes = Locator::resources::value().GetMeshes();
	const entt::id_type mainMeshId = entt::hashed_string("temple/interior/main_l3d").value();
	std::vector<std::string> names;
	if (meshes.Contains(mainMeshId))
	{
		for (const auto& subMesh : meshes.Handle(mainMeshId)->GetSubMeshes())
		{
			names.push_back(subMesh->GetName());
		}
	}
	_toggles.Find(names);

	// Each room finds its controls
	_controlSubMeshes.clear();
	for (const auto& [room, name] : k_TempleInteriorGlows)
	{
		const entt::id_type meshId = entt::hashed_string(fmt::format("temple/interior/{}_l3d", name).c_str()).value();
		if (!meshes.Contains(meshId))
		{
			continue;
		}
		std::vector<std::string> roomNames;
		for (const auto& subMesh : meshes.Handle(meshId)->GetSubMeshes())
		{
			roomNames.push_back(subMesh->GetName());
		}
		_controlSubMeshes[room] = temple::controls::SubMeshes(room, roomNames);
	}

	// The challenge room finds its pictures, frames and buttons
	_challengeRoom = std::make_unique<TempleChallengeRoom>();
	const entt::id_type challengeMeshId = entt::hashed_string("temple/interior/challenge_l3d").value();
	if (meshes.Contains(challengeMeshId))
	{
		_challengeRoom->Find(*meshes.Handle(challengeMeshId));
	}

	// The save game room finds its pictures and buttons and makes the empty picture from its colours and alpha once. It
	// reads the small pictures of the saved games and their list when they changed after the last visit.
	if (_saveGameRoom == nullptr)
	{
		_saveGameRoom = std::make_unique<TempleSaveGameRoom>();
		_savedGamesRead.reset();
		const entt::id_type saveGameMeshId = entt::hashed_string("temple/interior/savegame_l3d").value();
		if (meshes.Contains(saveGameMeshId))
		{
			_saveGameRoom->Find(*meshes.Handle(saveGameMeshId));
		}
		if (_roomPictures->emptyPicture.has_value())
		{
			_saveGameRoom->SetEmptyPicture(*_roomPictures->emptyPicture);
		}
	}
	ReadSavedGamesWhenChanged();
}

void TempleInterior::ReadSavedGamesWhenChanged()
{
	if (_saveGameRoom == nullptr)
	{
		return;
	}
	// With no save system, the room reads at each visit
	std::optional<temple::save_game_room::SavedGamesStamp> now;
	if (Locator::saveGameSystem::has_value())
	{
		now = Locator::saveGameSystem::value().GetSavedGamesStamp();
		if (!temple::save_game_room::ReadsSavedGamesAgain(_savedGamesRead, *now))
		{
			return;
		}
	}
	_saveGameRoom->ReadSmallPictures(ReadSavedGamePicture);
	ListSavedGames();
	_savedGamesRead = now;
}

void TempleInterior::ReadRoomPictures()
{
	if (_roomPictures.has_value())
	{
		return;
	}
	auto& pictures = _roomPictures.emplace();
	// The parchment every scroll is written on. The texture cache holds the bytes of each file.
	const auto parchment = resources::raw_sources::Acquire("ChallengeScroll");
	pictures.parchment.assign(parchment.Bytes().begin(), parchment.Bytes().end());
	// The empty picture of the save game room, from its colours and alpha
	const auto colours = resources::raw_sources::Acquire("PictureTexture");
	const auto alpha = resources::raw_sources::Acquire("PictureTexturea");
	if (!colours.Empty() && !alpha.Empty())
	{
		const auto rgb = colours.Bytes();
		const auto a = alpha.Bytes();
		const size_t texels = std::min(rgb.size() / 3, a.size());
		auto& rgba = pictures.emptyPicture.emplace(texels * 4);
		for (size_t i = 0; i < texels; ++i)
		{
			rgba[(i * 4) + 0] = rgb[(i * 3) + 0];
			rgba[(i * 4) + 1] = rgb[(i * 3) + 1];
			rgba[(i * 4) + 2] = rgb[(i * 3) + 2];
			rgba[(i * 4) + 3] = a[i];
		}
	}
}

void TempleInterior::PrepareScrolls()
{
	if (_interface == nullptr || _scrolls != nullptr)
	{
		return;
	}
	ReadRoomPictures();
	TempleScrolls scrolls(_interface->GetTexts(), _interface->GetFont(), _roomPictures->parchment);
	scrolls.Create(ScrollFacts(), std::move(_keptScrolls), _keptScrollPositions);
	_keptScrolls = scrolls.TakeTextures();
}

void TempleInterior::ListSavedGames()
{
	if (_saveGameRoom == nullptr)
	{
		return;
	}
	std::vector<TempleSaveGameRoom::Save> saves;
	if (Locator::saveGameSystem::has_value())
	{
		for (const auto& saved : Locator::saveGameSystem::value().Slots())
		{
			saves.push_back({.slot = saved.slot % 100, .name = saved.name, .date = saved.date});
		}
	}
	_saveGameRoom->SetSaves(std::move(saves));
}

TempleScrolls::Facts TempleInterior::ScrollFacts()
{
	if (!Locator::saveGameSystem::has_value())
	{
		return GatherScrollFacts({});
	}
	// The scrolls ask for their facts in each frame. The game reads the saved games of the player's folder only when
	// they changed.
	const auto& saveGames = Locator::saveGameSystem::value();
	return GatherScrollFacts(_scrollSavedGames.Get(saveGames.GetSavedGamesStamp(), ReadScrollSavedGames));
}

temple::save_game_room::View TempleInterior::SaveGameRoomView() const
{
	// A network game never saves
	return {.closeUp = _cameraModel != nullptr && _cameraModel->GetSubMeshZoom() == 1.0f,
	        .pictureLookedAt = _saveGameRoom != nullptr && _saveGameRoom->IsPictureLookedAt(),
	        .keptInRoom = _lock.GetRoom().has_value(),
	        .multiplayer = Locator::time::has_value() && Locator::time::value().IsNetworkGame()};
}

void TempleInterior::AskAboutSlot(temple::save_game_room::Click click, uint32_t slot)
{
	using Click = temple::save_game_room::Click;
	if (_interface == nullptr || _saveGameRoom == nullptr || click == Click::Nothing || click == Click::LookCloser)
	{
		return;
	}
	if (_interface->IsSaveBoxActive())
	{
		return;
	}
	const auto& texts = _interface->GetTexts();
	_saveGameQuestion = SaveGameQuestion {.click = click, .slot = slot};
	switch (click)
	{
	case Click::AskLoad:
		_interface->AskSaveQuestion(std::u16string(texts.Get("HELP_TEXT_ROOM_CITADEL_SAVEGAME_ROOM_LOADREQUEST")));
		break;
	case Click::AskOverwrite:
		_interface->AskSaveQuestion(std::u16string(texts.Get("HELP_TEXT_ROOM_CITADEL_SAVEGAME_ROOM_SAVEREQUEST")));
		break;
	case Click::AskDelete:
		_interface->AskSaveQuestion(std::u16string(texts.Get("HELP_TEXT_ROOM_CITADEL_SAVEGAME_ROOM_DELETEREQUEST")));
		break;
	case Click::AskName:
		// A new save's name starts empty
		_interface->AskSaveName(u"");
		break;
	default:
		break;
	}
	input::Device().StartTextInput();
}

void TempleInterior::UpdateSaveGameRoom()
{
	using Click = temple::save_game_room::Click;
	using Answer = TempleScreenInterface::SaveAnswer;
	if (_saveGameRoom == nullptr || _interface == nullptr)
	{
		return;
	}
	// The empty pictures show the half for the player's alignment
	if (Locator::playerSystem::has_value() && Locator::alignmentSystem::has_value())
	{
		const auto local =
		    (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE);
		_saveGameRoom->SetAlignment(Locator::alignmentSystem::value().GetPlayerAlignment(local));
	}
	const auto answer = _interface->TakeSaveAnswer();
	if (!answer.has_value() || !_saveGameQuestion.has_value())
	{
		return;
	}
	const auto question = *_saveGameQuestion;
	_saveGameQuestion.reset();
	// A message's OK answers no question
	if (*answer == Answer::No || *answer == Answer::Cancelled || *answer == Answer::Ok)
	{
		return;
	}
	switch (question.click)
	{
	case Click::AskOverwrite:
		// Yes to saving over a save asks for its name, the box holding the save's name
		_saveGameQuestion = SaveGameQuestion {.click = Click::AskName, .slot = question.slot};
		_interface->AskSaveName(_saveGameRoom->SaveName(question.slot).value_or(std::u16string_view()));
		return;
	case Click::AskName:
		SaveIntoSlot(question.slot, _interface->GetSaveName(), gamesave::RoomSave::Chosen);
		return;
	case Click::AskLoad:
		// Before a load of the previous land or the next land, the room saves the land that is open into the other of the
		// two slots, so that the player can come back to it. The save has the name of that slot.
		// Creature Isle has no slots for the previous land and the next land, so its room saves nothing before a load.
		if (const auto& rules = Locator::saveGameSystem::has_value() ? Locator::saveGameSystem::value().GetSlotRules()
		                                                             : gamesave::k_BaseSlotRules;
		    const auto before = gamesave::SaveBeforeRoomLoad(question.slot, rules))
		{
			const auto name = Locator::helpTextSystem::has_value()
			                      ? Locator::helpTextSystem::value().GetWords(
			                            Locator::helpTextSystem::value().FromBase(rules.nameTexts.at(*before)))
			                      : std::u16string {};
			SaveIntoSlot(*before, name, gamesave::RoomSave::BeforeLoad);
		}
		if (Locator::playerProfileSystem::has_value())
		{
			Locator::playerProfileSystem::value().CountLoad();
		}
		if (_scrolls != nullptr)
		{
			_scrolls->Rewrite(TempleScrolls::Content::SaveGame, ScrollFacts());
		}
		// The rest of the frame and its draw use the world that the player has now. The game loads the slot at the end
		// of the frame, as for the quick load.
		if (Locator::saveGameSystem::has_value())
		{
			Locator::saveGameSystem::value().AskLoad(question.slot);
		}
		return;
	case Click::AskDelete:
		if (Locator::saveGameSystem::has_value())
		{
			Locator::saveGameSystem::value().Delete(question.slot);
		}
		ListSavedGames();
		if (_scrolls != nullptr)
		{
			_scrolls->Rewrite(TempleScrolls::Content::SaveGame, ScrollFacts());
		}
		return;
	default:
		return;
	}
}

void TempleInterior::SaveIntoSlot(uint32_t slot, std::u16string_view name, gamesave::RoomSave why)
{
	if (!Locator::saveGameSystem::has_value() || _saveGameRoom == nullptr)
	{
		return;
	}
	const bool startsLoadHelp = gamesave::RoomSaveStartsLoadHelp(why, _saveGameRoom->HasSave(slot));
	// A save that fails is not listed and not counted
	if (!Locator::saveGameSystem::value().Save(slot, name))
	{
		ListSavedGames();
		return;
	}
	if (Locator::playerProfileSystem::has_value())
	{
		Locator::playerProfileSystem::value().CountSave();
	}
	ListSavedGames();
	_saveGameRoom->ReadPicturesAfterSave(slot, ReadSavedGamePicture);
	if (_scrolls != nullptr)
	{
		_scrolls->Rewrite(TempleScrolls::Content::SaveGame, ScrollFacts());
	}
	// A save into an empty slot, or a save before a load, starts the help on loading
	if (startsLoadHelp)
	{
		temple_help::GameScripts scripts;
		temple_help::SavedIntoEmptySlot(scripts);
	}
}

bool TempleInterior::HoldControl(bool pressed, float mouseY)
{
	const auto hit = GetCursorHit();
	const auto hoveredMainSubMesh =
	    hit.has_value() && hit->room == TempleRoom::Main ? hit->subMesh : std::optional<uint32_t> {};
	// While a question or the name box is up, the save game room's controls take no clicks
	const bool boxUp = _interface != nullptr && _interface->IsSaveBoxActive();
	_roomPress.Step(pressed, hit.has_value() && hit->subMesh.has_value() && IsControl(hit->room, *hit->subMesh), boxUp);
	bool held = _toggles.Hold(pressed, hoveredMainSubMesh);
	if (_scrolls != nullptr)
	{
		std::optional<TempleScrolls::Focus> focus;
		held = _scrolls->Hold(pressed, mouseY, hit, ScrollFacts(), focus) || held;
		if (focus.has_value() && _cameraModel != nullptr)
		{
			_cameraModel->LookAtSubMesh(focus->position, focus->lookAt);
			if (_challengeRoom != nullptr)
			{
				_challengeRoom->LookedAtScroll();
			}
			if (_saveGameRoom != nullptr)
			{
				_saveGameRoom->LookedAtScroll();
			}
			// Sent to look at a scroll, the camera starts the scroll's help
			if (const auto content = _scrolls->GetFocusedContent(); content.has_value())
			{
				temple_help::GameScripts scripts;
				temple_help::LookAtScroll(scripts, *content);
			}
		}
	}
	if (_challengeRoom != nullptr && _cameraModel != nullptr)
	{
		const auto hoveredChallengeSubMesh =
		    hit.has_value() && hit->room == TempleRoom::Challenge ? hit->subMesh : std::optional<uint32_t> {};
		TempleChallengeRoom::Outcome outcome;
		held = _challengeRoom->Hold(pressed, hoveredChallengeSubMesh, _cameraModel->GetSubMeshZoom() == 1.0f, outcome) || held;
		if (outcome.lookAt.has_value())
		{
			_cameraModel->LookAtSubMesh(outcome.lookAt->position, outcome.lookAt->lookAt);
		}
		if (outcome.replay.has_value() && !_replay.has_value())
		{
			ReplayChallenge(*outcome.replay);
		}
	}
	if (_saveGameRoom != nullptr && _cameraModel != nullptr && !boxUp)
	{
		const auto hoveredSaveSubMesh =
		    hit.has_value() && hit->room == TempleRoom::SaveGame ? hit->subMesh : std::optional<uint32_t> {};
		TempleSaveGameRoom::Outcome outcome;
		held = _saveGameRoom->Hold(pressed, hoveredSaveSubMesh, SaveGameRoomView(), ReadSavedGamePicture, outcome) || held;
		if (outcome.lookAt.has_value())
		{
			_cameraModel->LookAtSubMesh(outcome.lookAt->position, outcome.lookAt->lookAt);
		}
		AskAboutSlot(outcome.click, outcome.slot);
	}
	return held;
}

void TempleInterior::ReplayChallenge(entt::entity record)
{
	// The screen fades to white with a woosh, and once it is white the player leaves the temple for the challenge
	_replay = record;
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().FadeThrough(glm::vec3(1.0f));
	}
	if (Locator::sounds::has_value())
	{
		constexpr std::array k_Wooshes {audio::SoundId::G_Woosh_01, audio::SoundId::G_Woosh_02, audio::SoundId::G_Woosh_03,
		                                audio::SoundId::G_Woosh_04};
		const auto ticks = machine_clock::Ticks();
		audio::PlayGameSoundEffect(static_cast<entt::id_type>(k_Wooshes.at(static_cast<size_t>(ticks & 3))), std::nullopt);
	}
}

void TempleInterior::LeaveToReplayChallenge()
{
	const auto record = *_replay;
	_replay.reset();
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(record) || !registry.AllOf<ecs::components::ChallengeRecord>(record))
	{
		Deactivate();
		return;
	}
	const auto& challenge = registry.Get<ecs::components::ChallengeRecord>(record);
	// Out on the island the camera goes back to where it was when the challenge's picture was taken, unless a script
	// has taken the camera keys or the interface from the player. While a script of Creature Isle holds the player in a
	// fight, the challenge does not start, and the camera does not go there.
	const auto& help = Locator::cameraHelpSystem::value().Get();
	const bool exitHeld = Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsExitHeld();
	if (!exitHeld && help.cameraKeys && help.placeKeys && challenge.position.has_value() && challenge.focus.has_value())
	{
		_leaveTo = std::make_pair(*challenge.position, *challenge.focus);
		_leaveToMapPick = false;
	}
	const auto number = challenge.challenge;
	Deactivate();
	// Then the challenge's reminder starts
	chlapi::CHLApi::StartChallengeScript(number);
}

std::vector<uint32_t> TempleInterior::GetHiddenSubMeshes(TempleRoom room) const
{
	if (room == TempleRoom::Challenge && _challengeRoom != nullptr)
	{
		return _challengeRoom->GetHidden();
	}
	if (room == TempleRoom::SaveGame && _saveGameRoom != nullptr)
	{
		return _saveGameRoom->GetHidden(SaveGameRoomView());
	}
	return room == TempleRoom::Main ? _toggles.GetHidden() : std::vector<uint32_t> {};
}

bool TempleInterior::IsControl(TempleRoom room, uint32_t subMesh) const
{
	return (room == TempleRoom::Main && _toggles.IsControl(subMesh)) ||
	       (_scrolls != nullptr && _scrolls->IsControl(room, subMesh)) ||
	       (room == TempleRoom::Challenge && _challengeRoom != nullptr && _challengeRoom->IsControl(subMesh)) ||
	       (room == TempleRoom::SaveGame && _saveGameRoom != nullptr && _saveGameRoom->IsControl(subMesh, SaveGameRoomView()));
}

bool TempleInterior::IsControlHeld() const
{
	return _toggles.IsHeld() || (_scrolls != nullptr && _scrolls->IsHeld()) ||
	       (_challengeRoom != nullptr && _challengeRoom->IsHeld()) || (_saveGameRoom != nullptr && _saveGameRoom->IsHeld());
}

std::vector<TempleSubMeshTexture> TempleInterior::GetScrollTextures(TempleRoom room) const
{
	auto textures = _scrolls != nullptr ? _scrolls->GetTextures(room) : std::vector<TempleSubMeshTexture> {};
	// The challenge room's pictures are drawn with their own textures too
	if (room == TempleRoom::Challenge && _challengeRoom != nullptr)
	{
		std::ranges::copy(_challengeRoom->GetTextures(), std::back_inserter(textures));
	}
	// And the save game room's
	if (room == TempleRoom::SaveGame && _saveGameRoom != nullptr)
	{
		std::ranges::copy(_saveGameRoom->GetTextures(), std::back_inserter(textures));
	}
	return textures;
}

std::span<const uint32_t> TempleInterior::GetControlSubMeshes(TempleRoom room) const
{
	const auto found = _controlSubMeshes.find(room);
	return found != _controlSubMeshes.end() ? std::span<const uint32_t>(found->second) : std::span<const uint32_t>();
}

std::vector<TempleSubMeshGlow> TempleInterior::GetControlGlows(TempleRoom room) const
{
	// The control under the cursor brightens by up to 12, 12 and 20 of 255 as the glow
	// runs out
	if (!_hovered.has_value() || _hovered->first != room || !IsControl(room, _hovered->second) || _hoverGlow <= 0.0f)
	{
		return {};
	}
	const auto channel = [this](float strength) {
		return static_cast<float>(static_cast<int32_t>(_hoverGlow * strength * 0.002f)) / 255.0f;
	};
	return {{_hovered->second, glm::vec3(channel(12.0f), channel(12.0f), channel(20.0f))}};
}

std::vector<TempleSubMeshOffset> TempleInterior::GetControlOffsets(TempleRoom room) const
{
	if (room == TempleRoom::Challenge && _challengeRoom != nullptr)
	{
		return _challengeRoom->GetOffsets();
	}
	if (room == TempleRoom::SaveGame && _saveGameRoom != nullptr)
	{
		return _saveGameRoom->GetOffsets();
	}
	return {};
}

const graphics::Texture2D* TempleInterior::GetTextTexture() const
{
	return _interface != nullptr ? &_interface->GetFontTexture() : nullptr;
}

void TempleInterior::UpdateOptionsAndFutureRooms(float milliseconds)
{
	const bool arrived = _cameraModel != nullptr && _cameraModel->IsInControl() && !_transitionRoom.has_value();
	if (_interface != nullptr)
	{
		_interface->SetMenuInsideTemple(_active);
		if (_cameraModel != nullptr)
		{
			_cameraModel->SetDialogOpen(_interface->IsMenuOpen() || _multiplayerFrontEnd);
			// Once the game is over, the rooms of pictures ignore the presses under any box, and their doors ask about a
			// new game
			_cameraModel->SetPressFacts({
			    .gameOver = Locator::entitiesRegistry::has_value() && Locator::entitiesRegistry::value().Context().gameOver,
			    .boxUp = _interface->IsMenuOpen() || _multiplayerFrontEnd || _interface->IsSaveBoxActive(),
			});
		}
		// The options room, while no dialog is up: once the camera has come into the room it opens the game's
		// options, and once they are closed it goes back to the main room
		if (_currentRoom == TempleRoom::Options && arrived && !_interface->IsMenuOpen())
		{
			if (!_optionsShown)
			{
				_interface->OpenOptions();
				_optionsShown = true;
			}
			else
			{
				_optionsShown = false;
				GoToRoom(TempleRoom::Main);
			}
		}
		else if (_currentRoom != TempleRoom::Options && _optionsShown)
		{
			// The options belong to their room: put elsewhere, as the debug window can, the player leaves them behind
			_optionsShown = false;
			_interface->CloseMenu();
		}
	}

	// The future room: once the camera has come into the room with no dialog up, "The future is still uncertain..."
	// fades in to half over two seconds, from the start each time the camera comes in again. While the words show,
	// the room turns slowly by itself.
	std::optional<TempleScreenInterface::Message> message;
	if (_currentRoom != TempleRoom::Multi || _cameraModel == nullptr)
	{
		_futureWords = {};
	}
	else
	{
		// The boxes of the multiplayer front end are always up, so the room never shows its words under them
		const bool dialogOpen = (_interface != nullptr && _interface->IsMenuOpen()) || _multiplayerFrontEnd;
		const auto alpha = temple::future_room::Step(_futureWords, _cameraModel->IsInControl(), dialogOpen, milliseconds);
		if (alpha.has_value() && _interface != nullptr)
		{
			message = TempleScreenInterface::Message {
			    .text = std::u16string(_interface->GetTexts().Get(_interface->GetTexts().GetInterfaceNames().futureRoom)),
			    .alpha = *alpha / 255.0f,
			};
		}
	}
	if (_cameraModel != nullptr)
	{
		_cameraModel->SetFutureWordsShown(_futureWords.shown);
	}
	if (_interface != nullptr)
	{
		_interface->SetMessage(std::move(message));
	}
}

void TempleInterior::UpdateChallengeRoom()
{
	std::optional<TempleScreenInterface::Caption> caption;
	if (_challengeRoom != nullptr && IsRoomDrawn(TempleRoom::Challenge))
	{
		const auto& registry = Locator::entitiesRegistry::value();
		_challengeRoom->Update(registry);
		// While the camera is any way close to the picture last looked at, its challenge's title and how it went are
		// written at the top of the screen, showing more the closer the camera is
		const auto record = _challengeRoom->GetLookedAtRecord();
		const float closeness = _cameraModel != nullptr ? _cameraModel->GetSubMeshZoom() : 0.0f;
		if (record.has_value() && closeness != 0.0f && _interface != nullptr &&
		    registry.AllOf<ecs::components::ChallengeRecord>(*record))
		{
			namespace rules = temple::challenge_room;
			const auto& challenge = registry.Get<ecs::components::ChallengeRecord>(*record);
			const auto& texts = _interface->GetTexts();
			const auto helpText = [&texts](uint32_t number) {
				const auto names = texts.GetHelpNames();
				return number < names.size() ? std::u16string(texts.Get(names[number])) : std::u16string();
			};
			const auto turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
			const auto millisecondsPerTurn = static_cast<uint32_t>(ecs::systems::TimeSystemInterface::k_TurnDuration.count());
			const auto taken = rules::TimeTaken(challenge.startedTurn, challenge.doneTurn, turn, millisecondsPerTurn);
			caption = TempleScreenInterface::Caption {
			    .lines = {helpText(challenge.title),
			              rules::DetailsLine(texts.Get("HELP_TEXT_ROOM_CITADEL_CHALLENGE_ROOM_TIME"), taken,
			                                 texts.Get("HELP_TEXT_ROOM_CITADEL_CHALLENGE_ROOM_PERCENTCOMPLETE"),
			                                 challenge.success)},
			    .alpha = rules::TextAlpha(closeness),
			    .details = {},
			};
		}
	}
	// While the camera is any way close to the picture in high detail of the save game room, the save's date and name
	// are written on the screen, showing more the closer the camera is
	if (const auto words = SaveGameRoomWords(); !caption.has_value() && words.has_value())
	{
		caption = TempleScreenInterface::Caption {
		    .lines = {},
		    .alpha = temple::challenge_room::TextAlpha(_cameraModel->GetSubMeshZoom()),
		    .details = words->details,
		};
		if (words->title.has_value())
		{
			caption->lines.push_back(*words->title);
		}
	}
	if (_interface != nullptr)
	{
		_interface->SetCaption(std::move(caption));
	}
}

void TempleInterior::ProcessToolTipTurn()
{
	if (_interface == nullptr)
	{
		return;
	}
	// The turn submits the tooltip that the rooms chose, or none under a box of the front end, and the help system keeps
	// it or ends it
	auto& toolTips = _interface->GetToolTips();
	if (const auto submitted = TempleToolTipToSubmit(_toolTip, _interface->IsFrontEndBoxActive()); submitted.has_value())
	{
		toolTips.Submit(*submitted->index, submitted->action, submitted->arrows);
	}
	toolTips.ProcessTurn();
}

std::optional<temple::save_game_room::CloseLookWords> TempleInterior::SaveGameRoomWords() const
{
	if (_saveGameRoom == nullptr || _interface == nullptr || _cameraModel == nullptr || !IsRoomDrawn(TempleRoom::SaveGame) ||
	    !_saveGameRoom->IsPictureLookedAt() || _cameraModel->GetSubMeshZoom() == 0.0f)
	{
		return std::nullopt;
	}
	const auto slot = _saveGameRoom->GetHighDetailSlot();
	if (!slot.has_value())
	{
		return std::nullopt;
	}
	namespace rules = temple::save_game_room;
	std::optional<rules::SaveWords> save;
	if (const auto* found = _saveGameRoom->LastSaveOf(*slot); found != nullptr)
	{
		save = rules::SaveWords {.date = found->date, .name = found->name};
	}
	const auto& texts = _interface->GetTexts();
	// The labels of the slots have the numbers of the base game
	const rules::HelpTextFn helpText = [&texts](uint32_t baseNumber) {
		const auto names = texts.GetHelpNames();
		const auto number = texts.FromBase(baseNumber);
		return number < names.size() ? std::u16string(texts.Get(names[number])) : std::u16string();
	};
	const auto& registry = Locator::entitiesRegistry::value();
	const auto land = static_cast<uint32_t>(std::max(registry.Context().mapScriptGlobals.landNumber, 0));
	return rules::CloseLookWordsOf(*slot, save, land, texts.GetInterfaceNames().saveSlotLabels, helpText);
}

void TempleInterior::UpdateToolTips()
{
	if (_interface == nullptr || _cameraModel == nullptr)
	{
		return;
	}
	// The rooms choose the tooltip as they are drawn
	const auto hit = GetCursorHit();
	const auto scrolls = _scrolls != nullptr ? _scrolls->GetControls(_currentRoom) : std::vector<TempleScrolls::Control> {};
	const auto toggles = _currentRoom == TempleRoom::Main ? _toggles.GetControls() : std::vector<TempleToggles::Control> {};
	const bool inChallengeRoom = _currentRoom == TempleRoom::Challenge && _challengeRoom != nullptr;
	const auto challenges = inChallengeRoom ? _challengeRoom->GetToolTipControls() : std::vector<TempleChallengeControl> {};
	const bool inSaveGameRoom = _currentRoom == TempleRoom::SaveGame && _saveGameRoom != nullptr;
	const auto savedGames =
	    inSaveGameRoom ? _saveGameRoom->GetToolTipControls(SaveGameRoomView()) : std::vector<TempleSaveGameControl> {};
	const TempleToolTipInput input {
	    .room = _currentRoom,
	    .inControl = _cameraModel->IsInControl() && !_transitionRoom.has_value(),
	    .zoom = _cameraModel->GetSubMeshZoom(),
	    .lookingAtScroll = _cameraModel->IsLookingAtSubMesh(),
	    .controlHeld = IsControlHeld(),
	    .overPool = _cameraModel->IsOverPool(),
	    .pressingPool = _cameraModel->IsPressingPool(),
	    .hoveredDoor = _cameraModel->GetHoveredDoor(),
	    .overWayBack = _cameraModel->IsOverWayBack(),
	    .caveTarget = _cameraModel->GetCaveTarget(),
	    .zoomingToCaveTarget = _cameraModel->IsZoomingToCaveTarget(),
	    .hoveredSubMesh = hit.has_value() && hit->room == _currentRoom ? hit->subMesh : std::nullopt,
	    .scrolls = scrolls,
	    .toggles = toggles,
	    .challenges = challenges,
	    .challengeHighDetail = inChallengeRoom ? _challengeRoom->GetHighDetailPlace() : std::nullopt,
	    .pictureLookedAt =
	        (inChallengeRoom && _challengeRoom->IsPictureLookedAt()) || (inSaveGameRoom && _saveGameRoom->IsPictureLookedAt()),
	    .savedGames = savedGames,
	    .savedGameHighDetail = inSaveGameRoom ? _saveGameRoom->GetHighDetailSlot() : std::nullopt,
	    .multiplayer = Locator::time::has_value() && Locator::time::value().IsNetworkGame(),
	};
	std::u16string savedGameName;
	UpdateTempleToolTip(_toolTip, input, &savedGameName);
	if (!savedGameName.empty())
	{
		_interface->SetToolTipName(std::move(savedGameName));
	}

	// The tooltip is drawn by the hand, which is where the cursor meets the room
	std::optional<glm::vec2> onScreen;
	if (hit.has_value() && Locator::windowing::has_value())
	{
		const auto size = glm::vec2(Locator::windowing::value().GetSize());
		glm::vec3 screen;
		if (Locator::camera::value().ProjectWorldToScreen(hit->point, glm::vec4(0.0f, 0.0f, size), screen))
		{
			onScreen = glm::vec2(screen);
		}
	}
	_interface->SetHandOnScreen(onScreen);
}

void TempleInterior::LeaveForMapPoint(glm::vec3 point)
{
	// Only for a point near the middle of the map, or on land above the sea
	constexpr float k_NearMiddle = 10.0f;
	constexpr float k_AboveSea = 1.0f;
	if (!Locator::terrainSystem::has_value())
	{
		return;
	}
	// In Creature Isle, the pick does nothing while the camera of the player shows a fight, or while a script holds the
	// player in the fight
	if (Locator::creatureFightSystem::has_value() && !Locator::creatureFightSystem::value().MapPickLeaves())
	{
		return;
	}
	const auto onMap = point - _templePosition;
	const auto world = _map.ToWorld(onMap);
	const float altitude = Locator::terrainSystem::value().GetHeightAt(world);
	if (glm::length(glm::vec2(onMap.x, onMap.z)) >= k_NearMiddle && altitude <= k_AboveSea)
	{
		return;
	}
	// Leaving the temple puts the camera 50 above the place and 70 along z from it, looking at it
	// The game also starts a force-feedback effect here, which openblack leaves out (deviation 73)
	_leaveTo = std::make_pair(glm::vec3(world.x, altitude + 50.0f, world.y + 70.0f), glm::vec3(world.x, altitude, world.y));
	_leaveToMapPick = true;
	// The main room's camera fades the temple out to white, and the room leaves once it is
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().FadeThrough(glm::vec3(1.0f));
		_leavingForMapPoint = true;
	}
	else
	{
		RequestLeave();
	}
}

void TempleInterior::FadeToWhite()
{
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().FadeThrough(glm::vec3(1.0f));
	}
}

void TempleInterior::ZoomToCaveTarget(size_t target)
{
	if (_cameraModel != nullptr && _currentRoom == TempleRoom::CreatureCave && target < CreatureCaveTargets::k_Count)
	{
		_cameraModel->ZoomToCaveTarget(static_cast<CreatureCaveTargets::Target>(target));
	}
}

void TempleInterior::TurnBackRisingFade()
{
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().TurnBackFirstRise();
	}
}

void TempleInterior::CoverSkippedFlight()
{
	// The cut is covered from a whole screen, in whatever colour is still fading
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().FadeFrom(temple_press::k_SkippedFlightFade);
	}
}

float TempleInterior::GetFadeAmount() const
{
	return _interface != nullptr ? _interface->GetScreenFade().GetAmount() : 0.0f;
}

void TempleInterior::FadeIntoRoom()
{
	// Going to another room covers the cut from 1.2, in whatever colour is still fading
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().FadeFrom(1.2f);
	}
}

void TempleInterior::UpdateCaveTrophies(float realSeconds)
{
	using namespace CreatureCaveTrophies;
	_caveTrophies.clear();
	_caveSeeds.clear();
	const auto facts = ScrollFacts();
	const entt::id_type creatureRoom = entt::hashed_string("temple/interior/creature_l3d").value();
	auto& meshes = Locator::resources::value().GetMeshes();
	if (!facts.creature.has_value() || !meshes.Contains(creatureRoom))
	{
		return;
	}
	// The medals and seeds show the miracles as the magic scroll last worked them out: as the room is first drawn on a
	// visit, every frame the scroll's text is in front of it, and once more as the camera leaves it
	const bool written = _scrolls != nullptr && _scrolls->IsWrittenInFront(TempleScrolls::Content::CreatureMiracles);
	if (!_caveLearning.has_value() || written || _magicScrollWritten)
	{
		std::vector<MiracleLearnt> miracles;
		for (const auto& miracle : facts.creature->miracles)
		{
			miracles.push_back({.miracle = miracle.miracle, .percent = miracle.learnt});
		}
		_caveLearning = LearningOf(miracles);
	}
	_magicScrollWritten = written;

	const auto& points = meshes.Handle(creatureRoom)->GetExtraMetrics();
	const auto temple = glm::translate(glm::mat4(1.0f), _templePosition) * portable_math::EulerAngleY(_templeRotation.y);
	// The belts follow how the creature fights as it is now
	for (const auto& trophy : Choose(facts.creature->fightBalance, *_caveLearning))
	{
		const entt::id_type mesh = entt::hashed_string(fmt::format("temple/icons/{}", IconName(trophy.icon)).c_str()).value();
		if (trophy.point >= points.size() || !meshes.Contains(mesh))
		{
			continue;
		}
		// The creature's room places each at its point, its axes made unit long and turned a quarter back
		const auto place = PointPlacement(points[trophy.point]);
		_caveTrophies.push_back({
		    .mesh = mesh,
		    .model = temple * place,
		    .colour = trophy.medal ? k_MedalColour : k_BeltColour,
		    .environmentMapped = trophy.environmentMapped,
		});
	}

	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& info = Locator::infoConstants::value();
	// The seed of each of the best-learnt miracles hovers at its point by the plinths, from when its place is first
	// empty with that miracle there until the player leaves the temple
	std::array<bool, k_BestMiracles> shown {};
	std::array<SpellSeedType, k_BestMiracles> seeds {};
	for (size_t i = 0; i < k_BestMiracles; ++i)
	{
		shown.at(i) = _caveSeedPlaces.at(i).has_value();
		const auto& miracle = _caveLearning->bestMiracles.at(i);
		// A miracle's seed is the first seed of the game's table that casts it, which the game writes into the
		// miracle's record as it loads its tables
		const auto seed =
		    miracle.has_value() ? magic::FindFirstSpellSeedForMagicType(info, static_cast<MagicType>(*miracle)) : std::nullopt;
		seeds.at(i) = seed.value_or(SpellSeedType::None);
	}
	auto* particles = Locator::particleRuleSystem::has_value() ? &Locator::particleRuleSystem::value() : nullptr;
	const auto made = SeedsToMake(shown, seeds);
	for (size_t i = 0; i < k_BestMiracles; ++i)
	{
		const auto point = SeedPoint(i);
		if (!made.at(i).has_value() || point >= points.size())
		{
			continue;
		}
		const auto at = glm::vec3(temple * points[point][3]);
		CaveSeedPlace place {.seed = {.seed = *made.at(i), .point = at, .spin = 0.0f, .phialPhase = 0.0f, .phialFrame = 0.0f},
		                     .holderEffect = ecs::systems::ParticleRuleSystemInterface::k_NoEffect};
		// Its holder's effect plays above it at its full size, in the colours of the player at this computer
		const auto& seedInfo = magic::GetSpellSeedInfo(info, place.seed.seed);
		if (particles != nullptr && seedInfo.holderParticle != ParticleType::None)
		{
			place.holderEffect =
			    particles->Start(seedInfo.holderParticle, at + glm::vec3(0.0f, seedInfo.holderHeight, 0.0f), 1.0f);
			if (place.holderEffect != ecs::systems::ParticleRuleSystemInterface::k_NoEffect)
			{
				particles->SetInTemple(place.holderEffect);
				// The seed draws its effect as the last frame step left it, with no blend
				particles->SetDrawnAtLastStep(place.holderEffect);
				particles->SetPlayer(place.holderEffect, static_cast<int>(Locator::handSystem::has_value()
				                                                              ? Locator::handSystem::value().GetOwnPlayer()
				                                                              : PlayerNames::PLAYER_ONE));
			}
		}
		_caveSeedPlaces.at(i) = place;
	}
	// The seeds spin and their phials pulse, and their effects play, as the room is drawn
	for (auto& place : _caveSeedPlaces)
	{
		if (!place.has_value())
		{
			continue;
		}
		auto& seed = place->seed;
		std::optional<int> receiveType;
		if (magic::visuals::IsPhialSeed(seed.seed))
		{
			const auto* spell =
			    magic::GetMagicInfoAs<GMagicCreatureSpellInfo>(info, magic::GetSpellSeedInfo(info, seed.seed).magicTypes[0]);
			receiveType = spell != nullptr ? static_cast<int>(spell->creatureReceiveSpellType) : 0;
		}
		const auto turn = magic::visuals::TurnSeed(
		    {.spin = seed.spin, .phialFrame = seed.phialFrame, .phialPhase = seed.phialPhase}, receiveType, realSeconds);
		seed.spin = turn.spin;
		seed.phialFrame = turn.phialFrame;
		seed.phialPhase = turn.phialPhase;
		if (particles != nullptr && place->holderEffect != ecs::systems::ParticleRuleSystemInterface::k_NoEffect &&
		    _caveEffectStep.has_value())
		{
			particles->ProcessByFrame(place->holderEffect, *_caveEffectStep);
		}
		_caveSeeds.push_back(seed);
	}
}

void TempleInterior::ClearCaveSeeds()
{
	for (auto& place : _caveSeedPlaces)
	{
		if (place.has_value() && place->holderEffect != ecs::systems::ParticleRuleSystemInterface::k_NoEffect &&
		    Locator::particleRuleSystem::has_value())
		{
			Locator::particleRuleSystem::value().Delete(place->holderEffect);
		}
		place.reset();
	}
	_caveSeeds.clear();
	_caveLearning.reset();
	_magicScrollWritten = false;
}

void TempleInterior::UpdateMapMarkers(float seconds)
{
	_mapMarkers.clear();
	_mapInfluence.reset();
	if (_mapTriangles.empty())
	{
		ClearMapSpells();
		return;
	}
	// The main room shows the influence of the players while the player is in it and the influence button is on
	if (_toggles.IsShown(TempleToggles::Display::Influence) && _currentRoom == TempleRoom::Main)
	{
		auto placement = _map.GetInfluencePlacement();
		placement.offset += GetPosition();
		_mapInfluence = placement;
	}
	if (_toggles.IsShown(TempleToggles::Display::MiracleActivity))
	{
		UpdateMapSpells();
	}
	else
	{
		ClearMapSpells();
	}
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	const auto land = registry.Context().mapScriptGlobals.landNumber;
	if (_toggles.IsShown(TempleToggles::Display::Temples))
	{
		// Every player's temple
		registry.Each<const Temple, const Transform>([this, land](const Temple& temple, const Transform& transform) {
			_mapMarkers.push_back({.kind = TempleMapMarkerKind::Temple,
			                       .position = _map.MarkerPosition(glm::vec2(transform.position.x, transform.position.z)),
			                       .colour = TempleMap::MarkerColour(temple.owner, land)});
		});
	}
	if (_toggles.IsShown(TempleToggles::Display::Creatures))
	{
		// Every creature, in its player's colour
		registry.Each<const Creature, const Transform>([this, land](const Creature& creature, const Transform& transform) {
			_mapMarkers.push_back({.kind = TempleMapMarkerKind::Creature,
			                       .position = _map.MarkerPosition(glm::vec2(transform.position.x, transform.position.z)),
			                       .colour = TempleMap::MarkerColour(creature.owner, land)});
		});
	}
	if (_toggles.IsShown(TempleToggles::Display::Challenges))
	{
		// Every challenge not yet done, in white, where the camera was when its picture was taken
		registry.Each<const ChallengeRecord>([this](const ChallengeRecord& record) {
			if (record.success >= 1.0f || !record.position.has_value())
			{
				return;
			}
			const auto& at = *record.position;
			_mapMarkers.push_back({.kind = TempleMapMarkerKind::Challenge,
			                       .position = _map.ToMap(glm::vec2(at.x, at.z)),
			                       .colour = glm::u8vec3(0xFF),
			                       .glow = at + glm::vec3(0.0f, 0.1f, 0.0f)});
		});
	}
	// The markers turn a radian a second of the real time while the map is drawn
	_mapMarkerTurn += seconds;
}

namespace
{
/// Starts and steps the effects above the seeds on the map, as effects of the temple
class MapSpellEffects final: public TempleMapSpells::Effects
{
public:
	explicit MapSpellEffects(ecs::systems::ParticleRuleSystemInterface* particles)
	    : _particles(particles)
	{
	}

	std::optional<uint32_t> Start(ParticleType type, glm::vec3 point, float scale, PlayerNames player) override
	{
		if (_particles == nullptr)
		{
			return std::nullopt;
		}
		const auto effect = _particles->Start(type, point, scale);
		if (effect == ecs::systems::ParticleRuleSystemInterface::k_NoEffect)
		{
			return std::nullopt;
		}
		_particles->SetInTemple(effect);
		_particles->SetPlayer(effect, static_cast<int>(player));
		// The seed of a miracle on the map draws its effect as the last frame step left it, with no blend
		_particles->SetDrawnAtLastStep(effect);
		return effect;
	}

	void Step(uint32_t effect, glm::vec3 point, float seconds) override
	{
		if (_particles != nullptr)
		{
			_particles->SetOrigin(effect, point);
			_particles->ProcessByFrame(effect, seconds);
		}
	}

	void Stop(uint32_t effect) override
	{
		if (_particles != nullptr)
		{
			_particles->Delete(effect);
		}
	}

private:
	ecs::systems::ParticleRuleSystemInterface* _particles;
};

MapSpellEffects GameMapSpellEffects()
{
	return MapSpellEffects(Locator::particleRuleSystem::has_value() ? &Locator::particleRuleSystem::value() : nullptr);
}
} // namespace

void TempleInterior::UpdateMapSpells()
{
	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& info = Locator::infoConstants::value();
	const auto origin = GetPosition();
	const auto* alignment = Locator::alignmentSystem::has_value() ? &Locator::alignmentSystem::value() : nullptr;
	// Each miracle with a seed shows that seed: the first seed of the game's table that casts the miracle
	std::vector<TempleMapSpells::Cast> casts;
	Locator::entitiesRegistry::value().Each<const ecs::components::Spell>(
	    [&](entt::entity entity, const ecs::components::Spell& spell) {
		    const auto seed = magic::FindFirstSpellSeedForMagicType(info, spell.magicType);
		    if (!seed.has_value() || *seed == SpellSeedType::None)
		    {
			    return;
		    }
		    const auto& seedInfo = magic::GetSpellSeedInfo(info, *seed);
		    std::optional<int> receiveType;
		    if (magic::visuals::IsPhialSeed(*seed))
		    {
			    const auto* creatureSpell = magic::GetMagicInfoAs<GMagicCreatureSpellInfo>(info, seedInfo.magicTypes[0]);
			    receiveType = creatureSpell != nullptr ? static_cast<int>(creatureSpell->creatureReceiveSpellType) : 0;
		    }
		    const auto player = spell.caster.player;
		    casts.push_back({
		        .spell = entity,
		        .seed = *seed,
		        .mapPoint = origin + _map.MarkerPosition(map_coords::ToMetres(spell.place)),
		        .player = player,
		        .ownerAlignment = alignment != nullptr ? alignment->GetPlayerAlignment(player) : 0.0f,
		        .holderParticle = seedInfo.holderParticle,
		        .holderHeight = seedInfo.holderHeight,
		        .phialReceiveType = receiveType,
		    });
	    });
	// The seeds turn by the game's time, which stops while the player is in the temple
	const auto gameTime = Locator::time::has_value() ? frame_pace::Seconds(Locator::time::value().GetFrameGameTime()) : 0.0f;
	auto effects = GameMapSpellEffects();
	_mapSpells.Update(casts, gameTime, _mapEffectStep, effects);
}

void TempleInterior::ClearMapSpells()
{
	auto effects = GameMapSpellEffects();
	_mapSpells.Clear(effects);
}

TempleInterior::~TempleInterior() = default;

namespace
{
/// Each room's path in, data/citadel/engine/<room>.cam, which the game loads as "temple/<room>"
TempleCameraModel::Paths LoadCameraPaths()
{
	TempleCameraModel::Paths paths;
	auto& cameraPaths = Locator::resources::value().GetCameraPaths();
	for (const auto& [room, name] : k_TempleInteriorGlows)
	{
		const auto id = fmt::format("temple/{}", name);
		if (!cameraPaths.Contains(id))
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Temple camera path {} isn't loaded", id);
			continue;
		}
		paths.at(static_cast<size_t>(room)) = cameraPaths.Handle(entt::hashed_string(id.c_str()));
	}
	return paths;
}
} // namespace

void TempleInterior::ApplyLens() const
{
	const auto& config = Locator::config::value();
	auto& camera = Locator::camera::value();
	const auto aspect = Locator::windowing::has_value() ? Locator::windowing::value().GetAspectRatio() : 1.0f;
	const auto lens = camera.GetModel().GetLens();
	camera.SetProjectionMatrixPerspective(lens.has_value() ? lens->horizontalFieldOfView : config.cameraXFov, aspect,
	                                      lens.has_value() ? lens->nearClip : config.cameraNearClip);
}

std::optional<float> TempleInterior::GetWayOutSeconds() const
{
	return _cameraModel != nullptr ? _cameraModel->GetWayOutSeconds() : std::nullopt;
}

bool TempleInterior::IsRoomDrawn(TempleRoom room) const
{
	if (_warmUpVisit)
	{
		return true;
	}
	if (room == _currentRoom || room == _transitionRoom)
	{
		return true;
	}
	// From another room, the main room is drawn whole only while its door is open, and otherwise just
	// its doors (the submeshes with joints)
	return room == TempleRoom::Main && !_transitionRoom.has_value() && _doors.GetSwing() > k_MainRoomOpenSwing;
}

bool TempleInterior::IsRoomAvailable(TempleRoom room) const
{
	// The multiplayer front end opens the future room, whether the story opened it or not
	if (_multiplayerFrontEnd && room == TempleRoom::Multi)
	{
		return true;
	}
	const bool hasCreature =
	    Locator::creatureModeSystem::has_value() && Locator::creatureModeSystem::value().PlayersCreature().has_value();
	const bool networkGame = Locator::time::has_value() && Locator::time::value().IsNetworkGame();
	const bool skirmish = Locator::entitiesRegistry::has_value() && Locator::entitiesRegistry::value().Context().skirmish;
	return temple::IsRoomAvailable(room, {.roomsOpened = _roomsOpened,
	                                      .hasCreature = hasCreature,
	                                      .keptIn = _lock.GetRoom(),
	                                      .networkGame = networkGame,
	                                      .skirmish = skirmish});
}

void TempleInterior::AskNewGame()
{
	if (_interface != nullptr)
	{
		_interface->AskNewGameQuestion();
	}
}

void TempleInterior::TellRoomNotAvailable()
{
	temple_help::GameScripts scripts;
	temple_help::RoomNotAvailable(scripts);
}

void TempleInterior::SetCurrentRoom(TempleRoom room)
{
	_currentRoom = room;
	// Coming into a room, on the way into the temple or from another room, stops the help running and starts the
	// room's own
	if (_active && _enteredRoom != room)
	{
		_enteredRoom = room;
		// Coming into the challenge room, no picture is looked at in high detail
		if (room == TempleRoom::Challenge && _challengeRoom != nullptr)
		{
			_challengeRoom->Enter();
		}
		// Coming into the save game room, the room reads the saved games and their pictures again when they changed, writes
		// its scroll again, and no picture is shown in high detail
		if (room == TempleRoom::SaveGame && _saveGameRoom != nullptr)
		{
			_saveGameRoom->Enter();
			ReadSavedGamesWhenChanged();
			if (_scrolls != nullptr)
			{
				_scrolls->Rewrite(TempleScrolls::Content::SaveGame, ScrollFacts());
			}
		}
		// Coming into the library, the story history shows its newest line first
		if (room == TempleRoom::Credits && _scrolls != nullptr)
		{
			_scrolls->ShowLatestHistory();
		}
		temple_help::GameScripts scripts;
		temple_help::EnterRoom(scripts, room, temple_help::HelpSystemOn());
	}
}

bool TempleInterior::ReleaseOutsideScriptCamera()
{
	if (_worldCamera == nullptr || dynamic_cast<ScriptCameraModel*>(&_worldCamera->GetModel()) == nullptr)
	{
		return false;
	}
	const auto& script = _worldCamera->GetModel();
	std::ignore =
	    _worldCamera->SetModel(std::make_unique<DefaultWorldCameraModel>(script.GetTargetOrigin(), script.GetTargetFocus()));
	return true;
}

void TempleInterior::GoToRoom(TempleRoom room)
{
	// Kept in a room once the game is over, going anywhere else takes the player out of the temple
	if (_active && _lock.Leaves(room))
	{
		RequestLeave();
		return;
	}
	// The player cannot go to a room that is not open
	if (!IsRoomAvailable(room))
	{
		return;
	}
	if (_active && _cameraModel != nullptr)
	{
		if (room != _currentRoom)
		{
			FadeIntoRoom();
			// The move to another room closes all the boxes, and the interface comes back
			CloseAllBoxes();
		}
		_cameraModel->GoToRoom(room);
	}
}

void TempleInterior::EnterRoom(TempleRoom room)
{
	if (_active && _cameraModel != nullptr && !_cameraModel->GoThroughDoorTo(room))
	{
		GoToRoom(room);
	}
}

void TempleInterior::LookAtScroll(size_t place)
{
	if (!_active || _scrolls == nullptr || _cameraModel == nullptr)
	{
		return;
	}
	if (const auto focus = _scrolls->LookAt(_currentRoom, place, ScrollFacts()); focus.has_value())
	{
		_cameraModel->LookAtSubMesh(focus->position, focus->lookAt);
	}
}

void TempleInterior::LookAtSaveGamePicture(uint32_t slot)
{
	if (!_active || _saveGameRoom == nullptr || _cameraModel == nullptr)
	{
		return;
	}
	if (const auto focus = _saveGameRoom->LookAtPicture(slot, ReadSavedGamePicture); focus.has_value())
	{
		_cameraModel->LookAtSubMesh(focus->position, focus->lookAt);
	}
}

std::optional<temple_press::PressTrace> TempleInterior::GetLastCameraPress() const
{
	if (!_active || _cameraModel == nullptr)
	{
		return std::nullopt;
	}
	return _cameraModel->GetLastPress();
}

std::optional<TempleCursorHit> TempleInterior::GetCursorHit() const
{
	if (!_active || _cameraModel == nullptr)
	{
		return std::nullopt;
	}
	// The cursor is over the submesh the game picks while drawing the room, and the hand goes where the pick meets
	// it, or onto the floor where the cursor meets that this frame
	const auto& hit = _cameraModel->GetCursorHit();
	const bool onFloor = hit.has_value() && hit->floor;
	const auto& ray = _cameraModel->GetCursorRay();
	if (ray.has_value())
	{
		// The game picks along the ray through every room's mesh it draws, and from another room just the main room's
		// doors
		const auto toRoom =
		    glm::inverse(glm::translate(glm::mat4(1.0f), _templePosition) * portable_math::EulerAngleY(_templeRotation.y));
		const auto origin = glm::vec3(toRoom * glm::vec4(ray->origin, 1.0f));
		const auto direction = glm::vec3(toRoom * glm::vec4(ray->focus - ray->origin, 0.0f));
		auto& meshes = Locator::resources::value().GetMeshes();
		std::optional<graphics::L3DMesh::PickHit> nearest;
		TempleRoom nearestRoom = TempleRoom::Unknown;
		for (const auto& [room, name] : k_TempleInteriorGlows)
		{
			const bool drawn = IsRoomDrawn(room);
			if (!drawn && room != TempleRoom::Main)
			{
				continue;
			}
			const entt::id_type meshId = entt::hashed_string(fmt::format("temple/interior/{}_l3d", name).c_str()).value();
			if (!meshes.Contains(meshId))
			{
				continue;
			}
			// The side rooms' doors aren't drawn shut (see RenderingSystemTemple::PrepareDrawDescs), so nor are they
			// picked
			const auto hidden = GetHiddenSubMeshes(room);
			if (const auto pick = meshes.Handle(meshId)->Pick(origin, direction, !drawn, room != TempleRoom::Main, hidden);
			    pick.has_value() && (!nearest.has_value() || pick->distance < nearest->distance))
			{
				nearest = pick;
				nearestRoom = room;
			}
		}
		if (nearest.has_value())
		{
			return TempleCursorHit {
			    .point = onFloor ? hit->point : ray->origin + (ray->focus - ray->origin) * nearest->distance,
			    // The room's cast gives the normal: up on the floor, else back along the ray
			    .normal = hit.has_value() ? hit->normal : -glm::normalize(ray->focus - ray->origin),
			    .room = nearestRoom,
			    .subMesh = nearest->subMesh,
			};
		}
	}
	if (!hit.has_value())
	{
		return std::nullopt;
	}
	return TempleCursorHit {.point = hit->point, .normal = hit->normal};
}

void TempleInterior::Escape()
{
	// The multiplayer front end keeps the player in the future room until its boxes end it
	if (_multiplayerFrontEnd)
	{
		return;
	}
	if (_currentRoom != Indoors::Main)
	{
		GoToRoom(Indoors::Main);
	}
	else
	{
		RequestLeave();
	}
}

void TempleInterior::StopCreatureCaveSounds()
{
	if (Locator::sounds::has_value())
	{
		auto& audio = Locator::sounds::value();
		audio.StopSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_WaterCreatureCave_01));
		audio.StopSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_FireCreatureCave_01));
	}
}

glm::vec2 TempleInterior::GetWaterfallSlide() const
{
	return {0.0f, _waterfallSlide * k_WaterfallSlideLength};
}

void TempleInterior::Update(std::chrono::microseconds dt)
{
	if (_active)
	{
		// When the temple draws the main room as the player's room, the other rooms open for the rest of the game
		if (_currentRoom == TempleRoom::Main || _transitionRoom == TempleRoom::Main)
		{
			_roomsOpened = true;
		}
		// The effects of the seeds step at the pace of the screen's refresh: in the creature's room by the real time, over
		// the map by the game's time. The seeds themselves turn by the same time as their effects.
		const auto realTime = Locator::time::has_value() ? Locator::time::value().GetFrameRealTime()
		                                                 : std::chrono::duration_cast<std::chrono::milliseconds>(dt);
		const auto gameTime =
		    Locator::time::has_value() ? Locator::time::value().GetFrameGameTime() : std::chrono::milliseconds {0};
		const auto paceTime = Locator::time::has_value() ? Locator::time::value().GetFramePaceTime() : realTime;
		_caveEffectStep = particles::drawn_steps::StepSeconds(_caveEffectPace, paceTime, paceTime, true);
		_mapEffectStep = particles::drawn_steps::StepSeconds(_mapEffectPace, paceTime, gameTime, true);
		// The creature's room moves its waterfall on by the whole milliseconds of the frame's real time
		_waterfallSlide += static_cast<float>(realTime.count()) * k_WaterfallSlidePerMillisecond;
		_waterfallSlide -= std::floor(_waterfallSlide);

		// While the player is in it, the creature's room plays the sounds of its water and fire every frame, which
		// carry on as they are when they are playing already. They loop forever, so they stop as the player leaves.
		const bool inCreatureCave = _currentRoom == TempleRoom::CreatureCave;
		if (_soundsOfCreatureCave && !inCreatureCave)
		{
			StopCreatureCaveSounds();
		}
		_soundsOfCreatureCave = inCreatureCave;
		if (inCreatureCave)
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_WaterCreatureCave_01),
			                           k_CreatureCaveWaterSound);
			if (const auto fire = CreatureCaveFire(); fire.has_value())
			{
				audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_FireCreatureCave_01), *fire);
			}
		}

		// The words of the room of the future fade in by the whole milliseconds of the frame's real time
		UpdateOptionsAndFutureRooms(static_cast<float>(realTime.count()));

		// The glow of the control under the cursor runs out each frame, and drawing the room sets it off
		// again as the cursor moves onto another submesh, while no press is held
		_hoverGlow = std::max(0.0f, _hoverGlow - static_cast<float>(realTime.count()));
		if (_roomPress.FollowsHover() && !IsControlHeld())
		{
			const auto hit = GetCursorHit();
			std::optional<std::pair<TempleRoom, uint32_t>> hovered;
			if (hit.has_value() && hit->subMesh.has_value())
			{
				hovered = std::make_pair(hit->room, *hit->subMesh);
			}
			if (hovered != _hovered)
			{
				_hovered = hovered;
				_hoverGlow = 500.0f;
			}
		}

		// As the rooms are drawn, the scroll the camera is close to has its text drawn in front of it, and the signs
		// their labels
		_text.clear();
		_scrollPictures.clear();
		if (_scrolls != nullptr && _cameraModel != nullptr)
		{
			const auto facts = ScrollFacts();
			_scrolls->SetFocus(_cameraModel->GetSubMeshZoom(), facts);
			_scrolls->StepSaveGameRoom(IsRoomDrawn(TempleRoom::SaveGame), _cameraModel->GetSubMeshZoom(), facts);
			// While the camera is close to the story history, its buttons show, and a press turns its first line
			if (_interface != nullptr)
			{
				_interface->SetStoryHistoryShown(_scrolls->IsHistoryOpen());
				if (const auto turn = _interface->TakeStoryHistoryTurn(); turn.has_value())
				{
					_scrolls->TurnHistory(*turn, facts);
				}
			}
			_scrolls->AppendFocusedText(_text, facts);
			_scrolls->AppendFocusedPictures(_scrollPictures, facts);
		}
		if (_signs != nullptr)
		{
			const auto ticks = machine_clock::Ticks();
			for (const auto room : {TempleRoom::Main, TempleRoom::CreatureCave, TempleRoom::Credits})
			{
				if (IsRoomDrawn(room))
				{
					// The main room lights the label of the door the cursor is over
					const auto highlighted = room == TempleRoom::Main && _cameraModel != nullptr
					                             ? TempleSigns::MainRoomSignOfDoor(_cameraModel->GetHoveredDoor())
					                             : std::nullopt;
					_signs->Append(_text, room, highlighted, ticks);
				}
			}
		}

		UpdateChallengeRoom();
		UpdateSaveGameRoom();
		UpdateToolTips();

		// The main room takes the land's heights and brightness for the map every frame the main room is drawn
		_mapTriangles.clear();
		if (IsRoomDrawn(TempleRoom::Main) && Locator::terrainSystem::has_value())
		{
			const auto& island = Locator::terrainSystem::value();
			_map.Build([&island](glm::u16vec2 cell) { return island.FindCell(cell); }, _mapTriangles,
			           [&island](const lnd::LNDCell& cell, glm::u16vec2 corner) {
				           return island.HeightUnitsOf(cell, corner.x, corner.y);
			           });
		}
		UpdateMapMarkers(frame_pace::Seconds(realTime));
		// The temple is lit by the alignment, pulsing with the time
		_light = TempleLight::At(Locator::alignmentSystem::value().GetTempleLightAlignment(),
		                         static_cast<uint32_t>(machine_clock::Ticks()));
		// The room the player is in sets how thick the fog is, and the light its colour
		_fog = TempleFog::In(_currentRoom == TempleRoom::CreatureCave, _light);
		// The creature's room chooses the belts and medals every frame. Its seeds turn and pulse by the real time of the
		// frame, so they move also while the game is stopped in the temple.
		if (IsRoomDrawn(TempleRoom::CreatureCave))
		{
			UpdateCaveTrophies(frame_pace::Seconds(realTime));
		}
		else
		{
			_caveTrophies.clear();
			_caveSeeds.clear();
		}
		// The main room moves the pool's shimmer on by the real time of the frame while the main room is drawn
		if (IsRoomDrawn(TempleRoom::Main))
		{
			_poolTime += frame_pace::Seconds(realTime);
		}
		if (_cameraModel != nullptr)
		{
			if (const auto point = _cameraModel->TakeMapDoubleClick(); point.has_value())
			{
				LeaveForMapPoint(*point);
			}
		}

		// The player's worshippers walk on about the floors by the whole milliseconds of the frame's real time, and those
		// the camera sees are posed
		if (_people != nullptr)
		{
			const auto& camera = Locator::camera::value();
			_people->Update(static_cast<float>(realTime.count()), GetPlacement(), camera.GetViewProjectionMatrix(),
			                camera.GetNearClip());
			// They move every frame, so the draw lists are made again
			if (_people->GetCount() > 0)
			{
				Locator::entitiesRegistry::value().SetDirty();
			}
		}

		// The creature's room moves its effects on by the whole milliseconds of the frame's real time while the room is
		// drawn
		if (_creatureCaveEffects != nullptr && IsRoomDrawn(TempleRoom::CreatureCave))
		{
			const auto tickCount = machine_clock::Ticks();
			_creatureCaveEffects->Update(static_cast<uint32_t>(realTime.count()), tickCount);
		}
	}

	if (_leavingForMapPoint && _interface != nullptr && _interface->GetScreenFade().GetTurns() > 0)
	{
		RequestLeave();
	}
	// Once the screen is white the player leaves to replay the challenge
	if (_active && _replay.has_value() && (_interface == nullptr || _interface->GetScreenFade().GetTurns() > 0))
	{
		_leaveRequested = false;
		LeaveToReplayChallenge();
	}
	if (_leaveRequested)
	{
		_leaveRequested = false;
		Deactivate();
	}
}

void TempleInterior::ActivateAfterFrame(TempleRoom room)
{
	if (_active || _entry.IsAsked() || !IsRoomAvailable(room))
	{
		return;
	}
	// The picture shows the land as the player sees it as they go in, from the next frame whose draw starts
	if (Locator::saveGameSystem::has_value())
	{
		Locator::saveGameSystem::value().TakeTemplePicture();
	}
	_entry.Ask(room);
}

void TempleInterior::TapIntoTemple(TempleRoom room)
{
	ActivateAfterFrame(room);
	if (!_entry.IsAsked() || _worldPutAway)
	{
		return;
	}
	// The tap's turn puts the world away and stops it, so no more turns play before the player goes in
	PutAwayWorld();
	_worldPutAway = true;
	if (Locator::time::has_value())
	{
		Locator::time::value().SetHeld(true);
	}
}

void TempleInterior::PutAwayWorld()
{
	// The player of this computer goes into the temple with the leash of their creature held: a command takes the leash
	// off in a later game turn, on every computer
	if (Locator::leashSystem::has_value() && Locator::playerCommandSystem::has_value())
	{
		const auto player =
		    Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
		if (Locator::leashSystem::value().ComesOffAtTemple(player))
		{
			Locator::playerCommandSystem::value().Submit(player_commands::TempleLeashOff {});
		}
	}
	// The help of the world stops. The temple keeps the dialogue of a script until the player leaves.
	temple_help::GameScripts scripts;
	temple_help::GameDialogue dialogue;
	_heldDialogue = temple_help::PutAwayDialogue(scripts, dialogue);
}

void TempleInterior::FrameDrawn()
{
	if (const auto room = _entry.FrameEnds(); room.has_value())
	{
		Activate(*room);
	}
}

void TempleInterior::Activate(TempleRoom room)
{
	if (_active)
	{
		return;
	}
	// The player cannot enter the temple directly into a room that is not open. The tap's turn found the room open and
	// stopped the world.
	if (!_worldPutAway && !IsRoomAvailable(room))
	{
		return;
	}
	// A tap on the entrance put the world away in its turn. The keys and the mouse put it away now.
	if (!std::exchange(_worldPutAway, false))
	{
		PutAwayWorld();
		NoteFrameWrite(_multiplayerFrontEnd ? temple::FrameWrite::MultiplayerFrontEnd : temple::FrameWrite::Entry);
	}

	auto& config = Locator::config::value();
	auto& camera = Locator::camera::value();

	// The main room frames the map on the island as it is each visit, and draws its texture afresh
	++_visits;
	if (Locator::terrainSystem::has_value())
	{
		const auto& island = Locator::terrainSystem::value();
		_map.Frame([&island](glm::u16vec2 cell) { return island.FindCell(cell); });
	}

	config.drawIsland = false;
	config.drawWater = false;

	// Create temple entities
	auto rotation = portable_math::EulerAngleY(_templeRotation.y);
	auto scale = glm::vec3(1.0f);

	for (const auto& [roomType, assetName] : k_TempleInteriorParts)
	{
		addRoomToRegistry(*_rooms, assetName, roomType, _templePosition, rotation, scale);
	}
	for (const auto& [roomType, assetName] : k_TempleInteriorGlows)
	{
		addGlowsToRegistry(*_rooms, roomType);
	}

	DrawTemple();

	// The temple's camera takes over from the island's, coming into the room along its path
	_active = true;
	// The world stops while the player is in the temple. The frame that enters the temple gives no game time to the
	// temple.
	if (Locator::time::has_value())
	{
		Locator::time::value().SetHeld(true);
	}
	_leaveRequested = false;
	_leavingForMapPoint = false;
	// Entering the temple covers the way in from 1.2
	FadeIntoRoom();
	_transitionRoom.reset();
	_doors = TempleDoors(PlayDoorSound);
	// The creature's room's effects start around its fire
	if (const auto fire = CreatureCaveFire(); fire.has_value())
	{
		_creatureCaveEffects = std::make_unique<CreatureCaveEffects>(*_rooms, *fire);
	}
	// The player's worshippers come in with the player, set down about the floors
	_people = TemplePeople::Gather();
	_currentRoom = room;
	_enteredRoom.reset();
	auto model = std::make_unique<TempleCameraModel>(LoadCameraPaths(), _currentRoom);
	_cameraModel = CameraModelRef(*model);
	// The world's camera continues behind the temple with its model, its movement and its count of time
	const auto worldSeconds = camera.GetModelSeconds();
	_worldCamera = camera.ContinueWith(camera.SetModel(std::move(model)));
	_worldCamera->SetModelSeconds(worldSeconds);
	_cameraModel->StartIntro(_currentRoom, false);
	camera.SetOrigin(_cameraModel->GetTargetOrigin());
	camera.SetFocus(_cameraModel->GetTargetFocus());
	ApplyLens();
	CreateScrolls();
}

void TempleInterior::WarmUpVisit(const std::function<void()>& draw)
{
	if (_active || !Locator::rendereringSystem::has_value())
	{
		return;
	}
	// The rooms of the warm-up are in a registry of their own, as a visit makes them
	auto rooms = std::make_unique<ecs::Registry>();
	const auto rotation = portable_math::EulerAngleY(_templeRotation.y);
	for (const auto& [roomType, assetName] : k_TempleInteriorParts)
	{
		addRoomToRegistry(*rooms, assetName, roomType, _templePosition, rotation, glm::vec3(1.0f));
	}
	for (const auto& [roomType, assetName] : k_TempleInteriorGlows)
	{
		addGlowsToRegistry(*rooms, roomType);
	}
	std::swap(_rooms, rooms);
	DrawTemple();
	_active = true;
	_warmUpVisit = true;
	draw();
	_warmUpVisit = false;
	_active = false;
	DrawIsland();
	std::swap(_rooms, rooms);
	// The first visit uses these textures again
	PrepareScrolls();
}

void TempleInterior::EnterLockedRoom(TempleRoom room)
{
	_lock.Lock(room);
	if (_active)
	{
		// The player is in the temple already: all the boxes close first, also for the same room
		CloseAllBoxes();
		GoToRoom(room);
	}
	else
	{
		Activate(room);
	}
}

std::optional<OutsideCamera> TempleInterior::GetOutsideCamera() const
{
	if (!_active)
	{
		return std::nullopt;
	}
	if (_worldCamera == nullptr)
	{
		return std::nullopt;
	}
	return OutsideCamera {.origin = _worldCamera->GetOrigin(), .focus = _worldCamera->GetFocus()};
}

void TempleInterior::PaintOwnCreature()
{
	if (!Locator::playerSystem::has_value() || !Locator::creatureSkinSystem::has_value())
	{
		return;
	}
	const auto local = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	if (const auto creature = Locator::playerSystem::value().GetPrimaryCreature(local); creature.has_value())
	{
		Locator::creatureSkinSystem::value().PaintTattoos(*creature);
	}
}

void TempleInterior::Deactivate()
{
	if (!_active)
	{
		return;
	}
	// The exit paints the skin of the local player's creature again, on this computer only
	PaintOwnCreature();
	// The exit from the temple ends the interface lock of the hand
	EndHandInterfaceLock();
	// The exit gives back the dialogue, the scripts and the bars in this frame step, as the original game does
	NoteFrameWrite(temple::FrameWrite::Exit);
	// The story history's buttons go with the temple
	if (_interface != nullptr)
	{
		_interface->SetStoryHistoryShown(false);
	}
	// Leaving the room the player was kept in ends the game, and the camera does not go out to the island. The temple
	// closes with the same white fade as for each exit.
	if (_lock.GetRoom().has_value())
	{
		_lock.Left();
		Close();
		if (_interface != nullptr)
		{
			_interface->GetScreenFade().FadeFrom(1.0f, glm::vec3(1.0f));
		}
		BringBackDialogue();
		temple_help::GameScripts scripts;
		temple_help::Leave(scripts);
		_leaveTo.reset();
		return;
	}
	LeaveWorldCamera();
	Close();
	// Leaving the temple goes out to the island all white, which fades over a second
	if (_interface != nullptr)
	{
		_interface->GetScreenFade().FadeFrom(1.0f, glm::vec3(1.0f));
	}
	ApplyLens();
	// The temple gives back the dialogue that it kept. Then the help that runs stops as the player leaves.
	BringBackDialogue();
	temple_help::GameScripts scripts;
	temple_help::Leave(scripts);
	_leaveTo.reset();
}

void TempleInterior::LeaveWorldCamera()
{
	if (_worldCamera == nullptr)
	{
		return;
	}
	auto& camera = Locator::camera::value();
	camera.TakeBackFrom(*_worldCamera);
	_worldCamera.reset();
	const auto picked = _leaveTo.has_value() && _leaveToMapPick
	                        ? std::optional(world_camera::Place {.origin = _leaveTo->first, .focus = _leaveTo->second})
	                        : std::nullopt;
	// The fight view is a part of the player's camera of the world. A place picked on the map stops it, and so does the end
	// of its fight.
	if (Locator::creatureFightSystem::has_value())
	{
		Locator::creatureFightSystem::value().ComeOutOfTemple(picked.has_value());
	}
	auto* fight = dynamic_cast<FightCameraModel*>(&camera.GetModel());
	auto* world = dynamic_cast<DefaultWorldCameraModel*>(&camera.GetModel());
	const auto leave = world_camera::OnLeave(picked, world != nullptr || fight != nullptr ? world_camera::Model::World
	                                                                                      : world_camera::Model::Other);
	if (leave.cutTo.has_value())
	{
		// The camera is at the place at once, still
		camera.SetOrigin(leave.cutTo->origin).SetFocus(leave.cutTo->focus);
		camera.SetInterpolatorDuration(std::chrono::microseconds::zero());
		camera.SetInterpolatorTime(std::chrono::microseconds::zero());
		if (world != nullptr)
		{
			world->PlaceAt(leave.cutTo->origin, leave.cutTo->focus);
		}
	}
	if (leave.newWorldModel)
	{
		// The camera that follows the creature gives the camera back first, and a new camera of the player's own takes
		// over at the place
		if (Locator::creatureModeSystem::has_value())
		{
			Locator::creatureModeSystem::value().Leave();
		}
		std::ignore = camera.SetModel(std::make_unique<DefaultWorldCameraModel>(leave.cutTo->origin, leave.cutTo->focus));
		camera.SetForcedTurnPoint(std::nullopt);
	}
	// The fight view started again already, when it stayed
	if (leave.startAgain && world != nullptr)
	{
		world->StartAgain();
	}
	if (leave.startAgain)
	{
		camera.SetForcedTurnPoint(std::nullopt);
	}
	// The temple and realm keys start again with the player's camera
	if ((leave.startAgain || leave.newWorldModel) && Locator::gameKeysSystem::has_value())
	{
		Locator::gameKeysSystem::value().WorldCameraStartsAgain();
	}
	// A place of a challenge's picture puts only the camera there
	if (_leaveTo.has_value() && !_leaveToMapPick)
	{
		camera.SetOrigin(_leaveTo->first).SetFocus(_leaveTo->second);
	}
}

void TempleInterior::EnterMultiplayerFrontEnd()
{
	_multiplayerFrontEnd = true;
	if (!_active)
	{
		Activate(TempleRoom::Multi);
	}
	else if (_currentRoom != TempleRoom::Multi)
	{
		FadeIntoRoom();
	}
	// The camera starts in the room, with no walk through the temple
	if (_cameraModel != nullptr)
	{
		_cameraModel->GoToRoom(TempleRoom::Multi);
	}
}

void TempleInterior::LeaveMultiplayerFrontEnd()
{
	if (!_multiplayerFrontEnd)
	{
		return;
	}
	_multiplayerFrontEnd = false;
	Deactivate();
}

void TempleInterior::CloseForNewLand(bool newTemple)
{
	if (_active)
	{
		// The new land places the camera and starts its own help, so nothing of the walk out is wanted
		_lock.Clear();
		_heldDialogue.reset();
		Close();
		_leaveTo.reset();
	}
	// An entry that waits for its frame goes with the land. The world that its tap stopped starts again.
	_entry.Forget();
	if (std::exchange(_worldPutAway, false))
	{
		_heldDialogue.reset();
		if (Locator::time::has_value())
		{
			Locator::time::value().SetHeld(false);
		}
	}
	// The close above keeps the scrolls first, thus a new temple forgets them after the close
	_keptScrollPositions = temple_scrolls::ScrollsAfterLandChange(_keptScrollPositions, newTemple);
	// The other rooms of a new temple stay closed until the player sees its main room. A load then opens them again when
	// they were open in the save.
	_roomsOpened = _roomsOpened && !newTemple;
}

void TempleInterior::SaveState(ecs::reflection::BinaryWriter& out) const
{
	using ecs::reflection::Save;
	// A load gives the kept dialogue back to its owner, or drops it. Thus the save keeps no dialogue for the temple. The
	// sections of the dialogue and of the help text keep it as the load gives it back, so that a save at once after the
	// load has the same bytes.
	Save(out, false);
	// Then whether the rooms are open, and what the map in the main room's pool shows
	temple::RoomSave rooms {.roomsOpened = _roomsOpened};
	for (size_t i = 0; i < rooms.shown.size(); ++i)
	{
		rooms.shown.at(i) = _toggles.IsShown(static_cast<TempleToggles::Display>(i));
	}
	temple::SaveRooms(out, rooms);
}

bool TempleInterior::LoadState(ecs::reflection::BinaryReader& in)
{
	using ecs::reflection::Load;
	bool held = false;
	Load(in, held);
	temple_help::HeldDialogue dialogue;
	if (held)
	{
		Load(in, dialogue.owner);
		Load(in, dialogue.text.texts);
		Load(in, dialogue.text.waitClick);
		Load(in, dialogue.text.noClick);
	}
	bool roomsOpened = _roomsOpened;
	std::array<bool, TempleToggles::k_Count> shown {};
	for (size_t i = 0; i < shown.size(); ++i)
	{
		shown.at(i) = _toggles.IsShown(static_cast<TempleToggles::Display>(i));
	}
	// A save made before the rooms were kept has none of these
	if (in.Remaining() > 0)
	{
		Load(in, roomsOpened);
		for (auto& each : shown)
		{
			Load(in, each);
		}
	}
	if (in.Failed())
	{
		return false;
	}
	_heldDialogue = held ? std::optional(dialogue) : std::nullopt;
	_roomsOpened = roomsOpened;
	for (size_t i = 0; i < shown.size(); ++i)
	{
		_toggles.SetShown(static_cast<TempleToggles::Display>(i), shown.at(i));
	}
	return true;
}

std::optional<temple_help::HeldDialogue> TempleInterior::GetDialogueBackAtLoad() const
{
	const temple_help::GameDialogue dialogue {};
	return temple_help::ComesBack(_heldDialogue, dialogue.IsControlled());
}

void TempleInterior::BringBackDialogue()
{
	temple_help::GameDialogue dialogue;
	temple_help::BringBackDialogue(dialogue, _heldDialogue);
}

void TempleInterior::SetDrawMakers(DrawMakers makers)
{
	_drawMakers = std::move(makers);
}

void TempleInterior::DrawTemple()
{
	_islandDraw = Locator::rendereringSystem::handle();
	Locator::rendereringSystem::reset(_templeDraw);
	if (!Locator::rendereringSystem::has_value() && _drawMakers.temple)
	{
		_drawMakers.temple();
		_templeDraw = Locator::rendereringSystem::handle();
	}
	// The rooms of this visit are new things, so the draw lists are made again
	if (Locator::rendereringSystem::has_value())
	{
		Locator::rendereringSystem::value().SetLayoutDirty();
	}
}

void TempleInterior::DrawIsland()
{
	Locator::rendereringSystem::reset(std::exchange(_islandDraw, {}));
	if (!Locator::rendereringSystem::has_value() && _drawMakers.island)
	{
		_drawMakers.island();
	}
	// The island's things can have changed while the temple was drawn, so the draw lists are made again
	if (Locator::rendereringSystem::has_value())
	{
		Locator::rendereringSystem::value().SetLayoutDirty();
	}
}

void TempleInterior::Close()
{
	if (_soundsOfCreatureCave)
	{
		StopCreatureCaveSounds();
		_soundsOfCreatureCave = false;
	}
	// The creature's room's flames, smoke and mist are entities of the land's registry, so they go before the land
	_creatureCaveEffects.reset();
	_people.reset();
	// The next visit uses the scrolls' textures again. It also shows each scroll as the player left it.
	if (_scrolls != nullptr)
	{
		_keptScrollPositions = _scrolls->GetKeptScrolls();
		_keptScrolls = _scrolls->TakeTextures();
	}
	_scrolls.reset();
	_signs.reset();
	_challengeRoom.reset();
	// The save game room stays for the next visit, as at its start
	if (_saveGameRoom != nullptr)
	{
		_saveGameRoom->Leave();
	}
	_saveGameQuestion.reset();
	_replay.reset();
	_text.clear();
	if (_interface != nullptr)
	{
		// Nor do the options room's options go out of the temple with the player
		if (_optionsShown)
		{
			_interface->CloseMenu();
		}
		_interface->SetMessage(std::nullopt);
		_interface->SetCaption(std::nullopt);
		_interface->SetMenuInsideTemple(false);
		// The tooltip ends with nothing to keep it
		_interface->SetHandOnScreen(std::nullopt);
		_interface->GetToolTips().ProcessTurn();
	}
	_optionsShown = false;

	auto& config = Locator::config::value();
	config.drawIsland = true;
	config.drawWater = true;
	_rooms->Each<const ecs::components::TempleInteriorPart>(
	    [this](const entt::entity entity, auto&&...) { _rooms->Destroy(entity); });

	auto& camera = Locator::camera::value();
	DrawIsland();
	// The game ends in a room, or a new land comes: the player's camera gets the world's model back, and stays where it is
	if (_worldCamera != nullptr)
	{
		std::ignore = camera.SetModel(_worldCamera->SetModel(nullptr));
		_worldCamera.reset();
	}
	_cameraModel.Reset();
	_transitionRoom.reset();
	_leavingForMapPoint = false;
	_caveTrophies.clear();
	// The seeds by the plinths go as the player leaves, and the room works out the miracles afresh on the next visit
	ClearCaveSeeds();
	// The seeds of the miracles go from the map as the player leaves
	ClearMapSpells();
	_mapInfluence.reset();
	_enteredRoom.reset();
	if (Locator::cameraPathSystem::value().IsPathing())
	{
		Locator::cameraPathSystem::value().Stop();
	}
	// The world starts again from where it stopped
	if (Locator::time::has_value())
	{
		Locator::time::value().SetHeld(false);
	}
	_active = false;
}
