/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <gtest/gtest.h>

#include "Physics/WaterCannonRules.h"
#include "ScriptHeaders/ScriptPropertyRules.h"

namespace cannon = openblack::water_cannon;

TEST(WaterCannon, TheMiddleOfTheScreenAimsStraightAtThePlaceThatTheCannonFaces)
{
	const auto aim = cannon::AimAt(0.5f, 0.5f);
	EXPECT_FLOAT_EQ(aim.across, 0.0f);
	EXPECT_FLOAT_EQ(aim.up, 0.0f);
	// The cannon faces a point 30 metres along x and 40 metres along z
	const float angle = openblack::script::property_rules::FacingAngle({100.0f, 200.0f}, {130.0f, 240.0f});
	const auto velocity = cannon::ShotVelocity(angle, aim);
	EXPECT_NEAR(velocity.x, 48.0f, 1e-3f);
	EXPECT_NEAR(velocity.y, 0.0f, 1e-3f);
	EXPECT_NEAR(velocity.z, 64.0f, 1e-3f);
}

TEST(WaterCannon, TheEdgesOfTheScreenAreTheLimitsOfTheAim)
{
	const auto topLeft = cannon::AimAt(-2.0f, -2.0f);
	EXPECT_FLOAT_EQ(topLeft.across, 1.0f);
	EXPECT_FLOAT_EQ(topLeft.up, 0.5f);
	const auto bottomRight = cannon::AimAt(3.0f, 3.0f);
	EXPECT_FLOAT_EQ(bottomRight.across, -1.0f);
	EXPECT_FLOAT_EQ(bottomRight.up, -0.5f);
	// A sixth of a turn to each side, and at most 22.5 metres a second up or down
	EXPECT_NEAR(cannon::BarrelAngle(1.0f, topLeft), 1.0f + 1.0471976f, 1e-6f);
	EXPECT_NEAR(cannon::BarrelAngle(1.0f, bottomRight), 1.0f - 1.0471976f, 1e-6f);
	EXPECT_FLOAT_EQ(cannon::ShotVelocity(0.0f, topLeft).y, 22.5f);
	EXPECT_FLOAT_EQ(cannon::ShotVelocity(0.0f, bottomRight).y, -22.5f);
}

TEST(WaterCannon, ItFiresEightShotsAndThenPausesForFiveTurns)
{
	cannon::Burst burst {.pauseTurn = 10};
	// In the pause it does not fire
	EXPECT_FALSE(cannon::Fire(burst, 15).has_value());
	uint32_t turn = 16;
	for (uint32_t shot = 1; shot <= 8; ++shot, ++turn)
	{
		const auto next = cannon::Fire(burst, turn);
		ASSERT_TRUE(next.has_value()) << "shot " << shot;
		burst = *next;
	}
	EXPECT_EQ(burst.pauseTurn, 23u);
	EXPECT_EQ(burst.shots, 0u);
	EXPECT_FALSE(cannon::Fire(burst, 28).has_value());
	EXPECT_TRUE(cannon::Fire(burst, 29).has_value());
}

TEST(WaterCannon, AShotGoesWhenItComesToTheLand)
{
	EXPECT_TRUE(cannon::ShotStays(true, 5.0f, 100.0f));
	EXPECT_FALSE(cannon::ShotStays(true, 0.0f, 100.0f));
	EXPECT_FALSE(cannon::ShotStays(false, 5.0f, 100.0f));
	EXPECT_TRUE(cannon::ShotStays(false, 0.0f, 0.5f));
}

TEST(WaterCannon, AShotHitsADolphinNearerThanTwelveMetres)
{
	EXPECT_TRUE(cannon::Hits({11.9f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}));
	EXPECT_FALSE(cannon::Hits({0.0f, 12.0f, 0.0f}, {0.0f, 0.0f, 0.0f}));
}

TEST(WaterCannon, TheBarrelTurnsAboutAPointAboveTheBase)
{
	const auto pivot = cannon::BarrelPivot({10.0f, 1.0f, 20.0f}, glm::mat3(1.0f), cannon::k_Scale);
	EXPECT_NEAR(pivot.x, 11.0f, 1e-6f);
	EXPECT_NEAR(pivot.y, 3.1f, 1e-6f);
	EXPECT_NEAR(pivot.z, 20.0f, 1e-6f);
}

TEST(WaterCannon, TheMarkIsWhereTheShotComesToTheLand)
{
	const auto flat = [](glm::vec2 /*xz*/) { return 0.0f; };
	// From 20 metres up with no speed up, a shot falls for some two seconds: the land is looked for each 0.06 seconds
	const auto point = cannon::LandingPoint({0.0f, 20.0f, 0.0f}, {80.0f, 0.0f, 0.0f}, flat);
	EXPECT_FLOAT_EQ(point.y, 0.0f);
	EXPECT_GT(point.x, 160.0f);
	EXPECT_LT(point.x, 167.0f);
	EXPECT_FLOAT_EQ(point.z, 0.0f);
	// The first second does not look for the land
	EXPECT_GT(cannon::LandingPoint({0.0f, 1.0f, 0.0f}, {80.0f, -22.5f, 0.0f}, flat).x, 80.0f);
}

TEST(WaterCannon, TheArrowsOfTheMarkCloseInThreeSeconds)
{
	EXPECT_FLOAT_EQ(cannon::MarkAt(3000).arrowSize, 15.0f);
	EXPECT_FLOAT_EQ(cannon::MarkAt(1500).arrowSize, 7.5f);
	EXPECT_NEAR(cannon::MarkAt(3000).arrowOpacity, 5.0f / 255.0f, 1e-6f);
	EXPECT_FLOAT_EQ(cannon::MarkAt(0).arrowOpacity, 1.0f);
	EXPECT_GT(cannon::MarkAt(0).arrowSize, 0.0f);
}

TEST(WaterCannon, ADropFallsAndJumpsFromTheLandAtHalfItsSpeed)
{
	const auto flat = [](glm::vec2 /*xz*/) { return 0.0f; };
	const auto high =
	    cannon::StepDrop({.position = {0.0f, 10.0f, 0.0f}, .velocity = {1.0f, 0.0f, 0.0f}, .life = 2.0f}, 0.1f, flat);
	EXPECT_NEAR(high.velocity.y, -0.98f, 1e-5f);
	EXPECT_NEAR(high.position.y, 9.902f, 1e-5f);
	EXPECT_NEAR(high.life, 1.9f, 1e-6f);
	const auto low =
	    cannon::StepDrop({.position = {0.0f, 0.1f, 0.0f}, .velocity = {0.0f, -9.02f, 0.0f}, .life = 1.0f}, 0.1f, flat);
	EXPECT_FLOAT_EQ(low.position.y, 0.0f);
	EXPECT_NEAR(low.velocity.y, 5.0f, 1e-5f);
}

TEST(WaterCannon, ADropGetsSmallerInItsLastSecondAndFades)
{
	EXPECT_FLOAT_EQ(cannon::DropSize({.life = 2.0f, .size = 0.3f}), 0.3f);
	EXPECT_FLOAT_EQ(cannon::DropSize({.life = 0.5f, .size = 0.3f}), 0.15f);
	EXPECT_FLOAT_EQ(cannon::DropOpacity(2.0f), 128.0f / 255.0f);
	EXPECT_FLOAT_EQ(cannon::DropOpacity(-1.0f), 0.0f);
}
