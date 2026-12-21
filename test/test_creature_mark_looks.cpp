/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <tuple>

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureMarkLooks.h"
#include "ScriptHeaders/IsleScriptMarkRules.h"

using namespace openblack;
using namespace openblack::creature_mark_looks;
using namespace openblack::script::isle_marks;

namespace
{
const Random k_Middle = [](float low, float high) { return (low + high) / 2.0f; };
constexpr std::array<glm::vec3, HandLights::k_Hands> k_Hands {glm::vec3(1.0f, 2.0f, 3.0f), glm::vec3(4.0f, 5.0f, 6.0f)};

void ExpectNear(const glm::vec3& value, const glm::vec3& expected)
{
	EXPECT_NEAR(value.x, expected.x, 1e-4f);
	EXPECT_NEAR(value.y, expected.y, 1e-4f);
	EXPECT_NEAR(value.z, expected.z, 1e-4f);
}
} // namespace

TEST(CreatureMarkLooks, TheFighterMarkShowsOnlyInADuel)
{
	EXPECT_EQ(ShownMarks(0, true, false, 0.0f), (Shown {}));
	EXPECT_EQ(ShownMarks(k_FighterBit, false, false, 0.0f), (Shown {}));
	EXPECT_EQ(ShownMarks(k_FighterBit, true, false, 0.0f), (Shown {.handLights = true}));
	EXPECT_EQ(ShownMarks(k_FighterAlwaysBit, false, false, 0.0f), (Shown {.handLights = true}));
	EXPECT_EQ(ShownMarks(k_BrotherhoodBit, false, false, 0.0f), (Shown {.band = true}));
}

TEST(CreatureMarkLooks, AnInvisibleCreatureHidesItsMarks)
{
	constexpr uint8_t k_All = k_BrotherhoodBit | k_FighterAlwaysBit;
	EXPECT_EQ(ShownMarks(k_All, false, true, 0.75f), (Shown {}));
	EXPECT_EQ(ShownMarks(k_All, false, true, k_HiddenFizz), (Shown {.band = true, .handLights = true}));
	// A creature that fizzes for another reason keeps its marks
	EXPECT_EQ(ShownMarks(k_All, false, false, 0.75f), (Shown {.band = true, .handLights = true}));
}

TEST(CreatureMarkLooks, EachSpeciesHasTheBandOnItsOwnLimb)
{
	EXPECT_EQ(BandOf(CreatureType::GiantApe).limb, Limb::RightHand);
	EXPECT_EQ(BandOf(CreatureType::Mandrill).limb, Limb::LeftHand);
	EXPECT_EQ(BandOf(CreatureType::Lion).limb, Limb::LeftFoot);
	EXPECT_EQ(BandOf(CreatureType::Chicken).limb, Limb::LeftFoot);
	for (int32_t species = 1; species < static_cast<int32_t>(CreatureType::_COUNT); ++species)
	{
		const auto band = BandOf(static_cast<CreatureType>(species));
		// The shares of the two bones make one point between them
		EXPECT_FLOAT_EQ(band.limbShare + band.otherShare, 1.0f) << species;
		EXPECT_GT(band.size, 0.0f) << species;
	}
}

TEST(CreatureMarkLooks, TheBandIsBetweenTheTwoBonesInMirrorImage)
{
	glm::mat4 limb(1.0f);
	limb[0][0] = 2.0f;
	limb[1][1] = 2.0f;
	limb[2][2] = 2.0f;
	limb[3] = glm::vec4(10.0f, 0.0f, 0.0f, 1.0f);
	const auto model = BandMatrix(BandOf(CreatureType::GiantApe), limb, glm::vec3(20.0f, 0.0f, 0.0f), 0.5f);
	ExpectNear(glm::vec3(model[3]), {17.0f, 0.0f, 0.0f});
	// The size of the limb has no effect: the axes are one long, times 4 times the scale of the creature
	ExpectNear(glm::vec3(model[0]), {2.0f, 0.0f, 0.0f});
	ExpectNear(glm::vec3(model[1]), {0.0f, 2.0f, 0.0f});
	ExpectNear(glm::vec3(model[2]), {0.0f, 0.0f, -2.0f});
	// The band of the chicken moves down and along its back axis, which is in mirror image
	const auto chicken = BandMatrix(BandOf(CreatureType::Chicken), limb, glm::vec3(20.0f, 0.0f, 0.0f), 0.5f);
	ExpectNear(glm::vec3(chicken[3]), {15.0f, -0.399998f, 0.199999f});
	EXPECT_NEAR(glm::length(glm::vec3(chicken[0])), 1.0f, 1e-4f);
}

TEST(CreatureMarkLooks, EachHandHasALightAndLeavesATrail)
{
	HandLights lights(k_Middle);
	const auto first = lights.Step(20, k_Hands, 0.5f, k_Middle);
	ASSERT_EQ(first.size(), 2U);
	ExpectNear(first[0].position, k_Hands[0]);
	ExpectNear(first[1].position, k_Hands[1]);
	EXPECT_EQ(first[0].alpha, 100);
	EXPECT_NEAR(first[0].halfWidth, 0.35f * 4.0f, 1e-5f);
	// 100 ms are not enough, and more than 100 ms leave one light at each hand
	EXPECT_EQ(lights.Step(80, k_Hands, 0.5f, k_Middle).size(), 2U);
	const auto trail = lights.Step(1, k_Hands, 0.5f, k_Middle);
	ASSERT_EQ(trail.size(), 4U);
	ExpectNear(trail[2].position, k_Hands[0]);
	ExpectNear(trail[3].position, k_Hands[1]);
	EXPECT_EQ(trail[2].alpha, 0);
}

TEST(CreatureMarkLooks, ALightOfATrailBecomesBrighterThenGoesOut)
{
	HandLights lights(k_Middle);
	std::ignore = lights.Step(101, k_Hands, 1.0f, k_Middle);
	// Another 400 ms: the first lights are 501 ms old, in the middle of their life
	const auto middle = lights.Step(400, k_Hands, 1.0f, k_Middle);
	ASSERT_EQ(middle.size(), 6U);
	EXPECT_EQ(middle[2].alpha, 49);
	EXPECT_NEAR(middle[2].halfWidth, (0.0501f + 0.3f) * 8.0f, 1e-4f);
	// After 1000 ms a light is gone
	const auto late = lights.Step(500, k_Hands, 1.0f, k_Middle);
	EXPECT_EQ(late.size(), 6U);
}

TEST(CreatureMarkLooks, TheTrailNeverHasMoreThanItsLights)
{
	HandLights lights(k_Middle);
	size_t most = 0;
	for (int step = 0; step < 100; ++step)
	{
		most = std::max(most, lights.Step(101, k_Hands, 1.0f, k_Middle).size());
	}
	EXPECT_LE(most, HandLights::k_Count);
	// A paused game leaves the lights as they are
	const auto before = lights.Step(0, k_Hands, 1.0f, k_Middle);
	EXPECT_EQ(lights.Step(0, k_Hands, 1.0f, k_Middle), before);
}
