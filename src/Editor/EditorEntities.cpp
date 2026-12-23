/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "EditorEntities.h"

#include <cstring>

#include <algorithm>
#include <span>

#include <fmt/format.h>
#include <glm/gtx/euler_angles.hpp>

#include "3D/AllMeshes.h"
#include "3D/CreatureBody.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Animals/BirdRules.h"
#include "Creature/CreatureTurnPose.h"
#include "Creature/LeashRules.h"
#include "ECS/Archetypes/AbodeArchetype.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Archetypes/FeatureArchetype.h"
#include "ECS/Archetypes/FieldArchetype.h"
#include "ECS/Archetypes/MobileObjectArchetype.h"
#include "ECS/Archetypes/MobileStaticArchetype.h"
#include "ECS/Archetypes/ScriptMarkerArchetype.h"
#include "ECS/Archetypes/StreetLanternArchetype.h"
#include "ECS/Archetypes/TownArchetype.h"
#include "ECS/Archetypes/TreeArchetype.h"
#include "ECS/Archetypes/VillagerArchetype.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Fixed.h"
#include "ECS/Components/GroundPrint.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/ShownCreatureFace.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/StreetLantern.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/TurnAngles.h"
#include "ECS/Components/Villager.h"
#include "ECS/CreaturePlacement.h"
#include "ECS/Map.h"
#include "ECS/MobileObjectRecord.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/TempleDestructionSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/TownPlanning.h"
#include "ECS/WalkerPlacement.h"
#include "ECS/WorldObjects.h"
#include "EditorMath.h"
#include "EditorPlaceArchetype.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Magic/DispenserRules.h"
#include "Magic/MagicTables.h"
#include "Resources/ResourcesInterface.h"

namespace openblack::editor
{

using namespace ecs::components;
using ecs::archetypes::CreatureArchetype;

namespace
{
/// The readable names of rows, by their debug names. A row with no name takes its number.
template <typename Info>
std::vector<std::string> NamesOfRows(std::span<const Info* const> rows)
{
	std::vector<std::string_view> raw;
	raw.reserve(rows.size());
	for (const auto* info : rows)
	{
		raw.emplace_back(info->debugString.data(), strnlen(info->debugString.data(), info->debugString.size()));
	}
	auto names = ReadableNames(raw);
	for (size_t i = 0; i < names.size(); ++i)
	{
		if (names.at(i).empty())
		{
			names.at(i) = fmt::format("Type {}", i);
		}
	}
	return names;
}

template <typename Info, size_t N>
std::vector<std::string> NamesFrom(const std::array<Info, N>& table)
{
	std::vector<std::string_view> raw;
	raw.reserve(N);
	for (const auto& info : table)
	{
		raw.emplace_back(info.debugString.data(), strnlen(info.debugString.data(), info.debugString.size()));
	}
	auto names = ReadableNames(raw);
	for (size_t i = 0; i < names.size(); ++i)
	{
		if (names.at(i).empty())
		{
			names.at(i) = fmt::format("Type {}", i);
		}
	}
	return names;
}

/// The miracles' names by magic type, as the tables spell them made readable, for those a dispenser can give
std::vector<std::string> MiracleNames(const InfoConstants& info)
{
	const auto miracles = magic::DispensableMiracles();
	const auto last = std::ranges::max(miracles, {}, [](MagicType type) { return static_cast<uint32_t>(type); });
	std::vector<std::string> names(static_cast<size_t>(last) + 1);
	for (const auto type : miracles)
	{
		const auto& raw = magic::GetMagicEffectInfo(info, type).debugString;
		names.at(static_cast<size_t>(type)) = TitleCase(std::string_view(raw.data(), strnlen(raw.data(), raw.size())));
	}
	return names;
}

/// How high a bubble put down by the editor floats over the land
constexpr float k_BubbleHeight = 3.0f;

constexpr std::array<std::string_view, static_cast<size_t>(CreatureType::_COUNT)> k_SpeciesNames {
    "Unknown",    "Cow",   "Tiger", "Leopard", "Wolf",     "Lion",  "Horse",   "Tortoise",  "Zebra",   "Brown Bear",
    "Polar Bear", "Sheep", "Chimp", "Ogre",    "Mandrill", "Rhino", "Gorilla", "Giant Ape", "Chicken", "Crocodile",
};

std::optional<AbodeInfo> AbodeInfoOfMesh(entt::id_type meshId)
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& abodes = Locator::infoConstants::value().abode;
	for (size_t i = 0; i < abodes.size(); ++i)
	{
		if (resources::HashIdentifier(abodes.at(i).meshId) == meshId)
		{
			return static_cast<AbodeInfo>(i);
		}
	}
	return std::nullopt;
}

std::optional<VillagerInfo> VillagerInfoOf(const Villager& villager)
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	// The row that the villager keeps, so that a copy of a special villager is the same special villager
	const auto& villagers = Locator::infoConstants::value().villager;
	const auto row = RowOf(villager, [&villagers](Tribe tribe, VillagerNumber number) {
		return GVillagerInfo::FindIn(villagers, tribe, number).value_or(VillagerInfo::None);
	});
	return row != VillagerInfo::None ? std::optional(row) : std::nullopt;
}

/// The town a building goes to: the nearest, or a new one of its tribe where it stands
uint32_t TownFor(glm::vec3 position, AbodeInfo type)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (Locator::townSystem::has_value())
	{
		if (const auto town = Locator::townSystem::value().FindClosestTown(position); town != entt::null)
		{
			return registry.Get<Town>(town).id;
		}
	}
	uint32_t id = 0;
	for (const auto& [townId, entity] : registry.Context().towns)
	{
		id = std::max(id, townId + 1);
	}
	const auto tribe = Locator::infoConstants::value().abode.at(static_cast<size_t>(type)).tribeType;
	ecs::archetypes::TownArchetype::Create(static_cast<int>(id), position, PlayerNames::PLAYER_ONE,
	                                       tribe == Tribe::NONE ? Tribe::CELTIC : tribe);
	return id;
}
} // namespace

std::optional<NameTables> NameTables::Load()
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value();
	NameTables tables;
	// The info file of the game gives the number of species
	const auto species = std::min(k_SpeciesNames.size() - 1, CreatureSpeciesCount());
	for (size_t i = 1; i <= species; ++i)
	{
		tables.creatures.emplace_back(k_SpeciesNames.at(i));
	}
	tables.villagers = NamesFrom(info.villager);
	tables.buildings = NamesFrom(info.abode);
	tables.trees = NamesFrom(info.tree);
	tables.features = NamesFrom(info.feature);
	// The info file of Creature Isle has more loose objects after the rows of the info struct
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	std::vector<const GMobileObjectInfo*> mobileRows;
	const auto mobileCount = openblack::info::RowCountOf(info.mobileObject, extras, openblack::info::Table::MobileObject);
	for (size_t row = 0; row < mobileCount; ++row)
	{
		const auto* found = openblack::info::MobileObjectRowIn(info, extras, row);
		if (found == nullptr)
		{
			break;
		}
		mobileRows.push_back(found);
	}
	tables.mobileObjects = NamesOfRows<GMobileObjectInfo>(mobileRows);
	tables.footballRecord = TitleCase(
	    std::string_view(info.ball.debugString.data(), strnlen(info.ball.debugString.data(), info.ball.debugString.size())));
	tables.mobileStatics = NamesFrom(info.mobileStatic);
	tables.miracles = MiracleNames(info);
	tables.scriptMarkers = {"Script Marker"};
	// In the order of the highlights' info table
	tables.highlights = {"Scroll", "Did You Know Sign", "Silver Scroll", "Gold Scroll"};
	tables.animals = NamesFrom(info.animal);
	// The table names some rows "N/A", the leopard too. Such a row takes the name of the model of its kind.
	for (size_t row = 0; row < info.animal.size(); ++row)
	{
		const auto& raw = info.animal.at(row).debugString;
		const auto high = static_cast<size_t>(info.animal.at(row).high);
		if (std::string_view(raw.data(), strnlen(raw.data(), raw.size())) == "N/A" && high < k_MeshNames.size())
		{
			tables.animals.at(row) = NameOfModel(k_MeshNames.at(high));
		}
	}
	return tables;
}

const std::vector<std::string>& NameTables::Of(PlaceKind kind) const
{
	switch (kind)
	{
	case PlaceKind::Creature:
		return creatures;
	case PlaceKind::Villager:
		return villagers;
	case PlaceKind::Building:
		return buildings;
	case PlaceKind::Tree:
		return trees;
	case PlaceKind::Feature:
		return features;
	case PlaceKind::MobileObject:
		return mobileObjects;
	case PlaceKind::Dispenser:
	case PlaceKind::MiracleBubble:
		return miracles;
	case PlaceKind::ScriptMarker:
		return scriptMarkers;
	case PlaceKind::Highlight:
		return highlights;
	case PlaceKind::Animal:
		return animals;
	case PlaceKind::MobileStatic:
	default:
		return mobileStatics;
	}
}

std::string_view NameTables::NameOf(PlaceKind kind, int32_t type) const
{
	if (kind == PlaceKind::MobileObject && type == ecs::mobile_object_record::k_FootballRow)
	{
		return footballRecord;
	}
	// The creatures' list starts at the first species
	const auto index = kind == PlaceKind::Creature ? type - 1 : type;
	const auto& names = Of(kind);
	return index >= 0 && static_cast<size_t>(index) < names.size() ? std::string_view {names.at(static_cast<size_t>(index))}
	                                                               : std::string_view("Unknown");
}

std::string_view SpeciesName(CreatureType species)
{
	const auto index = static_cast<size_t>(species);
	return index < k_SpeciesNames.size() ? k_SpeciesNames.at(index) : "Unknown";
}

EntityKind KindOf(const ecs::Registry& registry, entt::entity entity)
{
	if (registry.AllOf<Creature>(entity))
	{
		return EntityKind::Creature;
	}
	if (registry.AllOf<Villager>(entity))
	{
		return EntityKind::Villager;
	}
	if (registry.AllOf<Town>(entity))
	{
		return EntityKind::Town;
	}
	if (registry.AnyOf<SpellDispenser, OneOffSpellSeed>(entity))
	{
		return EntityKind::Miracle;
	}
	if (registry.AllOf<Abode>(entity))
	{
		return EntityKind::Building;
	}
	if (registry.AllOf<Field>(entity))
	{
		return EntityKind::Field;
	}
	if (registry.AllOf<Tree>(entity))
	{
		return EntityKind::Tree;
	}
	if (registry.AllOf<MobileStatic>(entity))
	{
		return EntityKind::MobileStatic;
	}
	if (registry.AllOf<Feature>(entity))
	{
		return EntityKind::Feature;
	}
	if (registry.AllOf<MobileObject>(entity))
	{
		return EntityKind::MobileObject;
	}
	if (registry.AllOf<Pot>(entity))
	{
		return EntityKind::Store;
	}
	if (registry.AnyOf<Mobile, Animal>(entity))
	{
		return EntityKind::Animal;
	}
	return EntityKind::Other;
}

std::optional<PlaceItem> ItemOf(const ecs::Registry& registry, entt::entity entity)
{
	if (const auto* creature = registry.TryGet<Creature>(entity))
	{
		return PlaceItem {.kind = PlaceKind::Creature, .type = static_cast<int32_t>(creature->species)};
	}
	if (const auto* villager = registry.TryGet<Villager>(entity))
	{
		if (const auto type = VillagerInfoOf(*villager))
		{
			return PlaceItem {.kind = PlaceKind::Villager, .type = static_cast<int32_t>(*type)};
		}
		return std::nullopt;
	}
	if (const auto* animal = registry.TryGet<Animal>(entity))
	{
		// Only a kind that the palette lists can be copied
		if (!IsPlaceableAnimal(animal->type))
		{
			return std::nullopt;
		}
		return PlaceItem {.kind = PlaceKind::Animal, .type = static_cast<int32_t>(animal->type)};
	}
	if (const auto* dispenser = registry.TryGet<SpellDispenser>(entity))
	{
		return PlaceItem {.kind = PlaceKind::Dispenser, .type = static_cast<int32_t>(dispenser->magicType)};
	}
	if (const auto* orb = registry.TryGet<OneOffSpellSeed>(entity))
	{
		if (orb->magicType == MagicType::None)
		{
			return std::nullopt;
		}
		return PlaceItem {.kind = PlaceKind::MiracleBubble, .type = static_cast<int32_t>(orb->magicType)};
	}
	if (registry.AllOf<Abode>(entity))
	{
		if (const auto* mesh = registry.TryGet<Mesh>(entity))
		{
			if (const auto type = AbodeInfoOfMesh(mesh->id))
			{
				return PlaceItem {.kind = PlaceKind::Building, .type = static_cast<int32_t>(*type)};
			}
		}
		return std::nullopt;
	}
	if (const auto* tree = registry.TryGet<Tree>(entity))
	{
		return PlaceItem {.kind = PlaceKind::Tree, .type = static_cast<int32_t>(tree->type)};
	}
	if (const auto* mobileStatic = registry.TryGet<MobileStatic>(entity))
	{
		return PlaceItem {.kind = PlaceKind::MobileStatic, .type = static_cast<int32_t>(mobileStatic->type)};
	}
	if (const auto* lantern = registry.TryGet<StreetLantern>(entity))
	{
		return PlaceItem {.kind = PlaceKind::MobileStatic, .type = static_cast<int32_t>(lantern->info)};
	}
	if (const auto* feature = registry.TryGet<Feature>(entity))
	{
		return PlaceItem {.kind = PlaceKind::Feature, .type = static_cast<int32_t>(feature->type)};
	}
	if (const auto* object = registry.TryGet<MobileObject>(entity))
	{
		// A loose object is copied by its row, so that a copy of one with the football's record has that record too
		return PlaceItem {.kind = PlaceKind::MobileObject, .type = ecs::mobile_object_record::Row(*object)};
	}
	if (registry.AllOf<ScriptMarker>(entity))
	{
		return PlaceItem {.kind = PlaceKind::ScriptMarker, .type = 0};
	}
	if (const auto* highlight = registry.TryGet<ScriptHighlight>(entity))
	{
		return PlaceItem {
		    .kind = PlaceKind::Highlight, .type = static_cast<int32_t>(highlight->kind), .challenge = highlight->scriptId};
	}
	return std::nullopt;
}

std::string LabelOf(const ecs::Registry& registry, const NameTables& names, entt::entity entity)
{
	if (const auto* town = registry.TryGet<Town>(entity))
	{
		return fmt::format("Town {}", town->id);
	}
	if (const auto* villager = registry.TryGet<Villager>(entity))
	{
		const auto tribe = static_cast<size_t>(villager->tribe);
		const auto number = static_cast<size_t>(villager->number);
		return fmt::format("{} {}{}", tribe < k_TribeStrs.size() ? TitleCase(k_TribeStrs.at(tribe)) : "",
		                   number < k_VillagerNumberStrs.size() ? TitleCase(k_VillagerNumberStrs.at(number)) : "Villager",
		                   villager->lifeStage == Villager::LifeStage::Child ? " (child)" : "");
	}
	if (const auto* creature = registry.TryGet<Creature>(entity))
	{
		return fmt::format("{} of player {}", SpeciesName(creature->species), static_cast<int>(creature->owner) + 1);
	}
	if (const auto item = ItemOf(registry, entity))
	{
		return std::string(names.NameOf(item->kind, item->type));
	}
	if (registry.AllOf<Field>(entity))
	{
		return "Field";
	}
	if (const auto* pot = registry.TryGet<Pot>(entity))
	{
		return fmt::format("Store {}/{}", pot->amount, pot->maxAmount);
	}
	return "Entity";
}

std::optional<AxisAlignedBoundingBox> MeshBox(uint32_t meshId)
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId))
	{
		return std::nullopt;
	}
	const auto mesh = meshes.Handle(meshId);
	if (!mesh)
	{
		return std::nullopt;
	}
	return mesh->GetBoundingBox();
}

std::optional<uint32_t> MeshOf(const PlaceItem& item)
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value();
	const auto index = static_cast<size_t>(item.type);
	switch (item.kind)
	{
	case PlaceKind::Creature:
		return creature::GetIdFromType(static_cast<CreatureType>(item.type), creature::CreatureBody::Appearance::Base);
	case PlaceKind::Villager:
		return index < info.villager.size() ? std::optional(resources::HashIdentifier(info.villager.at(index).highDetail))
		                                    : std::nullopt;
	case PlaceKind::Building:
		return index < info.abode.size() ? std::optional(resources::HashIdentifier(info.abode.at(index).meshId)) : std::nullopt;
	case PlaceKind::Tree:
		return index < info.tree.size() ? std::optional(resources::HashIdentifier(info.tree.at(index).normal)) : std::nullopt;
	case PlaceKind::Feature:
		return index < info.feature.size() ? std::optional(resources::HashIdentifier(info.feature.at(index).meshId))
		                                   : std::nullopt;
	case PlaceKind::MobileObject:
	{
		const auto kind = ecs::mobile_object_record::FromRow(info, item.type);
		const auto* record = kind.has_value() ? ecs::mobile_object_record::Of(info, *kind) : nullptr;
		return record != nullptr ? std::optional(resources::HashIdentifier(record->meshId)) : std::nullopt;
	}
	case PlaceKind::MobileStatic:
		return index < info.mobileStatic.size() ? std::optional(resources::HashIdentifier(info.mobileStatic.at(index).meshId))
		                                        : std::nullopt;
	// NOLINTNEXTLINE(bugprone-branch-clone): the branches stay apart to show each case
	case PlaceKind::Dispenser:
	case PlaceKind::MiracleBubble:
		// Made by the magic system; no model to show while placing
		return std::nullopt;
	case PlaceKind::ScriptMarker:
	case PlaceKind::Highlight:
		// A marker has no model; a scroll's model comes from the highlights' system
		return std::nullopt;
	case PlaceKind::Animal:
	{
		if (index >= info.animal.size())
		{
			return std::nullopt;
		}
		// The game shows a bird by its middle model and another animal by its high model
		const auto& row = info.animal.at(index);
		return resources::HashIdentifier(animals::birds::IsBird(row.animalInfo) ? row.std : row.high);
	}
	}
	return std::nullopt;
}

std::optional<AxisAlignedBoundingBox> WorldBoundsOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto* transform = registry.TryGet<Transform>(entity);
	if (transform == nullptr)
	{
		return std::nullopt;
	}
	if (const auto* mesh = registry.TryGet<Mesh>(entity))
	{
		if (const auto box = MeshBox(mesh->id))
		{
			return WorldBox(*box, transform->position, transform->rotation, transform->scale);
		}
	}
	// Something with no mesh to measure is a small box where it stands
	constexpr float k_HalfSize = 1.0f;
	return AxisAlignedBoundingBox {
	    .minima = transform->position - glm::vec3(k_HalfSize, 0.0f, k_HalfSize),
	    .maxima = transform->position + glm::vec3(k_HalfSize, 2.0f * k_HalfSize, k_HalfSize),
	};
}

float HeightOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto bounds = WorldBoundsOf(registry, entity);
	return bounds.has_value() ? std::max(bounds->Size().y, 1.0f) : 2.0f;
}

entt::entity Place(const PlaceItem& item, glm::vec3 position, float yawRadians)
{
	using namespace ecs::archetypes;
	// As the game does, a building row of the field kind makes a field of the second row of the fields' table, and a
	// row of the dispenser kind makes a miracle dispenser with no miracle. A row of the citadel kind is a plain building.
	auto buildingType = AbodeType::General;
	if (item.kind == PlaceKind::Building)
	{
		const auto row = static_cast<size_t>(item.type);
		const auto& rows = Locator::infoConstants::value().abode;
		buildingType = row < rows.size() ? rows.at(row).abodeType : AbodeType::General;
	}
	switch (ArchetypeOf(item, buildingType))
	{
	case PlaceArchetype::Creature:
	{
		const auto species = static_cast<CreatureType>(item.type);
		const auto entity =
		    CreatureArchetype::Create(position, PlayerNames::PLAYER_ONE, species, 0, yawRadians,
		                              CreatureArchetype::StartScale(species), CreatureArchetype::StartBody(species));
		// Placed to try things out, it knows every leash, as creatures made by the original's debug tools do
		if (Locator::leashSystem::has_value())
		{
			for (const auto type : creature_leash::k_Types)
			{
				Locator::leashSystem::value().SetKnown(entity, type, true);
			}
		}
		return entity;
	}
	case PlaceArchetype::Villager:
	{
		constexpr uint32_t k_AdultAge = 30;
		const auto entity = VillagerArchetype::Create(position, position, static_cast<VillagerInfo>(item.type), k_AdultAge);
		Turn(entity, yawRadians);
		return entity;
	}
	case PlaceArchetype::Field:
	{
		const auto type = static_cast<AbodeInfo>(item.type);
		return FieldArchetype::Create(static_cast<int>(TownFor(position, type)), position, FieldTypeInfo::WheatWithFence,
		                              yawRadians);
	}
	case PlaceArchetype::BuildingDispenser:
	{
		const auto type = static_cast<AbodeInfo>(item.type);
		const auto& towns = Locator::entitiesRegistry::value().Context().towns;
		const auto town = towns.find(TownFor(position, type));
		return Locator::magicSystem::has_value()
		           ? Locator::magicSystem::value().CreateScriptDispenser(position, type, yawRadians, 1.0f,
		                                                                 town != towns.end() ? town->second : entt::null)
		           : entt::null;
	}
	case PlaceArchetype::Abode:
	{
		const auto type = static_cast<AbodeInfo>(item.type);
		constexpr uint32_t k_Store = 100;
		return AbodeArchetype::Create(TownFor(position, type), position, type, yawRadians, 1.0f, k_Store, k_Store);
	}
	case PlaceArchetype::Tree:
		return TreeArchetype::Create(0, position, static_cast<TreeInfo>(item.type), true, yawRadians, 1.0f, 1.0f);
	case PlaceArchetype::Feature:
		return FeatureArchetype::Create(position, static_cast<FeatureInfo>(item.type), yawRadians, 1.0f);
	case PlaceArchetype::MobileObject:
	{
		const auto kind = Locator::infoConstants::has_value()
		                      ? ecs::mobile_object_record::FromRow(Locator::infoConstants::value(), item.type)
		                      : std::nullopt;
		return kind.has_value() ? MobileObjectArchetype::Create(position, *kind, yawRadians, 1.0f) : entt::null;
	}
	case PlaceArchetype::MobileStatic:
		return MobileStaticArchetype::Create(position, static_cast<MobileStaticInfo>(item.type), 0.0f, 0.0f, yawRadians, 0.0f,
		                                     1.0f);
	case PlaceArchetype::StreetLantern:
		// The lantern stands unturned, with its light, and it goes into its map cell as a lantern does
		return StreetLanternArchetype::Create(position, static_cast<MobileStaticInfo>(item.type));
	case PlaceArchetype::GroundPrint:
	{
		// It shows only as a print of its model on the land, the newest of the prints
		const auto entity = MobileStaticArchetype::Create(position, static_cast<MobileStaticInfo>(item.type), 0.0f, 0.0f,
		                                                  yawRadians, 0.0f, 1.0f);
		auto& registry = Locator::entitiesRegistry::value();
		uint32_t prints = 0;
		registry.Each<const GroundPrint>([&prints](const GroundPrint& print) { prints = std::max(prints, print.made + 1); });
		registry.AssignOrReplace<GroundPrint>(entity, GroundPrint {.made = prints});
		return entity;
	}
	case PlaceArchetype::Dispenser:
		return Locator::magicSystem::has_value()
		           ? Locator::magicSystem::value().CreateDispenser(position, static_cast<MagicType>(item.type), yawRadians)
		           : entt::null;
	case PlaceArchetype::MiracleBubble:
		return Locator::magicSystem::has_value()
		           ? Locator::magicSystem::value().CreateOneOffSeedFor(position + glm::vec3(0.0f, k_BubbleHeight, 0.0f),
		                                                               static_cast<MagicType>(item.type))
		           : entt::null;
	case PlaceArchetype::ScriptMarker:
		return ScriptMarkerArchetype::Create(position);
	case PlaceArchetype::Highlight:
		return Locator::scriptHighlightSystem::has_value()
		           ? Locator::scriptHighlightSystem::value().Create(static_cast<uint32_t>(item.type), position, item.challenge)
		           : entt::null;
	case PlaceArchetype::Animal:
	{
		const auto& rows = Locator::infoConstants::value().animal;
		const auto row = static_cast<size_t>(item.type);
		if (row >= rows.size() || !IsPlaceableAnimal(rows.at(row).animalInfo) || !Locator::animalSystem::has_value())
		{
			return entt::null;
		}
		// The animal is made as a land's script makes one. Then it goes free as a script lets it go, and lives as the
		// land's animals do. It faces as the script makes it face, so the turn of the palette does not change it.
		auto& animals = Locator::animalSystem::value();
		const auto entity = animals.CreateScriptAnimal(rows.at(row).animalInfo, {position.x, position.z});
		if (entity != entt::null)
		{
			animals.ReleaseFromScript(entity);
		}
		return entity;
	}
	}
	return entt::null;
}

namespace
{
/// The placement of a creature's body in the world, when the creature has turn poses
std::optional<glm::mat4> PlacementOfPosed(const ecs::Registry& registry, entt::entity entity, const Transform& transform)
{
	if (!registry.AllOf<Creature, CreatureAnimation>(entity))
	{
		return std::nullopt;
	}
	return ecs::creature_placement::PlacementOf(registry, entity, transform);
}

/// The drawn body of a creature goes between the poses of its last two turns. When the editor turns or puts the body,
/// each pose goes with the body. If not, the drawn body is a blend of two headings and is too narrow until the next turn.
void KeepTurnPoses(ecs::Registry& registry, entt::entity entity, const std::optional<glm::mat4>& placedBefore)
{
	if (!placedBefore.has_value())
	{
		return;
	}
	const auto placedAfter = ecs::creature_placement::PlacementOf(registry, entity, registry.Get<Transform>(entity));
	auto& animation = registry.Get<CreatureAnimation>(entity);
	creature_turn_pose::FollowPlacement(animation.olderTurnPose, *placedBefore, placedAfter);
	creature_turn_pose::FollowPlacement(animation.newerTurnPose, *placedBefore, placedAfter);
	animation.lastTurnBones.resize(animation.newerTurnPose.size());
	std::ranges::transform(animation.newerTurnPose, animation.lastTurnBones.begin(),
	                       [](const glm::mat4& bone) { return glm::vec3(bone[3]); });
	if (auto* shown = registry.TryGet<ShownCreatureFace>(entity))
	{
		creature_turn_pose::FollowPlacement(shown->olderTurnPose, *placedBefore, placedAfter);
		creature_turn_pose::FollowPlacement(shown->newerTurnPose, *placedBefore, placedAfter);
	}
}
} // namespace

std::optional<Pose> PoseOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto* transform = registry.TryGet<const Transform>(entity);
	if (transform == nullptr)
	{
		return std::nullopt;
	}
	Pose pose {.position = transform->position, .rotation = transform->rotation, .scale = transform->scale};
	if (const auto* kept = registry.TryGet<const TurnAngles>(entity))
	{
		pose.keptAngles = kept->angles;
	}
	return pose;
}

void SetPose(entt::entity entity, const Pose& pose)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.AllOf<Transform>(entity))
	{
		return;
	}
	const auto placedBefore = PlacementOfPosed(registry, entity, registry.Get<Transform>(entity));
	MoveTo(entity, pose.position);
	auto& transform = registry.Get<Transform>(entity);
	transform.rotation = pose.rotation;
	transform.scale = pose.scale;
	// The thing keeps the angles that it kept with this turn, and no others
	if (pose.keptAngles.has_value())
	{
		registry.AssignOrReplace<TurnAngles>(entity, TurnAngles {.angles = *pose.keptAngles, .turn = pose.rotation});
	}
	else if (registry.AllOf<TurnAngles>(entity))
	{
		registry.Remove<TurnAngles>(entity);
	}
	if (auto* locomotion = registry.TryGet<CreatureLocomotion>(entity))
	{
		const auto heading = GameHeading::FromYaw(YawOf(pose.rotation));
		locomotion->heading = heading;
		locomotion->targetHeading = heading;
		locomotion->fromHeading = heading;
		locomotion->toHeading = heading;
	}
	KeepTurnPoses(registry, entity, placedBefore);
	registry.SetDirty();
}

std::optional<Recipe> RecipeOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto item = ItemOf(registry, entity);
	const auto pose = PoseOf(registry, entity);
	if (!item.has_value() || !pose.has_value())
	{
		return std::nullopt;
	}
	Recipe recipe {.item = *item, .pose = *pose};
	if (const auto* creature = registry.TryGet<const Creature>(entity))
	{
		recipe.creature = CreatureCopy {
		    .owner = creature->owner,
		    .mind = creature->mind,
		    .size = creature->size,
		    .alignment = creature->alignment,
		    .fatness = creature->fatness,
		    .strength = creature->strength,
		};
	}
	return recipe;
}

entt::entity Make(const Recipe& recipe)
{
	const auto& pose = recipe.pose;
	if (recipe.creature.has_value() && recipe.item.kind == PlaceKind::Creature)
	{
		// A creature's copy has its body as it was
		const auto& body = *recipe.creature;
		const auto entity = CreatureArchetype::Create(
		    pose.position, body.owner, static_cast<CreatureType>(recipe.item.type), body.mind, YawOf(pose.rotation), body.size,
		    {.alignment = body.alignment, .fatness = body.fatness, .strength = body.strength});
		return entity;
	}
	const auto entity = Place(recipe.item, pose.position, 0.0f);
	if (entity != entt::null)
	{
		SetPose(entity, pose);
		// A building of a town that comes back where it went takes the place of the plan that its town made then
		ecs::town_planning::TakeBackPlan(entity);
	}
	return entity;
}

std::optional<entt::entity> Duplicate(entt::entity entity, glm::vec2 offset)
{
	const auto& registry = Locator::entitiesRegistry::value();
	auto recipe = RecipeOf(registry, entity);
	if (!recipe.has_value())
	{
		return std::nullopt;
	}
	// The copy stands as high above the land as the original, such as a bubble that floats
	auto& position = recipe->pose.position;
	const auto aboveLand = position.y - LandHeight({position.x, position.z});
	const glm::vec2 point {position.x + offset.x, position.z + offset.y};
	position = {point.x, LandHeight(point) + aboveLand, point.y};
	const auto copy = Make(*recipe);
	return copy != entt::null ? std::optional(copy) : std::nullopt;
}

bool RegistryWorld::Exists(entt::entity entity) const
{
	return Locator::entitiesRegistry::has_value() && Locator::entitiesRegistry::value().Valid(entity);
}

void RegistryWorld::SetPose(entt::entity entity, const Pose& pose)
{
	editor::SetPose(entity, pose);
}

MakeResult RegistryWorld::Make(const Recipe& recipe)
{
	return {.entity = editor::Make(recipe)};
}

void RegistryWorld::Remove(entt::entity entity)
{
	editor::Remove(entity);
}

void Remove(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity))
	{
		return;
	}
	// A dispenser goes with its bubble and swirl, then as a building of its town: the town plans it again and the things
	// round it go
	if (registry.AllOf<SpellDispenser>(entity))
	{
		if (Locator::magicSystem::has_value())
		{
			Locator::magicSystem::value().ReleaseDispenser(entity);
		}
		ecs::world_objects::Remove(entity);
		return;
	}
	// A bubble goes with its seed
	if (Locator::magicSystem::has_value() && Locator::magicSystem::value().Remove(entity))
	{
		return;
	}
	// A temple goes with its entrance, its heart, its lanterns and its worship sites, as at the end of its destruction
	if (registry.AllOf<Temple>(entity) && Locator::templeDestructionSystem::has_value())
	{
		Locator::templeDestructionSystem::value().Remove(entity);
		return;
	}
	if (const auto* pit = registry.TryGet<StoragePit>(entity))
	{
		std::vector<entt::entity> piles(pit->woodPiles.begin(), pit->woodPiles.end());
		piles.push_back(pit->foodPile);
		for (const auto pile : piles)
		{
			if (pile != entt::null && registry.Valid(pile))
			{
				registry.Destroy(pile);
			}
		}
	}
	if (const auto* town = registry.TryGet<Town>(entity))
	{
		registry.Context().towns.erase(town->id);
	}
	// As the game takes things out: its fire, its home and its building's people go with it
	ecs::world_objects::Remove(entity);
}

void MoveTo(entt::entity entity, glm::vec3 position)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* transform = registry.TryGet<Transform>(entity);
	if (transform == nullptr)
	{
		return;
	}
	const auto delta = position - transform->position;
	// A walker's walk goes on from where it is put rather than from where it was
	ecs::walker_placement::Place(registry, entity, position);
	if (auto* fixed = registry.TryGet<Fixed>(entity))
	{
		fixed->boundingCenter += glm::vec2(delta.x, delta.z);
	}
	// A dispenser's bubble goes with it; a bubble floats where it is put, its seed with it
	if (auto* dispenser = registry.TryGet<SpellDispenser>(entity))
	{
		dispenser->orbPosition += delta;
		if (dispenser->orb != entt::null && registry.Valid(dispenser->orb))
		{
			MoveTo(dispenser->orb, registry.Get<Transform>(dispenser->orb).position + delta);
		}
	}
	if (auto* orb = registry.TryGet<OneOffSpellSeed>(entity))
	{
		orb->position += delta;
		orb->middle += delta;
	}
	if (auto* animal = registry.TryGet<Animal>(entity))
	{
		// An animal continues from the place where it is put, on the land, as an animal that comes down from the hand
		// does. Its turn and its drawn place start from this place, so the next turn does not put it back.
		animal->position = position;
		animal->previousPosition = position;
		animal->height = 0.0f;
		animal->move.position = {map_coords::ToFixed(position.x), map_coords::ToFixed(position.z)};
		animal->move.goal = animal->move.position;
	}
	if (auto* locomotion = registry.TryGet<CreatureLocomotion>(entity))
	{
		// A creature goes there at once without a walk, as the game moves one. Its route starts again at the new place,
		// its walk, turn, body action and head look stop, and its body is not blended from the old place.
		if (Locator::creatureLocomotionSystem::has_value())
		{
			Locator::creatureLocomotionSystem::value().PlaceWithoutWalking(entity, position);
		}
		else
		{
			// The creature is placed between where it was and is going each frame, so both are where it is put
			locomotion->fromPosition = position;
			locomotion->toPosition = position;
		}
	}
	// It goes into the map cells of the new place at once
	if (Locator::entitiesMap::has_value())
	{
		Locator::entitiesMap::value().Refile(entity);
	}
	registry.SetDirty();
}

void Turn(entt::entity entity, float radians)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* transform = registry.TryGet<Transform>(entity);
	if (transform == nullptr)
	{
		return;
	}
	const auto placedBefore = PlacementOfPosed(registry, entity, *transform);
	// A thing that can lean keeps its leans, and turns about the upright axis by the game's turn
	if (ecs::placed_turn::CanLean(registry, entity))
	{
		ecs::placed_turn::SetAngles(
		    registry, entity, ecs::placed_turn::TurnedAboutUpright(ecs::placed_turn::AnglesOf(registry, entity), radians));
	}
	else
	{
		transform->rotation = YawRotation(radians) * transform->rotation;
	}
	if (auto* locomotion = registry.TryGet<CreatureLocomotion>(entity))
	{
		const auto heading = GameHeading::FromYaw(YawOf(transform->rotation));
		locomotion->heading = heading;
		locomotion->targetHeading = heading;
		locomotion->fromHeading = heading;
		locomotion->toHeading = heading;
	}
	KeepTurnPoses(registry, entity, placedBefore);
	registry.SetDirty();
}

void ScaleTo(entt::entity entity, float firstAxis)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (auto* transform = registry.TryGet<Transform>(entity))
	{
		transform->scale = ScaledTo(transform->scale, firstAxis);
		registry.SetDirty();
	}
}

float LandHeight(glm::vec2 point)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
}

} // namespace openblack::editor
