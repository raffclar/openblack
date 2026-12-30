/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HelpQueryFacts.h"

#include <algorithm>

#include <LNDFile.h>

#include "3D/CreatureBody.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Creature/CreatureAudio.h"
#include "Creature/TempleLeashes.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/FemaleCreature.h"
#include "ECS/Components/Firefly.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerDeath.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/DiscipleRules.h"
#include "ECS/Registry.h"
#include "ECS/Systems/FishFarmSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "ScriptHeaders/ScriptDeadLiving.h"

using namespace openblack;
using namespace openblack::ecs::components;
using help_query::Texts;

namespace
{

constexpr Texts k_None {.first = 0, .last = 0};

template <typename Row>
Texts TextsOfRow(const Row& row)
{
	return {.first = static_cast<uint32_t>(row.helpStartEnum), .last = static_cast<uint32_t>(row.helpEndEnum)};
}

/// A row of a table by an index, or none past its end
template <typename Rows, typename Index>
std::optional<Texts> RowTexts(const Rows& rows, Index index)
{
	const auto i = static_cast<size_t>(index);
	if (i >= rows.size())
	{
		return std::nullopt;
	}
	return TextsOfRow(rows[i]);
}

/// The texts of a row that the edition adds after the rows of the info of the game, counted from the first added row. No
/// texts when there is no such row.
template <typename Row>
std::optional<Texts> AddedRowTexts(info::Table table, size_t index)
{
	if (!Locator::infoExtras::has_value())
	{
		return std::nullopt;
	}
	const auto row = Locator::infoExtras::value().ExtraRow<Row>(table, index);
	return row.has_value() ? std::optional(TextsOfRow(*row)) : std::nullopt;
}

/// The texts of a row of a table by its number in the file of the edition
template <typename Row, size_t Count, typename Index>
std::optional<Texts> RowTexts(const std::array<Row, Count>& rows, info::Table table, Index index)
{
	const auto i = static_cast<size_t>(index);
	return i < rows.size() ? RowTexts(rows, i) : AddedRowTexts<Row>(table, i - rows.size());
}

bool IsLocalPlayers(std::optional<PlayerNames> player)
{
	const auto local = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	return player.has_value() && *player == local;
}

/// The texts of the thing's kind, from its row in the info tables
Texts KindTexts(entt::entity thing)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& info = Locator::infoConstants::value();
	if (const auto* row = ecs::world_objects::HelpInfoOf(thing); row != nullptr)
	{
		return TextsOfRow(*row);
	}
	if (const auto* animal = registry.TryGet<const Animal>(thing))
	{
		return RowTexts(info.animal, animal->type).value_or(k_None);
	}
	if (const auto* flowers = registry.TryGet<const Flowers>(thing))
	{
		return RowTexts(info.flowers, info::Table::Flowers, flowers->type).value_or(k_None);
	}
	if (const auto* reward = registry.TryGet<const Reward>(thing))
	{
		return RowTexts(info.reward, reward->type).value_or(k_None);
	}
	if (const auto* highlight = registry.TryGet<const ScriptHighlight>(thing))
	{
		return RowTexts(info.scriptHighlight, info::Table::ScriptHighlight, highlight->kind).value_or(k_None);
	}
	// The dojo and the stadium of Creature Isle have a table of their own
	if (const auto* building = registry.TryGet<const CreatureIslesBuilding>(thing))
	{
		return AddedRowTexts<GCreatureIslesBuildingInfo>(info::Table::CreatureIslesBuildings, building->row).value_or(k_None);
	}
	// The rows of Creature Isle that come after the rows of the base game, such as the marble arena
	if (const auto* feature = registry.TryGet<const Feature>(thing))
	{
		return RowTexts(info.feature, info::Table::Feature, feature->type).value_or(k_None);
	}
	if (const auto* animated = registry.TryGet<const AnimatedStatic>(thing))
	{
		return RowTexts(info.animatedStatic, info::Table::AnimatedStatic, animated->type).value_or(k_None);
	}
	if (const auto* site = registry.TryGet<const WorshipSite>(thing))
	{
		// A worship site is its tribe's
		const auto tribe = static_cast<size_t>(site->tribe);
		if (tribe < info.tribe.size())
		{
			return RowTexts(info.worshipSite, info.tribe.at(tribe).worshipSiteInfo).value_or(k_None);
		}
		return k_None;
	}
	if (const auto* totem = registry.TryGet<const VillageTotem>(thing))
	{
		// The totem stands in the town centre, of the centre's tribe
		if (const auto* centre = ecs::world_objects::AbodeInfoOf(totem->townCentre); centre != nullptr)
		{
			return RowTexts(info.totemStatue, centre->tribeType).value_or(k_None);
		}
		return k_None;
	}
	if (registry.AllOf<FishFarm>(thing))
	{
		return TextsOfRow(info.fishFarm);
	}
	if (registry.AllOf<Firefly>(thing))
	{
		return TextsOfRow(info.singleMapFixed.at(Firefly::k_InfoRow));
	}
	if (const auto* fireball = registry.TryGet<const MagicFireBall>(thing))
	{
		return RowTexts(info.magicFireBall, fireball->infoRow).value_or(k_None);
	}
	// A village centre's stone hand and a worship site's icon each have their row of the icons' table
	if (registry.AllOf<TownCentreIcon>(thing))
	{
		return RowTexts(info.spellIcon, SpellIconInfo::TownCentre).value_or(k_None);
	}
	if (registry.AllOf<WorshipIcon>(thing))
	{
		return RowTexts(info.spellIcon, SpellIconInfo::Basic).value_or(k_None);
	}
	return k_None;
}

/// A villager is dead with the death mark, in the states of a death, and when its state goes to the dying state
bool IsDead(entt::entity villager)
{
	const auto& registry = Locator::entitiesRegistry::value();
	script::dead_living::LivingFacts facts {
	    .kind = script::dead_living::LivingFacts::Kind::Villager,
	    .deathMark = registry.AllOf<VillagerDeath>(villager),
	};
	if (const auto* action = registry.TryGet<const LivingAction>(villager);
	    action != nullptr && Locator::livingActionSystem::has_value())
	{
		const auto& living = Locator::livingActionSystem::value();
		facts.topState = static_cast<uint8_t>(living.VillagerGetState(*action, LivingAction::Index::Top));
		facts.finalState = static_cast<uint8_t>(living.VillagerGetFinalState(*action));
	}
	return script::dead_living::IsDead(facts);
}

/// Belongs to no town: neither housed nor among its town's homeless
bool IsVagrant(entt::entity entity, const Villager& villager)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (villager.abode != entt::null && registry.Valid(villager.abode))
	{
		return false;
	}
	if (villager.town == entt::null || !registry.Valid(villager.town))
	{
		return true;
	}
	const auto* town = registry.TryGet<const Town>(villager.town);
	return town == nullptr || std::ranges::find(town->homelessVillagers, entity) == town->homelessVillagers.end();
}

/// The text of what a villager is doing, by the state it works towards
uint32_t ActivityText(entt::entity villager)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* action = registry.TryGet<const LivingAction>(villager);
	if (action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return 0;
	}
	const auto state = static_cast<size_t>(Locator::livingActionSystem::value().VillagerGetFinalState(*action));
	const auto& states = Locator::infoConstants::value().villagerStateTable;
	return state < states.size() ? states.at(state).queryText : 0;
}

/// Is a pile of food in a finished storage pit
bool InFinishedStore(entt::entity pile)
{
	const auto& registry = Locator::entitiesRegistry::value();
	bool found = false;
	registry.Each<const StoragePit>([&](entt::entity store, const StoragePit& pit) {
		if (pit.foodPile != pile)
		{
			return;
		}
		const auto* progress = registry.TryGet<const BuildProgress>(store);
		found = found || progress == nullptr || progress->built >= 1.0f;
	});
	return found;
}

} // namespace

Texts ecs::help_query_facts::TextsOf(entt::entity thing, const help_numbers::Numbers& numbers)
{
	if (!Locator::infoConstants::has_value())
	{
		return k_None;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& info = Locator::infoConstants::value();

	if (const auto* flag = registry.TryGet<const TownDesireFlag>(thing))
	{
		return RowTexts(info.townDesire, flag->desire).value_or(k_None);
	}
	if (registry.AllOf<Villager>(thing))
	{
		const auto* disciple = registry.TryGet<const Disciple>(thing);
		return help_query::VillagerTexts(
		    ActivityText(thing), disciple != nullptr ? std::optional(disciple->type) : std::nullopt, KindTexts(thing), numbers);
	}
	if (const auto* creature = registry.TryGet<const Creature>(thing))
	{
		// In Creature Isle, the tyke of the player's creature and a female creature have texts of their own
		const auto* link = registry.TryGet<const TykeMaster>(thing);
		const bool ownTyke =
		    link != nullptr && Locator::handSystem::has_value() && Locator::playerSystem::has_value() &&
		    Locator::playerSystem::value().GetPrimaryCreature(Locator::handSystem::value().GetOwnPlayer()) == link->master;
		if (const auto texts = help_query::OwnCreatureTexts(ownTyke, registry.AllOf<FemaleCreature>(thing)); texts.has_value())
		{
			return *texts;
		}
		const auto* species = LoadedCreatureRow(creature::InfoRow(creature->species));
		if (species == nullptr)
		{
			return k_None;
		}
		return help_query::CreatureTexts(TextsOfRow(*species), species->row, IsLocalPlayers(creature->owner), numbers);
	}
	if (const auto* pot = registry.TryGet<const Pot>(thing))
	{
		const auto row = static_cast<size_t>(pot->type);
		if (row < info.pot.size() && info.pot.at(row).potType == PotType::PileFood)
		{
			return help_query::FoodPileTexts(InFinishedStore(thing), KindTexts(thing), numbers);
		}
	}
	if (const auto* seed = registry.TryGet<const OneOffSpellSeed>(thing))
	{
		const auto miracle = RowTexts(info.spellSeed, info::Table::SpellSeed, seed->seedType).value_or(k_None);
		const auto object = RowTexts(info.mobileObject, MobileObjectInfo::OneOffSpellSeed).value_or(k_None);
		return help_query::SeedTexts(miracle, object);
	}
	if (const auto* spell = registry.TryGet<const Spell>(thing))
	{
		if (magic::HasMagicType(info, spell->magicType))
		{
			return TextsOfRow(magic::GetMagicEffectInfo(info, spell->magicType));
		}
		return k_None;
	}
	if (const auto* post = registry.TryGet<const LeashPost>(thing))
	{
		return help_query::LeashTexts(temple_leashes::ToolTipOf(post->type), numbers);
	}
	if (registry.AllOf<TempleEntrance>(thing))
	{
		return help_query::TempleEntranceTexts(numbers);
	}
	if (const auto* feature = registry.TryGet<const Feature>(thing))
	{
		const auto* progress = registry.TryGet<const BuildProgress>(thing);
		return help_query::FeatureTexts(feature->type, progress != nullptr ? progress->built : 1.0f, KindTexts(thing), numbers);
	}
	return KindTexts(thing);
}

help_query::Thing ecs::help_query_facts::ThingOf(entt::entity thing, const help_numbers::Numbers& numbers)
{
	const auto& registry = Locator::entitiesRegistry::value();
	help_query::Thing facts {.texts = TextsOf(thing, numbers)};

	if (const auto* villager = registry.TryGet<const Villager>(thing))
	{
		const auto* disciple = registry.TryGet<const Disciple>(thing);
		facts.person = help_query::Person {
		    .scriptControlled = registry.AllOf<ScriptControlled>(thing),
		    .workingDisciple = disciple != nullptr && disciple::KindOf(disciple->type).waitsWhenIdle,
		    .dead = IsDead(thing),
		    .child = villager->lifeStage == Villager::LifeStage::Child,
		    .vagrant = IsVagrant(thing, *villager),
		    .players = IsLocalPlayers(world_objects::PlayerOf(thing)),
		};
		return facts;
	}
	if (const auto* abode = world_objects::AbodeInfoOf(thing); abode != nullptr)
	{
		facts.othersWonder = abode->abodeType == AbodeType::Wonder && !IsLocalPlayers(world_objects::PlayerOf(thing));
		if (abode->abodeType == AbodeType::TownCentre)
		{
			facts.role = help_query::Role::Town;
		}
		return facts;
	}
	if (registry.AllOf<VillageTotem>(thing))
	{
		facts.role = help_query::Role::Town;
		return facts;
	}
	if (const auto* flag = registry.TryGet<const TownDesireFlag>(thing))
	{
		facts.role = help_query::Role::TownNeed;
		const auto& rows = Locator::infoConstants::value().townDesire;
		if (const auto row = static_cast<size_t>(flag->desire); row < rows.size())
		{
			facts.needText = static_cast<uint32_t>(rows.at(row).helpStatEnum);
		}
		if (flag->town != entt::null && registry.Valid(flag->town) && Locator::townDesireSystem::has_value())
		{
			facts.rawDesire = Locator::townDesireSystem::value().GetRawDesire(flag->town, flag->desire);
		}
	}
	return facts;
}

help_query::Ground ecs::help_query_facts::GroundAt(std::optional<glm::vec3> point)
{
	help_query::Ground ground;
	if (!point.has_value() || !Locator::terrainSystem::has_value())
	{
		return ground;
	}
	const auto& land = Locator::terrainSystem::value();
	const auto coords = map_coords::FromWorld(land, *point);
	// The game takes a point at the map's very corner, on the ground, for no point at all
	if (coords.x == 0 && coords.z == 0 && coords.altitude == 0.0f)
	{
		return ground;
	}
	ground.hasPoint = true;

	const auto world = map_coords::ToWorld(land, coords);
	ground.altitude = world.y;
	if (Locator::fishFarmSystem::has_value())
	{
		ground.fishFarm = Locator::fishFarmSystem::value().FarmWithFishAt({world.x, world.z}).has_value();
	}

	const auto cellX = map_coords::CellOf(coords.x);
	const auto cellZ = map_coords::CellOf(coords.z);
	const auto onMap = cellX < LandIslandInterface::k_MapCellsPerSide && cellZ < LandIslandInterface::k_MapCellsPerSide;
	const auto* cell = onMap ? land.FindCell({cellX, cellZ}) : nullptr;
	ground.onLand = cell != nullptr;

	// What the ground is made of: deep snow at the cell's middle is snow, else the second of the two materials the
	// cell's country blends at its altitude; nothing there is deep water
	std::optional<uint16_t> type;
	if (cell != nullptr)
	{
		const auto& countries = land.GetCountries();
		const auto types = land.GetMaterialTypes();
		if (cell->properties.country < countries.size())
		{
			const auto index = countries[cell->properties.country].materials.at(cell->altitude).indices[1];
			if (index < types.size())
			{
				type = types[index];
			}
		}
	}
	const auto middleX = (static_cast<float>(cellX) + 0.5f) * LandIslandInterface::k_CellSize;
	const auto middleZ = (static_cast<float>(cellZ) + 0.5f) * LandIslandInterface::k_CellSize;
	// The ground is snow by the lying snow in the weather of the cell, which is half of the snow depth
	const float snow = Locator::weatherSystem::has_value()
	                       ? static_cast<float>(Locator::weatherSystem::value().GetWeather({middleX, 0.0f, middleZ}).snowCover)
	                       : 0.0f;
	const auto material = creature_audio::TerrainMaterial(type, snow);
	if (Locator::infoConstants::has_value())
	{
		ground.material = RowTexts(Locator::infoConstants::value().terrainMaterial, material).value_or(k_None);
	}
	return ground;
}
