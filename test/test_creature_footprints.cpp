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
#include <bit>
#include <numbers>
#include <optional>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureAudio.h"
#include "Creature/CreatureFootprints.h"

using namespace openblack;
using namespace openblack::creature_footprints;

namespace
{
constexpr float k_Epsilon = 1e-4f;
constexpr float k_Pi = std::numbers::pi_v<float>;

/// Land that slopes up along x
float Slope(float x, float /*z*/)
{
	return 0.5f * x;
}

void ExpectNear(const glm::vec3& actual, const glm::vec3& expected)
{
	EXPECT_NEAR(actual.x, expected.x, k_Epsilon);
	EXPECT_NEAR(actual.y, expected.y, k_Epsilon);
	EXPECT_NEAR(actual.z, expected.z, k_Epsilon);
}

void ExpectNear(const glm::vec2& actual, const glm::vec2& expected)
{
	EXPECT_NEAR(actual.x, expected.x, k_Epsilon);
	EXPECT_NEAR(actual.y, expected.y, k_Epsilon);
}

Footprint PrintWithAlpha(uint8_t alpha)
{
	Footprint print {};
	print.alpha = alpha;
	return print;
}
} // namespace

TEST(CreatureFootprints, FootstepsLeavePrints)
{
	EXPECT_FALSE(creature_audio::IsFootstep(audio::SoundAction::BreatheOut));
	EXPECT_TRUE(creature_audio::IsFootstep(audio::SoundAction::FootstepLight));
	EXPECT_TRUE(creature_audio::IsFootstep(audio::SoundAction::FootstepNormal));
	EXPECT_TRUE(creature_audio::IsFootstep(audio::SoundAction::FootStamp));
	EXPECT_FALSE(creature_audio::IsFootstep(audio::SoundAction::Scream));
}

TEST(CreatureFootprints, SpeciesCells)
{
	EXPECT_EQ(PrintOf(CreatureType::GiantApe, false), (SpeciesPrint {.cell = 0, .scale = 2.0f}));
	EXPECT_EQ(PrintOf(CreatureType::Unknown, false), (SpeciesPrint {.cell = 0, .scale = 2.0f}));
	for (const auto species : {CreatureType::Chimp, CreatureType::Ogre, CreatureType::Mandrill, CreatureType::Gorilla})
	{
		EXPECT_EQ(PrintOf(species, false), (SpeciesPrint {.cell = 0, .scale = 1.0f}));
	}
	for (const auto species : {CreatureType::Tiger, CreatureType::Leopard, CreatureType::Wolf, CreatureType::Lion})
	{
		EXPECT_EQ(PrintOf(species, false), (SpeciesPrint {.cell = 4, .scale = 1.0f}));
	}
	for (const auto species : {CreatureType::Cow, CreatureType::Sheep, CreatureType::Rhino})
	{
		EXPECT_EQ(PrintOf(species, false), (SpeciesPrint {.cell = 2, .scale = 1.0f}));
	}
	EXPECT_EQ(PrintOf(CreatureType::Horse, false).cell, 3);
	EXPECT_EQ(PrintOf(CreatureType::BrownBear, false).cell, 1);
	EXPECT_EQ(PrintOf(CreatureType::PolarBear, false).cell, 1);
	EXPECT_EQ(PrintOf(CreatureType::Tortoise, false).cell, 5);
	EXPECT_EQ(PrintOf(CreatureType::Zebra, false).cell, 6);
}

TEST(CreatureFootprints, AprilFoolsSmileyKeepsTheSpeciesSize)
{
	EXPECT_EQ(PrintOf(CreatureType::Tiger, true), (SpeciesPrint {.cell = k_SmileyCell, .scale = 1.0f}));
	EXPECT_EQ(PrintOf(CreatureType::GiantApe, true), (SpeciesPrint {.cell = k_SmileyCell, .scale = 2.0f}));
	EXPECT_TRUE(IsAprilFools(4, 1));
	EXPECT_FALSE(IsAprilFools(4, 2));
	EXPECT_FALSE(IsAprilFools(1, 4));
}

TEST(CreatureFootprints, PrintSize)
{
	EXPECT_EQ(PrintSize(1.0f, PrintOf(CreatureType::Tiger, false)), 4.0f);
	EXPECT_EQ(PrintSize(1.5f, PrintOf(CreatureType::Cow, false)), 6.0f);
	EXPECT_EQ(PrintSize(1.0f, PrintOf(CreatureType::GiantApe, false)), 8.0f);
}

TEST(CreatureFootprints, FarCornersRoundAsTheGameTurnsThem)
{
	// The game turns the corners with one matrix about the foot. Far from the map's origin, its rounding puts the first
	// and last corners a little from the foot plus the turned offset.
	const auto print = MakeFootprint({2503.7f, 0.0f, 3121.3f}, 1.0f, 6.0f, 2, false, [](float, float) { return 0.0f; });
	constexpr std::array<std::pair<uint32_t, uint32_t>, 4> k_Bits = {{
	    {0x451C5368u, 0x45430C21u},
	    {0x451C7287u, 0x45433C99u},
	    {0x451CA2FFu, 0x45431D79u},
	    {0x451C83E0u, 0x4542ED01u},
	}};
	for (size_t i = 0; i < k_Bits.size(); ++i)
	{
		EXPECT_EQ(std::bit_cast<uint32_t>(print.corners.at(i).x), k_Bits.at(i).first) << i;
		EXPECT_EQ(std::bit_cast<uint32_t>(print.corners.at(i).z), k_Bits.at(i).second) << i;
	}
}

TEST(CreatureFootprints, LowerFootGetsThePrint)
{
	const Foot right {.position = {0.0f, 1.0f, 0.0f}, .yaw = 0.0f};
	const Foot lowLeft {.position = {1.0f, 0.5f, 0.0f}, .yaw = 0.0f};
	const Foot highLeft {.position = {1.0f, 1.5f, 0.0f}, .yaw = 0.0f};
	EXPECT_TRUE(LeftIsLower(right, lowLeft));
	EXPECT_FALSE(LeftIsLower(right, highLeft));
	// Level feet favour the right
	EXPECT_FALSE(LeftIsLower(right, Foot {.position = {1.0f, 1.0f, 0.0f}, .yaw = 0.0f}));
}

TEST(CreatureFootprints, APrintComesFromThePoseThatTheLastFrameDrew)
{
	const auto pose = [](float height) {
		return Feet {.right = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, height, 0.0f)),
		             .left = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, height + 1.0f, 0.0f))};
	};
	// The pose of this turn moved the feet. The print still comes from the pose that the last frame drew.
	const auto drawn = FeetForPrint(pose(2.0f), pose(5.0f));
	ASSERT_TRUE(drawn.has_value());
	ExpectNear(FootOf(drawn->right).position, {0.0f, 2.0f, 0.0f});
	// No frame drew the creature yet: the print comes from its pose now
	const auto now = FeetForPrint(std::nullopt, pose(5.0f));
	ASSERT_TRUE(now.has_value());
	ExpectNear(FootOf(now->right).position, {0.0f, 5.0f, 0.0f});
	// A creature with no feet lays no print
	EXPECT_FALSE(FeetForPrint(std::nullopt, std::nullopt).has_value());
}

TEST(CreatureFootprints, FootReadFromItsMatrix)
{
	const auto world = glm::translate(glm::mat4(1.0f), glm::vec3(3.0f, 4.0f, 5.0f)) * glm::eulerAngleYXZ(0.7f, 0.2f, 0.1f) *
	                   glm::scale(glm::mat4(1.0f), glm::vec3(2.0f));
	const auto foot = FootOf(world);
	ExpectNear(foot.position, {3.0f, 4.0f, 5.0f});
	// A turn about y of t takes the z axis to (sin t, 0, cos t), which the game's yaw reads as -t
	const auto turned = FootOf(glm::eulerAngleY(0.7f));
	EXPECT_NEAR(turned.yaw, -0.7f, k_Epsilon);
	EXPECT_NEAR(FootOf(glm::mat4(1.0f)).yaw, 0.0f, k_Epsilon);
	// Pitch and roll after the turn leave the yaw as it is, and so does the scale
	EXPECT_NEAR(foot.yaw, turned.yaw, k_Epsilon);
}

TEST(CreatureFootprints, UnturnedPrint)
{
	const auto print = MakeFootprint({10.0f, 0.0f, 20.0f}, 0.0f, 1.0f, 4, false, Slope);
	ExpectNear(print.corners[0], {9.7f, Slope(9.7f, 0.0f) + k_Lift, 20.3f});
	ExpectNear(print.corners[1], {10.3f, Slope(10.3f, 0.0f) + k_Lift, 20.3f});
	ExpectNear(print.corners[2], {10.3f, Slope(10.3f, 0.0f) + k_Lift, 19.7f});
	ExpectNear(print.corners[3], {9.7f, Slope(9.7f, 0.0f) + k_Lift, 19.7f});
	EXPECT_EQ(print.alpha, k_StartAlpha);
	// The cat's paw, the fifth cell of the top row
	ExpectNear(print.uvs[0], {0.5f, 0.0f});
	ExpectNear(print.uvs[1], {0.625f, 0.0f});
	ExpectNear(print.uvs[2], {0.625f, 0.125f});
	ExpectNear(print.uvs[3], {0.5f, 0.125f});
}

TEST(CreatureFootprints, TurnedAndSizedPrint)
{
	// A quarter turn takes the picture's +x to +z; a size of 4 puts the corners 1.2 out
	const auto print = MakeFootprint({0.0f, 7.0f, 0.0f}, k_Pi / 2.0f, 4.0f, 0, false, [](float, float) { return 3.0f; });
	ExpectNear(print.corners[0], {-1.2f, 3.15f, -1.2f});
	ExpectNear(print.corners[1], {-1.2f, 3.15f, 1.2f});
	ExpectNear(print.corners[2], {1.2f, 3.15f, 1.2f});
	ExpectNear(print.corners[3], {1.2f, 3.15f, -1.2f});
}

TEST(CreatureFootprints, LeftFootFlipsThePicture)
{
	const auto right = MakeFootprint({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, 2, false, Slope);
	const auto left = MakeFootprint({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, 2, true, Slope);
	for (size_t i = 0; i < 4; ++i)
	{
		ExpectNear(left.corners.at(i), right.corners.at(i));
		EXPECT_NEAR(left.uvs.at(i).x, right.uvs.at(i).x, k_Epsilon);
		EXPECT_NEAR(left.uvs.at(i).y, 0.125f - right.uvs.at(i).y, k_Epsilon);
	}
}

TEST(CreatureFootprints, FullTrailDropsNewPrints)
{
	Trail trail;
	for (size_t i = 0; i < k_Capacity; ++i)
	{
		EXPECT_TRUE(Add(trail, PrintWithAlpha(static_cast<uint8_t>(1 + (i % 100)))));
	}
	EXPECT_FALSE(Add(trail, PrintWithAlpha(77)));
	ASSERT_EQ(trail.prints.size(), k_Capacity);
	EXPECT_EQ(trail.prints.back().alpha, 1 + ((k_Capacity - 1) % 100));
}

TEST(CreatureFootprints, FadesInStepsOfAtLeast200Ms)
{
	Trail trail;
	Add(trail, PrintWithAlpha(k_StartAlpha));
	Fade(trail, 150.0f);
	EXPECT_EQ(trail.prints[0].alpha, k_StartAlpha);
	// 216 ms have gone by: 5.4 is taken off and the fraction dropped
	Fade(trail, 66.0f);
	EXPECT_EQ(trail.prints[0].alpha, 122);
	EXPECT_EQ(trail.sinceFadeMs, 0.0f);
	Fade(trail, 200.0f);
	EXPECT_EQ(trail.prints[0].alpha, 117);
}

TEST(CreatureFootprints, GoneInAboutFiveSeconds)
{
	Trail trail;
	Add(trail, PrintWithAlpha(k_StartAlpha));
	int frames = 0;
	while (!trail.prints.empty() && frames < 1000)
	{
		Fade(trail, 1000.0f / 30.0f);
		++frames;
	}
	const auto seconds = static_cast<float>(frames) / 30.0f;
	EXPECT_GT(seconds, 4.8f);
	EXPECT_LT(seconds, 5.6f);
}

TEST(CreatureFootprints, FadedPrintsAreTakenAwayInOrder)
{
	Trail trail;
	for (const uint8_t alpha : {3, 50, 4, 9, 2, 60})
	{
		Add(trail, PrintWithAlpha(alpha));
	}
	Fade(trail, 200.0f);
	ASSERT_EQ(trail.prints.size(), 3);
	EXPECT_EQ(trail.prints[0].alpha, 45);
	EXPECT_EQ(trail.prints[1].alpha, 4);
	EXPECT_EQ(trail.prints[2].alpha, 55);
	// A full trail has room again once prints have faded
	Trail full;
	for (size_t i = 0; i < k_Capacity; ++i)
	{
		Add(full, PrintWithAlpha(i == 0 ? 1 : k_StartAlpha));
	}
	Fade(full, 200.0f);
	EXPECT_TRUE(Add(full, PrintWithAlpha(k_StartAlpha)));
}

TEST(CreatureFootprints, NoTimeCountsWithoutPrints)
{
	Trail trail;
	Fade(trail, 150.0f);
	EXPECT_EQ(trail.sinceFadeMs, 0.0f);
	// The first print laid fades only after a full 200 ms of its own
	Add(trail, PrintWithAlpha(k_StartAlpha));
	Fade(trail, 100.0f);
	EXPECT_EQ(trail.prints[0].alpha, k_StartAlpha);
	Fade(trail, 100.0f);
	EXPECT_EQ(trail.prints[0].alpha, k_StartAlpha - 5);
	// The last print gone, the time stops at the fade that took it away
	Trail fading;
	Add(fading, PrintWithAlpha(1));
	Fade(fading, 200.0f);
	EXPECT_TRUE(fading.prints.empty());
	Fade(fading, 150.0f);
	EXPECT_EQ(fading.sinceFadeMs, 0.0f);
}

TEST(CreatureFootprints, APrintThatFallsBelowOneStaysUntilTheNextFade)
{
	Trail trail;
	for (const uint8_t alpha : {5, 6, 50})
	{
		Add(trail, PrintWithAlpha(alpha));
	}
	// 216 ms take 5.4 off: the first print falls below 0 and goes, the second falls to 0.6 and stays with an opacity of 0
	Fade(trail, 216.0f);
	ASSERT_EQ(trail.prints.size(), 2);
	EXPECT_EQ(trail.prints[0].alpha, 0);
	EXPECT_EQ(trail.prints[1].alpha, 44);
	// It still takes a place in the trail, and the next fade takes it away
	Fade(trail, 200.0f);
	ASSERT_EQ(trail.prints.size(), 1);
	EXPECT_EQ(trail.prints[0].alpha, 39);
	// A print that falls to exactly 0 goes at once
	Trail exact;
	Add(exact, PrintWithAlpha(5));
	Fade(exact, 200.0f);
	EXPECT_TRUE(exact.prints.empty());
}

TEST(CreatureFootprints, AFrameDrawsThePrintsBeforeItsOwnFade)
{
	Trail trail;
	Add(trail, PrintWithAlpha(k_StartAlpha));
	// The first frame keeps its game time. Its draw shows the print as it was.
	FadeAfterDraw(trail, 100.0f);
	EXPECT_EQ(trail.prints[0].alpha, k_StartAlpha);
	// The next frame fades by the time of the frame before, then lays a new print. Its draw shows both at full opacity.
	ApplyPendingFade(trail);
	Add(trail, PrintWithAlpha(k_StartAlpha));
	FadeAfterDraw(trail, 100.0f);
	ASSERT_EQ(trail.prints.size(), 2);
	EXPECT_EQ(trail.prints[0].alpha, k_StartAlpha);
	EXPECT_EQ(trail.prints[1].alpha, k_StartAlpha);
	// The frame after that shows both faded by the 200 ms of the two frames
	FadeAfterDraw(trail, 100.0f);
	EXPECT_EQ(trail.prints[0].alpha, k_StartAlpha - 5);
	EXPECT_EQ(trail.prints[1].alpha, k_StartAlpha - 5);
	EXPECT_EQ(trail.pendingFadeMs, 100.0f);
}
