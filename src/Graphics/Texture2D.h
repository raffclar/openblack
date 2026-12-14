/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/vector_uint2_sized.hpp>

#include "GraphicsHandle.h"
#include "Visual/TreeShadows.h"

namespace openblack::resources
{
class Rereads;
}

namespace openblack::graphics
{

enum class TextureFormat : uint8_t
{
	BlockCompression1,
	BlockCompression2,
	BlockCompression3,
	Depth24Stencil8,
	DepthComponent16,
	DepthComponent24,
	R16F,
	R16I,
	R16SNorm,
	R16UI,
	R32F,
	R32I,
	R32UI,
	A8,
	R8,
	R8I,
	R8SNorm,
	R8UI,
	RG16,
	RG16F,
	RG16SNorm,
	RG32F,
	RG32I,
	RG32UI,
	RG8,
	RG8I,
	RG8SNorm,
	RG8UI,
	RGB10A2,
	B5G6R5,
	R5G6B5,
	BGR5A1,
	RGB5A1,
	RGB8,
	RGB8I,
	RGB8UI,
	RGB9E5,
	RGBA8,
	RGBA8I,
	RGBA8UI,
	RGBA8SNorm,
	BGRA8,
	RGBA16,
	RGBA16F,
	RGBA16I,
	RGBA16UI,
	RGBA16SNorm,
	RGBA32F,
	RGBA32I,
	RGBA32UI,
	BGRA4,
	RGBA4,
	_COUNT
};

constexpr std::array<const char*, static_cast<size_t>(TextureFormat::_COUNT)> k_TextureFormatStrings = {{
    "BlockCompression1",
    "BlockCompression2",
    "BlockCompression3",
    "Depth24Stencil8",
    "DepthComponent16",
    "DepthComponent24",
    "R16F",
    "R16I",
    "R16SNorm",
    "R16UI",
    "R32F",
    "R32I",
    "R32UI",
    "A8",
    "R8",
    "R8I",
    "R8SNorm",
    "R8UI",
    "RG16",
    "RG16F",
    "RG16SNorm",
    "RG32F",
    "RG32I",
    "RG32UI",
    "RG8",
    "RG8I",
    "RG8SNorm",
    "RG8UI",
    "RGB10A2",
    "B5G6R5",
    "R5G6B5",
    "BGR5A1",
    "RGB5A1",
    "RGB8",
    "RGB8I",
    "RGB8UI",
    "RGB9E5",
    "RGBA8",
    "RGBA8I",
    "RGBA8UI",
    "RGBA8SNorm",
    "BGRA8",
    "RGBA16",
    "RGBA16F",
    "RGBA16I",
    "RGBA16UI",
    "RGBA16SNorm",
    "RGBA32F",
    "RGBA32I",
    "RGBA32UI",
    "BGRA4",
    "RGBA4",
}};

enum class Filter : uint8_t
{
	Nearest,
	Linear,
	NearestMipmapNearest,
	LinearMipmapNearest,
	NearestMipmapLinear,
	LinearMipmapLinear,
};

enum class Wrapping : uint8_t
{
	ClampEdge,
	ClampBorder,
	Repeat,
	MirroredRepeat,
};

class FrameBuffer;

class Texture2D
{
public:
	explicit Texture2D(std::string name);
	~Texture2D();

	// No copying or assignment
	Texture2D(const Texture2D&) = delete;
	Texture2D& operator=(const Texture2D&) = delete;

	/// Makes the texture from bgfx memory, on any thread. The texels must be copied or allocated for bgfx, or, when only
	/// referenced, outlive the texture. Its size is known at once. From a turn on another thread, the main thread makes
	/// the texture of the graphics library later, before the next draw (see MainThreadQueue).
	void Create(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format, Wrapping wrapping, Filter filter,
	            const void* memory) noexcept;
	/// As Create, for textures made while a frame is being drawn
	void CreateWithinFrame(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format, Wrapping wrapping,
	                       Filter filter, const void* memory) noexcept;
	/// Gives the texture its size and format, and makes no texture on the graphics device. A resource that keeps only its
	/// data (see UploadMode) uses this function in place of Create.
	void Describe(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format) noexcept;

	/// Replaces the first layer's texels of a texture created without any, with size bytes from data
	void Update(const void* data, uint32_t size) const;
	/// Replaces one layer's texels of a texture created without any, with size bytes from data
	void UpdateLayer(uint16_t layer, const void* data, uint32_t size) const;
	/// Replaces one layer's texels of a texture created without any, with bgfx memory that holds the whole layer. The
	/// memory must come from bgfx::alloc. Then bgfx owns it and copies nothing.
	void UpdateLayerFromMemory(uint16_t layer, const void* memory) const;
	/// Replaces the texels of count layers from firstLayer in one update, with bgfx memory that holds the layers one after
	/// the other. Use it only when the device UpdatesLayerRuns. Then bgfx owns the memory and copies nothing.
	void UpdateLayersFromMemory(uint16_t firstLayer, uint16_t count, const void* memory) const;
	/// Replaces a rectangle of one layer's texels, from (x, y) and width by height, with size bytes from data
	void UpdateLayerRegion(uint16_t layer, glm::u16vec2 origin, glm::u16vec2 size, const void* data, uint32_t bytes) const;
	/// Tells the graphics device that the owner of the texture gives its texels again after the device is made again.
	/// The device then keeps no copy of the texels. Use it for a texture that the game can paint again from its data.
	void SetTexelsGivenAgain() const;
	/// Gives the texels of all the layers, read again from the game files
	using TexelSource = std::function<std::vector<uint8_t>(resources::Rereads&)>;
	/// Gives the texture a source of its texels. The graphics device then keeps no copy of the texels. After a restore
	/// of the device, the texture gives its texels again from the source. A texture with no device ignores the source.
	void SetTexelSource(TexelSource source);
	/// Gives the texels of all the layers again after a restore of the graphics device
	void GiveTexelsAgain(std::span<const uint8_t> texels) const;

	[[nodiscard]] const std::string& GetName() const { return _name; }
	[[nodiscard]] const TextureHandle& GetNativeHandle() const { return _handle; }
	/// The key that gathers the opaque draws of this texture (see draw_order::TextureKey). It is the same in each run.
	[[nodiscard]] uint16_t GetDrawKey() const { return _drawKey; }
	[[nodiscard]] glm::u16vec2 GetResolution() const { return _resolution; }
	[[nodiscard]] uint16_t GetLayerCount() const { return _numLayers; }
	[[nodiscard]] TextureFormat GetFormat() const { return _format; }

	void DumpTexture() const;

	/// The texture's alpha at 64 by 64 places, kept for a texture whose texels aren't kept, such as one from a pack:
	/// trees' shadows on the land are cut out by it (see tree_shadows)
	void SetAlphaMask(const tree_shadows::AlphaMask& mask) { _alphaMask = mask; }
	[[nodiscard]] const tree_shadows::AlphaMask* GetAlphaMask() const
	{
		return _alphaMask.has_value() ? &*_alphaMask : nullptr;
	}

	/// The texels of a small grey image that the game also reads itself, as the land's light and shadow stamps; empty
	/// for other textures
	void SetTexels(std::vector<uint8_t> texels) { _texels = std::move(texels); }
	[[nodiscard]] std::span<const uint8_t> GetTexels() const { return _texels; }

protected:
	/// Gives the update of one layer to the main thread, after a pace of `paced` bytes when it has a value
	void UpdateLayerFromMemory(uint16_t layer, const void* memory, std::optional<uint32_t> paced) const;

	std::string _name;
	TextureHandle _handle;
	glm::u16vec2 _resolution;
	uint16_t _stride;
	uint16_t _numLayers;
	TextureFormat _format;
	uint32_t _storageSize;
	uint16_t _drawKey {0};
	std::optional<tree_shadows::AlphaMask> _alphaMask;
	std::vector<uint8_t> _texels;
	TexelSource _source;
	/// Whether the texture is one of the owners that give their data to the graphics device again
	bool _givesTexelsAgain {false};

	friend FrameBuffer;
};

} // namespace openblack::graphics
