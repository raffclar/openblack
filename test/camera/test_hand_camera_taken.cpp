/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <tuple>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Camera/Camera.h"
#include "Camera/CameraModelRef.h"
#include "Camera/CreatureInteractCameraModel.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/DualCameraModel.h"
#include "Camera/EditorCameraModel.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandCreaturePose.h"
#include "ECS/Components/HandOnCreature.h"
#include "ECS/Components/HandStillness.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "Audio/AudioManagerNoOp.h"
#include "ECS/Systems/Implementations/CreatureHandSystem.h"
#include "ECS/Systems/Implementations/EditorSystem.h"
#include "ECS/Systems/Implementations/HandSystem.h"
#include "ECS/Systems/Implementations/ScriptControlSystem.h"
#include "scenarios/FakeTemple.h"
#include "scenarios/Mock.h"

using namespace openblack;
using namespace openblack::ecs::components;
using openblack::ecs::systems::ScriptControlSystem;

namespace
{
constexpr glm::vec3 k_Origin {1000.0f, 100.0f, 1000.0f};
constexpr glm::vec3 k_Focus {1000.0f, 50.0f, 1080.0f};
constexpr glm::vec3 k_CreatureAt {1500.0f, 0.0f, 1000.0f};

float FlatLand(float /*x*/, float /*z*/)
{
	return 0.0f;
}

/// The hand of the player holds a creature with the button, and the camera of the hold has the camera
class HandCameraTaken: public testing::Test
{
protected:
	void SetUp() override
	{
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		auto& registry = Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::audio::emplace<audio::AudioManagerNoOp>();
		Locator::terrainSystem::emplace<MockTerrain>();
		_hand = registry.Create();
		registry.Assign<Hand>(_hand, false);
		registry.Assign<Transform>(_hand, k_CreatureAt, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<HandStillness>(_hand);
		registry.Assign<ReportedHand>(_hand);
		Locator::handSystem::emplace<ecs::systems::HandSystem>().FindAfterLoad();

		_creature = registry.Create();
		registry.Assign<Creature>(_creature, Creature {.owner = PlayerNames::PLAYER_ONE});
		registry.Assign<CreatureAnimation>(_creature);
		registry.Assign<Transform>(_creature, k_CreatureAt, glm::mat3(1.0f), glm::vec3(1.0f));

		auto& camera = Locator::camera::emplace<Camera>();
		std::ignore = camera.SetModel(std::make_unique<DefaultWorldCameraModel>(k_Origin, k_Focus));
		camera.SetOrigin(k_Origin).SetFocus(k_Focus);
		Hold();
	}

	void TearDown() override
	{
		Locator::camera::reset();
		Locator::handSystem::reset();
		Locator::terrainSystem::reset();
		Locator::audio::reset();
		Locator::entitiesRegistry::reset();
	}

	/// The press, the lock of the world, and the draw that turns the camera to the creature
	void Hold()
	{
		auto& registry = Locator::entitiesRegistry::value();
		registry.AssignOrReplace<HandOnCreature>(_hand, HandOnCreature {.creature = _creature});
		registry.AssignOrReplace<HandCreaturePose>(_hand);
		_creatureHand.DoLock(PlayerNames::PLAYER_ONE, _creature);
		_creatureHand.HoldFrame(input_steps::Steps::One());
		// The hand does not stroke in these tests
		registry.Get<HandCreaturePose>(_hand).posed = false;
	}

	void HoldFrames(int frames)
	{
		for (int frame = 0; frame < frames; ++frame)
		{
			std::ignore =
			    _creatureHand.Update(k_Origin, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec2(0.0f), 800.0f, input_steps::Steps::One());
		}
	}

	[[nodiscard]] static bool HoldHasCamera()
	{
		return dynamic_cast<const CreatureInteractCameraModel*>(&Locator::camera::value().GetModel()) != nullptr;
	}
	[[nodiscard]] static bool PlayerHasCamera()
	{
		return dynamic_cast<const DefaultWorldCameraModel*>(&Locator::camera::value().GetModel()) != nullptr;
	}

	ecs::systems::CreatureHandSystem _creatureHand;
	entt::entity _hand {entt::null};
	entt::entity _creature {entt::null};
};
} // namespace

TEST_F(HandCameraTaken, TheReleaseGivesTheCameraBack)
{
	ASSERT_TRUE(HoldHasCamera());
	HoldFrames(3);
	EXPECT_TRUE(HoldHasCamera());
	_creatureHand.Release();
	EXPECT_TRUE(PlayerHasCamera());
}

// A new land, a load and a debug tool put a new model on the camera in this way
TEST_F(HandCameraTaken, TheHoldGoesOnWhenTheCameraOfTheHoldIsGone)
{
	ASSERT_TRUE(HoldHasCamera());
	auto& camera = Locator::camera::value();
	std::ignore = camera.SetModel(std::make_unique<DefaultWorldCameraModel>(k_Origin, k_Focus));
	const auto* next = &camera.GetModel();
	HoldFrames(3);
	_creatureHand.Release();
	EXPECT_EQ(&camera.GetModel(), next);
}

// On a different computer of a network game, the script takes the camera while the hand of this computer holds a creature
TEST_F(HandCameraTaken, TheHoldGoesOnWhenAScriptTookTheCamera)
{
	ASSERT_TRUE(HoldHasCamera());
	auto& camera = Locator::camera::value();
	ScriptControlSystem control;
	ASSERT_TRUE(control.StartCameraControl(camera, {.task = 3, .templeScript = false, .insideTemple = false}, FlatLand));
	HoldFrames(3);
	_creatureHand.Release();
	EXPECT_NE(control.GetScriptCamera(camera), nullptr);
	EXPECT_TRUE(control.EndCameraControl(camera, 3));
	EXPECT_TRUE(PlayerHasCamera());
}

// The script asks again each turn until the button lets go of the creature
TEST_F(HandCameraTaken, AScriptWaitsForTheCameraUntilTheButtonLetsGo)
{
	auto& camera = Locator::camera::value();
	const auto* hold = &camera.GetModel();
	ScriptControlSystem control;
	const auto scriptAsks = [&] {
		return control.StartCameraControl(camera,
		                                  {.task = 3,
		                                   .templeScript = false,
		                                   .insideTemple = false,
		                                   .handHoldsCreature = _creatureHand.HoldKeepsCamera(PlayerNames::PLAYER_ONE)},
		                                  FlatLand);
	};
	EXPECT_FALSE(scriptAsks());
	EXPECT_EQ(control.GetCameraOwner(), 0u);
	EXPECT_EQ(&camera.GetModel(), hold);
	HoldFrames(3);
	EXPECT_FALSE(scriptAsks());

	_creatureHand.Release();
	EXPECT_TRUE(PlayerHasCamera());
	EXPECT_TRUE(scriptAsks());
	EXPECT_NE(control.GetScriptCamera(camera), nullptr);
	EXPECT_TRUE(control.EndCameraControl(camera, 3));
	EXPECT_TRUE(PlayerHasCamera());
}

// The world keeps the lock until the creature is still, but the camera is free from the release of the button
TEST_F(HandCameraTaken, TheHoldKeepsTheCameraOnlyToTheReleaseOfTheButton)
{
	EXPECT_TRUE(_creatureHand.HoldKeepsCamera(PlayerNames::PLAYER_ONE));
	EXPECT_FALSE(_creatureHand.HoldKeepsCamera(PlayerNames::PLAYER_TWO));
	_creatureHand.DoLockRelease(PlayerNames::PLAYER_ONE, _creature);
	EXPECT_TRUE(_creatureHand.GetLockedCreature(PlayerNames::PLAYER_ONE).has_value());
	EXPECT_FALSE(_creatureHand.HoldKeepsCamera(PlayerNames::PLAYER_ONE));
}

// The hold ends while a two-thing camera is above its camera. The player gets the camera after the two-thing camera.
TEST_F(HandCameraTaken, TheCameraOfAnEndedHoldGoesBackWhenItHasTheCameraAgain)
{
	auto& camera = Locator::camera::value();
	const auto thing = [] {
		return std::optional(script_camera::DualThing {.position = k_CreatureAt, .height = 10.0f, .radius = 5.0f});
	};
	dual_camera::StartWithPoint(camera, {.id = 1, .lookup = thing, .point = std::nullopt}, k_Focus, FlatLand);
	ASSERT_NE(dual_camera::Get(camera), nullptr);
	HoldFrames(3);
	_creatureHand.Release();
	EXPECT_NE(dual_camera::Get(camera), nullptr);
	dual_camera::Release(camera);
	ASSERT_TRUE(HoldHasCamera());
	_creatureHand.HoldFrame(input_steps::Steps::One());
	EXPECT_TRUE(PlayerHasCamera());
}

// The player goes into the temple with the creature held. The camera of the hold is then behind the temple.
TEST_F(HandCameraTaken, TheReleaseInTheTempleGivesTheCameraBackBehindTheTemple)
{
	auto& camera = Locator::camera::value();
	const auto behind = camera.ContinueWith(camera.SetModel(std::make_unique<DefaultWorldCameraModel>(k_Origin, k_Focus)));
	auto* temple = new FakeTemple();
	Locator::temple::reset<TempleInteriorInterface>(temple);
	temple->worldCamera = behind.get();
	temple->active = true;
	ASSERT_NE(dynamic_cast<const CreatureInteractCameraModel*>(&behind->GetModel()), nullptr);
	_creatureHand.Release();
	EXPECT_NE(dynamic_cast<const DefaultWorldCameraModel*>(&behind->GetModel()), nullptr);
	Locator::temple::reset();
}

// The camera of the editor ends when a new camera replaces it, and the editor can take the camera again
TEST_F(HandCameraTaken, TheEditorLetsGoOfACameraThatIsGone)
{
	using CameraMode = ecs::systems::EditorSystemInterface::CameraMode;
	_creatureHand.Release();
	auto& camera = Locator::camera::value();
	ecs::systems::EditorSystem editor;
	editor.SetOpen(true);
	editor.GetSelection().SelectAll(std::array {_creature});
	editor.SetCameraMode(CameraMode::Orbit);
	ASSERT_NE(dynamic_cast<const EditorCameraModel*>(&camera.GetModel()), nullptr);

	std::ignore = camera.SetModel(std::make_unique<DefaultWorldCameraModel>(k_Origin, k_Focus));
	const auto* next = &camera.GetModel();
	editor.Update(std::chrono::milliseconds(16));
	EXPECT_EQ(editor.GetCameraMode(), CameraMode::Free);
	EXPECT_EQ(&camera.GetModel(), next);

	editor.SetCameraMode(CameraMode::Orbit);
	EXPECT_NE(dynamic_cast<const EditorCameraModel*>(&camera.GetModel()), nullptr);
	editor.SetCameraMode(CameraMode::Free);
	EXPECT_EQ(&camera.GetModel(), next);
}

TEST(CameraModelRef, ItIsEmptyWhenANewModelGetsTheSameMemory)
{
	std::optional<DefaultWorldCameraModel> model;
	model.emplace(k_Origin, k_Focus);
	const auto* place = &*model;
	const CameraModelRef<DefaultWorldCameraModel> reference(*model);
	EXPECT_EQ(reference.Get(), place);
	model.emplace(k_Origin, k_Focus);
	ASSERT_EQ(&*model, place);
	EXPECT_EQ(reference.Get(), nullptr);
}

TEST(CameraModelRef, ItGivesTheModelOnlyOnTheCameraThatHasIt)
{
	Camera camera;
	auto model = std::make_unique<DefaultWorldCameraModel>(k_Origin, k_Focus);
	const CameraModelRef<DefaultWorldCameraModel> reference(*model);
	EXPECT_EQ(reference.On(camera), nullptr);
	auto player = camera.SetModel(std::move(model));
	EXPECT_EQ(reference.On(camera), &camera.GetModel());
	// It waits below a different model
	const auto waits = camera.SetModel(std::move(player));
	EXPECT_EQ(reference.On(camera), nullptr);
	EXPECT_EQ(reference.Get(), waits.get());
}
