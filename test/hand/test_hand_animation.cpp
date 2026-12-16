/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// Poses the hand with the animations of a Black & White installation. The game's data is not distributed, so this
// only runs when OPENBLACK_GAME_PATH points at an installation.

#include <cmath>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <filesystem>
#include <limits>
#include <vector>

#include <L3DFile.h>
#include <MorphFile.h>
#include <PackFile.h>
#include <glm/gtc/matrix_access.hpp>
#include <gtest/gtest.h>

#include "3D/HandAnimation.h"
#include "Common/X87.h"
#include "FileSystem/FileSystemInterface.h"
#include "Hand/HandBlend.h"
#include "Magic/HandHoldPose.h"

using namespace openblack;

namespace
{
constexpr auto k_Frame = std::chrono::microseconds(16'667);
constexpr float k_FrameSeconds = 0.016667f;

class HandAnimationTest: public ::testing::Test
{
protected:
	void SetUp() override
	{
		const auto* gamePath = std::getenv("OPENBLACK_GAME_PATH");
		if (gamePath == nullptr)
		{
			GTEST_SKIP() << "Set OPENBLACK_GAME_PATH to a Black & White installation to pose the hand";
		}
		const auto data = std::filesystem::path(gamePath) / "Data";

		l3d::L3DFile mesh;
		ASSERT_EQ(mesh.Open(data / "CreatureMesh" / "Hand_Boned_Base2.l3d"), l3d::L3DResult::Success);
		// As L3DMesh poses the rest pose
		for (const auto& bone : mesh.GetBones())
		{
			auto matrix = glm::mat4(bone.orientation[0], bone.orientation[1], bone.orientation[2], 0.0f, bone.orientation[3],
			                        bone.orientation[4], bone.orientation[5], 0.0f, bone.orientation[6], bone.orientation[7],
			                        bone.orientation[8], 0.0f, bone.position.x, bone.position.y, bone.position.z, 1.0f);
			if (bone.parent != std::numeric_limits<uint32_t>::max())
			{
				matrix = _rest[bone.parent] * matrix;
			}
			_parents.push_back(bone.parent);
			_rest.push_back(matrix);
		}

		pack::PackFile pack;
		// The game ignores the letter case of file names, and the file has another case in some installations
		const auto handPack = filesystem::FileSystemInterface::FindIgnoringCase(data, "CTR/hh.hbn");
		ASSERT_TRUE(handPack.has_value()) << "No hand animations in " << data;
		ASSERT_EQ(pack.Open(*handPack), pack::PackResult::Success);
		ASSERT_TRUE(pack.HasBlock("Hand"));
		morph::MorphFile morphFile;
		ASSERT_EQ(morphFile.Open(pack.GetBlock("Hand"), data), morph::MorphResult::Success);
		ASSERT_TRUE(_animation.Load(morphFile, _parents, _rest));
	}

	static float Distance(const glm::mat4& a, const glm::mat4& b)
	{
		float distance = 0.0f;
		for (glm::length_t c = 0; c < 4; ++c)
		{
			for (glm::length_t r = 0; r < 4; ++r)
			{
				distance = std::max(distance, std::abs(a[c][r] - b[c][r]));
			}
		}
		return distance;
	}

	/// Draws a frame of the hand as the game does: the changes of the hand mode start a blend, and the blend draws the
	/// bones of the animation in the world. The hand stays at the origin.
	std::vector<glm::mat4> DrawFrame(const hand_blend::Frame& frame)
	{
		const auto changes = _tracker.Step(frame);
		_fade.Change(changes.count, false);
		auto bones = _animation.GetBoneMatrices();
		_fade.Apply(k_FrameSeconds, glm::mat4(1.0f), bones, changes.poseIntoKept);
		return bones;
	}

	std::vector<uint32_t> _parents;
	std::vector<glm::mat4> _rest;
	HandAnimation _animation;
	hand_blend::ChangeTracker _tracker;
	magic::hand_hold::WorldPoseFade _fade;
};
} // namespace

TEST_F(HandAnimationTest, SpecSlotsHoldTheExpectedAnimations)
{
	// hh.hbn holds 26 of the 69 animations of hndspec5.txt
	using Cycle = HandAnimation::Cycle;
	for (const auto cycle : {Cycle::Wiggle, Cycle::Point, Cycle::Grip, Cycle::Rotate, Cycle::Pitch, Cycle::Zoom})
	{
		const auto* cycleAnimation = _animation.GetAnimation(static_cast<size_t>(cycle));
		ASSERT_NE(cycleAnimation, nullptr) << static_cast<int>(cycle);
		EXPECT_TRUE(cycleAnimation->looping);
	}
	for (const auto lean : {1u, 2u, 43u, 44u})
	{
		const auto* leanAnimation = _animation.GetAnimation(lean);
		ASSERT_NE(leanAnimation, nullptr) << lean;
		EXPECT_FALSE(leanAnimation->looping);
	}
	EXPECT_EQ(_animation.GetAnimation(46), nullptr); // Lrotate_lr
	EXPECT_EQ(_animation.GetAnimation(static_cast<size_t>(Cycle::Wiggle))->duration, 266u);
	EXPECT_EQ(_animation.GetAnimation(static_cast<size_t>(Cycle::Grip))->duration, 533u);
}

TEST_F(HandAnimationTest, StandPoseKeepsThePalmAtRest)
{
	// The stand pose only bends the fingers: the palm and the knuckle bones keep their rest pose
	_animation.Update(k_Frame, HandAnimation::State::Normal, HandAnimation::Cycle::Wiggle, {320, 240});
	const auto& bones = _animation.GetBoneMatrices();
	ASSERT_EQ(bones.size(), _rest.size());
	for (size_t i = 0; i < 8; ++i)
	{
		for (glm::length_t c = 0; c < 4; ++c)
		{
			const auto limit = c < 3 ? 0.001f : 0.2f;
			for (glm::length_t r = 0; r < 3; ++r)
			{
				EXPECT_NEAR(bones[i][c][r], _rest[i][c][r], limit) << "bone " << i << " column " << c;
			}
		}
	}
	bool fingersBent = false;
	for (size_t i = 8; i < bones.size(); ++i)
	{
		fingersBent |= Distance(bones[i], _rest[i]) > 1.0f;
	}
	EXPECT_TRUE(fingersBent);
}

TEST_F(HandAnimationTest, PosesStayRigid)
{
	using Cycle = HandAnimation::Cycle;
	for (const auto cycle : {Cycle::Wiggle, Cycle::Grip, Cycle::Rotate})
	{
		for (uint32_t time = 0; time < 533; time += 37)
		{
			for (const auto lag : {glm::vec2(-80.0f, -80.0f), glm::vec2(0.0f), glm::vec2(80.0f, 40.0f)})
			{
				for (const auto& pose :
				     _animation.EvaluatePoses(cycle, time, HandAnimation::Lean {.lag = lag, .smoothedHeight = 240.0f}))
				{
					for (const auto& row : pose.rotation)
					{
						const auto length = std::sqrt((row[0] * row[0]) + (row[1] * row[1]) + (row[2] * row[2]));
						EXPECT_NEAR(length, 1.0f, 0.01f);
					}
					EXPECT_TRUE(std::isfinite(pose.translation.x));
				}
			}
		}
	}
}

TEST_F(HandAnimationTest, CursorLagLeansTheHand)
{
	using Cycle = HandAnimation::Cycle;
	const auto centre =
	    _animation.EvaluatePoses(Cycle::Wiggle, 0, HandAnimation::Lean {.lag = glm::vec2(0.0f), .smoothedHeight = 240.0f});
	const auto left =
	    _animation.EvaluatePoses(Cycle::Wiggle, 0, HandAnimation::Lean {.lag = {-80.0f, 0.0f}, .smoothedHeight = 240.0f});
	const auto right =
	    _animation.EvaluatePoses(Cycle::Wiggle, 0, HandAnimation::Lean {.lag = {80.0f, 0.0f}, .smoothedHeight = 240.0f});
	// Lwiggle_lr turns the root
	float leftTurn = 0.0f;
	float rightTurn = 0.0f;
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			leftTurn = std::max(leftTurn, std::abs(left.at(0).rotation.at(r).at(c) - centre.at(0).rotation.at(r).at(c)));
			rightTurn = std::max(rightTurn, std::abs(right.at(0).rotation.at(r).at(c) - centre.at(0).rotation.at(r).at(c)));
		}
	}
	EXPECT_GT(leftTurn, 0.05f);
	EXPECT_GT(rightTurn, 0.05f);

	// Moving the cursor makes the smoothed cursor trail it, settling when it stops
	_animation.Update(k_Frame, HandAnimation::State::Normal, Cycle::Wiggle, {100, 240});
	_animation.Update(k_Frame, HandAnimation::State::Normal, Cycle::Wiggle, {300, 240});
	// Hovering, the hand leans back towards where the cursor came from
	EXPECT_FLOAT_EQ(_animation.GetLean().x, -80.0f);
	for (int i = 0; i < 600; ++i)
	{
		_animation.Update(k_Frame, HandAnimation::State::Normal, Cycle::Wiggle, {300, 240});
	}
	EXPECT_NEAR(_animation.GetLean().x, 0.0f, 0.5f);
}

TEST_F(HandAnimationTest, HeldToACreatureTheHandPlaysItsCycleWithoutLeaning)
{
	using Cycle = HandAnimation::Cycle;
	using State = HandAnimation::State;
	// Swept fast across the screen, the hand held to a creature doesn't lean, and keeps no lag to lean with afterwards
	_animation.Update(k_Frame, State::Creature, Cycle::Slap, {100, 240});
	for (int i = 0; i < 20; ++i)
	{
		_animation.Update(k_Frame, State::Creature, Cycle::Slap, {100 + (i * 40), 240});
	}
	EXPECT_EQ(_animation.GetLean(), glm::vec2(0.0f));
	EXPECT_EQ(_animation.GetCursorLag(), glm::vec2(0.0f));
	// Letting go, the hovering hand starts with no lean built up
	_animation.Update(k_Frame, State::Normal, Cycle::Wiggle, {860, 240});
	EXPECT_EQ(_animation.GetLean(), glm::vec2(0.0f));
}

TEST_F(HandAnimationTest, EachStateStartsItsCycleAgainWhenTheHandGoesIntoIt)
{
	using Cycle = HandAnimation::Cycle;
	using State = HandAnimation::State;
	constexpr auto k_Step = std::chrono::milliseconds(20);
	const auto stepMs = static_cast<uint32_t>(k_Step.count());
	// The hovering hand moves through its cycle, and a change of the cycle keeps the time
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	_animation.Update(k_Step, State::Normal, Cycle::Point, {320, 240});
	EXPECT_EQ(_animation.GetCycleTimeMs(), 3 * stepMs);
	// The hand that drags the camera and then hovers again starts the normal cycle again
	_animation.Update(k_Step, State::Camera, Cycle::Grip, {320, 240});
	EXPECT_EQ(_animation.GetCycleTimeMs(), stepMs);
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	EXPECT_EQ(_animation.GetCycleTimeMs(), stepMs);
	// The hand that holds a thing and lets it go starts the normal cycle again
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	_animation.UpdateHeld(k_Step, Cycle::HoldAbove, 0, {320, 240});
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	EXPECT_EQ(_animation.GetCycleTimeMs(), stepMs);
	// The hand that is not drawn and shows again starts the normal cycle again
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	_animation.Leave();
	_animation.Update(k_Step, State::Normal, Cycle::Wiggle, {320, 240});
	EXPECT_EQ(_animation.GetCycleTimeMs(), stepMs);
	// The temple has its own state
	_animation.Update(k_Step, State::Temple, Cycle::Wiggle, {320, 240});
	EXPECT_EQ(_animation.GetCycleTimeMs(), stepMs);
}

TEST_F(HandAnimationTest, InTheTempleTheHandLeansAsItDoesWhenItHovers)
{
	using Cycle = HandAnimation::Cycle;
	using State = HandAnimation::State;
	for (const auto state : {State::Normal, State::Temple})
	{
		_animation.Update(k_Frame, state, Cycle::Wiggle, {300, 240});
		_animation.Update(k_Frame, state, Cycle::Wiggle, {400, 240});
		// The cursor ran to the right, so the smoothed copy is to its left and the sideways lean is negative
		EXPECT_LT(_animation.GetLean().x, 0.0f) << static_cast<int>(state);
		_animation.SettleCursor({300, 240});
	}
}

TEST_F(HandAnimationTest, GrippingCrossFadesToTheGripCycle)
{
	using Cycle = HandAnimation::Cycle;
	using State = HandAnimation::State;
	using hand_blend::HandMode;
	std::vector<glm::mat4> idle;
	for (int i = 0; i < 30; ++i)
	{
		_animation.Update(k_Frame, State::Normal, Cycle::Wiggle, {320, 240});
		idle = DrawFrame({.mode = HandMode::Normal, .cycle = Cycle::Wiggle});
	}
	EXPECT_FALSE(_fade.Fading());
	// The hand takes hold of the land: the change of hand mode starts the blend from the last drawn pose
	_animation.Update(k_Frame, State::Camera, Cycle::Grip, {320, 240});
	const auto fading = DrawFrame({.mode = HandMode::Camera, .cycle = Cycle::Grip});
	EXPECT_TRUE(_fade.Fading());
	std::vector<glm::mat4> gripping;
	for (int i = 0; i < 30; ++i)
	{
		_animation.Update(k_Frame, State::Camera, Cycle::Grip, {320, 240});
		gripping = DrawFrame({.mode = HandMode::Camera, .cycle = Cycle::Grip});
	}
	EXPECT_FALSE(_fade.Fading());

	float fadeStep = 0.0f;
	float gripChange = 0.0f;
	for (size_t i = 0; i < idle.size(); ++i)
	{
		fadeStep = std::max(fadeStep, Distance(fading[i], idle[i]));
		gripChange = std::max(gripChange, Distance(gripping[i], idle[i]));
	}
	EXPECT_GT(gripChange, 1.0f);
	// One frame into the 0.13s fade the hand has moved only part of the way
	EXPECT_LT(fadeStep, gripChange * 0.5f);
}

TEST(HandSize, FollowsCHandSetDistanceFromView)
{
	using openblack::HandAnimation;
	EXPECT_FLOAT_EQ(HandAnimation::SizeAtDistance(100.0f), 1.0f);
	EXPECT_FLOAT_EQ(HandAnimation::SizeAtDistance(150.0f), 1.0f);
	EXPECT_NEAR(HandAnimation::SizeAtDistance(5.0f), std::pow(0.5f, 0.8f), 0.0001f);
	EXPECT_NEAR(HandAnimation::SizeAtDistance(300.0f), 2.0f * (1.0f - 150.0f / 1650.0f * 0.3f), 0.0001f);
	// Beyond the hand's furthest distance it stops growing
	EXPECT_FLOAT_EQ(HandAnimation::SizeAtDistance(5000.0f), HandAnimation::SizeAtDistance(1800.0f));
}

TEST_F(HandAnimationTest, HoldingASeedTakesAStillFrameAndFadesInAndOut)
{
	using Cycle = HandAnimation::Cycle;
	using hand_blend::HandMode;
	const hand_blend::Frame normalFrame {.mode = HandMode::Normal, .cycle = Cycle::Wiggle};
	const hand_blend::Frame seedFrame {.mode = HandMode::Seed, .held = entt::entity {1}};
	_animation.Update(k_Frame, HandAnimation::State::Normal, Cycle::Wiggle, {320, 240});
	const auto normal = DrawFrame(normalFrame);
	// Taking hold cross-fades to the side hold's frame, which then stays still however long it is held
	_animation.UpdateHeld(k_Frame, Cycle::HoldSide, 66, {320, 240});
	const auto fading = DrawFrame(seedFrame);
	EXPECT_TRUE(_fade.Fading());
	for (int frame = 0; frame < 20; ++frame)
	{
		_animation.UpdateHeld(k_Frame, Cycle::HoldSide, 66, {320, 240});
		DrawFrame(seedFrame);
	}
	EXPECT_FALSE(_fade.Fading());
	_animation.UpdateHeld(k_Frame, Cycle::HoldSide, 66, {320, 240});
	const auto held = _animation.GetBoneMatrices();
	const auto drawn = DrawFrame(seedFrame);
	float still = 0.0f;
	float faded = 0.0f;
	float moved = 0.0f;
	for (size_t i = 0; i < held.size(); ++i)
	{
		still = std::max(still, Distance(held[i], drawn[i]));
		faded = std::max(faded, Distance(fading[i], held[i]));
		moved = std::max(moved, Distance(normal[i], held[i]));
	}
	EXPECT_LT(still, 1e-5f);
	EXPECT_GT(moved, 1e-3f);
	EXPECT_GT(faded, 1e-4f);
	// Without leaning, whatever the cursor does
	_animation.UpdateHeld(k_Frame, Cycle::HoldSide, 66, {900, 700});
	EXPECT_EQ(_animation.GetLean(), glm::vec2(0.0f));
	EXPECT_NE(_animation.GetCursorLag(), glm::vec2(0.0f));
	// The fingertips' middle is somewhere in the hand
	EXPECT_GT(glm::length(_animation.LeafBoneCentre()), 0.0f);
	// Letting go of the seed fades back to the normal hand
	_animation.Update(k_Frame, HandAnimation::State::Normal, Cycle::Wiggle, {320, 240});
	DrawFrame(normalFrame);
	EXPECT_TRUE(_fade.Fading());
}

TEST_F(HandAnimationTest, StandardSizeSpansThreeUnitsTwo)
{
	// The rest bones of Hand_Boned_Base2 are 18.55 to 555.3 units below the origin. Thus the hand is 555.3 units tall.
	EXPECT_NEAR(_animation.ScaleAtDistance(100.0f), 3.2f / 555.3f, 0.00001f);
}

TEST(HandRestHeight, CountsTheOriginAmongTheBones)
{
	const auto at = [](float y) {
		glm::mat4 matrix(1.0f);
		matrix[3].y = y;
		return matrix;
	};
	// When all the bones are below the origin, the span starts at the origin
	const std::array below {at(-18.5f), at(-555.3f), at(-100.0f)};
	EXPECT_FLOAT_EQ(HandAnimation::RestHeight(below), 555.3f);
	// When all the bones are above the origin, the span starts at the origin
	const std::array above {at(2.0f), at(7.0f)};
	EXPECT_FLOAT_EQ(HandAnimation::RestHeight(above), 7.0f);
	// When the bones are on the two sides of the origin, the span goes from the lowest bone to the highest bone
	const std::array across {at(-3.0f), at(4.0f)};
	EXPECT_FLOAT_EQ(HandAnimation::RestHeight(across), 7.0f);
	EXPECT_FLOAT_EQ(HandAnimation::RestHeight({}), 0.0f);
}

TEST(HandLean, LayersNeedMoreThanTheSmallestLean)
{
	using openblack::HandAnimation;
	const auto smallest = 0.0001f;
	const auto above = std::nextafter(smallest, 1.0f);
	// The sideways pose range needs a sideways lag above the smallest lean, to the left or to the right
	EXPECT_FALSE(HandAnimation::LeanLayersFor({.lag = {0.0f, 0.0f}, .smoothedHeight = 240.0f}).sideways);
	EXPECT_FALSE(HandAnimation::LeanLayersFor({.lag = {smallest, 0.0f}, .smoothedHeight = 240.0f}).sideways);
	EXPECT_TRUE(HandAnimation::LeanLayersFor({.lag = {above, 0.0f}, .smoothedHeight = 240.0f}).sideways);
	EXPECT_TRUE(HandAnimation::LeanLayersFor({.lag = {-above, 0.0f}, .smoothedHeight = 240.0f}).sideways);
	// The forward pose range needs a smoothed cursor height above the smallest lean. The forward lag has no effect.
	EXPECT_TRUE(HandAnimation::LeanLayersFor({.lag = {0.0f, 0.0f}, .smoothedHeight = 240.0f}).forward);
	EXPECT_TRUE(HandAnimation::LeanLayersFor({.lag = {0.0f, 0.0f}, .smoothedHeight = above}).forward);
	EXPECT_TRUE(HandAnimation::LeanLayersFor({.lag = {0.0f, 0.0f}, .smoothedHeight = -above}).forward);
	EXPECT_FALSE(HandAnimation::LeanLayersFor({.lag = {0.0f, 80.0f}, .smoothedHeight = smallest}).forward);
	EXPECT_FALSE(HandAnimation::LeanLayersFor({.lag = {0.0f, -80.0f}, .smoothedHeight = 0.0f}).forward);
}

TEST(HandLean, SpringStepsInTheGameOrder)
{
	using openblack::HandAnimation;
	const float seconds = 0.016667f;
	const HandAnimation::CursorSpring start {.position = {100.0f, 300.0f}, .velocity = {250.0f, -40.0f}};
	const glm::vec2 mouse {130.0f, 260.0f};
	const auto step = HandAnimation::StepSpring(start, seconds, mouse);
	// The damping is the power function of the game's C library, not the power function of the compiler
	const float damping = openblack::x87::Pow(0.03f, static_cast<double>(seconds));
	for (glm::length_t axis = 0; axis < 2; ++axis)
	{
		const float moved = (seconds * start.velocity[axis]) + start.position[axis];
		const float speed = ((mouse[axis] - moved) * 20.0f * seconds) + start.velocity[axis];
		EXPECT_EQ(std::bit_cast<uint32_t>(step.position[axis]), std::bit_cast<uint32_t>(moved)) << axis;
		EXPECT_EQ(std::bit_cast<uint32_t>(step.velocity[axis]), std::bit_cast<uint32_t>(damping * speed)) << axis;
	}
}

TEST(HandLean, SpringKeepsTheSmoothedCursorNearTheCursor)
{
	using openblack::HandAnimation;
	// A fast smoothed cursor stops 80 pixels from the cursor, on each side
	const auto step =
	    HandAnimation::StepSpring({.position = {0.0f, 0.0f}, .velocity = {100000.0f, -100000.0f}}, 0.1f, {50.0f, 50.0f});
	EXPECT_EQ(step.position, glm::vec2(130.0f, -30.0f));
	// A smoothed cursor that is not a number goes to the low limit
	const auto lost = HandAnimation::StepSpring(
	    {.position = {std::numeric_limits<float>::quiet_NaN(), 0.0f}, .velocity = {0.0f, 0.0f}}, 0.1f, {50.0f, 50.0f});
	EXPECT_EQ(lost.position.x, -30.0f);
}

TEST(HandLean, SettledAtTheTopRowTheHandDoesNotLeanForwards)
{
	using openblack::HandAnimation;
	// The cursor stops at the top row of the window: the smoothed cursor settles on it, and the forward lean stops
	HandAnimation::CursorSpring top {.position = {320.0f, 80.0f}, .velocity = {0.0f, 0.0f}};
	HandAnimation::CursorSpring below {.position = {320.0f, 81.0f}, .velocity = {0.0f, 0.0f}};
	for (int frame = 0; frame < 6000; ++frame)
	{
		top = HandAnimation::StepSpring(top, 0.016667f, {320.0f, 0.0f});
		below = HandAnimation::StepSpring(below, 0.016667f, {320.0f, 1.0f});
	}
	EXPECT_FALSE(
	    HandAnimation::LeanLayersFor({.lag = {0.0f, 0.0f - top.position.y}, .smoothedHeight = top.position.y}).forward);
	// One row lower, the hand keeps its forward lean
	EXPECT_TRUE(
	    HandAnimation::LeanLayersFor({.lag = {0.0f, 1.0f - below.position.y}, .smoothedHeight = below.position.y}).forward);
}
