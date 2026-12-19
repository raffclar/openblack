/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>

#include "DrawEncoder.h"
#include "DrawWindow.h"
#include "ShaderProgram.h"
#include "ViewOrder.h"
#include "Visual/RenderPass.h"

namespace openblack
{

class Camera;

namespace graphics
{

class SamplerDefaults;

class ShaderManager
{
public:
	ShaderManager();
	~ShaderManager();

	void LoadShaders();
	[[nodiscard]] const ShaderProgram* GetShader(std::string_view name) const;
	/// Calls `visit(program)` for each program loaded
	template <typename Visit>
	void ForEachProgram(const Visit& visit) const
	{
		for (const auto& [name, program] : _shaderPrograms)
		{
			visit(*program);
		}
	}

	/// Gives the texels of the default textures to the graphics device again after a restore
	void GiveDefaultTexelsAgain() const;
	/// Drops the textures bound for the next draws, which a run of draws that kept them leaves bound
	void DiscardBindings() const;
	/// Where the game's thread draws: bgfx's own encoder
	[[nodiscard]] DrawEncoder& GetMainEncoder() const { return *_mainEncoder; }
	/// Starts or stops the count of the draws that the game's thread and the threads that it hands draws to encode
	void SetCountDraws(bool value);
	/// The draws counted since the last call, which start again from zero
	[[nodiscard]] DrawCounts TakeDrawCounts() { return _drawCounter.Take(); }
	/// bgfx dropped every binding with the frame
	void FrameEnded() const;
	/// Sets how a view orders its draws, through bgfx
	void SetViewOrder(RenderPass viewId, ViewOrder order) const;
	void SetViewOrder(uint16_t viewId, ViewOrder order) const;

	/// Gives a view the camera's view and projection. The projection puts the world on the pixels of a target `target`
	/// pixels big where the game puts it (see pixel_centres::OnTarget).
	void SetCamera(RenderPass viewId, const Camera& camera, glm::vec2 target);
	/// EXPERIMENT (not for merge): the camera of a pass of the water experiment, with no shift to the middles of the
	/// pixels
	void SetCamera(RenderPass viewId, const Camera& camera);

	/// Under Vulkan, lets only the draws first to first + count - 1 into the views go to the GPU. Gives false if the
	/// renderer does not need the window, which then lets all draws go.
	[[nodiscard]] bool OpenDrawWindow(uint32_t first, uint32_t count, std::span<const uint16_t> views) const;
	/// Stops the draw window. Gives the number of draws into its views while it was open, if it was open.
	[[nodiscard]] std::optional<uint32_t> CloseDrawWindow() const;
	[[nodiscard]] bool IsDrawWindowOpen() const { return _drawWindow && _drawWindow->IsOpen(); }

	/// Every program's name with the samplers of both its shaders, as their Vulkan builds give them
	[[nodiscard]] static std::vector<std::pair<std::string, std::vector<shader_samplers::Sampler>>> ProgramSamplers();

private:
	/// By name. A name is found with no copy of it into a string.
	using ShaderMap = std::map<std::string, const ShaderProgram*, std::less<>>;

	ShaderMap _shaderPrograms;
	/// The textures bound to the samplers draws leave unset, shared by every program
	std::unique_ptr<SamplerDefaults> _samplerDefaults;
	/// The game thread's encoder, which the programs draw with when they are given no other
	std::unique_ptr<DrawEncoder> _mainEncoder;
	/// The draws counted for the frame statistics, while they count
	DrawCounter _drawCounter;
	bool _countDraws {false};
	/// Under Vulkan, the window that can divide a frame's draws between some frames
	std::unique_ptr<DrawWindow> _drawWindow;
};

} // namespace graphics
} // namespace openblack
