/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "BufferPages.h"
#include "GraphicsDeviceInterface.h"

namespace openblack::graphics
{

/// The graphics device of the game, on the graphics library
class BgfxGraphicsDevice final: public GraphicsDeviceInterface
{
public:
	[[nodiscard]] const DeviceMemory* Copy(const void* data, uint32_t size) const override;
	[[nodiscard]] const DeviceMemory* Alloc(uint32_t size) const override;
	[[nodiscard]] const DeviceMemory* Reference(const void* data, uint32_t size) const override;
	[[nodiscard]] std::span<uint8_t> Bytes(const DeviceMemory* memory) const override;
	[[nodiscard]] bool HasTextureFormat(TextureFormat format, TextureUse use) const override;
	[[nodiscard]] uint32_t MaxTextureSize() const override;
	void Frame() const override;
	void FinishWorkBeside() const override;

	[[nodiscard]] TextureHandle CreateTexture2D(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format,
	                                            uint64_t flags, const DeviceMemory* texels) const override;
	void ReadTexture(TextureHandle texture, uint16_t layer, void* texels) const override;
	void UpdateTexture2D(TextureHandle texture, uint16_t layer, glm::u16vec2 origin, glm::u16vec2 size,
	                     const DeviceMemory* texels) const override;
	[[nodiscard]] bool UpdatesLayerRuns() const override;
	void UpdateTexture2DLayers(TextureHandle texture, uint16_t firstLayer, uint16_t count, glm::u16vec2 size,
	                           const DeviceMemory* texels) const override;
	void SetName(TextureHandle texture, std::string_view name) const override;
	void SetTexelsGivenAgain(TextureHandle texture) const override;
	void Destroy(TextureHandle texture) const override;

	[[nodiscard]] VertexBufferHandle CreateVertexBuffer(const DeviceMemory* vertices, const VertexDecl& decl) const override;
	[[nodiscard]] DynamicVertexBufferHandle CreateDynamicVertexBuffer(const DeviceMemory* vertices,
	                                                                  const VertexDecl& decl) const override;
	[[nodiscard]] DynamicVertexBufferHandle CreateVertexPage(uint32_t count, const VertexDecl& decl) const override;
	[[nodiscard]] VertexLayoutHandle CreateVertexLayout(const VertexDecl& decl) const override;
	void Update(DynamicVertexBufferHandle buffer, uint32_t firstVertex, const DeviceMemory* vertices) const override;
	void SetName(VertexBufferHandle buffer, std::string_view name) const override;
	void SetContentsGivenAgain(VertexBufferHandle buffer) const override;
	void GiveContentsAgain(VertexBufferHandle buffer, const DeviceMemory* vertices) const override;
	void SetContentsGivenAgain(DynamicVertexBufferHandle buffer) const override;
	void GiveContentsAgain(DynamicVertexBufferHandle buffer, const DeviceMemory* vertices) const override;
	void Destroy(VertexBufferHandle buffer) const override;
	void Destroy(DynamicVertexBufferHandle buffer) const override;
	void Destroy(VertexLayoutHandle layout) const override;

	[[nodiscard]] IndexBufferHandle CreateIndexBuffer(const DeviceMemory* indices, bool wide) const override;
	[[nodiscard]] DynamicIndexBufferHandle CreateSharedIndexBuffer(const DeviceMemory* indices, bool wide) const override;
	[[nodiscard]] DynamicIndexBufferHandle CreateIndexPage(uint32_t count, bool wide) const override;
	void Update(DynamicIndexBufferHandle buffer, uint32_t firstIndex, const DeviceMemory* indices) const override;
	void SetName(IndexBufferHandle buffer, std::string_view name) const override;
	void SetContentsGivenAgain(IndexBufferHandle buffer) const override;
	void GiveContentsAgain(IndexBufferHandle buffer, const DeviceMemory* indices) const override;
	void SetContentsGivenAgain(DynamicIndexBufferHandle buffer) const override;
	void GiveContentsAgain(DynamicIndexBufferHandle buffer, const DeviceMemory* indices) const override;
	void Destroy(IndexBufferHandle buffer) const override;
	void Destroy(DynamicIndexBufferHandle buffer) const override;

	[[nodiscard]] DeviceDataGivers& GetDataGivers() const override { return _givers; }
	[[nodiscard]] BufferPages& GetBufferPages() const override { return _pages; }

private:
	mutable DeviceDataGivers _givers;
	mutable BufferPages _pages {*this};
};

} // namespace openblack::graphics
