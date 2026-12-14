/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "Graphics/ScreenshotCapture.h"
#include "Windowing/WindowState.h"

#include "../TestTempFolder.h"

using openblack::graphics::OffscreenScreenshots;
using openblack::graphics::PictureLeavesOut;
using openblack::graphics::PlanScreenshot;
using openblack::graphics::RenderPass;
using openblack::graphics::RgbaToBgra;
using openblack::graphics::ScreenPictures;
using openblack::graphics::ScreenshotBatch;
using openblack::graphics::ScreenshotFailures;
using openblack::graphics::ScreenshotRoute;
using openblack::graphics::ScreenView;
using openblack::graphics::ShownViewOrder;
using openblack::graphics::UncapturedScreenshotPath;
using openblack::graphics::WindowBuffers;
using openblack::graphics::WriteScreenshotPng;
using openblack::windowing::BackgroundDisplayMode;
using openblack::windowing::DisplayMode;
using openblack::windowing::WindowMinimised;

namespace
{
constexpr glm::u16vec2 k_WindowSize {1280, 1024};
} // namespace

// The screen is read as it is presented, unless the renderer keeps no screen while the window is minimised and it is
TEST(ScreenshotCapture, AMinimisedVulkanWindowIsDrawnAside)
{
	EXPECT_EQ(PlanScreenshot(WindowBuffers::DroppedWhenMinimised, false, true, k_WindowSize).route, ScreenshotRoute::Screen);
	EXPECT_EQ(PlanScreenshot(WindowBuffers::Kept, true, true, k_WindowSize).route, ScreenshotRoute::Screen);
	EXPECT_EQ(PlanScreenshot(WindowBuffers::Kept, true, false, k_WindowSize).route, ScreenshotRoute::Screen);
	EXPECT_EQ(PlanScreenshot(WindowBuffers::DroppedWhenMinimised, true, true, k_WindowSize).route, ScreenshotRoute::Offscreen);
}

// A renderer that gives no pixels where other windows cover the window (OpenGL) always draws the picture aside, as the
// game cannot know which parts of the window other windows cover
TEST(ScreenshotCapture, AnOpenGlWindowIsAlwaysDrawnAside)
{
	EXPECT_EQ(PlanScreenshot(WindowBuffers::UncoveredOnly, false, true, k_WindowSize).route, ScreenshotRoute::Offscreen);
	EXPECT_EQ(PlanScreenshot(WindowBuffers::UncoveredOnly, true, true, k_WindowSize).route, ScreenshotRoute::Offscreen);
	const auto noReadBack = PlanScreenshot(WindowBuffers::UncoveredOnly, false, false, k_WindowSize);
	EXPECT_EQ(noReadBack.route, ScreenshotRoute::Refused);
	EXPECT_NE(noReadBack.why.find("cover"), std::string::npos);
}

// The browser releases the canvas texture after each frame (WebGPU), thus the renderer always draws the picture aside
TEST(ScreenshotCapture, AWebGpuCanvasIsAlwaysDrawnAside)
{
	EXPECT_EQ(PlanScreenshot(WindowBuffers::ReleasedAfterPresent, false, true, k_WindowSize).route, ScreenshotRoute::Offscreen);
	EXPECT_EQ(PlanScreenshot(WindowBuffers::ReleasedAfterPresent, true, true, k_WindowSize).route, ScreenshotRoute::Offscreen);
	const auto noReadBack = PlanScreenshot(WindowBuffers::ReleasedAfterPresent, false, false, k_WindowSize);
	EXPECT_EQ(noReadBack.route, ScreenshotRoute::Refused);
	EXPECT_NE(noReadBack.why.find("canvas"), std::string::npos);
}

// A game launched minimised: SDL still says the window is shown, but the system says it is minimised and Vulkan has a
// screen of no size to read, so the picture is drawn aside rather than read from it
TEST(ScreenshotCapture, AWindowStartedMinimisedIsDrawnAside)
{
	EXPECT_TRUE(WindowMinimised(false, true));
	EXPECT_TRUE(WindowMinimised(true, false));
	EXPECT_TRUE(WindowMinimised(true, std::nullopt));
	EXPECT_FALSE(WindowMinimised(false, false));
	EXPECT_FALSE(WindowMinimised(false, std::nullopt));
	EXPECT_EQ(PlanScreenshot(WindowBuffers::DroppedWhenMinimised, WindowMinimised(false, true), true, k_WindowSize).route,
	          ScreenshotRoute::Offscreen);
	// Restored, the screen is read again
	EXPECT_EQ(PlanScreenshot(WindowBuffers::DroppedWhenMinimised, WindowMinimised(false, false), true, k_WindowSize).route,
	          ScreenshotRoute::Screen);
}

// Drawn aside or not at all: without reading back, or without a size, the picture is refused with why
TEST(ScreenshotCapture, APictureThatCantBeDrawnAsideIsRefusedWithWhy)
{
	const auto noReadBack = PlanScreenshot(WindowBuffers::DroppedWhenMinimised, true, false, k_WindowSize);
	EXPECT_EQ(noReadBack.route, ScreenshotRoute::Refused);
	EXPECT_NE(noReadBack.why.find("restore the window"), std::string::npos);
	const auto noSize = PlanScreenshot(WindowBuffers::DroppedWhenMinimised, true, true, glm::u16vec2(0, 1024));
	EXPECT_EQ(noSize.route, ScreenshotRoute::Refused);
	EXPECT_NE(noSize.why.find("size"), std::string::npos);
}

// bgfx's note that it had no screen to read names the picture, its full stop aside; other notes name none
TEST(ScreenshotCapture, BgfxsNoteOfAPictureItCouldntTakeNamesIt)
{
	EXPECT_EQ(UncapturedScreenshotPath("Unable to capture screenshot E:/shots/a.b/frame_12.png."), "E:/shots/a.b/frame_12.png");
	EXPECT_EQ(UncapturedScreenshotPath("Unable to capture screenshot shot.png"), "shot.png");
	EXPECT_FALSE(UncapturedScreenshotPath("Unable to capture screenshot .").has_value());
	EXPECT_FALSE(UncapturedScreenshotPath("vkQueuePresentKHR(...): result = VK_ERROR_OUT_OF_DATE_KHR").has_value());
}

// A failure is told once, for its own path only
TEST(ScreenshotCapture, AFailureIsToldOnce)
{
	ScreenshotFailures failures;
	failures.Record("a.png", "no screen");
	EXPECT_FALSE(failures.Take("b.png").has_value());
	EXPECT_EQ(failures.Take("a.png"), "no screen");
	EXPECT_FALSE(failures.Take("a.png").has_value());
}

// The pixels are written whole under the picture's name, nothing left aside; too few pixels are refused
TEST(ScreenshotCapture, PixelsAreWrittenWhole)
{
	const auto folder = openblack::test::UniqueTempPath("screenshot_capture");
	std::error_code error;
	std::filesystem::remove_all(folder, error);
	std::filesystem::create_directories(folder);
	const auto path = folder / "shot.png";
	constexpr uint32_t k_Width = 4;
	constexpr uint32_t k_Height = 2;
	const std::vector<uint8_t> pixels(k_Width * k_Height * 4, 0x40);

	EXPECT_EQ(WriteScreenshotPng(path, k_Width, k_Height, k_Width * 4, pixels, false), "");
	EXPECT_TRUE(std::filesystem::exists(path));
	EXPECT_GT(std::filesystem::file_size(path), 0u);
	auto part = path;
	part += ".part";
	EXPECT_FALSE(std::filesystem::exists(part));

	const auto shortOf = folder / "short.png";
	EXPECT_NE(WriteScreenshotPng(shortOf, k_Width, k_Height + 1, k_Width * 4, pixels, false), "");
	EXPECT_FALSE(std::filesystem::exists(shortOf));
	std::filesystem::remove_all(folder, error);
}

// Rows with padding after them, as Direct3D 12 gives them for a window whose rows are not a multiple of 256 bytes: the
// last row has no padding, and the picture is written
TEST(ScreenshotCapture, LastRowNeedsNoPadding)
{
	const auto folder = openblack::test::UniqueTempPath("screenshot_capture_pitch");
	std::error_code error;
	std::filesystem::remove_all(folder, error);
	std::filesystem::create_directories(folder);
	constexpr uint32_t k_Width = 3;
	constexpr uint32_t k_Height = 2;
	constexpr uint32_t k_Pitch = 16;
	const std::vector<uint8_t> pixels(k_Pitch * (k_Height - 1) + k_Width * 4, 0x40);

	const auto path = folder / "padded.png";
	EXPECT_EQ(WriteScreenshotPng(path, k_Width, k_Height, k_Pitch, pixels, false), "");
	EXPECT_TRUE(std::filesystem::exists(path));

	const auto shortOf = folder / "short.png";
	const std::span<const uint8_t> lessThanLastRow(pixels.data(), pixels.size() - 1);
	EXPECT_NE(WriteScreenshotPng(shortOf, k_Width, k_Height, k_Pitch, lessThanLastRow, false), "");
	EXPECT_FALSE(std::filesystem::exists(shortOf));
	std::filesystem::remove_all(folder, error);
}

// The renderer makes a picture from the frame that it reads, and the game takes the picture one time
TEST(ScreenshotCapture, APictureIsMadeFromTheFrameAndTakenOnce)
{
	ScreenPictures pictures;
	const std::string name = std::string(ScreenPictures::k_Prefix) + "test/1";
	const std::vector<uint8_t> frame {1, 2, 3, 4, 5, 6, 7, 8};
	const ScreenView view {.width = 2, .height = 1, .pitch = 8, .yflip = false, .bgra = frame};

	EXPECT_TRUE(ScreenPictures::InMemory(name));
	EXPECT_FALSE(pictures.Make(name, view));
	EXPECT_FALSE(pictures.Take(name).has_value());

	pictures.Ask(name, [](const ScreenView& screen) {
		return std::vector<uint8_t> {screen.bgra[2], static_cast<uint8_t>(screen.width)};
	});
	EXPECT_FALSE(pictures.Take(name).has_value());
	EXPECT_TRUE(pictures.Make(name, view));
	EXPECT_FALSE(pictures.Make(name, view));
	EXPECT_EQ(pictures.Take(name), (std::vector<uint8_t> {3, 2}));
	EXPECT_FALSE(pictures.Take(name).has_value());
}

// A picture that the renderer gives up is not made
TEST(ScreenshotCapture, AForgottenPictureIsNotMade)
{
	ScreenPictures pictures;
	const std::string name = std::string(ScreenPictures::k_Prefix) + "test/2";
	pictures.Ask(name, [](const ScreenView&) { return std::vector<uint8_t> {1}; });
	pictures.Forget(name);
	const std::vector<uint8_t> frame(4, 0);
	EXPECT_FALSE(pictures.Make(name, {.width = 1, .height = 1, .pitch = 4, .yflip = false, .bgra = frame}));
	EXPECT_FALSE(pictures.Take(name).has_value());
}

// A background window stays in a window, whatever display mode is asked for
TEST(ScreenshotCapture, ABackgroundWindowStaysInAWindow)
{
	EXPECT_EQ(BackgroundDisplayMode(DisplayMode::Fullscreen, true), DisplayMode::Windowed);
	EXPECT_EQ(BackgroundDisplayMode(DisplayMode::Borderless, true), DisplayMode::Windowed);
	EXPECT_EQ(BackgroundDisplayMode(DisplayMode::Fullscreen, false), DisplayMode::Fullscreen);
	EXPECT_EQ(BackgroundDisplayMode(DisplayMode::Windowed, false), DisplayMode::Windowed);
}

// A window in RGBA8 gives its pixels with red and blue in the other places: each pixel changes them back, and the
// green and alpha stay
TEST(ScreenshotCapture, RgbaPixelsBecomeBgra)
{
	const std::vector<uint8_t> rgba {1, 2, 3, 4, 10, 20, 30, 40};
	const std::vector<uint8_t> expected {3, 2, 1, 4, 30, 20, 10, 40};
	EXPECT_EQ(RgbaToBgra(rgba), expected);
	EXPECT_TRUE(RgbaToBgra({}).empty());
}

// Two pictures of one frame go to bgfx as one request, because bgfx ignores a second request in the same frame. The
// pixels of the request go to both pictures.
TEST(ScreenshotCapture, ThePicturesOfOneFrameShareOneRequest)
{
	ScreenshotBatch batch;
	EXPECT_FALSE(batch.Send().has_value());
	batch.Add("first.png");
	batch.Add("second.png");
	batch.Add("first.png");
	const auto sent = batch.Send();
	ASSERT_TRUE(sent.has_value());
	EXPECT_EQ(*sent, "first.png");
	EXPECT_FALSE(batch.Send().has_value());
	EXPECT_EQ(batch.Receive("first.png"), (std::vector<std::string> {"first.png", "second.png"}));
	// The group is given one time. A path that was not sent gets only its own pixels.
	EXPECT_EQ(batch.Receive("first.png"), (std::vector<std::string> {"first.png"}));
	EXPECT_EQ(batch.Receive("other.png"), (std::vector<std::string> {"other.png"}));
}

// The pictures of two frames go as two requests, each with its own pictures
TEST(ScreenshotCapture, EachFrameSendsItsOwnPictures)
{
	ScreenshotBatch batch;
	batch.Add("a.png");
	const auto first = batch.Send();
	batch.Add("b.png");
	batch.Add("c.png");
	const auto second = batch.Send();
	ASSERT_TRUE(first.has_value());
	ASSERT_TRUE(second.has_value());
	EXPECT_EQ(batch.Receive(*second), (std::vector<std::string> {"b.png", "c.png"}));
	EXPECT_EQ(batch.Receive(*first), (std::vector<std::string> {"a.png"}));
}

// A picture in memory waits until the game gives it a frame without the debug windows, and it goes one time
TEST(ScreenshotCapture, AHeldPictureWaitsForItsFrame)
{
	ScreenshotBatch batch;
	EXPECT_TRUE(batch.Release().empty());
	batch.Hold("creature/1");
	batch.Hold("creature/2");
	EXPECT_FALSE(batch.Send().has_value());
	EXPECT_EQ(batch.Release(), (std::vector<std::string> {"creature/1", "creature/2"}));
	EXPECT_TRUE(batch.Release().empty());
}

TEST(ScreenshotCapture, ThePictureLeavesOutTheDebugWindowsOnly)
{
	for (const auto pass : OffscreenScreenshots::k_ScreenPasses)
	{
		EXPECT_EQ(PictureLeavesOut(pass), pass == RenderPass::ImGui);
	}
	EXPECT_FALSE(PictureLeavesOut(RenderPass::Cursor));
	// The pointer over a debug window is not the game's, so no picture has it
	EXPECT_EQ(std::ranges::find(OffscreenScreenshots::k_ScreenPasses, RenderPass::DebugCursor),
	          OffscreenScreenshots::k_ScreenPasses.end());
}

TEST(ScreenshotCapture, TheLogoEffectPassesDrawIntoTheirOwnPicture)
{
	// The interface shows that picture, so the picture of the screen has it without these passes
	for (const auto pass : OffscreenScreenshots::k_ScreenPasses)
	{
		EXPECT_NE(pass, RenderPass::LogoEffect);
		EXPECT_NE(pass, RenderPass::LogoEffectOverlay);
	}
	EXPECT_NE(std::ranges::find(OffscreenScreenshots::k_ScreenPasses, RenderPass::Interface),
	          OffscreenScreenshots::k_ScreenPasses.end());
}

TEST(ScreenshotCapture, TheCopyIntoTheWindowComesAfterThePointerAndBeforeTheDebugWindows)
{
	// Views 11 to 14 and the copy view 15: the debug windows are view 11 and the pointer is view 12
	const auto order = ShownViewOrder(11, 15, 12);
	const std::vector<uint16_t> expected {12, 15, 11, 13, 14};
	EXPECT_EQ(order, expected);
}
