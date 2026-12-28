/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CreatureCarryOverSystem.h"

#include <algorithm>
#include <array>
#include <optional>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include <MindFile.h>
#include <PhysiqueFile.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Common/PlayerProfiles.h"
#include "Creature/CreatureMindFileBody.h"
#include "Creature/CreatureSpells.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureFileSave.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/CreatureBodyFile.h"
#include "ECS/CreatureMindLimitsRule.h"
#include "ECS/CreatureOwnValueRule.h"
#include "ECS/CreatureTattooChange.h"
#include "ECS/Registry.h"
#include "ECS/SaveFileWriter.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureWebPageSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// A creature made from its file faces as one a land's set-up makes from a file does
constexpr float k_ArrivalYawDegrees = 180.0f;

/// The first player, who gets the creature that came from the last land. Only a game alone goes from land to land.
PlayerNames FirstPlayer()
{
	return Locator::playerSystem::has_value() ? Locator::playerSystem::value().GetLocalPlayer() : PlayerNames::PLAYER_ONE;
}

/// The player of this computer, whose profile files keep the creature
PlayerNames OwnPlayer()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
}

bool NetworkGame()
{
	return Locator::time::has_value() && Locator::time::value().IsNetworkGame();
}

/// The player's creature: the first they got, the one they lead on the leash
std::optional<entt::entity> PlayersCreature()
{
	return Locator::leashSystem::has_value() ? Locator::leashSystem::value().PlayersCreature(OwnPlayer()) : std::nullopt;
}
} // namespace

CreatureCarryOverSystem::CreatureCarryOverSystem(std::optional<std::filesystem::path> folder, ProfileFile profileFile,
                                                 MindWritten mindWritten, bool skirmishTakesTyke)
    : _folder(std::move(folder))
    , _profileFile(std::move(profileFile))
    , _mindWritten(std::move(mindWritten))
    , _skirmishTakesTyke(skirmishTakesTyke)
{
}

CreatureCarryOverSystem::~CreatureCarryOverSystem() = default;

void CreatureCarryOverSystem::FinishWrites() const
{
	if (_writer != nullptr)
	{
		_writer->Flush();
	}
}

std::optional<std::filesystem::path> CreatureCarryOverSystem::ProfilePhysique() const
{
	// The caller reads the file, so the files that the system wrote before go to the disk first
	FinishWrites();
	if (!_folder.has_value() || !_profileFile)
	{
		return std::nullopt;
	}
	const auto file = _profileFile();
	return file.has_value() ? std::optional(creature_carry_over::KeptFilesIn(*_folder, *file).physique) : std::nullopt;
}

std::optional<std::filesystem::path> CreatureCarryOverSystem::ProfileMind() const
{
	// The caller reads the file, so the files that the system wrote before go to the disk first
	FinishWrites();
	if (!_folder.has_value() || !_profileFile)
	{
		return std::nullopt;
	}
	const auto file = _profileFile();
	return file.has_value() ? std::optional(creature_carry_over::KeptFilesIn(*_folder, *file).mind) : std::nullopt;
}

std::optional<std::filesystem::path> CreatureCarryOverSystem::TykeFile() const
{
	if (!_skirmishTakesTyke || !_folder.has_value() || !_profileFile)
	{
		return std::nullopt;
	}
	const auto file = _profileFile();
	if (!file.has_value())
	{
		return std::nullopt;
	}
	// The files that the system wrote before go to the disk first
	FinishWrites();
	auto tyke = creature_carry_over::KeptFilesIn(*_folder, *file).tyke;
	std::error_code error;
	return std::filesystem::exists(tyke, error) ? std::optional(std::move(tyke)) : std::nullopt;
}

bool CreatureCarryOverSystem::HasTykeFile() const
{
	return TykeFile().has_value();
}

std::shared_ptr<const creaturemind::MindFileData> CreatureCarryOverSystem::ReadTyke() const
{
	const auto path = TykeFile();
	if (!path.has_value())
	{
		return nullptr;
	}
	auto file = std::make_shared<creaturemind::MindFileData>();
	const auto read = creaturemind::ReadFile(*path, *file, creaturemind::MindNames::FromVersion21, ecs::CreatureMindLimits());
	if (read != creaturemind::MindResult::Success)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The player's tyke could not be read from {}: {}",
		                   player_profiles::PathForLog(*path), creaturemind::ResultToStr(read));
		return nullptr;
	}
	return file;
}

std::optional<creature_carry_over::KeptFiles> CreatureCarryOverSystem::Files() const
{
	if (!_folder.has_value() || !_profileFile)
	{
		return std::nullopt;
	}
	// The game's own file, once a game has started; before that the profile picked
	const auto file = _gameFile.has_value() ? _gameFile : _profileFile();
	if (!file.has_value())
	{
		return std::nullopt;
	}
	return creature_carry_over::KeptFilesIn(*_folder, *file);
}

bool CreatureCarryOverSystem::NetworkLand()
{
	_networkLand = _networkLand || NetworkGame();
	return _networkLand;
}

void CreatureCarryOverSystem::KeepPlayersCreature()
{
	// In a network game, the player's creature is the creature that the god of this computer brought
	if (const auto creature = NetworkLand() ? _brought : PlayersCreature(); creature.has_value())
	{
		KeepCreature(*creature);
		// In Creature Isle, the first tyke that a script gave to the player's creature is written to the tyke file
		if (NetworkLand())
		{
			return;
		}
		std::optional<std::pair<uint32_t, entt::entity>> first;
		Locator::entitiesRegistry::value().Each<const TykeMaster>([&](entt::entity tyke, const TykeMaster& link) {
			if (link.master == *creature && (!first.has_value() || link.order < first->first))
			{
				first = std::pair {link.order, tyke};
			}
		});
		if (first.has_value())
		{
			WriteTyke(first->second);
		}
	}
}

namespace
{

/// The creature file of a creature as it is now, with the tattoos that this computer shows
std::optional<creaturemind::MindFileData> FileOf(const ecs::Registry& registry, entt::entity creature)
{
	if (!registry.Valid(creature) || !Locator::creatureMindSystem::has_value())
	{
		return std::nullopt;
	}
	auto file = Locator::creatureMindSystem::value().SaveMind(creature);
	if (!file.has_value())
	{
		return std::nullopt;
	}
	// The file keeps the tattoos that this computer shows. In a network game, a change from the tattoo editor stays on
	// this computer, and the creature takes it into the next game.
	if (const auto* tattoos = registry.TryGet<const CreatureTattoos>(creature))
	{
		std::array<uint32_t, creature_tattoo::k_SlotCount> words {};
		std::ranges::transform(ecs::creature_tattoo_change::ShownSlots(*tattoos), words.begin(), creature_tattoo::ToWord);
		file->tattooHeader = words;
		file->tattoo = ecs::creature_tattoo_change::ShownPictures(*tattoos);
	}
	return file;
}

} // namespace

std::optional<std::vector<uint8_t>> CreatureCarryOverSystem::CreatureFile(entt::entity creature) const
{
	const auto file = FileOf(Locator::entitiesRegistry::value(), creature);
	return file.has_value() ? std::optional(creaturemind::Write(*file)) : std::nullopt;
}

void CreatureCarryOverSystem::KeepCreature(entt::entity creature)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.Valid(creature) ? registry.TryGet<const Creature>(creature) : nullptr;
	if (body == nullptr || !Locator::creatureMindSystem::has_value() ||
	    !creature_carry_over::WritesToPlayersFiles(
	        {.networkGame = NetworkLand(), .localPlayers = body->owner == OwnPlayer(), .broughtHere = _brought == creature}))
	{
		return;
	}
	auto file = FileOf(registry, creature);
	if (!file.has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The player's creature {} has no mind yet to keep for the next land",
		                   entt::to_integral(creature));
		return;
	}
	// Its physique is saved beside its mind: its body as it is now, but for the alignment, as no spell made it
	const auto now = ecs::creature_body_file::Capture(registry, creature);
	const creature_spells::SavedBody nowValues {
	    .size = now.size.value_or(1.0f), .strength = now.strength, .alignment = now.alignment.value_or(0.0f)};
	const auto* spells = registry.TryGet<const CreatureSpells>(creature);
	const auto saved =
	    spells != nullptr ? creature_spells::ValuesToSave(spells->spells, nowValues, ecs::CreatureOwnValueRule()) : nowValues;
	const auto physique = creature_mind_body::ToPhysiqueFile(now, file->speciesRow, saved.alignment);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Kept the player's creature {} for the next land", entt::to_integral(creature));
	auto kept = std::make_shared<const creaturemind::MindFileData>(std::move(*file));
	Write(kept, physique);
	Keep(std::move(kept));
}

void CreatureCarryOverSystem::Write(std::shared_ptr<const creaturemind::MindFileData> mind,
                                    creaturemind::PhysiqueFileData physique) const
{
	const auto kept = Files();
	if (!kept.has_value())
	{
		return;
	}
	if (_mindWritten)
	{
		_mindWritten(kept->mind.filename().string(), mind);
	}
	if (_writer == nullptr)
	{
		_writer = std::make_unique<ecs::save_files::BackgroundWriter>();
	}
	// The game makes the contents now. The writer puts them on the disk later, in the order that they came.
	_writer->Queue(player_profiles::PathForLog(kept->mind), [folder = *_folder, files = *kept, mind = std::move(mind),
	                                                         physique = std::move(physique)] {
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		const auto written = creaturemind::WriteFile(files.mind, *mind);
		if (written != creaturemind::MindResult::Success)
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "The player's creature could not be written to {}: {}",
			                   player_profiles::PathForLog(files.mind), creaturemind::ResultToStr(written));
			return false;
		}
		if (!creaturemind::WritePhysiqueFile(files.physique, physique))
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "The player's creature's physique could not be written to {}",
			                   player_profiles::PathForLog(files.physique));
			return false;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Wrote the player's creature to {} and its physique beside it",
		                   player_profiles::PathForLog(files.mind));
		return true;
	});
}

void CreatureCarryOverSystem::ReadIfNoneKept()
{
	if (_kept != nullptr)
	{
		return;
	}
	FinishWrites();
	const auto files = Files();
	if (!files.has_value())
	{
		return;
	}
	const auto& path = files->mind;
	std::error_code error;
	if (!std::filesystem::exists(path, error))
	{
		return;
	}
	auto file = std::make_shared<creaturemind::MindFileData>();
	const auto limits = ecs::CreatureMindLimits();
	const auto read = creaturemind::ReadFile(path, *file, creaturemind::MindNames::FromVersion21, limits);
	if (read != creaturemind::MindResult::Success)
	{
		const auto why = ecs::IsleSpeciesRefusal(file->speciesRow, read, limits);
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The player's kept creature could not be read from {}: {}",
		                   player_profiles::PathForLog(path), why.value_or(creaturemind::ResultToStr(read)));
		return;
	}
	if (creature_carry_over::RestoreLostLeashes(*file))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The player's kept creature got back the leashes that its file lost");
	}
	_kept = std::move(file);
}

void CreatureCarryOverSystem::Keep(std::shared_ptr<const creaturemind::MindFileData> file)
{
	if (file != nullptr)
	{
		_kept = std::move(file);
	}
}

std::shared_ptr<const creaturemind::MindFileData> CreatureCarryOverSystem::Kept() const
{
	return _kept;
}

std::shared_ptr<const creaturemind::MindFileData> CreatureCarryOverSystem::KeptOrRead()
{
	ReadIfNoneKept();
	return _kept;
}

std::optional<entt::entity> CreatureCarryOverSystem::LoadPlayersCreature(glm::vec2 place, KeptCreatureSource source)
{
	if (PlayersCreature().has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The player already has a creature, so theirs is not loaded");
		return std::nullopt;
	}
	// The creature comes from what the last land kept. With none kept, the game reads the file of an earlier game, when
	// the source permits it.
	if (source == KeptCreatureSource::GameOrProfileFile)
	{
		ReadIfNoneKept();
	}
	if (_kept == nullptr || !Locator::terrainSystem::has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The player has no creature kept to load");
		return std::nullopt;
	}
	const auto body = creature_mind_body::FromMindFile(*_kept);
	if (!body.has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The player's kept creature is of no species the game knows");
		return std::nullopt;
	}
	const auto position = map_coords::ToWorld(Locator::terrainSystem::value(), creature_carry_over::ArrivalCoords(place));
	const auto species = body->species;
	// The game makes a new creature of the species first, so the body draws its spread strength and fatness. The
	// numbers of the file then replace them.
	auto start = archetypes::CreatureArchetype::StartBody(species);
	start.alignment = body->alignment.value_or(0.0f);
	start.fatness = body->fatness;
	start.strength = body->strength;
	const auto creature =
	    archetypes::CreatureArchetype::Create(position, FirstPlayer(), species, 0, creature_carry_over::k_ArrivalYaw,
	                                          body->size.value_or(archetypes::CreatureArchetype::StartScale(species)), start);
	auto& registry = Locator::entitiesRegistry::value();
	// It keeps the exact map position where it arrives
	ecs::thing_map_place::Keep(registry, creature, creature_carry_over::ArrivalCoords(place));
	ecs::creature_body_file::Apply(registry, creature, *body);
	if (Locator::creatureMindSystem::has_value())
	{
		// It reads its mind from the file at once, over the mind that it got as the game made it
		Locator::creatureMindSystem::value().LoadMind(creature, _kept);
	}

	// It starts out of sight, with the sound of sparkling, and sparkles into sight. This is the creature's own fizz, so a
	// save keeps it and stops it as it stops any fizz of the creature.
	if (Locator::creatureFizzSystem::has_value())
	{
		auto& fizz = Locator::creatureFizzSystem::value();
		fizz.SetFizz(creature, 1.0f, 0.0f, false);
		fizz.SetFizz(creature, 0.0f, creature_carry_over::k_ArrivalSeconds, false);
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Loaded the player's creature {} at {:.1f}, {:.1f}", entt::to_integral(creature),
	                   position.x, position.z);
	return creature;
}

void CreatureCarryOverSystem::WriteTyke(entt::entity tyke) const
{
	const auto kept = Files();
	auto file = FileOf(Locator::entitiesRegistry::value(), tyke);
	if (!kept.has_value() || !file.has_value())
	{
		return;
	}
	if (_writer == nullptr)
	{
		_writer = std::make_unique<ecs::save_files::BackgroundWriter>();
	}
	// Only the mind of the tyke is written. It has no physique file.
	_writer->Queue(player_profiles::PathForLog(kept->tyke), [folder = *_folder, path = kept->tyke, mind = std::move(*file)] {
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		const auto written = creaturemind::WriteFile(path, mind);
		if (written != creaturemind::MindResult::Success)
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "The tyke could not be written to {}: {}",
			                   player_profiles::PathForLog(path), creaturemind::ResultToStr(written));
			return false;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Wrote the tyke of the player's creature to {}",
		                   player_profiles::PathForLog(path));
		return true;
	});
}

void CreatureCarryOverSystem::SaveAsTheyLive()
{
	std::vector<entt::entity> creatures;
	Locator::entitiesRegistry::value().Each<const Creature, const CreatureNeeds>(
	    [&creatures](entt::entity entity, const Creature& /*creature*/, const CreatureNeeds& /*needs*/) {
		    creatures.push_back(entity);
	    });
	for (const auto creature : creatures)
	{
		SaveAsItLives(creature);
	}
}

void CreatureCarryOverSystem::SaveAsItLives(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (NetworkLand())
	{
		// Each computer writes only the creature of its own god, so the count stays out of the world
		if (_brought != entity || !registry.Valid(entity) || !registry.AllOf<CreatureNeeds>(entity))
		{
			return;
		}
		const auto turns = registry.Get<const CreatureNeeds>(entity).needs.turns;
		const auto before = std::exchange(_broughtTurnsSeen, turns);
		if (!creature_carry_over::SavesAsItLives(before.value_or(turns), turns))
		{
			return;
		}
	}
	else
	{
		if (!registry.Valid(entity) || !registry.AllOf<Creature, CreatureNeeds>(entity))
		{
			return;
		}
		// In Creature Isle, a tyke of the player's creature is written to the tyke file of the player
		const auto* link = registry.TryGet<const TykeMaster>(entity);
		const bool playersTyke = registry.AllOf<Tyke>(entity) && link != nullptr && registry.Valid(link->master) &&
		                         registry.AllOf<Creature>(link->master) &&
		                         registry.Get<const Creature>(link->master).owner == OwnPlayer();
		if (!playersTyke && registry.Get<const Creature>(entity).owner != OwnPlayer())
		{
			return;
		}
		const auto turns = registry.Get<const CreatureNeeds>(entity).needs.turns;
		auto* save = registry.TryGet<CreatureFileSave>(entity);
		if (save == nullptr)
		{
			// For a creature first looked at now, only its number of turns tells if the game writes it
			save = &registry.Assign<CreatureFileSave>(entity, turns);
		}
		const bool due = creature_carry_over::SavesAsItLives(save->turnsSeen, turns);
		save->turnsSeen = turns;
		if (!due)
		{
			return;
		}
		if (playersTyke)
		{
			WriteTyke(entity);
			return;
		}
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The player's creature {} has lived another {} turns", entt::to_integral(entity),
	                   creature_carry_over::k_SaveEveryTurns);
	KeepCreature(entity);
	// The game writes the web page with the files of a creature that lives on, but not when a land keeps it
	if (Locator::creatureWebPageSystem::has_value())
	{
		Locator::creatureWebPageSystem::value().WritePage(entity);
	}
}

void CreatureCarryOverSystem::ProcessTurn()
{
	// Each turn of a network game marks the land as a network game, so that the land clear knows it
	std::ignore = NetworkLand();
	if (_landKeepsCreatures)
	{
		SaveAsTheyLive();
	}
}

void CreatureCarryOverSystem::CreatureTurn(entt::entity creature)
{
	if (_landKeepsCreatures)
	{
		SaveAsItLives(creature);
	}
}

void CreatureCarryOverSystem::Reset()
{
	_brought.reset();
	_broughtTurnsSeen.reset();
	_networkLand = false;
}

void CreatureCarryOverSystem::SetBroughtCreature(entt::entity creature)
{
	_networkLand = true;
	_brought = creature;
	_broughtTurnsSeen.reset();
}

void CreatureCarryOverSystem::SetLandKeepsCreatures(bool keeps)
{
	_landKeepsCreatures = keeps;
}

void CreatureCarryOverSystem::EndGame()
{
	if (_landKeepsCreatures)
	{
		KeepPlayersCreature();
	}
	// The files are on the disk before the next game or the menu reads them
	FinishWrites();
}

void CreatureCarryOverSystem::StartGame()
{
	auto file = _profileFile ? _profileFile() : std::nullopt;
	if (file != _gameFile)
	{
		_kept.reset();
	}
	_gameFile = std::move(file);
}
