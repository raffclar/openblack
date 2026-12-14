/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <glm/vec2.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/TempleExterior.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Registry.h"
#include "ECS/WorldSave.h"

using namespace openblack;
using namespace openblack::ecs;
using openblack::ecs::components::TempleExterior;

namespace
{
/// A temple that has grown and turned good for some turns, with the look of its last blend
TempleExterior GrownLook()
{
	return {
	    .alignment = 0.812f,
	    .alignmentTarget = 0.9f,
	    .size = 0.448f,
	    .sizeTarget = 0.6f,
	    .morphed = glm::vec2 {0.432f, 0.796f},
	    .drawnBuilt = 1.0f,
	    .lanternsMade = true,
	};
}
} // namespace

// The save of openblack keeps the look of each temple: its size, its alignment, their targets and the look of the last
// blend. After the load the temple has the same look, so the game continues as it would with no load.
// The game itself makes each temple small and neutral again at a load. Deviation row 322 records this difference.
TEST(TempleLookWorldSave, AnOpenblackLoadKeepsTheSizeAndTheAlignmentOfTheTemple)
{
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	Registry saved;
	const auto temple = saved.Create();
	saved.Assign<TempleExterior>(temple, GrownLook());
	const auto bytes = reflection::SaveWorld(saved.Underlying(), context);

	Registry loaded;
	ASSERT_TRUE(reflection::LoadWorld(loaded.Underlying(), context, bytes, reflection::WorldLoadMode::Exact).has_value());
	// The load forgets only the values that a save does not keep, and the look of a temple is not one of them
	world_save::ForgetUnsavedValues(loaded.Underlying());

	size_t found = 0;
	const auto expected = GrownLook();
	loaded.Each<const TempleExterior>([&](entt::entity, const TempleExterior& exterior) {
		EXPECT_EQ(exterior.size, expected.size);
		EXPECT_EQ(exterior.sizeTarget, expected.sizeTarget);
		EXPECT_EQ(exterior.alignment, expected.alignment);
		EXPECT_EQ(exterior.alignmentTarget, expected.alignmentTarget);
		ASSERT_TRUE(exterior.morphed.has_value());
		EXPECT_EQ(*exterior.morphed, *expected.morphed);
		EXPECT_EQ(exterior.lanternsMade, expected.lanternsMade);
		++found;
	});
	EXPECT_EQ(found, 1u);
	// The load gives the same world again, so a second save has the same bytes as the first
	EXPECT_EQ(reflection::SaveWorld(loaded.Underlying(), context), bytes);
}

// A temple that the land made at this turn has no blend yet, and the load keeps it with no blend
TEST(TempleLookWorldSave, AnOpenblackLoadKeepsATempleWithNoBlend)
{
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	Registry saved;
	saved.Assign<TempleExterior>(saved.Create());

	Registry loaded;
	ASSERT_TRUE(reflection::LoadWorld(loaded.Underlying(), context, reflection::SaveWorld(saved.Underlying(), context),
	                                  reflection::WorldLoadMode::Exact)
	                .has_value());
	size_t found = 0;
	loaded.Each<const TempleExterior>([&](entt::entity, const TempleExterior& exterior) {
		EXPECT_EQ(exterior.size, 0.0f);
		EXPECT_EQ(exterior.alignment, 0.5f);
		EXPECT_FALSE(exterior.morphed.has_value());
		++found;
	});
	EXPECT_EQ(found, 1u);
}
