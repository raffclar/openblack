/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>
#include <vector>

#include <glm/mat4x4.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureSpellLooks.h"

using namespace openblack::creature_spell_looks;

namespace
{
/// A pose of two bones, told apart by the number in the corner of each
std::array<glm::mat4, 2> PoseNumbered(float number)
{
	std::array<glm::mat4, 2> pose {glm::mat4(1.0f), glm::mat4(1.0f)};
	pose[0][3][0] = number;
	pose[1][3][0] = number;
	return pose;
}

float NumberOf(const Copy& copy)
{
	return copy.bones[0][3][0];
}
} // namespace

TEST(CreatureSpellLooks, TheTrailShowsNoCopyUntilItKeepsMoreThanSixPoses)
{
	Trail trail;
	for (int step = 0; step < 6; ++step)
	{
		trail.Step(PoseNumbered(static_cast<float>(step)), true);
	}
	EXPECT_TRUE(trail.Copies().empty());
	trail.Step(PoseNumbered(6.0f), true);
	const auto copies = trail.Copies();
	ASSERT_EQ(copies.size(), 1u);
	// The copy shows the pose six steps before the last one
	EXPECT_FLOAT_EQ(NumberOf(copies[0]), 0.0f);
	EXPECT_EQ(copies[0].alpha, 150);
}

TEST(CreatureSpellLooks, AFullTrailShowsThreeCopiesThatFadeWithAge)
{
	Trail trail;
	for (int step = 0; step < 30; ++step)
	{
		trail.Step(PoseNumbered(static_cast<float>(step)), true);
	}
	EXPECT_EQ(trail.Count(), k_TrailSteps);
	const auto copies = trail.Copies();
	ASSERT_EQ(copies.size(), 3u);
	EXPECT_FLOAT_EQ(NumberOf(copies[0]), 23.0f);
	EXPECT_FLOAT_EQ(NumberOf(copies[1]), 17.0f);
	EXPECT_FLOAT_EQ(NumberOf(copies[2]), 11.0f);
	EXPECT_EQ(copies[0].alpha, 150);
	EXPECT_EQ(copies[1].alpha, 100);
	EXPECT_EQ(copies[2].alpha, 50);
}

TEST(CreatureSpellLooks, AfterFastTheTrailForgetsOnePoseEachStep)
{
	Trail trail;
	for (int step = 0; step < 24; ++step)
	{
		trail.Step(PoseNumbered(static_cast<float>(step)), true);
	}
	trail.Step(PoseNumbered(99.0f), false);
	EXPECT_EQ(trail.Count(), 23u);
	// The poses stay where they are: the newest copy still shows the pose six steps before the last kept pose
	EXPECT_FLOAT_EQ(NumberOf(trail.Copies()[0]), 17.0f);
	for (int step = 0; step < 30; ++step)
	{
		trail.Step(PoseNumbered(99.0f), false);
	}
	EXPECT_TRUE(trail.Empty());
	trail.Step(PoseNumbered(1.0f), true);
	trail.Forget();
	EXPECT_TRUE(trail.Empty());
}

TEST(CreatureSpellLooks, TheTintOfTheCopiesIsTheSkinMadeBright)
{
	EXPECT_EQ(TrailTint(std::nullopt), glm::u8vec3(255));
	EXPECT_EQ(TrailTint(glm::u8vec3(0)), glm::u8vec3(255));
	EXPECT_EQ(TrailTint(glm::u8vec3(100, 50, 10)), glm::u8vec3(255, 127, 25));
}

TEST(CreatureSpellLooks, AStrongShieldFlashesAndThenPulses)
{
	Shield shield;
	shield.Add(true);
	const auto layers = shield.Layers();
	ASSERT_TRUE(layers[0].has_value());
	ASSERT_TRUE(layers[1].has_value());
	EXPECT_EQ(layers[0]->kind, LayerKind::Flash);
	EXPECT_FLOAT_EQ(layers[0]->amount, 1.0f);
	EXPECT_EQ(layers[1]->kind, LayerKind::Pulse);
	EXPECT_FLOAT_EQ(layers[1]->amount, 0.0f);
	// After one second the flash is at 0.8 and the pulse at 0.5
	shield.Step(1000.0f);
	EXPECT_NEAR(layers[0]->amount, 0.8f, 1e-5f);
	EXPECT_NEAR(layers[1]->amount, 0.5f, 1e-5f);
	// The pulse stays whole, and the flash goes after five seconds
	shield.Step(5000.0f);
	EXPECT_FALSE(layers[0].has_value());
	EXPECT_FLOAT_EQ(layers[1]->amount, 1.0f);
	EXPECT_FLOAT_EQ(layers[1]->rate, 0.0f);
}

TEST(CreatureSpellLooks, ANewShieldStopsTheOldPulseAtOnce)
{
	Shield shield;
	shield.Add(false);
	shield.Step(300.0f);
	shield.Add(true);
	const auto layers = shield.Layers();
	// The old pulse is gone, the flash takes its place and the new pulse comes after it
	EXPECT_EQ(layers[0]->kind, LayerKind::Flash);
	EXPECT_EQ(layers[1]->kind, LayerKind::Pulse);
	EXPECT_FLOAT_EQ(layers[1]->amount, 0.0f);
}

TEST(CreatureSpellLooks, ThePulseFadesOutWhenTheAntiSpellWearsOff)
{
	Shield shield;
	shield.Add(false);
	shield.Step(3000.0f);
	shield.FadeOut();
	EXPECT_FLOAT_EQ(shield.Layers()[0]->rate, -0.021f);
	shield.Step(4000.0f);
	EXPECT_FALSE(shield.Empty());
	shield.Step(1000.0f);
	EXPECT_TRUE(shield.Empty());
}

TEST(CreatureSpellLooks, TheFlashGrowsAndFliesApartAsItFades)
{
	const auto whole = LookOf({.kind = LayerKind::Flash, .time = 0.0f, .amount = 1.0f, .rate = -0.02f});
	EXPECT_EQ(whole.alpha, 255);
	EXPECT_FLOAT_EQ(whole.push, 0.0f);
	EXPECT_FLOAT_EQ(whole.spread, 0.0f);
	EXPECT_FALSE(whole.colour.has_value());
	const auto half = LookOf({.kind = LayerKind::Flash, .time = 25.0f, .amount = 0.5f, .rate = -0.02f});
	EXPECT_EQ(half.alpha, 63);
	// (1 - 0.125) x 200 = 175, a quarter of it, and a quarter of 165
	EXPECT_FLOAT_EQ(half.push, 43.75f);
	EXPECT_FLOAT_EQ(half.spread, 41.25f);
}

TEST(CreatureSpellLooks, ThePulseSwellsAndTurnsThroughTheColours)
{
	const auto start = LookOf({.kind = LayerKind::Pulse, .time = 0.0f, .amount = 1.0f, .rate = 0.0f});
	EXPECT_FLOAT_EQ(start.push, 4.0f);
	ASSERT_TRUE(start.colour.has_value());
	// sin(0) = 0, sin(120 degrees) x 60 = 51.96, sin(-120 degrees) x 60 = -51.96, towards zero
	EXPECT_EQ(*start.colour, glm::u8vec3(190, 241, 139));
	const auto later = LookOf({.kind = LayerKind::Pulse, .time = 5.0f, .amount = 0.5f, .rate = 0.0f});
	EXPECT_NEAR(later.push, (std::sin(1.5f) * 3.0f + 4.0f) * 0.5f, 1e-5f);
	EXPECT_EQ(later.alpha, 63);
}

TEST(CreatureSpellLooks, EachCornerOfTheFlashKnowsItsWholeTriangle)
{
	const std::array<uint16_t, 8> indices {4, 5, 6, 6, 5, 7, 9, 9};
	const auto corners = FlashCorners(indices);
	// Two whole triangles make six corners. The two indices at the end make none.
	ASSERT_EQ(corners.size(), 6U);
	const std::array<uint16_t, 3> first {4, 5, 6};
	const std::array<uint16_t, 3> second {6, 5, 7};
	EXPECT_EQ(corners[0], (FlashCorner {.triangle = first, .slot = 0}));
	EXPECT_EQ(corners[1], (FlashCorner {.triangle = first, .slot = 1}));
	EXPECT_EQ(corners[2], (FlashCorner {.triangle = first, .slot = 2}));
	EXPECT_EQ(corners[3], (FlashCorner {.triangle = second, .slot = 0}));
	EXPECT_EQ(corners[5], (FlashCorner {.triangle = second, .slot = 2}));
}

TEST(CreatureSpellLooks, AVertexTheShaderCannotReadMakesNoFlashCorners)
{
	const std::array<uint16_t, 3> indices {0, 1, 0x8000};
	EXPECT_TRUE(FlashCorners(indices).empty());
	EXPECT_TRUE(FlashCorners({}).empty());
}
