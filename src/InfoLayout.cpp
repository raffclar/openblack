/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "InfoLayout.h"

#include <algorithm>
#include <initializer_list>
#include <numeric>
#include <span>
#include <utility>

#include "3D/PackNumbers.h"
#include "InfoConstants.h"
#include "InfoExtras.h"

// The list takes offsetof of the tables, which are not standard layout: compilers that warn of it allow it
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

namespace openblack::info
{
namespace
{

/// The row type and the row count of a member of the info struct. A member that is not an array is one row.
template <typename T>
struct RowsOf
{
	static constexpr uint32_t k_Size = sizeof(T);
	static constexpr uint16_t k_Count = 1;
};

template <typename T, size_t N>
struct RowsOf<std::array<T, N>>
{
	static constexpr uint32_t k_Size = sizeof(T);
	static constexpr uint16_t k_Count = static_cast<uint16_t>(N);
};

/// The facts of one table: its place in the base layout, and what the file of Creature Isle adds
struct TableFacts
{
	Table table;
	std::string_view name;
	uint32_t viewOffset;
	uint32_t rowSize;
	uint16_t baseRows;
	uint16_t isleRows;
	std::array<Column, k_MaxColumns> isleColumns;
	uint8_t isleColumnCount;
	std::array<NumberCell, k_MaxNumberCells> numberCells;
	uint8_t numberCellCount;
};

constexpr NumberCell Model(size_t at)
{
	return {.at = static_cast<uint16_t>(at), .kind = NumberKind::Model};
}

constexpr NumberCell Animation(size_t at)
{
	return {.at = static_cast<uint16_t>(at), .kind = NumberKind::Animation};
}

constexpr TableFacts Facts(Table table, std::string_view name, uint32_t viewOffset, uint32_t rowSize, uint16_t baseRows,
                           uint16_t isleRows, std::initializer_list<Column> isleColumns,
                           std::initializer_list<NumberCell> numberCells = {})
{
	TableFacts facts {.table = table,
	                  .name = name,
	                  .viewOffset = viewOffset,
	                  .rowSize = rowSize,
	                  .baseRows = baseRows,
	                  .isleRows = isleRows,
	                  .isleColumns = {},
	                  .isleColumnCount = static_cast<uint8_t>(isleColumns.size()),
	                  .numberCells = {},
	                  .numberCellCount = static_cast<uint8_t>(numberCells.size())};
	std::ranges::copy(isleColumns, facts.isleColumns.begin());
	std::ranges::copy(numberCells, facts.numberCells.begin());
	return facts;
}

// The place, the row size and the row count of a member of the info struct of the base game
#define OB_BASE_TABLE(member)                                                                                            \
	static_cast<uint32_t>(offsetof(v120::InfoConstants, member)), RowsOf<decltype(v120::InfoConstants::member)>::k_Size, \
	    RowsOf<decltype(v120::InfoConstants::member)>::k_Count

/// The cells of a villager row that name its models and the animations that call people to it
constexpr std::initializer_list<NumberCell> k_VillagerNumbers = {
    Model(offsetof(GVillagerInfo, superMesh)),
    Model(offsetof(GVillagerInfo, childMeshHigh)),
    Model(offsetof(GVillagerInfo, childMeshMedium)),
    Model(offsetof(GVillagerInfo, childMeshLow)),
    Model(offsetof(GVillagerInfo, highDetail)),
    Model(offsetof(GVillagerInfo, stdDetail)),
    Model(offsetof(GVillagerInfo, lowDetail)),
    Animation(offsetof(GVillagerInfo, lAttractAnim)),
    Animation(offsetof(GVillagerInfo, lAttractAnim) + sizeof(AnimId)),
    Animation(offsetof(GVillagerInfo, lAttractAnim) + 2 * sizeof(AnimId)),
    Animation(offsetof(GVillagerInfo, lNeedAnim)),
    Animation(offsetof(GVillagerInfo, lNeedAnim) + sizeof(AnimId)),
    Animation(offsetof(GVillagerInfo, lNeedAnim) + 2 * sizeof(AnimId)),
};

/// The first value of an animal state row is the animation of the state. The game does not read it.
constexpr size_t k_AnimalStateAnimation = offsetof(GAnimalStateTableInfo, neverRead0x0);

/// Every table of the info file. Evidence of the Creature Isle columns and rows: a diff of the two info files, field by
/// field. The base rows of each table come first in the file of Creature Isle, and the new rows follow them.
constexpr std::array k_Facts = {
    Facts(Table::MagicGeneral, "magicGeneral", OB_BASE_TABLE(magicGeneral), 10, {}),
    Facts(Table::MagicHeal, "magicHeal", OB_BASE_TABLE(magicHeal), 2, {}),
    Facts(Table::MagicTeleport, "magicTeleport", OB_BASE_TABLE(magicTeleport), 1, {}),
    Facts(Table::MagicForest, "magicForest", OB_BASE_TABLE(magicForest), 1, {}),
    Facts(Table::MagicFood, "magicFood", OB_BASE_TABLE(magicFood), 2, {}),
    Facts(Table::MagicStormAndTornado, "magicStormAndTornado", OB_BASE_TABLE(magicStormAndTornado), 3, {}),
    Facts(Table::MagicShield, "magicShield", OB_BASE_TABLE(magicShield), 2, {}),
    Facts(Table::MagicWood, "magicWood", OB_BASE_TABLE(magicWood), 1, {}),
    Facts(Table::MagicWater, "magicWater", OB_BASE_TABLE(magicWater), 2, {}),
    Facts(Table::MagicFlockFlying, "magicFlockFlying", OB_BASE_TABLE(magicFlockFlying), 1, {}),
    Facts(Table::MagicFlockGround, "magicFlockGround", OB_BASE_TABLE(magicFlockGround), 1, {}),
    Facts(Table::MagicCreatureSpell, "magicCreatureSpell", OB_BASE_TABLE(magicCreatureSpell), 18, {}),
    Facts(Table::MagicEffect, "magicEffect", OB_BASE_TABLE(magicEffect), 44,
          {{.at = 248, .size = 4, .kind = ColumnKind::TykeLearntText}}, {Model(offsetof(GEffectInfo, testMesh))}),
    Facts(Table::SpellSeed, "spellSeed", OB_BASE_TABLE(spellSeed), 32,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GSpellSeedInfo, mesh))}),
    Facts(Table::Animal, "animal", OB_BASE_TABLE(animal), 31, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GAnimalInfo, high)), Model(offsetof(GAnimalInfo, std)), Model(offsetof(GAnimalInfo, low)),
           Animation(offsetof(GAnimalInfo, defaultAnim))}),
    Facts(Table::Creature, "creature", OB_BASE_TABLE(creature), 19,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GCreatureInfo, totemIcon))}),
    Facts(Table::DifferentCreature, "differentCreature", OB_BASE_TABLE(differentCreature), 19, {}),
    Facts(Table::CreatureDesireForType, "creatureDesireForType", OB_BASE_TABLE(creatureDesireForType), 40,
          {{.at = 68, .size = 8, .kind = ColumnKind::NewSpecies}}),
    Facts(Table::CreatureDevelopmentPhaseEntry, "creatureDevelopmentPhaseEntry", OB_BASE_TABLE(creatureDevelopmentPhaseEntry),
          14, {}),
    Facts(Table::CreatureDevelopmentDurationEntry, "creatureDevelopmentDurationEntry",
          OB_BASE_TABLE(creatureDevelopmentDurationEntry), 19, {}),
    Facts(Table::Citadel, "citadel", OB_BASE_TABLE(citadel), 1, {}),
    Facts(Table::CitadelHeart, "citadelHeart", OB_BASE_TABLE(citadelHeart), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GCitadelPartInfo, meshType))}),
    Facts(Table::CreaturePen, "creaturePen", OB_BASE_TABLE(creaturePen), 5,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GCitadelPartInfo, meshType))}),
    Facts(Table::WorshipSite, "worshipSite", OB_BASE_TABLE(worshipSite), 9,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GWorshipSiteInfo, meshType)), Model(offsetof(GWorshipSiteInfo, baseMesh))}),
    Facts(Table::SpellIcon, "spellIcon", OB_BASE_TABLE(spellIcon), 2,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GSpellIconInfo, meshId))}),
    Facts(Table::Abode, "abode", OB_BASE_TABLE(abode), 147, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GAbodeInfo, meshId))}),
    Facts(Table::Villager, "villager", OB_BASE_TABLE(villager), 87,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, k_VillagerNumbers),
    Facts(Table::SpecialVillager, "specialVillager", OB_BASE_TABLE(specialVillager), 68, {}),
    Facts(Table::Tree, "tree", OB_BASE_TABLE(tree), 23, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GTreeInfo, normal)), Model(offsetof(GTreeInfo, growing)), Model(offsetof(GTreeInfo, burning))}),
    Facts(Table::SingleMapFixed, "singleMapFixed", OB_BASE_TABLE(singleMapFixed), 4,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GSingleMapFixedInfo, normal))}),
    Facts(Table::ScriptHighlight, "scriptHighlight", OB_BASE_TABLE(scriptHighlight), 10,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier},
           {.at = 256, .size = 4, .kind = ColumnKind::ScrollToolTip}},
          {Model(offsetof(GScriptHighlightInfo, normal)), Model(offsetof(GScriptHighlightInfo, active))}),
    Facts(Table::MapShield, "mapShield", OB_BASE_TABLE(mapShield), 2,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GMapShieldInfo, normal))}),
    Facts(Table::Ball, "ball", OB_BASE_TABLE(ball), 1, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GBallInfo, meshId))}),
    Facts(Table::Town, "town", OB_BASE_TABLE(town), 1, {}),
    Facts(Table::Job, "job", OB_BASE_TABLE(job), 16, {}),
    Facts(Table::Feature, "feature", OB_BASE_TABLE(feature), 96, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GFeatureInfo, meshId))}),
    Facts(Table::Flowers, "flowers", OB_BASE_TABLE(flowers), 3, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GFlowersInfo, meshId))}),
    Facts(Table::AnimatedStatic, "animatedStatic", OB_BASE_TABLE(animatedStatic), 17,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GAnimatedStaticInfo, meshId)), Animation(offsetof(GAnimatedStaticInfo, defaultAnim))}),
    Facts(Table::MobileObject, "mobileObject", OB_BASE_TABLE(mobileObject), 41,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GMobileObjectInfo, meshId))}),
    Facts(Table::Scaffold, "scaffold", OB_BASE_TABLE(scaffold), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GScaffoldInfo, meshId))}),
    Facts(Table::MobileStatic, "mobileStatic", OB_BASE_TABLE(mobileStatic), 89,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GMobileStaticInfo, meshId))}),
    Facts(Table::Pot, "pot", OB_BASE_TABLE(pot), 19, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GPotInfo, meshId))}),
    Facts(Table::PrayerIcon, "prayerIcon", OB_BASE_TABLE(prayerIcon), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GPrayerIconInfo, normal))}),
    Facts(Table::PrayerSite, "prayerSite", OB_BASE_TABLE(prayerSite), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GPrayerSiteInfo, meshId))}),
    Facts(Table::ShowNeeds, "showNeeds", OB_BASE_TABLE(showNeeds), 4,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GShowNeedsInfo, mesh)), Animation(offsetof(GShowNeedsInfo, animId))}),
    Facts(Table::TownDesire, "townDesire", OB_BASE_TABLE(townDesire), 17, {},
          {Model(offsetof(GTownDesireInfo, worshipSiteMesh))}),
    Facts(Table::WorshipSiteUpgrade, "worshipSiteUpgrade", OB_BASE_TABLE(worshipSiteUpgrade), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GWorshipSiteUpgradeInfo, meshId))}),
    Facts(Table::HelpSpirit, "helpSpirit", OB_BASE_TABLE(helpSpirit), 3,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}),
    Facts(Table::Arrow, "arrow", OB_BASE_TABLE(arrow), 1, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GArrowInfo, meshId))}),
    Facts(Table::SpotVisual, "spotVisual", OB_BASE_TABLE(spotVisual), 50, {}),
    Facts(Table::Effect, "effect", OB_BASE_TABLE(effect), 12, {}, {Model(offsetof(GEffectInfo, testMesh))}),
    Facts(Table::Field, "field", OB_BASE_TABLE(field), 2, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}),
    Facts(
        Table::FieldType, "fieldType", OB_BASE_TABLE(fieldType), 7,
        {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}, {.at = 324, .size = 4, .kind = ColumnKind::CropModel}}),
    Facts(Table::FishFarm, "fishFarm", OB_BASE_TABLE(fishFarm), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}),
    Facts(Table::FootballPosition, "footballPosition", OB_BASE_TABLE(footballPosition), 10, {}),
    Facts(Table::Playtime, "playtime", OB_BASE_TABLE(playtime), 5, {}),
    Facts(Table::Player, "player", OB_BASE_TABLE(player), 1, {}),
    Facts(Table::Sound, "sound", OB_BASE_TABLE(sound), 1, {}),
    Facts(Table::Belief, "belief", OB_BASE_TABLE(belief), 1, {}),
    Facts(Table::HelpSpritesGuidance, "helpSpritesGuidance", OB_BASE_TABLE(helpSpritesGuidance), 22, {}),
    Facts(Table::Influence, "influence", OB_BASE_TABLE(influence), 1, {}),
    Facts(Table::HelpSystem, "helpSystem", OB_BASE_TABLE(helpSystem), 1, {}),
    Facts(Table::Alignment, "alignment", OB_BASE_TABLE(alignment), 7, {}),
    Facts(Table::Reaction, "reaction", OB_BASE_TABLE(reaction), 41, {}),
    Facts(Table::CreatureAction, "creatureAction", OB_BASE_TABLE(creatureAction), 337, {}),
    Facts(Table::CreatureDesireAction1, "creatureDesireAction1", OB_BASE_TABLE(creatureDesireAction1), 40, {}),
    Facts(Table::CreatureDesireAction2, "creatureDesireAction2", OB_BASE_TABLE(creatureDesireAction2), 17, {}),
    Facts(Table::CreatureDesireAction3, "creatureDesireAction3", OB_BASE_TABLE(creatureDesireAction3), 40, {}),
    Facts(Table::CreatureDesireDependency, "creatureDesireDependency", OB_BASE_TABLE(creatureDesireDependency), 40, {}),
    Facts(Table::CreatureInitialDesire, "creatureInitialDesire", OB_BASE_TABLE(creatureInitialDesire), 40, {}),
    Facts(Table::DesireSourceTable, "desireSourceTable", OB_BASE_TABLE(desireSourceTable), 61, {}),
    Facts(Table::CreatureInitialSource1, "creatureInitialSource1", OB_BASE_TABLE(creatureInitialSource1), 61,
          {{.at = 68, .size = 8, .kind = ColumnKind::NewSpecies}}),
    Facts(Table::CreatureInitialSource2, "creatureInitialSource2", OB_BASE_TABLE(creatureInitialSource2), 61,
          {{.at = 68, .size = 8, .kind = ColumnKind::NewSpecies}}),
    Facts(Table::CreatureSourceBounds, "creatureSourceBounds", OB_BASE_TABLE(creatureSourceBounds), 61, {}),
    Facts(Table::CreatureDesireAttributeEntry, "creatureDesireAttributeEntry", OB_BASE_TABLE(creatureDesireAttributeEntry), 40,
          {}),
    Facts(Table::CreatureActionKnownAboutEntry, "creatireActionKnownAboutEntry", OB_BASE_TABLE(creatireActionKnownAboutEntry),
          6, {}),
    Facts(Table::CreatureMagicActionKnownAboutEntry, "creatureMagicActionKnownAboutEntry",
          OB_BASE_TABLE(creatureMagicActionKnownAboutEntry), 44, {}),
    Facts(Table::CreatureMimic, "creatureMimic", OB_BASE_TABLE(creatureMimic), 46, {}),
    Facts(Table::TerrainMaterial, "terrainMaterial", OB_BASE_TABLE(terrainMaterial), 43, {}),
    Facts(Table::Tribe, "tribe", OB_BASE_TABLE(tribe), 9, {}),
    Facts(Table::SpeedThreshold, "speedThreshold", OB_BASE_TABLE(speedThreshold), 10, {}),
    Facts(Table::PBall, "pBall", OB_BASE_TABLE(pBall), 1, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GPBallInfo, meshId))}),
    Facts(Table::PFootball, "pFootball", OB_BASE_TABLE(pFootball), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GPFootballInfo, meshId))}),
    Facts(Table::PFootballPosition, "pFootballPosition", OB_BASE_TABLE(pFootballPosition), 10, {}),
    Facts(Table::Dance, "dance", OB_BASE_TABLE(dance), 25, {}),
    Facts(Table::VillagerStateTable, "villagerStateTable", OB_BASE_TABLE(villagerStateTable), 255, {},
          {Animation(offsetof(GVillagerStateTableInfo, animation))}),
    Facts(Table::AnimalStateTable, "animalStateTable", OB_BASE_TABLE(animalStateTable), 54, {},
          {Animation(k_AnimalStateAnimation)}),
    Facts(Table::TotemStatue, "totemStatue", OB_BASE_TABLE(totemStatue), 9,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GTotemStatueInfo, plinth))}),
    Facts(Table::BigForest, "bigForest", OB_BASE_TABLE(bigForest), 4,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GBigForestInfo, meshId))}),
    Facts(Table::Furniture, "furniture", OB_BASE_TABLE(furniture), 31,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}, {Model(offsetof(GFurnitureInfo, mesh))}),
    Facts(Table::Weather, "weather", OB_BASE_TABLE(weather), 7, {}),
    Facts(Table::Climate, "climate", OB_BASE_TABLE(climate), 7, {}),
    Facts(Table::SpellSystem, "spellSystem", OB_BASE_TABLE(spellSystem), 1, {}),
    Facts(Table::Vortex, "vortex", OB_BASE_TABLE(vortex), 3, {}),
    Facts(Table::MagicFireBall, "magicFireBall", OB_BASE_TABLE(magicFireBall), 3,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}),
    Facts(Table::Reward, "reward", OB_BASE_TABLE(reward), 61, {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GRewardInfo, meshId))}),
    Facts(Table::LeashSelector, "leashSelector", OB_BASE_TABLE(leashSelector), 1,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}}),
    Facts(Table::RewardProgressGood, "rewardProgressGood", OB_BASE_TABLE(rewardProgressGood), 30, {}),
    Facts(Table::RewardProgressEvil, "rewardProgressEvil", OB_BASE_TABLE(rewardProgressEvil), 30, {}),
    Facts(Table::SpookyVoice, "spookyVoice", OB_BASE_TABLE(spookyVoice), 5, {}),
    Facts(Table::ScriptOpposingCreature, "scriptOpposingCreature", OB_BASE_TABLE(scriptOpposingCreature), 19, {}),
    Facts(Table::ToolTips, "toolTips", OB_BASE_TABLE(toolTips), 170, {}),
    Facts(Table::CreatureIslesBuildings, "creatureIslesBuildings", k_NotInView, sizeof(GCreatureIslesBuildingInfo), 0, 2,
          {{.at = 240, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
          {Model(offsetof(GCreatureIslesBuildingInfo, meshId))}),
};

#undef OB_BASE_TABLE

static_assert(k_Facts.size() == k_TableCount);

template <bool k_Isle>
constexpr std::array<TableLayout, k_TableCount> LayoutFromFacts()
{
	std::array<TableLayout, k_TableCount> tables {};
	size_t count = 0;
	for (const auto& facts : k_Facts)
	{
		if (!k_Isle && facts.baseRows == 0)
		{
			continue;
		}
		tables.at(count++) = TableLayout {.table = facts.table,
		                                  .name = facts.name,
		                                  .viewOffset = facts.viewOffset,
		                                  .rowSize = facts.rowSize,
		                                  .viewRows = facts.baseRows,
		                                  .rows = k_Isle ? facts.isleRows : facts.baseRows,
		                                  .columns = k_Isle ? facts.isleColumns : std::array<Column, k_MaxColumns> {},
		                                  .columnCount = k_Isle ? facts.isleColumnCount : uint8_t {0},
		                                  .numberCells = facts.numberCells,
		                                  .numberCellCount = facts.numberCellCount};
	}
	return tables;
}

constexpr auto k_BaseTables = LayoutFromFacts<false>();
constexpr auto k_IsleTables = LayoutFromFacts<true>();
constexpr size_t k_BaseTableCount = k_TableCount - 1;

/// The rules that every layout obeys
constexpr bool IsValid(std::span<const TableLayout> tables, size_t viewSize)
{
	size_t viewEnd = 0;
	for (size_t i = 0; i < tables.size(); ++i)
	{
		const auto& table = tables[i];
		// The tables come in the order of the list of tables
		if (static_cast<size_t>(table.table) != i || table.rows < table.viewRows || table.rowSize == 0)
		{
			return false;
		}
		// The base tables fill the info struct one after the other, with no gap
		if (table.viewOffset != k_NotInView)
		{
			if (table.viewOffset != viewEnd || table.viewRows == 0)
			{
				return false;
			}
			viewEnd += static_cast<size_t>(table.rowSize) * table.viewRows;
		}
		else if (table.viewRows != 0)
		{
			return false;
		}
		// The columns go in order, in the row, and in whole cells
		uint32_t previous = 0;
		for (const auto& column : table.Columns())
		{
			if (column.at < previous || column.at > table.rowSize || column.size == 0 || column.size % k_CellSize != 0)
			{
				return false;
			}
			previous = column.at;
		}
		// Each number cell is a whole cell in the row
		for (const auto& cell : table.NumberCells())
		{
			if (cell.at % k_CellSize != 0 || cell.at + k_CellSize > table.rowSize)
			{
				return false;
			}
		}
	}
	return viewEnd == viewSize;
}

constexpr size_t SizeOf(std::span<const TableLayout> tables)
{
	return std::accumulate(tables.begin(), tables.end(), size_t {0},
	                       [](size_t sum, const TableLayout& table) { return sum + table.FileSize(); });
}

constexpr size_t RowsOfAll(std::span<const TableLayout> tables)
{
	return std::accumulate(tables.begin(), tables.end(), size_t {0},
	                       [](size_t sum, const TableLayout& table) { return sum + table.rows; });
}

constexpr std::span<const TableLayout> k_BaseSpan {k_BaseTables.data(), k_BaseTableCount};
constexpr std::span<const TableLayout> k_IsleSpan {k_IsleTables};

static_assert(IsValid(k_BaseSpan, sizeof(v120::InfoConstants)));
static_assert(IsValid(k_IsleSpan, sizeof(v120::InfoConstants)));
// The base game: 102 tables of 582022 bytes, the info struct of version 1.20
static_assert(SizeOf(k_BaseSpan) == sizeof(v120::InfoConstants));
static_assert(SizeOf(k_BaseSpan) == 582022);
// Creature Isle: 102 tables of 615518 bytes, the buildings table of 568 bytes, then one info ID for each of the 2780
// rows: 627206 bytes
static_assert(SizeOf(k_IsleSpan.first(k_BaseTableCount)) == 615518);
static_assert(SizeOf(k_IsleSpan) == 615518 + 568);
static_assert(RowsOfAll(k_IsleSpan) == 2780);
static_assert(SizeOf(k_IsleSpan) + RowsOfAll(k_IsleSpan) * sizeof(uint32_t) == 627206);
// The object part of a row is 240 bytes in the base game. Creature Isle puts its new float after it.
static_assert(sizeof(GObjectInfo) == 240);
static_assert(k_IsleTables[static_cast<size_t>(Table::CreatureIslesBuildings)].FileRowSize() == 284);

/// The cells that hold another number in each file. A diff of the two info files found them: in each cell, the number
/// of the Creature Isle pack names the model or the animation that the base file names at the same place.
constexpr std::array<std::pair<Table, uint16_t>, 47> k_CellsThatMove = {{
    {Table::MagicEffect, 32},
    {Table::SpellSeed, 304},
    {Table::Animal, 492},
    {Table::Animal, 496},
    {Table::Animal, 500},
    {Table::Animal, 504},
    {Table::Creature, 820},
    {Table::CitadelHeart, 276},
    {Table::WorshipSite, 276},
    {Table::SpellIcon, 272},
    {Table::Abode, 332},
    {Table::Villager, 496},
    {Table::Villager, 500},
    {Table::Villager, 504},
    {Table::Villager, 508},
    {Table::Villager, 512},
    {Table::Villager, 516},
    {Table::Villager, 520},
    {Table::Villager, 808},
    {Table::Villager, 812},
    {Table::Villager, 816},
    {Table::Villager, 820},
    {Table::Villager, 824},
    {Table::Villager, 828},
    {Table::Tree, 240},
    {Table::Tree, 244},
    {Table::Tree, 248},
    {Table::SingleMapFixed, 240},
    {Table::ScriptHighlight, 240},
    {Table::ScriptHighlight, 244},
    {Table::MapShield, 240},
    {Table::Ball, 248},
    {Table::Feature, 272},
    {Table::Flowers, 272},
    {Table::AnimatedStatic, 272},
    {Table::AnimatedStatic, 280},
    {Table::MobileObject, 248},
    {Table::Scaffold, 248},
    {Table::MobileStatic, 272},
    {Table::Pot, 248},
    {Table::ShowNeeds, 240},
    {Table::TownDesire, 28},
    {Table::Arrow, 248},
    {Table::Effect, 32},
    {Table::PBall, 248},
    {Table::PFootball, 272},
    {Table::VillagerStateTable, 0},
}};

constexpr bool HasNumberCell(Table table, uint16_t at)
{
	const auto& facts = k_Facts.at(static_cast<size_t>(table));
	return std::ranges::any_of(std::span(facts.numberCells).first(facts.numberCellCount),
	                           [at](const NumberCell& cell) { return cell.at == at; });
}

static_assert(std::ranges::all_of(k_CellsThatMove, [](const auto& cell) { return HasNumberCell(cell.first, cell.second); }));
static_assert(HasNumberCell(Table::AnimalStateTable, 0) && HasNumberCell(Table::TotemStatue, 272) &&
              HasNumberCell(Table::Furniture, 240));

/// The program of Creature Isle has no plain scroll row. Its first three rows are the sign, the silver scroll and the gold
/// scroll. Then come two score boards, two cancel scrolls, the scrolls of the swap and the fight of the creatures, and
/// the scroll of the Brotherhood.
constexpr std::array k_IsleHighlightKinds {
    HighlightInfo::DidYouKnowSign, HighlightInfo::Silver,      HighlightInfo::Gold,   HighlightInfo::Scoreboard,
    HighlightInfo::Scoreboard,     HighlightInfo::Scroll,      HighlightInfo::Scroll, HighlightInfo::ShownScroll,
    HighlightInfo::ShownScroll,    HighlightInfo::Brotherhood,
};

/// In Creature Isle, the toys are the five toys of the base game and the soft ball
constexpr std::array k_IsleToyMobileStatics {
    RowRun {.first = 53, .last = 57},
    RowRun {.first = 74, .last = 74},
};

/// In Creature Isle, a creature may pick up these statics: the five toys, the twelve marbles, the egg and the soft ball
constexpr std::array k_IsleCreaturePickUpMobileStatics {
    RowRun {.first = 53, .last = 57},
    RowRun {.first = 61, .last = 74},
};

constexpr FileLayout k_BaseLayout {.name = "GInfo of version 1.0 or 1.2",
                                   .tables = k_BaseSpan,
                                   .hasInfoIds = false,
                                   .takesVersion100 = true,
                                   .numbers = nullptr,
                                   .environmentMappedMobileStatics = std::nullopt,
                                   .marbleMobileStatics = std::nullopt,
                                   .footballMobileStatics = std::nullopt,
                                   .toyMobileStatics = {},
                                   .creaturePickUpMobileStatics = {},
                                   .scriptedCreatureTakesLockedLiving = false,
                                   .creatureAlwaysPicksUpMobileObjects = std::nullopt,
                                   .highlightKinds = {},
                                   .signsAndScoreboardsMadeOnLand = false};

} // namespace

size_t FileLayout::TablesSize() const noexcept
{
	return SizeOf(tables);
}

size_t FileLayout::RowCount() const noexcept
{
	return RowsOfAll(tables);
}

size_t FileLayout::BlockSize() const noexcept
{
	return TablesSize() + (hasInfoIds ? RowCount() * sizeof(uint32_t) : 0);
}

const FileLayout& LayoutOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseLayout;
	case edition::Edition::CreatureIsle:
	{
		// The file of Creature Isle holds the numbers of its own packs
		static const FileLayout k_IsleLayout {.name = "the info file of Creature Isle",
		                                      .tables = k_IsleSpan,
		                                      .hasInfoIds = true,
		                                      .takesVersion100 = false,
		                                      .numbers = &pack_numbers::PackNumbersOf(edition),
		                                      // The twelve marbles of the marbles trial shine with the environment map
		                                      .environmentMappedMobileStatics = RowRun {.first = 61, .last = 72},
		                                      // The same twelve marbles roll, bounce and slide as glass marbles
		                                      .marbleMobileStatics = RowRun {.first = 61, .last = 72},
		                                      // The soft ball bounces and rolls as the football of the file of Creature Isle
		                                      .footballMobileStatics = RowRun {.first = 74, .last = 74},
		                                      .toyMobileStatics = k_IsleToyMobileStatics,
		                                      .creaturePickUpMobileStatics = k_IsleCreaturePickUpMobileStatics,
		                                      .scriptedCreatureTakesLockedLiving = true,
		                                      // The three rings of the Brotherhood
		                                      .creatureAlwaysPicksUpMobileObjects = RowRun {.first = 36, .last = 38},
		                                      .highlightKinds = k_IsleHighlightKinds,
		                                      .signsAndScoreboardsMadeOnLand = true};
		return k_IsleLayout;
	}
	}
	return k_BaseLayout;
}

} // namespace openblack::info

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
