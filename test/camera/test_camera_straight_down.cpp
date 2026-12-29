/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <chrono>
#include <optional>

#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include <3D/LandLine.h>
#include <Audio/AudioManagerNoOp.h>
#include <Camera/Camera.h>
#include <Camera/DefaultWorldCameraModel.h>
#include <Camera/DrawnPose.h>
#include <Camera/ScriptCameraModel.h>
#include <ECS/Registry.h>
#include <ECS/Systems/Implementations/ScriptControlSystem.h>
#include <Locator.h>

#include "scenarios/Mock.h"

using namespace openblack;
using namespace std::chrono_literals;
using openblack::ecs::systems::ScriptControlSystem;

namespace
{
constexpr auto k_Frame = 16ms;
constexpr glm::vec3 k_Thing {1731.7f, 2.0f, 1771.7f};
/// The script sends the eye this far above the thing that it looks at
constexpr glm::vec3 k_Above {0.0f, 20.0f, 0.0f};

float FlatLand(float /*x*/, float /*z*/)
{
	return 0.0f;
}

/// The rays of the camera go through the rules of the game for a line to the land or the sea, over a map with no land
class SeaPicking final: public MockPickingSystem
{
public:
	[[nodiscard]] std::optional<glm::vec2> LandAtPixel(glm::u16vec2 /*screenCoord*/) const override { return std::nullopt; }
	[[nodiscard]] std::optional<glm::vec3> LandUnderPixel(glm::vec3 eye, glm::vec3 nearPoint, Sea /*sea*/) const override
	{
		const auto noCells = [](int32_t, int32_t) -> std::optional<land_line::CellHeights> { return std::nullopt; };
		const auto hit = land_line::LandOrSeaAlong(eye, nearPoint, eye, noCells);
		return hit.has_value() ? std::optional(glm::vec3(hit->x, 0.0f, hit->y)) : std::nullopt;
	}
};

class CameraStraightDown: public testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::audio::emplace<audio::AudioManagerNoOp>();
		Locator::terrainSystem::emplace<MockTerrain>();
		Locator::windowing::emplace<MockWindowingSystem>();
		auto* picking = new SeaPicking();
		picking->camera = &_camera;
		Locator::pickingSystem::reset<MockPickingSystem>(picking);
		Locator::gameActionSystem::reset<MockAction>(new MockAction());
		_camera.SetProjectionMatrixPerspective(70.0f, Locator::windowing::value().GetAspectRatio(), 1.0f);
		_camera.SetOrigin(k_Thing + glm::vec3(-60.0f, 40.0f, -60.0f)).SetFocus(k_Thing);
	}

	void TearDown() override
	{
		Locator::gameActionSystem::reset();
		Locator::pickingSystem::reset();
		Locator::windowing::reset();
		Locator::terrainSystem::reset();
		Locator::audio::reset();
		Locator::entitiesRegistry::reset();
	}

	/// The script takes the camera
	ScriptCameraModel& Take()
	{
		EXPECT_TRUE(_control.StartCameraControl(_camera, {.task = 7, .templeScript = false, .insideTemple = false}, FlatLand));
		return dynamic_cast<ScriptCameraModel&>(_camera.GetModel());
	}

	/// Runs the camera, and tells the first frame with an eye, a focus or a view that is not a number
	std::optional<int> FirstBadFrame(int frames)
	{
		for (int frame = 0; frame < frames; ++frame)
		{
			_camera.HandleActions(k_Frame);
			_camera.Update(k_Frame);
			_camera.KeepDrawnView();
			_camera.HandleKeys(k_Frame);
			const auto forward = _camera.GetForward();
			if (camera_drawn::HasNaN(_camera.GetOrigin()) || camera_drawn::HasNaN(_camera.GetFocus()) ||
			    camera_drawn::HasNaN(_camera.GetFocus(Camera::Interpolation::Target)) || camera_drawn::HasNaN(forward))
			{
				return frame;
			}
		}
		return std::nullopt;
	}

	Camera _camera;
	ScriptControlSystem _control;
};
} // namespace

TEST_F(CameraStraightDown, TheViewFromExactlyAboveHasADirection)
{
	_camera.SetOrigin(k_Thing + k_Above).SetFocus(k_Thing);
	const auto forward = _camera.GetForward();
	EXPECT_NEAR(forward.y, -1.0f, 1e-4f);
	EXPECT_FALSE(camera_drawn::HasNaN(_camera.GetRight()));
	EXPECT_FALSE(camera_drawn::HasNaN(_camera.GetUp()));
}

TEST_F(CameraStraightDown, AScriptThatSendsTheEyeAboveAThingGivesBackAGoodCamera)
{
	// The end of the scene: the eye goes to a point above the thing, the focus goes to the thing, and the camera is back
	auto& script = Take();
	script.MoveOrigin(k_Thing + k_Above, 2.0f);
	script.MoveFocus(k_Thing, 2.0f);
	EXPECT_EQ(FirstBadFrame(200), std::nullopt) << "under the script";
	ASSERT_TRUE(_control.EndCameraControl(_camera, 7));
	EXPECT_EQ(FirstBadFrame(300), std::nullopt) << "after the script";
}

TEST_F(CameraStraightDown, TheCameraGivenBackInTheMiddleOfTheMoveIsGood)
{
	auto& script = Take();
	script.MoveOrigin(k_Thing + k_Above, 2.0f);
	script.MoveFocus(k_Thing, 2.0f);
	EXPECT_EQ(FirstBadFrame(30), std::nullopt) << "under the script";
	ASSERT_TRUE(_control.EndCameraControl(_camera, 7));
	EXPECT_EQ(FirstBadFrame(300), std::nullopt) << "after the script";
}

TEST_F(CameraStraightDown, AFocusThatFollowsAThingThatMovesAndThenGoesIsGood)
{
	std::optional<glm::vec3> place = k_Thing;
	auto& script = Take();
	script.MoveOrigin(k_Thing + k_Above, 1.0f);
	script.LookAt({.id = 1, .lookup = [&place]() -> std::optional<script_camera::FollowedThing> {
		               return place.has_value() ? std::optional(script_camera::FollowedThing {.point = *place}) : std::nullopt;
	               }});
	EXPECT_EQ(FirstBadFrame(100), std::nullopt) << "still";
	place = k_Thing + glm::vec3(5.0f, 0.0f, 3.0f);
	EXPECT_EQ(FirstBadFrame(20), std::nullopt) << "moves";
	place = k_Thing;
	EXPECT_EQ(FirstBadFrame(100), std::nullopt) << "back below the eye";
	place.reset();
	EXPECT_EQ(FirstBadFrame(20), std::nullopt) << "gone";
	ASSERT_TRUE(_control.EndCameraControl(_camera, 7));
	EXPECT_EQ(FirstBadFrame(300), std::nullopt) << "after the script";
}

TEST_F(CameraStraightDown, AnEyeSentToItsFocusIsGood)
{
	auto& script = Take();
	script.MoveOrigin(k_Thing, 1.0f);
	script.MoveFocus(k_Thing, 1.0f);
	EXPECT_EQ(FirstBadFrame(100), std::nullopt) << "under the script";
	ASSERT_TRUE(_control.EndCameraControl(_camera, 7));
	EXPECT_EQ(FirstBadFrame(300), std::nullopt) << "after the script";
}
