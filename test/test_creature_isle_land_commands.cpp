/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>
#include <cstring>

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "Common/Edition.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "InfoLayout.h"
#include "LHScriptX/FeatureScriptCommands.h"
#include "LHScriptX/Script.h"
#include "Parsers/InfoFile.h"

using namespace openblack;
using namespace openblack::info;
using openblack::edition::Edition;
using openblack::lhscriptx::FeatureScriptCommands;
using openblack::lhscriptx::ParameterType;

namespace
{
/// A made-up land script with the two commands that only Creature Isle has, between two commands of the base game
constexpr const char* k_IsleLand = "VERSION(2.3)\n"
                                   "CREATE_BASE_WITH_ANGLE(\"10.00,20.00\", 85, -1.570796)\n"
                                   "CREATE_CREATURE_ISLES_BUILDING(\"30.00,40.00\", \"Creature Dojo\", -4046, 759)\n"
                                   "SET_LAND_NUMBER(1)\n";

[[nodiscard]] std::vector<ParameterType> TypesOf(const lhscriptx::ScriptCommandSignature& signature)
{
	std::vector<ParameterType> types;
	for (const auto type : signature.parameters)
	{
		if (type == ParameterType::None)
		{
			break;
		}
		types.push_back(type);
	}
	return types;
}

/// Puts a name in the place of the name of an object row
void PutName(std::span<uint8_t> row, std::string_view name)
{
	std::ranges::copy(name, reinterpret_cast<char*>(row.data() + offsetof(GObjectInfo, debugString)));
}
} // namespace

TEST(CreatureIsleLandCommands, TheBaseGameDoesNotKnowTheCommandsOfCreatureIsle)
{
	EXPECT_EQ(FeatureScriptCommands::Find("CREATE_BASE_WITH_ANGLE", Edition::Base), nullptr);
	EXPECT_EQ(FeatureScriptCommands::Find("CREATE_CREATURE_ISLES_BUILDING", Edition::Base), nullptr);
	EXPECT_EQ(FeatureScriptCommands::Find("SET_A_TOWNS_INFLUENCE_MULTIPLIER", Edition::Base), nullptr);
	EXPECT_NE(FeatureScriptCommands::Find("CREATE_BASE", Edition::Base), nullptr);

	// A land script of the base game passes over the two lines
	const auto read = lhscriptx::Script::Read(k_IsleLand, Edition::Base);
	ASSERT_FALSE(read.error.has_value());
	ASSERT_EQ(read.commands.size(), 2u);
	EXPECT_EQ(read.commands[0].name, "VERSION");
	EXPECT_EQ(read.commands[1].name, "SET_LAND_NUMBER");
}

TEST(CreatureIsleLandCommands, CreatureIsleKnowsTheCommandsWithTheirArguments)
{
	// The command table of the original Creature Isle gives the kinds "ANF" and "ALNN"
	const auto* base = FeatureScriptCommands::Find("CREATE_BASE_WITH_ANGLE", Edition::CreatureIsle);
	ASSERT_NE(base, nullptr);
	EXPECT_EQ(TypesOf(*base), (std::vector {ParameterType::Vector, ParameterType::Number, ParameterType::Float}));
	const auto* building = FeatureScriptCommands::Find("CREATE_CREATURE_ISLES_BUILDING", Edition::CreatureIsle);
	ASSERT_NE(building, nullptr);
	EXPECT_EQ(TypesOf(*building),
	          (std::vector {ParameterType::Vector, ParameterType::String, ParameterType::Number, ParameterType::Number}));
	// The kinds "NF": the number of a town and its multiplier
	const auto* multiplier = FeatureScriptCommands::Find("SET_A_TOWNS_INFLUENCE_MULTIPLIER", Edition::CreatureIsle);
	ASSERT_NE(multiplier, nullptr);
	EXPECT_EQ(TypesOf(*multiplier), (std::vector {ParameterType::Number, ParameterType::Float}));
	// The commands of the base game stay the same
	EXPECT_EQ(FeatureScriptCommands::Find("CREATE_BASE", Edition::CreatureIsle),
	          FeatureScriptCommands::Find("CREATE_BASE", Edition::Base));

	const auto read = lhscriptx::Script::Read(k_IsleLand, Edition::CreatureIsle);
	ASSERT_FALSE(read.error.has_value());
	ASSERT_EQ(read.commands.size(), 4u);
	EXPECT_EQ(read.commands[1].name, "CREATE_BASE_WITH_ANGLE");
	ASSERT_EQ(read.commands[1].arguments.size(), 3u);
	// The angle of a base is in radians, as the text gives it. A building has thousandths, as the other commands.
	EXPECT_EQ(read.commands[1].arguments[2].Text(), "-1.570796");
	EXPECT_EQ(read.commands[2].name, "CREATE_CREATURE_ISLES_BUILDING");
	ASSERT_EQ(read.commands[2].arguments.size(), 4u);
	EXPECT_EQ(read.commands[2].arguments[1].Text(), "Creature Dojo");
	EXPECT_EQ(read.commands[2].arguments[3].Text(), "759");
}

TEST(CreatureIsleLandCommands, TooFewArgumentsStopTheRead)
{
	const auto read = lhscriptx::Script::Read("CREATE_BASE_WITH_ANGLE(\"1.0,2.0\", 85)\nVERSION(2.3)\n", Edition::CreatureIsle);
	ASSERT_TRUE(read.error.has_value());
	EXPECT_TRUE(read.commands.empty());
}

TEST(CreatureIsleLandCommands, TheNameFindsAnExtraRowInAnyLetterCase)
{
	// One row goes to the info struct and two rows go to the extras. Each row is an object row.
	static constexpr std::array k_Tables = {
	    TableLayout {.table = Table::Feature,
	                 .name = "features",
	                 .viewOffset = 0,
	                 .rowSize = sizeof(GObjectInfo),
	                 .viewRows = 1,
	                 .rows = 3,
	                 .columns = {},
	                 .columnCount = 0},
	};
	static constexpr FileLayout k_Layout {
	    .name = "a small file", .tables = k_Tables, .hasInfoIds = false, .takesVersion100 = false};

	std::vector<uint8_t> block(k_Layout.BlockSize());
	const auto rowAt = [&block](size_t row) {
		return std::span(block).subspan(row * sizeof(GObjectInfo), sizeof(GObjectInfo));
	};
	PutName(rowAt(0), "Base Row");
	PutName(rowAt(1), "Creature Dojo");
	PutName(rowAt(2), "Creature Race Pillar");

	const auto data = InfoFile::ReadBlock(block, k_Layout);
	ASSERT_TRUE(data.has_value());
	const auto& extras = *data->extras;
	EXPECT_EQ(extras.FindExtraRow(Table::Feature, "creature race PILLAR"), 1u);
	EXPECT_EQ(extras.FindExtraRow(Table::Feature, "Creature Dojo"), 0u);
	// The rows of the info struct are not extra rows, and a part of a name is not the name
	EXPECT_FALSE(extras.FindExtraRow(Table::Feature, "Base Row").has_value());
	EXPECT_FALSE(extras.FindExtraRow(Table::Feature, "Creature").has_value());
	EXPECT_FALSE(extras.FindExtraRow(Table::MobileStatic, "Creature Dojo").has_value());
}

TEST(CreatureIsleLandCommands, ARowNumberReachesTheExtraRowsAfterTheStruct)
{
	struct Row
	{
		uint32_t value;
	};
	static constexpr std::array k_Tables = {
	    TableLayout {.table = Table::MobileStatic,
	                 .name = "movable",
	                 .viewOffset = 0,
	                 .rowSize = sizeof(Row),
	                 .viewRows = 2,
	                 .rows = 4,
	                 .columns = {},
	                 .columnCount = 0},
	};
	static constexpr FileLayout k_Layout {
	    .name = "a small file", .tables = k_Tables, .hasInfoIds = false, .takesVersion100 = false};
	std::vector<uint8_t> block(k_Layout.BlockSize());
	for (uint32_t row = 0; row < 4; ++row)
	{
		const uint32_t value = 100 + row;
		std::memcpy(block.data() + row * sizeof(Row), &value, sizeof(value));
	}
	const auto data = InfoFile::ReadBlock(block, k_Layout);
	ASSERT_TRUE(data.has_value());

	const std::array<Row, 2> structRows {Row {100}, Row {101}};
	const auto& extras = *data->extras;
	EXPECT_EQ(RowOf(structRows, extras, Table::MobileStatic, 1)->value, 101u);
	EXPECT_EQ(RowOf(structRows, extras, Table::MobileStatic, 2)->value, 102u);
	EXPECT_EQ(RowOf(structRows, extras, Table::MobileStatic, 3)->value, 103u);
	EXPECT_FALSE(RowOf(structRows, extras, Table::MobileStatic, 4).has_value());
	EXPECT_FALSE(RowOf(structRows, extras, Table::Feature, 2).has_value());
}
