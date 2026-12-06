/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>

#include <gtest/gtest.h>

#include "Temple/TempleFloorReflection.h"

using namespace openblack;
namespace floor_reflection = openblack::temple::floor_reflection;

TEST(TempleFloorReflection, TheMainRoomAndTheFivePictureRoomsReflect)
{
	constexpr std::array k_Reflecting {TempleRoom::Main,    TempleRoom::Challenge, TempleRoom::Credits,
	                                   TempleRoom::Options, TempleRoom::SaveGame,  TempleRoom::Multi};
	for (const auto room : k_Reflecting)
	{
		EXPECT_TRUE(floor_reflection::Reflects(room)) << static_cast<int>(room);
	}
}

TEST(TempleFloorReflection, TheCreaturesRoomReflectsNothing)
{
	EXPECT_FALSE(floor_reflection::Reflects(TempleRoom::CreatureCave));
	EXPECT_FALSE(floor_reflection::Reflects(TempleRoom::Unknown));
}

TEST(TempleFloorReflection, TheMainFloorCoversByItsTextureAlone)
{
	EXPECT_EQ(floor_reflection::FloorAlpha(TempleRoom::Main), 0xFF);
}

TEST(TempleFloorReflection, APictureFloorCoversAtAlpha208)
{
	constexpr std::array k_PictureRooms {TempleRoom::Challenge, TempleRoom::Credits, TempleRoom::Options, TempleRoom::SaveGame,
	                                     TempleRoom::Multi};
	for (const auto room : k_PictureRooms)
	{
		EXPECT_EQ(floor_reflection::FloorAlpha(room), 0xD0) << static_cast<int>(room);
	}
}
