/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <tuple>

#include <gtest/gtest.h>

#include "Graphics/LandTextureLoss.h"

using openblack::graphics::land_texture_loss::Watch;
using openblack::graphics::land_texture_loss::Window;

namespace
{
constexpr Window k_Shown {.size = {1280, 720}, .minimised = false};
constexpr Window k_Icon {.size = {1280, 720}, .minimised = true};
} // namespace

TEST(LandTextureLoss, TheStartLosesNothing)
{
	Watch watch;
	EXPECT_FALSE(watch.Lost(k_Shown));
	EXPECT_FALSE(watch.Lost(k_Shown));
}

TEST(LandTextureLoss, AWindowThatShowsAgainAfterItWasAnIconLosesThePictures)
{
	Watch watch;
	std::ignore = watch.Lost(k_Shown);
	// The loss counts when the land is drawn again, one time for each time that the window was an icon
	EXPECT_FALSE(watch.Lost(k_Icon));
	EXPECT_FALSE(watch.Lost(k_Icon));
	EXPECT_TRUE(watch.Lost(k_Shown));
	EXPECT_FALSE(watch.Lost(k_Shown));
	EXPECT_FALSE(watch.Lost(k_Icon));
	EXPECT_TRUE(watch.Lost(k_Shown));
}

TEST(LandTextureLoss, AWindowWithNoAreaIsAnIcon)
{
	Watch watch;
	std::ignore = watch.Lost(k_Shown);
	EXPECT_FALSE(watch.Lost(Window {.size = {0, 0}, .minimised = false}));
	// The window shows again at its old size: the pictures were lost all the same
	EXPECT_TRUE(watch.Lost(k_Shown));
}

TEST(LandTextureLoss, ANewDisplayModeLosesThePictures)
{
	Watch watch;
	std::ignore = watch.Lost(k_Shown);
	EXPECT_TRUE(watch.Lost(Window {.size = {1920, 1080}, .minimised = false}));
	EXPECT_FALSE(watch.Lost(Window {.size = {1920, 1080}, .minimised = false}));
	// An icon that shows again at a new size loses the pictures one time
	std::ignore = watch.Lost(k_Icon);
	EXPECT_TRUE(watch.Lost(k_Shown));
	EXPECT_FALSE(watch.Lost(k_Shown));
}
