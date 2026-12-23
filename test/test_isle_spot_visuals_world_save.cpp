/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <vector>

#include <entt/entity/registry.hpp>
#include <entt/meta/context.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/GlowRings.h"
#include "ECS/Components/TrackRibbon.h"
#include "ECS/Components/Transform.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Registry.h"

using namespace openblack;
using namespace openblack::ecs;

// In Creature Isle, the original game saves the rising rings and the rope of a race track with the game. A load gives
// each of them back with its place and its look.
TEST(IsleSpotVisualsWorldSave, ALoadGivesTheRingsAndTheTrackBandBack)
{
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	Registry saved;
	const auto glow = saved.Create();
	saved.Assign<components::Transform>(glow, glm::vec3(100.0f, 5.0f, 200.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	saved.Assign<components::GlowRings>(
	    glow, components::GlowRings {.riseHeight = 12.0f, .ringSize = 4.0f, .count = 6, .colour = 0x8040C020u});
	const auto band = saved.Create();
	saved.Assign<components::Transform>(band, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	saved.Assign<components::TrackRibbon>(
	    band, components::TrackRibbon {.points = {{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}, {7.0f, 8.0f, 9.0f}}, .width = 2.5f});
	const auto bytes = reflection::SaveWorld(saved.Underlying(), context);

	Registry loaded;
	ASSERT_TRUE(reflection::LoadWorld(loaded.Underlying(), context, bytes, reflection::WorldLoadMode::Exact).has_value());
	size_t glows = 0;
	loaded.Each<const components::GlowRings, const components::Transform>(
	    [&](entt::entity /*entity*/, const components::GlowRings& rings, const components::Transform& transform) {
		    ++glows;
		    EXPECT_EQ(transform.position, glm::vec3(100.0f, 5.0f, 200.0f));
		    EXPECT_EQ(rings.riseHeight, 12.0f);
		    EXPECT_EQ(rings.ringSize, 4.0f);
		    EXPECT_EQ(rings.count, 6);
		    EXPECT_EQ(rings.colour, 0x8040C020u);
	    });
	EXPECT_EQ(glows, 1u);
	size_t bands = 0;
	loaded.Each<const components::TrackRibbon>([&](entt::entity /*entity*/, const components::TrackRibbon& ribbon) {
		++bands;
		ASSERT_EQ(ribbon.points.size(), 3u);
		EXPECT_EQ(ribbon.points[1], glm::vec3(4.0f, 5.0f, 6.0f));
		EXPECT_EQ(ribbon.width, 2.5f);
	});
	EXPECT_EQ(bands, 1u);
}
