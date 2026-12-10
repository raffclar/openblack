/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <bit>
#include <chrono>
#include <memory>
#include <numbers>
#include <optional>

#include <Camera/Camera.h>
#include <Camera/DefaultWorldCameraModel.h>
#include <Camera/DualCameraModel.h>
#include <Camera/ScriptCameraModel.h>
#include <Locator.h>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "scenarios/Mock.h"

using namespace openblack;

namespace
{

float FlatLand(float /*x*/, float /*z*/)
{
	return 0.0f;
}

/// A camera of the player that does nothing, to see that the two-thing camera keeps it and gives it back
class StillModel final: public CameraModel
{
public:
	std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds /*dt*/, const Camera& /*camera*/) override
	{
		return std::nullopt;
	}
	void HandleActions(std::chrono::microseconds /*dt*/) override {}
	void SetFlight(glm::vec3 /*origin*/, glm::vec3 /*focus*/, float /*rise*/) override {}
	[[nodiscard]] glm::vec3 GetTargetOrigin() const override { return {}; }
	[[nodiscard]] glm::vec3 GetTargetFocus() const override { return {}; }
};

/// A thing at a place, there while the flag is true
DualCameraModel::DualSubject Subject(uint32_t id, glm::vec3 at, const bool* there)
{
	return {.id = id,
	        .lookup = [at, there]() -> std::optional<script_camera::DualThing> {
		        if (there != nullptr && !*there)
		        {
			        return std::nullopt;
		        }
		        return script_camera::DualThing {.position = at, .height = 10.0f, .radius = 5.0f};
	        },
	        .point = std::nullopt};
}

constexpr glm::vec3 k_Origin {2400.0f, 60.0f, 2300.0f};
constexpr glm::vec3 k_Focus {2400.0f, 0.0f, 2400.0f};

} // namespace

TEST(DualCamera, WithNoScriptCameraItTakesTheCameraAndGivesItBackWhenTheLastOneLetsGo)
{
	Camera camera;
	auto still = std::make_unique<StillModel>();
	const auto* player = still.get();
	camera.SetModel(std::move(still));
	camera.SetOrigin(k_Origin).SetFocus(k_Focus);

	dual_camera::Start(camera, Subject(1, {2400.0f, 0.0f, 2400.0f}, nullptr), Subject(2, {2440.0f, 0.0f, 2400.0f}, nullptr),
	                   FlatLand);
	auto* dual = dual_camera::Get(camera);
	ASSERT_NE(dual, nullptr);
	EXPECT_EQ(dual->GetBelow(), player);
	EXPECT_TRUE(dual->InDualView());
	// It starts where the camera is
	EXPECT_EQ(dual->GetTargetOrigin(), k_Origin);

	// A second one starts on top of the first, in the same camera
	dual_camera::StartWithPoint(camera, Subject(1, {2400.0f, 0.0f, 2400.0f}, nullptr), {2500.0f, 0.0f, 2400.0f}, FlatLand);
	EXPECT_EQ(dual_camera::Get(camera), dual);

	// The top one lets go, and the first one has the camera again
	dual_camera::Release(camera);
	ASSERT_EQ(dual_camera::Get(camera), dual);
	EXPECT_TRUE(dual->InDualView());

	// The last one lets go, and the player's camera has the camera again
	dual_camera::Release(camera);
	EXPECT_EQ(dual_camera::Get(camera), nullptr);
	EXPECT_EQ(&camera.GetModel(), player);

	// With no two-thing camera, a release changes nothing
	dual_camera::Release(camera);
	EXPECT_EQ(&camera.GetModel(), player);
}

TEST(DualCamera, WithNoScriptCameraAGoneThingGivesTheCameraBackAtTheTurnsCheck)
{
	Camera camera;
	auto still = std::make_unique<StillModel>();
	const auto* player = still.get();
	camera.SetModel(std::move(still));
	camera.SetOrigin(k_Origin).SetFocus(k_Focus);

	bool secondThere = true;
	dual_camera::Start(camera, Subject(1, {2400.0f, 0.0f, 2400.0f}, nullptr),
	                   Subject(2, {2440.0f, 0.0f, 2400.0f}, &secondThere), FlatLand);
	dual_camera::LetGoOfGoneThings(camera);
	ASSERT_NE(dual_camera::Get(camera), nullptr);

	// The thing goes: the camera frames it where it was until the check of the turn lets go of it
	secondThere = false;
	ASSERT_NE(dual_camera::Get(camera), nullptr);
	dual_camera::LetGoOfGoneThings(camera);
	EXPECT_EQ(dual_camera::Get(camera), nullptr);
	EXPECT_EQ(&camera.GetModel(), player);
}

TEST(DualCamera, TheWorldCameraGivenBackFliesBackToWhereItWasGoing)
{
	// The world camera reads the land and the window
	Locator::terrainSystem::emplace<MockTerrain>();
	Locator::windowing::emplace<MockWindowingSystem>();
	Camera camera;
	auto world = std::make_unique<DefaultWorldCameraModel>(k_Origin, k_Focus);
	const auto* player = world.get();
	camera.SetModel(std::move(world));
	camera.SetOrigin(k_Origin).SetFocus(k_Focus);

	dual_camera::Start(camera, Subject(1, {2400.0f, 0.0f, 2400.0f}, nullptr), Subject(2, {2440.0f, 0.0f, 2400.0f}, nullptr),
	                   FlatLand);
	ASSERT_NE(dual_camera::Get(camera), nullptr);
	// The two-thing camera moved the camera away
	constexpr glm::vec3 k_Moved {2420.0f, 40.0f, 2350.0f};
	camera.SetOrigin(k_Moved);

	dual_camera::Release(camera);
	ASSERT_EQ(&camera.GetModel(), player);
	// The world camera starts again from where the camera is, and then flies back to where it was going
	EXPECT_EQ(camera.GetModel().GetTargetOrigin(), k_Moved);
	Locator::windowing::reset();
	Locator::terrainSystem::reset();
}

TEST(DualCamera, TheArrowKeysMoveItByWholeStepsOfTheFrame)
{
	// 400 a second of the frame time, cut towards zero; left and forwards are negative and win
	EXPECT_EQ(script_camera::DualKeyStep(true, false, 0.016f), -6);
	EXPECT_EQ(script_camera::DualKeyStep(false, true, 0.016f), 6);
	EXPECT_EQ(script_camera::DualKeyStep(true, true, 0.016f), -6);
	EXPECT_EQ(script_camera::DualKeyStep(false, false, 0.016f), 0);
	// A frame of 2 ms or less makes no whole step
	EXPECT_EQ(script_camera::DualKeyStep(true, false, 0.002f), 0);
}

TEST(DualCamera, TheKeysTurnAndTiltItOrWithTheZoomKeyTurnAndZoomIt)
{
	constexpr int32_t k_Width = 1024;
	script_camera::DualSettings settings;
	// Right by 6 steps turns it back by 6 pi over the width; backwards by 6 steps tilts it down by 0.012
	script_camera::TurnDualByKeys(settings, {.right = true, .backwards = true}, 0.016f, k_Width);
	EXPECT_FLOAT_EQ(settings.heading, script_camera::k_DualHeading - (6.0f * std::numbers::pi_v<float>) / 1024.0f);
	EXPECT_FLOAT_EQ(settings.pitch, script_camera::k_DualPitch - 6.0f * 0.002f);
	EXPECT_FLOAT_EQ(settings.zoom, script_camera::k_DualZoom);

	// With the zoom key, the keys along zoom it and do not tilt it
	script_camera::DualSettings zoomed;
	script_camera::TurnDualByKeys(zoomed, {.backwards = true, .zoom = true}, 0.016f, k_Width);
	EXPECT_FLOAT_EQ(zoomed.zoom, (506.0f * 0.002f) * script_camera::k_DualZoom);
	EXPECT_FLOAT_EQ(zoomed.pitch, script_camera::k_DualPitch);
	EXPECT_FLOAT_EQ(zoomed.heading, script_camera::k_DualHeading);
	zoomed.zoom = 19.99f;
	script_camera::TurnDualByKeys(zoomed, {.backwards = true, .zoom = true}, 0.1f, k_Width);
	EXPECT_FLOAT_EQ(zoomed.zoom, script_camera::k_DualKeyHighestZoom);

	// The pitch stays between an eighth of a half turn down and 7/16 of a half turn up
	script_camera::DualSettings low;
	for (int frame = 0; frame < 100; ++frame)
	{
		script_camera::TurnDualByKeys(low, {.backwards = true}, 0.1f, k_Width);
	}
	EXPECT_FLOAT_EQ(low.pitch, -std::numbers::pi_v<float> / 4.0f);
	script_camera::DualSettings high;
	for (int frame = 0; frame < 100; ++frame)
	{
		script_camera::TurnDualByKeys(high, {.forwards = true}, 0.1f, k_Width);
	}
	EXPECT_FLOAT_EQ(high.pitch, script_camera::k_DualKeyHighestPitch);
	EXPECT_EQ(std::bit_cast<uint32_t>(script_camera::k_DualKeyHighestPitch), 0x3FAFEDE0u);
	EXPECT_EQ(std::bit_cast<uint32_t>(script_camera::k_DualKeyLowestPitch), 0xBF490FDBu);
	EXPECT_EQ(std::bit_cast<uint32_t>(script_camera::k_DualKeyTilt), 0x3B03126Fu);

	// No whole step changes nothing
	script_camera::DualSettings still;
	script_camera::TurnDualByKeys(still, {.left = true, .forwards = true}, 0.002f, k_Width);
	EXPECT_EQ(still.heading, script_camera::k_DualHeading);
	EXPECT_EQ(still.pitch, script_camera::k_DualPitch);
}

TEST(DualCamera, AGripOfTheLandGivesThePlayerANewWorldCamera)
{
	Camera camera;
	camera.SetModel(std::make_unique<StillModel>());
	camera.SetOrigin(k_Origin).SetFocus(k_Focus);
	dual_camera::Start(camera, Subject(1, {2400.0f, 0.0f, 2400.0f}, nullptr), Subject(2, {2440.0f, 0.0f, 2400.0f}, nullptr),
	                   FlatLand);
	dual_camera::GripLand(camera);
	EXPECT_EQ(dual_camera::Get(camera), nullptr);
	const auto* world = dynamic_cast<const DefaultWorldCameraModel*>(&camera.GetModel());
	ASSERT_NE(world, nullptr);
	EXPECT_EQ(world->GetTargetOrigin(), k_Origin);
}
