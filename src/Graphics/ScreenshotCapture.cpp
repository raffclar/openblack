/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScreenshotCapture.h"

#include <cstring>

#include <algorithm>
#include <iterator>
#include <system_error>
#include <utility>

#include <bgfx/bgfx.h>
#include <bimg/bimg.h>
#include <bx/file.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <spdlog/spdlog.h>

#include "Common/DebugDownload.h"
#include "Common/PlayerProfiles.h"
#include "GraphicsHandleBgfx.h"
#include "RendererDetail.h"
#include "ShaderManager.h"
#include "ShaderProgram.h"

namespace openblack::graphics
{

namespace
{
/// bgfx's note when it has no screen to read for a picture, before the picture's path and a full stop
constexpr std::string_view k_UncapturedNote = "Unable to capture screenshot ";
/// The first view after every pass: a copy asked for in it is made once the whole frame is drawn
constexpr auto k_CopyView = static_cast<bgfx::ViewId>(RenderPass::_count);
/// The view that copies the frame drawn aside into the window. It comes after the copy view by number, but it runs
/// before the debug windows (see Show).
constexpr auto k_ShowView = static_cast<bgfx::ViewId>(k_CopyView + 1);
constexpr uint32_t k_BytesPerPixel = 4;
} // namespace

std::vector<uint16_t> ShownViewOrder(uint16_t first, uint16_t show, uint16_t pointer)
{
	std::vector<uint16_t> order {pointer, show};
	for (uint16_t view = first; view < show; ++view)
	{
		if (view != pointer)
		{
			order.push_back(view);
		}
	}
	return order;
}

ScreenshotPlan PlanScreenshot(WindowBuffers buffers, bool minimised, bool canReadBack, glm::u16vec2 size)
{
	const bool screenHoldsFrame =
	    buffers == WindowBuffers::Kept || (buffers == WindowBuffers::DroppedWhenMinimised && !minimised);
	if (screenHoldsFrame)
	{
		return {.route = ScreenshotRoute::Screen, .why = {}};
	}
	// The reason that the window's buffers cannot be read, at the start of each refusal
	std::string_view cause = "the window is minimised, which leaves this renderer nothing to read";
	if (buffers == WindowBuffers::UncoveredOnly)
	{
		cause = "this renderer gives no pixels where other windows cover the window";
	}
	else if (buffers == WindowBuffers::ReleasedAfterPresent)
	{
		cause = "the browser releases the canvas texture after each frame";
	}
	if (!canReadBack)
	{
		return {.route = ScreenshotRoute::Refused,
		        .why = std::string(cause) + ", and it can't read back a frame drawn aside: restore the window"};
	}
	if (size.x == 0 || size.y == 0)
	{
		return {.route = ScreenshotRoute::Refused,
		        .why = std::string(cause) + ", and the window's size is unknown: restore the window"};
	}
	return {.route = ScreenshotRoute::Offscreen, .why = {}};
}

std::optional<std::string_view> UncapturedScreenshotPath(std::string_view note)
{
	if (!note.starts_with(k_UncapturedNote))
	{
		return std::nullopt;
	}
	note.remove_prefix(k_UncapturedNote.size());
	if (note.ends_with('.'))
	{
		note.remove_suffix(1);
	}
	if (note.empty())
	{
		return std::nullopt;
	}
	return note;
}

void ScreenshotFailures::Record(std::string path, std::string why)
{
	const std::scoped_lock lock(_mutex);
	_failures.insert_or_assign(std::move(path), std::move(why));
}

std::optional<std::string> ScreenshotFailures::Take(const std::string& path)
{
	const std::scoped_lock lock(_mutex);
	const auto found = _failures.find(path);
	if (found == _failures.end())
	{
		return std::nullopt;
	}
	auto why = std::move(found->second);
	_failures.erase(found);
	return why;
}

void ScreenPictures::Ask(std::string name, ScreenPicturer picturer)
{
	const std::scoped_lock lock(_mutex);
	_made.erase(name);
	_asked.insert_or_assign(std::move(name), std::move(picturer));
}

bool ScreenPictures::Make(const std::string& name, const ScreenView& screen)
{
	ScreenPicturer picturer;
	{
		const std::scoped_lock lock(_mutex);
		const auto found = _asked.find(name);
		if (found == _asked.end())
		{
			return false;
		}
		picturer = std::move(found->second);
		_asked.erase(found);
	}
	// Make the picture without the lock, so that the game thread does not wait for it
	auto picture = picturer ? picturer(screen) : std::vector<uint8_t> {};
	const std::scoped_lock lock(_mutex);
	_made.insert_or_assign(name, std::move(picture));
	return true;
}

std::optional<std::vector<uint8_t>> ScreenPictures::Take(const std::string& name)
{
	const std::scoped_lock lock(_mutex);
	const auto found = _made.find(name);
	if (found == _made.end())
	{
		return std::nullopt;
	}
	auto picture = std::move(found->second);
	_made.erase(found);
	return picture;
}

void ScreenPictures::Forget(const std::string& name)
{
	const std::scoped_lock lock(_mutex);
	_asked.erase(name);
	_made.erase(name);
}

void ScreenshotBatch::Hold(std::string path)
{
	const std::scoped_lock lock(_mutex);
	_held.push_back(std::move(path));
}

std::vector<std::string> ScreenshotBatch::Release()
{
	const std::scoped_lock lock(_mutex);
	return std::exchange(_held, {});
}

void ScreenshotBatch::Add(std::string path)
{
	const std::scoped_lock lock(_mutex);
	if (std::ranges::find(_frame, path) == _frame.end())
	{
		_frame.push_back(std::move(path));
	}
}

std::optional<std::string> ScreenshotBatch::Send()
{
	const std::scoped_lock lock(_mutex);
	if (_frame.empty())
	{
		return std::nullopt;
	}
	auto sent = _frame.front();
	auto& group = _sent[sent];
	group.insert(group.end(), std::make_move_iterator(_frame.begin()), std::make_move_iterator(_frame.end()));
	_frame.clear();
	return sent;
}

std::vector<std::string> ScreenshotBatch::Receive(const std::string& sent)
{
	const std::scoped_lock lock(_mutex);
	const auto found = _sent.find(sent);
	if (found == _sent.end())
	{
		return {sent};
	}
	auto group = std::move(found->second);
	_sent.erase(found);
	return group;
}

std::vector<uint8_t> RgbaToBgra(std::span<const uint8_t> rgba)
{
	std::vector<uint8_t> bgra(rgba.begin(), rgba.end());
	for (size_t i = 0; i + k_BytesPerPixel <= bgra.size(); i += k_BytesPerPixel)
	{
		std::swap(bgra[i], bgra[i + 2]);
	}
	return bgra;
}

std::string WriteScreenshotPng(const std::filesystem::path& path, uint32_t width, uint32_t height, uint32_t pitch,
                               std::span<const uint8_t> bgra, bool yflip)
{
	// The last row needs only the bytes of its pixels: Direct3D 12 gives no padding after it when a row of the window is
	// not a multiple of 256 bytes
	const uint64_t rowBytes = static_cast<uint64_t>(width) * k_BytesPerPixel;
	if (height == 0 || pitch < rowBytes || static_cast<uint64_t>(pitch) * (height - 1) + rowBytes > bgra.size())
	{
		return "the pixels don't fill a " + std::to_string(width) + "x" + std::to_string(height) + " picture";
	}
	auto partPath = path;
	partPath += ".part";
	bx::FileWriter writer;
	bx::Error err;
	if (!bx::open(&writer, partPath.string().c_str(), false, &err))
	{
		return {err.getMessage().getCPtr(), static_cast<size_t>(err.getMessage().getLength())};
	}
	// The picture is opaque whatever the frame left in its alpha
	std::vector<uint8_t> opaque(bgra.begin(), bgra.end());
	for (uint32_t y = 0; y < height; ++y)
	{
		for (uint32_t x = 0; x < width; ++x)
		{
			opaque[static_cast<size_t>(y) * pitch + x * k_BytesPerPixel + 3] = 0xFF;
		}
	}
	bimg::imageWritePng(&writer, width, height, pitch, opaque.data(), bimg::TextureFormat::BGRA8, yflip, &err);
	bx::close(&writer);
	if (!err.isOk())
	{
		return {err.getMessage().getCPtr(), static_cast<size_t>(err.getMessage().getLength())};
	}
	std::error_code renameError;
	std::filesystem::rename(partPath, path, renameError);
	if (renameError)
	{
		return renameError.message();
	}
	debug_download::Offer(path);
	return {};
}

OffscreenScreenshots::~OffscreenScreenshots()
{
	std::ranges::for_each(_captures, &OffscreenScreenshots::Release);
}

void OffscreenScreenshots::Begin(const std::filesystem::path& path, glm::u16vec2 size, bool shown)
{
	// The pictures of one frame are all of the frame that is drawn aside now
	if (_redirected && !_captures.empty())
	{
		_captures.back().paths.push_back(path);
		return;
	}
	const std::array textures = {
	    bgfx::createTexture2D(size.x, size.y, false, 1, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_RT),
	    bgfx::createTexture2D(size.x, size.y, false, 1, bgfx::TextureFormat::D24S8, BGFX_TEXTURE_RT_WRITE_ONLY),
	};
	const auto frameBuffer = bgfx::createFrameBuffer(static_cast<uint8_t>(textures.size()), textures.data(), true);
	const auto readBack = bgfx::createTexture2D(size.x, size.y, false, 1, bgfx::TextureFormat::BGRA8,
	                                            BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
	bgfx::setName(frameBuffer, "Screenshot");
	bgfx::setName(readBack, "Screenshot Read Back");

	for (const auto pass : k_ScreenPasses)
	{
		// A frame that the window shows keeps the debug windows in the window
		if (shown && PictureLeavesOut(pass))
		{
			continue;
		}
		bgfx::setViewFrameBuffer(static_cast<bgfx::ViewId>(pass), frameBuffer);
	}
	_redirected = true;
	_redirectedTo = fromBgfx(frameBuffer);
	if (shown)
	{
		_shownFrame = fromBgfx(textures[0]);
	}
	bgfx::TextureRegion to;
	to.init(readBack);
	bgfx::TextureRegion from;
	from.init(textures[0]);
	bgfx::blit(k_CopyView, to, from);

	Capture capture {
	    .paths = {path},
	    .size = size,
	    .frameBuffer = fromBgfx(frameBuffer),
	    .readBack = fromBgfx(readBack),
	    .pixels = std::vector<uint8_t>(static_cast<size_t>(size.x) * size.y * k_BytesPerPixel),
	    .readyAt = 0,
	};
	// The vector's buffer stays where it is while the capture moves about, so bgfx may write into it later
	bgfx::TextureRegion all;
	all.init(readBack);
	capture.readyAt = bgfx::read(all, capture.pixels.data());
	_captures.push_back(std::move(capture));
}

void OffscreenScreenshots::Show(const ShaderManager& shaders, glm::u16vec2 window)
{
	// The views after the glow keep their order. The copy of the frame comes after the pointer and before the rest.
	constexpr auto k_First = static_cast<bgfx::ViewId>(static_cast<uint8_t>(RenderPass::ScreenGlow) + 1);
	constexpr auto k_Count = static_cast<uint16_t>(k_ShowView - k_First + 1);
	const auto* copy = shaders.GetShader("ScreenCopy");
	if (!_shownFrame.has_value() || copy == nullptr || window.x == 0 || window.y == 0)
	{
		// The next frames without a picture have the pointer over the debug windows again
		if (std::exchange(_orderChanged, false))
		{
			bgfx::setViewOrder(k_First, k_Count, nullptr);
		}
		return;
	}
	static const auto k_Order = ShownViewOrder(k_First, k_ShowView, static_cast<bgfx::ViewId>(RenderPass::Cursor));
	bgfx::setViewOrder(k_First, k_Count, k_Order.data());
	_orderChanged = true;
	const auto viewId = k_ShowView;
	const glm::vec2 size(window);
	const auto projection =
	    bgfx::getCaps()->originBottomLeft ? glm::ortho(0.0f, size.x, 0.0f, size.y) : glm::ortho(0.0f, size.x, size.y, 0.0f);
	const glm::mat4 identity(1.0f);
	bgfx::setViewFrameBuffer(viewId, BGFX_INVALID_HANDLE);
	bgfx::setViewRect(viewId, 0, 0, window.x, window.y);
	bgfx::setViewMode(viewId, bgfx::ViewMode::Sequential);
	bgfx::setViewTransform(viewId, glm::value_ptr(identity), glm::value_ptr(projection));
	bgfx::setViewClear(viewId, BGFX_CLEAR_NONE);
	if (const auto sampler = copy->FindUniform("s_screenCopy"); sampler.has_value())
	{
		copy->SetTextureSampler(*sampler, 0, *_shownFrame);
	}
	const glm::vec4 u_screenCopy {size.x, size.y, 0.0f, 0.0f};
	copy->SetUniformValue("u_screenCopy", &u_screenCopy);
	detail::SubmitLandQuad(viewId, *copy, {0.0f, 0.0f}, size, {0.0f, 0.0f}, {1.0f, 1.0f},
	                       BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
}

void OffscreenScreenshots::FrameEnded(uint32_t frame, ScreenshotFailures& failures, ScreenPictures& pictures)
{
	if (_redirected)
	{
		for (const auto pass : k_ScreenPasses)
		{
			bgfx::setViewFrameBuffer(static_cast<bgfx::ViewId>(pass), BGFX_INVALID_HANDLE);
		}
		_redirected = false;
		_redirectedTo.reset();
		_shownFrame.reset();
	}
	std::erase_if(_captures, [frame, &failures, &pictures](Capture& capture) {
		if (frame < capture.readyAt)
		{
			return false;
		}
		const bool yflip = bgfx::getCaps()->originBottomLeft;
		for (const auto& path : capture.paths)
		{
			if (ScreenPictures::InMemory(path.string()))
			{
				pictures.Make(path.string(), {.width = capture.size.x,
				                              .height = capture.size.y,
				                              .pitch = capture.size.x * k_BytesPerPixel,
				                              .yflip = yflip,
				                              .bgra = capture.pixels});
				continue;
			}
			if (auto why = WriteScreenshotPng(path, capture.size.x, capture.size.y, capture.size.x * k_BytesPerPixel,
			                                  capture.pixels, yflip);
			    !why.empty())
			{
				SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "Failed to save the screenshot drawn aside at {}: {}",
				                    player_profiles::PathForLog(path), why);
				failures.Record(path.string(), "the picture drawn aside couldn't be written: " + why);
			}
			else
			{
				SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Screenshot drawn aside ({}x{}) saved at {}", capture.size.x,
				                   capture.size.y, player_profiles::PathForLog(path));
			}
		}
		Release(capture);
		return true;
	});
}

void OffscreenScreenshots::Release(const Capture& capture)
{
	bgfx::destroy(toBgfx(capture.frameBuffer));
	bgfx::destroy(toBgfx(capture.readBack));
}

} // namespace openblack::graphics
