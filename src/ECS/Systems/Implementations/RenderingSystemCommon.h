/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <vector>

#include <glm/mat4x4.hpp>

#include "3D/AllMeshes.h"
#include "Common/MainThreadQueue.h"
#include "ECS/Systems/RenderingSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::ecs::systems
{

class RenderingSystemCommon: public RenderingSystemInterface
{
public:
	~RenderingSystemCommon();
	void SetDirty() override;
	void SetLayoutDirty() override;
	void PrepareDraw(bool drawBoundingBox, bool drawFootpaths, bool drawStreams, DrawUse use) override;
	const RenderContext& GetContext() override
	{
		MainThreadQueue::CheckDirect(MainThreadApi::Renderer, "RenderingSystem::GetContext");
		return _renderContext;
	}
	[[nodiscard]] uint64_t GetContextWrites() const override { return _contextWrites; }
	[[nodiscard]] const RenderContext& KeepContextForDraw() override;

private:
	virtual void PrepareDrawDescs(bool drawBoundingBox) = 0;
	virtual void PrepareDrawUploadUniforms(bool drawBoundingBox) = 0;
	/// Uploads the instances into the draw lists as they are, when the draw lists can be kept while things only move.
	/// Returns false when they must be made again first, as they always are by default.
	virtual bool UploadUniformsKeepingDescs([[maybe_unused]] bool drawBoundingBox) { return false; }
	/// Forgets what the instance buffers hold, so that the next upload gives all the instances
	virtual void ForgetUploads() {}
	/// Whether the system is one of the owners that give their data to the graphics device again
	bool _givesDataAgain {false};
	/// How many times PrepareDraw changed the context
	uint64_t _contextWrites {0};

protected:
	/// The bones of the villagers placed with the instances, for the vertex shader to read
	void UploadBonePalette();
	/// Each thing in a hand keeps the light at its point, which the sea mirrors it in on the next frame. A warm-up draw
	/// uses the kept light and keeps no light.
	void KeepHeldLights(DrawUse use);
	/// The draws of the models whose things of the drawn registry slide their textures take the slides of this frame
	void SlideTextures();
	/// The piles of roots of this frame into their instances, every frame: there are few, and they fade every frame
	void UploadRootsPiles();

	RenderContext _renderContext;
	/// The copy of the context that a draw on another thread reads (see KeepContextForDraw)
	std::unique_ptr<RenderContext> _keptContext;
};
} // namespace openblack::ecs::systems
