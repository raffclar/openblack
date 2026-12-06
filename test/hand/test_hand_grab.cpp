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

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <limits>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Common/X87Angle.h"
#include "Hand/HandGrabRules.h"
#include "Magic/HandHoldPose.h"

using namespace openblack;
using namespace openblack::hand_grab;

TEST(HandGrab, VillagersAtHomeHeldOrHidingCantBePickedUp)
{
	Holdable villager {.kind = GrabKind::Villager};
	EXPECT_TRUE(ValidForPlaceInHand(villager));
	villager.atHome = true;
	EXPECT_FALSE(ValidForPlaceInHand(villager));
	villager.atHome = false;
	villager.inHand = true;
	EXPECT_FALSE(ValidForPlaceInHand(villager));
	villager.inHand = false;
	villager.hiding = true;
	EXPECT_FALSE(ValidForPlaceInHand(villager));
	villager.hiding = false;
	villager.available = false;
	EXPECT_FALSE(ValidForPlaceInHand(villager));
}

TEST(HandGrab, AnimalsOnlyWhenTheirKindAllows)
{
	Holdable animal {.kind = GrabKind::Animal};
	EXPECT_FALSE(ValidForPlaceInHand(animal));
	animal.speciesAllows = true;
	EXPECT_TRUE(ValidForPlaceInHand(animal));
}

TEST(HandGrab, RocksWiderThanTheHandCanLiftStay)
{
	Holdable rock {.kind = GrabKind::Rock, .radius = 3.6f, .isRock = true};
	EXPECT_TRUE(ValidForPlaceInHand(rock));
	rock.radius = 3.61f;
	EXPECT_FALSE(ValidForPlaceInHand(rock));
	// A dead tree of any size can be lifted
	EXPECT_TRUE(ValidForPlaceInHand({.kind = GrabKind::DeadTree, .radius = 10.0f}));
	EXPECT_TRUE(ValidForPlaceInHand({.kind = GrabKind::Tree}));
	EXPECT_TRUE(ValidForPlaceInHand({.kind = GrabKind::MobileStatic, .radius = 10.0f}));
	EXPECT_FALSE(ValidForPlaceInHand({.kind = GrabKind::None}));
}

TEST(HandGrab, AnyFailedCheckMakesThePressATap)
{
	const Gate pass {.valid = true};
	EXPECT_TRUE(PassesGate(pass));
	EXPECT_FALSE(PassesGate({.spaceInHand = false, .valid = true}));
	EXPECT_FALSE(PassesGate({.alreadyInHand = true, .valid = true}));
	EXPECT_FALSE(PassesGate({.valid = false}));
	EXPECT_FALSE(PassesGate({.valid = true, .cannotBePickedUp = true}));
	EXPECT_FALSE(PassesGate({.valid = true, .carried = true}));
	EXPECT_FALSE(PassesGate({.valid = true, .inInfluence = false}));
}

// Each failed check says why the press doesn't take the thing, the influence first
TEST(HandGrab, AFailedCheckSaysWhy)
{
	EXPECT_TRUE(GateRefusal({.valid = true}).empty());
	EXPECT_NE(GateRefusal({.valid = true, .inInfluence = false}).find("influence"), std::string_view::npos);
	EXPECT_NE(GateRefusal({.valid = false, .inInfluence = false}).find("influence"), std::string_view::npos);
	EXPECT_NE(GateRefusal({.spaceInHand = false, .valid = true}).find("holds"), std::string_view::npos);
	EXPECT_NE(GateRefusal({.alreadyInHand = true, .valid = true}).find("in a hand"), std::string_view::npos);
	EXPECT_NE(GateRefusal({.valid = true, .cannotBePickedUp = true}).find("script"), std::string_view::npos);
	EXPECT_NE(GateRefusal({.valid = true, .carried = true}).find("carries"), std::string_view::npos);
	EXPECT_NE(GateRefusal({.valid = false}).find("can't hold"), std::string_view::npos);
	// It says why exactly when the gate is shut
	for (const Gate gate : {Gate {.valid = true}, Gate {.valid = false}, Gate {.valid = true, .carried = true}})
	{
		EXPECT_EQ(GateRefusal(gate).empty(), PassesGate(gate));
	}
}

TEST(HandGrab, APressIsTimedByTheClockButNoLongerThanTheTurnsAllow)
{
	// By the clock 500 ms, but the game has only moved on from turn 10 to turn 11
	EXPECT_EQ(ElapsedMs(1500, 1000, 11, 10), 200u);
	EXPECT_EQ(ElapsedMs(1100, 1000, 20, 10), 100u);
}

TEST(HandGrab, AOneShotGlobeHangsItsBaseBelowTheHandAndOpensItByItsRadius)
{
	// The model of the globe at a scale of 1 is 4.457 units tall. Its radius is 2.3 units.
	constexpr float k_Height = 4.457f;
	constexpr float k_Radius = 2.3f;
	const auto globe = HoldOf(GrabKind::MobileObject, MobileStaticInfo::None, MeshId::Dummy, k_Height, k_Radius);
	EXPECT_EQ(globe.type, HoldType::Side);
	// The base of the globe hangs 0.7 of its height below the point of the hand. Thus the point of the hand is in the
	// globe, 0.2 of its height above the middle.
	const float hang = magic::hand_hold::SeedHang(globe.type, globe.loweringMultiplier, k_Height);
	EXPECT_FLOAT_EQ(hang, 0.7f * k_Height);
	EXPECT_NEAR(k_Height * 0.5f - hang, -0.2f * k_Height, 1e-5f);
	// The hand rises by the hang, because the hang is more than the minimum rise
	EXPECT_FLOAT_EQ(magic::hand_hold::HoldLift(globe.type, hang, 1.0f), hang);
	// The radius of the globe opens the hand. At the standard size, the hand opens by 2.3 of its height of 3.2.
	EXPECT_FLOAT_EQ(globe.holdRadius, k_Radius);
	EXPECT_EQ(magic::hand_hold::HoldTimeMs(globe.type, 533, globe.holdRadius, 1.0f),
	          static_cast<uint32_t>(266.0f * (k_Radius / 3.2f)));
}

TEST(HandGrab, EachKindHangsItsOwnWay)
{
	const auto villager = HoldOf(GrabKind::Villager, MobileStaticInfo::None, MeshId::Dummy, 2.0f, 0.5f);
	EXPECT_EQ(villager.type, HoldType::Villager);
	EXPECT_FLOAT_EQ(villager.loweringMultiplier, 0.65f);
	EXPECT_FLOAT_EQ(villager.holdRadius, 0.5f);

	const auto tree = HoldOf(GrabKind::Tree, MobileStaticInfo::None, MeshId::Dummy, 8.0f, 3.0f);
	EXPECT_EQ(tree.type, HoldType::Tree);
	EXPECT_FLOAT_EQ(tree.loweringMultiplier, 0.1f);
	EXPECT_FLOAT_EQ(tree.holdRadius, 0.6f);

	const auto pot = HoldOf(GrabKind::MobileObject, MobileStaticInfo::None, MeshId::Dummy, 1.0f, 0.4f);
	EXPECT_EQ(pot.type, HoldType::Side);
	EXPECT_FLOAT_EQ(pot.loweringMultiplier, 0.7f);

	const auto poo = HoldOf(GrabKind::Poo, MobileStaticInfo::None, MeshId::Dummy, 1.0f, 0.4f);
	EXPECT_EQ(poo.type, HoldType::Above);
	EXPECT_FLOAT_EQ(poo.loweringMultiplier, -0.3f);
	EXPECT_FLOAT_EQ(poo.holdRadius, 0.75f);

	const auto rock = HoldOf(GrabKind::Rock, MobileStaticInfo::RockChalk, MeshId::Dummy, 2.0f, 1.0f);
	EXPECT_EQ(rock.type, HoldType::Above);
	EXPECT_FLOAT_EQ(rock.loweringMultiplier, 0.0f);
	EXPECT_FLOAT_EQ(rock.holdRadius, 1.5f);

	const auto totem = HoldOf(GrabKind::MobileStatic, MobileStaticInfo::GateTotemApe, MeshId::Dummy, 4.0f, 1.0f);
	EXPECT_EQ(totem.type, HoldType::Side);
	EXPECT_FLOAT_EQ(totem.loweringMultiplier, 0.7f);
	const auto singing = HoldOf(GrabKind::MobileStatic, MobileStaticInfo::SingingStone_1, MeshId::Dummy, 4.0f, 1.0f);
	EXPECT_FLOAT_EQ(singing.loweringMultiplier, 0.4f);
	const auto cuddly = HoldOf(GrabKind::MobileStatic, MobileStaticInfo::ToyCuddly, MeshId::ObjectToyCuddly, 1.0f, 1.0f);
	EXPECT_EQ(cuddly.type, HoldType::Side);
	EXPECT_FLOAT_EQ(cuddly.loweringMultiplier, 0.0f);
}

TEST(HandGrab, TheHandHoldsOnlyTheCuddlyToyAndTheSkittleFromTheSide)
{
	const auto holdOf = [](MobileStaticInfo type, MeshId mesh) {
		return HoldOf(GrabKind::MobileStatic, type, mesh, 1.0f, 1.0f).type;
	};
	EXPECT_EQ(holdOf(MobileStaticInfo::ToyCuddly, MeshId::ObjectToyCuddly), HoldType::Side);
	EXPECT_EQ(holdOf(MobileStaticInfo::ToySkittle, MeshId::ObjectToySkittle), HoldType::Side);
	EXPECT_EQ(holdOf(MobileStaticInfo::ToyBall, MeshId::ObjectToyBall), HoldType::Above);
	EXPECT_EQ(holdOf(MobileStaticInfo::ToyBowlingBall, MeshId::ObjectToyBowlingBall), HoldType::Above);
	EXPECT_EQ(holdOf(MobileStaticInfo::ToyDie, MeshId::ObjectToyDice), HoldType::Above);
}

TEST(HandGrab, TheHandRisesForWhatItHolds)
{
	// Taken to be pulled free, a thing is gripped no closer than a share of the hand's height
	EXPECT_FLOAT_EQ(HoldDistance(0.65f, 2.0f, 1.0f), 1.3f);
	EXPECT_FLOAT_EQ(HoldDistance(0.0f, 2.0f, 1.0f), 0.3f * 3.2f);
	// On the palm a little; any other way its hang, but at least 1.9, whatever the hand's size; a standing tree a tenth
	// of its height more
	EXPECT_FLOAT_EQ(HandRise(HoldType::Above, 5.0f, 1.0f, std::nullopt), 0.2f);
	EXPECT_FLOAT_EQ(HandRise(HoldType::Villager, 1.3f, 1.0f, std::nullopt), 1.9f);
	EXPECT_FLOAT_EQ(HandRise(HoldType::Villager, 1.3f, 2.0f, std::nullopt), 1.9f);
	EXPECT_FLOAT_EQ(HandRise(HoldType::Side, 2.5f, 1.0f, std::nullopt), 2.5f);
	EXPECT_FLOAT_EQ(HandRise(HoldType::Tree, 2.0f, 1.0f, 10.0f), 3.0f);
	EXPECT_FLOAT_EQ(CursorRaise(3.0f), 1.8f);
}

// The steps of the input of one frame at the 60 Hz screen refresh the game drew at
constexpr auto k_Refresh = input_steps::Steps::One();
constexpr input_steps::Steps k_NoRefresh {};

// A frame of the spring at a target that stands still
void SpringFrame(HandSpring& spring, uint32_t gameMs, const input_steps::Steps& refreshes, glm::vec3 target)
{
	spring.Count(gameMs);
	spring.Step(target, target, refreshes);
}

TEST(HandGrab, TheSpringStepsAtLeastOnceARefresh)
{
	HandSpring spring;
	spring.Start({0.0f, 0.0f, 0.0f});
	SpringFrame(spring, 0, k_Refresh, {1.0f, 0.0f, 0.0f});
	// One step of 10 ms: v = 260 * 1 * 0.01, then x = v * 0.01
	EXPECT_EQ(spring.StepsTaken(), 1u);
	EXPECT_FLOAT_EQ(spring.Velocity().x, 2.6f);
	EXPECT_FLOAT_EQ(spring.Position().x, 0.026f);
}

TEST(HandGrab, TheSpringTakesAsManyStepsAsTheGameTimeAllows)
{
	const auto frame = [](HandSpring& spring, uint32_t ms) { SpringFrame(spring, ms, k_Refresh, {1.0f, 0.0f, 0.0f}); };
	HandSpring once;
	once.Start({0.0f, 0.0f, 0.0f});
	frame(once, 30);
	HandSpring stepped;
	stepped.Start({0.0f, 0.0f, 0.0f});
	frame(stepped, 0);
	frame(stepped, 0);
	frame(stepped, 0);
	EXPECT_FLOAT_EQ(once.Position().x, stepped.Position().x);
	// A frame of 15 ms after one of 0 ms takes one more step, not two
	HandSpring uneven;
	uneven.Start({0.0f, 0.0f, 0.0f});
	frame(uneven, 0);
	frame(uneven, 15);
	HandSpring two;
	two.Start({0.0f, 0.0f, 0.0f});
	frame(two, 20);
	EXPECT_FLOAT_EQ(uneven.Position().x, two.Position().x);
}

TEST(HandGrab, TheSpringCatchesUpWithTheTimeHeldBeforeItTookHold)
{
	// Half a second holding with the spring off, then the first frame with it on takes all of that time's steps
	HandSpring spring;
	for (int i = 0; i < 50; ++i)
	{
		spring.Count(10);
	}
	spring.Start({0.0f, 0.0f, 0.0f});
	SpringFrame(spring, 10, k_NoRefresh, {1.0f, 0.0f, 0.0f});
	EXPECT_EQ(spring.StepsTaken(), 51u);
	// Taking hold again keeps the time counted
	spring.Start({0.0f, 0.0f, 0.0f});
	SpringFrame(spring, 10, k_NoRefresh, {1.0f, 0.0f, 0.0f});
	EXPECT_EQ(spring.StepsTaken(), 1u);
}

TEST(HandGrab, ShortFramesTakeNoStepsBeyondTheGameTime)
{
	// Frames of 2 ms take a step only every fifth frame, as the game time owes one
	HandSpring spring;
	spring.Start({0.0f, 0.0f, 0.0f});
	input_steps::Clock clock;
	uint32_t steps = 0;
	for (int i = 0; i < 100; ++i)
	{
		SpringFrame(spring, 2, clock.Advance(std::chrono::milliseconds(2)), {1.0f, 0.0f, 0.0f});
		steps += spring.StepsTaken();
	}
	EXPECT_EQ(steps, 20u);
	EXPECT_EQ(spring.SteppedMs(), spring.CountedMs());
}

TEST(HandGrab, AStoppedGameStillStepsTheSpringOnceARefresh)
{
	// No game time at all: one step for every sixtieth of a second of real time, at any frame rate
	for (const int frameUs : {4'000, 16'667, 33'333, 50'000})
	{
		HandSpring spring;
		spring.Start({0.0f, 0.0f, 0.0f});
		input_steps::Clock clock;
		uint32_t steps = 0;
		for (int frame = 0; frame < (1'000'000 + frameUs / 2) / frameUs; ++frame)
		{
			SpringFrame(spring, 0, clock.Advance(std::chrono::microseconds(frameUs)), {1.0f, 0.0f, 0.0f});
			steps += spring.StepsTaken();
		}
		EXPECT_NEAR(steps, 60u, 1u) << frameUs << " us frames, " << steps << " steps";
	}
}

namespace
{
// The hand's target sweeps across at 20 units a second for 0.4 s, in frames of some microseconds with the game time in
// whole milliseconds. The spring's speed then is the throw's.
float ThrowSpeed(int frameUs)
{
	HandSpring spring;
	spring.Start({0.0f, 0.0f, 0.0f});
	input_steps::Clock clock;
	int lastMs = 0;
	// The last frame ends at 0.4 s at every frame rate
	for (int us = frameUs; lastMs < 400; us += frameUs)
	{
		const int ms = std::min(us / 1000, 400);
		const auto targetAt = [](int atMs) { return glm::vec3(0.02f * static_cast<float>(atMs), 0.0f, 0.0f); };
		spring.Count(static_cast<uint32_t>(ms - lastMs));
		const auto refreshes = clock.Advance(std::chrono::milliseconds(ms - lastMs));
		spring.Step(targetAt(lastMs), targetAt(ms), refreshes);
		lastMs = ms;
	}
	return spring.Velocity().x;
}
} // namespace

TEST(HandGrab, AThrowLeavesTheHandAtTheSameSpeedAtAnyFrameRate)
{
	// Frames at 60 a second, and at 30, 144 and 300 a second
	const float atRefresh = ThrowSpeed(16'667);
	EXPECT_GT(atRefresh, 18.0f);
	for (const int frameUs : {33'333, 6'944, 3'333, 1'000, 4'000})
	{
		EXPECT_NEAR(ThrowSpeed(frameUs), atRefresh, 1e-3f) << frameUs << " us frames";
	}
}

TEST(HandGrab, TheSpringSettlesOnItsTargetAndIsCapped)
{
	HandSpring spring;
	spring.Start({0.0f, 0.0f, 0.0f});
	for (int i = 0; i < 200; ++i)
	{
		SpringFrame(spring, 10, k_NoRefresh, {3.0f, 1.0f, -2.0f});
	}
	EXPECT_NEAR(spring.Position().x, 3.0f, 1e-3f);
	EXPECT_NEAR(spring.Position().z, -2.0f, 1e-3f);
	HandSpring far;
	far.Start({0.0f, 0.0f, 0.0f});
	SpringFrame(far, 10, k_NoRefresh, {10000.0f, 0.0f, 0.0f});
	EXPECT_FLOAT_EQ(glm::length(far.Velocity()), k_MaxThrowSpeed);
}

TEST(HandGrab, TheTwistIsCancelledWhenItsCountdownEndsOnNothing)
{
	int32_t ms = 180;
	EXPECT_EQ(CountDown(ms, 100), Countdown::Running);
	EXPECT_EQ(CountDown(ms, 100), Countdown::RunOut);
	// A countdown that lands on exactly nothing gives no twist
	ms = 180;
	EXPECT_EQ(CountDown(ms, 90), Countdown::Running);
	EXPECT_EQ(CountDown(ms, 90), Countdown::Cancelled);
	ms = 0;
	EXPECT_EQ(CountDown(ms, 10), Countdown::Cancelled);
}

TEST(HandGrab, OnlyATreeTheHandCanLiftIsPulledFree)
{
	Tug tug {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	TugFrame frame {
	    .hand = {0.0f, 2.0f, 0.0f}, .holdDistance = 1.0f, .weight = 50.0f, .height = 10.0f, .tree = true, .seconds = 0.01f};
	// A pull of 1000 a unit of stretch, about one unit away: more than the tree weighs. The 3D engine's inverse square
	// root of 1 is a little less than 1, thus the grip is a little below 1 and the pull a little more than 1000.
	auto result = PullAt(tug, frame);
	EXPECT_NEAR(result.force.y, 1000.0f, 0.01f);
	EXPECT_TRUE(result.comesFree);
	// Pulled no harder than it weighs, it stays
	tug = {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	frame.weight = 2000.0f;
	EXPECT_FALSE(PullAt(tug, frame).comesFree);
	// Too heavy for the hand's greatest pull it never comes free, however far the hand pulls
	tug = {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	frame.weight = MaxForce(0.0f) / 9.81f + 1.0f;
	frame.hand = {0.0f, 100000.0f, 0.0f};
	result = PullAt(tug, frame);
	EXPECT_FLOAT_EQ(glm::length(result.force), MaxForce(0.0f));
	EXPECT_FALSE(result.comesFree);
	// Anything but a tree comes free at once
	tug = {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	frame.tree = false;
	EXPECT_TRUE(PullAt(tug, frame).comesFree);
}

// The game adds the squares of the pull's x and z first, then the square of y. With this pull that sum is one bit
// more than the sum from x to z, so a tree whose weight is the smaller length comes free.
TEST(HandGrab, ThePullBeatsTheWeightWithTheSquaresInTheOrderOfTheGame)
{
	Tug tug {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	// With no grip height the hand grips the tree at its base, thus the stretch is the hand point exactly
	const TugFrame frame {.hand = {2.751f, 3.184f, 0.263f},
	                      .holdDistance = 0.0f,
	                      .weight = std::bit_cast<float>(0x4583C059u),
	                      .height = 10.0f,
	                      .tree = true,
	                      .seconds = 0.01f};
	const auto result = PullAt(tug, frame);
	ASSERT_EQ(result.force, glm::vec3(2751.0f, 3184.0f, 263.0f));
	EXPECT_EQ(std::bit_cast<uint32_t>(glm::length(result.force)), 0x4583C059u);
	EXPECT_TRUE(result.comesFree);
}

TEST(HandGrab, APulledTreeLeansAndStretchesTowardsTheHand)
{
	Tug tug {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	const TugFrame frame {
	    .hand = {1.0f, 1.0f, 0.0f}, .holdDistance = 1.0f, .weight = 1.0e6f, .height = 10.0f, .tree = true, .seconds = 0.01f};
	TugResult result;
	for (int i = 0; i < 20; ++i)
	{
		result = PullAt(tug, frame);
	}
	// Its top leans towards the hand, which is off to its side
	EXPECT_GT(tug.axes[1].x, 0.0f);
	EXPECT_GT(glm::length(tug.pullVelocity), 0.0f);
	// It stretches by how far the hand is from its grip, no more than 1.3 times
	EXPECT_GT(result.stretchTarget, 1.0f);
	EXPECT_LE(result.stretchTarget, 1.3f);
	// Rock-like things neither lean nor stretch
	Tug rock {.axes = glm::mat3(1.0f), .base = glm::vec3(0.0f)};
	auto still = frame;
	still.leans = false;
	static_cast<void>(PullAt(rock, still));
	EXPECT_FLOAT_EQ(rock.axes[1].x, 0.0f);
	EXPECT_EQ(rock.pullVelocity, glm::vec3(0.0f));
}

TEST(HandGrab, AThrowIsFastAcrossTheGround)
{
	EXPECT_FALSE(IsThrow({2.0f, 50.0f, 0.0f}, false));
	EXPECT_TRUE(IsThrow({2.0f, 0.0f, 0.1f}, false));
	EXPECT_FALSE(IsThrow({1.0f, 0.0f, 0.0f}, true));
	EXPECT_TRUE(IsThrow({1.0f, 0.0f, 0.1f}, true));
	EXPECT_FALSE(IsFastRelease({1.0f, 0.0f, 0.0f}));
	EXPECT_TRUE(IsFastRelease({1.0f, 0.1f, 0.0f}));
	EXPECT_TRUE(PotPours({2.0f, 1.0f, 0.0f}));
	EXPECT_FALSE(PotPours({2.0f, 1.0f, 0.1f}));
	// Added from x to z, the squares of this speed give 5. Added from z to x as the game does, they give more than 5.
	const glm::vec3 edge {std::bit_cast<float>(0x3FAAF1A1u), std::bit_cast<float>(0x3F9E3444u),
	                      std::bit_cast<float>(0x3FA6578Au)};
	EXPECT_FALSE(PotPours(edge));
}

// The pour adds the squares from z to x. Added from x to z, this speed squared is 5 and would pour.
TEST(HandGrab, APotPoursByTheSquaresAddedFromZToXAndPoursAtANaN)
{
	EXPECT_FALSE(PotPours({1.0f, std::bit_cast<float>(0x3A000001u), 2.0f}));
	EXPECT_TRUE(PotPours({2.0f, std::bit_cast<float>(0x3A000001u), 1.0f}));
	EXPECT_TRUE(PotPours({std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f}));
}

// A hand that holds a thing has no spin: each part of the spin is a positive zero, also where the inertia has a
// negative part. With a spin, each part adds the rows in the order first, third, second.
TEST(HandGrab, TheSpinOfALetGoIsTheInertiaTimesTheHandsSpin)
{
	const std::array<std::array<float, 3>, 3> inertia {{{2.0f, -1.0f, 0.5f}, {-1.0f, 3.0f, -0.25f}, {0.5f, -0.25f, 4.0f}}};
	const auto still = SpinMomentum(inertia, glm::vec3(0.0f));
	for (glm::length_t part = 0; part < 3; ++part)
	{
		EXPECT_EQ(std::bit_cast<uint32_t>(still[part]), 0U);
	}
	const auto turning = SpinMomentum(inertia, {1.0f, 2.0f, 3.0f});
	EXPECT_EQ(turning.x, (2.0f * 1.0f + 0.5f * 3.0f) + -1.0f * 2.0f);
	EXPECT_EQ(turning.y, (-1.0f * 1.0f + -0.25f * 3.0f) + 3.0f * 2.0f);
	EXPECT_EQ(turning.z, (0.5f * 1.0f + 4.0f * 3.0f) + -0.25f * 2.0f);
}

TEST(HandGrab, AThrowLeavesAtARecordedVelocityElseTheSpringsCappedAtTheMost)
{
	const glm::vec3 spring {3.0f, 0.0f, 4.0f};
	EXPECT_EQ(ThrowVelocity(std::nullopt, true, spring), spring);
	EXPECT_EQ(ThrowVelocity(std::nullopt, false, spring), glm::vec3(0.0f));
	const glm::vec3 recorded {73.9941f, 5.2013f, -52.1485f};
	EXPECT_EQ(ThrowVelocity(recorded, true, spring), recorded);
	EXPECT_EQ(ThrowVelocity(recorded, false, spring), recorded);
	// Nothing leaves faster than the most a throw can be
	const auto capped = ThrowVelocity(glm::vec3(300.0f, 0.0f, 400.0f), false, spring);
	EXPECT_FLOAT_EQ(glm::length(capped), k_MaxThrowSpeed);
	EXPECT_FLOAT_EQ(capped.x / capped.z, 0.75f);
}

TEST(HandGrab, ATwistTurnsAboutTheLevelAxisAcrossTheHandsMotion)
{
	const auto torque = ReleaseSpinTorque(2.0f, 10.0f, {1.0f, 5.0f, 0.0f});
	EXPECT_FLOAT_EQ(torque.x, 0.0f);
	EXPECT_FLOAT_EQ(torque.y, 0.0f);
	EXPECT_FLOAT_EQ(torque.z, -32.0f);
	const auto forward = ReleaseSpinTorque(1.0f, 1.0f, {0.0f, 0.0f, 2.0f});
	EXPECT_FLOAT_EQ(forward.x, 3.2f);
}

TEST(HandGrab, ATwistMakesItsProductsInTheGamesOrder)
{
	// The factor times the mass times the motion, then times the speed: another order gives other bits here
	const auto torque = ReleaseSpinTorque(31.473f, 2.059f, {-4.868f, 0.0f, 3.375f});
	EXPECT_EQ(std::bit_cast<uint32_t>(torque.x), 0x43AEF7C6u);
	EXPECT_EQ(torque.y, 0.0f);
	EXPECT_EQ(std::bit_cast<uint32_t>(torque.z), 0x43FC5E51u);
}

TEST(HandGrab, APutDownStandsOnlyOnLandWithoutBeingRaised)
{
	const Landing gentle {.dryLand = true};
	EXPECT_TRUE(LandsOnRelease(gentle));
	EXPECT_FALSE(LandsOnRelease({.thrown = true, .dryLand = true}));
	EXPECT_FALSE(LandsOnRelease({.raised = true, .dryLand = true}));
	EXPECT_TRUE(LandsOnRelease({.raised = true, .computerVillager = true, .dryLand = true}));
	// Over the shore, a cell higher than 1 is enough
	EXPECT_TRUE(LandsOnRelease({.nearestAltitude = 2}));
	EXPECT_FALSE(LandsOnRelease({.nearestAltitude = 1}));
	EXPECT_FALSE(LandsOnRelease({}));
	// People and fences need gentle ground
	EXPECT_FALSE(LandsOnRelease({.dryLand = true, .needsGentleSlope = true, .normalY = 0.69f}));
	EXPECT_TRUE(LandsOnRelease({.dryLand = true, .needsGentleSlope = true, .normalY = 0.7f}));
}

TEST(HandGrab, PeopleFencesAndUprightTreesLeaveThePhysicsOnLanding)
{
	EXPECT_EQ(OutcomeOfLanding({.living = true}), LandedOutcome::LeavesPhysics);
	EXPECT_EQ(OutcomeOfLanding({.fence = true}), LandedOutcome::LeavesPhysics);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true}), LandedOutcome::LeavesPhysics);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .tiltX = 0.21f}), LandedOutcome::Falls);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .dontReplant = true}), LandedOutcome::Falls);
	// A creature's put-down tree isn't asked its tilt
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .tiltZ = 1.0f, .byCreature = true}),
	          LandedOutcome::LeavesPhysics);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .burning = true, .onLand = true}), LandedOutcome::Settles);
	EXPECT_EQ(OutcomeOfLanding({.tree = true}), LandedOutcome::Settles);
	EXPECT_EQ(OutcomeOfLanding({}), LandedOutcome::Settles);
}

TEST(HandGrab, ThePutDownTiltComesFromTheScaledTurnAsTheGameTakesIt)
{
	constexpr glm::vec3 k_Scale(2.5f);
	// The angles come off the rows of the turn with the scale in them, with the game's own steps
	const auto turn = x87::GameTurnMatrix(0.19f, 1.0f, -0.05f);
	const auto tilt = HeldTilt(turn, k_Scale);
	const auto game = x87::GameAnglesYxz(turn[0] * k_Scale.x, turn[2] * k_Scale.z);
	EXPECT_EQ(std::bit_cast<uint32_t>(tilt.x), std::bit_cast<uint32_t>(game.x));
	EXPECT_EQ(std::bit_cast<uint32_t>(tilt.y), std::bit_cast<uint32_t>(game.z));
	EXPECT_NEAR(tilt.x, 0.19f, 1e-5f);
	EXPECT_NEAR(tilt.y, -0.05f, 1e-5f);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .tiltX = tilt.x, .tiltZ = tilt.y}), LandedOutcome::LeavesPhysics);
	// Past 0.2 about x or z, the tree falls
	const auto overX = HeldTilt(x87::GameTurnMatrix(0.21f, 1.0f, 0.0f), k_Scale);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .tiltX = overX.x, .tiltZ = overX.y}), LandedOutcome::Falls);
	const auto overZ = HeldTilt(x87::GameTurnMatrix(0.0f, -2.0f, -0.21f), k_Scale);
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .tiltX = overZ.x, .tiltZ = overZ.y}), LandedOutcome::Falls);
	// A tilt that is not a number counts as upright
	EXPECT_EQ(OutcomeOfLanding({.tree = true, .onLand = true, .tiltX = std::numeric_limits<float>::quiet_NaN()}),
	          LandedOutcome::LeavesPhysics);
}

TEST(HandGrab, AScoopRampsUpOverItsTimeAsASquare)
{
	const ScoopFacts facts {.initial = 25, .perTurn = 8, .perTurnEnd = 70, .maxPickedUp = 20000, .rampSeconds = 6.0f};
	EXPECT_EQ(ScoopAmount(0, facts), 8u);
	// Half way through its 60 turns, a quarter of the rise
	EXPECT_EQ(ScoopAmount(30, facts), 8u + 62u / 4u);
	EXPECT_EQ(ScoopAmount(60, facts), 70u);
	EXPECT_EQ(ScoopAmount(600, facts), 70u);
	EXPECT_FLOAT_EQ(ScoopRamp(30, facts), 0.25f);
	// No more than the source has, nor than the handful has room for
	EXPECT_EQ(ScoopTaken(70, 10, 0, facts), 10u);
	EXPECT_EQ(ScoopTaken(70, 1000, 19990, facts), 10u);
	EXPECT_EQ(ScoopTaken(70, 1000, 30000, facts), 0u);
}

TEST(HandGrab, TheScoopingSoundRisesInPitchWithTheRamp)
{
	// From 60% at the start to 240% once fully ramped, truncated
	EXPECT_EQ(ScoopSoundPitch(0.0f), 60u);
	EXPECT_EQ(ScoopSoundPitch(0.25f), 105u);
	EXPECT_EQ(ScoopSoundPitch(0.999f), 239u);
	EXPECT_EQ(ScoopSoundPitch(1.0f), 240u);
}

TEST(HandGrab, TheCinemaBarsSilenceAGripOfTheLandButNotOfTheSea)
{
	EXPECT_EQ(GripFeedbackOf({.onLand = true, .cinemaBars = false, .paused = false, .handHoldsThing = false}),
	          GripFeedback::Dust);
	EXPECT_EQ(GripFeedbackOf({.onLand = true, .cinemaBars = true, .paused = false, .handHoldsThing = false}),
	          GripFeedback::None);
	EXPECT_EQ(GripFeedbackOf({.onLand = false, .cinemaBars = false, .paused = false, .handHoldsThing = false}),
	          GripFeedback::Splash);
	EXPECT_EQ(GripFeedbackOf({.onLand = false, .cinemaBars = true, .paused = false, .handHoldsThing = false}),
	          GripFeedback::Splash);
}

TEST(HandGrab, WhileTheGameIsPausedAGripOfTheSeaIsSilentButAGripOfTheLandIsNot)
{
	EXPECT_EQ(GripFeedbackOf({.onLand = false, .cinemaBars = false, .paused = true, .handHoldsThing = false}),
	          GripFeedback::None);
	EXPECT_EQ(GripFeedbackOf({.onLand = false, .cinemaBars = true, .paused = true, .handHoldsThing = false}),
	          GripFeedback::None);
	EXPECT_EQ(GripFeedbackOf({.onLand = true, .cinemaBars = false, .paused = true, .handHoldsThing = false}),
	          GripFeedback::Dust);
	EXPECT_EQ(GripFeedbackOf({.onLand = true, .cinemaBars = true, .paused = true, .handHoldsThing = false}),
	          GripFeedback::None);
}

TEST(HandGrab, AGripOfTheSeaIsSilentWhileTheHandTakesOrHoldsAThing)
{
	// The sea makes no ring and no sound, also with the cinema bars in
	EXPECT_EQ(GripFeedbackOf({.onLand = false, .cinemaBars = false, .paused = false, .handHoldsThing = true}),
	          GripFeedback::None);
	EXPECT_EQ(GripFeedbackOf({.onLand = false, .cinemaBars = true, .paused = false, .handHoldsThing = true}),
	          GripFeedback::None);
	// The land still makes its dust and its sound
	EXPECT_EQ(GripFeedbackOf({.onLand = true, .cinemaBars = false, .paused = false, .handHoldsThing = true}),
	          GripFeedback::Dust);
	EXPECT_EQ(GripFeedbackOf({.onLand = true, .cinemaBars = true, .paused = false, .handHoldsThing = true}),
	          GripFeedback::None);
}

TEST(HandGrab, APressTapsThePlayersOwnFireBallAndWaitsOnAnothers)
{
	EXPECT_EQ(PressOnFireBall(true), FireBallPress::TapAtOnce);
	EXPECT_EQ(PressOnFireBall(false), FireBallPress::Wait);
}

TEST(HandGrab, AFireBallIsTakenAtTheEndOfATapAndTappedUntilThen)
{
	EXPECT_FALSE(TakesFireBallAtHold(k_GrabWaitMs - 1));
	EXPECT_TRUE(TakesFireBallAtHold(k_GrabWaitMs));
	EXPECT_TRUE(TapsFireBallAtRelease(0));
	EXPECT_TRUE(TapsFireBallAtRelease(k_GrabWaitMs));
	EXPECT_FALSE(TapsFireBallAtRelease(k_GrabWaitMs + 1));
}

TEST(HandGrab, TheHandIsReadyForAnObjectOnlyWhenItHoldsNothingAndNoCreature)
{
	EXPECT_TRUE(ReadyForObject(false, false));
	EXPECT_FALSE(ReadyForObject(true, false));
	EXPECT_FALSE(ReadyForObject(false, true));
}
