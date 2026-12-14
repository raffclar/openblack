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

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "3D/Mists.h"
#include "Common/ModelInverseSquareRoot.h"
#include "Scenery/ObjectDrawList.h"

namespace mists = openblack::mists;
namespace gutils = openblack::gutils;
namespace object_draw_list = openblack::object_draw_list;

TEST(Mists, FramesFollowTheCounter)
{
	EXPECT_EQ(mists::Frame(0), 0);
	EXPECT_EQ(mists::Frame(20), 1);
	EXPECT_EQ(mists::Frame(319), 15);
	// Past sixteen frames they start again, and the counter's own end is frame 13
	EXPECT_EQ(mists::Frame(320), 0);
	EXPECT_EQ(mists::Frame(900), 13);

	EXPECT_EQ(mists::FrameOffset(9, false), glm::vec2(0.125f, 0.125f));
	EXPECT_EQ(mists::FrameOffset(9, true), glm::vec2(0.125f, 0.375f));
	EXPECT_EQ(mists::StartCounter(15.9f), 15);
}

TEST(Mists, AnimationDropsTheFractionOfEachStep)
{
	using std::chrono::milliseconds;
	// A step at 60 frames a second moves the counter on by the whole part of 16 or 17 times the rate: 4 each
	int counter = 0;
	mists::Advance(counter, milliseconds {16});
	EXPECT_EQ(counter, 4);
	mists::Advance(counter, milliseconds {17});
	EXPECT_EQ(counter, 8);
	// The fraction is not kept: 60 steps of 17 milliseconds move it on by 240, not by 260
	counter = 0;
	for (int i = 0; i < 60; ++i)
	{
		mists::Advance(counter, milliseconds {17});
	}
	EXPECT_EQ(counter, 240);
	int once = 0;
	mists::Advance(once, milliseconds {1000});
	EXPECT_EQ(once, 255);
	// A step under 4 milliseconds does not move it
	int still = 10;
	mists::Advance(still, milliseconds {3});
	EXPECT_EQ(still, 10);

	// It wraps only once it passes 900
	int full = 900;
	mists::Advance(full, milliseconds {0});
	EXPECT_EQ(full, 900);
	mists::Advance(full, milliseconds {4});
	EXPECT_EQ(full, 1);
}

TEST(Mists, TheScreenTestOfAMistGrowsWithItsSize)
{
	// The model of a mist is a dome 20 units in radius and 20 units high: half the diagonal of its box is 30
	constexpr float k_HalfDiagonal = 30.0f;
	EXPECT_FLOAT_EQ(mists::ScreenTestRadius(k_HalfDiagonal, 1.0f), 16.5f);
	EXPECT_EQ(mists::ScreenTestRadius(k_HalfDiagonal, 2.0f), (k_HalfDiagonal * 2.0f) * 0.55f);
	EXPECT_EQ(mists::ScreenTestRadius(k_HalfDiagonal, 0.0f), 0.0f);
}

TEST(Mists, AMistAnimatesOnlyWhenItsSphereIsOnTheScreen)
{
	// The camera looks along z from the middle of the world
	constexpr glm::vec3 k_Eye {0.0f, 10.0f, 0.0f};
	constexpr float k_Near = 1.0f;
	constexpr float k_Aspect = 4.0f / 3.0f;
	const auto projection = glm::perspective(glm::radians(60.0f), k_Aspect, k_Near, 10000.0f);
	const auto lookAt = glm::lookAt(k_Eye, k_Eye + glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
	const object_draw_list::View view {
	    .viewProjection = projection * lookAt,
	    .nearPlane = k_Near,
	    .focalHeight = projection[1][1],
	    .aspect = k_Aspect,
	    .eye = k_Eye,
	};
	const auto drawn = [&view](const glm::vec3& position, float size) {
		return object_draw_list::SphereOnScreen(view, position, position, mists::ScreenTestRadius(30.0f, size));
	};
	// A mist in front of the camera is drawn, so its animation steps
	EXPECT_TRUE(drawn({0.0f, 10.0f, 200.0f}, 1.0f));
	// A mist behind the camera is not drawn, so its animation stays where it is
	EXPECT_FALSE(drawn({0.0f, 10.0f, -200.0f}, 1.0f));
	// A mist far to the side is not drawn
	EXPECT_FALSE(drawn({2000.0f, 10.0f, 200.0f}, 1.0f));
	// A large mist round the eye is drawn, also with its middle behind the camera
	EXPECT_TRUE(drawn({0.0f, 10.0f, -50.0f}, 10.0f));
}

TEST(Mists, ShrinkEdgeOn)
{
	// Seen from straight above: the full size, to the engine's inverse square root; seen level: edgeShrink times smaller
	EXPECT_NEAR(mists::EdgeOnSize(10.0f, 3.0f, {0.0f, -100.0f, 0.0f}), 10.0f, 1e-3f);
	EXPECT_FLOAT_EQ(mists::EdgeOnSize(10.0f, 3.0f, {100.0f, 0.0f, 0.0f}), 10.0f / 3.0f);
	// At no distance the up part is zero, so the mist has its level size
	EXPECT_FLOAT_EQ(mists::EdgeOnSize(10.0f, 3.0f, {0.0f, 0.0f, 0.0f}), 10.0f / 3.0f);
	// The engine's inverse square root, not the exact one, gives the up part
	const glm::vec3 slant {30.0f, -40.0f, 0.0f};
	const float up = 40.0f * gutils::ModelInverseSquareRoot(2500.0f);
	EXPECT_EQ(mists::EdgeOnSize(10.0f, 3.0f, slant), 10.0f / ((2.0f * (1.0f - up)) + 1.0f));
}

TEST(Mists, AScriptMistTakesTheWholePartsOfItsColour)
{
	// The Singing Stones' white mist at a transparency of 0.1: an alpha of 25, from 25.5
	EXPECT_EQ(mists::ScriptColour(255.0f, 255.0f, 255.0f, 0.1f), 0x19FFFFFFu);
	EXPECT_EQ(mists::ScriptColour(12.9f, 128.0f, 0.5f, 1.0f), 0xFF0C8000u);
	// Each channel keeps only its low byte
	EXPECT_EQ(mists::ScriptColour(256.0f, 257.0f, -1.0f, 0.0f), 0x000001FFu);
}

TEST(Mists, AFadeStepsItsSizeAndAlphaOnceEachTurn)
{
	// The Singing Stones' fade: the size from 1 to 2 and the alpha from 50 to 0 in 10 seconds, 100 turns
	auto fade = mists::StartFade(1.0f, 2.0f, 50.0f, 0.0f, 10.0f);
	EXPECT_FLOAT_EQ(fade.turns, 100.0f);
	EXPECT_EQ(fade.sizeStep, 1.0f / 100.0f);
	EXPECT_EQ(fade.alphaStep, -50.0f / 100.0f);
	EXPECT_EQ(mists::AlphaByte(fade.alpha), 50);
	float size = 1.0f;
	ASSERT_TRUE(mists::StepFade(fade, size));
	EXPECT_EQ(size, 1.0f + 0.01f);
	EXPECT_EQ(fade.alpha, 49.5f);
	EXPECT_EQ(mists::AlphaByte(fade.alpha), 49);
	for (int turn = 1; turn < 100; ++turn)
	{
		ASSERT_TRUE(mists::StepFade(fade, size));
	}
	EXPECT_NEAR(size, 2.0f, 1e-4f);
	EXPECT_EQ(fade.alpha, 0.0f);
	// The fade is done: nothing changes
	const float last = size;
	EXPECT_FALSE(mists::StepFade(fade, size));
	EXPECT_EQ(size, last);
}

TEST(Mists, AFadeKeepsItsAlphaInAByte)
{
	auto up = mists::StartFade(1.0f, 1.0f, 200.0f, 400.0f, 1.0f);
	float size = 1.0f;
	for (int turn = 0; turn < 10; ++turn)
	{
		ASSERT_TRUE(mists::StepFade(up, size));
	}
	EXPECT_EQ(up.alpha, 255.0f);
	auto down = mists::StartFade(1.0f, 1.0f, 10.0f, -100.0f, 1.0f);
	ASSERT_TRUE(mists::StepFade(down, size));
	EXPECT_EQ(down.alpha, 0.0f);
	// A fade of no time is done at once
	auto none = mists::StartFade(1.0f, 2.0f, 0.0f, 255.0f, 0.0f);
	EXPECT_FALSE(mists::StepFade(none, size));
}

TEST(Mists, ALandMistDrawsWithTheAlphaThatItsWholeAlphaGives)
{
	// 255 times the whole alpha, divided by 256, in the low byte
	EXPECT_EQ(mists::DrawnAlpha(0), 0);
	EXPECT_EQ(mists::DrawnAlpha(1), 0);
	EXPECT_EQ(mists::DrawnAlpha(25), 24);
	EXPECT_EQ(mists::DrawnAlpha(50), 49);
	EXPECT_EQ(mists::DrawnAlpha(128), 127);
	EXPECT_EQ(mists::DrawnAlpha(255), 254);
	EXPECT_EQ(mists::DrawnAlpha(256), 255);
	EXPECT_EQ(mists::DrawnAlpha(300), 42);
	EXPECT_EQ(mists::DrawnAlpha(-1), 255);
}

TEST(Mists, AStartAlphaPastAByteKeepsItsWholePart)
{
	// The start alpha of a fade is not kept in 0 to 255
	const auto fade = mists::StartFade(1.0f, 1.0f, 300.0f, 0.0f, 1.0f);
	const auto whole = mists::WholeAlpha(fade.alpha);
	EXPECT_EQ(whole, 300);
	const uint32_t colour = (static_cast<uint32_t>(mists::AlphaByte(fade.alpha)) << 24u) | 0xFFFFFFu;
	EXPECT_EQ(mists::WholeAlphaOf(colour, mists::AlphaHighBits(whole)), 300);
	EXPECT_EQ(mists::WholeAlphaOf(colour, 0), 44);
	EXPECT_EQ(mists::WholeAlphaOf(0xFFFFFFFFu, mists::AlphaHighBits(-1)), -1);
	EXPECT_EQ(mists::WholeAlpha(-0.5f), 0);
}

TEST(Mists, AScriptReadsHowMuchOfTheFadeHasGone)
{
	auto fade = mists::StartFade(1.0f, 2.0f, 50.0f, 0.0f, 10.0f);
	EXPECT_EQ(mists::FadeDone(fade.elapsed, fade.turns), 0.0f);
	float size = 1.0f;
	for (int turn = 0; turn < 25; ++turn)
	{
		ASSERT_TRUE(mists::StepFade(fade, size));
	}
	EXPECT_EQ(mists::FadeDone(fade.elapsed, fade.turns), 0.25f);
	// A done fade stays at all of it
	while (mists::StepFade(fade, size))
	{
	}
	EXPECT_EQ(mists::FadeDone(fade.elapsed, fade.turns), 1.0f);
	// A fade with no turns, and a mist that no script faded, give 0 / 0
	EXPECT_TRUE(std::isnan(mists::FadeDone(0.0f, 0.0f)));
}
