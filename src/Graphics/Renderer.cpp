/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The renderer is one of the locator's implementations
#define LOCATOR_IMPLEMENTATIONS 1

#include "Renderer.h"

#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <bgfx/bgfx.h>
#include <spdlog/spdlog.h>

#include "3D/ChimneySmoke.h"
#include "3D/DayNightClock.h"
#include "3D/HandMorph.h"
#include "3D/InfluenceCircle.h"
#include "3D/L3DAnim.h"
#include "3D/L3DMesh.h"
#include "3D/L3DSkinTexels.h"
#include "3D/L3DSubMesh.h"
#include "3D/LandBlock.h"
#include "3D/LandColourStamps.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandLightTable.h"
#include "3D/Lightning.h"
#include "3D/Mists.h"
#include "3D/OceanInterface.h"
#include "3D/SnowCover.h"
#include "3D/TempleInteriorInterface.h"
#include "3D/TempleMap.h"
#include "3D/WaterRings.h"
#include "BufferPages.h"
#include "Camera/Camera.h"
#include "Common/CrashHandler.h"
#include "Common/MainThreadQueue.h"
#include "Common/PlayerProfiles.h"
#include "Common/SideThread.h"
#include "Common/ThreadPriority.h"
#include "Common/UserData.h"
#include "Common/WorkerPools.h"
#include "Creature/CreatureHairLight.h"
#include "Creature/CreatureSpells.h"
#include "Creature/LeashOrders.h"
#include "ECS/BoatLaunchRules.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/VillageLight.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/FinishedBuildings.h"
#include "ECS/Registry.h"
#include "ECS/ScriptHighlightRules.h"
#include "ECS/Systems/CloudSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/UnderwaterBoundary.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "ECS/Systems/WaterRingSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Game.h"
#include "Graphics/Atmosphere.h"
#include "Graphics/DrawLoadBlock.h"
#include "Graphics/DrawWindow.h"
#include "Graphics/DrawnFrame.h"
#include "Graphics/FrameBuffer.h"
#include "Graphics/FrameUniforms.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/IndexBuffer.h"
#include "Graphics/InfluenceCurtains.h"
#include "Graphics/KeptPipelines.h"
#include "Graphics/LandFootprints.h"
#include "Graphics/LandShadowBake.h"
#include "Graphics/MemoryRefusal.h"
#include "Graphics/Mesh.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/PipelineCache.h"
#include "Graphics/Primitive.h"
#include "Graphics/QuadIndices.h"
#include "Graphics/RenderThread.h"
#include "Graphics/RendererDetail.h"
#include "Graphics/ScreenGlow.h"
#include "Graphics/ScreenGlowPass.h"
#include "Graphics/ScreenshotCapture.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/Underwater.h"
#include "Graphics/WarmUpViews.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/VortexRules.h"
#include "Profiler.h"
#include "Resources/Rereads.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Scenery/ObjectDrawList.h"
#include "Windowing/WindowingInterface.h"
#if defined(__EMSCRIPTEN__)
#include "Web/WebPlatform.h"
#endif
#include "entt/locator/locator.hpp"

using namespace openblack;
using namespace openblack::graphics;
using namespace openblack::ecs::systems;
using namespace openblack::graphics::detail;

namespace openblack
{

namespace
{
/// How many buffers the frames are drawn into in turn
constexpr uint8_t k_BackBuffers = 3;
} // namespace

bool Renderer::DrawsTemple() const noexcept
{
	// A draw before the fill of the frame reads the temple itself
	if (_drawnFrame == nullptr)
	{
		return Locator::temple::has_value() && Locator::temple::value().Active();
	}
	return _drawnFrame->templeActive;
}

RenderPass Renderer::TranslucentView(RenderPass scene) const
{
	// In the temple the scene's own pass draws everything in the order it comes
	if (DrawsTemple())
	{
		return scene;
	}
	// EXPERIMENT (not for merge): over the new water, what blends is drawn after the water
	if (scene == RenderPass::Main && BlendAfterWater())
	{
		return RenderPass::UnderwaterOver;
	}
	return TranslucentPassOf(scene);
}

bool Renderer::BlendAfterWater() const
{
	return _underwaterFrame.has_value() && _underwaterFrame->eye.w < 0.5f;
}

struct BgfxCallback: public bgfx::CallbackI
{
	constexpr static std::array<std::string_view, bgfx::Fatal::Count> k_CodeLookup = {
	    "DebugCheck",            //
	    "InvalidShader",         //
	    "UnableToInitialize",    //
	    "UnableToCreateTexture", //
	    "DeviceLost",            //
	};

	~BgfxCallback() override = default;

	void fatal(const char* filePath, uint16_t line, bgfx::Fatal::Enum code, const char* str) override
	{
		const auto* codeStr = k_CodeLookup.at(code).data();
		// After a lost device, bgfx makes the device again with all its resources at the start of the next frame
		if (graphics::device_restore::ContinuesAfter(code))
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "bgfx: {}:{}: {}: {}. The renderer makes the device again.", filePath,
			                    line, codeStr, str);
			return;
		}
		SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "bgfx: {}:{}: FATAL ({}): {}", filePath, line, codeStr, str);

#if SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_CRITICAL
		spdlog::get("graphics")
		    ->log(spdlog::source_loc {filePath, line, SPDLOG_FUNCTION}, spdlog::level::critical, "FATAL ({}): {}", codeStr,
		          str);
#endif

		// Must terminate, continuing will cause crash anyway. This can come from bgfx's render thread, where nothing
		// would catch an exception, so it is reported and the game exits from here.
		if (crash_handler::IsInstalled())
		{
			crash_handler::ReportFatal(crash_report::CrashKind::GraphicsFatal, str, filePath, line,
			                           std::string("bgfx ") + codeStr);
		}
		throw std::runtime_error(std::string("bgfx: ") + filePath + ":" + std::to_string(line) + ": FATAL (" + codeStr +
		                         "): " + str);
	}

	void traceVargs([[maybe_unused]] const char* filePath, [[maybe_unused]] uint16_t line, const char* format,
	                va_list argList) override
	{
		std::array<char, 0x2000> temp;
		std::vector<char> large;
		char* out = temp.data();
		// The first write uses the argument list, so a long text writes again from a copy of the list
		va_list again;
		va_copy(again, argList);
		int32_t len = vsnprintf(out, temp.size(), format, argList);
		if (len >= static_cast<int32_t>(temp.size()))
		{
			large.resize(static_cast<size_t>(len) + 1);
			out = large.data();
			len = vsnprintf(out, large.size(), format, again);
		}
		va_end(again);
		if (len > 0)
		{
			out[len] = '\0';
			if (len > 0 && out[len - 1] == '\n')
			{
				out[len - 1] = '\0';
			}
			// bgfx only says so in its notes when it had no screen to read for a picture, which is then never written
			if (const auto uncaptured = graphics::UncapturedScreenshotPath(out); uncaptured.has_value())
			{
				// Each picture of the frame shares the request, so each one fails
				for (auto& path : batch.Receive(std::string(*uncaptured)))
				{
					failures.Record(std::move(path),
					                "the renderer had no screen to read (a Vulkan window has none while it is minimised)");
				}
			}
			if (graphics::IsMemoryRefusal(out))
			{
				SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "{}", out);
				return;
			}
// TODO(bwrsandman): change level to trace
#if SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_DEBUG
			spdlog::get("graphics")->log(spdlog::source_loc {filePath, line, SPDLOG_FUNCTION}, spdlog::level::debug, out);
#endif
		}
		else
		{
#if SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_ERROR
			spdlog::get("graphics")
			    ->log(spdlog::source_loc {filePath, line, SPDLOG_FUNCTION}, spdlog::level::err,
			          "bgfx: failed to format message: {}", format);
#endif
		}
	}
	void profilerBegin([[maybe_unused]] const char* name, [[maybe_unused]] uint32_t abgr, [[maybe_unused]] const char* filePath,
	                   [[maybe_unused]] uint16_t line) override
	{
	}
	void profilerBeginLiteral([[maybe_unused]] const char* name, [[maybe_unused]] uint32_t abgr,
	                          [[maybe_unused]] const char* filePath, [[maybe_unused]] uint16_t line) override
	{
	}
	void profilerEnd() override {}
	/// The kept pipelines are there, and they are for the renderer that runs
	[[nodiscard]] bool UsesPipelines(uint64_t id) const
	{
		const auto running = started ? std::optional(bgfx::getRendererType()) : std::nullopt;
		return pipelines.has_value() && graphics::UsesKeptPipelines(pipelinesOf, running, id);
	}
	// The driver's compiled pipelines, kept between runs
	uint32_t cacheReadSize(uint64_t id) override
	{
		// The renderer asks for the cache once for each pipeline that it makes. The Vulkan renderer also asks one time for
		// all the kept pipelines, as number 0, when it starts.
		if (id != 0)
		{
			++pipelinesMade;
		}
		return UsesPipelines(id) ? pipelines->ReadSize(id) : 0;
	}
	bool cacheRead(uint64_t id, void* data, uint32_t size) override
	{
		return UsesPipelines(id) && pipelines->Read(id, std::span(static_cast<std::byte*>(data), size));
	}
	void cacheWrite(uint64_t id, const void* data, uint32_t size) override
	{
		if (UsesPipelines(id))
		{
			pipelines->Write(id, std::span(static_cast<const std::byte*>(data), size));
		}
	}
	// Saving a screenshot
	void screenShot(const char* filePath, uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format,
	                const void* data, uint32_t size, bool yflip) override
	{
		// The pictures are BGRA8. A renderer gives the pixels in the format of its window, which can be RGBA8.
		auto bgra = std::span(static_cast<const uint8_t*>(data), size);
		std::vector<uint8_t> swapped;
		if (format == bgfx::TextureFormat::RGBA8)
		{
			swapped = graphics::RgbaToBgra(bgra);
			bgra = swapped;
		}
		// Each picture that the frame asked for gets the same pixels
		const auto paths = batch.Receive(filePath);
		if (format != bgfx::TextureFormat::RGBA8 && format != bgfx::TextureFormat::BGRA8)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "Screenshot at {} is in a format that can't be written", filePath);
			for (const auto& path : paths)
			{
				failures.Record(path, "the window's pixels are in a format that can't be written");
			}
			return;
		}
		const graphics::ScreenView screen {.width = width, .height = height, .pitch = pitch, .yflip = yflip, .bgra = bgra};
		for (const auto& path : paths)
		{
			Give(path, screen);
		}
	}
	/// Makes the picture in memory, or writes the PNG file, at a path from the pixels of the window
	void Give(const std::string& filePath, const graphics::ScreenView& screen)
	{
		if (graphics::ScreenPictures::InMemory(filePath))
		{
			// Make the picture now from the pixels of bgfx, and do not copy the full frame
			pictures.Make(filePath, screen);
			return;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Taking a screenshot...");

		const auto path = std::filesystem::path(filePath);
		if (path.extension() != ".png")
		{
			SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "Not Implemented: {} screenshot ({}x{}) requested at {}",
			                   path.extension().string(), screen.width, screen.height, filePath);
			failures.Record(filePath, "only .png pictures can be written");
			return;
		}
		if (const auto why =
		        graphics::WriteScreenshotPng(path, screen.width, screen.height, screen.pitch, screen.bgra, screen.yflip);
		    !why.empty())
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "Failed to save Screenshot ({}x{}) at {}: {}", screen.width,
			                    screen.height, player_profiles::PathForLog(filePath), why);
			failures.Record(filePath, "couldn't be written: " + why);
			return;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Screenshot ({}x{}) saved at {}", screen.width, screen.height,
		                   player_profiles::PathForLog(filePath));
	}
	// Saving a video
	void captureBegin(uint32_t width, uint32_t height, [[maybe_unused]] uint32_t pitch,
	                  [[maybe_unused]] bgfx::TextureFormat::Enum format, [[maybe_unused]] bool yflip) override
	{
		SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "Not Implemented: Video Capture Begin ({}x{}) requested", width, height);
	}
	void captureEnd() override { SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "Not Implemented: Video Capture End requested"); }
	void captureFrame([[maybe_unused]] const void* data, [[maybe_unused]] uint32_t size) override
	{
		SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "Not Implemented: Video Capture Frame requested");
	}

	/// The pictures bgfx gave up or couldn't write, told from its render thread
	graphics::ScreenshotFailures failures;
	/// The pictures that the game asked for in memory
	graphics::ScreenPictures pictures;
	/// The pictures of the window for each frame, read with one request
	graphics::ScreenshotBatch batch;
	/// The pipelines that the renderer made since it started, counted on its render thread
	std::atomic<uint32_t> pipelinesMade {0};
	/// The driver's compiled pipelines on disk. Only the Vulkan and Direct3D 12 renderers keep them, and only when the
	/// system gives a user folder.
	std::optional<graphics::PipelineCache> pipelines;
	/// The renderer that the kept pipelines are for
	bgfx::RendererType::Enum pipelinesOf {bgfx::RendererType::Noop};
	/// The start is complete, thus bgfx gives the renderer that runs
	std::atomic<bool> started {false};
};

} // namespace openblack

std::unique_ptr<RendererInterface> RendererInterface::Create(GraphicsBackend backend, bool vsync) noexcept
{
	bgfx::Init init {};
	switch (backend)
	{
	case GraphicsBackend::Noop:
		init.type = bgfx::RendererType::Noop;
		break;
	case GraphicsBackend::Direct3D12:
		init.type = bgfx::RendererType::Direct3D12;
		break;
	case GraphicsBackend::Metal:
		init.type = bgfx::RendererType::Metal;
		break;
	case GraphicsBackend::Vulkan:
		init.type = bgfx::RendererType::Vulkan;
		break;
	case GraphicsBackend::OpenGLES:
		init.type = bgfx::RendererType::OpenGLES;
		break;
	case GraphicsBackend::WebGPU:
		init.type = bgfx::RendererType::WebGPU;
		break;
	case GraphicsBackend::Direct3D11:
		init.type = bgfx::RendererType::Direct3D11;
		break;
	case GraphicsBackend::OpenGL:
		init.type = bgfx::RendererType::OpenGL;
		break;
	default:
		SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "Got impossible graphics backend.");
		return nullptr;
	}

	// Get render area size
	glm::uvec2 drawableSize;
	if (backend != GraphicsBackend::Noop)
	{
		const auto& window = Locator::windowing::value();

		drawableSize = static_cast<glm::uvec2>(window.GetSize());
		init.swapChain.width = static_cast<uint32_t>(drawableSize.x);
		init.swapChain.height = static_cast<uint32_t>(drawableSize.y);

		// Get Native Handles from SDL window
		const auto handles = window.GetNativeHandles();
		init.swapChain.nwh = handles.nativeWindow;
		init.swapChain.ndt = handles.nativeDisplay;
	}

	uint32_t bgfxReset = BGFX_RESET_NONE;
	auto bgfxCallback = std::make_unique<BgfxCallback>();
	bgfxCallback->pipelinesOf = init.type;
	// The Vulkan renderer gives back one cache for all its pipelines, the Direct3D 12 renderer one cache for each
	if (const auto folder = user_data::Folder(); folder.has_value())
	{
		if (backend == GraphicsBackend::Vulkan)
		{
			bgfxCallback->pipelines.emplace(*folder / "cache" / "vulkan_pipelines.bin", graphics::PipelineCache::Kind::Shared);
		}
		else if (backend == GraphicsBackend::Direct3D12)
		{
			bgfxCallback->pipelines.emplace(*folder / "cache" / "d3d12_pipelines.bin",
			                                graphics::PipelineCache::Kind::PerPipeline);
		}
	}
	if (vsync)
	{
		bgfxReset |= BGFX_RESET_VSYNC;
	}
	init.reset = bgfxReset;
	// The window's colours are 8-bit RGBA, the format that the screenshots and the other readers of the window expect
	init.swapChain.formatColor = bgfx::TextureFormat::RGBA8;
	// Three buffers to draw into: with two, a frame waits for the one on screen to be let go of, a whole refresh or two
	// whenever the window is composited, as Direct3D 12 windows often are
	init.swapChain.numBackBuffers = k_BackBuffers;
	init.callback = dynamic_cast<bgfx::CallbackI*>(bgfxCallback.get());

	std::unique_ptr<graphics::RenderThread> renderThread;
#if defined(__EMSCRIPTEN__)
	// In the browser, only the thread that owns the canvas can draw into it. The web platform gives the canvas to a
	// render thread of its own, which then draws the frames of bgfx while this thread prepares the next frame. When that
	// thread does not start, a call to renderFrame before init makes bgfx draw on this thread.
	if (!web::StartRenderThread())
	{
		bgfx::renderFrame();
	}
#elif defined(_WIN32)
	// On Windows, the game owns the render thread of bgfx and gives it the level of the game thread. When other programs
	// load the machine, the system then does not stop the render thread for many milliseconds while the game thread
	// waits for it.
	// bgfx keeps the first thread that draws its frames until the process ends. Thus a new thread cannot draw when bgfx
	// starts again. The renderer with no device draws nothing, and some processes, such as the tests, start it many
	// times. Thus that renderer uses the thread that bgfx makes.
	if (backend != GraphicsBackend::Noop)
	{
		renderThread = graphics::RenderThread::ForBgfx(thread_priority::k_GameThreadLevel);
	}
#endif
	if (!bgfx::init(init))
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "Failed to initialize bgfx.");
		return nullptr;
	}
	if (backend != GraphicsBackend::Noop && bgfx::getRendererType() == bgfx::RendererType::Noop)
	{
		// When all renderers fail, bgfx takes the one that draws nothing. The player would see an empty window.
		SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "No renderer started.");
		bgfx::shutdown();
		return nullptr;
	}
	bgfxCallback->started = true;
	if (bgfx::getRendererType() != init.type)
	{
		// bgfx tries the next renderer when the renderer that the game asks for does not start. In a web browser with no
		// WebGPU device, this is WebGL 2.
		SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "The {} renderer did not start. The game draws with {}.",
		                   bgfx::getRendererName(init.type), bgfx::getRendererName(bgfx::getRendererType()));
	}
	else
	{
		SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "The game draws with {}, the renderer that it asked for.",
		                   bgfx::getRendererName(init.type));
	}

	const bgfx::Caps* caps = bgfx::getCaps();
	if (caps->limits.maxTextureLayers < 9)
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "Graphics device must support texture layers.");
		return nullptr;
	}

	return std::make_unique<Renderer>(bgfxReset, std::move(bgfxCallback), std::move(renderThread));
}

Renderer::Renderer(uint32_t bgfxReset, std::unique_ptr<BgfxCallback>&& bgfxCallback,
                   std::unique_ptr<RenderThread>&& renderThread) noexcept
    : _shaderManager(std::make_unique<ShaderManager>())
    , _bgfxCallback(std::move(bgfxCallback))
    , _renderThread(std::move(renderThread))
    , _bgfxReset(bgfxReset)
    , _offscreenShots(std::make_unique<OffscreenScreenshots>())
    , _screenGlow(std::make_unique<ScreenGlowPass>())
    , _workers(MakeWorkerPool())
{
	_shaderManager->LoadShaders();
	// A frame that ends while the encode thread encodes, such as a frame of a load, first waits for the end of that
	// encode
	bgfx::setBeforeFrame([](void* renderer) { static_cast<Renderer*>(renderer)->JoinEncodeThread(); }, this);
	// The shaders read the land's extent with one value for all the draws of a frame
	_islandExtentUniform = fromBgfx(bgfx::createUniform("u_islandExtent", bgfx::UniformFreq::Frame, bgfx::UniformType::Vec4));
	// Each program's mesh uniforms are found now, so that the threads that encode draws only read them
	_shaderManager->ForEachProgram([this](const ShaderProgram& program) { static_cast<void>(MeshUniformsOf(program)); });
	_groundShadowScratch.resize(_workers->GetLaneCount());
	_plane = Primitive::CreatePlane();
	_morphStreamLayouts = std::make_unique<MorphStreamLayouts>();
	{
		constexpr uint32_t k_White = 0xFFFFFFFF;
		_whiteTexture = fromBgfx(bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE,
		                                               bgfx::copy(&k_White, sizeof(k_White))));
		bgfx::setName(toBgfx(*_whiteTexture), "White");
		// The renderer gives the white texel again after a restore of the device, thus the device keeps no copy
		bgfx::setDeviceRestoreByApplication(toBgfx(*_whiteTexture));
	}
	_readBackTexture =
	    fromBgfx(bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_READ_BACK | BGFX_SAMPLER_NONE,
	                                   bgfx::copy(_readBackTexel.data(), static_cast<uint32_t>(_readBackTexel.size()))));
	bgfx::setName(toBgfx(*_readBackTexture), "Read Back");
	// Only the reads of the texture are of use, not its texel, thus the device keeps no copy
	bgfx::setDeviceRestoreByApplication(toBgfx(*_readBackTexture));
	// The moving shadows' data, grown as more are cast
	_groundShadowData = std::make_unique<Texture2D>("Ground Shadow Data");
	_groundShadowData->Create(k_GroundShadowDataWidth, 1, 1, TextureFormat::RGBA32F, Wrapping::ClampEdge, Filter::Nearest,
	                          nullptr);
	// The ground shadow pass fills the texture before its draws, thus the device keeps no copy after a restore
	_groundShadowData->SetTexelsGivenAgain();

	// give debug names to views
	// TODO (#749) use std::views::enumerate
	for (bgfx::ViewId i = 0; const auto& name : k_RenderPassNames)
	{
		bgfx::setViewName(i, name.data());
		++i;
	}
}

Renderer::~Renderer() noexcept
{
	// An encode on the encode thread reads the renderer until it ends. The game is gone, thus the frame of the encode does
	// not go to the graphics.
	WaitForDrawBeside();
	bgfx::setBeforeFrame(nullptr, nullptr);
	_encodeThread.reset();
	_offscreenShots.reset();
	_screenGlow.reset();
	_creatureSkins.clear();
	_roomCreatureSkins.clear();
	_drawnCreatureSkins.clear();
	_spareCreatureSkins.clear();
	_posedBoneTexture.reset();
	_handSkins.clear();
	_handSkinTextures.clear();
	_particleLightMaps.clear();
	_glowShells.clear();
	_snowDepth.reset();
	_paintedSnowTexture.reset();
	_landCorners.reset();
	_coarseEdges = {};
	_plane.reset();
	_morphStreamLayouts.reset();
	_groundShadowData.reset();
	_objectShadowFrameBuffer.reset();
	_landShadowBake.reset();
	_landFootprints.reset();
	_groundBlobQuads.reset();
	_footprintQuads.reset();
	_ribbonQuads.reset();
	_influenceCurtains.reset();
	_templeMapFrameBuffer.reset();
	_templeMapHalfFrameBuffer.reset();
	if (_landLightTexture)
	{
		bgfx::destroy(toBgfx(*_landLightTexture));
	}
	ReleaseLightOfFrameBefore();
	ReleaseLakes();
	if (_iconsTexture)
	{
		bgfx::destroy(toBgfx(*_iconsTexture));
	}
	if (_whiteTexture)
	{
		bgfx::destroy(toBgfx(*_whiteTexture));
	}
	if (_readBackTexture)
	{
		bgfx::destroy(toBgfx(*_readBackTexture));
	}
	for (auto& texture : _landLuminosity)
	{
		texture.reset();
	}
	_landColourFrameBuffer.reset();
	_hairLightKept.reset();
	_worldBodyColoursKept.reset();
	_skyDomeFrameBuffer.reset();
	_skyDither.reset();
	if (_lightningGlowTexture)
	{
		bgfx::destroy(toBgfx(*_lightningGlowTexture));
	}
	if (_warmUpInstances.has_value())
	{
		bgfx::destroy(toBgfx(*_warmUpInstances));
	}
	if (_interfaceCreatureInstances.has_value())
	{
		bgfx::destroy(toBgfx(*_interfaceCreatureInstances));
	}
	if (_menuCreatureInstance.has_value())
	{
		bgfx::destroy(toBgfx(*_menuCreatureInstance));
	}
	if (_filmCreatureInstance.has_value())
	{
		bgfx::destroy(toBgfx(*_filmCreatureInstance));
	}
	for (auto& query : _glareQueries)
	{
		if (bgfx::isValid(query))
		{
			bgfx::destroy(query);
			query = BGFX_INVALID_HANDLE;
		}
	}
	if (_islandExtentUniform.has_value())
	{
		bgfx::destroy(toBgfx(*_islandExtentUniform));
	}
	_underwater.reset();
	_wakeField.reset();
	_streamView.reset();
	_clouds.reset();
	_sunShadows.reset();
	_fog.reset();
	_atmosphere.reset();
	_lightProbes.reset();
	_shaderManager.reset();
	bgfx::frame();
	bgfx::shutdown();
	// The render thread ends after the renderer stopped
	_renderThread.reset();
#if defined(__EMSCRIPTEN__)
	web::WaitForRenderThreadStop();
#endif
}

glm::vec2 openblack::graphics::detail::SceneTarget(const FrameBuffer* frameBuffer)
{
	if (frameBuffer != nullptr)
	{
		uint16_t width = 0;
		uint16_t height = 0;
		frameBuffer->GetSize(width, height);
		return {width, height};
	}
	return Locator::windowing::has_value() ? glm::vec2(Locator::windowing::value().GetSize()) : glm::vec2(0.0f);
}

namespace
{
/// The rectangles of a scene's views over the whole of a target `resolution` pixels big: its sky's, its own, what is
/// drawn over it and what blends in it
void SetSceneViewRects(RenderPass viewId, glm::u16vec2 resolution) noexcept
{
	const auto setRect = [resolution](RenderPass pass) {
		bgfx::setViewRect(static_cast<bgfx::ViewId>(pass), 0, 0, resolution.x, resolution.y);
	};
	setRect(SkyPassOf(viewId));
	if (HasSkyPass(viewId))
	{
		setRect(viewId);
	}
	if (const auto landId = LandPassOf(viewId); landId != viewId)
	{
		setRect(landId);
	}
	if (viewId == RenderPass::Main)
	{
		setRect(RenderPass::Advisors);
	}
	if (IsMirrorScene(viewId))
	{
		setRect(MirroredPassOf(viewId));
	}
	if (viewId == RenderPass::Reflection)
	{
		setRect(RenderPass::UnderSea);
	}
	if (const auto translucentId = TranslucentPassOf(viewId); translucentId != viewId)
	{
		setRect(translucentId);
	}
}
} // namespace

void Renderer::ConfigureView(graphics::RenderPass viewId, glm::u16vec2 resolution, uint32_t clearColor) const noexcept
{
	if (viewId == RenderPass::Main)
	{
		_mainClearColour = clearColor;
	}
	// A scene with a sky of its own is cleared by its sky's pass, which comes first, and drawn over it
	bgfx::setViewClear(static_cast<bgfx::ViewId>(SkyPassOf(viewId)), BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, clearColor, 0.0f, 0);
	if (HasSkyPass(viewId))
	{
		bgfx::setViewClear(static_cast<bgfx::ViewId>(viewId), BGFX_CLEAR_NONE);
	}
	// Its land is drawn over the sky and the sea, before the rest of the scene
	if (const auto landId = LandPassOf(viewId); landId != viewId)
	{
		bgfx::setViewClear(static_cast<bgfx::ViewId>(landId), BGFX_CLEAR_NONE);
	}
	// The advisors near the screen are drawn over the main view, its depth cleared
	if (viewId == RenderPass::Main)
	{
		bgfx::setViewClear(static_cast<bgfx::ViewId>(RenderPass::Advisors), BGFX_CLEAR_DEPTH, 0, 0.0f, 0);
	}
	// The hand and the creature that the game mirrors are drawn over the mirrored world with its depth cleared, as the
	// game draws its mirrored land without depth. What is under the sea's surface is then drawn over it all.
	if (IsMirrorScene(viewId))
	{
		bgfx::setViewClear(static_cast<bgfx::ViewId>(MirroredPassOf(viewId)), BGFX_CLEAR_DEPTH, 0, 0.0f, 0);
	}
	if (viewId == RenderPass::Reflection)
	{
		bgfx::setViewClear(static_cast<bgfx::ViewId>(RenderPass::UnderSea), BGFX_CLEAR_NONE);
	}
	// And what blends in it is drawn over it after
	if (const auto translucentId = TranslucentPassOf(viewId); translucentId != viewId)
	{
		bgfx::setViewClear(static_cast<bgfx::ViewId>(translucentId), BGFX_CLEAR_NONE);
	}
	SetSceneViewRects(viewId, resolution);
}

void Renderer::FollowWindow(glm::ivec2 size, bool minimised) noexcept
{
	if (_landTextureLoss.Lost({.size = size, .minimised = minimised}))
	{
		_landTexturesLost = true;
	}
}

void Renderer::Reset(glm::u16vec2 resolution) const noexcept
{
	// The other values of the window's buffers stay as bgfx::init set them
	bgfx::SwapChain swapChain;
	swapChain.width = resolution.x;
	swapChain.height = resolution.y;
	bgfx::reset(_bgfxReset, &swapChain);
	// The scene and its mirror in the sea cover the window, each keeping how it is cleared
	SetSceneViewRects(RenderPass::Main, resolution);
	SetSceneViewRects(RenderPass::Reflection, resolution);
}

graphics::ShaderManager* Renderer::GetShaderManager() const noexcept
{
	return _shaderManager.get();
}

bool Renderer::WarmUpScene(DrawnFrame& frame, const DrawSceneDesc& drawDesc, uint32_t part) const noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::WarmUpScene");
	// The draws into the window keep to one pixel. The renderer makes a pipeline for each draw that has pixels.
	for (const auto view : warm_up::k_WindowSceneViews)
	{
		bgfx::setViewScissor(static_cast<bgfx::ViewId>(view), 0, 0, 1, 1);
	}
	if (!_warmUpInstances.has_value())
	{
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_warmUpInstances = fromBgfx(bgfx::createDynamicVertexBuffer(1, layout));
		// Each warm-up gives the instance, thus the device keeps no copy after a restore
		bgfx::setDeviceRestoreByApplication(toBgfx(*_warmUpInstances));
	}
	const RenderContext::ObjectInstance hidden {.model = glm::mat4(0.0f), .look = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
	bgfx::update(toBgfx(*_warmUpInstances), 0, bgfx::copy(&hidden, sizeof(hidden)));
	// Under Vulkan, one frame with all the draws can use all of the descriptor sets, so each part does some of them
	constexpr auto k_PartedViews = [] {
		std::array<uint16_t, warm_up::k_PartedViews.size()> views {};
		std::ranges::transform(warm_up::k_PartedViews, views.begin(),
		                       [](RenderPass view) { return static_cast<uint16_t>(view); });
		return views;
	}();
	const auto window = WarmUpPartWindow(part, warm_up::k_DrawsPerPart);
	const bool parted = _shaderManager->OpenDrawWindow(window.first, window.count, k_PartedViews);
	_warmingUp = true;
	FillDrawnEffects(frame, drawDesc);
	DrawScene(drawDesc);
	_warmingUp = false;
	_warmUpInFrame = true;
	const auto draws = _shaderManager->CloseDrawWindow();
	return parted && draws.has_value() && part + 1 < warm_up::k_MaxParts &&
	       WarmUpPartsLeft(part, *draws, warm_up::k_DrawsPerPart);
}

void Renderer::FillDrawnEffects(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::FillDrawnEffects");
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::DrawnEffectsFill);
	auto& effects = frame.effects;
	_drawnFrame = &frame;
	// The draw loads no resource, thus the fill loads each resource that is not loaded yet. After the load of the world,
	// only the held resources are not loaded, thus this loads nothing.
	if (!_warmingUp)
	{
		auto& resources = Locator::resources::value();
		if (resources.PendingCount() > resources.HeldCount())
		{
			const auto loaded = resources.LoadPending();
			SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "The fill loaded {} resources before the draw", loaded);
		}
	}
	// The mesh of the lakes follows the lakes of the land. The fill makes it, thus the draw does not read the cells.
	_lakesReady =
	    drawDesc.drawWater && drawDesc.drawIsland && !_warmingUp && frame.sea.reflection != nullptr && PrepareLakeMesh();
	// The fill takes the land's requests for paints of the coarse textures. The draw paints them.
	if (Locator::terrainSystem::has_value())
	{
		const auto taken = Locator::terrainSystem::value().TakeCoarseRepaints();
		_coarseEdges.repaintNewLand = _coarseEdges.repaintNewLand || taken.newLand;
		_coarseEdges.repaintBlocks.insert(_coarseEdges.repaintBlocks.end(), taken.blocks.begin(), taken.blocks.end());
	}
	// The light of the models and the glow of the hand, which the passes read
	frame.modelLight = GetModelLight();
	CollectHands(frame);
	CollectSunGlare(frame, drawDesc);
	// The fill only reads the world. Thus side threads find the changed footprints and test the casters of the shadows
	// while the fill continues, and the end of the fill takes the results.
	if (drawDesc.drawIsland)
	{
		if (!_landFootprints)
		{
			_landFootprints = std::make_unique<LandFootprints>();
		}
		_landFootprints->StartSearch();
		if (drawDesc.drawEntities)
		{
			if (!_landShadowBake)
			{
				_landShadowBake = std::make_unique<LandShadowBake>();
			}
			_landShadowBake->StartWatchedTest();
		}
	}
	SelectDrawnCreatures(drawDesc);
	// A warm-up gives no creature a skin texture: each creature gets them in its first frame
	if (!_warmingUp)
	{
		PlanCreatureHairLight(drawDesc);
		auto skinUpload = Locator::profiler::value().BeginScoped(Profiler::Stage::CreatureSkinUpload);
		UploadCreatureSkins(drawDesc.entities, _creatureSkins);
		// The copy of the creature in the temple's creature room has a skin of its own
		if (Locator::temple::has_value())
		{
			UploadCreatureSkins(Locator::temple::value().GetRooms(), _roomCreatureSkins);
		}
		// The creature of the tattoo menu and the copy of the falling spell film are things of the drawn registry
		if (Locator::drawnRegistry::has_value())
		{
			UploadCreatureSkins(Locator::drawnRegistry::value(), _drawnCreatureSkins);
		}
	}
	UploadHandSkins();
	UploadPosedBones(drawDesc);
	// What the creatures' pass reads of the creatures, with the copies of their bones that the texture holds
	CollectDrawnCreatures(frame, drawDesc);
	// The workers make the moving shadows on the land while the passes below draw
	StartGroundShadows(drawDesc);
	{
		const auto& textures = Locator::resources::value().GetTextures();
		_snowTexture = textures.Find(snow_cover::k_TextureId.value());
		_snowAlphaTexture = textures.Find(snow_cover::k_AlphaTextureId.value());
	}
	CollectSnowCover();
	// The light maps and shadows of the frame that ended stamp the land in this frame
	_landStamps.swap(effects.particles.lightStamps);
	// The land's light of the frame that ended, before this frame makes its own
	KeepLightOfFrameBefore();
	DrawLandLuminosityPass(drawDesc);
	// The things that read the land's luminosity of this frame before the particle effects draw
	if (drawDesc.landShaded)
	{
		drawDesc.landShaded();
	}
	// What the particle effects draw, once for the land's colours and every pass
	CollectParticles(effects);
	effects.highlightPulseShare = Locator::scriptHighlightSystem::has_value()
	                                  ? std::optional(ecs::script_highlights::PulseShare(
	                                        Locator::scriptHighlightSystem::value().GetPulse(), frame.clock.turnFraction))
	                                  : std::nullopt;
	CollectGestureHints(effects, drawDesc);
	CollectShellMeshes(effects, drawDesc.entities);
	CollectWordsAndAdvisors(effects, drawDesc);
	// The places of the things of the land's draw list, which the draws of the listed things take their order from
	if (Locator::objectDrawListSystem::has_value())
	{
		effects.listPlaces.Fill(Locator::objectDrawListSystem::value().GetList());
	}
	else
	{
		effects.listPlaces.Clear();
	}
	// What the other effects draw, from the world as the frame shows it
	CollectGroundBlobs(effects, drawDesc);
	CollectCreatureFootprints(effects, drawDesc);
	CollectLeashes(effects, drawDesc);
	CollectTempleLooks(effects, drawDesc);
	CollectSprites(frame, drawDesc);
	CollectWeatherAndWater(effects, frame.clock.turnFraction);
	// The rain makes its splashes when the fill takes its blocks. The rings of the frame are copied before, thus the new
	// rings show in the next frame.
	CollectRainAndSnow(effects, drawDesc);
	CollectMistsAndSmoke(effects, drawDesc);
	CollectFish(effects, drawDesc);
	CollectSeeds(effects, drawDesc);
	CollectLightColumns(effects, drawDesc);
	CollectKnockReadout(effects, drawDesc);
	// The detail of each land block in this frame, from the draw list's test of the blocks
	UpdateLandDetail(drawDesc);
	// The shadows of the things bake into the land, and the footprints paint the blocks' textures, from the world as the
	// frame shows it. The side threads that started above have had the time of the rest of the fill. The graphics device
	// changes the textures before it does the draws of the frame, thus each pass of the frame shows them.
	if (drawDesc.drawIsland)
	{
		// The game paints the land under a building when its building ends. When more buildings ended than the registry
		// kept, each block paints again all of its texture that keeps an old picture.
		auto built = ecs::finished_buildings::Take(Locator::entitiesRegistry::value());
		// The game loses the pictures of all the blocks when the window becomes an icon or the display mode changes. Each
		// block then paints again all of its texture, its snow too.
		const bool texturesLost = std::exchange(_landTexturesLost, false);
		const bool allBlocks = texturesLost || !built.has_value();
		if (!built.has_value())
		{
			built.emplace();
		}
		if (drawDesc.drawEntities)
		{
			if (_landShadowBake)
			{
				_landShadowBake->Built(*built);
			}
			BakeLandShadows(drawDesc.drawVegetation);
		}
		_landFootprints->Built(*built);
		auto footprints = Locator::profiler::value().BeginScoped(Profiler::Stage::FootprintPass);
		// The game paints the footprints, the snow and the baked shadows of a block in one paint. Thus a paint of a block
		// for one of them also shows the others as they are now: each one paints again the blocks that keep an old picture.
		std::vector<glm::ivec2> snowPainted;
		for (uint16_t block = 0; _snowPaintRequests.any() && block < snow_cover::k_Blocks; ++block)
		{
			if (_snowPaintRequests.test(block))
			{
				snowPainted.emplace_back(block % snow_cover::k_BlocksPerSide, block / snow_cover::k_BlocksPerSide);
			}
		}
		if (allBlocks && drawDesc.frame->land.island != nullptr)
		{
			snowPainted.clear();
			for (const auto& block : drawDesc.frame->land.island->GetBlocks())
			{
				snowPainted.push_back(block.GetBlockPosition());
				if (_snowShown)
				{
					_snowPaintRequests.set(snow_cover::BlockIndex(block.GetBlockPosition()));
				}
			}
		}
		// A block whose texture lost its slot in the video memory paints all of its texture again at its next draw. With
		// the most video memory that the game uses by default, the blocks do not fill the slots.
		for (const auto& at : TakeLandBlockSlots(drawDesc, frame.clock.elapsed, texturesLost))
		{
			snowPainted.push_back(at);
			if (_snowShown)
			{
				_snowPaintRequests.set(snow_cover::BlockIndex(at));
			}
		}
		const bool bakes = drawDesc.drawEntities && _landShadowBake;
		_landFootprints->PaintedElsewhere(snowPainted);
		if (bakes)
		{
			_landFootprints->PaintedElsewhere(_landShadowBake->TakePaintedBlocks());
		}
		_landFootprints->Update();
		const auto footprintsPainted = _landFootprints->TakePaintedBlocks();
		if (bakes)
		{
			_landShadowBake->PaintedElsewhere(snowPainted);
			_landShadowBake->PaintedElsewhere(footprintsPainted);
		}
	}
	_effectsFilled = true;
}

void Renderer::CollectWeatherAndWater(DrawnEffects& effects, float turnFraction) const
{
	effects.ambientWind =
	    Locator::weatherSystem::has_value() ? Locator::weatherSystem::value().GetAmbientWind() : glm::vec2(0.0f);
	effects.waterRings.clear();
	if (Locator::waterRingSystem::has_value())
	{
		const auto rings = Locator::waterRingSystem::value().GetRings();
		effects.waterRings.assign(rings.begin(), rings.end());
	}
	effects.stormClouds.clear();
	if (Locator::cloudSystem::has_value())
	{
		const auto clouds = Locator::cloudSystem::value().GetStormClouds();
		effects.stormClouds.assign(clouds.begin(), clouds.end());
	}
	effects.shieldsShown = Locator::magicShieldSystem::has_value();
	effects.shieldDomes.clear();
	if (effects.shieldsShown)
	{
		effects.shieldDomes = Locator::magicShieldSystem::value().GetDomes(turnFraction);
	}
}

void Renderer::DrawScene(const DrawSceneDesc& requestedDesc) const noexcept
{
	// EXPERIMENT (not for merge): under the sea the scene is drawn into a target of its own, then through the water
	DrawSceneDesc drawDesc = requestedDesc;
	BeginUnderwater(drawDesc);
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::DrawScene");
	// The steps of the frame fill the effects of the drawn copy before each draw
	if (!_effectsFilled)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "The frame drew the scene with no fill of its effects");
	}
	_effectsFilled = false;
	_drawnFrame = drawDesc.frame;
	SetFrameUniforms();
	// The draw loads no resource: the fill loaded them. The warm-up draws while the resources load.
	const DrawLoadBlock blockLoads(Locator::resources::value(), !_warmingUp);
	DrawLandColourPass(drawDesc);
	DrawSkyDomePass(drawDesc);
	UpdateLandLight(*drawDesc.frame);
	DrawObjectShadowPass(drawDesc);
	DrawTempleMapPass();
	DrawGroundShadowPass(drawDesc);
	// The passes below paint the snow of the blocks that the footprints of the fill painted again
	PaintLandFootprints(drawDesc);
	// Reflection Pass
	{
		auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::ReflectionPass);
		const auto& instancedDrawDescs = drawDesc.frame->models->instancedDrawDescs;
		const bool showsReflection = drawDesc.drawEntities && std::ranges::any_of(instancedDrawDescs, [](const auto& entry) {
			                             return entry.second.showsReflection;
		                             });
		if (drawDesc.drawWater || showsReflection)
		{
			DrawSceneDesc drawPassDesc = drawDesc;

			const auto& frameBuffer = *drawDesc.frame->sea.reflection;
			auto reflectionCamera = drawDesc.camera->Reflect();

			drawPassDesc.viewId = graphics::RenderPass::Reflection;
			drawPassDesc.camera = reflectionCamera.get();
			drawPassDesc.frameBuffer = &frameBuffer;
			drawPassDesc.drawWater = false;
			drawPassDesc.drawBoundingBoxes = false;
			drawPassDesc.cullBack = true;
			// The game mirrors the land under the sea without its small bump detail. Unlike the game, which mirrors
			// only the sky, the land and a few moving things, everything is mirrored here.
			drawPassDesc.smallBumpMapStrength = 0.0f;

			DrawPass(drawPassDesc);

			// Then what is under the sea's surface, seen from the view itself, into the same target and against its
			// depth: the main pass submits it there (the sharks' bodies) before blending the sea over the target
			frameBuffer.Bind(RenderPass::UnderSea);
			_shaderManager->SetCamera(RenderPass::UnderSea, *drawDesc.camera, detail::SceneTarget(&frameBuffer));
			bgfx::touch(static_cast<bgfx::ViewId>(RenderPass::UnderSea));
		}
	}

	// EXPERIMENT (not for merge): the far scene round the eye, which the water reflects
	DrawUnderwaterEnvironment(drawDesc);
	// The mirror of each level of the lakes above the sea, as the sea's reflection is the mirror at the sea's level
	DrawLakeMirrors(drawDesc);

	// Main Draw Pass
	{
		auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::MainPass);
		DrawPass(drawDesc);
	}
	EndUnderwater(drawDesc);
	// The colours of the last hair for the next frame. A warm-up makes the target that keeps them.
	KeepCreatureHairLight();
	// Only the steps of the frame change the models that the drawn copy shows. A change during the draw is a fault.
	// A kept copy of the models does not change, and the steps of the next frame then change the count on the main thread
	if (!drawDesc.frame->modelsKept && Locator::rendereringSystem::has_value() &&
	    drawDesc.frame->ModelsChanged(Locator::rendereringSystem::value().GetContextWrites()))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "The models of the drawn copy changed while the frame drew them");
	}
	// The good sky's glow goes over the frames that draw the land, not over the temple's inside
	const bool inTemple = drawDesc.frame->templeActive;
	if (!_warmingUp && !inTemple && drawDesc.viewId == RenderPass::Main)
	{
		_screenGlow->Want(_screenGlowStrength, drawDesc.frame->clock.framePaceTime);
	}
}

void Renderer::DrawSceneBeside(const DrawSceneDesc& drawDesc, std::function<void()> after,
                               std::function<void()> finishFrame) noexcept
{
	assert(!_drawsBeside);
	if (!_encodeThread)
	{
		_encodeThread = std::make_unique<SideThread>();
	}
	_encodeRuns = true;
	_drawsBeside = true;
	_finishFrame = std::move(finishFrame);
	_encodeThread->Start([this, desc = drawDesc, after = std::move(after)] {
		// The encode thread uses the encoder and the views of the game's thread, which encodes no draws meanwhile
		bgfx::shareApiThread(true);
		DrawScene(desc);
		if (after)
		{
			after();
		}
		bgfx::shareApiThread(false);
	});
	// The game's thread prepares the next frame. Its creates, its updates and its destroys of resources wait for the
	// next frame, thus the frame that the encode thread encodes reads the resources as they were.
	bgfx::deferResourceCommands(true);
}

void Renderer::JoinEncodeThread() noexcept
{
	if (!std::exchange(_encodeRuns, false))
	{
		return;
	}
	try
	{
		_encodeThread->Wait();
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "The encode of the scene beside the game's thread stopped: {}",
		                       e.what());
		std::abort();
	}
	// The next frame call gives the resource commands of the game's thread to the frame again
	_drawsBeside = false;
}

void Renderer::WaitForDrawBeside() noexcept
{
	_finishFrame = nullptr;
	const bool defers = _drawsBeside;
	JoinEncodeThread();
	if (defers)
	{
		bgfx::deferResourceCommands(false);
	}
}

void Renderer::FinishDrawBeside() noexcept
{
	// The frame of the encode goes to the graphics at once. Thus the resource commands that the game's thread kept go
	// first into the next frame, before the commands that follow.
	if (auto finishFrame = std::exchange(_finishFrame, nullptr))
	{
		finishFrame();
	}
	WaitForDrawBeside();
}

uint32_t Renderer::GetPipelinesMade() const noexcept
{
	return _bgfxCallback->pipelinesMade.load();
}

void Renderer::RequestDeviceRestore(device_restore::Request request) noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::RequestDeviceRestore");
	switch (request)
	{
	case device_restore::Request::MakeAgain:
		bgfx::requestDeviceRestore();
		break;
	case device_restore::Request::Lose:
		bgfx::requestDeviceLoss();
		break;
	}
}

uint32_t Renderer::GetDeviceRestores() const noexcept
{
	return bgfx::getDeviceRestoreCount();
}

device_restore::Kept Renderer::GetDeviceRestoreKept() const noexcept
{
	const auto kept = bgfx::getDeviceRestoreKept();
	return {
	    .buffers = kept.buffers,
	    .dynamicBuffers = kept.dynamicBuffers,
	    .shaders = kept.shaders,
	    .textures = kept.textures,
	    .textureChanges = kept.textureChanges,
	};
}

void Renderer::SetCountDraws(bool value) noexcept
{
	_shaderManager->SetCountDraws(value);
}

DrawCounts Renderer::TakeDrawCounts() noexcept
{
	return _shaderManager->TakeDrawCounts();
}

uint32_t Renderer::GetDrawsOfLastFrame() const noexcept
{
	return bgfx::getStats()->numDraw;
}

bool Renderer::SetPipelinePrefetch(bool enabled) noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::SetPipelinePrefetch");
	// Only the WebGPU backend makes its pipelines in the background
	if (bgfx::getRendererType() != bgfx::RendererType::WebGPU)
	{
		return false;
	}
	bgfx::setPipelinePrefetch(enabled);
	return true;
}

uint32_t Renderer::GetPipelinePrefetchPending() const noexcept
{
	return bgfx::getPipelinePrefetchPending();
}

void Renderer::LinkProgramsAhead(uint16_t count, bool wait) noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::LinkProgramsAhead");
	bgfx::linkProgramsAhead(count, wait);
}

uint32_t Renderer::GetProgramsNotLinked() const noexcept
{
	return bgfx::getProgramsNotLinked();
}

void Renderer::ReleaseGpuWorkMemory() noexcept
{
	// The read of a texture waits until the GPU did all the work before it, and then the backend releases the memory
	// of that work
	if (_readBackTexture)
	{
		bgfx::TextureRegion texel;
		texel.init(toBgfx(*_readBackTexture));
		bgfx::read(texel, _readBackTexel.data());
	}
}

void Renderer::SetFrameUniforms() const noexcept
{
	// The land's extent for all the draws of the frame: the land of the game, or none when the game has no land. The
	// drawn copy of the frame and the draws before its fill read the same land. While a land loads, no draw reads the
	// extent, and the value of the last frame stays.
	if (!_islandExtentUniform.has_value())
	{
		return;
	}
	const bool hasTerrain = Locator::terrainSystem::has_value();
	if (hasTerrain && !Locator::terrainSystem::value().IsLoaded())
	{
		return;
	}
	const auto extent = hasTerrain ? std::optional(Locator::terrainSystem::value().GetExtent()) : std::nullopt;
	const auto islandExtent = IslandExtentValue(extent);
	bgfx::setFrameUniform(toBgfx(*_islandExtentUniform), &islandExtent);
}

void Renderer::Frame() noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::Frame");
	// In a warm-up's frame the loading screen's view first clears all of the window as the main view clears it. This is
	// set after every draw of the frame, as the loading screen sets its view too.
	const bool warmUp = std::exchange(_warmUpInFrame, false);
	_landCaps.clear();
	// The next frame fills its own drawn copy. The draws before that fill read the world itself.
	_drawnFrame = nullptr;
	_lakesReady = false;
	if (warmUp)
	{
		const auto cover = static_cast<bgfx::ViewId>(warm_up::k_CoverView);
		bgfx::setViewClear(cover, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL, _mainClearColour, 0.0f, 0);
		bgfx::setViewRect(cover, 0, 0, bgfx::BackbufferRatio::Equal);
		bgfx::touch(cover);
	}
#if defined(__EMSCRIPTEN__)
	web::BeforeFrame();
#endif
	// The good sky's glow over the frame is the last draw of the frame before the debug windows and the pointer
	_screenGlow->Submit(*_shaderManager, static_cast<glm::u16vec2>(detail::SceneTarget(nullptr)),
	                    _offscreenShots->RedirectedTo());
	// A frame that a picture drew aside shows in the window under the debug windows and the pointer
	_offscreenShots->Show(*_shaderManager, static_cast<glm::u16vec2>(detail::SceneTarget(nullptr)));
	// bgfx reads the window one time in a frame, thus one request gives the pixels to all the pictures of the frame
	if (const auto sent = _bgfxCallback->batch.Send(); sent.has_value())
	{
		const bgfx::FrameBufferHandle mainBackbuffer = BGFX_INVALID_HANDLE;
		bgfx::requestScreenShot(mainBackbuffer, sent->c_str());
	}
	SetFrameUniforms();
	// Advance to next frame. Process submitted rendering primitives.
	const auto frame = bgfx::frame();
	// The game thread's encoder starts each frame at submit order 0
	_submitOrder = 0;
	// Each frame has its own views for the passes of the coarse edges
	_coarseEdges.passes = 0;
#if defined(__EMSCRIPTEN__)
	web::PresentFrame();
#endif
	// After a warm-up frame, set the views back
	if (warmUp)
	{
		for (const auto view : warm_up::k_WindowSceneViews)
		{
			bgfx::setViewScissor(static_cast<bgfx::ViewId>(view));
		}
		bgfx::setViewClear(static_cast<bgfx::ViewId>(warm_up::k_CoverView), BGFX_CLEAR_NONE);
	}
	_shaderManager->FrameEnded();
	_offscreenShots->FrameEnded(frame, _bgfxCallback->failures, _bgfxCallback->pictures);
	_screenGlow->FrameEnded();
#if defined(__EMSCRIPTEN__)
	// In the browser, a recovery that does not succeed stops the game with a message on the page. The graphics library
	// draws with the noop renderer while it waits for a new device.
	if (!_deviceRecoveryFailed && _rendererType != bgfx::RendererType::Noop)
	{
		const auto nowMs = static_cast<uint32_t>(
		    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
		const bool waiting = bgfx::getRendererType() == bgfx::RendererType::Noop;
		if (_deviceRecovery.Step(waiting, bgfx::getDeviceRestoreCount(), nowMs) == device_restore::Recovery::Failed)
		{
			_deviceRecoveryFailed = true;
			SPDLOG_LOGGER_CRITICAL(spdlog::get("graphics"), "The recovery from a lost graphics device failed after {} restores",
			                       bgfx::getDeviceRestoreCount());
		}
	}
#endif
	// After a restore of the device, the render targets that keep their pictures from frame to frame are empty. The
	// next frames draw the sky's dome and the temple's map again.
	if (_deviceRestores.Saw(bgfx::getDeviceRestoreCount()))
	{
		const auto kept = GetDeviceRestoreKept();
		SPDLOG_LOGGER_INFO(spdlog::get("graphics"),
		                   "The renderer made the graphics device again ({} restores, {} kept bytes: buffers {}, dynamic "
		                   "buffers {}, shaders {}, textures {}, texture changes {})",
		                   bgfx::getDeviceRestoreCount(), kept.Total(), kept.buffers, kept.dynamicBuffers, kept.shaders,
		                   kept.textures, kept.textureChanges);
		_skyDomeLost = true;
		_screenGlow->Lost();
		_templeMapVisit.reset();
		// The next frame keeps the colours of the last hair again
		if (std::holds_alternative<creature_hair_light::Kept>(_hairLightCarried))
		{
			_hairLightKept.reset();
		}
		// The colours that the world gave the bodies are written again from their places
		_worldBodyColoursKept.reset();
		// A restore of the device loses the edges of the blocks' coarse textures: every block paints them again
		_coarseEdges.lost = true;
		// The graphics device keeps no copy of the textures, the vertices and the triangles of the land's blocks: the
		// land gives them again, and then the footprints paint the textures
		if (Locator::terrainSystem::has_value())
		{
			Locator::terrainSystem::value().GiveDeviceDataAgain();
		}
		if (_landFootprints)
		{
			_landFootprints->PaintAgain();
		}
		// The renderer's own textures that it fills from the world get their texels again: the land's shadows are baked
		// again, and the textures of the land's light, the snow and the painted skins are filled again in the next frame
		if (_landShadowBake)
		{
			_landShadowBake->BakeAgain();
		}
		for (auto& texture : _landLuminosity)
		{
			texture.reset();
		}
		_snowRevision.reset();
		for (auto* skins : {&_creatureSkins, &_roomCreatureSkins, &_drawnCreatureSkins})
		{
			for (auto& [entity, entry] : *skins)
			{
				entry.stamp.reset();
				std::ranges::fill(entry.textureStamps, std::nullopt);
			}
		}
		_handSkinStamp.reset();
		// The renderer's textures of fixed texels get them again
		if (_whiteTexture)
		{
			constexpr uint32_t k_White = 0xFFFFFFFF;
			bgfx::updateTexture2D(toBgfx(*_whiteTexture), 0, 0, 0, 0, 1, 1, bgfx::copy(&k_White, sizeof(k_White)));
		}
		if (_lightningGlowTexture)
		{
			const auto image = land_colour_stamps::LightningImage();
			constexpr auto k_Side = static_cast<uint16_t>(land_colour_stamps::k_LightningSide);
			bgfx::updateTexture2D(toBgfx(*_lightningGlowTexture), 0, 0, 0, 0, k_Side, k_Side,
			                      bgfx::copy(image.data(), static_cast<uint32_t>(image.size())));
		}
		_shaderManager->GiveDefaultTexelsAgain();
		// The meshes and textures of the resource caches read their files again and give their data to the device
		if (Locator::graphicsDevice::has_value() && Locator::filesystem::has_value())
		{
			resources::Rereads rereads(
			    [](const std::filesystem::path& path) { return Locator::filesystem::value().ReadAll(path); });
			// The buffer pages write the runs whose owners do not give them again
			Locator::graphicsDevice::value().GetBufferPages().WriteKeptAgain();
			auto& givers = Locator::graphicsDevice::value().GetDataGivers();
			givers.GiveAll(rereads);
			SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "{} meshes and textures gave their data again from {} files",
			                   givers.Count(), rereads.ReadCount());
		}
	}
}

void Renderer::RequestScreenshot(const std::filesystem::path& filepath) noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::RequestScreenshot");
	const bool minimised = Locator::windowing::has_value() && Locator::windowing::value().IsMinimised();
	const auto size = Locator::windowing::has_value() ? glm::u16vec2(Locator::windowing::value().GetSize()) : glm::u16vec2(0);
	// All the renderers of bgfx can copy and read back textures
	constexpr bool k_CanReadBack = true;
	// Vulkan releases the window's buffers while the window is minimised. OpenGL on the desktop reads the window's own
	// pixels, which have no defined value where other windows cover the window. This often occurs in background runs.
	// In a browser, WebGPU gets a new canvas texture for each frame and releases it after it shows the frame. The other
	// renderers keep the whole frame in the window's buffers.
	auto buffers = graphics::WindowBuffers::Kept;
	switch (bgfx::getRendererType())
	{
	case bgfx::RendererType::Vulkan:
		buffers = graphics::WindowBuffers::DroppedWhenMinimised;
		break;
	case bgfx::RendererType::OpenGL:
		buffers = graphics::WindowBuffers::UncoveredOnly;
		break;
	case bgfx::RendererType::WebGPU:
		buffers = graphics::WindowBuffers::ReleasedAfterPresent;
		break;
	default:
		break;
	}
	switch (const auto plan = PlanScreenshot(buffers, minimised, k_CanReadBack, size); plan.route)
	{
	case ScreenshotRoute::Screen:
		// The end of the frame asks bgfx one time for all the pictures of the frame
		_bgfxCallback->batch.Add(filepath.string());
		break;
	case ScreenshotRoute::Offscreen:
		SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Drawing the frame aside for {}", filepath.string());
		_offscreenShots->Begin(filepath, size);
		break;
	case ScreenshotRoute::Refused:
		SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "No screenshot at {}: {}", filepath.string(), plan.why);
		_bgfxCallback->failures.Record(filepath.string(), plan.why);
		break;
	}
}

std::optional<std::string> Renderer::TakeScreenshotFailure(const std::filesystem::path& filepath) noexcept
{
	auto failure = _bgfxCallback->failures.Take(filepath.string());
	if (failure.has_value())
	{
		_bgfxCallback->pictures.Forget(filepath.string());
	}
	return failure;
}

void Renderer::RequestScreenPicture(const std::string& name, graphics::ScreenPicturer picturer) noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::RequestScreenPicture");
	_bgfxCallback->pictures.Ask(name, std::move(picturer));
	// The picture waits for a frame that the game draws without the debug windows
	_bgfxCallback->batch.Hold(name);
}

bool Renderer::ReleasePicturesForFrame() noexcept
{
	MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "Renderer::ReleasePicturesForFrame");
	const auto names = _bgfxCallback->batch.Release();
	const auto size = Locator::windowing::has_value() ? glm::u16vec2(Locator::windowing::value().GetSize()) : glm::u16vec2(0);
	const bool canDrawAside = size.x != 0 && size.y != 0 && bgfx::getRendererType() != bgfx::RendererType::Noop;
	for (const auto& name : names)
	{
		if (canDrawAside)
		{
			// The frame is drawn aside and shown in the window with the debug windows over it. The picture is of the frame
			// without them, so the debug windows do not blink when the picture is taken.
			_offscreenShots->Begin(name, size, true);
		}
		else
		{
			RequestScreenshot(name);
		}
	}
	return !names.empty();
}

std::optional<std::vector<uint8_t>> Renderer::TakeScreenPicture(const std::string& name) noexcept
{
	return _bgfxCallback->pictures.Take(name);
}
