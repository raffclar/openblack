/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <chrono>

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Camera/Camera.h"
#include "Camera/DefaultWorldCameraModel.h"

using openblack::Camera;

namespace
{

/// The eye and the focus of both cameras, with their speeds and their clocks, are the same
void ExpectSameMotion(const Camera& camera, const Camera& fresh)
{
	for (const auto interpolation :
	     {Camera::Interpolation::Current, Camera::Interpolation::Start, Camera::Interpolation::Target})
	{
		EXPECT_EQ(camera.GetOrigin(interpolation), fresh.GetOrigin(interpolation));
		EXPECT_EQ(camera.GetFocus(interpolation), fresh.GetFocus(interpolation));
		EXPECT_EQ(camera.GetOriginVelocity(interpolation), fresh.GetOriginVelocity(interpolation));
		EXPECT_EQ(camera.GetFocusVelocity(interpolation), fresh.GetFocusVelocity(interpolation));
	}
	EXPECT_EQ(camera.GetInterpolatorTime(), fresh.GetInterpolatorTime());
	EXPECT_EQ(camera.GetInterpolatorDuration(), fresh.GetInterpolatorDuration());
	EXPECT_EQ(camera.GetFocusInterpolatorDuration(), fresh.GetFocusInterpolatorDuration());
}

} // namespace

// A camera that started again is the same as the camera of a new program: still, with a new world model and no lens
TEST(CameraStartAfresh, MatchesTheCameraOfANewProgram)
{
	using namespace std::chrono_literals;
	Camera camera;
	camera.SetProjectionMatrixPerspective(70.0f, 16.0f / 9.0f, 2.0f);
	camera.SetLens(glm::radians(100.0f), 3.0f);
	camera.GlideTo({.from = {100.0f, 50.0f, 100.0f}, .to = {300.0f, 80.0f, 200.0f}, .speed = {5.0f, 0.0f, 1.0f}},
	               {.from = {120.0f, 0.0f, 150.0f}, .to = {320.0f, 0.0f, 250.0f}, .speed = {2.0f, 0.0f, 3.0f}}, 4.0f);
	camera.AddInterpolatorTime(1500ms);
	camera.SetShake({1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f});
	camera.SetForcedTurnPoint(glm::vec3 {7.0f, 8.0f, 9.0f});
	camera.SetModelSeconds(12.0f);
	camera.SetEyeMayGoBelowLand(true);
	camera.HeldFollowHeading() = 1.5f;
	const auto* oldModel = &camera.GetModel();

	camera.StartAfresh(glm::zero<glm::vec3>());

	Camera fresh(glm::zero<glm::vec3>());
	ExpectSameMotion(camera, fresh);
	EXPECT_EQ(camera.GetLens(), fresh.GetLens());
	EXPECT_EQ(camera.GetLensDestination(), fresh.GetLensDestination());
	EXPECT_EQ(camera.GetAspect(), fresh.GetAspect());
	EXPECT_EQ(camera.GetNearClip(), fresh.GetNearClip());
	EXPECT_EQ(camera.GetProjectionMatrix(Camera::Projection::Normal), fresh.GetProjectionMatrix(Camera::Projection::Normal));
	EXPECT_EQ(camera.GetProjectionMatrix(Camera::Projection::ReversedZ),
	          fresh.GetProjectionMatrix(Camera::Projection::ReversedZ));
	EXPECT_EQ(camera.GetForcedTurnPoint(), fresh.GetForcedTurnPoint());
	EXPECT_EQ(camera.GetModelSeconds(), fresh.GetModelSeconds());
	EXPECT_EQ(camera.EyeMayGoBelowLand(), fresh.EyeMayGoBelowLand());
	EXPECT_EQ(camera.HeldFollowHeading(), fresh.HeldFollowHeading());
	EXPECT_NE(&camera.GetModel(), oldModel);
	EXPECT_NE(dynamic_cast<openblack::DefaultWorldCameraModel*>(&camera.GetModel()), nullptr);
}

// The speed of the movement keys belongs to the editor, so it stays
TEST(CameraStartAfresh, KeepsTheSpeedOfTheMovementKeys)
{
	Camera camera;
	camera.SetKeyboardMoveSpeed(4.0f);
	const auto speed = camera.GetKeyboardMoveSpeed();
	camera.StartAfresh(glm::zero<glm::vec3>());
	EXPECT_EQ(camera.GetKeyboardMoveSpeed(), speed);
}
