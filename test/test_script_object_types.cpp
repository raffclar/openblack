/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <gtest/gtest.h>

#include "ScriptHeaders/ScriptObjectTypes.h"

namespace object_types = openblack::script::object_types;
using openblack::edition::Edition;
using openblack::script::ObjectType;
using Search = object_types::Search;

namespace
{
constexpr int32_t Number(ObjectType type)
{
	return static_cast<int32_t>(type);
}
} // namespace

TEST(ScriptObjectTypes, EachEditionHasItsOwnTable)
{
	EXPECT_EQ(object_types::TableOf(Edition::Base), object_types::k_BaseTable);
	EXPECT_EQ(object_types::TableOf(Edition::CreatureIsle), object_types::k_IsleTable);
}

TEST(ScriptObjectTypes, TheBaseGameMakesTypesUpToTheAnimatedStatic)
{
	const auto& table = object_types::k_BaseTable;
	EXPECT_FALSE(object_types::IsCreatable(table, 0));
	EXPECT_TRUE(object_types::IsCreatable(table, Number(ObjectType::Marker)));
	EXPECT_TRUE(object_types::IsCreatable(table, Number(ObjectType::AnimatedStatic)));
	EXPECT_FALSE(object_types::IsCreatable(table, Number(ObjectType::SpecialField)));
	EXPECT_FALSE(object_types::IsCreatable(table, Number(ObjectType::DumbCreature)));
	EXPECT_FALSE(object_types::IsCreatable(table, -1));
}

TEST(ScriptObjectTypes, CreatureIsleMakesTypesUpToTheFemaleCreature)
{
	const auto& table = object_types::k_IsleTable;
	EXPECT_EQ(Number(ObjectType::DumbCreature), 47);
	EXPECT_EQ(Number(ObjectType::Flowers), 48);
	EXPECT_EQ(Number(ObjectType::FemaleCreature), 49);
	EXPECT_FALSE(object_types::IsCreatable(table, 0));
	EXPECT_TRUE(object_types::IsCreatable(table, Number(ObjectType::DumbCreature)));
	EXPECT_TRUE(object_types::IsCreatable(table, Number(ObjectType::FemaleCreature)));
	EXPECT_FALSE(object_types::IsCreatable(table, 50));
}

TEST(ScriptObjectTypes, TheSearchesOfTheBaseGame)
{
	const auto& table = object_types::k_BaseTable;
	EXPECT_EQ(object_types::SearchOf(table, 0), std::nullopt);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Marker)), Search::None);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Abode)), Search::Map);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Dance)), Search::None);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Flock)), Search::None);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Creature)), Search::Creature);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::InfluenceRing)), Search::None);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::WeatherThing)), Search::None);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Store)), Search::Map);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::AnimatedStatic)), Search::Map);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::SpecialField)), std::nullopt);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::CreatureIsleBuilding)), std::nullopt);
}

TEST(ScriptObjectTypes, TheSearchesOfCreatureIsle)
{
	const auto& table = object_types::k_IsleTable;
	// The types of the base game are found as in the base game
	for (int32_t type = 0; type <= Number(ObjectType::AnimatedStatic); ++type)
	{
		EXPECT_EQ(object_types::SearchOf(table, type), object_types::SearchOf(object_types::k_BaseTable, type)) << type;
	}
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::SpecialField)), Search::Map);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::CreatureIsleBuilding)), Search::Map);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::DumbCreature)), Search::Map);
	// The original Creature Isle looks through the creatures for a cannon and for flowers
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Cannon)), Search::Creature);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::Flowers)), Search::Creature);
	EXPECT_EQ(object_types::SearchOf(table, Number(ObjectType::FemaleCreature)), Search::None);
	EXPECT_EQ(object_types::SearchOf(table, 50), std::nullopt);
}

TEST(ScriptObjectTypes, OnlyCreatureIsleMakesABuildingOfTheAbodeType)
{
	// The base game accepts the type, but gives the error "Invalid create type" and makes nothing
	EXPECT_TRUE(object_types::IsCreatable(object_types::k_BaseTable, Number(ObjectType::Abode)));
	EXPECT_FALSE(object_types::k_BaseTable.makesAbode);
	EXPECT_TRUE(object_types::IsCreatable(object_types::k_IsleTable, Number(ObjectType::Abode)));
	EXPECT_TRUE(object_types::k_IsleTable.makesAbode);
}

TEST(ScriptObjectTypes, OnlyCreatureIsleMakesAField)
{
	// The base game accepts the type, but has no way to make a field, so CREATE makes nothing
	EXPECT_TRUE(object_types::IsCreatable(object_types::k_BaseTable, Number(ObjectType::Field)));
	EXPECT_FALSE(object_types::k_BaseTable.makesField);
	EXPECT_TRUE(object_types::IsCreatable(object_types::k_IsleTable, Number(ObjectType::Field)));
	EXPECT_TRUE(object_types::k_IsleTable.makesField);
}
