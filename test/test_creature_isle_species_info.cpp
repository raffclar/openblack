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

#include <bit>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/Components/Creature.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/MagicLiving.h"
#include "Enums.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "InfoLayout.h"
#include "Locator.h"
#include "Parsers/InfoFile.h"

// The test takes offsetof of a table, which is not standard layout: compilers that warn of it allow it
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

using namespace openblack;
using namespace openblack::ecs;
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

class CreatureIsleSpeciesInfo: public ::testing::Test
{
protected:
	void TearDown() override
	{
		Locator::infoExtras::reset();
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	/// Read an empty info block of the edition, with a combustion temperature of 200 in the first row after the rows of
	/// the info struct, and give the tables to the locator
	void Load(edition::Edition edition)
	{
		const auto& layout = info::LayoutOf(edition);
		std::vector<uint8_t> block(layout.BlockSize());
		const auto offset =
		    RowOffset(layout, info::Table::Creature, k_FirstExtraRow) + offsetof(GObjectInfo, combustionTemperature);
		if (offset + sizeof(uint32_t) <= block.size())
		{
			const auto word = std::bit_cast<uint32_t>(200.0f);
			std::memcpy(block.data() + offset, &word, sizeof(word));
		}
		auto data = InfoFile::ReadBlock(block, layout);
		ASSERT_TRUE(data.has_value());
		Locator::infoConstants::emplace(*data->constants);
		Locator::infoExtras::emplace(*data->extras);
		Locator::entitiesRegistry::emplace<Registry>();
	}

	entt::entity CreatureOf(CreatureType species)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<Creature>(entity).species = species;
		return entity;
	}

	static constexpr size_t k_FirstExtraRow = 17;
};

} // namespace

TEST_F(CreatureIsleSpeciesInfo, TheChickenAndTheCrocodileHaveTheRowsOfTheirSpeciesForMagic)
{
	Load(edition::Edition::CreatureIsle);
	const auto* chicken = systems::magic_living::InfoOf(CreatureOf(CreatureType::Chicken));
	ASSERT_NE(chicken, nullptr);
	EXPECT_EQ(chicken->combustionTemperature, 200.0f);
	EXPECT_NE(systems::magic_living::InfoOf(CreatureOf(CreatureType::Crocodile)), nullptr);
}

TEST_F(CreatureIsleSpeciesInfo, TheBaseGameHasNoRowForTheChicken)
{
	Load(edition::Edition::Base);
	EXPECT_EQ(systems::magic_living::InfoOf(CreatureOf(CreatureType::Chicken)), nullptr);
	EXPECT_NE(systems::magic_living::InfoOf(CreatureOf(CreatureType::Cow)), nullptr);
}

TEST_F(CreatureIsleSpeciesInfo, TheLoadedCreatureTableHasTheRowsOfTheChickenAndTheCrocodile)
{
	Load(edition::Edition::CreatureIsle);
	const auto* chicken = LoadedCreatureRow(k_FirstExtraRow);
	ASSERT_NE(chicken, nullptr);
	EXPECT_EQ(chicken->combustionTemperature, 200.0f);
	EXPECT_NE(LoadedCreatureRow(k_FirstExtraRow + 1), nullptr);
	EXPECT_EQ(LoadedCreatureRow(k_FirstExtraRow + 2), nullptr);
}

TEST_F(CreatureIsleSpeciesInfo, TheLoadedCreatureTableOfTheBaseGameEndsAfterItsRows)
{
	Load(edition::Edition::Base);
	EXPECT_EQ(LoadedCreatureRow(0), &Locator::infoConstants::value().creature.at(0));
	EXPECT_EQ(LoadedCreatureRow(k_FirstExtraRow), nullptr);
}
