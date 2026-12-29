/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureFromFile.h"

#include <filesystem>
#include <memory>
#include <string_view>

#include <MindFile.h>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Creature/CreatureCarryOver.h"
#include "Creature/CreatureDevelopment.h"
#include "Creature/CreatureMindFileBody.h"
#include "Creature/LeashRules.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/CreatureBodyFile.h"
#include "ECS/CreatureHome.h"
#include "ECS/CreatureListOrder.h"
#include "ECS/CreatureMindLimitsRule.h"
#include "ECS/OwnTemple.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "PlayerSlots.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/ScriptPropertyRules.h"

namespace openblack::ecs::creature_from_file
{
namespace
{

/// Makes the creature on the ground at the place, and makes it the creature of the owner. The mind file gives its mind,
/// its body, its alignment and its tattoos. It knows every leash, and it grows up fully at once. A new clan creature has
/// no mind file: it takes each stage before the last one, one after the other, before it gets its leashes.
entt::entity MakeFromMind(PlayerNames owner, CreatureType species, map_coords::MapCoords coords,
                          std::shared_ptr<const creaturemind::MindFileData> file, entt::id_type mindId, std::string_view source,
                          bool clanOrder = false)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The new creature replaces the creature that the owner has as their creature
	const auto replaced =
	    Locator::playerSystem::has_value() && Locator::playerSystem::value().GetPrimaryCreature(owner).has_value();
	const auto position = map_coords::ToWorld(Locator::terrainSystem::value(), coords);
	const auto creature = archetypes::CreatureArchetype::Create(position, owner, species, 0, creature_file_load::k_StartYaw,
	                                                            archetypes::CreatureArchetype::StartScale(species),
	                                                            archetypes::CreatureArchetype::StartBody(species));
	if (Locator::playerSystem::has_value())
	{
		Locator::playerSystem::value().MakePrimaryCreature(creature);
	}
	if (replaced && Locator::leashSystem::has_value())
	{
		Locator::leashSystem::value().SetLeashable(creature, true);
	}

	// The creature takes up the mind, the body, the alignment and the tattoos that the file keeps
	if (file != nullptr)
	{
		if (Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().TakeUpMindFile(creature, file);
			// After it takes up the file, each leash word of its mind is set. It grows up fully below.
			Locator::creatureMindSystem::value().LearnEveryLeash(creature);
		}
		if (const auto body = creature_mind_body::FromMindFile(*file); body.has_value())
		{
			creature_body_file::Apply(registry, creature, *body);
		}
		registry.Get<components::Creature>(creature).mind = mindId;
	}
	if (clanOrder && Locator::creatureMindSystem::has_value())
	{
		for (uint32_t stage = 0; stage < clan_creature_order::k_StagesBeforeLeashes; ++stage)
		{
			Locator::creatureMindSystem::value().MoveToStage(creature, stage);
		}
	}

	// It knows every leash, and it grows up fully at once
	if (Locator::leashSystem::has_value())
	{
		auto& leashes = Locator::leashSystem::value();
		for (const auto type : creature_leash::k_Types)
		{
			leashes.SetKnown(creature, type, true);
		}
	}
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().MoveToStage(creature, creature_file_load::k_LoadedStage);
	}
	if (Locator::leashSystem::has_value())
	{
		auto& leashes = Locator::leashSystem::value();
		const auto& leash = registry.Get<const components::CreatureLeash>(creature);
		if (creature_development::ReleasedFromHome(creature_file_load::k_LoadedStage, leash.confinementRadius,
		                                           leashes.IsLeashed(creature)))
		{
			leashes.ClearConfinement(creature);
		}
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Made creature {} for player {} from {} at {:.1f}, {:.1f}",
	                   entt::to_integral(creature), static_cast<int>(owner), source, position.x, position.z);
	return creature;
}

} // namespace

bool PlayerInGame(PlayerNames name)
{
	if (name == PlayerNames::NEUTRAL)
	{
		return true;
	}
	bool found = false;
	Locator::entitiesRegistry::value().Each<const components::Player>(
	    [&found, name](const components::Player& player) { found = found || player.name == name; });
	return found;
}

Result Make(const Order& order)
{
	Result result;

	// The game reads the mind file through the resource cache, from the creature mind folder of the game
	std::shared_ptr<const creature::CreatureMind> mind;
	entt::id_type mindId = 0;
	if (Locator::resources::has_value() && Locator::filesystem::has_value())
	{
		// The file can be the file of the player's kept creature, so the files that wait go to the disk first
		if (Locator::creatureCarryOverSystem::has_value())
		{
			Locator::creatureCarryOverSystem::value().FinishWrites();
		}
		auto& minds = Locator::resources::value().GetCreatureMinds();
		// A script can write the name of the file in a letter case that is not the case on the disk
		const auto& files = Locator::filesystem::value();
		const auto path = filesystem::FileSystemInterface::PathInAnyCase(
		    files.GetGamePath(), files.GetPath<filesystem::Path::CreatureMind>() / order.fileName);
		const auto loaded = minds.Load(order.fileName, resources::CreatureMindLoader::FromDiskTag {}, path);
		mindId = loaded.first->first;
		mind = loaded.first->second.handle();
	}
	const auto fileOpens = mind != nullptr && mind->result != creaturemind::MindResult::ErrCantOpen;
	const auto coords = map_coords::FromMetres(order.place);
	const auto species = script::property_rules::CreatureTypeFromScript(order.speciesRow, CreatureSpeciesCount());
	result.refusal = creature_file_load::WhyNot({.playerInGame = PlayerInGame(order.owner),
	                                             .fileOpens = fileOpens,
	                                             .onMap = map_coords::InBounds(coords) && Locator::terrainSystem::has_value(),
	                                             .species = species});
	if (result.refusal != creature_file_load::Refusal::None)
	{
		if (result.refusal == creature_file_load::Refusal::NoPlayer)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "{}", creature_file_load::k_NoPlayerMessage);
		}
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "No creature made from the mind file {}: reason {}", order.fileName,
		                   static_cast<int>(result.refusal));
		return result;
	}

	const auto replaced =
	    Locator::playerSystem::has_value() && Locator::playerSystem::value().GetPrimaryCreature(order.owner).has_value();
	if (replaced)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "{}", creature_file_load::k_OverwriteMessage);
	}
	result.replaced = replaced;
	result.creature = MakeFromMind(order.owner, *species, coords,
	                               mind->Loaded() ? std::make_shared<const creaturemind::MindFileData>(mind->data) : nullptr,
	                               mindId, fmt::format("the mind file {}", order.fileName));
	return result;
}

namespace
{

/// The god brings the creature of the mind file to the creature home of its citadel, or gives why it brings none
Result BringMind(PlayerNames owner, std::shared_ptr<const creaturemind::MindFileData> mind, bool file, bool readable,
                 std::string_view source)
{
	Result result;
	const auto& registry = Locator::entitiesRegistry::value();
	const auto home = creature_home::CitadelCreatureHomeOf(registry, owner);
	const auto species =
	    readable ? script::property_rules::CreatureTypeFromScript(mind->speciesRow, CreatureSpeciesCount()) : std::nullopt;
	const bool hasCreature =
	    Locator::playerSystem::has_value() && Locator::playerSystem::value().GetPrimaryCreature(owner).has_value();
	result.refusal = creature_file_load::WhyNotBrought(
	    {.citadel = home.has_value(),
	     .file = file,
	     .readable = readable,
	     .onMap = home.has_value() && map_coords::InBounds(*home) && Locator::terrainSystem::has_value(),
	     .species = species,
	     .hasCreature = hasCreature});
	if (result.refusal != creature_file_load::Refusal::None)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The god {} brings no creature from {}: reason {}", static_cast<int>(owner),
		                   source, static_cast<int>(result.refusal));
		return result;
	}
	// The start sends only the cell of the home, so the creature comes in the middle of that cell
	result.creature = MakeFromMind(owner, *species, map_coords::MiddleOfCell(*home), std::move(mind), 0, source);
	return result;
}

} // namespace

Result Bring(PlayerNames owner, std::span<const uint8_t> file)
{
	// The bytes came from the player before the start, as the game reads the file of a creature. Each computer of the
	// game reads them with the same species rows, also when only some computers have the files of Creature Isle.
	auto mind = std::make_shared<creaturemind::MindFileData>();
	const auto readable = !file.empty() && creaturemind::Read(file, *mind, creaturemind::MindNames::FromVersion21,
	                                                          SyncedCreatureMindLimits()) == creaturemind::MindResult::Success;
	return BringMind(owner, std::move(mind), !file.empty(), readable,
	                 fmt::format("the creature file of {} bytes that its player sent", file.size()));
}

Result BringClanOrder(PlayerNames owner, const clan_creature_order::Order& order)
{
	Result result;
	auto& registry = Locator::entitiesRegistry::value();
	const auto home = creature_home::CitadelCreatureHomeOf(registry, owner);
	// The game reads the row of the creature table with no check. openblack makes no creature for a row past the table
	// (vanilla-bugs row 791).
	const auto species = order.row >= 0 ? script::property_rules::CreatureTypeFromScript(static_cast<uint32_t>(order.row),
	                                                                                     CreatureSpeciesCount())
	                                    : std::nullopt;
	// The game stops when the god has a creature already. openblack makes no second creature (vanilla-bugs row 792).
	const bool hasCreature =
	    Locator::playerSystem::has_value() && Locator::playerSystem::value().GetPrimaryCreature(owner).has_value();
	result.refusal = creature_file_load::WhyNotBrought(
	    {.citadel = home.has_value(),
	     .file = true,
	     .readable = true,
	     .onMap = home.has_value() && map_coords::InBounds(*home) && Locator::terrainSystem::has_value(),
	     .species = species,
	     .hasCreature = hasCreature});
	if (result.refusal != creature_file_load::Refusal::None)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The god {} makes no new clan creature of row {}: reason {}",
		                   static_cast<int>(owner), order.row, static_cast<int>(result.refusal));
		return result;
	}
	// The start sends only the cell of the home, so the creature comes in the middle of that cell
	result.creature = MakeFromMind(owner, *species, map_coords::MiddleOfCell(*home), nullptr, 0,
	                               fmt::format("the order to make a new clan creature of row {}", order.row), true);
	registry.Get<components::Creature>(*result.creature).name = order.name;
	return result;
}

Result BringKept(PlayerNames owner, std::shared_ptr<const creaturemind::MindFileData> mind)
{
	// The profile keeps the creature in its files, which the game read when it kept none in memory
	const bool kept = mind != nullptr;
	return BringMind(owner, std::move(mind), kept, kept, "the creature that the profile keeps");
}

Result BringTyke(PlayerNames owner, entt::entity master, std::shared_ptr<const creaturemind::MindFileData> mind)
{
	Result result;
	auto& registry = Locator::entitiesRegistry::value();
	const auto home = creature_home::CitadelCreatureHomeOf(registry, owner);
	const auto temple = own_temple::Of(registry, owner);
	const auto* templePlace = temple != entt::null ? registry.TryGet<const components::Transform>(temple) : nullptr;
	const bool kept = mind != nullptr;
	const auto species =
	    kept ? script::property_rules::CreatureTypeFromScript(mind->speciesRow, CreatureSpeciesCount()) : std::nullopt;
	std::optional<map_coords::MapCoords> coords;
	if (home.has_value() && templePlace != nullptr)
	{
		// The creature home counts as the middle of its cell
		const auto cell = map_coords::MiddleOfCell(*home);
		coords = creature_carry_over::TykeArrivalCoords({map_coords::ToMetres(cell.x), map_coords::ToMetres(cell.z)},
		                                                {templePlace->position.x, templePlace->position.z});
	}
	result.refusal = creature_file_load::WhyNotBrought(
	    {.citadel = coords.has_value(),
	     .file = kept,
	     .readable = kept,
	     .onMap = coords.has_value() && map_coords::InBounds(*coords) && Locator::terrainSystem::has_value(),
	     .species = species,
	     .hasCreature = false});
	if (result.refusal != creature_file_load::Refusal::None)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The god {} brings no tyke: reason {}", static_cast<int>(owner),
		                   static_cast<int>(result.refusal));
		return result;
	}

	const auto position = map_coords::ToWorld(Locator::terrainSystem::value(), *coords);
	const auto tyke = archetypes::CreatureArchetype::Create(
	    position, PlayerNames::NEUTRAL, *species, 0, creature_file_load::k_StartYaw,
	    archetypes::CreatureArchetype::StartScale(*species), archetypes::CreatureArchetype::StartBody(*species));
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().TakeUpMindFile(tyke, mind);
	}
	if (const auto body = creature_mind_body::FromMindFile(*mind); body.has_value())
	{
		creature_body_file::Apply(registry, tyke, *body);
	}

	// Only the link starts now. The file gives whether the tyke follows its master, and how far it goes from its home.
	uint32_t order = 0;
	registry.Each<const components::TykeMaster>(
	    [&order](const components::TykeMaster& link) { order = std::max(order, link.order + 1); });
	const auto* record = registry.TryGet<const components::TykeLinkRecord>(tyke);
	const bool follow = record != nullptr && record->follow;
	registry.AssignOrReplace<components::TykeMaster>(
	    tyke, components::TykeMaster {.master = master, .follow = follow, .order = order});
	registry.AssignOrReplace<components::Tyke>(tyke);
	registry.AssignOrReplace<components::TykeLinkRecord>(tyke, creature_list::PlaceInMadeOrder(registry, master), follow);
	result.creature = tyke;
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The god {} brings tyke {} of creature {} at {:.1f}, {:.1f}",
	                   static_cast<int>(owner), entt::to_integral(tyke), entt::to_integral(master), position.x, position.z);
	return result;
}

std::optional<entt::entity> MakePlain(int32_t row, int32_t playerNumber, glm::vec2 place)
{
	// The game reads the row and the player with no check. openblack makes no creature for a row past the creature table
	// or a number that is not a player of a land (vanilla-bugs row 947).
	std::optional<CreatureType> species;
	if (row >= 0)
	{
		species = script::property_rules::CreatureTypeFromScript(static_cast<uint32_t>(row), CreatureSpeciesCount());
	}
	const bool landPlayer = playerNumber >= 0 && static_cast<size_t>(playerNumber) < player_slots::k_LandSlots;
	const auto owner = landPlayer ? static_cast<PlayerNames>(playerNumber) : PlayerNames::NEUTRAL;
	const auto coords = map_coords::FromMetres(place);
	const bool onMap = map_coords::InBounds(coords) && Locator::terrainSystem::has_value();
	const bool hasCreature = landPlayer && Locator::playerSystem::has_value() &&
	                         Locator::playerSystem::value().GetPrimaryCreature(owner).has_value();
	if (!ScriptMakesPlainCreature(species.has_value(), landPlayer, onMap, hasCreature))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("scripting"), "The land script makes no creature of row {} for player {}", row,
		                   playerNumber);
		return std::nullopt;
	}
	if (owner != PlayerNames::NEUTRAL && Locator::playerSystem::has_value())
	{
		Locator::playerSystem::value().EnsurePlayer(owner);
	}
	const auto position = map_coords::ToWorld(Locator::terrainSystem::value(), coords);
	const auto creature = archetypes::CreatureArchetype::Create(position, owner, *species, 0, creature_file_load::k_StartYaw,
	                                                            archetypes::CreatureArchetype::StartScale(*species),
	                                                            archetypes::CreatureArchetype::StartBody(*species));
	if (Locator::playerSystem::has_value())
	{
		Locator::playerSystem::value().MakePrimaryCreature(creature);
	}
	return creature;
}

} // namespace openblack::ecs::creature_from_file
