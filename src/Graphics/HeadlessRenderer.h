/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "RendererInterface.h"

namespace openblack::graphics
{

/// The renderer of a world that nobody sees, such as the dedicated server. It has no window, no device, no shaders and
/// no buffers or textures, and it draws nothing.
///
/// The renderer does not start the graphics library. The pictures that the world asks for never come and never fail.
/// The parts of the world on the server must not use the graphics library. A call to the library that did not start
/// stops the program.
class HeadlessRenderer final: public RendererInterface
{
public:
	HeadlessRenderer() noexcept = default;
	HeadlessRenderer(const HeadlessRenderer&) = delete;
	HeadlessRenderer& operator=(const HeadlessRenderer&) = delete;
	HeadlessRenderer(HeadlessRenderer&&) = delete;
	HeadlessRenderer& operator=(HeadlessRenderer&&) = delete;
	~HeadlessRenderer() noexcept override = default;

	void ConfigureView(RenderPass /*viewId*/, glm::u16vec2 /*resolution*/, uint32_t /*clearColor*/) const noexcept override {}
	void Reset(glm::u16vec2 /*resolution*/) const noexcept override {}
	void FollowWindow(glm::ivec2 /*size*/, bool /*minimised*/) noexcept override {}
	void FillDrawnEffects(DrawnFrame& /*frame*/, const DrawSceneDesc& /*drawDesc*/) const noexcept override {}
	void DrawScene(const DrawSceneDesc& /*drawDesc*/) const noexcept override {}
	void Frame() noexcept override {}
	void BakeLandShadows(bool /*drawVegetation*/) const noexcept override {}
	void PrepareCreatureSkins(size_t /*count*/) const noexcept override {}
	[[nodiscard]] bool WarmUpScene(DrawnFrame& /*frame*/, const DrawSceneDesc& /*drawDesc*/,
	                               uint32_t /*part*/) const noexcept override
	{
		return false;
	}
	bool SetPipelinePrefetch(bool /*enabled*/) noexcept override { return false; }
	[[nodiscard]] uint32_t GetPipelinePrefetchPending() const noexcept override { return 0; }
	void LinkProgramsAhead(uint16_t /*count*/, bool /*wait*/) noexcept override {}
	[[nodiscard]] uint32_t GetProgramsNotLinked() const noexcept override { return 0; }
	void ReleaseGpuWorkMemory() noexcept override {}
	void RequestScreenshot(const std::filesystem::path& /*filepath*/) noexcept override {}
	[[nodiscard]] std::optional<std::string> TakeScreenshotFailure(const std::filesystem::path& /*filepath*/) noexcept override
	{
		return std::nullopt;
	}
	void RequestScreenPicture(const std::string& /*name*/, ScreenPicturer /*picturer*/) noexcept override {}
	[[nodiscard]] bool ReleasePicturesForFrame() noexcept override { return false; }
	[[nodiscard]] std::optional<std::vector<uint8_t>> TakeScreenPicture(const std::string& /*name*/) noexcept override
	{
		return std::nullopt;
	}
	[[nodiscard]] uint32_t GetPipelinesMade() const noexcept override { return 0; }
	void RequestDeviceRestore(graphics::device_restore::Request /*request*/) noexcept override {}
	[[nodiscard]] uint32_t GetDeviceRestores() const noexcept override { return 0; }
	[[nodiscard]] graphics::device_restore::Kept GetDeviceRestoreKept() const noexcept override { return {}; }
	[[nodiscard]] bool DeviceRecoveryFailed() const noexcept override { return false; }
	[[nodiscard]] uint32_t GetDrawsOfLastFrame() const noexcept override { return 0; }
	[[nodiscard]] bool GetDebug() const noexcept override { return _debug; }
	void SetDebug(bool value) noexcept override { _debug = value; }
	[[nodiscard]] bool GetProfile() const noexcept override { return _profile; }
	void SetProfile(bool value) noexcept override { _profile = value; }
	void SetCountDraws(bool /*value*/) noexcept override {}
	[[nodiscard]] graphics::DrawCounts TakeDrawCounts() noexcept override { return {}; }
	void DrawMesh(const L3DMesh& /*mesh*/, const L3DMeshSubmitDesc& /*desc*/, uint8_t /*subMeshIndex*/) const noexcept override
	{
	}
	/// The renderer has no shaders
	[[nodiscard]] ShaderManager* GetShaderManager() const noexcept override { return nullptr; }
	void ShowInterfaceCreatures(interface_creatures::Request /*request*/) noexcept override {}
	void ShowMenuCreature(interface_creatures::MenuCreature /*creature*/) noexcept override {}
	void FillFilmCreature(DrawnFrame& /*frame*/, const interface_creatures::FilmCreature& /*creature*/) const override {}
	void DrawFilmCreature(const DrawSceneDesc& /*desc*/, const interface_creatures::FilmCreature& /*creature*/) const override
	{
	}

private:
	bool _debug {false};
	bool _profile {false};
};

} // namespace openblack::graphics
