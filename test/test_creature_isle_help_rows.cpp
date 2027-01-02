/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>
#include <cstring>

#include <array>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "Animals/ScriptDolphin.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/ScriptDolphin.h"
#include "ECS/Components/WaterCannon.h"
#include "ECS/HelpQueryFacts.h"
#include "ECS/Registry.h"
#include "ECS/WorldObjects.h"
#include "Enums.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "InfoLayout.h"
#include "Locator.h"
#include "Parsers/InfoFile.h"
#include "Physics/WaterCannonRules.h"

// The test takes offsetof of a table, which is not standard layout: compilers that warn of it allow it
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

using namespace openblack;
using namespace openblack::ecs::components;

namespace
{

/// The offset of a row of a table in a block of the layout
size_t RowOffset(const info::FileLayout& layout, info::Table table, size_t row)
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

/// The help texts of the info file of Creature Isle for the dolphin and the water cannon
constexpr uint32_t k_DolphinText = 8741;
constexpr uint32_t k_CannonText = 8754;
/// The help texts of the special crop and of a field with a fence, and the rows of the crop field types that have them
constexpr uint32_t k_SpecialCropText = 8733;
constexpr uint32_t k_FencedFieldText = 2856;
constexpr size_t k_SpecialCropRow = 6;
/// The help text and the heat capacity of the sunflower, and its row of the flowers table
constexpr uint32_t k_SunflowerText = 6022;
constexpr float k_SunflowerCapacity = 50.0f;
constexpr size_t k_SunflowerRow = 2;
/// The heat capacity of the ballista, and its row of the animated static table
constexpr float k_BallistaCapacity = 50000.0f;
constexpr size_t k_BallistaRow = 16;
/// The texts of the two miracle globes that Creature Isle adds, and the row of the first of them
constexpr std::array<uint32_t, 2> k_NewSeedTexts {9001, 9002};
constexpr size_t k_FirstNewSeed = 30;

class CreatureIsleHelpRows: public ::testing::Test
{
protected:
	void SetUp() override
	{
		const auto& layout = info::LayoutOf(edition::Edition::CreatureIsle);
		std::vector<uint8_t> block(layout.BlockSize());
		Write(block, RowOffset(layout, info::Table::MobileObject, animals::script_dolphin::k_InfoRow), k_DolphinText);
		Write(block, RowOffset(layout, info::Table::MobileStatic, water_cannon::k_CannonRow), k_CannonText);
		Write(block, RowOffset(layout, info::Table::FieldType, k_SpecialCropRow), k_SpecialCropText);
		Write(block, RowOffset(layout, info::Table::FieldType, static_cast<size_t>(FieldTypeInfo::WheatWithFence)),
		      k_FencedFieldText);
		Write(block, RowOffset(layout, info::Table::Flowers, k_SunflowerRow), k_SunflowerText);
		WriteCapacity(block, RowOffset(layout, info::Table::Flowers, k_SunflowerRow), k_SunflowerCapacity);
		WriteCapacity(block, RowOffset(layout, info::Table::AnimatedStatic, k_BallistaRow), k_BallistaCapacity);
		for (size_t i = 0; i < k_NewSeedTexts.size(); ++i)
		{
			Write(block, RowOffset(layout, info::Table::SpellSeed, k_FirstNewSeed + i), k_NewSeedTexts.at(i));
		}
		auto data = InfoFile::ReadBlock(block, layout);
		ASSERT_TRUE(data.has_value());
		Locator::infoConstants::emplace(*data->constants);
		Locator::infoExtras::emplace(*data->extras);
		Locator::entitiesRegistry::emplace<ecs::Registry>();
	}

	void TearDown() override
	{
		Locator::infoExtras::reset();
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	/// Write the first and the last help text of the row at the offset
	static void Write(std::vector<uint8_t>& block, size_t row, uint32_t text)
	{
		std::memcpy(block.data() + row + offsetof(GObjectInfo, helpStartEnum), &text, sizeof(text));
		std::memcpy(block.data() + row + offsetof(GObjectInfo, helpEndEnum), &text, sizeof(text));
	}

	/// Write the heat capacity of the row at the offset
	static void WriteCapacity(std::vector<uint8_t>& block, size_t row, float capacity)
	{
		std::memcpy(block.data() + row + offsetof(GObjectInfo, heatCapacity), &capacity, sizeof(capacity));
	}

	template <typename Component>
	static entt::entity Made()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<Component>(entity);
		return entity;
	}
};

} // namespace

TEST_F(CreatureIsleHelpRows, ADolphinOfAScriptAnswersTheHelpWithTheDolphinRow)
{
	const auto* row = ecs::world_objects::HelpInfoOf(Made<ScriptDolphin>());
	ASSERT_NE(row, nullptr);
	EXPECT_EQ(static_cast<uint32_t>(row->helpStartEnum), k_DolphinText);
	EXPECT_EQ(static_cast<uint32_t>(row->helpEndEnum), k_DolphinText);
}

TEST_F(CreatureIsleHelpRows, TheBaseAndTheBarrelOfAWaterCannonAnswerWithTheCannonRow)
{
	for (const auto thing : {Made<WaterCannon>(), Made<WaterCannonBarrel>()})
	{
		const auto* row = ecs::world_objects::HelpInfoOf(thing);
		ASSERT_NE(row, nullptr);
		EXPECT_EQ(static_cast<uint32_t>(row->helpStartEnum), k_CannonText);
	}
}

TEST_F(CreatureIsleHelpRows, AFieldAnswersWithTheRowOfItsCropFieldType)
{
	for (const auto& [type, text] : {std::pair {static_cast<FieldTypeInfo>(k_SpecialCropRow), k_SpecialCropText},
	                                 std::pair {FieldTypeInfo::WheatWithFence, k_FencedFieldText}})
	{
		const auto field = Made<Field>();
		Locator::entitiesRegistry::value().Get<Field>(field).type = type;
		const auto* row = ecs::world_objects::HelpInfoOf(field);
		ASSERT_NE(row, nullptr);
		EXPECT_EQ(static_cast<uint32_t>(row->helpStartEnum), text);
		EXPECT_EQ(static_cast<uint32_t>(row->helpEndEnum), text);
	}
}

TEST_F(CreatureIsleHelpRows, AFieldOfTheBaseGameHasNoRowOfItsOwnForTheHelp)
{
	Locator::infoExtras::reset();
	EXPECT_EQ(ecs::world_objects::HelpInfoOf(Made<Field>()), nullptr);
}

TEST_F(CreatureIsleHelpRows, OnlyTheHelpReadsTheseRows)
{
	EXPECT_EQ(ecs::world_objects::InfoOf(Made<ScriptDolphin>()), nullptr);
	EXPECT_EQ(ecs::world_objects::InfoOf(Made<WaterCannon>()), nullptr);
}

TEST_F(CreatureIsleHelpRows, ASunflowerTakesHeatByItsOwnRowAndHasTheTextOfTheRow)
{
	const auto sunflower = Made<Flowers>();
	Locator::entitiesRegistry::value().Get<Flowers>(sunflower).type = static_cast<FlowersInfo>(k_SunflowerRow);
	const auto* row = ecs::world_objects::EffectInfoOf(sunflower);
	ASSERT_NE(row, nullptr);
	EXPECT_FLOAT_EQ(row->heatCapacity, k_SunflowerCapacity);
	EXPECT_EQ(ecs::help_query_facts::TextsOf(sunflower, {}).first, k_SunflowerText);
	// The base game has no such row
	Locator::infoExtras::reset();
	EXPECT_EQ(ecs::world_objects::EffectInfoOf(sunflower), nullptr);
}

TEST_F(CreatureIsleHelpRows, ABallistaTakesHeatByItsOwnRow)
{
	const auto ballista = Made<AnimatedStatic>();
	Locator::entitiesRegistry::value().Get<AnimatedStatic>(ballista).type = static_cast<AnimatedStaticInfo>(k_BallistaRow);
	const auto* row = ecs::world_objects::InfoOf(ballista);
	ASSERT_NE(row, nullptr);
	EXPECT_FLOAT_EQ(row->heatCapacity, k_BallistaCapacity);
	Locator::infoExtras::reset();
	EXPECT_EQ(ecs::world_objects::InfoOf(ballista), nullptr);
}

TEST_F(CreatureIsleHelpRows, TheNewMiracleGlobesHaveTheTextsOfTheirRows)
{
	for (size_t i = 0; i < k_NewSeedTexts.size(); ++i)
	{
		const auto globe = Made<OneOffSpellSeed>();
		Locator::entitiesRegistry::value().Get<OneOffSpellSeed>(globe).seedType =
		    static_cast<SpellSeedType>(k_FirstNewSeed + i);
		const auto texts = ecs::help_query_facts::TextsOf(globe, {});
		EXPECT_EQ(texts.first, k_NewSeedTexts.at(i));
		EXPECT_EQ(texts.last, k_NewSeedTexts.at(i));
	}
}
