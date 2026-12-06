/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <chrono>

#include <gtest/gtest.h>

#include "3D/ChimneySmoke.h"

using namespace openblack;
using Smoke = ecs::components::ChimneySmoke;

namespace
{
chimney_smoke::Random Fixed(float value)
{
	return [value](float, float) { return value; };
}
} // namespace

TEST(ChimneySmoke, StartsUnseenWithAgesSpreadOut)
{
	const auto smoke = chimney_smoke::Create({10.0f, 20.0f, 30.0f}, chimney_smoke::k_HomeSmoke, Fixed(3.0f));
	EXPECT_EQ(smoke.rgb, 0xFFFFFFu);
	for (size_t i = 0; i < Smoke::k_Puffs; ++i)
	{
		EXPECT_TRUE(smoke.puffs[i].hidden);
		EXPECT_EQ(smoke.puffs[i].age, static_cast<int32_t>(i) * 90);
		EXPECT_FLOAT_EQ(smoke.puffs[i].angle, 3.0f);
		// 3 is odd: clockwise
		EXPECT_TRUE(smoke.puffs[i].clockwise);
	}
}

TEST(ChimneySmoke, LitWhileSomeoneIsHome)
{
	Smoke smoke;
	EXPECT_TRUE(chimney_smoke::UpdateState(smoke, true));
	EXPECT_EQ(smoke.state, Smoke::State::Smoking);
	EXPECT_TRUE(chimney_smoke::UpdateState(smoke, false));
	EXPECT_EQ(smoke.state, Smoke::State::Dying);
	smoke.state = Smoke::State::Out;
	EXPECT_FALSE(chimney_smoke::UpdateState(smoke, false));
	// Lit again, it smokes again
	EXPECT_TRUE(chimney_smoke::UpdateState(smoke, true));
}

// A workshop has no people at home: its smoke is lit while it makes a scaffold
TEST(ChimneySmoke, LitWhileAWorkshopMakesAScaffold)
{
	EXPECT_TRUE(chimney_smoke::IsLit(true, false));
	EXPECT_TRUE(chimney_smoke::IsLit(false, true));
	EXPECT_FALSE(chimney_smoke::IsLit(false, false));
}

TEST(ChimneySmoke, PuffsRiseAndStartAgainAtTheChimney)
{
	auto smoke = chimney_smoke::Create({0.0f, 100.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	smoke.puffs[0].hidden = false;
	smoke.puffs[0].position = {0.0f, 110.0f, 0.0f};
	smoke.puffs[0].age = 100;
	smoke.puffs[9].age = 890;
	// A second with no drift: 255 steps of age, 2.55 up
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {1000}, glm::vec3(0.0f));
	EXPECT_EQ(smoke.puffs[0].age, 355);
	EXPECT_NEAR(smoke.puffs[0].position.y, 112.55f, 1e-4f);
	// The last passed the end of its life: back at the chimney with what was left, risen for that long, seen
	EXPECT_EQ(smoke.puffs[9].age, (890 + 255) % 900);
	EXPECT_NEAR(smoke.puffs[9].position.y, 100.0f + (2.55f * 245.0f / 255.0f), 1e-4f);
	EXPECT_FALSE(smoke.puffs[9].hidden);
}

TEST(ChimneySmoke, DriftPushesThePuffs)
{
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	smoke.puffs[0].age = 0;
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {1000}, {2.0f, 0.0f, 0.0f});
	// v = 1.5 x 1 x 2 = 3, moved by the mean of 0 and 3
	EXPECT_NEAR(smoke.puffs[0].velocity.x, 3.0f, 1e-5f);
	EXPECT_NEAR(smoke.puffs[0].position.x, 1.5f, 1e-5f);
}

TEST(ChimneySmoke, EachStepRemovesTheFractionOfTheAges)
{
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	smoke.puffs[0].age = 0;
	// 16 ms gives 4.08 and 17 ms gives 4.335: each adds 4. 33 ms gives 8.415: it adds 8
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {16}, glm::vec3(0.0f));
	EXPECT_EQ(smoke.puffs[0].age, 4);
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {17}, glm::vec3(0.0f));
	EXPECT_EQ(smoke.puffs[0].age, 8);
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {33}, glm::vec3(0.0f));
	EXPECT_EQ(smoke.puffs[0].age, 16);
}

TEST(ChimneySmoke, ANewSmokeShowsItsFirstPuffAfterTwentyThreeSteps)
{
	// At 60 steps a second, the last puff starts at age 810 and passes 900 on the 23rd step
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	for (int step = 1; step <= 22; ++step)
	{
		chimney_smoke::Advance(smoke, std::chrono::milliseconds {16}, glm::vec3(0.0f));
	}
	EXPECT_TRUE(std::ranges::all_of(smoke.puffs, [](const Smoke::Puff& puff) { return puff.hidden; }));
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {17}, glm::vec3(0.0f));
	EXPECT_FALSE(smoke.puffs[9].hidden);
	EXPECT_EQ(smoke.puffs[9].age, 2);
	EXPECT_EQ(std::ranges::count_if(smoke.puffs, [](const Smoke::Puff& puff) { return !puff.hidden; }), 1);
}

TEST(ChimneySmoke, DyingSmokeGoesOut)
{
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	smoke.state = Smoke::State::Dying;
	chimney_smoke::Advance(smoke, std::chrono::milliseconds {10}, glm::vec3(0.0f));
	EXPECT_EQ(smoke.state, Smoke::State::Out);
}

// Off the screen, the smoke of a building holds still: its puffs, its state and the random drift do not change
TEST(ChimneySmoke, TheSmokeOfABuildingOffTheScreenHoldsStill)
{
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	smoke.state = Smoke::State::Dying;
	const auto before = smoke.puffs;
	int drifts = 0;
	const auto drift = [&drifts]() {
		++drifts;
		return glm::vec3(1.0f, 0.0f, 0.0f);
	};
	EXPECT_FALSE(chimney_smoke::StepOnBuilding(smoke, false, true, std::chrono::milliseconds {500}, drift));
	EXPECT_EQ(smoke.state, Smoke::State::Dying);
	EXPECT_EQ(drifts, 0);
	for (size_t i = 0; i < Smoke::k_Puffs; ++i)
	{
		EXPECT_EQ(smoke.puffs[i].age, before[i].age);
		EXPECT_EQ(smoke.puffs[i].position, before[i].position);
	}

	// On the screen, the smoke is lit again and moves with one drift
	EXPECT_TRUE(chimney_smoke::StepOnBuilding(smoke, true, true, std::chrono::milliseconds {500}, drift));
	EXPECT_EQ(smoke.state, Smoke::State::Smoking);
	EXPECT_EQ(drifts, 1);
	EXPECT_EQ(smoke.puffs[0].age, before[0].age + 127);
}

// The smoke of a creature fart moves only on the frames when the land's list draws the creature
TEST(ChimneySmoke, TheSmokeOfACreatureMovesOnlyWhileTheListDrawsTheCreature)
{
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	const auto before = smoke.puffs;
	int drifts = 0;
	const auto drift = [&drifts]() {
		++drifts;
		return glm::vec3(1.0f, 0.0f, 0.0f);
	};
	EXPECT_FALSE(chimney_smoke::StepOnCreature(smoke, false, std::chrono::milliseconds {500}, drift));
	EXPECT_EQ(smoke.state, Smoke::State::Smoking);
	EXPECT_EQ(drifts, 0);
	for (size_t i = 0; i < Smoke::k_Puffs; ++i)
	{
		EXPECT_EQ(smoke.puffs[i].age, before[i].age);
		EXPECT_EQ(smoke.puffs[i].position, before[i].position);
	}

	// When the frame draws the creature, the smoke moves with one drift
	EXPECT_TRUE(chimney_smoke::StepOnCreature(smoke, true, std::chrono::milliseconds {500}, drift));
	EXPECT_EQ(smoke.state, Smoke::State::Smoking);
	EXPECT_EQ(drifts, 1);
	EXPECT_EQ(smoke.puffs[0].age, before[0].age + 127);
}

// A building draws its smoke only while the frame draws the building on the screen. A creature draws its smoke in each
// draw that the land's list gives it, also when its body is off the screen.
TEST(ChimneySmoke, ACreatureDrawsItsSmokeInEachDrawOfTheListAndABuildingOnlyOnTheScreen)
{
	EXPECT_TRUE(chimney_smoke::OwnerDrawsSmoke(false, true, true));
	EXPECT_FALSE(chimney_smoke::OwnerDrawsSmoke(false, true, false));
	EXPECT_FALSE(chimney_smoke::OwnerDrawsSmoke(false, false, false));
	EXPECT_TRUE(chimney_smoke::OwnerDrawsSmoke(true, true, true));
	EXPECT_TRUE(chimney_smoke::OwnerDrawsSmoke(true, true, false));
	EXPECT_FALSE(chimney_smoke::OwnerDrawsSmoke(true, false, false));
}

// A smoke shows only on the frames that draw its owner, and only until it goes out
TEST(ChimneySmoke, ASmokeShowsOnlyWhileTheFrameDrawsItsOwner)
{
	auto smoke = chimney_smoke::Create({0.0f, 0.0f, 0.0f}, chimney_smoke::k_HomeSmoke, Fixed(0.0f));
	EXPECT_TRUE(chimney_smoke::IsDrawn(smoke, true));
	EXPECT_FALSE(chimney_smoke::IsDrawn(smoke, false));
	smoke.state = Smoke::State::Dying;
	EXPECT_TRUE(chimney_smoke::IsDrawn(smoke, true));
	EXPECT_FALSE(chimney_smoke::IsDrawn(smoke, false));
	smoke.state = Smoke::State::Out;
	EXPECT_FALSE(chimney_smoke::IsDrawn(smoke, true));
	EXPECT_FALSE(chimney_smoke::IsDrawn(smoke, false));
}

// On the screen, a smoke that went out stays out while nobody is home, and takes no drift
TEST(ChimneySmoke, ASmokeThatWentOutTakesNoDrift)
{
	Smoke smoke;
	smoke.state = Smoke::State::Out;
	int drifts = 0;
	const auto drift = [&drifts]() {
		++drifts;
		return glm::vec3(0.0f);
	};
	EXPECT_FALSE(chimney_smoke::StepOnBuilding(smoke, true, false, std::chrono::milliseconds {16}, drift));
	EXPECT_EQ(drifts, 0);
}

TEST(ChimneySmoke, HandStirsTheSmokeNearby)
{
	const auto hand = chimney_smoke::WindOf({5.0f, 0.0f, 0.0f}, {30.0f, 0.0f, 40.0f});
	// 50 x 0.1 = 5, at most 5
	EXPECT_FLOAT_EQ(hand.speed, 5.0f);
	EXPECT_NEAR(hand.wind.x, 3.0f, 1e-5f);
	EXPECT_NEAR(hand.wind.z, 4.0f, 1e-5f);
	EXPECT_EQ(chimney_smoke::Drift({0.0f, 0.0f, 0.0f}, hand, Fixed(1.0f)), hand.wind);
	// Far off, or slow, a random breath
	EXPECT_EQ(chimney_smoke::Drift({100.0f, 0.0f, 0.0f}, hand, Fixed(1.0f)), glm::vec3(1.0f, 0.0f, 1.0f));
	const auto slow = chimney_smoke::WindOf({5.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
	EXPECT_FLOAT_EQ(slow.speed, 0.5f);
	EXPECT_EQ(chimney_smoke::Drift({0.0f, 0.0f, 0.0f}, slow, Fixed(2.0f)), glm::vec3(2.0f, 0.0f, 2.0f));
	// The hand's speed eases 60 % of the way to its motion a turn
	const auto velocity = chimney_smoke::EaseHandVelocity({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 100.0f);
	EXPECT_NEAR(velocity.x, 6.0f, 1e-5f);
}

TEST(ChimneySmoke, LooksGrowAndFade)
{
	const auto young = chimney_smoke::LookOf(0, 0xFFFFFF);
	EXPECT_EQ(young.frame, 0);
	EXPECT_FLOAT_EQ(young.halfWidth, 0.5f);
	EXPECT_EQ(young.argb, 0x4FFFFFFFu);
	const auto old = chimney_smoke::LookOf(675, 0x808080);
	EXPECT_EQ(old.frame, (675 * 45 / 900) & 15);
	EXPECT_FLOAT_EQ(old.halfWidth, 2.0f);
	// (225 - 675) x 79 / 675 + 79 = 27
	EXPECT_EQ(old.argb, (27u << 24u) | 0x808080u);
	EXPECT_EQ(chimney_smoke::LookOf(900, 0xFFFFFF).argb >> 24u, 0u);
}
