/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <entt/meta/context.hpp>
#include <gtest/gtest.h>

#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Registry.h"
#include "Temple/TempleRoomSave.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "3D/Implementations/TempleInterior.h"

using namespace openblack;

namespace
{

/// Gives the temple the state of a game where the player already saw the main room, as the load of a save does
void OpenRooms(TempleInterior& temple)
{
	const entt::meta_ctx context;
	const ecs::reflection::EntityRemap remap;
	ecs::reflection::BinaryWriter out(context);
	ecs::reflection::Save(out, false);
	temple::SaveRooms(out, {.roomsOpened = true});
	ecs::reflection::BinaryReader in(context, out.Bytes(), remap);
	ASSERT_TRUE(temple.LoadState(in));
	ASSERT_TRUE(temple.IsRoomAvailable(TempleRoom::SaveGame));
}

} // namespace

TEST(TempleNewLand, ANewTempleStartsWithItsRoomsClosed)
{
	TempleInterior temple;
	OpenRooms(temple);
	temple.CloseForNewLand(true);
	EXPECT_FALSE(temple.IsRoomAvailable(TempleRoom::SaveGame));
}

TEST(TempleNewLand, TheNextLandOfAGameKeepsTheRoomsOpen)
{
	TempleInterior temple;
	OpenRooms(temple);
	temple.CloseForNewLand(false);
	EXPECT_TRUE(temple.IsRoomAvailable(TempleRoom::SaveGame));
}
