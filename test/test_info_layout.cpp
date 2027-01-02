/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstring>

#include <algorithm>
#include <array>
#include <bit>
#include <numeric>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "3D/PackNumbers.h"
#include "InfoExtras.h"
#include "InfoLayout.h"
#include "Parsers/InfoFile.h"

// The tests take offsetof of the tables, which are not standard layout: compilers that warn of it allow it
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

using namespace openblack;
using namespace openblack::info;

namespace
{

const TableLayout& TableOf(const FileLayout& layout, Table table)
{
	return layout.tables[static_cast<size_t>(table)];
}

/// The offset of a row of a table in a block of the layout
size_t RowOffset(const FileLayout& layout, Table table, size_t row)
{
	size_t offset = 0;
	for (const auto& entry : layout.tables)
	{
		if (entry.table == table)
		{
			return offset + row * entry.FileRowSize();
		}
		offset += entry.FileSize();
	}
	return offset;
}

/// A block of the size of the layout. Each byte holds a number that comes from its place, so that a byte that the
/// reader puts at a wrong place shows.
std::vector<uint8_t> PatternBlock(size_t size)
{
	std::vector<uint8_t> block(size);
	for (size_t i = 0; i < size; ++i)
	{
		block[i] = static_cast<uint8_t>((i * 7) ^ (i >> 8));
	}
	return block;
}

/// The bytes of an object, to compare with the bytes of a block
template <typename T>
std::vector<uint8_t> BytesOf(const T& object, size_t offset, size_t size)
{
	std::vector<uint8_t> bytes(size);
	std::memcpy(bytes.data(), reinterpret_cast<const uint8_t*>(&object) + offset, size);
	return bytes;
}

void PutWord(std::vector<uint8_t>& block, size_t offset, uint32_t value)
{
	std::memcpy(block.data() + offset, &value, sizeof(value));
}

} // namespace

TEST(InfoLayout, TheBaseLayoutIsTheInfoStructOfVersion120)
{
	const auto& layout = LayoutOf(edition::Edition::Base);
	EXPECT_EQ(layout.tables.size(), 102);
	EXPECT_EQ(layout.TablesSize(), sizeof(v120::InfoConstants));
	EXPECT_EQ(layout.BlockSize(), 582022);
	EXPECT_FALSE(layout.hasInfoIds);
	EXPECT_TRUE(layout.takesVersion100);
	for (const auto& table : layout.tables)
	{
		EXPECT_EQ(table.rows, table.viewRows) << table.name;
		EXPECT_EQ(table.columnCount, 0) << table.name;
	}
	EXPECT_EQ(TableOf(layout, Table::Creature).viewOffset, offsetof(v120::InfoConstants, creature));
	EXPECT_EQ(TableOf(layout, Table::Creature).rowSize, sizeof(GCreatureInfo));
	EXPECT_EQ(TableOf(layout, Table::MobileStatic).viewOffset, offsetof(v120::InfoConstants, mobileStatic));
	EXPECT_EQ(TableOf(layout, Table::ToolTips).viewOffset, offsetof(v120::InfoConstants, toolTips));
}

TEST(InfoLayout, CreatureIsleHasTheSizesOfItsFile)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	EXPECT_EQ(layout.tables.size(), 103);
	EXPECT_EQ(layout.TablesSize(), 615518 + 2 * 284);
	EXPECT_EQ(layout.RowCount(), 2780);
	EXPECT_EQ(layout.BlockSize(), 627206);
	EXPECT_TRUE(layout.hasInfoIds);
	EXPECT_FALSE(layout.takesVersion100);
	// The tables of the base game stay in the same order and keep their place in the info struct
	const auto& base = LayoutOf(edition::Edition::Base);
	for (size_t i = 0; i < base.tables.size(); ++i)
	{
		EXPECT_EQ(layout.tables[i].table, base.tables[i].table);
		EXPECT_EQ(layout.tables[i].viewOffset, base.tables[i].viewOffset);
		EXPECT_EQ(layout.tables[i].viewRows, base.tables[i].rows);
		EXPECT_GE(layout.tables[i].rows, base.tables[i].rows);
	}
}

TEST(InfoLayout, CreatureIsleAddsColumnsToTheRows)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	EXPECT_EQ(TableOf(layout, Table::Creature).FileRowSize(), 904);
	EXPECT_EQ(TableOf(layout, Table::Creature).rows, 19);
	EXPECT_EQ(TableOf(layout, Table::MobileStatic).FileRowSize(), 288);
	EXPECT_EQ(TableOf(layout, Table::MobileStatic).rows, 89);
	EXPECT_EQ(TableOf(layout, Table::ScriptHighlight).FileRowSize(), 264);
	EXPECT_EQ(TableOf(layout, Table::ScriptHighlight).Columns()[1],
	          (Column {.at = 256, .size = 4, .kind = ColumnKind::ScrollToolTip}));
	EXPECT_EQ(TableOf(layout, Table::FieldType).FileRowSize(), 332);
	EXPECT_EQ(TableOf(layout, Table::MagicEffect).FileRowSize(), 272);
	EXPECT_EQ(TableOf(layout, Table::MagicEffect).Columns()[0],
	          (Column {.at = 248, .size = 4, .kind = ColumnKind::TykeLearntText}));
	EXPECT_EQ(TableOf(layout, Table::ToolTips).FileRowSize(), 12);
	for (const auto table : {Table::CreatureDesireForType, Table::CreatureInitialSource1, Table::CreatureInitialSource2})
	{
		EXPECT_EQ(TableOf(layout, table).FileRowSize(), 76);
		EXPECT_EQ(TableOf(layout, table).Columns()[0], (Column {.at = 68, .size = 8, .kind = ColumnKind::NewSpecies}));
	}
	const auto& buildings = TableOf(layout, Table::CreatureIslesBuildings);
	EXPECT_EQ(buildings.viewOffset, k_NotInView);
	EXPECT_EQ(buildings.rows, 2);
	EXPECT_EQ(buildings.FileRowSize(), 284);
	// 38 base tables and the new table carry the multiplier at rest, each right after the object part
	size_t withMultiplier = 0;
	for (const auto& table : layout.tables)
	{
		for (const auto& column : table.Columns())
		{
			if (column.kind == ColumnKind::AtRestMultiplier)
			{
				EXPECT_EQ(column.at, sizeof(GObjectInfo)) << table.name;
				++withMultiplier;
			}
		}
	}
	EXPECT_EQ(withMultiplier, 39);
}

TEST(InfoFileReader, TheBaseBlockFillsTheInfoStructByteForByte)
{
	const auto& layout = LayoutOf(edition::Edition::Base);
	const auto block = PatternBlock(layout.BlockSize());
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	EXPECT_EQ(BytesOf(*data->constants, 0, block.size()), block);
	EXPECT_TRUE(data->extras->InfoIds().empty());
	EXPECT_EQ(data->extras->ExtraRowCount(Table::Creature), 0);
	EXPECT_EQ(data->extras->AtRestMultiplier(Table::MobileStatic, 0), 1.0f);
	EXPECT_FALSE(data->extras->ExtraRow<GCreatureIslesBuildingInfo>(Table::CreatureIslesBuildings, 0).has_value());
}

TEST(InfoFileReader, EachLayoutRefusesTheBlockOfTheOtherGame)
{
	const auto base = PatternBlock(LayoutOf(edition::Edition::Base).BlockSize());
	const auto isle = PatternBlock(LayoutOf(edition::Edition::CreatureIsle).BlockSize());
	EXPECT_FALSE(InfoFile::ReadBlock(isle, LayoutOf(edition::Edition::Base)).has_value());
	EXPECT_FALSE(InfoFile::ReadBlock(base, LayoutOf(edition::Edition::CreatureIsle)).has_value());
	const auto old = PatternBlock(sizeof(v100::InfoConstants));
	EXPECT_TRUE(InfoFile::ReadBlock(old, LayoutOf(edition::Edition::Base)).has_value());
	EXPECT_FALSE(InfoFile::ReadBlock(old, LayoutOf(edition::Edition::CreatureIsle)).has_value());
}

TEST(InfoFileReader, ASmallLayoutSplitsTheRowsAndTheColumns)
{
	// Two rows go to the info struct and one to the extras. Each row has 8 base bytes and one cell after byte 4.
	static constexpr std::array k_Tables = {
	    TableLayout {.table = Table::MagicGeneral,
	                 .name = "first",
	                 .viewOffset = 0,
	                 .rowSize = 8,
	                 .viewRows = 2,
	                 .rows = 3,
	                 .columns = {Column {.at = 4, .size = 4, .kind = ColumnKind::AtRestMultiplier}},
	                 .columnCount = 1},
	    TableLayout {.table = Table::CreatureIslesBuildings,
	                 .name = "second",
	                 .viewOffset = k_NotInView,
	                 .rowSize = 4,
	                 .viewRows = 0,
	                 .rows = 1,
	                 .columns = {Column {.at = 4, .size = 8, .kind = ColumnKind::NewSpecies}},
	                 .columnCount = 1},
	};
	static constexpr FileLayout k_Layout {
	    .name = "a small file", .tables = k_Tables, .hasInfoIds = true, .takesVersion100 = false};
	ASSERT_EQ(k_Layout.BlockSize(), 3 * 12 + 12 + 4 * 4);

	std::vector<uint8_t> block;
	const auto add = [&block](uint32_t value) {
		const auto at = block.size();
		block.resize(at + sizeof(value));
		std::memcpy(block.data() + at, &value, sizeof(value));
	};
	for (uint32_t row = 0; row < 3; ++row)
	{
		add(0x100 + row);
		add(std::bit_cast<uint32_t>(0.25f * static_cast<float>(row + 1)));
		add(0x200 + row);
	}
	add(0x300);
	add(std::bit_cast<uint32_t>(2.0f));
	add(std::bit_cast<uint32_t>(3.0f));
	for (uint32_t id = 0; id < 4; ++id)
	{
		add(id * 10);
	}

	const auto data = InfoFile::ReadBlock(block, k_Layout);
	ASSERT_TRUE(data.has_value());
	std::array<uint32_t, 4> view {};
	std::memcpy(view.data(), data->constants.get(), sizeof(view));
	EXPECT_EQ(view, (std::array<uint32_t, 4> {0x100, 0x200, 0x101, 0x201}));

	const auto& extras = *data->extras;
	EXPECT_EQ(extras.ExtraRowCount(Table::MagicGeneral), 1);
	EXPECT_EQ(extras.ExtraRow<uint64_t>(Table::MagicGeneral, 0), (uint64_t {0x202} << 32) | 0x102);
	EXPECT_FALSE(extras.ExtraRow<uint32_t>(Table::MagicGeneral, 0).has_value());
	EXPECT_FALSE(extras.ExtraRow<uint64_t>(Table::MagicGeneral, 1).has_value());
	EXPECT_EQ(extras.AtRestMultiplier(Table::MagicGeneral, 0), 0.25f);
	EXPECT_EQ(extras.AtRestMultiplier(Table::MagicGeneral, 2), 0.75f);
	EXPECT_EQ(extras.AtRestMultiplier(Table::MagicHeal, 0), 1.0f);

	EXPECT_EQ(extras.ExtraRow<uint32_t>(Table::CreatureIslesBuildings, 0), 0x300);
	EXPECT_EQ(extras.Cell(Table::CreatureIslesBuildings, 0, ColumnKind::NewSpecies, 1), std::bit_cast<uint32_t>(3.0f));
	EXPECT_FALSE(extras.Cell(Table::CreatureIslesBuildings, 0, ColumnKind::NewSpecies, 2).has_value());
	EXPECT_FALSE(extras.Cell(Table::CreatureIslesBuildings, 0, ColumnKind::AtRestMultiplier).has_value());
	EXPECT_EQ(extras.InfoIds(), (std::vector<uint32_t> {0, 10, 20, 30}));
}

TEST(InfoFileReader, TheCreatureIsleBlockGivesTheStructTheExtrasAndTheIds)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The movable object table: row 55 slows down at rest, and row 61 is the first new row
	const auto& mobileStatic = TableOf(layout, Table::MobileStatic);
	PutWord(block, RowOffset(layout, Table::MobileStatic, 55) + sizeof(GObjectInfo), std::bit_cast<uint32_t>(0.3f));
	PutWord(block, RowOffset(layout, Table::MobileStatic, 61), 0xABCD);
	// The base bytes after the new float of row 0 move four bytes up in the info struct
	PutWord(block, RowOffset(layout, Table::MobileStatic, 0) + sizeof(GObjectInfo) + 4, 0x1234);
	// The second building: its mesh and its new number
	const auto building = RowOffset(layout, Table::CreatureIslesBuildings, 1);
	PutWord(block, building + 4 + offsetof(GCreatureIslesBuildingInfo, meshId), 8);
	PutWord(block, building + 4 + offsetof(GCreatureIslesBuildingInfo, unknown), 0);
	// The list of info IDs: one for each row
	for (uint32_t id = 0; id < layout.RowCount(); ++id)
	{
		PutWord(block, layout.TablesSize() + id * sizeof(uint32_t), id);
	}
	// The second new species in the first desire row
	PutWord(block, RowOffset(layout, Table::CreatureDesireForType, 0) + 72, std::bit_cast<uint32_t>(5.5f));

	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& extras = *data->extras;

	EXPECT_EQ(extras.AtRestMultiplier(Table::MobileStatic, 55), 0.3f);
	EXPECT_EQ(extras.ExtraRowCount(Table::MobileStatic), 28);
	const auto newRow = extras.ExtraRow<GMobileStaticInfo>(Table::MobileStatic, 0);
	ASSERT_TRUE(newRow.has_value());
	uint32_t firstWord = 0;
	std::memcpy(&firstWord, &*newRow, sizeof(firstWord));
	EXPECT_EQ(firstWord, 0xABCD);

	const auto& firstRow = data->constants->mobileStatic.front();
	uint32_t moved = 0;
	std::memcpy(&moved, BytesOf(firstRow, sizeof(GObjectInfo), sizeof(moved)).data(), sizeof(moved));
	EXPECT_EQ(moved, 0x1234);
	const auto first = block.begin() + static_cast<std::ptrdiff_t>(RowOffset(layout, Table::MobileStatic, 0));
	EXPECT_EQ(BytesOf(firstRow, 0, sizeof(GObjectInfo)),
	          std::vector<uint8_t>(first, first + static_cast<std::ptrdiff_t>(sizeof(GObjectInfo))));

	// The building names model 8 of the pack of Creature Isle, which only Creature Isle has
	const auto dojoOrStadium = extras.ExtraRow<GCreatureIslesBuildingInfo>(Table::CreatureIslesBuildings, 1);
	ASSERT_TRUE(dojoOrStadium.has_value());
	EXPECT_EQ(static_cast<uint32_t>(dojoOrStadium->meshId),
	          pack_numbers::GameModel(pack_numbers::PackNumbersOf(edition::Edition::CreatureIsle), 8));
	EXPECT_GE(static_cast<uint32_t>(dojoOrStadium->meshId), pack_numbers::k_BaseModelCount);
	EXPECT_EQ(dojoOrStadium->unknown, 0);

	EXPECT_EQ(extras.Cell(Table::CreatureDesireForType, 0, ColumnKind::NewSpecies, 1), std::bit_cast<uint32_t>(5.5f));
	EXPECT_EQ(extras.ExtraRowCount(Table::Creature), 2);
	EXPECT_EQ(extras.ExtraRowCount(Table::ToolTips), 0);

	ASSERT_EQ(extras.InfoIds().size(), 2780);
	std::vector<uint32_t> expected(2780);
	std::iota(expected.begin(), expected.end(), 0);
	EXPECT_EQ(extras.InfoIds(), expected);
}

// In Creature Isle, each row of the crop field type table names the model of its field. The base game has no such column.
TEST(InfoFileReader, TheCropRowsOfCreatureIsleNameTheModelsOfTheirFields)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	const auto& fields = TableOf(layout, Table::FieldType);
	EXPECT_EQ(fields.Columns()[1], (Column {.at = 324, .size = 4, .kind = ColumnKind::CropModel}));
	auto block = PatternBlock(layout.BlockSize());
	// The model is the last number of a row. Wheat has a model of the base game, and the special crop has a new model.
	constexpr uint32_t k_WheatModel = 673;
	constexpr uint32_t k_SpecialCropModel = 76;
	constexpr size_t k_SpecialCropRow = 6;
	PutWord(block, RowOffset(layout, Table::FieldType, 0) + fields.FileRowSize() - 4, k_WheatModel);
	PutWord(block, RowOffset(layout, Table::FieldType, k_SpecialCropRow) + fields.FileRowSize() - 4, k_SpecialCropModel);
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());

	const auto& numbers = pack_numbers::PackNumbersOf(edition::Edition::CreatureIsle);
	const auto wheat = data->extras->CropModel(0);
	ASSERT_TRUE(wheat.has_value());
	EXPECT_EQ(static_cast<uint32_t>(*wheat), 594);
	const auto special = data->extras->CropModel(k_SpecialCropRow);
	ASSERT_TRUE(special.has_value());
	EXPECT_EQ(pack_numbers::ModelName(numbers, static_cast<uint32_t>(*special)), "MSH_O_SPECIALCROPS");
	EXPECT_FALSE(data->extras->CropModel(k_SpecialCropRow + 1).has_value());
	EXPECT_FALSE(InfoExtras {}.CropModel(0).has_value());
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewVillagerRowsAsVillagerRows)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The first word of each new villager row tells the rows apart
	for (uint32_t row = 84; row < 87; ++row)
	{
		PutWord(block, RowOffset(layout, Table::Villager, row), 0xF00 + row);
	}
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	// The table of the file has the rows of the base game, and three new rows after them
	EXPECT_EQ(RowCountOf(constants.villager, extras, Table::Villager), 87);
	ASSERT_EQ(extras->ExtraVillagerRows().size(), 3);
	EXPECT_EQ(VillagerRowIn(constants, extras, 10), &constants.villager.at(10));
	for (uint32_t row = 84; row < 87; ++row)
	{
		const auto* found = VillagerRowIn(constants, extras, row);
		ASSERT_NE(found, nullptr);
		uint32_t firstWord = 0;
		std::memcpy(&firstWord, found, sizeof(firstWord));
		EXPECT_EQ(firstWord, 0xF00 + row);
		const auto copy = extras->ExtraRow<GVillagerInfo>(Table::Villager, row - constants.villager.size());
		ASSERT_TRUE(copy.has_value());
		EXPECT_EQ(BytesOf(*found, 0, sizeof(GVillagerInfo)), BytesOf(*copy, 0, sizeof(GVillagerInfo)));
	}
	EXPECT_EQ(VillagerRowIn(constants, extras, 87), nullptr);

	// The land feature table and the animated static table also have new rows
	EXPECT_EQ(RowCountOf(constants.feature, extras, Table::Feature), 96);
	EXPECT_EQ(RowCountOf(constants.animatedStatic, extras, Table::AnimatedStatic), 17);
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewMobileStaticRowsAsMobileStaticRows)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The first word of each new mobile static row tells the rows apart
	for (uint32_t row = 61; row < 89; ++row)
	{
		PutWord(block, RowOffset(layout, Table::MobileStatic, row), 0xA00 + row);
	}
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	// The table of the file has the rows of the base game, and 28 new rows after them
	EXPECT_EQ(RowCountOf(constants.mobileStatic, extras, Table::MobileStatic), 89);
	ASSERT_EQ(extras->ExtraMobileStaticRows().size(), 28);
	EXPECT_EQ(MobileStaticRowIn(constants, extras, 10), &constants.mobileStatic.at(10));
	for (uint32_t row = 61; row < 89; ++row)
	{
		const auto* found = MobileStaticRowIn(constants, extras, row);
		ASSERT_NE(found, nullptr);
		uint32_t firstWord = 0;
		std::memcpy(&firstWord, found, sizeof(firstWord));
		EXPECT_EQ(firstWord, 0xA00 + row);
	}
	EXPECT_EQ(MobileStaticRowIn(constants, extras, 89), nullptr);
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewFlowersAndAnimatedStaticRowsAsRowsOfTheirTables)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The first word of each new row tells the rows apart: the sunflower and the ballista
	PutWord(block, RowOffset(layout, Table::Flowers, 2), 0xD02);
	PutWord(block, RowOffset(layout, Table::AnimatedStatic, 16), 0xE10);
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();
	const auto firstWordOf = [](const auto* row) {
		uint32_t word = 0;
		std::memcpy(&word, row, sizeof(word));
		return word;
	};

	// The table of the file has the rows of the base game, and one new row after them
	EXPECT_EQ(RowCountOf(constants.flowers, extras, Table::Flowers), 3);
	EXPECT_EQ(FlowersRowIn(constants, extras, 1), &constants.flowers.at(1));
	ASSERT_NE(FlowersRowIn(constants, extras, 2), nullptr);
	EXPECT_EQ(firstWordOf(FlowersRowIn(constants, extras, 2)), 0xD02);
	EXPECT_EQ(FlowersRowIn(constants, extras, 3), nullptr);
	EXPECT_EQ(FlowersRowIn(constants, nullptr, 2), nullptr);

	EXPECT_EQ(AnimatedStaticRowIn(constants, extras, 15), &constants.animatedStatic.at(15));
	ASSERT_NE(AnimatedStaticRowIn(constants, extras, 16), nullptr);
	EXPECT_EQ(firstWordOf(AnimatedStaticRowIn(constants, extras, 16)), 0xE10);
	EXPECT_EQ(AnimatedStaticRowIn(constants, extras, 17), nullptr);
	EXPECT_EQ(AnimatedStaticRowIn(constants, nullptr, 16), nullptr);
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewMobileObjectRowsAsMobileObjectRows)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The first word of each new mobile object row tells the rows apart: the dolphin, the three crocodiles, the three
	// rings of the Brotherhood, the basket and the puck
	for (uint32_t row = 32; row < 41; ++row)
	{
		PutWord(block, RowOffset(layout, Table::MobileObject, row), 0xC00 + row);
	}
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	EXPECT_EQ(RowCountOf(constants.mobileObject, extras, Table::MobileObject), 41);
	ASSERT_EQ(extras->ExtraMobileObjectRows().size(), 9);
	EXPECT_EQ(MobileObjectRowIn(constants, extras, 3), &constants.mobileObject.at(3));
	for (uint32_t row = 32; row < 41; ++row)
	{
		const auto* found = MobileObjectRowIn(constants, extras, row);
		ASSERT_NE(found, nullptr);
		uint32_t firstWord = 0;
		std::memcpy(&firstWord, found, sizeof(firstWord));
		EXPECT_EQ(firstWord, 0xC00 + row);
	}
	EXPECT_EQ(MobileObjectRowIn(constants, extras, 41), nullptr);
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewNamedPeopleAsNamedRows)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The first word of each new named row tells the rows apart
	for (uint32_t row = 48; row < 68; ++row)
	{
		PutWord(block, RowOffset(layout, Table::SpecialVillager, row), 0xB00 + row);
	}
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	// The table of the file has the 48 named people of the base game, and 20 new named people after them
	EXPECT_EQ(SpecialVillagerRowCount(constants, extras), 68);
	ASSERT_EQ(extras->ExtraSpecialVillagerRows().size(), 20);
	EXPECT_EQ(SpecialVillagerRowIn(constants, extras, 47), &constants.specialVillager.at(47));
	for (uint32_t row = 48; row < 68; ++row)
	{
		const auto* found = SpecialVillagerRowIn(constants, extras, row);
		ASSERT_NE(found, nullptr);
		uint32_t firstWord = 0;
		std::memcpy(&firstWord, found, sizeof(firstWord));
		EXPECT_EQ(firstWord, 0xB00 + row);
	}
	EXPECT_EQ(SpecialVillagerRowIn(constants, extras, 68), nullptr);
}

TEST(InfoFileReader, CreatureIsleKeepsTheOpposingCreaturesOfItsNewSpecies)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The first word of each new row tells the rows apart
	for (uint32_t row = 17; row < 19; ++row)
	{
		PutWord(block, RowOffset(layout, Table::ScriptOpposingCreature, row), 0xD00 + row);
	}
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	// The table of the file has the 17 species of the base game, and a row for each of the two new species after them
	ASSERT_EQ(extras->ExtraScriptOpposingCreatureRows().size(), 2);
	EXPECT_EQ(ScriptOpposingCreatureRowIn(constants, extras, 16), &constants.scriptOpposingCreature.at(16));
	for (uint32_t row = 17; row < 19; ++row)
	{
		const auto* found = ScriptOpposingCreatureRowIn(constants, extras, row);
		ASSERT_NE(found, nullptr);
		EXPECT_EQ(found->byGod.at(0), 0xD00 + row);
	}
	EXPECT_EQ(ScriptOpposingCreatureRowIn(constants, extras, 19), nullptr);
	// The base game has no extra rows
	EXPECT_EQ(ScriptOpposingCreatureRowIn(constants, nullptr, 17), nullptr);
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewFeatureRowsAsFeatureRows)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	constexpr uint32_t k_LastRow = 95;
	PutWord(block, RowOffset(layout, Table::Feature, k_LastRow), 0xBEE);
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	ASSERT_EQ(extras->ExtraFeatureRows().size(), k_LastRow + 1 - constants.feature.size());
	EXPECT_EQ(FeatureRowIn(constants, extras, 10), &constants.feature.at(10));
	const auto* last = FeatureRowIn(constants, extras, k_LastRow);
	ASSERT_NE(last, nullptr);
	uint32_t firstWord = 0;
	std::memcpy(&firstWord, last, sizeof(firstWord));
	EXPECT_EQ(firstWord, 0xBEE);
	EXPECT_EQ(FeatureRowIn(constants, extras, k_LastRow + 1), nullptr);
}

TEST(InfoFileReader, CreatureIsleKeepsItsNewSpeciesAsCreatureRowsWithTheirBalance)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	auto block = PatternBlock(layout.BlockSize());
	// The chicken is the first row after the rows of the info struct. It burns at 200 degrees, as each species does.
	constexpr uint32_t k_Chicken = 17;
	PutWord(block, RowOffset(layout, Table::Creature, k_Chicken) + offsetof(GObjectInfo, combustionTemperature),
	        std::bit_cast<uint32_t>(200.0f));
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	ASSERT_EQ(extras->ExtraCreatureRows().size(), 2);
	EXPECT_EQ(CreatureRowIn(constants, extras, 16), &constants.creature.at(16));
	const auto* chicken = CreatureRowIn(constants, extras, k_Chicken);
	ASSERT_NE(chicken, nullptr);
	EXPECT_EQ(chicken->combustionTemperature, 200.0f);
	// The balance row of the chicken gives it its strength
	const auto balance = extras->ExtraRow<DifferentCreatureInfo>(Table::DifferentCreature, 0);
	ASSERT_TRUE(balance.has_value());
	EXPECT_EQ(std::bit_cast<uint32_t>(chicken->strength), std::bit_cast<uint32_t>(balance->strength));
	EXPECT_NE(CreatureRowIn(constants, extras, k_Chicken + 1), nullptr);
	EXPECT_EQ(CreatureRowIn(constants, extras, k_Chicken + 2), nullptr);
}

TEST(InfoFileReader, TheBaseGameHasOnlyTheRowsOfTheInfoStruct)
{
	const auto& layout = LayoutOf(edition::Edition::Base);
	const auto block = PatternBlock(layout.BlockSize());
	const auto data = InfoFile::ReadBlock(block, layout);
	ASSERT_TRUE(data.has_value());
	const auto& constants = *data->constants;
	const auto* extras = data->extras.get();

	EXPECT_EQ(RowCountOf(constants.villager, extras, Table::Villager), constants.villager.size());
	EXPECT_EQ(RowCountOf(constants.feature, extras, Table::Feature), constants.feature.size());
	EXPECT_EQ(RowCountOf(constants.animatedStatic, extras, Table::AnimatedStatic), constants.animatedStatic.size());
	EXPECT_TRUE(extras->ExtraVillagerRows().empty());
	EXPECT_EQ(VillagerRowIn(constants, extras, constants.villager.size() - 1), &constants.villager.back());
	EXPECT_EQ(VillagerRowIn(constants, extras, constants.villager.size()), nullptr);
	EXPECT_EQ(VillagerRowIn(constants, nullptr, constants.villager.size()), nullptr);
	EXPECT_TRUE(extras->ExtraFeatureRows().empty());
	EXPECT_EQ(FeatureRowIn(constants, extras, constants.feature.size() - 1), &constants.feature.back());
	EXPECT_EQ(FeatureRowIn(constants, nullptr, constants.feature.size()), nullptr);
	EXPECT_TRUE(extras->ExtraMobileStaticRows().empty());
	EXPECT_EQ(MobileStaticRowIn(constants, extras, constants.mobileStatic.size() - 1), &constants.mobileStatic.back());
	EXPECT_EQ(MobileStaticRowIn(constants, extras, constants.mobileStatic.size()), nullptr);
	EXPECT_EQ(SpecialVillagerRowCount(constants, extras), 48);
	EXPECT_EQ(SpecialVillagerRowCount(constants, nullptr), 48);
	EXPECT_EQ(SpecialVillagerRowIn(constants, extras, 48), nullptr);
	EXPECT_TRUE(extras->ExtraCreatureRows().empty());
	EXPECT_EQ(CreatureRowIn(constants, extras, constants.creature.size() - 1), &constants.creature.back());
	EXPECT_EQ(CreatureRowIn(constants, extras, constants.creature.size()), nullptr);
}

TEST(InfoFileReader, TheBaseGameKeepsTheCreatureRowsOfCreatureIsleAfterItsOwnRows)
{
	// The base game reads the info file of Creature Isle and keeps only its rows of the Chicken and the Crocodile
	const auto& isleLayout = LayoutOf(edition::Edition::CreatureIsle);
	const auto isle = InfoFile::ReadBlock(PatternBlock(isleLayout.BlockSize()), isleLayout);
	ASSERT_TRUE(isle.has_value());
	const auto& baseLayout = LayoutOf(edition::Edition::Base);
	auto base = InfoFile::ReadBlock(PatternBlock(baseLayout.BlockSize()), baseLayout);
	ASSERT_TRUE(base.has_value());
	const auto& constants = *base->constants;
	auto& extras = *base->extras;
	const auto rows = isle->extras->ExtraCreatureRows();
	ASSERT_EQ(rows.size(), 2);
	extras.AddVisitingCreatureRows(rows);

	const auto* chicken = CreatureRowIn(constants, &extras, constants.creature.size());
	ASSERT_NE(chicken, nullptr);
	EXPECT_EQ(chicken, extras.ExtraCreatureRows().data());
	EXPECT_EQ(std::bit_cast<uint32_t>(chicken->strength), std::bit_cast<uint32_t>(rows.front().strength));
	EXPECT_EQ(std::bit_cast<uint32_t>(chicken->combustionTemperature),
	          std::bit_cast<uint32_t>(rows.front().combustionTemperature));
	EXPECT_NE(CreatureRowIn(constants, &extras, constants.creature.size() + 1), nullptr);
	EXPECT_EQ(CreatureRowIn(constants, &extras, constants.creature.size() + 2), nullptr);
	// The count of the rows of the table of the game does not change, so the game has no new species
	EXPECT_EQ(RowCountOf(constants.creature, &extras, Table::Creature), constants.creature.size());
}

TEST(InfoLayout, EachEditionSaysIfItsFileHoldsTheNumbersOfItsPacks)
{
	EXPECT_EQ(LayoutOf(edition::Edition::Base).numbers, nullptr);
	EXPECT_EQ(LayoutOf(edition::Edition::CreatureIsle).numbers, &pack_numbers::PackNumbersOf(edition::Edition::CreatureIsle));
	// Both layouts know the cells that name a model or an animation
	const auto& villager = TableOf(LayoutOf(edition::Edition::Base), Table::Villager);
	EXPECT_EQ(villager.NumberCells().size(), k_MaxNumberCells);
	EXPECT_EQ(villager.NumberCells().front(),
	          (NumberCell {.at = offsetof(GVillagerInfo, superMesh), .kind = NumberKind::Model}));
	EXPECT_EQ(villager.NumberCells().back().kind, NumberKind::Animation);
}

TEST(InfoFileReader, TheReaderGivesEachNumberCellItsGameNumber)
{
	// A pack of three models and two animations, in another order than the game numbers
	static constexpr std::array<uint16_t, 3> k_Models = {626, 7, 3};
	static constexpr std::array<uint16_t, 2> k_Animations = {441, 20};
	static constexpr std::array<std::string_view, 1> k_Names = {"New"};
	static constexpr pack_numbers::PackNumbers k_Numbers {
	    .models = k_Models, .animations = k_Animations, .newModelNames = k_Names, .newAnimationCount = 1};
	// One row in the info struct and one in the extras. A row holds a model, an animation, and a plain number.
	static constexpr std::array k_Tables = {
	    TableLayout {.table = Table::MagicGeneral,
	                 .name = "rows",
	                 .viewOffset = 0,
	                 .rowSize = 12,
	                 .viewRows = 1,
	                 .rows = 2,
	                 .columns = {},
	                 .columnCount = 0,
	                 .numberCells = {NumberCell {.at = 0, .kind = NumberKind::Model},
	                                 NumberCell {.at = 4, .kind = NumberKind::Animation}},
	                 .numberCellCount = 2},
	};
	const auto read = [](const pack_numbers::PackNumbers* numbers) {
		const FileLayout layout {
		    .name = "numbers", .tables = k_Tables, .hasInfoIds = false, .takesVersion100 = false, .numbers = numbers};
		std::vector<uint8_t> block(24);
		const std::array<int32_t, 6> words = {2, -2, 1, 1, 0, 1};
		std::memcpy(block.data(), words.data(), block.size());
		const auto data = InfoFile::ReadBlock(block, layout);
		std::array<int32_t, 6> out {};
		if (data.has_value())
		{
			std::memcpy(out.data(), data->constants.get(), 12);
			const auto extra = data->extras->ExtraRow<std::array<int32_t, 3>>(Table::MagicGeneral, 0);
			if (extra.has_value())
			{
				std::copy(extra->begin(), extra->end(), out.begin() + 3);
			}
		}
		return out;
	};
	// With the numbers of the pack, the cells change. The special animation value and the plain number stay.
	EXPECT_EQ(read(&k_Numbers), (std::array<int32_t, 6> {3, -2, 1, 7, 441, 1}));
	// With no numbers, the reader keeps the bytes of the file
	EXPECT_EQ(read(nullptr), (std::array<int32_t, 6> {2, -2, 1, 1, 0, 1}));
}

TEST(InfoLayout, TheBaseGameDrawsNoMobileStaticWithTheEnvironmentMap)
{
	const auto& layout = LayoutOf(edition::Edition::Base);
	EXPECT_FALSE(layout.environmentMappedMobileStatics.has_value());
	for (size_t row = 0; row < 100; ++row)
	{
		EXPECT_FALSE(DrawsMobileStaticWithEnvironmentMap(layout, row)) << row;
	}
}

TEST(InfoLayout, CreatureIsleDrawsTheTwelveMarblesWithTheEnvironmentMap)
{
	const auto& layout = LayoutOf(edition::Edition::CreatureIsle);
	// The rows of the marbles are 61 to 72. The rows before and after them do not take the map.
	EXPECT_FALSE(DrawsMobileStaticWithEnvironmentMap(layout, 60));
	for (size_t row = 61; row <= 72; ++row)
	{
		EXPECT_TRUE(DrawsMobileStaticWithEnvironmentMap(layout, row)) << row;
	}
	EXPECT_FALSE(DrawsMobileStaticWithEnvironmentMap(layout, 73));
	EXPECT_FALSE(DrawsMobileStaticWithEnvironmentMap(layout, 0));
	// All the rows are rows of the table
	EXPECT_LT(layout.environmentMappedMobileStatics->last, TableOf(layout, Table::MobileStatic).rows);
}

TEST(InfoLayout, OnlyCreatureIsleGivesMobileStaticsThePhysicsOfTheMarble)
{
	const auto& base = LayoutOf(edition::Edition::Base);
	const auto& isle = LayoutOf(edition::Edition::CreatureIsle);
	for (size_t row = 0; row < 100; ++row)
	{
		EXPECT_FALSE(GivesMobileStaticMarblePhysics(base, row)) << row;
		// The rows of the marbles are 61 to 72
		EXPECT_EQ(GivesMobileStaticMarblePhysics(isle, row), row >= 61 && row <= 72) << row;
	}
	EXPECT_LT(isle.marbleMobileStatics->last, TableOf(isle, Table::MobileStatic).rows);
}

TEST(InfoLayout, OnlyCreatureIsleGivesTheSoftBallThePhysicsOfTheFootball)
{
	const auto& base = LayoutOf(edition::Edition::Base);
	const auto& isle = LayoutOf(edition::Edition::CreatureIsle);
	for (size_t row = 0; row < 100; ++row)
	{
		EXPECT_FALSE(GivesMobileStaticFootballPhysics(base, row)) << row;
		// The soft ball is row 74
		EXPECT_EQ(GivesMobileStaticFootballPhysics(isle, row), row == 74) << row;
	}
	EXPECT_LT(isle.footballMobileStatics->last, TableOf(isle, Table::MobileStatic).rows);
}

TEST(InfoLayout, OnlyCreatureIsleListsTheStaticsThatACreaturePicksUp)
{
	const auto& base = LayoutOf(edition::Edition::Base);
	const auto& isle = LayoutOf(edition::Edition::CreatureIsle);
	EXPECT_FALSE(ChoosesCreaturePickUpByRow(base));
	EXPECT_TRUE(ChoosesCreaturePickUpByRow(isle));
	// Only its program lets a scripted creature take a person or an animal that a script locked
	EXPECT_FALSE(base.scriptedCreatureTakesLockedLiving);
	EXPECT_TRUE(isle.scriptedCreatureTakesLockedLiving);
	for (size_t row = 0; row < 100; ++row)
	{
		EXPECT_FALSE(CreatureMayPickUpMobileStatic(base, row)) << row;
		// The toys are 53 to 57, the marbles 61 to 72, the egg 73 and the soft ball 74
		EXPECT_EQ(CreatureMayPickUpMobileStatic(isle, row), (row >= 53 && row <= 57) || (row >= 61 && row <= 74)) << row;
	}
}

TEST(InfoLayout, OnlyCreatureIsleLetsACreatureAlwaysPickUpTheRings)
{
	const auto& base = LayoutOf(edition::Edition::Base);
	const auto& isle = LayoutOf(edition::Edition::CreatureIsle);
	for (size_t kind = 0; kind < 60; ++kind)
	{
		EXPECT_FALSE(CreatureAlwaysPicksUpMobileObject(base, kind)) << kind;
		// The rings of the Brotherhood are the kinds 36 to 38
		EXPECT_EQ(CreatureAlwaysPicksUpMobileObject(isle, kind), kind >= 36 && kind <= 38) << kind;
	}
	EXPECT_LT(isle.creatureAlwaysPicksUpMobileObjects->last, TableOf(isle, Table::MobileObject).rows);
}

TEST(InfoLayout, EachHighlightRowOfCreatureIsleHasAKind)
{
	// The base game gives no kinds: each row is the kind of its number
	EXPECT_TRUE(LayoutOf(edition::Edition::Base).highlightKinds.empty());
	const auto& isle = LayoutOf(edition::Edition::CreatureIsle);
	ASSERT_EQ(isle.highlightKinds.size(), TableOf(isle, Table::ScriptHighlight).rows);
	EXPECT_EQ(isle.highlightKinds[0], HighlightInfo::DidYouKnowSign);
	EXPECT_EQ(isle.highlightKinds[1], HighlightInfo::Silver);
	EXPECT_EQ(isle.highlightKinds[2], HighlightInfo::Gold);
	EXPECT_EQ(isle.highlightKinds[3], HighlightInfo::Scoreboard);
	EXPECT_EQ(isle.highlightKinds[4], HighlightInfo::Scoreboard);
	EXPECT_EQ(isle.highlightKinds[7], HighlightInfo::ShownScroll);
	EXPECT_EQ(isle.highlightKinds[9], HighlightInfo::Brotherhood);
}

TEST(InfoLayout, ARowRunHoldsItsFirstAndLastRows)
{
	constexpr RowRun k_Run {.first = 3, .last = 5};
	EXPECT_FALSE(k_Run.Contains(2));
	EXPECT_TRUE(k_Run.Contains(3));
	EXPECT_TRUE(k_Run.Contains(5));
	EXPECT_FALSE(k_Run.Contains(6));
}
