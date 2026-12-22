/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>

#include <algorithm>
#include <numbers>
#include <ranges>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <gtest/gtest.h>

#include "Gui/CannonOverlay.h"

using namespace openblack::gui;

namespace
{
constexpr glm::ivec2 k_Screen {1280, 720};
/// The four arms of the cross, then the pieces of the rope from the top of the bar to its foot
constexpr size_t k_Arms = 4;
constexpr size_t k_RopePieces = 12;
} // namespace

TEST(CannonOverlay, ItShowsInOneSecondAndGoesInOneSecond)
{
	EXPECT_FLOAT_EQ(cannon_overlay::StepShown(0.0f, true, 0.25f), 0.25f);
	EXPECT_FLOAT_EQ(cannon_overlay::StepShown(0.9f, true, 0.25f), 1.0f);
	EXPECT_FLOAT_EQ(cannon_overlay::StepShown(1.0f, false, 0.25f), 0.75f);
	EXPECT_FLOAT_EQ(cannon_overlay::StepShown(0.1f, false, 0.25f), 0.0f);
}

TEST(CannonOverlay, ItHasNoPartsWhileItDoesNotShow)
{
	const auto layout = cannon_overlay::Lay(k_Screen, {.shown = 0.005f});
	EXPECT_EQ(layout.alpha, 0);
	EXPECT_TRUE(layout.surround.empty());
	EXPECT_TRUE(layout.pieces.empty());
}

TEST(CannonOverlay, TheScopeIsAsHighAsTheScreenAndTheBlackCoversTheCorners)
{
	const auto layout = cannon_overlay::Lay(k_Screen, {.shown = 1.0f});
	EXPECT_EQ(layout.alpha, 255);
	ASSERT_EQ(layout.surround.size(), 32u);
	EXPECT_NEAR(glm::distance(layout.surround[0][0], glm::vec2(640.0f, 360.0f)), 360.0f, 1e-2f);
	EXPECT_NEAR(glm::distance(layout.surround[8][0], glm::vec2(640.0f, 360.0f)), 360.0f, 1e-2f);
	// The corner of the screen is a corner of the black
	EXPECT_TRUE(std::ranges::any_of(
	    layout.surround, [](const auto& shape) { return glm::distance(shape[1], glm::vec2(1280.0f, 720.0f)) < 1e-2f; }));
}

TEST(CannonOverlay, TheScopeOpensFromTheOutside)
{
	const auto layout = cannon_overlay::Lay(k_Screen, {.shown = 0.5f});
	EXPECT_EQ(layout.alpha, 127);
	const float outer = 1280.0f * 0.7142857f;
	const float inner = ((180.0f - outer) * 0.5f) + outer;
	// The part to the right of the middle is still in the screen
	EXPECT_NEAR(layout.surround[8][0].x, 640.0f + inner, 1e-1f);
}

TEST(CannonOverlay, WithTheCinemaBarsTheScopeGoesBetweenThem)
{
	const auto layout = cannon_overlay::Lay({1024, 768}, {.shown = 1.0f, .cinemaBars = true});
	EXPECT_NEAR(glm::distance(layout.surround[0][0], glm::vec2(512.0f, 384.0f)), 288.0f, 1e-2f);
}

TEST(CannonOverlay, ThePointerGoesUpTheBarWithThePower)
{
	const auto pointer = [](float strength) {
		const auto layout = cannon_overlay::Lay(k_Screen, {.shown = 1.0f, .strength = strength});
		return layout.pieces.at(k_Arms + k_RopePieces);
	};
	// The wheel is 102 pixels wide, and the pointer starts half of it from the end of the bar
	EXPECT_FLOAT_EQ(pointer(0.0f).corners[0].y, 720.0f - 204.0f + 51.0f);
	EXPECT_FLOAT_EQ(pointer(0.5f).corners[0].y, 258.0f + 51.0f);
	EXPECT_FLOAT_EQ(pointer(1.0f).corners[0].y, 51.0f);
	EXPECT_FLOAT_EQ(pointer(1.0f).corners[0].x, 5.0f);
	EXPECT_FLOAT_EQ(pointer(1.0f).corners[1].x, 56.0f);
}

TEST(CannonOverlay, TheWheelIsStraightAtFullPowerAndTurnsThreeTimes)
{
	const auto wheel = [](float strength) {
		const auto layout = cannon_overlay::Lay(k_Screen, {.shown = 1.0f, .strength = strength});
		return layout.pieces.at(k_Arms + k_RopePieces + 1);
	};
	EXPECT_NEAR(glm::distance(wheel(1.0f).corners[0], glm::vec2(0.0f, 0.0f)), 0.0f, 1e-3f);
	EXPECT_NEAR(glm::distance(wheel(0.0f).corners[0], glm::vec2(0.0f, 0.0f)), 0.0f, 1e-2f);
	// After a twelfth of the power the wheel is a quarter turn round
	EXPECT_NEAR(glm::distance(wheel(1.0f - (1.0f / 12.0f)).corners[0], glm::vec2(0.0f, 102.0f)), 0.0f, 1e-2f);
}

TEST(CannonOverlay, TheTapesShowTheirMiddlePartOnly)
{
	const auto layout =
	    cannon_overlay::Lay(k_Screen, {.shown = 1.0f, .heading = std::numbers::pi_v<float> / 4.0f, .pitch = 0.0f});
	const auto first = layout.pieces.begin() + static_cast<std::ptrdiff_t>(k_Arms + k_RopePieces + 3);
	const auto tape = std::ranges::subrange(first, layout.pieces.end());
	for (const auto& piece : tape)
	{
		const auto [left, right] = std::minmax(piece.corners[0].x, piece.corners[1].x);
		const auto [top, bottom] = std::minmax(piece.corners[0].y, piece.corners[3].y);
		// The heading tape is 512 wide in the middle, and the pitch tape is 256 high at the left of the middle
		const bool heading = left >= 384.0f && right <= 896.0f && top == 339.0f && bottom == 381.0f;
		const bool pitch = left == 259.0f && right == 301.0f && top >= 232.0f && bottom <= 488.0f;
		EXPECT_TRUE(heading || pitch);
	}
	EXPECT_EQ(tape.size(), 4u);
}
