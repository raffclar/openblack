/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The camera of a saved game: a save never keeps a point that is not made of numbers, and the load of an older save with
// such a point gives the player a camera that works.

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <limits>
#include <memory>
#include <optional>
#include <vector>

#include <WorldFile.h>
#include <entt/meta/context.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Camera/Camera.h"
#include "Camera/SavedCamera.h"
#include "Camera/ScriptCameraModel.h"
#include "Camera/StartCamera.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/OwnTemple.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CameraBookmarkSystem.h"
#include "ECS/WorldSave.h"
#include "Locator.h"
#include "scenarios/Mock.h"

using namespace openblack;
using ecs::world_save::LoadKind;

namespace
{
constexpr float k_NaN = std::numeric_limits<float>::quiet_NaN();
constexpr float k_NoEnd = std::numeric_limits<float>::infinity();
constexpr glm::vec3 k_Eye {1731.7f, 122.5f, 1771.7f};
constexpr glm::vec3 k_LookedAt {1800.0f, 20.0f, 1800.0f};
constexpr glm::vec3 k_Temple {2500.0f, 0.0f, 2600.0f};
constexpr glm::vec3 k_Creature {900.0f, 0.0f, 950.0f};

class SavedCamera: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The load writes to the log of the game
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_mt>("game");
		}
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::terrainSystem::emplace<MockTerrain>();
		Locator::camera::emplace();
		auto& registry = Locator::entitiesRegistry::value();
		registry.Assign<ecs::components::Player>(registry.Create(), PlayerNames::PLAYER_ONE);
	}
	void TearDown() override
	{
		Locator::camera::reset();
		Locator::terrainSystem::reset();
		Locator::entitiesRegistry::reset();
	}

	static void AddTemple()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto temple = registry.Create();
		registry.Assign<ecs::components::Temple>(temple).owner = PlayerNames::PLAYER_ONE;
		registry.Assign<ecs::components::Transform>(temple, k_Temple, glm::mat3(1.0f), glm::vec3(1.0f));
		ecs::own_temple::Link(registry, temple, PlayerNames::PLAYER_ONE);
	}

	static void AddCreature()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<ecs::components::Creature>(creature).owner = PlayerNames::PLAYER_ONE;
		registry.Assign<ecs::components::Transform>(creature, k_Creature, glm::mat3(1.0f), glm::vec3(1.0f));
	}

	/// The running state of a save with this camera
	static void Load(const glm::vec3& eye, const glm::vec3& focus)
	{
		const entt::meta_ctx reflection;
		ecs::reflection::BinaryWriter out(reflection);
		ecs::reflection::Save(out, eye);
		ecs::reflection::Save(out, focus);
		gamesave::WorldFile world;
		world.chunks.push_back({.tag = gamesave::k_CameraTag, .bytes = std::move(out.Bytes())});
		EXPECT_TRUE(ecs::world_save::LoadRunningState(reflection, world, 0, LoadKind::SavedGame));
	}

	static void ExpectOver(const glm::vec3& place)
	{
		const auto& camera = Locator::camera::value();
		EXPECT_EQ(camera.GetFocus(), place);
		EXPECT_EQ(camera.GetOrigin(), start_camera::OriginOver(place));
	}
};
} // namespace

TEST_F(SavedCamera, AGoodCameraLoadsAsTheSaveKeepsIt)
{
	AddTemple();
	Load(k_Eye, k_LookedAt);
	EXPECT_EQ(Locator::camera::value().GetOrigin(), k_Eye);
	EXPECT_EQ(Locator::camera::value().GetFocus(), k_LookedAt);
}

TEST_F(SavedCamera, ASaveWithABrokenPointLoadsWithTheCameraOverTheTemple)
{
	AddTemple();
	AddCreature();
	// The two saves of the fault: only the point that the camera looks at is broken, and then also the eye
	Load(k_Eye, glm::vec3(k_NaN));
	ExpectOver(k_Temple);
	Load(glm::vec3(k_NaN), glm::vec3(k_NaN));
	ExpectOver(k_Temple);
	Load({k_Eye.x, k_NoEnd, k_Eye.z}, k_LookedAt);
	ExpectOver(k_Temple);
}

TEST_F(SavedCamera, WithoutATempleTheCameraGoesOverTheCreature)
{
	AddCreature();
	Load(k_Eye, {k_LookedAt.x, k_NaN, k_LookedAt.z});
	ExpectOver(k_Creature);
}

TEST_F(SavedCamera, ASaveKeepsTheLastCorrectPointForABrokenPoint)
{
	const camera_drawn::Pose lastCorrect {.eye = {1.0f, 2.0f, 3.0f}, .focus = {4.0f, 5.0f, 6.0f}};
	const auto good = ecs::world_save::CameraToSave(std::nullopt, {.origin = k_Eye, .focus = k_LookedAt}, lastCorrect);
	EXPECT_EQ(good.origin, k_Eye);
	EXPECT_EQ(good.focus, k_LookedAt);
	const auto noFocus = ecs::world_save::CameraToSave(std::nullopt, {.origin = k_Eye, .focus = glm::vec3(k_NaN)}, lastCorrect);
	EXPECT_EQ(noFocus.origin, k_Eye);
	EXPECT_EQ(noFocus.focus, lastCorrect.focus);
	// The camera that the player left outside the temple follows the same rule
	const auto outside = ecs::world_save::CameraToSave(OutsideCamera {.origin = glm::vec3(k_NaN), .focus = glm::vec3(k_NoEnd)},
	                                                   {.origin = k_Eye, .focus = k_LookedAt}, lastCorrect);
	EXPECT_EQ(outside.origin, lastCorrect.eye);
	EXPECT_EQ(outside.focus, lastCorrect.focus);
}

// Each save of the game (by the player, by itself or at the exit) makes its blocks with this function
TEST_F(SavedCamera, TheBlocksOfASaveNeverKeepABrokenCamera)
{
	Locator::camera::value().SetOrigin(glm::vec3(k_NaN)).SetFocus(glm::vec3(k_NaN));
	entt::meta_ctx reflection;
	ecs::reflection::RegisterComponents(reflection);
	ecs::world_save::SaveSummary summary;
	size_t cameras = 0;
	for (const auto& chunk : ecs::world_save::SaveWorld(reflection, summary, LoadKind::SavedGame))
	{
		if (chunk.tag != gamesave::k_CameraTag)
		{
			continue;
		}
		++cameras;
		const auto bytes = chunk.bytes();
		const ecs::reflection::EntityRemap identity;
		ecs::reflection::BinaryReader in(reflection, bytes, identity);
		OutsideCamera saved;
		ecs::reflection::Load(in, saved.origin);
		ecs::reflection::Load(in, saved.focus);
		EXPECT_FALSE(in.Failed());
		EXPECT_TRUE(camera_saved::IsUsable(saved));
	}
	EXPECT_EQ(cameras, 1u);
}

TEST_F(SavedCamera, ABrokenGlideOfTheScriptsCameraStopsAtTheCamera)
{
	const auto flat = [](float, float) { return 0.0f; };
	ScriptCameraModel broken(glm::vec3(k_NaN), k_LookedAt, flat);
	broken.MoveFocus({1850.0f, 20.0f, 1800.0f}, 3.0f);
	const auto repaired = ScriptCameraModel::WithoutBrokenPoints(broken.GetSaved(), k_Eye, k_LookedAt);
	ScriptCameraModel model(k_Eye, k_LookedAt, flat);
	model.Restore(repaired, {});
	EXPECT_EQ(model.GetOrigin(), k_Eye);
	EXPECT_EQ(model.GetTargetOrigin(), k_Eye);
	// The good glide of the focus continues
	EXPECT_EQ(model.GetFocus(), k_LookedAt);
	EXPECT_EQ(model.GetTargetFocus(), glm::vec3(1850.0f, 20.0f, 1800.0f));
}

TEST_F(SavedCamera, ABrokenBookmarkGoesAndTheOthersStay)
{
	const entt::meta_ctx reflection;
	ecs::reflection::BinaryWriter out(reflection);
	ecs::reflection::Save(out, std::optional(glm::vec3(k_NaN)));
	ecs::reflection::Save(out, std::optional(glm::vec3(0.0f, 60.0f, -40.0f)));
	ecs::reflection::Save(out, size_t {0});
	ecs::reflection::Save(out, std::optional<size_t> {});
	ecs::reflection::Save(out, true);
	ecs::reflection::Save(out, std::optional(glm::vec3(300.0f, 8.0f, 400.0f)));
	ecs::reflection::Save(out, std::optional(glm::vec3(k_NaN)));
	for (size_t slot = 0; slot < camera_bookmarks::k_KeySlots; ++slot)
	{
		ecs::reflection::Save(out, slot < 2);
		ecs::reflection::Save(out, glm::vec3(100.0f, 1.0f, 2.0f));
		ecs::reflection::Save(out, entt::entity {entt::null});
		ecs::reflection::Save(out, slot == 1 ? glm::vec3(k_NaN) : glm::vec3(0.0f, 50.0f, -80.0f));
	}
	const auto bytes = std::move(out.Bytes());
	const ecs::reflection::EntityRemap identity;
	ecs::reflection::BinaryReader in(reflection, bytes, identity);
	ecs::systems::CameraBookmarkSystem bookmarks;
	ASSERT_TRUE(bookmarks.LoadState(in));
	const auto kept = bookmarks.GetPlayerBookmarks();
	EXPECT_FALSE(kept.back.has_value());
	EXPECT_FALSE(kept.townKey.has_value());
	EXPECT_TRUE(kept.slots.at(0).set);
	EXPECT_FALSE(kept.slots.at(1).set);
	EXPECT_EQ(kept.slots.at(1).cameraOffset, glm::vec3(0.0f));
}
