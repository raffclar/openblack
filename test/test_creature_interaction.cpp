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

#include <array>
#include <bit>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/transform.hpp>
#include <gtest/gtest.h>

#include "3D/SkeletalAnimation.h"
#include "Creature/CreatureActionAgendas.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureFeedback.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureReach.h"
#include "Creature/CreatureThrow.h"

using namespace openblack;

namespace
{
constexpr float k_Tolerance = 1e-4f;

/// Four made-up reach corners: back left, back right, front left, front right, the left being +x
creature_reach::Points FakeReach()
{
	return {glm::vec3(2.0f, 3.0f, -1.0f), glm::vec3(-2.0f, 3.0f, -1.0f), glm::vec3(2.0f, 2.0f, -7.0f),
	        glm::vec3(-2.0f, 2.0f, -7.0f)};
}

float Sum(const std::array<float, 4>& weights)
{
	return std::accumulate(weights.begin(), weights.end(), 0.0f);
}

/// The same random number every time
uint32_t First(uint32_t /*range*/)
{
	return 0;
}
} // namespace

TEST(CreatureReach, ACornerTakesAllTheWeight)
{
	const auto points = FakeReach();
	for (size_t i = 0; i < points.size(); ++i)
	{
		const auto blend = creature_reach::Solve(points, points.at(i));
		EXPECT_TRUE(blend.inRange);
		for (size_t j = 0; j < points.size(); ++j)
		{
			EXPECT_NEAR(blend.weights.at(j), i == j ? 1.0f : 0.0f, k_Tolerance) << i << " " << j;
		}
	}
}

TEST(CreatureReach, TheMiddleBlendsAllFourEvenly)
{
	const auto blend = creature_reach::Solve(FakeReach(), glm::vec3(0.0f, 0.0f, -4.0f));
	EXPECT_TRUE(blend.inRange);
	for (const auto weight : blend.weights)
	{
		EXPECT_NEAR(weight, 0.25f, k_Tolerance);
	}
}

TEST(CreatureReach, StretchingPastTheCornersExtrapolatesThenFails)
{
	const auto points = FakeReach();
	// Half again as far forward as the front corners: still in reach, the back animations counting against
	const auto stretched = creature_reach::Solve(points, glm::vec3(0.0f, 0.0f, -10.0f));
	EXPECT_TRUE(stretched.inRange);
	EXPECT_NEAR(stretched.backToFront, 1.5f, k_Tolerance);
	EXPECT_NEAR(Sum(stretched.weights), 1.0f, k_Tolerance);
	EXPECT_LT(stretched.weights.at(0), 0.0f);
	// Past 1.8 of the depth, or more than half the width beyond either side, it can't reach
	EXPECT_FALSE(creature_reach::Solve(points, glm::vec3(0.0f, 0.0f, -12.0f)).inRange);
	EXPECT_FALSE(creature_reach::Solve(points, glm::vec3(4.5f, 0.0f, -4.0f)).inRange);
	EXPECT_FALSE(creature_reach::Solve(points, glm::vec3(0.0f, 0.0f, 4.0f)).inRange);
}

TEST(CreatureReach, HeightDoesNotMatter)
{
	const auto low = creature_reach::Solve(FakeReach(), glm::vec3(1.0f, 0.0f, -3.0f));
	const auto high = creature_reach::Solve(FakeReach(), glm::vec3(1.0f, 50.0f, -3.0f));
	for (size_t i = 0; i < low.weights.size(); ++i)
	{
		EXPECT_NEAR(low.weights.at(i), high.weights.at(i), k_Tolerance);
	}
}

// The corners of the model's own size take the scale that the creature has now. A creature that grew on its way stops
// within its straight reach of the thing, and that place is in reach of its corners at the new scale only.
TEST(CreatureReach, TheCornersTakeTheScaleOfNow)
{
	// Corners at the height of the creature's feet, so that the straight reach is the reach along the ground
	const creature_reach::Points model {glm::vec3(2.0f, 0.0f, -1.0f), glm::vec3(-2.0f, 0.0f, -1.0f),
	                                    glm::vec3(2.0f, 0.0f, -7.0f), glm::vec3(-2.0f, 0.0f, -7.0f)};
	constexpr float k_Then = 0.0688f;
	constexpr float k_Now = 0.0821f;
	const auto scaled = creature_reach::Scaled(model, k_Now);
	EXPECT_FLOAT_EQ(scaled.at(2).x, k_Now * 2.0f);
	EXPECT_FLOAT_EQ(scaled.at(2).z, k_Now * -7.0f);
	const glm::vec3 thing {0.0f, 0.0f, -0.99f * creature_reach::StraightReach(model, k_Now)};
	EXPECT_TRUE(creature_reach::Solve(scaled, thing).inRange);
	EXPECT_FALSE(creature_reach::Solve(creature_reach::Scaled(model, k_Then), thing).inRange);
}

// The straight reach counts the height the stretched hand is at, unlike the reach along the ground
TEST(CreatureReach, TheStraightReachCountsHeight)
{
	const auto points = FakeReach();
	// Back corners weigh -0.4, the front ones 0.9: (0, 1.2, -11.8)
	EXPECT_NEAR(creature_reach::StraightReach(points, 1.0f), std::sqrt((1.2f * 1.2f) + (11.8f * 11.8f)), k_Tolerance);
	EXPECT_NEAR(creature_reach::StraightReach(points, 2.0f), 2.0f * std::sqrt((1.2f * 1.2f) + (11.8f * 11.8f)), k_Tolerance);
	// The weights are scaled first, and the squares are added from z to x
	const glm::vec3 a {1.1f, 2.3f, -3.7f};
	const glm::vec3 b {-0.7f, 4.9f, 6.1f};
	const creature_reach::Points mixed {a, a, b, b};
	const float scale = 1.37f;
	glm::vec3 sum {0.0f};
	for (const auto& [weight, point] :
	     {std::pair {-0.39999998f, a}, std::pair {-0.39999998f, a}, std::pair {0.9f, b}, std::pair {0.9f, b}})
	{
		sum += (weight * scale) * point;
	}
	const float expected = std::sqrt(((sum.z * sum.z) + (sum.y * sum.y)) + (sum.x * sum.x));
	EXPECT_EQ(std::bit_cast<uint32_t>(creature_reach::StraightReach(mixed, scale)), std::bit_cast<uint32_t>(expected));
	EXPECT_NEAR(creature_reach::MaxReach(points), 11.8f, k_Tolerance);
}

// A handful taken from a pile appears 0.95 of the straight reach from the creature, towards the pile, whether the pile
// is nearer or further than that; right on the pile's point it appears at the creature
TEST(CreatureReach, AHandfulAppearsMostOfTheReachTowardsThePile)
{
	const glm::vec2 creature {10.0f, 20.0f};
	const auto near = creature_reach::HandfulPoint(creature, {13.0f, 24.0f}, 2.0f);
	EXPECT_NEAR(near.x, 10.0f + (0.6f * 1.9f), k_Tolerance);
	EXPECT_NEAR(near.y, 20.0f + (0.8f * 1.9f), k_Tolerance);
	const auto far = creature_reach::HandfulPoint(creature, {10.0f, -80.0f}, 4.0f);
	EXPECT_NEAR(far.x, 10.0f, k_Tolerance);
	EXPECT_NEAR(far.y, 20.0f - 3.8f, k_Tolerance);
	const auto onIt = creature_reach::HandfulPoint(creature, creature, 4.0f);
	EXPECT_EQ(onIt, creature);
}

TEST(CreatureReach, TheOtherSideIsReachedMirrored)
{
	// Corners biased to the right (-x), as a right hand's are
	auto points = FakeReach();
	for (auto& point : points)
	{
		point.x -= 1.0f;
	}
	EXPECT_FALSE(creature_reach::ReachesMirrored(points, glm::vec3(-2.0f, 0.0f, -4.0f)));
	EXPECT_TRUE(creature_reach::ReachesMirrored(points, glm::vec3(2.0f, 0.0f, -4.0f)));
	const auto mirrored = creature_reach::Mirrored(points);
	for (size_t i = 0; i < points.size(); ++i)
	{
		EXPECT_FLOAT_EQ(mirrored.at(i).x, -points.at(i).x);
		EXPECT_FLOAT_EQ(mirrored.at(i).z, points.at(i).z);
	}
	// A point and its reflection blend the same on their own sides
	const auto right = creature_reach::Solve(points, glm::vec3(-1.5f, 0.0f, -3.0f));
	const auto left = creature_reach::Solve(mirrored, glm::vec3(1.5f, 0.0f, -3.0f));
	for (size_t i = 0; i < right.weights.size(); ++i)
	{
		EXPECT_NEAR(right.weights.at(i), left.weights.at(i), k_Tolerance);
	}
}

TEST(CreatureReach, MaxReachIsTheFrontStretchedAsFarAsItGoes)
{
	// -0.4 of the back pair and 0.9 of the front pair: z = 0.8 - 12.6
	EXPECT_NEAR(creature_reach::MaxReach(FakeReach()), 11.8f, k_Tolerance);
	EXPECT_NEAR(creature_reach::Centre(FakeReach()).z, -4.0f, k_Tolerance);
}

TEST(CreatureThrow, FlightTimeIsTheTimeToFallTheDistanceAlongTheGround)
{
	// The heights have no effect: only the distance along the ground counts
	EXPECT_NEAR(creature_throw::FlightTime({0.0f, 50.0f, 0.0f}, {9.81f, 0.0f, 0.0f}), 1.0f, k_Tolerance);
	EXPECT_NEAR(creature_throw::FlightTime({0.0f, 0.0f, 4.0f * 9.81f}, {0.0f, 7.0f, 0.0f}), 2.0f, k_Tolerance);
	EXPECT_EQ(creature_throw::FlightTime({3.0f, 1.0f, 3.0f}, {3.0f, 9.0f, 3.0f}), 0.0f);
}

TEST(CreatureThrow, ToThrowIntoSomethingItBacksAwayWalksUpOrStaysPut)
{
	using Kind = creature_throw::ThrowStand::Kind;
	// Height 10, keeping 10, a radius of 5: no nearer than 35 and no further than 35, then 35.01
	const glm::vec2 target {100.0f, 0.0f};
	const auto near = creature_throw::WhereToThrowFrom({90.0f, 0.0f}, target, 10.0f, 5.0f, 10.0f);
	ASSERT_TRUE(near.has_value());
	EXPECT_EQ(near->kind, Kind::BackOff);
	EXPECT_NEAR(near->point.x, 65.0f, k_Tolerance);
	EXPECT_NEAR(near->point.y, 0.0f, k_Tolerance);
	EXPECT_FLOAT_EQ(near->minDistance, 0.0f);
	EXPECT_FLOAT_EQ(near->maxDistance, 20.0f);
	const auto far = creature_throw::WhereToThrowFrom({0.0f, 0.0f}, target, 10.0f, 5.0f, 10.0f);
	ASSERT_TRUE(far.has_value());
	EXPECT_EQ(far->kind, Kind::WalkUp);
	EXPECT_EQ(far->point, target);
	EXPECT_FLOAT_EQ(far->minDistance, 35.0f);
	EXPECT_NEAR(far->maxDistance, 35.01f, k_Tolerance);
	// A small thing leaves a ring to stand in: 30 to 35 away
	const auto ring = creature_throw::WhereToThrowFrom({0.0f, 0.0f}, target, 10.0f, 0.0f, 10.0f);
	ASSERT_TRUE(ring.has_value());
	EXPECT_FLOAT_EQ(ring->minDistance, 30.0f);
	EXPECT_FLOAT_EQ(ring->maxDistance, 35.0f);
	const auto there = creature_throw::WhereToThrowFrom({68.0f, 0.0f}, target, 10.0f, 0.0f, 10.0f);
	ASSERT_TRUE(there.has_value());
	EXPECT_EQ(there->kind, Kind::There);
	// Right on top of it there is no way to back away
	EXPECT_FALSE(creature_throw::WhereToThrowFrom(target, target, 10.0f, 0.0f, 10.0f).has_value());
}

TEST(CreatureThrow, TheReleaseVelocityLandsOnTheTarget)
{
	const glm::vec3 release {1.0f, 12.0f, -3.0f};
	const glm::vec3 target {20.0f, 0.0f, -60.0f};
	const auto seconds = creature_throw::FlightTime(release, target);
	const auto velocity = creature_throw::ReleaseVelocity(target, release, seconds);
	// Gravity's half g t squared is made up in the upward speed
	EXPECT_NEAR(velocity.y, (target.y - release.y) / seconds + 0.5f * creature_throw::k_Gravity * seconds, k_Tolerance);
	// Its curve reaches the target at that time
	const auto reached =
	    release + velocity * seconds + glm::vec3(0.0f, -0.5f * creature_throw::k_Gravity * seconds * seconds, 0.0f);
	EXPECT_NEAR(reached.x, target.x, 1e-3f);
	EXPECT_NEAR(reached.y, target.y, 1e-3f);
	EXPECT_NEAR(reached.z, target.z, 1e-3f);
}

TEST(CreatureThrow, TheReleaseVelocityTakesTheFallFromTheTimeSquaredAndMultipliesByOneOverTheTime)
{
	// The game takes the time squared, times a half, times minus g, and multiplies each axis by one over the time. A
	// division by the time and a fall of minus half g times the time, times the time, give 0x40EECCCE and 0xC1B66666.
	const auto velocity = creature_throw::ReleaseVelocity({20.0f, 0.0f, -60.0f}, {1.0f, 12.0f, -3.0f}, 2.5f);
	EXPECT_EQ(std::bit_cast<uint32_t>(velocity.x), 0x40F33333u);
	EXPECT_EQ(std::bit_cast<uint32_t>(velocity.y), 0x40EECCCFu);
	EXPECT_EQ(std::bit_cast<uint32_t>(velocity.z), 0xC1B66667u);
}

TEST(CreatureThrow, ItThrowsAtNothingTooClose)
{
	// Two thirds of its height, 15 units at size 1
	EXPECT_FALSE(creature_throw::FarEnoughToThrow(9.8f, 1.0f));
	EXPECT_TRUE(creature_throw::FarEnoughToThrow(10.0f, 1.0f));
	EXPECT_FALSE(creature_throw::FarEnoughToThrow(19.0f, 2.0f));
}

TEST(CreatureThrow, HighTargetsBlendInTheHighThrow)
{
	EXPECT_FLOAT_EQ(creature_throw::HighThrowWeight(0.5f, 0.5f, 1.5f), 0.0f);
	EXPECT_FLOAT_EQ(creature_throw::HighThrowWeight(1.0f, 0.5f, 1.5f), 0.5f);
	// The game keeps no limit on the weight
	EXPECT_FLOAT_EQ(creature_throw::HighThrowWeight(3.0f, 0.5f, 1.5f), 2.5f);
	EXPECT_FLOAT_EQ(creature_throw::HighThrowWeight(-2.0f, 0.5f, 1.5f), -2.5f);
	// The hand slopes are -1 and 1, so a throw that rises as fast as it goes along the ground is all the high throw
	const creature_throw::HurlHands hands {.flatSpeed = 3.0f, .highSpeed = 7.0f};
	EXPECT_FLOAT_EQ(creature_throw::HurlHighWeight(hands, {.speed = 10.0f, .rise = 10.0f}), 1.0f);
	EXPECT_FLOAT_EQ(creature_throw::HurlHighWeight(hands, {.speed = 10.0f, .rise = 0.0f}), 0.5f);
	EXPECT_FLOAT_EQ(creature_throw::HurlHighWeight(hands, {.speed = 10.0f, .rise = -10.0f}), 0.0f);
}

TEST(CreatureThrow, TheThrowStepsAtTheSpeedOfTheThrowNearTheThrowTime)
{
	// The hand moves 10 units a second at size 1 in both throws; the throw goes 20 units a second along the ground
	const creature_throw::HurlHands hands {.flatSpeed = 10.0f, .highSpeed = 10.0f};
	const creature_throw::HurlLift lift {.speed = 20.0f};
	// 100 ms x 20 x 1.6 / 10 = 320 ms at the throw time; the clip step of 100 ms 400 ms or more away; between, a blend
	EXPECT_EQ(creature_throw::HurlStepMs(hands, lift, 0.5f, 1.0f, 100, 100, 1000, 1000), 320);
	EXPECT_EQ(creature_throw::HurlStepMs(hands, lift, 0.5f, 1.0f, 100, 100, 1200, 1000), 210);
	EXPECT_EQ(creature_throw::HurlStepMs(hands, lift, 0.5f, 1.0f, 100, 100, 600, 1000), 100);
	EXPECT_EQ(creature_throw::HurlStepMs(hands, lift, 0.5f, 1.0f, 100, 100, 0, 1000), 100);
}

TEST(CreatureThrow, TossingKeepsSomeOfTheHandsSpeed)
{
	// The hand moved 1 unit ahead in the last 100 ms: 10 units a second
	const auto hand = creature_throw::HandVelocity(glm::vec3(0.0f, 0.0f, -2.0f), glm::vec3(0.0f, 0.0f, -1.0f), 100.0f);
	EXPECT_NEAR(hand.z, -10.0f, k_Tolerance);
	const auto plain = creature_throw::TossVelocity(glm::vec3(3.0f, 1.0f, -10.0f), false, GameHeading(0.0f), 1.0f, 0.6f);
	EXPECT_NEAR(plain.x, 1.8f, k_Tolerance);
	EXPECT_NEAR(plain.z, -6.0f, k_Tolerance);
	// Tossed with the other hand it goes the other way sideways; turned with the creature
	const auto mirrored = creature_throw::TossVelocity(glm::vec3(3.0f, 1.0f, -10.0f), true, GameHeading(0.0f), 1.0f, 0.6f);
	EXPECT_NEAR(mirrored.x, -1.8f, k_Tolerance);
	// Ahead is -z at a heading of 0 and +x at a quarter turn
	const auto turned =
	    creature_throw::TossVelocity(glm::vec3(0.0f, 0.0f, -10.0f), false, GameHeading(glm::half_pi<float>()), 1.0f, 1.0f);
	EXPECT_NEAR(turned.x, 10.0f, k_Tolerance);
	EXPECT_NEAR(turned.z, 0.0f, k_Tolerance);
	// Its size makes it faster
	const auto bigger = creature_throw::TossVelocity(glm::vec3(3.0f, 1.0f, -10.0f), false, GameHeading(0.0f), 2.0f, 0.6f);
	EXPECT_NEAR(bigger.z, -12.0f, k_Tolerance);
}

TEST(CreatureThrow, TheTossTakesTheShareBeforeTheSizeAndTurnsByTheHeadingAsTheGameDoes)
{
	// The game multiplies by the share and then the size, keeps the cosine as a float and the sine wide. The size
	// first and a turn by a float matrix give 0xC0984974 and 0xC10EAEEA.
	const auto velocity =
	    creature_throw::TossVelocity(glm::vec3(-10.48f, 1.77f, -5.2f), false, GameHeading(0.62f), 1.44f, 0.6f);
	EXPECT_EQ(std::bit_cast<uint32_t>(velocity.x), 0xC0984976u);
	EXPECT_EQ(std::bit_cast<uint32_t>(velocity.y), 0x3FC3BF73u);
	EXPECT_EQ(std::bit_cast<uint32_t>(velocity.z), 0xC10EAEEBu);
}

TEST(CreatureThrow, TheTossPointIsTheMiddleOfTheEndsOfTheHandsBranches)
{
	constexpr auto k_None = skeletal_animation::k_NoParent;
	// 0 root; 1 arm; 2 hand and 3 a bone after it on the arm; 4, 5 fingers of the hand, 6 a tip on finger 5; 7 a tip on
	// bone 3; 8 one more bone on the arm
	const std::vector<uint32_t> parents {k_None, 0, 1, 1, 2, 2, 5, 3, 1};
	// Bone 8 has a number after the hand, so its branch counts as well
	EXPECT_EQ(creature_throw::TossPointBones(parents, 2), (std::vector<uint32_t> {4, 6, 7, 8}));
	// From the last bone under the arm, only its own branch
	EXPECT_EQ(creature_throw::TossPointBones(parents, 8), (std::vector<uint32_t> {8}));
	// From bone 3, its tip and bone 8
	EXPECT_EQ(creature_throw::TossPointBones(parents, 3), (std::vector<uint32_t> {7, 8}));
	EXPECT_TRUE(creature_throw::TossPointBones(parents, 20).empty());
}

TEST(CreatureObjectActions, AThrowIntoAStoreIsOverOnlyOnceTheThingHasComeDown)
{
	EXPECT_FALSE(creature_object_actions::ThrowOver(false, false, false));
	EXPECT_TRUE(creature_object_actions::ThrowOver(true, false, true));
	EXPECT_FALSE(creature_object_actions::ThrowOver(true, true, true));
	EXPECT_TRUE(creature_object_actions::ThrowOver(true, true, false));
}

// The time of a reach that loses its thing decreases by one step in that turn and in each turn after it. The action
// fails at the start of the reach.
TEST(CreatureObjectActions, AReachThatLosesItsThingGoesToItsStart)
{
	using creature_object_actions::WithdrawStart;
	using creature_object_actions::WithdrawStep;
	EXPECT_FLOAT_EQ(WithdrawStart(351.0f, 117.0f), 234.0f);
	EXPECT_FLOAT_EQ(WithdrawStart(0.0f, 117.0f), 0.0f);
	EXPECT_FLOAT_EQ(WithdrawStart(100.0f, 117.0f), 0.0f);
	EXPECT_EQ(WithdrawStep(234.0f, 117.0f), std::optional(117.0f));
	EXPECT_EQ(WithdrawStep(117.0f, 117.0f), std::optional(0.0f));
	EXPECT_EQ(WithdrawStep(116.0f, 117.0f), std::nullopt);
	EXPECT_EQ(WithdrawStep(0.0f, 117.0f), std::nullopt);
	// The time of a creature that is frozen does not change
	EXPECT_EQ(WithdrawStep(0.0f, 0.0f), std::optional(0.0f));
}

TEST(CreatureObjectActions, APersonOrAnimalInACreaturesHandGoesIntoItsStateForTheHand)
{
	using creature_object_actions::HoldStart;
	using creature_object_actions::HoldStartFor;
	// A villager or an animal picked up from the ground, caught or taken from the player's hand is held
	EXPECT_EQ(HoldStartFor(true, false, true), HoldStart::IntoHandState);
	// One whose state does not let it go into the hand is let go, and the take fails
	EXPECT_EQ(HoldStartFor(true, false, false), HoldStart::Refused);
	// A thing with no living state, and a creature held by another creature, keep what they have
	EXPECT_EQ(HoldStartFor(false, false, false), HoldStart::NoChange);
	EXPECT_EQ(HoldStartFor(true, true, false), HoldStart::NoChange);
}

TEST(CreatureObjectActions, AThingLeftOutOfSightByAStoppedEatIsSwallowedOrFalls)
{
	using creature_object_actions::EatenThingEnd;
	using creature_object_actions::EatenThingEndFor;
	// Between the bite and the end of the eat, the thing waits out of sight
	EXPECT_EQ(EatenThingEndFor(true, true), EatenThingEnd::Wait);
	// The eat stopped early: the creature swallows it at once
	EXPECT_EQ(EatenThingEndFor(false, true), EatenThingEnd::Swallow);
	// The creature is gone: the thing comes back into sight and falls
	EXPECT_EQ(EatenThingEndFor(false, false), EatenThingEnd::Fall);
	EXPECT_EQ(EatenThingEndFor(true, false), EatenThingEnd::Fall);
}

TEST(CreatureObjectActions, AHeldPersonOrAnimalIsLostFromTheHandWhenTheCreatureSwallowsOtherFood)
{
	using creature_object_actions::HeldAtOtherMeal;
	using creature_object_actions::HeldAtOtherMealFor;
	// A person or an animal stays in the world, out of the map and out of sight
	EXPECT_EQ(HeldAtOtherMealFor(true), HeldAtOtherMeal::LostFromHand);
	// A thing that is not alive goes
	EXPECT_EQ(HeldAtOtherMealFor(false), HeldAtOtherMeal::Goes);
}

TEST(CreatureObjectActions, APlanThatNamesOtherFoodSwallowsTheNamedThing)
{
	using creature_object_actions::SwallowsOtherMeal;
	// It holds a person, an animal or a thing that is not alive, and the plan names another thing
	EXPECT_TRUE(SwallowsOtherMeal({.holds = true, .namedThingExists = true}));
	// It holds the named thing, it holds nothing, or the named thing is gone: the usual eat
	EXPECT_FALSE(SwallowsOtherMeal({.holds = true, .holdsNamedThing = true, .namedThingExists = true}));
	EXPECT_FALSE(SwallowsOtherMeal({.namedThingExists = true}));
	EXPECT_FALSE(SwallowsOtherMeal({.holds = true}));
	// A held creature is eaten as it is
	EXPECT_FALSE(SwallowsOtherMeal({.holds = true, .namedThingExists = true, .heldIsCreature = true}));
}

TEST(CreatureObjectActions, ACreatureBringsBackUpWhatCantBeEaten)
{
	EXPECT_FALSE(creature_object_actions::BringsBackUp(false, false));
	// Sable, made indestructible for her lessons, and anything the scripts hold in a cutscene
	EXPECT_TRUE(creature_object_actions::BringsBackUp(true, false));
	EXPECT_TRUE(creature_object_actions::BringsBackUp(false, true));
	EXPECT_TRUE(creature_object_actions::BringsBackUp(true, true));
}

TEST(CreatureObjectActions, ACreatureLeavesAloneWhatAScriptKeepsFromIt)
{
	using creature_object_actions::MayPickUp;
	EXPECT_TRUE(MayPickUp({}));
	// The Saviour's fisherman's wife, while her challenge's script has said she can't be picked up
	EXPECT_FALSE(MayPickUp({.cannotBePickedUp = true, .inScript = true}));
	// Once the script lets her be picked up, the player's creature may, though the script still holds her
	EXPECT_TRUE(MayPickUp({.inScript = true}));
	// A computer player's creature leaves her alone, unless a script controls it
	EXPECT_FALSE(MayPickUp({.inScript = true, .computerCreatureNotScripted = true}));
	EXPECT_TRUE(MayPickUp({.computerCreatureNotScripted = true}));
	EXPECT_FALSE(MayPickUp({.villagerAtHome = true}));
	EXPECT_FALSE(MayPickUp({.worshippingForCreaturesPlayer = true}));
}

TEST(CreatureObjectActions, ACreatureLiftsOnlyWhatFitsItsReachAndWeight)
{
	using creature_object_actions::CanLift;
	const creature_object_actions::LiftFacts fits {
	    .creatureRadius = 6.0f, .thingRadius = 2.0f, .reach = 8.0f, .creatureWeight = 100.0f, .thingWeight = 80.0f};
	// Both radii exactly within the reach, and exactly 0.8 of the creature's weight, still lift
	EXPECT_TRUE(CanLift(fits));
	auto tooBig = fits;
	tooBig.thingRadius = 2.01f;
	EXPECT_FALSE(CanLift(tooBig));
	auto tooHeavy = fits;
	tooHeavy.thingWeight = 80.01f;
	EXPECT_FALSE(CanLift(tooHeavy));
	// The rule applies to picking up wherever the thing is too
	EXPECT_FALSE(creature_object_actions::MayPickUp({.lift = tooHeavy}));
	EXPECT_FALSE(creature_object_actions::MayPickUpWhereverItIs({.lift = tooBig}));
	EXPECT_TRUE(creature_object_actions::MayPickUp({.lift = fits}));
}

TEST(CreatureObjectActions, ACreatureLeavesArtefactsAndWhatItsLeashIsTiedTo)
{
	using creature_object_actions::MayPickUp;
	EXPECT_FALSE(MayPickUp({.townArtefact = true}));
	EXPECT_FALSE(MayPickUp({.leashTiedToIt = true}));
	// Nor may it be given what its leash is tied to
	EXPECT_FALSE(creature_object_actions::MayPickUpWhereverItIs({.leashTiedToIt = true}));
}

TEST(CreatureObjectActions, ACreaturePicksUpOnlyWhatIsInTheMap)
{
	using creature_object_actions::MayPickUp;
	// Not out of the map: in a hand, flying or carried by a tornado...
	EXPECT_FALSE(MayPickUp({.inMapOrHeldByCreature = false}));
	// ...but a hand may give it such a thing
	EXPECT_TRUE(creature_object_actions::MayPickUpWhereverItIs({.inMapOrHeldByCreature = false}));
}

TEST(CreatureObjectActions, TakingFromAHandSkipsTheRulesForTheLand)
{
	using creature_object_actions::MayPickUpWhereverItIs;
	// A hand may give a creature a town's artefact, a worshipper, or what a script holds
	EXPECT_TRUE(MayPickUpWhereverItIs({.townArtefact = true}));
	EXPECT_TRUE(MayPickUpWhereverItIs({.worshippingForCreaturesPlayer = true}));
	EXPECT_TRUE(MayPickUpWhereverItIs({.inScript = true, .computerCreatureNotScripted = true}));
	// but never what a script said can't be picked up, nor a villager at home
	EXPECT_FALSE(MayPickUpWhereverItIs({.cannotBePickedUp = true}));
	EXPECT_FALSE(MayPickUpWhereverItIs({.villagerAtHome = true}));
}

TEST(CreatureObjectActions, OnlyAThingsOwnStateKeepsItFromBeingCaught)
{
	using creature_object_actions::MayBeCaught;
	EXPECT_TRUE(MayBeCaught({.inScript = true, .computerCreatureNotScripted = true}));
	EXPECT_TRUE(MayBeCaught({.townArtefact = true, .inMapOrHeldByCreature = false, .leashTiedToIt = true}));
	EXPECT_FALSE(MayBeCaught({.cannotBePickedUp = true}));
	EXPECT_FALSE(MayBeCaught({.villagerAtHome = true}));
}

TEST(CreatureObjectActions, EachKindOfThingHasItsOwnRuleForBeingPickedUp)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::MayPickUpKind;
	const creature_object_actions::PickUpFacts outOfReach {.townArtefact = true, .inMapOrHeldByCreature = false};
	// Never, whatever holds
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::Never, .canBePickedUp = true}, {}));
	// The football and a creed always, even out of the map or too big
	EXPECT_TRUE(MayPickUpKind({.rule = KindRule::Always, .canBePickedUp = true}, outOfReach));
	// A bird only when low over the land, whatever else holds
	EXPECT_TRUE(MayPickUpKind({.rule = KindRule::Bird, .canBePickedUp = true, .low = true}, outOfReach));
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::Bird, .canBePickedUp = true, .low = false}, {}));
	// A pile unless a script said no, and only a kind that may fly about
	EXPECT_TRUE(MayPickUpKind({.rule = KindRule::Pile, .canBePickedUp = true, .mayFly = true}, outOfReach));
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::Pile, .canBePickedUp = true, .mayFly = false}, {}));
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::Pile, .canBePickedUp = true, .mayFly = true}, {.cannotBePickedUp = true}));
	// Anything else by the whole rule
	EXPECT_TRUE(MayPickUpKind({.rule = KindRule::Whole, .canBePickedUp = true}, {}));
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::Whole, .canBePickedUp = true}, outOfReach));
}

TEST(CreatureObjectActions, InCreatureIsleACreaturePicksUpAListedStaticThatNoScriptRefuses)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::MayPickUpKind;
	const creature_object_actions::PickUpFacts outOfReach {.townArtefact = true, .inMapOrHeldByCreature = false};
	// A marble or a toy, also out of the map or too big
	EXPECT_TRUE(MayPickUpKind({.rule = KindRule::ListedStatic, .canBePickedUp = true, .listed = true}, outOfReach));
	// Not when a script said that it cannot be picked up, also when it is a toy
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::ListedStatic, .canBePickedUp = true, .toy = true, .listed = true},
	                           {.cannotBePickedUp = true}));
	// A static that is not in the list, also when its model is a toy
	EXPECT_FALSE(MayPickUpKind({.rule = KindRule::ListedStatic, .canBePickedUp = true, .toy = true}, {}));
}

TEST(CreatureObjectActions, InCreatureIsleAScriptedCreaturePicksUpALockedAnimal)
{
	using creature_object_actions::KindFacts;
	using creature_object_actions::KindRule;
	using creature_object_actions::MayPickUpKind;
	const KindFacts isle {.rule = KindRule::ScriptedLiving, .canBePickedUp = true};
	const KindFacts base {.rule = KindRule::Whole, .canBePickedUp = true};
	// The wolf of the herding trial takes a sheep that the script locked, also when it is out of the map
	EXPECT_TRUE(MayPickUpKind(isle, {.cannotBePickedUp = true, .creatureScripted = true}));
	EXPECT_TRUE(MayPickUpKind(isle, {.cannotBePickedUp = true, .creatureScripted = true, .inMapOrHeldByCreature = false}));
	// The creature of the player does not take it, and the base game refuses each creature
	EXPECT_FALSE(MayPickUpKind(isle, {.cannotBePickedUp = true}));
	EXPECT_FALSE(MayPickUpKind(base, {.cannotBePickedUp = true, .creatureScripted = true}));
	// The whole rule holds for an animal that no script locked
	EXPECT_TRUE(MayPickUpKind(isle, {}));
	EXPECT_FALSE(MayPickUpKind(isle, {.creatureScripted = true, .inMapOrHeldByCreature = false}));
}

TEST(CreatureObjectActions, TheFactsThatARuleDoesNotReadDoNotChangeItsAnswer)
{
	using creature_object_actions::KindFacts;
	using creature_object_actions::KindRule;
	using creature_object_actions::MayPickUpKind;
	using creature_object_actions::PickUpFacts;
	using creature_object_actions::PickUpFactsUsed;
	constexpr std::array k_Rules {KindRule::Never,        KindRule::Always,        KindRule::Toy,   KindRule::Bird,
	                              KindRule::Mushroom,     KindRule::Pile,          KindRule::Whole, KindRule::Scaffold,
	                              KindRule::ListedStatic, KindRule::ScriptedLiving};
	const std::array lifts {std::optional<creature_object_actions::LiftFacts> {},
	                        std::optional(creature_object_actions::LiftFacts {.reach = 1.0f, .creatureWeight = 1.0f}),
	                        std::optional(creature_object_actions::LiftFacts {.thingRadius = 2.0f, .reach = 1.0f})};
	for (const auto rule : k_Rules)
	{
		// Each set of the six kind flags
		for (uint32_t kindBits = 0; kindBits < (1u << 6); ++kindBits)
		{
			const KindFacts kind {.rule = rule,
			                      .canBePickedUp = (kindBits & 1u) != 0,
			                      .toy = (kindBits & 2u) != 0,
			                      .low = (kindBits & 4u) != 0,
			                      .mayFly = (kindBits & 8u) != 0,
			                      .handCanTake = (kindBits & 16u) != 0,
			                      .listed = (kindBits & 32u) != 0};
			const auto used = creature_object_actions::PickUpFactsUsedBy(kind);
			// Each set of the nine pick-up flags, with each lift
			for (uint32_t bits = 0; bits < (1u << 9); ++bits)
			{
				for (const auto& lift : lifts)
				{
					const PickUpFacts facts {.cannotBePickedUp = (bits & 1u) != 0,
					                         .villagerAtHome = (bits & 2u) != 0,
					                         .worshippingForCreaturesPlayer = (bits & 4u) != 0,
					                         .inScript = (bits & 8u) != 0,
					                         .computerCreatureNotScripted = (bits & 16u) != 0,
					                         .creatureScripted = (bits & 256u) != 0,
					                         .townArtefact = (bits & 32u) != 0,
					                         .inMapOrHeldByCreature = (bits & 64u) != 0,
					                         .leashTiedToIt = (bits & 128u) != 0,
					                         .lift = lift};
					PickUpFacts read;
					if (used == PickUpFactsUsed::Refusal)
					{
						read.cannotBePickedUp = facts.cannotBePickedUp;
					}
					else if (used == PickUpFactsUsed::All)
					{
						read = facts;
					}
					EXPECT_EQ(MayPickUpKind(kind, read), MayPickUpKind(kind, facts))
					    << static_cast<int>(rule) << " " << kindBits << " " << bits;
				}
			}
		}
	}
}

TEST(CreatureObjectActions, EachKindOfThingTakesItsRule)
{
	using creature_object_actions::CanBePickedUp;
	using creature_object_actions::KindRule;
	using creature_object_actions::RuleOf;
	using creature_object_actions::Thing;
	// A creature never picks up a creature, but the kind of a creature does not say no by itself
	EXPECT_EQ(RuleOf(Thing::Creature), KindRule::Never);
	EXPECT_TRUE(CanBePickedUp(Thing::Creature));
	EXPECT_EQ(RuleOf(Thing::Other), KindRule::Never);
	EXPECT_EQ(RuleOf(Thing::Ball), KindRule::Always);
	EXPECT_EQ(RuleOf(Thing::Creed), KindRule::Always);
	EXPECT_EQ(RuleOf(Thing::Bird), KindRule::Bird);
	EXPECT_EQ(RuleOf(Thing::Pile), KindRule::Pile);
	for (const auto thing : {Thing::Villager, Thing::Animal, Thing::MobileObject, Thing::Pot})
	{
		EXPECT_EQ(RuleOf(thing), KindRule::Whole);
		EXPECT_TRUE(CanBePickedUp(thing));
	}
}

TEST(CreatureObjectActions, RocksBonfiresAndTreesTakeTheWholeRule)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::Thing;
	for (const auto thing : {Thing::Rock, Thing::Bonfire, Thing::DeadTree, Thing::Tree})
	{
		EXPECT_EQ(creature_object_actions::RuleOf(thing), KindRule::Whole);
		EXPECT_TRUE(creature_object_actions::CanBePickedUp(thing));
		const creature_object_actions::KindFacts kind {.rule = KindRule::Whole, .canBePickedUp = true};
		// A town's artefact stays where it is, but a hand may give it
		EXPECT_FALSE(creature_object_actions::MayPickUpKind(kind, {.townArtefact = true}));
		EXPECT_TRUE(creature_object_actions::MayTakeKindFromHand(kind, {.townArtefact = true}));
	}
}

TEST(CreatureObjectActions, OfOtherStaticsOnlyTheToysArePickedUp)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::Thing;
	EXPECT_EQ(creature_object_actions::RuleOf(Thing::Static), KindRule::Toy);
	const creature_object_actions::KindFacts toy {.rule = KindRule::Toy, .canBePickedUp = true, .toy = true};
	const creature_object_actions::KindFacts statue {.rule = KindRule::Toy, .canBePickedUp = true, .toy = false};
	// A toy whatever else holds, even an artefact out of the map
	EXPECT_TRUE(creature_object_actions::MayPickUpKind(toy, {.townArtefact = true, .inMapOrHeldByCreature = false}));
	EXPECT_FALSE(creature_object_actions::MayPickUpKind(statue, {}));
	// but a hand may give a creature any static that fits
	EXPECT_TRUE(creature_object_actions::MayTakeKindFromHand(statue, {}));
	// Lanterns and shields no hand holds; vortices and teleport stones a creature never picks up
	for (const auto thing : {Thing::Lantern, Thing::Shield, Thing::Vortex, Thing::TeleportStone})
	{
		EXPECT_EQ(creature_object_actions::RuleOf(thing), KindRule::Never);
	}
	EXPECT_FALSE(creature_object_actions::CanBePickedUp(Thing::Lantern));
	EXPECT_FALSE(creature_object_actions::CanBePickedUp(Thing::Shield));
	// The kind of a vortex says no as well, so nothing gives a vortex to a creature or lets a creature catch it
	EXPECT_FALSE(creature_object_actions::CanBePickedUp(Thing::Vortex));
}

TEST(CreatureObjectActions, AMagicMushroomIsPickedUpUnlessAScriptSaidNo)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::Thing;
	EXPECT_EQ(creature_object_actions::RuleOf(Thing::MagicMushroom), KindRule::Mushroom);
	const creature_object_actions::KindFacts mushroom {.rule = KindRule::Mushroom, .canBePickedUp = false};
	EXPECT_TRUE(creature_object_actions::MayPickUpKind(mushroom, {.townArtefact = true, .inMapOrHeldByCreature = false}));
	EXPECT_FALSE(creature_object_actions::MayPickUpKind(mushroom, {.cannotBePickedUp = true}));
	// Its kind says no by itself, so a creature never takes one from a hand nor catches one
	EXPECT_FALSE(creature_object_actions::CanBePickedUp(Thing::MagicMushroom));
	EXPECT_FALSE(creature_object_actions::MayTakeKindFromHand(mushroom, {}));
}

TEST(CreatureObjectActions, TheToysAreKnownByTheirModels)
{
	using creature_object_actions::Toy;
	using creature_object_actions::ToyOf;
	EXPECT_EQ(ToyOf(MeshId::ObjectToyBall), Toy::Ball);
	EXPECT_EQ(ToyOf(MeshId::ObjectToyBowlingBall), Toy::BowlingBall);
	EXPECT_EQ(ToyOf(MeshId::ObjectToyCuddly), Toy::Cuddly);
	EXPECT_EQ(ToyOf(MeshId::ObjectToyDice), Toy::Die);
	EXPECT_EQ(ToyOf(MeshId::ObjectToySkittle), Toy::Skittle);
	EXPECT_FALSE(ToyOf(MeshId::Dummy).has_value());
}

TEST(CreatureObjectActions, TheBaseGameKnowsAToyBallByItsModelAndCreatureIsleByItsKind)
{
	using creature_object_actions::EditionRulesOf;
	using creature_object_actions::IsToyBallStatic;
	const auto base = EditionRulesOf(edition::Edition::Base).toyBall;
	const auto isle = EditionRulesOf(edition::Edition::CreatureIsle).toyBall;
	EXPECT_TRUE(IsToyBallStatic(base, MeshId::ObjectToyBall, MobileStaticInfo::None));
	EXPECT_FALSE(IsToyBallStatic(base, MeshId::ObjectToyBowlingBall, MobileStaticInfo::ToyBowlingBall));
	EXPECT_FALSE(IsToyBallStatic(base, MeshId::Dummy, creature_object_actions::k_SoftBallKind));
	// Creature Isle reads the kind, not the model: the toy ball, the bowling ball and the soft ball
	EXPECT_TRUE(IsToyBallStatic(isle, MeshId::Dummy, MobileStaticInfo::ToyBall));
	EXPECT_TRUE(IsToyBallStatic(isle, MeshId::Dummy, MobileStaticInfo::ToyBowlingBall));
	EXPECT_TRUE(IsToyBallStatic(isle, MeshId::Dummy, creature_object_actions::k_SoftBallKind));
	EXPECT_FALSE(IsToyBallStatic(isle, MeshId::ObjectToyBall, MobileStaticInfo::ToySkittle));
}

TEST(CreatureObjectActions, AKickOfTheSoftBallMakesOneOfThreeSounds)
{
	EXPECT_EQ(creature_object_actions::SoftBallKickSound(0), 646);
	EXPECT_EQ(creature_object_actions::SoftBallKickSound(1), 647);
	EXPECT_EQ(creature_object_actions::SoftBallKickSound(2), 648);
	EXPECT_EQ(creature_object_actions::SoftBallKickSound(3), 646);
}

TEST(CreatureObjectActions, InCreatureIsleAKickNeedsTheThingLowAndAToyBallNear)
{
	using creature_object_actions::LowAndNearEnoughToKick;
	EXPECT_FALSE(creature_object_actions::EditionRulesOf(edition::Edition::Base).kickNeedsLowAndNear);
	EXPECT_TRUE(creature_object_actions::EditionRulesOf(edition::Edition::CreatureIsle).kickNeedsLowAndNear);
	// A creature 30 high: each limit is 15
	EXPECT_TRUE(LowAndNearEnoughToKick(14.9f, 100.0f, false, 30.0f));
	EXPECT_FALSE(LowAndNearEnoughToKick(15.0f, 0.0f, false, 30.0f));
	EXPECT_TRUE(LowAndNearEnoughToKick(0.0f, 14.9f, true, 30.0f));
	EXPECT_FALSE(LowAndNearEnoughToKick(0.0f, 15.0f, true, 30.0f));
	EXPECT_FALSE(LowAndNearEnoughToKick(20.0f, 1.0f, true, 30.0f));
	// A value that does not compare does not stop the kick
	EXPECT_TRUE(LowAndNearEnoughToKick(std::nanf(""), std::nanf(""), true, 30.0f));
}

TEST(CreatureObjectActions, ABuildingPieceIsCaughtButNeverPickedUpFromTheLand)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::Thing;
	EXPECT_EQ(creature_object_actions::RuleOf(Thing::BuildingPiece), KindRule::Never);
	EXPECT_TRUE(creature_object_actions::CanBePickedUp(Thing::BuildingPiece));
	const creature_object_actions::KindFacts piece {
	    .thing = Thing::BuildingPiece, .rule = KindRule::Never, .canBePickedUp = true};
	EXPECT_FALSE(creature_object_actions::MayPickUpKind(piece, {}));
	EXPECT_TRUE(creature_object_actions::MayCatchKind(piece, {}));
	EXPECT_TRUE(creature_object_actions::MayTakeKindFromHand(piece, {}));
	// A piece is a static: it is food in the hand, and it does damage when thrown, as a rock does
	EXPECT_TRUE(creature_object_actions::IsStatic(Thing::BuildingPiece));
	EXPECT_TRUE(creature_object_actions::MayEatHeld(piece, false));
}

TEST(CreatureObjectActions, ARewardChestTakesTheWholeRule)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::Thing;
	EXPECT_EQ(creature_object_actions::RuleOf(Thing::Reward), KindRule::Whole);
	EXPECT_TRUE(creature_object_actions::CanBePickedUp(Thing::Reward));
	const creature_object_actions::KindFacts chest {.thing = Thing::Reward, .rule = KindRule::Whole, .canBePickedUp = true};
	EXPECT_TRUE(creature_object_actions::MayPickUpKind(chest, {}));
	EXPECT_TRUE(creature_object_actions::MayCatchKind(chest, {}));
	EXPECT_FALSE(creature_object_actions::MayCatchKind(chest, {.cannotBePickedUp = true}));
	EXPECT_FALSE(creature_object_actions::IsStatic(Thing::Reward));
}

TEST(CreatureObjectActions, AScaffoldIsPickedUpOnlyWhenAHandCanTakeIt)
{
	using creature_object_actions::KindRule;
	using creature_object_actions::Thing;
	EXPECT_EQ(creature_object_actions::RuleOf(Thing::Scaffold), KindRule::Scaffold);
	EXPECT_TRUE(creature_object_actions::CanBePickedUp(Thing::Scaffold));
	const creature_object_actions::KindFacts kept {.thing = Thing::Scaffold, .rule = KindRule::Scaffold, .canBePickedUp = true};
	auto free = kept;
	free.handCanTake = true;
	EXPECT_FALSE(creature_object_actions::MayPickUpKind(kept, {}));
	EXPECT_TRUE(creature_object_actions::MayPickUpKind(free, {}));
	EXPECT_FALSE(creature_object_actions::MayPickUpKind(free, {.townArtefact = true}));
	// A give and a catch do not ask whether a hand can take it
	EXPECT_TRUE(creature_object_actions::MayTakeKindFromHand(kept, {}));
	EXPECT_TRUE(creature_object_actions::MayCatchKind(kept, {}));
}

TEST(CreatureObjectActions, BuildingsFeaturesLanternsAndShieldsSayNoToAnyPickUp)
{
	using creature_object_actions::Thing;
	for (const auto thing : {Thing::Other, Thing::Fixture, Thing::Lantern, Thing::Shield, Thing::MagicMushroom, Thing::Vortex})
	{
		EXPECT_FALSE(creature_object_actions::CanBePickedUp(thing));
		const creature_object_actions::KindFacts kind {.thing = thing, .canBePickedUp = false};
		EXPECT_FALSE(creature_object_actions::MayCatchKind(kind, {}));
		EXPECT_FALSE(creature_object_actions::MayTakeKindFromHand(kind, {}));
	}
	for (const auto thing :
	     {Thing::Villager, Thing::Animal, Thing::Bird, Thing::Ball, Thing::Creed, Thing::MobileObject, Thing::Pot, Thing::Pile,
	      Thing::Rock, Thing::Bonfire, Thing::DeadTree, Thing::Tree, Thing::Static, Thing::TeleportStone, Thing::Creature})
	{
		EXPECT_TRUE(creature_object_actions::CanBePickedUp(thing));
	}
}

TEST(CreatureObjectActions, OnlyTheKindsOwnSayCountsForAGiveOrACatch)
{
	using creature_object_actions::KindRule;
	// A bird high in the air may still be given or caught: those go by the kind's own say, not its rule
	const creature_object_actions::KindFacts highBird {.rule = KindRule::Bird, .canBePickedUp = true, .low = false};
	EXPECT_TRUE(creature_object_actions::MayTakeKindFromHand(highBird, {}));
	EXPECT_TRUE(creature_object_actions::MayCatchKind(highBird, {}));
	const creature_object_actions::KindFacts never {.rule = KindRule::Never, .canBePickedUp = false};
	EXPECT_FALSE(creature_object_actions::MayTakeKindFromHand(never, {}));
	EXPECT_FALSE(creature_object_actions::MayCatchKind(never, {}));
	// Giving still minds the size and the leash
	EXPECT_FALSE(creature_object_actions::MayTakeKindFromHand(highBird, {.leashTiedToIt = true}));
}

TEST(CreatureFeedback, AStrokeLandsOnTheNearestPart)
{
	std::array<glm::vec3, creature_feedback::k_BodyPartCount> parts {};
	for (size_t i = 0; i < parts.size(); ++i)
	{
		parts.at(i) = glm::vec3(static_cast<float>(i) * 10.0f, 0.0f, 0.0f);
	}
	EXPECT_EQ(creature_feedback::NearestPart(glm::vec3(1.0f, 2.0f, 0.0f), parts), creature_feedback::BodyPart::Head);
	EXPECT_EQ(creature_feedback::NearestPart(glm::vec3(31.0f, 0.0f, 0.0f), parts), creature_feedback::BodyPart::Belly);
	EXPECT_EQ(creature_feedback::NearestPart(glm::vec3(200.0f, 0.0f, 0.0f), parts), creature_feedback::BodyPart::LeftHand);
	// The left side's rewards are the right's mirrored
	EXPECT_EQ(creature_feedback::k_RewardAnimations.at(1), creature_feedback::k_RewardAnimations.at(2));
	EXPECT_TRUE(creature_feedback::k_RewardMirrored.at(2));
	EXPECT_FALSE(creature_feedback::k_RewardMirrored.at(1));
}

TEST(CreatureFeedback, SlapsAreClassedByHeightAndSpeed)
{
	constexpr float k_Height = 15.0f;
	// Too slow, or too high or under the ground, is no slap
	EXPECT_FALSE(creature_feedback::ClassifySlap(7.0f, 5.0f * k_Height, k_Height, false).has_value());
	EXPECT_FALSE(creature_feedback::ClassifySlap(17.0f, 100.0f, k_Height, false).has_value());
	EXPECT_FALSE(creature_feedback::ClassifySlap(-1.0f, 100.0f, k_Height, false).has_value());
	// Feet, waist and head, gently below nine heights a second
	const auto feet = creature_feedback::ClassifySlap(3.0f, 100.0f, k_Height, false);
	ASSERT_TRUE(feet.has_value());
	EXPECT_EQ(feet->animation, 175u);
	EXPECT_TRUE(feet->gentle);
	const auto waist = creature_feedback::ClassifySlap(9.0f, 200.0f, k_Height, true);
	ASSERT_TRUE(waist.has_value());
	EXPECT_EQ(waist->animation, 167u);
	EXPECT_FALSE(waist->gentle);
	EXPECT_TRUE(waist->mirrored);
	const auto head = creature_feedback::ClassifySlap(12.0f, 200.0f, k_Height, false);
	ASSERT_TRUE(head.has_value());
	EXPECT_EQ(head->animation, 165u);
}

TEST(CreatureFeedback, SlapHeightLimitsAreComparedAsDoubles)
{
	// The nearest float to 0.7 is less than 0.7 as a double, thus the slap is at the waist
	const auto waist = creature_feedback::ClassifySlap(0.7f, 100.0f, 1.0f, false);
	ASSERT_TRUE(waist.has_value());
	EXPECT_EQ(waist->band, creature_feedback::SlapBand::Waist);
	// The nearest float to 0.4 is more than 0.4 as a double, thus the slap is at the waist
	const auto aboveFeet = creature_feedback::ClassifySlap(0.4f, 100.0f, 1.0f, false);
	ASSERT_TRUE(aboveFeet.has_value());
	EXPECT_EQ(aboveFeet->band, creature_feedback::SlapBand::Waist);
	// The nearest float to 1.1 is more than 1.1 as a double, thus there is no slap
	EXPECT_FALSE(creature_feedback::ClassifySlap(1.1f, 100.0f, 1.0f, false).has_value());
}

TEST(CreatureFeedback, StrokesAndSlapsAddUp)
{
	auto sum = 0.0f;
	for (int i = 0; i < 3; ++i)
	{
		sum = creature_feedback::AfterStroke(sum);
	}
	EXPECT_NEAR(sum, 0.3f, k_Tolerance);
	// Enjoying it, a slap takes twice as much off
	sum = creature_feedback::AfterSlap(sum, true);
	EXPECT_NEAR(sum, 0.1f, k_Tolerance);
	sum = creature_feedback::AfterSlap(sum, false);
	EXPECT_NEAR(sum, -0.1f, k_Tolerance);
	for (int i = 0; i < 20; ++i)
	{
		sum = creature_feedback::AfterSlap(sum, false);
	}
	EXPECT_FLOAT_EQ(sum, -1.0f);
	for (int i = 0; i < 40; ++i)
	{
		sum = creature_feedback::AfterStroke(sum);
	}
	EXPECT_FLOAT_EQ(sum, 1.0f);
	EXPECT_FLOAT_EQ(creature_feedback::Delivered(1.5f), 1.0f);
	EXPECT_NEAR(creature_feedback::AttitudeAfter(0.5f, 1.0f), 0.4f, k_Tolerance);
	EXPECT_NEAR(creature_feedback::AverageAfter(0.5f, -1.0f), -0.4f, k_Tolerance);
}

TEST(CreatureFeedback, TheHandTouchesTheBodyWhereTheLineOfSightMeetsIt)
{
	const std::array<creature_feedback::Capsule, 2> body {{
	    {.from = glm::vec3(0.0f, 0.0f, 0.0f), .to = glm::vec3(0.0f, 10.0f, 0.0f), .radius = 1.0f},
	    {.from = glm::vec3(5.0f, 0.0f, 0.0f), .to = glm::vec3(5.0f, 10.0f, 0.0f), .radius = 1.0f},
	}};
	const auto hit = creature_feedback::RayHit(glm::vec3(0.0f, 5.0f, 20.0f), glm::vec3(0.0f, 0.0f, -2.0f), body);
	ASSERT_TRUE(hit.has_value());
	// It enters the near side of the first capsule, 19 units along: 9.5 lengths of the direction
	EXPECT_NEAR(*hit, 9.5f, k_Tolerance);
	EXPECT_FALSE(creature_feedback::RayHit(glm::vec3(2.5f, 5.0f, 20.0f), glm::vec3(0.0f, 0.0f, -1.0f), body).has_value());
	EXPECT_FALSE(creature_feedback::RayHit(glm::vec3(0.0f, 5.0f, 20.0f), glm::vec3(0.0f, 0.0f, 1.0f), body).has_value());
}

TEST(CreatureFeedback, TheBodyIsACapsuleFromEachJointToItsParentsPlaced)
{
	// A root and two bones hanging off it, the last off the first, its own parent out of range
	const std::array<uint32_t, 3> parents {0xFFFFFFFF, 0, 1};
	const std::array<glm::mat4, 3> bones {
	    glm::translate(glm::vec3(0.0f, 1.0f, 0.0f)),
	    glm::translate(glm::vec3(0.0f, 3.0f, 0.0f)) * glm::eulerAngleY(0.5f),
	    glm::translate(glm::vec3(2.0f, 3.0f, 0.0f)),
	};
	const auto placement = glm::translate(glm::vec3(10.0f, 0.0f, -4.0f)) * glm::scale(glm::vec3(2.0f));
	const auto capsules = creature_feedback::BodyCapsules(parents, bones, placement, 0.5f);
	ASSERT_EQ(capsules.size(), 3u);
	// The root's capsule is only the point where it is
	EXPECT_EQ(capsules[0].from, glm::vec3(10.0f, 2.0f, -4.0f));
	EXPECT_EQ(capsules[0].to, glm::vec3(10.0f, 2.0f, -4.0f));
	EXPECT_EQ(capsules[1].from, glm::vec3(10.0f, 2.0f, -4.0f));
	EXPECT_EQ(capsules[1].to, glm::vec3(10.0f, 6.0f, -4.0f));
	EXPECT_EQ(capsules[2].from, glm::vec3(10.0f, 6.0f, -4.0f));
	EXPECT_EQ(capsules[2].to, glm::vec3(14.0f, 6.0f, -4.0f));
	for (const auto& capsule : capsules)
	{
		EXPECT_FLOAT_EQ(capsule.radius, 0.5f);
	}
	// Each joint is where its whole posed matrix puts the bone's origin
	EXPECT_EQ(capsules[1].to, glm::vec3((placement * bones[1])[3]));
}

TEST(CreatureObjectActions, TheHandsThatEachActionNeeds)
{
	using creature_object_actions::Kind;
	EXPECT_EQ(creature_object_actions::HandsFor(Kind::PickUp), creature_object_actions::Hands::Empty);
	EXPECT_EQ(creature_object_actions::HandsFor(Kind::Throw), creature_object_actions::Hands::Holding);
}

// A thing that a throw kept in the hand is not carried. A throw and an eat of it fail. A keep of it and a let-go of it by
// the rules of the hands work on the hand.
TEST(CreatureObjectActions, TheActionsThatNeedAThingThatTheCreatureCarries)
{
	using creature_object_actions::Kind;
	using creature_object_actions::NeedsCarried;
	EXPECT_TRUE(NeedsCarried(Kind::Throw));
	EXPECT_TRUE(NeedsCarried(Kind::Eat));
	EXPECT_FALSE(NeedsCarried(Kind::Keep));
	EXPECT_FALSE(NeedsCarried(Kind::Discard));
	EXPECT_FALSE(NeedsCarried(Kind::PutDown));
}

TEST(CreatureDesires, FeedbackPushesEverySourceOfAType)
{
	creature_desires::Desires desires;
	desires[creature_desires::Desire::Play].sources = {{.type = 12, .value = 0.2f, .threshold = 0.5f, .multiplier = 1.0f}};
	desires[creature_desires::Desire::Anger].sources = {{.type = 9, .value = 0.9f, .threshold = 0.5f, .multiplier = 1.0f}};
	creature_desires::ChangeSource(desires, 12, 0.5f);
	creature_desires::ChangeSource(desires, 9, 0.5f);
	EXPECT_NEAR(desires[creature_desires::Desire::Play].sources.front().value, 0.7f, k_Tolerance);
	EXPECT_FLOAT_EQ(desires[creature_desires::Desire::Anger].sources.front().value, 1.0f);
}

TEST(CreatureIdleMind, EatingIsPickingUpExaminingAndEating)
{
	const auto agenda = creature_mind::Eat(3u, false);
	ASSERT_EQ(agenda.size(), 3u);
	EXPECT_EQ(agenda[0].order.kind, creature_mind::ObjectOrder::Kind::PickUp);
	EXPECT_EQ(agenda[1].order.animation, creature_object_actions::k_ExamineObject);
	EXPECT_EQ(agenda[2].order.kind, creature_mind::ObjectOrder::Kind::Eat);
	EXPECT_EQ(agenda[2].effect, creature_mind::Effect::Eat);
}

TEST(CreatureIdleMind, ACreatureEatsWhatItHoldsWithNoPickUp)
{
	const auto examined = creature_mind::Eat(3u, true);
	ASSERT_EQ(examined.size(), 2u);
	EXPECT_EQ(examined[0].order.animation, creature_object_actions::k_ExamineObject);
	EXPECT_EQ(examined[1].order.kind, creature_mind::ObjectOrder::Kind::Eat);

	const auto held = creature_mind::EatAlive(3u, true, First);
	ASSERT_EQ(held.size(), 1u);
	EXPECT_EQ(held[0].order.kind, creature_mind::ObjectOrder::Kind::Eat);
	EXPECT_EQ(held[0].effect, creature_mind::Effect::Eat);
}

TEST(CreatureIdleMind, TheEatStepNamesTheFoodOfThePlan)
{
	// The eat step names the food of the plan. A creature that holds a different thing swallows the named food.
	EXPECT_EQ(creature_mind::Eat(3u, false).back().order.object, std::optional<uint32_t>(3u));
	EXPECT_EQ(creature_mind::Eat(3u, true).back().order.object, std::optional<uint32_t>(3u));
	EXPECT_EQ(creature_mind::EatAlive(3u, false, First).back().order.object, std::optional<uint32_t>(3u));
	EXPECT_EQ(creature_mind::EatAlive(3u, true, First).back().order.object, std::optional<uint32_t>(3u));
	EXPECT_EQ(creature_mind::StompAndEat(3u, true).back().order.object, std::optional<uint32_t>(3u));
	EXPECT_TRUE(creature_mind::EatAlive(3u, true, First).back().order.swallows);
}

TEST(CreatureIdleMind, EatingAliveShowsHungerThenPicksUpAndEats)
{
	const auto hungry = creature_mind::EatAlive(3u, false, First);
	ASSERT_EQ(hungry.size(), 3u);
	EXPECT_EQ(hungry[0].animation, creature_layers::animations::k_Hungry);
	EXPECT_EQ(hungry[1].order.kind, creature_mind::ObjectOrder::Kind::PickUp);
	EXPECT_EQ(hungry[2].order.kind, creature_mind::ObjectOrder::Kind::Eat);

	const auto quiet = creature_mind::EatAlive(3u, false, [](uint32_t /*range*/) { return 1u; });
	ASSERT_EQ(quiet.size(), 2u);
	EXPECT_EQ(quiet[0].order.kind, creature_mind::ObjectOrder::Kind::PickUp);
}

TEST(CreatureObjectActions, ACreatureEatsWhatItCanPickUpButNotAToy)
{
	using creature_object_actions::EatFacts;
	using creature_object_actions::KindFacts;
	using creature_object_actions::MayEat;
	using creature_object_actions::Thing;
	const KindFacts pig {.thing = Thing::Animal};
	EXPECT_TRUE(MayEat(pig, EatFacts {.mayPickUp = true}));
	EXPECT_FALSE(MayEat(pig, EatFacts {.mayPickUp = false}));
	// A sort of thing that it brought up once
	EXPECT_FALSE(MayEat(pig, EatFacts {.mayPickUp = true, .refusedSort = true}));
	// A computer player's creature leaves its own villagers
	EXPECT_FALSE(MayEat(KindFacts {.thing = Thing::Villager}, EatFacts {.mayPickUp = true, .computersOwnVillager = true}));
	// The toys: the football and the static toys
	EXPECT_FALSE(MayEat(KindFacts {.thing = Thing::Ball}, EatFacts {.mayPickUp = true}));
	EXPECT_FALSE(MayEat(KindFacts {.thing = Thing::Static, .toy = true}, EatFacts {.mayPickUp = true}));
	EXPECT_TRUE(MayEat(KindFacts {.thing = Thing::Rock}, EatFacts {.mayPickUp = true}));
}

TEST(CreatureObjectActions, AStaticInTheHandIsFoodUnlessItIsAToy)
{
	using creature_object_actions::KindFacts;
	using creature_object_actions::MayEatHeld;
	using creature_object_actions::Thing;
	EXPECT_TRUE(MayEatHeld(KindFacts {.thing = Thing::Rock}, false));
	EXPECT_FALSE(MayEatHeld(KindFacts {.thing = Thing::Static, .toy = true}, true));
	EXPECT_TRUE(MayEatHeld(KindFacts {.thing = Thing::Pot}, true));
	EXPECT_FALSE(MayEatHeld(KindFacts {.thing = Thing::Pot}, false));
}

TEST(CreatureObjectActions, AMealWithTooLittleFoodComesBackUp)
{
	using creature_object_actions::BringsMealBackUp;
	EXPECT_FALSE(BringsMealBackUp(5.0f, false, false, false));
	EXPECT_TRUE(BringsMealBackUp(4.9f, false, false, false));
	EXPECT_TRUE(BringsMealBackUp(400.0f, false, false, true));
	// A magic mushroom and a pile of food stay down
	EXPECT_FALSE(BringsMealBackUp(0.0f, true, false, false));
	EXPECT_FALSE(BringsMealBackUp(0.0f, false, true, true));
	// A toadstool is a mushroom and poisoned food (150 food): it stays down
	EXPECT_FALSE(BringsMealBackUp(150.0f, true, false, true));
	// Poisoned food does not stop the creature from eating that sort of thing
	EXPECT_TRUE(creature_object_actions::RefusesSortAfter(false));
	EXPECT_FALSE(creature_object_actions::RefusesSortAfter(true));
}

TEST(CreatureIdleMind, AnObjectStepWaitsForTheHandsAndGivesUpWhenTheyFail)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Examine, creature_mind::ExamineByPickingUp(4u, false, First));
	creature_mind::Senses senses {.seconds = 0.1f};
	auto commands = creature_mind::Think(mind, senses, First);
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, creature_mind::ObjectOrder::Kind::PickUp);
	senses.hands = creature_mind::HandsState::Busy;
	commands = creature_mind::Think(mind, senses, First);
	EXPECT_EQ(mind.step, 0u);
	senses.hands = creature_mind::HandsState::Done;
	senses.held = 4u;
	commands = creature_mind::Think(mind, senses, First);
	EXPECT_EQ(mind.step, 1u);
	// The next step starts, then the hands fail: the rest is given up
	commands = creature_mind::Think(mind, senses, First);
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, creature_mind::ObjectOrder::Kind::Keep);
	senses.hands = creature_mind::HandsState::Failed;
	commands = creature_mind::Think(mind, senses, First);
	EXPECT_GE(mind.step, mind.agenda.size());
}

TEST(CreatureIdleMind, ThrowingAboutAimsFromWhereItStands)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::PlayWithObject, creature_mind::ThrowAbout(4u, First));
	mind.step = 1;
	creature_mind::Senses senses {.seconds = 0.1f, .position = glm::vec2(100.0f, 200.0f)};
	senses.held = 4u;
	const auto commands = creature_mind::Think(mind, senses, First);
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, creature_mind::ObjectOrder::Kind::Throw);
	// 30 units away at an angle of 0
	EXPECT_NEAR(commands.object->point.x, 130.0f, k_Tolerance);
	EXPECT_NEAR(commands.object->point.y, 200.0f, k_Tolerance);
}

TEST(SkeletalMirror, AMirroredPoseIsTheExactReflection)
{
	// A middle bone and a pair of arms whose rest frames are not mirror images of each other
	const std::array<glm::mat4, 3> rest {
	    glm::mat4(1.0f),
	    glm::translate(glm::vec3(2.0f, 1.0f, 0.0f)) * glm::eulerAngleZ(0.4f),
	    glm::translate(glm::vec3(-2.0f, 1.0f, 0.0f)) * glm::eulerAngleX(1.1f),
	};
	const std::array<uint32_t, 3> parents {skeletal_animation::k_NoParent, 0, 0};
	const auto skeleton = skeletal_animation::Skeleton::FromRestMatrices(parents, rest);
	const std::vector<uint32_t> mirror {0, 2, 1};
	std::vector<skeletal_animation::Pose> poses {
	    {.rotation = skeletal_animation::RotationYXZ({0.1f, 0.3f, -0.2f}), .translation = glm::vec3(0.5f, 3.0f, 1.0f)},
	    {.rotation = skeletal_animation::RotationYXZ({0.7f, -0.4f, 0.9f}), .translation = glm::vec3(2.0f, 1.0f, 0.0f)},
	    {.rotation = skeletal_animation::RotationYXZ({-0.2f, 0.5f, 0.1f}), .translation = glm::vec3(-2.0f, 1.0f, 0.0f)},
	};
	const auto plain = skeletal_animation::ComposeBoneMatrices(poses, parents);
	const auto mirrored =
	    skeletal_animation::ComposeBoneMatrices(skeletal_animation::MirrorPoses(poses, skeleton, mirror), parents);
	const glm::mat4 reflect = glm::scale(glm::vec3(-1.0f, 1.0f, 1.0f));
	for (size_t bone = 0; bone < 3; ++bone)
	{
		// Each bone stands where its mirror bone stood, reflected, and bends away from its rest pose the same way
		const auto& other = plain[mirror[bone]];
		const auto place = glm::vec3(mirrored[bone][3]);
		EXPECT_NEAR(place.x, -other[3].x, k_Tolerance);
		EXPECT_NEAR(place.y, other[3].y, k_Tolerance);
		EXPECT_NEAR(place.z, other[3].z, k_Tolerance);
		const auto bend = glm::mat3(mirrored[bone]) * glm::inverse(glm::mat3(rest[bone]));
		const auto expected =
		    glm::mat3(reflect) * glm::mat3(other) * glm::inverse(glm::mat3(rest[mirror[bone]])) * glm::mat3(reflect);
		for (glm::length_t c = 0; c < 3; ++c)
		{
			for (glm::length_t r = 0; r < 3; ++r)
			{
				EXPECT_NEAR(bend[c][r], expected[c][r], 1e-3f) << bone;
			}
		}
	}
}
