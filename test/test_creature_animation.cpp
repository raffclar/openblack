/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>
#include <cstring>

#include <algorithm>
#include <array>
#include <bit>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <gtest/gtest.h>

#include "3D/SkeletalAnimation.h"
#include "Creature/CreatureAnimation.h"
#include "Creature/CreatureRig.h"

using namespace openblack;
using skeletal_animation::Animation;

namespace
{
constexpr float k_Tolerance = 1e-4f;

/// An animation of one bone turned about y and moved along x, a keyframe for each angle and distance
Animation OneBone(const std::vector<float>& yaws, const std::vector<float>& xs, uint32_t duration = 1000)
{
	Animation animation {.duration = duration, .looping = true, .rotatedJoints = {0}, .translatedJoints = {0}, .frames = {}};
	for (size_t i = 0; i < yaws.size(); ++i)
	{
		animation.frames.push_back({.eulerAngles = {glm::vec3(0.0f, yaws[i], 0.0f)}, .translations = {glm::vec3(xs[i], 0, 0)}});
	}
	return animation;
}
} // namespace

TEST(SkeletalAnimation, EulerAnglesRoundTrip)
{
	const glm::vec3 euler {0.3f, -0.7f, 1.1f};
	const auto back = skeletal_animation::EulerYXZ(skeletal_animation::RotationYXZ(euler));
	EXPECT_NEAR(back.x, euler.x, k_Tolerance);
	EXPECT_NEAR(back.y, euler.y, k_Tolerance);
	EXPECT_NEAR(back.z, euler.z, k_Tolerance);
}

TEST(SkeletalAnimation, CyclesWrapFromTheLastFrameToTheFirst)
{
	const auto animation = OneBone({0.0f, 1.0f}, {0.0f, 1.0f}, 1000);
	const auto halfway = skeletal_animation::FindFrames(animation, 250);
	EXPECT_EQ(halfway.from, 0u);
	EXPECT_EQ(halfway.to, 1u);
	EXPECT_NEAR(halfway.t, 0.5f, k_Tolerance);
	const auto wrapping = skeletal_animation::FindFrames(animation, 750);
	EXPECT_EQ(wrapping.from, 1u);
	EXPECT_EQ(wrapping.to, 0u);
}

TEST(SkeletalAnimation, SampledTranslationsReplaceTheRest)
{
	const auto animation = OneBone({0.0f, 0.0f}, {2.0f, 4.0f});
	const std::array<uint32_t, 1> parents {skeletal_animation::k_NoParent};
	const std::array<glm::mat4, 1> rest {glm::mat4(1.0f)};
	const auto skeleton = skeletal_animation::Skeleton::FromRestMatrices(parents, rest);
	const auto poses = skeletal_animation::SampleCycle(animation, animation, 250, skeleton);
	ASSERT_EQ(poses.size(), 1u);
	EXPECT_NEAR(poses[0].translation.x, 3.0f, k_Tolerance);
	const auto matrices = skeletal_animation::ComposeBoneMatrices(poses, parents);
	EXPECT_NEAR(matrices[0][3].x, 3.0f, k_Tolerance);
}

TEST(CreatureAnimation, NoWeightKeepsTheBase)
{
	const auto base = OneBone({0.2f}, {1.0f});
	const auto evil = OneBone({0.8f}, {5.0f});
	const auto blended = creature_animation::Blend(base, base, {.animation = &evil, .stand = &evil, .weight = 0.0f},
	                                               {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	EXPECT_NEAR(blended.frames[0].eulerAngles[0].y, 0.2f, k_Tolerance);
	EXPECT_NEAR(blended.frames[0].translations[0].x, 1.0f, k_Tolerance);
}

TEST(CreatureAnimation, FullWeightTakesTheVariant)
{
	const auto base = OneBone({0.2f}, {1.0f});
	const auto evil = OneBone({0.8f}, {5.0f});
	const auto blended = creature_animation::Blend(base, base, {.animation = &evil, .stand = &evil, .weight = 1.0f},
	                                               {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	EXPECT_NEAR(blended.frames[0].eulerAngles[0].y, 0.8f, k_Tolerance);
	EXPECT_NEAR(blended.frames[0].translations[0].x, 5.0f, k_Tolerance);
}

TEST(CreatureAnimation, TranslationsBlendLinearlyOnBothAxes)
{
	const auto base = OneBone({0.0f}, {0.0f});
	const auto good = OneBone({0.0f}, {4.0f});
	const auto fat = OneBone({0.0f}, {-2.0f});
	const auto blended = creature_animation::Blend(base, base, {.animation = &good, .stand = &good, .weight = 0.5f},
	                                               {.animation = &fat, .stand = &fat, .weight = 0.5f});
	EXPECT_NEAR(blended.frames[0].translations[0].x, 1.0f, k_Tolerance);
}

TEST(CreatureAnimation, RotationsBlendOnTheMatrices)
{
	// Halfway between two turns about y on the matrices' elements is the halfway turn, only shorter
	const auto base = OneBone({0.0f}, {0.0f});
	const auto evil = OneBone({0.6f}, {0.0f});
	const auto blended = creature_animation::Blend(base, base, {.animation = &evil, .stand = &evil, .weight = 0.5f},
	                                               {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	EXPECT_NEAR(blended.frames[0].eulerAngles[0].y, 0.3f, k_Tolerance);
}

TEST(CreatureAnimation, BonesAVariantDoesNotMoveTakeItsStand)
{
	const auto base = OneBone({0.0f}, {0.0f});
	const Animation variant {.duration = 1000, .looping = true, .rotatedJoints = {}, .translatedJoints = {}, .frames = {{}}};
	const auto stand = OneBone({0.0f}, {6.0f});
	const auto blended = creature_animation::Blend(base, base, {.animation = &variant, .stand = &stand, .weight = 1.0f},
	                                               {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	EXPECT_NEAR(blended.frames[0].translations[0].x, 6.0f, k_Tolerance);
}

// The base moves only bone 0. The evil variant also moves bone 1, so the blend moves bone 1 too.
TEST(CreatureAnimation, ABoneOnlyAVariantMovesIsInTheBlend)
{
	const Animation base {.duration = 1000,
	                      .looping = false,
	                      .rotatedJoints = {0},
	                      .translatedJoints = {0},
	                      .frames = {{.eulerAngles = {glm::vec3(0.0f)}, .translations = {glm::vec3(1.0f, 0.0f, 0.0f)}}}};
	const Animation baseStand {.duration = 1000,
	                           .looping = true,
	                           .rotatedJoints = {0, 1},
	                           .translatedJoints = {0, 1},
	                           .frames = {{.eulerAngles = {glm::vec3(0.0f), glm::vec3(0.0f, 0.2f, 0.0f)},
	                                       .translations = {glm::vec3(0.0f), glm::vec3(0.0f, 10.0f, 0.0f)}}}};
	const Animation evil {
	    .duration = 1000,
	    .looping = false,
	    .rotatedJoints = {1},
	    .translatedJoints = {1},
	    .frames = {{.eulerAngles = {glm::vec3(0.0f, 0.6f, 0.0f)}, .translations = {glm::vec3(0.0f, 2.0f, 0.0f)}}}};
	const auto full = creature_animation::Blend(base, baseStand, {.animation = &evil, .stand = &baseStand, .weight = 1.0f},
	                                            {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	ASSERT_EQ(full.rotatedJoints, (std::vector<uint32_t> {0, 1}));
	ASSERT_EQ(full.translatedJoints, (std::vector<uint32_t> {0, 1}));
	EXPECT_NEAR(full.frames[0].eulerAngles[1].y, 0.6f, k_Tolerance);
	EXPECT_NEAR(full.frames[0].translations[1].y, 2.0f, k_Tolerance);
	// Halfway, the base side of bone 1 is the base's stand
	const auto half = creature_animation::Blend(base, baseStand, {.animation = &evil, .stand = &baseStand, .weight = 0.5f},
	                                            {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	EXPECT_NEAR(half.frames[0].translations[1].y, 6.0f, k_Tolerance);
	// The variant does not move bone 0, so its side of bone 0 is its stand
	EXPECT_NEAR(half.frames[0].translations[0].x, 0.5f, k_Tolerance);
}

// A bone that a variant moves but that the base's stand does not give stays out of the blend
TEST(CreatureAnimation, ABoneTheBaseStandDoesNotGiveStaysOut)
{
	const auto base = OneBone({0.0f}, {0.0f});
	const Animation evil {.duration = 1000,
	                      .looping = false,
	                      .rotatedJoints = {3},
	                      .translatedJoints = {3},
	                      .frames = {{.eulerAngles = {glm::vec3(0.1f)}, .translations = {glm::vec3(1.0f)}}}};
	const auto blended = creature_animation::Blend(base, base, {.animation = &evil, .stand = &base, .weight = 1.0f},
	                                               {.animation = nullptr, .stand = nullptr, .weight = 0.0f});
	EXPECT_EQ(blended.rotatedJoints, (std::vector<uint32_t> {0}));
	EXPECT_EQ(blended.translatedJoints, (std::vector<uint32_t> {0}));
}

// The two pulls add first and the base last: two pulls of half a step at 1 give the next float, not 1
TEST(CreatureAnimation, ThePullsAddBeforeTheBase)
{
	const auto base = OneBone({0.0f}, {1.0f});
	const auto evil = OneBone({0.0f}, {2.0f});
	const auto fat = OneBone({0.0f}, {2.0f});
	const float halfStep = std::ldexp(1.0f, -24);
	const auto blended = creature_animation::Blend(base, base, {.animation = &evil, .stand = &evil, .weight = halfStep},
	                                               {.animation = &fat, .stand = &fat, .weight = halfStep});
	EXPECT_EQ(blended.frames[0].translations[0].x, std::nextafter(1.0f, 2.0f));
}

TEST(CreatureAnimation, AVariantWithoutItsOwnMovesByItsStand)
{
	const auto animation = OneBone({0.5f}, {1.0f});
	const auto baseStand = OneBone({0.1f}, {2.0f});
	const auto variantStand = OneBone({0.4f}, {3.5f});
	const auto adjusted = creature_animation::AdjustFromStand(animation, baseStand, variantStand);
	// Turned on by the difference between the stands, moved by the difference between them
	EXPECT_NEAR(adjusted.frames[0].eulerAngles[0].y, 0.8f, k_Tolerance);
	EXPECT_NEAR(adjusted.frames[0].translations[0].x, 2.5f, k_Tolerance);
}

TEST(CreatureAnimation, TheRestPoseBlendsAsTheBody)
{
	const std::array<glm::mat4, 1> base {glm::mat4(1.0f)};
	auto moved = glm::mat4(1.0f);
	moved[3] = glm::vec4(4.0f, 0.0f, 0.0f, 1.0f);
	const std::array<glm::mat4, 1> evil {moved};
	const auto rest = creature_animation::BlendRest(base, evil, 0.25f, base, 1.0f);
	EXPECT_NEAR(rest[0][3].x, 1.0f, k_Tolerance);
	EXPECT_NEAR(rest[0][3].w, 1.0f, k_Tolerance);
}

TEST(CreatureAnimation, TheRestPosePullsAddBeforeTheBase)
{
	// The game adds the two pulls first and then the base. The other order gives a different last bit here.
	const std::array<glm::mat4, 1> base {glm::mat4(0.1f)};
	const std::array<glm::mat4, 1> evil {glm::mat4(0.3f)};
	const std::array<glm::mat4, 1> fat {glm::mat4(0.7f)};
	const auto rest = creature_animation::BlendRest(base, evil, 0.1f, fat, 0.33f);
	EXPECT_EQ(std::bit_cast<uint32_t>(rest[0][0].x), 0x3EA2D0E5u);
}

TEST(CreatureAnimation, BreathingTakesFiveSecondsAtSizeOne)
{
	EXPECT_FLOAT_EQ(creature_animation::BreathPeriod(1.0f), 5.0f);
	EXPECT_FLOAT_EQ(creature_animation::BreathPeriod(4.0f), 10.0f);
	EXPECT_NEAR(creature_animation::AdvanceBreath(0.9f, 1.0f, 5.0f), 0.1f, k_Tolerance);
	EXPECT_EQ(creature_animation::BreathTime(0.5f, 2208), 1104u);
	EXPECT_EQ(creature_animation::BreathTime(1.0f, 2208), 2207u);
}

TEST(CreatureAnimation, AStandingBodyIsAsFarThroughItsStandAsItsBreath)
{
	EXPECT_FLOAT_EQ(creature_animation::StandShare(0.5f, 2208), 1104.0f / 2208.0f);
	// The time stops one millisecond short of the end, so the share stays under 1
	EXPECT_FLOAT_EQ(creature_animation::StandShare(1.0f, 2208), 2207.0f / 2208.0f);
	EXPECT_FLOAT_EQ(creature_animation::StandShare(0.9f, 0), 0.0f);
}

TEST(CreatureAnimation, AWalkThatStartsMakesTheCreatureBreatheFaster)
{
	EXPECT_FLOAT_EQ(creature_animation::WalkBreathPeriod(1.0f, false), 3.0f);
	EXPECT_FLOAT_EQ(creature_animation::WalkBreathPeriod(1.0f, true), 1.4f);
	EXPECT_FLOAT_EQ(creature_animation::WalkBreathPeriod(4.0f, false), 6.0f);
	EXPECT_FLOAT_EQ(creature_animation::WalkBreathPeriod(4.0f, true), 2.8f);
	// The faster target is not the resting period, so the breath takes it up quickly
	const auto resting = creature_animation::BreathPeriod(1.0f);
	EXPECT_FLOAT_EQ(
	    creature_animation::EaseBreathPeriod(resting, creature_animation::WalkBreathPeriod(1.0f, false), resting, 0.1f),
	    resting - ((resting - 3.0f) / 5.0f));
}

TEST(CreatureAnimation, TheBreathingPeriodEasesToItsTarget)
{
	constexpr float k_Turn = 0.1f;
	constexpr float k_Resting = 5.0f;
	// A creature not yet breathing starts at its target
	EXPECT_FLOAT_EQ(creature_animation::EaseBreathPeriod(0.0f, k_Resting, k_Resting, k_Turn), k_Resting);
	// Faster breathing closes a fifth of the gap each step: half a second's worth of turns
	EXPECT_FLOAT_EQ(creature_animation::EaseBreathPeriod(k_Resting, 2.2f, k_Resting, k_Turn),
	                k_Resting - ((k_Resting - 2.2f) / 5.0f));
	// Back to resting, it closes a hundredth of the gap each step: ten seconds' worth of turns
	EXPECT_FLOAT_EQ(creature_animation::EaseBreathPeriod(2.0f, k_Resting, k_Resting, k_Turn),
	                2.0f + ((k_Resting - 2.0f) / 100.0f));
	// Turns longer than the time constant close the whole gap
	EXPECT_FLOAT_EQ(creature_animation::EaseBreathPeriod(k_Resting, 3.0f, k_Resting, 1.0f), 3.0f);
}

TEST(CreatureAnimation, BreathingCalmsSlowlyAndQuickensFast)
{
	constexpr float k_Turn = 0.1f;
	constexpr float k_Resting = 5.0f;
	float quickening = k_Resting;
	float calming = 1.4f;
	for (int turn = 0; turn < 10; ++turn)
	{
		quickening = creature_animation::EaseBreathPeriod(quickening, 1.4f, k_Resting, k_Turn);
		calming = creature_animation::EaseBreathPeriod(calming, k_Resting, k_Resting, k_Turn);
	}
	// A second on, quickening has almost arrived; calming has barely started
	EXPECT_LT(quickening - 1.4f, 0.5f);
	EXPECT_LT(calming - 1.4f, 0.5f);
	EXPECT_GT(calming, 1.4f);
}

namespace
{
constexpr float k_QuarterTurn = 1.5707964f;

/// Lengths of a 3 by 3 matrix's rows, the largest dot product between two of them and its determinant
struct Shape
{
	std::array<float, 3> lengths;
	float skew;
	float determinant;
};

Shape ShapeOf(const skeletal_animation::Matrix& m)
{
	Shape shape {};
	for (size_t r = 0; r < 3; ++r)
	{
		shape.lengths.at(r) = std::sqrt((m.at(r)[0] * m.at(r)[0]) + (m.at(r)[1] * m.at(r)[1]) + (m.at(r)[2] * m.at(r)[2]));
	}
	const auto dot = [&m](size_t a, size_t b) {
		return (m.at(a)[0] * m.at(b)[0]) + (m.at(a)[1] * m.at(b)[1]) + (m.at(a)[2] * m.at(b)[2]);
	};
	shape.skew = std::max({std::abs(dot(0, 1)), std::abs(dot(0, 2)), std::abs(dot(1, 2))});
	shape.determinant = (m[0][0] * ((m[1][1] * m[2][2]) - (m[1][2] * m[2][1]))) -
	                    (m[0][1] * ((m[1][0] * m[2][2]) - (m[1][2] * m[2][0]))) +
	                    (m[0][2] * ((m[1][0] * m[2][1]) - (m[1][1] * m[2][0])));
	return shape;
}

void ExpectTrueRotation(const skeletal_animation::Matrix& m)
{
	const auto shape = ShapeOf(m);
	for (const auto length : shape.lengths)
	{
		EXPECT_NEAR(length, 1.0f, k_Tolerance);
	}
	EXPECT_NEAR(shape.skew, 0.0f, k_Tolerance);
	EXPECT_NEAR(shape.determinant, 1.0f, k_Tolerance);
}

/// A spin on the spot: the root turning about y from nothing to its full angle over its keyframes
Animation Spin(float angle, uint32_t duration, size_t frames = 5)
{
	Animation spin {.duration = duration, .looping = false, .rotatedJoints = {0}, .translatedJoints = {}, .frames = {}};
	for (size_t i = 0; i < frames; ++i)
	{
		const auto share = static_cast<float>(i) / static_cast<float>(frames - 1);
		spin.frames.push_back({.eulerAngles = {glm::vec3(0.1f * share, angle * share, 0.0f)}, .translations = {}});
	}
	return spin;
}
} // namespace

TEST(SkeletalAnimation, AnglesOfABlendedRotationAreTheGamesInTurn)
{
	// Half way between a quarter turn about y and none, blended on the elements: y comes first from the third row,
	// then x and z from what is left once it is turned back
	const auto blended = skeletal_animation::Lerp(skeletal_animation::k_Identity,
	                                              skeletal_animation::RotationYXZ(glm::vec3(0.0f, k_QuarterTurn, 0.0f)), 0.5f);
	const auto angles = skeletal_animation::EulerYXZ(blended);
	EXPECT_NEAR(angles.y, k_QuarterTurn * 0.5f, k_Tolerance);
	EXPECT_NEAR(angles.x, 0.0f, k_Tolerance);
	EXPECT_NEAR(angles.z, 0.0f, k_Tolerance);
}

TEST(CreatureAnimation, ATurnsPairPlaysAsTrueRotations)
{
	// A turn between the quarter and the half spin, the angle a share of the way between them
	const auto quarter = Spin(k_QuarterTurn, 1000);
	const auto half = Spin(2.0f * k_QuarterTurn, 1400);
	const auto stand = OneBone({0.0f}, {0.0f});
	for (const auto weight : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
	{
		const auto pair = creature_animation::BlendPair(quarter, half, stand, weight);
		ASSERT_EQ(pair.frames.size(), quarter.frames.size());
		for (const auto& frame : pair.frames)
		{
			ExpectTrueRotation(skeletal_animation::RotationYXZ(frame.eulerAngles[0]));
		}
		// It ends turned between the two, as the blended matrix's third row points
		const auto a = k_QuarterTurn;
		const auto b = 2.0f * k_QuarterTurn;
		const auto expected = std::atan2(((1.0f - weight) * std::sin(a)) + (weight * std::sin(b)),
		                                 ((1.0f - weight) * std::cos(a)) + (weight * std::cos(b)));
		EXPECT_NEAR(pair.frames.back().eulerAngles[0].y, expected, 1e-3f);
	}
}

TEST(CreatureAnimation, PlayingAPairKeepsTheBodysSize)
{
	// The old way, the two playing together by weight, shrank the body across the turn: a half and a quarter spin
	// summed half and half leave the root's rows 0.71 long at the end. The blended pair keeps them whole.
	const auto quarter = Spin(k_QuarterTurn, 1000);
	const auto half = Spin(2.0f * k_QuarterTurn, 1000);
	const auto stand = OneBone({0.0f}, {0.0f});
	const std::array<uint32_t, 1> parents {skeletal_animation::k_NoParent};
	const std::array<glm::mat4, 1> rest {glm::mat4(1.0f)};
	const auto skeleton = skeletal_animation::Skeleton::FromRestMatrices(parents, rest);

	const std::vector<std::vector<skeletal_animation::Pose>> both {
	    skeletal_animation::SampleCycle(quarter, stand, 999, skeleton),
	    skeletal_animation::SampleCycle(half, stand, 999, skeleton)};
	const std::array<float, 2> halves {0.5f, 0.5f};
	const auto summed = skeletal_animation::WeightedSum(both, halves);
	EXPECT_LT(ShapeOf(summed[0].rotation).lengths[0], 0.8f);

	// On its keyframes the pair is a true rotation; between them the keyframes blend on their elements with each row
	// made whole again, as the game plays every animation, which keeps the size and leaves only a slight skew
	const auto pair =
	    creature_animation::BlendPair(Spin(k_QuarterTurn, 1000, 31), Spin(2.0f * k_QuarterTurn, 1000, 31), stand, 0.5f);
	for (uint32_t time = 0; time < pair.duration; time += 10)
	{
		const auto shape = ShapeOf(skeletal_animation::SampleCycle(pair, stand, time, skeleton)[0].rotation);
		for (const auto length : shape.lengths)
		{
			EXPECT_NEAR(length, 1.0f, k_Tolerance);
		}
		EXPECT_LT(shape.skew, 1e-3f);
		EXPECT_GT(shape.determinant, 0.999f);
	}
}

TEST(CreatureAnimation, APairTakesTheStandForBonesOnlyOneMoves)
{
	auto quarter = Spin(k_QuarterTurn, 1000, 2);
	auto other = Spin(k_QuarterTurn, 1000, 2);
	// The second moves bone 1 as well, along x; the first leaves it to the stand, which holds it at 4
	other.translatedJoints = {1};
	for (auto& frame : other.frames)
	{
		frame.translations = {glm::vec3(8.0f, 0.0f, 0.0f)};
	}
	Animation stand {.duration = 1000, .looping = true, .rotatedJoints = {}, .translatedJoints = {0, 1}, .frames = {}};
	stand.frames.push_back({.eulerAngles = {}, .translations = {glm::vec3(0.0f), glm::vec3(4.0f, 0.0f, 0.0f)}});
	const auto pair = creature_animation::BlendPair(quarter, other, stand, 0.25f);
	ASSERT_EQ(pair.translatedJoints, std::vector<uint32_t> {1});
	EXPECT_NEAR(pair.frames[0].translations[0].x, 5.0f, k_Tolerance);
}

TEST(CreatureAnimation, APairLastsBetweenItsTwoToTheMillisecond)
{
	const auto stand = OneBone({0.0f}, {0.0f});
	const auto pair = creature_animation::BlendPair(Spin(1.0f, 1000), Spin(2.0f, 1167), stand, 0.5f);
	EXPECT_EQ(pair.duration, 1084u);
	EXPECT_FALSE(pair.looping);
}

TEST(CreatureAnimation, APairBlendsOnlyTheKeyframesThatAPoseSamples)
{
	// The second spin also moves bone 1, and the first leaves bone 1 to the stand
	const auto quarter = Spin(k_QuarterTurn, 1000, 31);
	auto other = Spin(2.0f * k_QuarterTurn, 1300, 23);
	other.translatedJoints = {1};
	for (size_t i = 0; i < other.frames.size(); ++i)
	{
		other.frames[i].translations = {glm::vec3(static_cast<float>(i), 0.5f, 0.0f)};
	}
	Animation stand {.duration = 1000, .looping = true, .rotatedJoints = {0}, .translatedJoints = {0, 1}, .frames = {}};
	stand.frames.push_back({.eulerAngles = {glm::vec3(0.0f)}, .translations = {glm::vec3(0.0f), glm::vec3(4.0f, 0.0f, 0.0f)}});
	const std::array<uint32_t, 2> parents {skeletal_animation::k_NoParent, 0};
	const std::array<glm::mat4, 2> rest {glm::mat4(1.0f), glm::mat4(1.0f)};
	const auto skeleton = skeletal_animation::Skeleton::FromRestMatrices(parents, rest);
	constexpr float k_Weight = 0.37f;

	const auto full = creature_animation::BlendPair(quarter, other, stand, k_Weight);
	auto started = creature_animation::StartPairBlend(quarter, other, k_Weight);
	EXPECT_EQ(started.duration, full.duration);
	EXPECT_EQ(started.looping, full.looping);
	EXPECT_EQ(started.rotatedJoints, full.rotatedJoints);
	EXPECT_EQ(started.translatedJoints, full.translatedJoints);
	EXPECT_EQ(started.displacement, full.displacement);
	ASSERT_EQ(started.frames.size(), full.frames.size());
	for (size_t frame = 0; frame < started.frames.size(); ++frame)
	{
		EXPECT_FALSE(creature_animation::HasPairFrame(started, frame));
	}

	const auto sameBits = [](const auto& a, const auto& b) {
		return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(a[0])) == 0;
	};
	// Each time blends the two keyframes around it. The pose has the bits of the pose of the full blend.
	for (uint32_t time = 0; time < full.duration; time += 7)
	{
		const auto span = skeletal_animation::FindFrames(started, time);
		const std::array frames {span.from, span.to};
		creature_animation::BlendPairFrames(started, quarter, other, stand, k_Weight, frames);
		EXPECT_TRUE(creature_animation::HasPairFrame(started, span.from));
		EXPECT_TRUE(creature_animation::HasPairFrame(started, span.to));
		EXPECT_FALSE(creature_animation::BlendPairFrames(started, quarter, other, stand, k_Weight, frames));
		for (const auto frame : frames)
		{
			EXPECT_TRUE(sameBits(started.frames[frame].eulerAngles, full.frames[frame].eulerAngles)) << frame;
			EXPECT_TRUE(sameBits(started.frames[frame].translations, full.frames[frame].translations)) << frame;
		}
		const auto partPose = skeletal_animation::SampleCycle(started, stand, time, skeleton);
		const auto fullPose = skeletal_animation::SampleCycle(full, stand, time, skeleton);
		EXPECT_TRUE(sameBits(partPose, fullPose)) << time;
	}
}

TEST(CreatureAnimation, APairWithAnEmptyAnimationIsTheFirst)
{
	const auto quarter = Spin(k_QuarterTurn, 1000);
	const auto stand = OneBone({0.0f}, {0.0f});
	const Animation empty {.duration = 1000, .looping = false, .rotatedJoints = {}, .translatedJoints = {}, .frames = {}};
	auto started = creature_animation::StartPairBlend(quarter, empty, 0.5f);
	EXPECT_EQ(started.frames.size(), quarter.frames.size());
	EXPECT_TRUE(creature_animation::HasPairFrame(started, 0));
	const std::array<size_t, 1> first {0};
	EXPECT_FALSE(creature_animation::BlendPairFrames(started, quarter, empty, stand, 0.5f, first));
	EXPECT_EQ(started.frames[0].eulerAngles, quarter.frames[0].eulerAngles);
}

TEST(CreatureAnimation, APairMovesAsFarAsBetweenItsTwoMoves)
{
	// A step back and one to the side, half way: the way between them, as long as either rather than the shorter
	// chord between them
	const auto move = creature_animation::BlendMoves(glm::vec3(0.0f, 0.0f, 10.0f), glm::vec3(10.0f, 0.0f, 0.0f), 0.5f);
	EXPECT_NEAR(glm::length(move), 10.0f, k_Tolerance);
	EXPECT_NEAR(move.x, move.z, k_Tolerance);
	EXPECT_EQ(creature_animation::BlendMoves(glm::vec3(0.0f), glm::vec3(0.0f), 0.5f), glm::vec3(0.0f));
}

TEST(SkeletalAnimation, AnimationsPlayingTogetherSumInTheMeshsSpace)
{
	// A root and a child, the root turned differently in the two: summed in the mesh's space the child sits where the
	// two put it on average, rather than where the averaged root would carry the averaged child
	const std::array<uint32_t, 2> parents {skeletal_animation::k_NoParent, 0};
	const auto pose = [](float yaw) {
		return std::vector<skeletal_animation::Pose> {
		    {.rotation = skeletal_animation::RotationYXZ(glm::vec3(0.0f, yaw, 0.0f)), .translation = glm::vec3(0.0f)},
		    {.rotation = skeletal_animation::k_Identity, .translation = glm::vec3(0.0f, 0.0f, 2.0f)}};
	};
	const std::vector<std::vector<skeletal_animation::Pose>> both {pose(0.0f), pose(k_QuarterTurn)};
	const std::array<float, 2> weights {0.25f, 0.75f};
	const auto summed = skeletal_animation::WeightedSumInMeshSpace(both, weights, parents);
	const auto placed = skeletal_animation::ComposeBoneMatrices(summed, parents);
	const auto a = skeletal_animation::ComposeBoneMatrices(both[0], parents);
	const auto b = skeletal_animation::ComposeBoneMatrices(both[1], parents);
	for (glm::length_t c = 0; c < 4; ++c)
	{
		for (glm::length_t r = 0; r < 3; ++r)
		{
			EXPECT_NEAR(placed[1][c][r], (0.25f * a[1][c][r]) + (0.75f * b[1][c][r]), k_Tolerance);
		}
	}
}

TEST(CreatureAnimation, TheDrawnBodyKeepsItsSizeTurningRound)
{
	// Turned through half a turn a step at a time, as it is drawn between game turns, the body's placing turns it
	// without squashing: each axis stays as long as the creature's scale, square to the others
	constexpr float k_Scale = 0.19f;
	for (int step = 0; step <= 18; ++step)
	{
		const auto heading = static_cast<float>(step) * (2.0f * k_QuarterTurn / 18.0f);
		const auto model =
		    creature::PlacementMatrix(glm::vec3(10.0f, 2.0f, -3.0f), glm::mat3(glm::eulerAngleY(heading)), glm::vec3(k_Scale));
		const auto axes = glm::mat3(model);
		for (glm::length_t c = 0; c < 3; ++c)
		{
			EXPECT_NEAR(glm::length(axes[c]), k_Scale, k_Tolerance);
		}
		EXPECT_NEAR(glm::dot(axes[0], axes[2]), 0.0f, k_Tolerance);
		EXPECT_NEAR(glm::determinant(axes), k_Scale * k_Scale * k_Scale, k_Tolerance);
		EXPECT_NEAR(model[3].x, 10.0f, k_Tolerance);
	}
}

namespace
{
/// The blend and the stand adjustment as they were before each joint found its fixed turns once: the oracle that the
/// faster blend must give bit for bit
namespace reference
{
using skeletal_animation::Matrix;

std::optional<size_t> SlotOf(const std::vector<uint32_t>& joints, uint32_t joint)
{
	const auto found = std::ranges::find(joints, joint);
	return found != joints.end() ? std::optional(static_cast<size_t>(std::distance(joints.begin(), found))) : std::nullopt;
}

std::optional<glm::vec3> StandEuler(const Animation* stand, uint32_t joint)
{
	const auto slot = stand != nullptr ? SlotOf(stand->rotatedJoints, joint) : std::nullopt;
	return slot && !stand->frames.empty() ? std::optional(stand->frames.front().eulerAngles[*slot]) : std::nullopt;
}

std::optional<glm::vec3> StandTranslation(const Animation* stand, uint32_t joint)
{
	const auto slot = stand != nullptr ? SlotOf(stand->translatedJoints, joint) : std::nullopt;
	return slot && !stand->frames.empty() ? std::optional(stand->frames.front().translations[*slot]) : std::nullopt;
}

Animation AdjustFromStand(const Animation& animation, const Animation& baseStand, const Animation& variantStand)
{
	using namespace skeletal_animation;
	auto adjusted = animation;
	for (auto& frame : adjusted.frames)
	{
		for (size_t i = 0; i < adjusted.rotatedJoints.size(); ++i)
		{
			const auto joint = adjusted.rotatedJoints[i];
			const auto from = StandEuler(&baseStand, joint);
			const auto to = StandEuler(&variantStand, joint);
			const auto inverseFrom = from ? Transpose(RotationYXZ(*from)) : k_Identity;
			const auto toRotation = to ? RotationYXZ(*to) : k_Identity;
			frame.eulerAngles[i] = EulerYXZ(Multiply(Multiply(RotationYXZ(frame.eulerAngles[i]), inverseFrom), toRotation));
		}
		for (size_t i = 0; i < adjusted.translatedJoints.size(); ++i)
		{
			const auto joint = adjusted.translatedJoints[i];
			frame.translations[i] += StandTranslation(&variantStand, joint).value_or(glm::vec3(0.0f)) -
			                         StandTranslation(&baseStand, joint).value_or(glm::vec3(0.0f));
		}
	}
	return adjusted;
}

Matrix SideRotation(const creature_animation::BlendTerm& term, uint32_t joint, size_t frame, const Matrix& base)
{
	const auto* animation = term.animation != nullptr && !term.animation->frames.empty() ? term.animation : nullptr;
	if (const auto slot = animation != nullptr ? SlotOf(animation->rotatedJoints, joint) : std::nullopt)
	{
		return skeletal_animation::RotationYXZ(
		    animation->frames[std::min(frame, animation->frames.size() - 1)].eulerAngles[*slot]);
	}
	if (const auto euler = StandEuler(term.stand, joint))
	{
		return skeletal_animation::RotationYXZ(*euler);
	}
	return base;
}

glm::vec3 SideTranslation(const creature_animation::BlendTerm& term, uint32_t joint, size_t frame, const glm::vec3& base)
{
	const auto* animation = term.animation != nullptr && !term.animation->frames.empty() ? term.animation : nullptr;
	if (const auto slot = animation != nullptr ? SlotOf(animation->translatedJoints, joint) : std::nullopt)
	{
		return animation->frames[std::min(frame, animation->frames.size() - 1)].translations[*slot];
	}
	return StandTranslation(term.stand, joint).value_or(base);
}

/// The blend as the plain rule says it: every bone that the base or a variant moves (the base's stand must give it), in
/// bone order, each side from its own frame or its stand, the two pulls added first and then the base
Animation Blend(const Animation& base, const Animation& baseStand, const creature_animation::BlendTerm& a,
                const creature_animation::BlendTerm& b)
{
	if (a.weight == 0.0f && b.weight == 0.0f)
	{
		return base;
	}
	const auto joined = [&](bool rotated) {
		std::vector<uint32_t> all;
		for (uint32_t joint = 0; joint < 64; ++joint)
		{
			const auto moves = [&](const Animation* animation) {
				return animation != nullptr && !animation->frames.empty() &&
				       SlotOf(rotated ? animation->rotatedJoints : animation->translatedJoints, joint).has_value();
			};
			const bool standHas =
			    rotated ? StandEuler(&baseStand, joint).has_value() : StandTranslation(&baseStand, joint).has_value();
			if (moves(&base) || ((moves(a.animation) || moves(b.animation)) && standHas))
			{
				all.push_back(joint);
			}
		}
		return all;
	};
	auto blended = base;
	blended.rotatedJoints = joined(true);
	blended.translatedJoints = joined(false);
	for (size_t f = 0; f < blended.frames.size(); ++f)
	{
		auto& frame = blended.frames[f];
		frame.eulerAngles.assign(blended.rotatedJoints.size(), glm::vec3(0.0f));
		frame.translations.assign(blended.translatedJoints.size(), glm::vec3(0.0f));
		for (size_t i = 0; i < blended.rotatedJoints.size(); ++i)
		{
			const auto joint = blended.rotatedJoints[i];
			const auto slot = SlotOf(base.rotatedJoints, joint);
			const auto rotation =
			    skeletal_animation::RotationYXZ(slot ? base.frames[f].eulerAngles[*slot] : *StandEuler(&baseStand, joint));
			const auto towardsA = SideRotation(a, joint, f, rotation);
			const auto towardsB = SideRotation(b, joint, f, rotation);
			Matrix result {};
			for (size_t r = 0; r < 3; ++r)
			{
				for (size_t c = 0; c < 3; ++c)
				{
					const float value = rotation.at(r).at(c);
					const float pullA = (towardsA.at(r).at(c) - value) * a.weight;
					const float pullB = (towardsB.at(r).at(c) - value) * b.weight;
					const float pulls = pullA + pullB;
					result.at(r).at(c) = pulls + value;
				}
			}
			frame.eulerAngles[i] = skeletal_animation::EulerYXZ(result);
		}
		for (size_t i = 0; i < blended.translatedJoints.size(); ++i)
		{
			const auto joint = blended.translatedJoints[i];
			const auto slot = SlotOf(base.translatedJoints, joint);
			const auto translation = slot ? base.frames[f].translations[*slot] : *StandTranslation(&baseStand, joint);
			const glm::vec3 pulls = ((SideTranslation(a, joint, f, translation) - translation) * a.weight) +
			                        ((SideTranslation(b, joint, f, translation) - translation) * b.weight);
			frame.translations[i] = pulls + translation;
		}
	}
	return blended;
}
} // namespace reference

/// An animation of some of the joints 0 to 11, with random angles and moves, of the given number of frames
Animation RandomAnimation(std::mt19937& random, size_t frames)
{
	std::uniform_real_distribution<float> angle(-3.2f, 3.2f);
	std::uniform_real_distribution<float> move(-2.0f, 2.0f);
	std::bernoulli_distribution uses(0.6);
	Animation animation {};
	animation.duration = static_cast<uint32_t>(frames * 33);
	for (uint32_t joint = 0; joint < 12; ++joint)
	{
		if (uses(random))
		{
			animation.rotatedJoints.push_back(joint);
		}
		if (uses(random))
		{
			animation.translatedJoints.push_back(joint);
		}
	}
	animation.frames.resize(frames);
	for (auto& frame : animation.frames)
	{
		for (size_t i = 0; i < animation.rotatedJoints.size(); ++i)
		{
			frame.eulerAngles.emplace_back(angle(random), angle(random), angle(random));
		}
		for (size_t i = 0; i < animation.translatedJoints.size(); ++i)
		{
			frame.translations.emplace_back(move(random), move(random), move(random));
		}
	}
	return animation;
}

/// Whether the two animations have the same bits in every angle and move
bool SameBits(const Animation& a, const Animation& b)
{
	if (a.frames.size() != b.frames.size())
	{
		return false;
	}
	for (size_t f = 0; f < a.frames.size(); ++f)
	{
		const auto& x = a.frames[f];
		const auto& y = b.frames[f];
		if (x.eulerAngles.size() != y.eulerAngles.size() || x.translations.size() != y.translations.size() ||
		    std::memcmp(x.eulerAngles.data(), y.eulerAngles.data(), x.eulerAngles.size() * sizeof(glm::vec3)) != 0 ||
		    std::memcmp(x.translations.data(), y.translations.data(), x.translations.size() * sizeof(glm::vec3)) != 0)
		{
			return false;
		}
	}
	return true;
}
} // namespace

TEST(CreatureAnimation, TheBlendAndTheStandAdjustmentGiveTheBitsOfTheOldWay)
{
	std::mt19937 random(1234);
	std::uniform_real_distribution<float> weight(-1.0f, 1.0f);
	std::bernoulli_distribution present(0.75);
	for (int round = 0; round < 300; ++round)
	{
		const auto base = RandomAnimation(random, 1 + (round % 9));
		const auto baseStand = RandomAnimation(random, 1);
		const auto variantStand = RandomAnimation(random, 1);
		const auto variant = RandomAnimation(random, 1 + (round % 5));
		EXPECT_TRUE(SameBits(creature_animation::AdjustFromStand(base, baseStand, variantStand),
		                     reference::AdjustFromStand(base, baseStand, variantStand)))
		    << "round " << round;
		const creature_animation::BlendTerm a {.animation = present(random) ? &variant : nullptr,
		                                       .stand = present(random) ? &variantStand : nullptr,
		                                       .weight = std::abs(weight(random))};
		const creature_animation::BlendTerm b {.animation = present(random) ? &baseStand : nullptr,
		                                       .stand = present(random) ? &baseStand : nullptr,
		                                       .weight = round % 7 == 0 ? 0.0f : std::abs(weight(random))};
		EXPECT_TRUE(SameBits(creature_animation::Blend(base, baseStand, a, b), reference::Blend(base, baseStand, a, b)))
		    << "round " << round;
	}
}

// The frame turns that many blends share give the bits of a blend and of an adjustment that make their own turns
TEST(CreatureAnimation, TheSharedFrameTurnsGiveTheBitsOfTheOldWay)
{
	std::mt19937 random(4321);
	std::uniform_real_distribution<float> weight(-1.0f, 1.0f);
	std::bernoulli_distribution present(0.75);
	for (int round = 0; round < 300; ++round)
	{
		const auto base = RandomAnimation(random, 1 + (round % 9));
		const auto baseStand = RandomAnimation(random, 1);
		const auto variantStand = RandomAnimation(random, 1);
		const auto variant = RandomAnimation(random, 1 + (round % 5));
		const auto baseTurns = creature_animation::FrameTurns(base);
		const auto variantTurns = creature_animation::FrameTurns(variant);
		const auto standTurns = creature_animation::FrameTurns(baseStand);
		EXPECT_EQ(baseTurns.size(), base.frames.size() * base.rotatedJoints.size());
		EXPECT_TRUE(SameBits(creature_animation::AdjustFromStand(base, baseTurns, baseStand, variantStand),
		                     reference::AdjustFromStand(base, baseStand, variantStand)))
		    << "round " << round;
		const bool hasA = present(random);
		const bool hasB = present(random);
		const creature_animation::BlendTerm a {.animation = hasA ? &variant : nullptr,
		                                       .stand = present(random) ? &variantStand : nullptr,
		                                       .weight = std::abs(weight(random)),
		                                       .turns = hasA ? std::span<const skeletal_animation::Matrix>(variantTurns)
		                                                     : std::span<const skeletal_animation::Matrix> {}};
		const creature_animation::BlendTerm b {.animation = hasB ? &baseStand : nullptr,
		                                       .stand = present(random) ? &baseStand : nullptr,
		                                       .weight = round % 7 == 0 ? 0.0f : std::abs(weight(random)),
		                                       .turns = hasB ? std::span<const skeletal_animation::Matrix>(standTurns)
		                                                     : std::span<const skeletal_animation::Matrix> {}};
		EXPECT_TRUE(
		    SameBits(creature_animation::Blend(base, baseTurns, baseStand, a, b), reference::Blend(base, baseStand, a, b)))
		    << "round " << round;
	}
}

// A skeleton of many bones samples as a small one does, and a bone that the list holds twice takes its last place
TEST(SkeletalAnimation, ManyBonesAndATwiceListedBoneSample)
{
	for (const size_t count : {size_t {3}, size_t {200}})
	{
		std::vector<uint32_t> parents(count, skeletal_animation::k_NoParent);
		const std::vector<glm::mat4> rest(count, glm::mat4(1.0f));
		const auto skeleton = skeletal_animation::Skeleton::FromRestMatrices(parents, rest);
		const auto last = static_cast<uint32_t>(count - 1);
		const Animation animation {.duration = 1000,
		                           .looping = true,
		                           .rotatedJoints = {last, last},
		                           .translatedJoints = {last, last},
		                           .frames = {{.eulerAngles = {glm::vec3(0.0f), glm::vec3(0.0f, 0.5f, 0.0f)},
		                                       .translations = {glm::vec3(1.0f, 0, 0), glm::vec3(7.0f, 0, 0)}}}};
		const auto poses = skeletal_animation::SampleCycle(animation, animation, 0, skeleton);
		ASSERT_EQ(poses.size(), count);
		EXPECT_FLOAT_EQ(poses[last].translation.x, 7.0f) << count;
		const auto turned = skeletal_animation::RotationYXZ(glm::vec3(0.0f, 0.5f, 0.0f));
		for (size_t r = 0; r < 3; ++r)
		{
			for (size_t c = 0; c < 3; ++c)
			{
				EXPECT_NEAR(poses[last].rotation.at(r).at(c), turned.at(r).at(c), k_Tolerance) << count;
				EXPECT_NEAR(poses[0].rotation.at(r).at(c), skeletal_animation::k_Identity.at(r).at(c), k_Tolerance) << count;
			}
		}
		EXPECT_FLOAT_EQ(poses[0].translation.x, 0.0f) << count;
	}
}

namespace
{
/// A chain of four bones with turned rest poses, and an animation that turns three of them and moves two
struct TurnsFixture
{
	skeletal_animation::Skeleton skeleton;
	Animation animation;
	Animation stand;
	std::vector<uint32_t> mirror {0, 2, 1, 3};

	explicit TurnsFixture(uint32_t seed)
	{
		std::mt19937 random(seed);
		std::uniform_real_distribution<float> angle(-4.0f, 4.0f);
		const std::vector<uint32_t> parents {skeletal_animation::k_NoParent, 0, 0, 1};
		std::vector<glm::mat4> rest;
		for (size_t bone = 0; bone < parents.size(); ++bone)
		{
			auto matrix = static_cast<glm::mat4>(glm::eulerAngleYXZ(angle(random), angle(random), angle(random)));
			matrix[3] = glm::vec4(static_cast<float>(bone), 1.0f, -0.5f * static_cast<float>(bone), 1.0f);
			rest.push_back(matrix);
		}
		skeleton = skeletal_animation::Skeleton::FromRestMatrices(parents, rest);
		const auto make = [&](std::vector<uint32_t> rotated, std::vector<uint32_t> translated, size_t frames) {
			Animation made {
			    .duration = 900, .looping = true, .rotatedJoints = rotated, .translatedJoints = translated, .frames = {}};
			for (size_t frame = 0; frame < frames; ++frame)
			{
				Animation::Frame keyframe;
				for (size_t i = 0; i < rotated.size(); ++i)
				{
					keyframe.eulerAngles.emplace_back(angle(random), angle(random), angle(random));
				}
				for (size_t i = 0; i < translated.size(); ++i)
				{
					keyframe.translations.emplace_back(angle(random), angle(random), angle(random));
				}
				made.frames.push_back(keyframe);
			}
			return made;
		};
		animation = make({1, 2, 3}, {0, 3}, 7);
		// The zeros of both signs must keep their own turns
		animation.frames[2].eulerAngles[0] = glm::vec3(0.0f, -0.0f, 0.0f);
		animation.frames[3].eulerAngles[0] = glm::vec3(-0.0f, 0.0f, -0.0f);
		stand = make({0, 1, 2, 3}, {0, 1, 2, 3}, 2);
	}
};

bool SameBits(const std::vector<skeletal_animation::Pose>& a, const std::vector<skeletal_animation::Pose>& b)
{
	return a.size() == b.size() &&
	       std::equal(a.begin(), a.end(), b.begin(), [](const skeletal_animation::Pose& x, const skeletal_animation::Pose& y) {
		       // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
		       return std::memcmp(&x.rotation, &y.rotation, sizeof(x.rotation)) == 0 &&
		              // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
		              std::memcmp(&x.translation, &y.translation, sizeof(x.translation)) == 0;
	       });
}
} // namespace

TEST(KeyframeTurns, TheStoreGivesTheBitsOfANewTurn)
{
	const TurnsFixture fixture(7);
	skeletal_animation::KeyframeTurns turns;
	for (size_t frame = 0; frame < fixture.animation.frames.size(); ++frame)
	{
		for (const bool mirrored : {false, true, false})
		{
			const auto kept = turns.Of(fixture.animation, frame, mirrored);
			ASSERT_EQ(kept.size(), fixture.animation.rotatedJoints.size());
			for (size_t slot = 0; slot < kept.size(); ++slot)
			{
				auto euler = fixture.animation.frames[frame].eulerAngles[slot];
				if (mirrored)
				{
					euler.y = -euler.y;
					euler.z = -euler.z;
				}
				const auto made = skeletal_animation::RotationYXZ(euler);
				// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
				EXPECT_EQ(std::memcmp(&kept[slot], &made, sizeof(made)), 0) << frame << " " << slot << " " << mirrored;
			}
		}
	}
}

TEST(KeyframeTurns, TheStoreMakesTheTurnsAgainWhenTheAnglesChange)
{
	TurnsFixture fixture(11);
	skeletal_animation::KeyframeTurns turns;
	const auto before = turns.Of(fixture.animation, 2, false)[0];
	// Plus zero for minus zero changes the bits of the angles, and so the turn
	fixture.animation.frames[2].eulerAngles[0].y = 0.0f;
	const auto zero = turns.Of(fixture.animation, 2, false)[0];
	const auto made = skeletal_animation::RotationYXZ(fixture.animation.frames[2].eulerAngles[0]);
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&zero, &made, sizeof(made)), 0);
	fixture.animation.frames[2].eulerAngles[0] = glm::vec3(0.5f, 1.0f, -1.5f);
	const auto after = turns.Of(fixture.animation, 2, false)[0];
	const auto madeAfter = skeletal_animation::RotationYXZ(glm::vec3(0.5f, 1.0f, -1.5f));
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&after, &madeAfter, sizeof(madeAfter)), 0);
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_NE(std::memcmp(&after, &before, sizeof(before)), 0);
	// Another count of frames at the same place in memory starts the store of the animation again
	fixture.animation.frames.pop_back();
	EXPECT_EQ(turns.Of(fixture.animation, 0, false).size(), fixture.animation.rotatedJoints.size());
}

TEST(KeyframeTurns, ACopyOrAMoveOfAnAnimationHasNoMark)
{
	TurnsFixture fixture(5);
	skeletal_animation::ContentMarks marks;
	marks.Mark(fixture.animation);
	ASSERT_NE(fixture.animation.mark.value, 0u);
	const Animation copy = fixture.animation;
	EXPECT_EQ(copy.mark.value, 0u);
	Animation assigned;
	assigned = fixture.animation;
	EXPECT_EQ(assigned.mark.value, 0u);
	const Animation moved = std::move(assigned);
	EXPECT_EQ(moved.mark.value, 0u);
	auto other = fixture.animation;
	marks.Mark(other);
	EXPECT_NE(other.mark.value, fixture.animation.mark.value);
	// An assignment of new contents removes the mark of the animation that takes them
	fixture.animation = copy;
	EXPECT_EQ(fixture.animation.mark.value, 0u);
}

TEST(KeyframeTurns, AMarkedAnimationGivesTheBitsOfANewTurn)
{
	TurnsFixture fixture(9);
	skeletal_animation::ContentMarks marks;
	skeletal_animation::KeyframeTurns turns;
	marks.Mark(fixture.animation);
	for (int round = 0; round < 2; ++round)
	{
		for (size_t frame = 0; frame < fixture.animation.frames.size(); ++frame)
		{
			const auto kept = turns.Of(fixture.animation, frame, false);
			ASSERT_EQ(kept.size(), fixture.animation.rotatedJoints.size());
			for (size_t slot = 0; slot < kept.size(); ++slot)
			{
				const auto made = skeletal_animation::RotationYXZ(fixture.animation.frames[frame].eulerAngles[slot]);
				// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
				EXPECT_EQ(std::memcmp(&kept[slot], &made, sizeof(made)), 0) << round << " " << frame << " " << slot;
			}
		}
	}
}

TEST(KeyframeTurns, TheStoreKeepsTheJointTablesOfAMarkedAnimationOnly)
{
	Animation animation {.duration = 1000, .looping = true, .rotatedJoints = {2, 0, 2, 7}, .translatedJoints = {1}};
	animation.frames.push_back({.eulerAngles = std::vector<glm::vec3>(4, glm::vec3(0.0f)), .translations = {glm::vec3(0.0f)}});
	skeletal_animation::ContentMarks marks;
	skeletal_animation::KeyframeTurns turns;
	EXPECT_FALSE(turns.JointsOf(animation, 4).has_value());
	marks.Mark(animation);
	const auto tables = turns.JointsOf(animation, 4);
	ASSERT_TRUE(tables.has_value());
	// The last place of a bone counts, and a bone past the count of bones is not in the table
	constexpr auto k_No = skeletal_animation::KeyframeTurns::k_NoJoint;
	EXPECT_EQ(std::vector<uint32_t>(tables->rotated.begin(), tables->rotated.end()),
	          (std::vector<uint32_t> {1, k_No, 2, k_No}));
	EXPECT_EQ(std::vector<uint32_t>(tables->translated.begin(), tables->translated.end()),
	          (std::vector<uint32_t> {k_No, 0, k_No, k_No}));
	// New contents with a new mark get new tables
	animation.rotatedJoints = {3};
	marks.Mark(animation);
	const auto changed = turns.JointsOf(animation, 4);
	ASSERT_TRUE(changed.has_value());
	EXPECT_EQ(std::vector<uint32_t>(changed->rotated.begin(), changed->rotated.end()),
	          (std::vector<uint32_t> {k_No, k_No, k_No, 0}));
	EXPECT_EQ(turns.JointsOf(animation, 9)->rotated.size(), 9u);
}

TEST(KeyframeTurns, ASampleWithTheKeptJointTablesHasTheSameBits)
{
	const TurnsFixture fixture(21);
	skeletal_animation::ContentMarks marks;
	skeletal_animation::KeyframeTurns turns;
	auto marked = fixture.animation;
	auto markedStand = fixture.stand;
	marks.Mark(marked);
	marks.Mark(markedStand);
	for (uint32_t time = 0; time < marked.duration; time += 37)
	{
		const auto plain =
		    skeletal_animation::SampleCycle(fixture.animation, fixture.stand, time, fixture.skeleton, {}, nullptr);
		const auto kept = skeletal_animation::SampleCycle(marked, markedStand, time, fixture.skeleton, {}, &turns);
		ASSERT_EQ(plain.size(), kept.size());
		// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
		EXPECT_EQ(std::memcmp(plain.data(), kept.data(), plain.size() * sizeof(plain[0])), 0) << time;
	}
}

TEST(KeyframeTurns, NewContentsAtThePlaceOfAMarkedAnimationGetNewTurns)
{
	TurnsFixture fixture(13);
	skeletal_animation::ContentMarks marks;
	skeletal_animation::KeyframeTurns turns;
	marks.Mark(fixture.animation);
	static_cast<void>(turns.Of(fixture.animation, 2, false));
	// A new pair takes the place of the last pair, as a creature's turn blend does, and gets a new mark
	auto changed = fixture.animation;
	changed.frames[2].eulerAngles[0] = glm::vec3(0.5f, 1.0f, -1.5f);
	fixture.animation = changed;
	const auto unmarked = turns.Of(fixture.animation, 2, false)[0];
	const auto made = skeletal_animation::RotationYXZ(glm::vec3(0.5f, 1.0f, -1.5f));
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&unmarked, &made, sizeof(made)), 0);
	changed.frames[2].eulerAngles[0] = glm::vec3(-0.25f, 0.75f, 2.0f);
	fixture.animation = changed;
	marks.Mark(fixture.animation);
	const auto marked = turns.Of(fixture.animation, 2, false)[0];
	const auto madeMarked = skeletal_animation::RotationYXZ(glm::vec3(-0.25f, 0.75f, 2.0f));
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&marked, &madeMarked, sizeof(madeMarked)), 0);
}

namespace
{
/// Calls Trim for one window of the store
void TrimOneWindow(skeletal_animation::KeyframeTurns& turns)
{
	for (uint32_t i = 0; i < skeletal_animation::KeyframeTurns::k_TrimsAWindow; ++i)
	{
		turns.Trim();
	}
}
} // namespace

TEST(KeyframeTurns, TrimRemovesNothingBeforeTheEndOfAWindow)
{
	const TurnsFixture fixture(3);
	const Animation first = fixture.animation;
	const Animation second = fixture.animation;
	skeletal_animation::KeyframeTurns turns;
	static_cast<void>(turns.Of(first, 0, false));
	TrimOneWindow(turns);
	// The second window starts. The store did not use the first animation in it, but the window does not end.
	static_cast<void>(turns.Of(second, 0, false));
	for (uint32_t i = 0; i + 1 < skeletal_animation::KeyframeTurns::k_TrimsAWindow; ++i)
	{
		turns.Trim();
	}
	EXPECT_EQ(turns.Size(), 2u);
	turns.Trim();
	EXPECT_EQ(turns.Size(), 1u);
}

TEST(KeyframeTurns, TrimKeepsOnlyTheTurnsThatTheStoreUsedInTheWindow)
{
	const TurnsFixture fixture(3);
	std::vector<Animation> copies(20, fixture.animation);
	skeletal_animation::KeyframeTurns turns;
	for (const auto& animation : copies)
	{
		static_cast<void>(turns.Of(animation, 0, false));
	}
	TrimOneWindow(turns);
	ASSERT_EQ(turns.Size(), copies.size());
	// In the next window the game plays only the first five copies
	for (size_t i = 0; i < 5; ++i)
	{
		static_cast<void>(turns.Of(copies[i], 1, false));
	}
	TrimOneWindow(turns);
	EXPECT_EQ(turns.Size(), 5u);
	// A window with no use removes all the turns
	TrimOneWindow(turns);
	EXPECT_EQ(turns.Size(), 0u);
}

TEST(KeyframeTurns, AKeptAnimationGivesTheBitsOfANewTurnAfterARemoval)
{
	const TurnsFixture fixture(3);
	std::vector<Animation> copies(3, fixture.animation);
	skeletal_animation::KeyframeTurns turns;
	for (const auto& animation : copies)
	{
		static_cast<void>(turns.Of(animation, 2, false));
	}
	TrimOneWindow(turns);
	// Only the last copy has a use in the second window, so the removal moves it to the first place
	static_cast<void>(turns.Of(copies.back(), 2, false));
	TrimOneWindow(turns);
	ASSERT_EQ(turns.Size(), 1u);
	const auto kept = turns.Of(copies.back(), 2, false)[0];
	const auto made = skeletal_animation::RotationYXZ(fixture.animation.frames[2].eulerAngles[0]);
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0);
	EXPECT_EQ(turns.Size(), 1u);
}

TEST(KeyframeTurns, CallsForTwoAnimationsInTurnGiveTheTurnsOfEach)
{
	const TurnsFixture fixture(5);
	const auto& first = fixture.animation;
	const auto& second = fixture.stand;
	const auto made = [](const Animation& animation, size_t frame) {
		return skeletal_animation::RotationYXZ(animation.frames[frame].eulerAngles[0]);
	};
	skeletal_animation::KeyframeTurns turns;
	for (size_t round = 0; round < 3; ++round)
	{
		const auto a = turns.Of(first, 1, false)[0];
		const auto b = turns.Of(second, 1, false)[0];
		const auto c = turns.Of(first, 0, false)[0];
		const auto aMade = made(first, 1);
		// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
		EXPECT_EQ(std::memcmp(&a, &aMade, sizeof(a)), 0) << round;
		const auto bMade = made(second, 1);
		// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
		EXPECT_EQ(std::memcmp(&b, &bMade, sizeof(b)), 0) << round;
		const auto cMade = made(first, 0);
		// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
		EXPECT_EQ(std::memcmp(&c, &cMade, sizeof(c)), 0) << round;
	}
	EXPECT_EQ(turns.Size(), 2u);
}

TEST(KeyframeTurns, CallsForManyAnimationsGiveTheTurnsOfEach)
{
	// Each of twelve animations in turn must give the turns of its own animation
	const TurnsFixture fixture(13);
	std::vector<Animation> animations(12, fixture.animation);
	for (size_t i = 0; i < animations.size(); ++i)
	{
		animations[i].frames[1].eulerAngles[0] = glm::vec3(0.1f * static_cast<float>(i + 1), 0.2f, -0.3f);
	}
	skeletal_animation::KeyframeTurns turns;
	for (size_t round = 0; round < 3; ++round)
	{
		for (size_t i = 0; i < animations.size(); ++i)
		{
			const auto index = (round % 2 == 0) ? i : animations.size() - 1 - i;
			const auto kept = turns.Of(animations[index], 1, false)[0];
			const auto made = skeletal_animation::RotationYXZ(animations[index].frames[1].eulerAngles[0]);
			// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
			EXPECT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0) << round << " " << index;
		}
	}
	EXPECT_EQ(turns.Size(), animations.size());
}

TEST(KeyframeTurns, TheStoreGivesTheTurnsAfterTrimRemovesThem)
{
	const TurnsFixture fixture(9);
	std::vector<Animation> copies(5, fixture.animation);
	skeletal_animation::KeyframeTurns turns;
	for (const auto& copy : copies)
	{
		static_cast<void>(turns.Of(copy, 0, false));
	}
	// A window with no use removes the turns
	TrimOneWindow(turns);
	TrimOneWindow(turns);
	ASSERT_EQ(turns.Size(), 0u);
	// The last copy gets its turns again
	const auto kept = turns.Of(copies.back(), 3, false)[1];
	const auto made = skeletal_animation::RotationYXZ(fixture.animation.frames[3].eulerAngles[1]);
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0);
	EXPECT_EQ(turns.Size(), 1u);
}

TEST(KeyframeTurns, ACopyOrAMoveOfAnAnimationHasNoPlaceAndAnAssignmentKeepsThePlace)
{
	TurnsFixture fixture(7);
	skeletal_animation::KeyframeTurns turns;
	static_cast<void>(turns.Of(fixture.animation, 0, false));
	const auto place = fixture.animation.turnsPlace.index;
	ASSERT_NE(place, skeletal_animation::TurnsPlace::k_None);
	const Animation copy = fixture.animation;
	EXPECT_EQ(copy.turnsPlace.index, skeletal_animation::TurnsPlace::k_None);
	auto source = fixture.animation;
	static_cast<void>(turns.Of(source, 0, false));
	ASSERT_NE(source.turnsPlace.index, skeletal_animation::TurnsPlace::k_None);
	const Animation moved = std::move(source);
	EXPECT_EQ(moved.turnsPlace.index, skeletal_animation::TurnsPlace::k_None);
	// New contents in the same animation keep its place, and the store compares the angles
	auto changed = fixture.animation;
	changed.frames[0].eulerAngles[0] = glm::vec3(0.5f, 1.0f, -1.5f);
	fixture.animation = changed;
	EXPECT_EQ(fixture.animation.turnsPlace.index, place);
	const auto kept = turns.Of(fixture.animation, 0, false)[0];
	const auto made = skeletal_animation::RotationYXZ(glm::vec3(0.5f, 1.0f, -1.5f));
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0);
	EXPECT_EQ(turns.Size(), 2u);
}

TEST(KeyframeTurns, ANewAnimationAtTheAddressOfAnOldOneUsesThePlaceOfTheAddress)
{
	const TurnsFixture fixture(5);
	std::optional<Animation> slot = fixture.animation;
	skeletal_animation::KeyframeTurns turns;
	static_cast<void>(turns.Of(*slot, 1, false));
	const auto* address = &*slot;
	// A new animation with other angles at the same address gets no place. The store finds the place of the address and
	// makes the turns of the new angles.
	auto other = fixture.animation;
	other.frames[1].eulerAngles[0] = glm::vec3(-0.25f, 0.75f, 2.0f);
	slot.reset();
	slot.emplace(other);
	ASSERT_EQ(&*slot, address);
	ASSERT_EQ(slot->turnsPlace.index, skeletal_animation::TurnsPlace::k_None);
	const auto kept = turns.Of(*slot, 1, false)[0];
	const auto made = skeletal_animation::RotationYXZ(glm::vec3(-0.25f, 0.75f, 2.0f));
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0);
	EXPECT_EQ(turns.Size(), 1u);
	// Another animation gets a place of its own
	static_cast<void>(turns.Of(fixture.animation, 1, false));
	EXPECT_EQ(turns.Size(), 2u);
}

TEST(KeyframeTurns, PosesHaveTheSameBitsWithTheStore)
{
	for (const uint32_t seed : {1u, 2u, 3u, 4u})
	{
		const TurnsFixture fixture(seed);
		skeletal_animation::KeyframeTurns turns;
		// Two passes: the first makes the turns, the second takes them from the store
		for (int pass = 0; pass < 2; ++pass)
		{
			for (uint32_t time = 0; time < 1000; time += 37)
			{
				for (const bool mirrored : {false, true})
				{
					const auto mirror = mirrored ? std::span<const uint32_t>(fixture.mirror) : std::span<const uint32_t> {};
					const auto plain =
					    skeletal_animation::SampleCycle(fixture.animation, fixture.stand, time, fixture.skeleton, mirror);
					const auto kept = skeletal_animation::SampleCycle(fixture.animation, fixture.stand, time, fixture.skeleton,
					                                                  mirror, &turns);
					EXPECT_TRUE(SameBits(plain, kept)) << seed << " sample " << time << " " << mirrored;

					auto layered = plain;
					auto layeredKept = plain;
					skeletal_animation::AddLayer(layered, fixture.animation, time, 3, fixture.skeleton, mirror);
					skeletal_animation::AddLayer(layeredKept, fixture.animation, time, 3, fixture.skeleton, mirror, &turns);
					EXPECT_TRUE(SameBits(layered, layeredKept)) << seed << " layer " << time << " " << mirrored;

					auto set = plain;
					auto setKept = plain;
					skeletal_animation::SetLayer(set, fixture.animation, time, fixture.skeleton, &fixture.stand, mirror);
					skeletal_animation::SetLayer(setKept, fixture.animation, time, fixture.skeleton, &fixture.stand, mirror,
					                             &turns);
					EXPECT_TRUE(SameBits(set, setKept)) << seed << " set " << time << " " << mirrored;
				}
			}
		}
	}
}

TEST(SkeletalAnimation, PosesWithKeptBuffersHaveTheBitsOfNewPoses)
{
	// The buffers start too large and full of numbers that are not numbers. A pose must not read them.
	skeletal_animation::PoseBuffers buffers;
	constexpr float k_NaN = std::numeric_limits<float>::quiet_NaN();
	const skeletal_animation::Matrix bad {{{k_NaN, k_NaN, k_NaN}, {k_NaN, k_NaN, k_NaN}, {k_NaN, k_NaN, k_NaN}}};
	buffers.world.assign(9, bad);
	buffers.mirroredWorld.assign(9, bad);
	buffers.place.assign(9, glm::vec3(k_NaN));
	buffers.mirroredPlace.assign(9, glm::vec3(k_NaN));
	buffers.placed.assign(9, glm::mat4(k_NaN));
	buffers.sum.assign(9, glm::mat4(k_NaN));
	std::vector<skeletal_animation::Pose> kept(9, skeletal_animation::Pose {.rotation = bad, .translation = glm::vec3(k_NaN)});
	std::vector<std::vector<skeletal_animation::Pose>> keptSamples(2, kept);
	std::vector<skeletal_animation::Pose> keptSum = kept;
	// A mirror that is not a swap of bones leaves some bones with no mirror bone
	const std::vector<uint32_t> uneven {1, 1, 3, 3};
	for (const uint32_t seed : {1u, 2u, 3u})
	{
		const TurnsFixture fixture(seed);
		for (uint32_t time = 0; time < 1000; time += 53)
		{
			for (const auto& mirror :
			     {std::span<const uint32_t> {}, std::span<const uint32_t>(fixture.mirror), std::span<const uint32_t>(uneven)})
			{
				const auto made =
				    skeletal_animation::SampleCycle(fixture.animation, fixture.stand, time, fixture.skeleton, mirror);
				skeletal_animation::SampleCycle(kept, fixture.animation, fixture.stand, time, fixture.skeleton, mirror, nullptr,
				                                buffers);
				EXPECT_TRUE(SameBits(made, kept)) << seed << " sample " << time;

				auto mirrored = made;
				skeletal_animation::MirrorPoses(mirrored, fixture.skeleton, mirror, buffers);
				EXPECT_TRUE(SameBits(skeletal_animation::MirrorPoses(made, fixture.skeleton, mirror), mirrored))
				    << seed << " mirror " << time;

				const std::vector<std::vector<skeletal_animation::Pose>> samples {
				    made, skeletal_animation::SampleCycle(fixture.stand, fixture.stand, time, fixture.skeleton)};
				const std::array weights {0.3f, 0.7f};
				keptSamples[0] = samples[0];
				keptSamples[1] = samples[1];
				skeletal_animation::WeightedSumInMeshSpace(keptSum, keptSamples, weights, fixture.skeleton.parents, buffers);
				EXPECT_TRUE(
				    SameBits(skeletal_animation::WeightedSumInMeshSpace(samples, weights, fixture.skeleton.parents), keptSum))
				    << seed << " sum " << time;
			}
		}
	}
}

TEST(SkeletalAnimation, BonePlacesHaveTheBitsOfTheWholeSample)
{
	for (const uint32_t seed : {1u, 2u, 3u, 4u})
	{
		const TurnsFixture fixture(seed);
		skeletal_animation::KeyframeTurns turns;
		const std::array<uint32_t, 5> bones {3, 2, 0, 3, 9};
		for (uint32_t time = 0; time < 1000; time += 37)
		{
			const auto poses = skeletal_animation::SampleCycle(fixture.animation, fixture.stand, time, fixture.skeleton);
			const auto matrices = skeletal_animation::ComposeBoneMatrices(poses, fixture.skeleton.parents);
			const auto places =
			    skeletal_animation::BonePlacesInCycle(fixture.animation, fixture.stand, time, fixture.skeleton, bones, &turns);
			ASSERT_EQ(places.size(), bones.size());
			for (size_t i = 0; i < bones.size(); ++i)
			{
				if (bones.at(i) >= matrices.size())
				{
					EXPECT_FALSE(places[i].has_value()) << seed << " " << time;
					continue;
				}
				ASSERT_TRUE(places[i].has_value()) << seed << " " << time;
				const auto whole = glm::vec3(matrices[bones.at(i)][3]);
				// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
				EXPECT_EQ(std::memcmp(&*places[i], &whole, sizeof(whole)), 0) << seed << " " << time << " " << bones.at(i);
			}
		}
	}
}

TEST(SkeletalAnimation, BonePlacesOfAnAnimationWithNoFramesAreTheRest)
{
	const TurnsFixture fixture(6);
	const Animation empty {.duration = 100, .looping = true, .rotatedJoints = {}, .translatedJoints = {}, .frames = {}};
	const auto matrices = skeletal_animation::ComposeBoneMatrices(
	    skeletal_animation::SampleCycle(empty, fixture.stand, 0, fixture.skeleton), fixture.skeleton.parents);
	const std::array<uint32_t, 1> bone {3};
	const auto places = skeletal_animation::BonePlacesInCycle(empty, fixture.stand, 0, fixture.skeleton, bone);
	ASSERT_TRUE(places.front().has_value());
	const auto whole = glm::vec3(matrices[3][3]);
	// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
	EXPECT_EQ(std::memcmp(&*places.front(), &whole, sizeof(whole)), 0);
}
