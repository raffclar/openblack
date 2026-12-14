/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CameraBookmarkSystem.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::components;
using openblack::ecs::systems::CameraBookmarkSystem;

namespace
{

class CameraBookmarkSystemTest: public ::testing::Test
{
protected:
	void SetUp() override { Locator::entitiesRegistry::emplace<ecs::Registry>(); }
	void TearDown() override { Locator::entitiesRegistry::reset(); }

	/// An animal whose walk took its map position to x and z, while its body stays at another place
	static entt::entity AnimalWalkedTo(glm::vec3 bodyAt, float x, float z)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto animal = registry.Create();
		registry.Assign<Transform>(animal,
		                           Transform {.position = bodyAt, .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)});
		auto& data = registry.Assign<Animal>(animal);
		data.position = bodyAt;
		data.height = 0.0f;
		data.move.position = {map_coords::ToFixed(x), map_coords::ToFixed(z)};
		data.move.goal = data.move.position;
		return animal;
	}
};

} // namespace

// A bookmark on a thing keeps the map position of the thing, not the place of its body
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CameraBookmarkSystemTest, ABookmarkOnAThingStartsAtTheMapPositionOfTheThing)
{
	const auto animal = AnimalWalkedTo({130.0f, 0.0f, 100.0f}, 100.0f, 100.0f);
	CameraBookmarkSystem bookmarks;
	bookmarks.SetBookmark(0, {130.0f, 0.0f, 100.0f}, animal, {100.0f, 50.0f, 60.0f});
	const auto slot = bookmarks.GetPlayerBookmarks().slots.at(0);
	ASSERT_TRUE(slot.set);
	EXPECT_EQ(slot.thing, animal);
	EXPECT_NEAR(slot.point.x, 100.0f, 0.001f);
	EXPECT_NEAR(slot.point.z, 100.0f, 0.001f);
	// The camera offset starts from the map position
	EXPECT_NEAR(slot.cameraOffset.x, 0.0f, 0.001f);
	EXPECT_NEAR(slot.cameraOffset.z, -40.0f, 0.001f);
}

// Each turn a bookmark on a thing goes to the map position of the thing
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CameraBookmarkSystemTest, EachTurnABookmarkOnAThingGoesToTheMapPositionOfTheThing)
{
	const auto animal = AnimalWalkedTo({100.0f, 0.0f, 100.0f}, 100.0f, 100.0f);
	CameraBookmarkSystem bookmarks;
	bookmarks.SetBookmark(2, {100.0f, 0.0f, 100.0f}, animal, {100.0f, 50.0f, 60.0f});
	// The walk moves the map position. The body stays at the place of the last turn end.
	auto& move = Locator::entitiesRegistry::value().Get<Animal>(animal).move;
	move.position = {map_coords::ToFixed(110.0f), map_coords::ToFixed(120.0f)};
	bookmarks.ProcessTurn();
	const auto slot = bookmarks.GetPlayerBookmarks().slots.at(2);
	EXPECT_NEAR(slot.point.x, 110.0f, 0.001f);
	EXPECT_NEAR(slot.point.z, 120.0f, 0.001f);
}

// Shift and a number key with no bookmark stops the follow of another bookmark
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CameraBookmarkSystemTest, ShiftAndAKeyWithNoBookmarkStopsTheFollow)
{
	const auto animal = AnimalWalkedTo({100.0f, 0.0f, 100.0f}, 100.0f, 100.0f);
	CameraBookmarkSystem bookmarks;
	bookmarks.SetBookmark(1, {100.0f, 0.0f, 100.0f}, animal, {100.0f, 50.0f, 60.0f});
	bookmarks.ToggleFollow(1);
	ASSERT_EQ(bookmarks.GetFollowed(), std::optional(size_t {1}));
	ASSERT_FALSE(bookmarks.IsSet(4));
	bookmarks.ToggleFollow(4);
	EXPECT_FALSE(bookmarks.GetFollowed().has_value());
	EXPECT_FALSE(bookmarks.IsSet(4));
}
