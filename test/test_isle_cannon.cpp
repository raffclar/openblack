/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <chrono>
#include <numbers>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Camera/Camera.h"
#include "Camera/CannonAim.h"
#include "Camera/ScriptCameraModel.h"
#include "ScriptHeaders/IsleLandingPos.h"

using namespace openblack;

namespace
{
constexpr float k_Flat = 10.0f;
float FlatLand(float /*x*/, float /*z*/)
{
	return k_Flat;
}
} // namespace

TEST(IsleLandingPos, AThrowStartsTowardTheTargetAtTheSpeed)
{
	const auto speed = script::landing_pos::StartSpeed({0.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 4.0f}, 10.0f);
	EXPECT_FLOAT_EQ(speed.x, 6.0f);
	EXPECT_FLOAT_EQ(speed.y, 0.0f);
	EXPECT_FLOAT_EQ(speed.z, 8.0f);
}

TEST(IsleLandingPos, ATargetAtTheStartGivesNoSpeed)
{
	const auto speed = script::landing_pos::StartSpeed({1.0f, 2.0f, 3.0f}, {1.0f, 2.0f, 3.0f}, 50.0f);
	EXPECT_EQ(speed, glm::vec3(0.0f));
}

TEST(IsleLandingPos, AThrowLandsAtTheHeightOfTheLand)
{
	const auto landing = script::landing_pos::Landing({0.0f, 30.0f, 0.0f}, {100.0f, 30.0f, 0.0f}, 50.0f, 1.0f, FlatLand);
	ASSERT_TRUE(landing.has_value());
	EXPECT_FLOAT_EQ(landing->y, k_Flat);
	EXPECT_GT(landing->x, 0.0f);
	EXPECT_FLOAT_EQ(landing->z, 0.0f);
}

TEST(IsleLandingPos, TheFirstTestOfTheLandComesAfterOneSecond)
{
	// A thing that starts under the land does not land before the first test. It flies for more than 1.05 seconds at
	// 10 units a second.
	const auto landing = script::landing_pos::Landing({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 10.0f, 0.0f, FlatLand);
	ASSERT_TRUE(landing.has_value());
	EXPECT_GT(landing->x, 10.5f);
	EXPECT_LT(landing->x, 10.8f);
}

TEST(IsleLandingPos, AThrowThatNeverLandsGivesNothing)
{
	const auto landing = script::landing_pos::Landing({0.0f, 30.0f, 0.0f}, {1.0f, 30.0f, 0.0f}, 10.0f, 0.0f,
	                                                  [](float /*x*/, float /*z*/) { return -1.0e9f; });
	EXPECT_FALSE(landing.has_value());
}

TEST(IsleLandingPos, TheSpeedIsCutToTheHighestSpeed)
{
	// At 1000 units a second, the thing still moves only 124 units in each second before it falls far
	const auto landing = script::landing_pos::Landing({0.0f, 1000.0f, 0.0f}, {1.0f, 1000.0f, 0.0f}, 1000.0f, 0.0f,
	                                                  [](float /*x*/, float /*z*/) { return 999.0f; });
	ASSERT_TRUE(landing.has_value());
	EXPECT_LT(landing->x, 124.0f * 1.2f);
}

TEST(CannonAim, AnAngleWrapsIntoOneHalfTurnToEachSide)
{
	EXPECT_FLOAT_EQ(cannon_aim::WrapAngle(1.0f), 1.0f);
	EXPECT_FLOAT_EQ(cannon_aim::WrapAngle(4.0f), 4.0f - 2.0f * std::numbers::pi_v<float>);
	EXPECT_FLOAT_EQ(cannon_aim::WrapAngle(-4.0f), -4.0f + 2.0f * std::numbers::pi_v<float>);
}

TEST(CannonAim, TheAimStartsFromTheViewOfTheCamera)
{
	const glm::vec3 origin {0.0f, 50.0f, 0.0f};
	const glm::vec3 focus {0.0f, 40.0f, 20.0f};
	const auto aim = cannon_aim::Start(origin, focus, cannon_aim::k_ScriptLimits);
	EXPECT_FLOAT_EQ(aim.heading, 0.0f);
	EXPECT_FLOAT_EQ(aim.strength, 0.0f);
	EXPECT_FLOAT_EQ(aim.percentage, 1.0f);
	// The camera looks at the same way as before
	const auto point = cannon_aim::Focus(aim, origin);
	const auto before = glm::normalize(focus - origin);
	const auto after = glm::normalize(point - origin);
	EXPECT_NEAR(before.x, after.x, 1.0e-4f);
	EXPECT_NEAR(before.y, after.y, 1.0e-4f);
	EXPECT_NEAR(before.z, after.z, 1.0e-4f);
	EXPECT_NEAR(glm::length(point - origin), cannon_aim::k_FocusDistance, 1.0e-3f);
}

TEST(CannonAim, ThePitchStartsInItsLimits)
{
	// The camera looks straight down, more than the highest pitch
	const auto aim = cannon_aim::Start({0.0f, 50.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, cannon_aim::k_ScriptLimits);
	EXPECT_FLOAT_EQ(aim.pitch, cannon_aim::k_ScriptLimits.highestPitch);
}

TEST(CannonAim, TheMouseTurnsTheViewInTheLimits)
{
	auto aim = cannon_aim::Start({0.0f, 50.0f, 0.0f}, {0.0f, 50.0f, 20.0f}, cannon_aim::k_ScriptLimits);
	cannon_aim::Turn(aim, {100, 200});
	EXPECT_FLOAT_EQ(aim.heading, 0.1f);
	EXPECT_NEAR(aim.pitch, 0.2f, 1.0e-6f);
	cannon_aim::Turn(aim, {0, -2000});
	EXPECT_FLOAT_EQ(aim.pitch, cannon_aim::k_ScriptLimits.lowestPitch);
	cannon_aim::Turn(aim, {0, 4000});
	EXPECT_FLOAT_EQ(aim.pitch, cannon_aim::k_ScriptLimits.highestPitch);
}

TEST(CannonAim, AnAngleWrapsBeforeItGoesIntoItsLimits)
{
	// In the original Creature Isle, one very large move up goes past half a turn. The pitch then comes from the other side.
	auto aim = cannon_aim::Start({0.0f, 50.0f, 0.0f}, {0.0f, 50.0f, 20.0f}, cannon_aim::k_ScriptLimits);
	cannon_aim::Turn(aim, {0, -4800});
	EXPECT_NEAR(aim.pitch, cannon_aim::WrapAngle(-4.8f), 1.0e-5f);
	EXPECT_GT(aim.pitch, 0.0f);
}

TEST(CannonAim, TheStrengthIsInZeroToOne)
{
	EXPECT_FLOAT_EQ(cannon_aim::Strength(-0.5f), 0.0f);
	EXPECT_FLOAT_EQ(cannon_aim::Strength(0.35f), 0.35f);
	EXPECT_FLOAT_EQ(cannon_aim::Strength(1.2f), 1.0f);
}

TEST(CannonAim, TheCannonViewTakesOverFromTheScriptCamera)
{
	ScriptCameraModel camera({0.0f, 50.0f, 0.0f}, {0.0f, 40.0f, 20.0f}, FlatLand);
	EXPECT_FALSE(camera.InCannonView());
	EXPECT_FALSE(camera.SetCannonStrength(0.5f));
	EXPECT_FALSE(camera.EndCannonView());
	camera.StartCannonView(cannon_aim::k_ScriptLimits);
	ASSERT_TRUE(camera.InCannonView());
	EXPECT_TRUE(camera.SetCannonStrength(0.5f));
	EXPECT_FLOAT_EQ(camera.GetCannonAim()->strength, 0.5f);
	// A second start changes nothing
	camera.StartCannonView(cannon_aim::k_ScriptLimits);
	EXPECT_FLOAT_EQ(camera.GetCannonAim()->strength, 0.5f);
	EXPECT_TRUE(camera.EndCannonView());
	EXPECT_FALSE(camera.InCannonView());
}

TEST(IsleCameraCommands, ACommandReachesTheOrdersOfTheScriptOnlyWithNoViewOnTop)
{
	EXPECT_TRUE(script_camera::IsleCommandReachesScriptOrders(false, false));
	EXPECT_FALSE(script_camera::IsleCommandReachesScriptOrders(true, false));
	EXPECT_FALSE(script_camera::IsleCommandReachesScriptOrders(false, true));
	EXPECT_FALSE(script_camera::IsleCommandReachesScriptOrders(true, true));
}

TEST(IsleCameraCommands, UnderTheCannonViewACommandMovesTheCameraAndTheViewStays)
{
	ScriptCameraModel camera({0.0f, 50.0f, 0.0f}, {0.0f, 40.0f, 20.0f}, FlatLand);
	camera.StartCannonView(cannon_aim::k_ScriptLimits);
	camera.PlaceUnderView(ScriptCameraModel::Point::Origin, {10.0f, 60.0f, 10.0f});
	EXPECT_EQ(camera.GetOrigin(), glm::vec3(10.0f, 60.0f, 10.0f));
	EXPECT_EQ(camera.GetOriginSpeed(), glm::vec3(0.0f));
	EXPECT_EQ(camera.GetFocus(), glm::vec3(0.0f, 40.0f, 20.0f));
	// A glide goes over its time, from where the camera is
	camera.SendUnderView(ScriptCameraModel::Point::Focus, {30.0f, 40.0f, 20.0f}, 2.0f);
	EXPECT_EQ(camera.GetTargetFocus(), glm::vec3(30.0f, 40.0f, 20.0f));
	EXPECT_EQ(camera.GetFocus(), glm::vec3(0.0f, 40.0f, 20.0f));
	EXPECT_TRUE(camera.InCannonView());
}

TEST(IsleCameraCommands, TheCameraStopsWhereItIsWhenItIsPlacedThere)
{
	ScriptCameraModel camera({0.0f, 50.0f, 0.0f}, {0.0f, 40.0f, 20.0f}, FlatLand);
	camera.SendUnderView(ScriptCameraModel::Point::Origin, {100.0f, 50.0f, 0.0f}, 4.0f);
	const Camera view;
	static_cast<void>(camera.Update(std::chrono::milliseconds(500), view));
	ASSERT_NE(camera.GetOriginSpeed(), glm::vec3(0.0f));
	// The end of the view of two things in Creature Isle
	camera.PlaceAt(camera.GetOrigin(), camera.GetFocus());
	EXPECT_EQ(camera.GetOriginSpeed(), glm::vec3(0.0f));
	EXPECT_EQ(camera.GetTargetOrigin(), camera.GetOrigin());
}

TEST(VelocityHeading, ASlowThingDoesNotTurnTheCamera)
{
	float pitch = 0.3f;
	// 0.5 units a second for 16 milliseconds is a share of 0.0016
	EXPECT_FLOAT_EQ(script_camera::TurnTowardVelocity(1.0f, {0.5f, 0.0f, 0.0f}, 16, pitch), 1.0f);
	EXPECT_FLOAT_EQ(pitch, 0.3f);
	EXPECT_FLOAT_EQ(script_camera::TurnTowardVelocity(1.0f, {0.0f, 0.0f, 0.0f}, 16, pitch), 1.0f);
}

TEST(VelocityHeading, AFastThingTurnsTheCameraAllTheWay)
{
	float pitch = 0.0f;
	const glm::vec3 velocity {100.0f, -50.0f, 0.0f};
	const auto way = script_camera::HeadingAndPitchFromPoints(glm::vec3(0.0f), velocity);
	// 111 units a second for 100 milliseconds is more than a share of 1
	const float heading = script_camera::TurnTowardVelocity(0.0f, velocity, 100, pitch);
	EXPECT_NEAR(heading, cannon_aim::WrapAngle(way.heading), 1.0e-5f);
	EXPECT_NEAR(pitch, way.pitch, 1.0e-5f);
}

TEST(VelocityHeading, ThePitchTurnsOnlyDown)
{
	// A thing that rises has a way that looks up: the pitch does not follow it
	float pitch = 0.5f;
	static_cast<void>(script_camera::TurnTowardVelocity(0.0f, {100.0f, 80.0f, 0.0f}, 100, pitch));
	EXPECT_FLOAT_EQ(pitch, 0.5f);
}

TEST(VelocityHeading, APartShareTurnsAPartOfTheWay)
{
	float pitch = 0.0f;
	const glm::vec3 velocity {0.0f, 0.0f, 50.0f};
	const auto way = script_camera::HeadingAndPitchFromPoints(glm::vec3(0.0f), velocity);
	// 50 units a second for 20 milliseconds is a share of 0.2
	const float heading = script_camera::TurnTowardVelocity(0.0f, velocity, 20, pitch);
	EXPECT_NEAR(heading, cannon_aim::WrapAngle(cannon_aim::WrapAngle(way.heading) * 0.2f), 1.0e-5f);
}

TEST(VelocityHeading, AThingThatWalksMovesByTheChangeOfItsPlaceInATurn)
{
	EXPECT_EQ(script_camera::VelocityOfTurn({10.0f, 5.0f, 2.0f}, {10.5f, 5.0f, 1.75f}), glm::vec3(5.0f, 0.0f, -2.5f));
	EXPECT_EQ(script_camera::VelocityOfTurn({1.0f, 2.0f, 3.0f}, {1.0f, 2.0f, 3.0f}), glm::vec3(0.0f));
}

TEST(CannonAim, ASavedCannonViewComesBackWithItsAimAndPower)
{
	ScriptCameraModel camera({0.0f, 50.0f, 0.0f}, {0.0f, 40.0f, 20.0f}, FlatLand);
	camera.StartCannonView(cannon_aim::k_ScriptLimits);
	EXPECT_TRUE(camera.SetCannonStrength(0.75f));
	const auto saved = camera.GetSavedIsleViews();
	ScriptCameraModel loaded({0.0f, 50.0f, 0.0f}, {0.0f, 40.0f, 20.0f}, FlatLand);
	EXPECT_FALSE(loaded.InCannonView());
	loaded.RestoreIsleViews(saved);
	ASSERT_TRUE(loaded.InCannonView());
	EXPECT_FLOAT_EQ(loaded.GetCannonAim()->strength, 0.75f);
	EXPECT_FLOAT_EQ(loaded.GetCannonAim()->startHeading, camera.GetCannonAim()->startHeading);
	loaded.RestoreIsleViews({});
	EXPECT_FALSE(loaded.InCannonView());
}

TEST(CannonAim, TheCannonCameraGoesWhereTheScriptSendsIt)
{
	ScriptCameraModel camera({0.0f, 50.0f, 0.0f}, {0.0f, 40.0f, 20.0f}, FlatLand);
	camera.StartCannonView(cannon_aim::k_ScriptLimits);
	EXPECT_TRUE(camera.Arrived());
	// The cannon goes along the road for 30 seconds, so it does not arrive at once
	camera.MoveOrigin({60.0f, 50.0f, 0.0f}, 30.0f);
	EXPECT_FALSE(camera.Arrived());
	EXPECT_TRUE(camera.InCannonView());
}
