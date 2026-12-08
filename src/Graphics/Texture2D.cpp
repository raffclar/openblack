/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Texture2D.h"

#include <cassert>

#include <exception>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/vector_uint2_sized.hpp>
#include <spdlog/spdlog.h>
#include <stb_image_write.h>

#include "Common/MainThreadQueue.h"
#include "DrawOrder.h"
#include "GraphicsDeviceInterface.h"
#include "Locator.h"
#include "MainThreadWork.h"
#include "Resources/Rereads.h"
#include "TextureSize.h"
#include "Visual/UploadPacer.h"

namespace openblack::graphics
{

Texture2D::Texture2D(std::string name)
    : _name(std::move(name))
    , _handle(InvalidHandle<TextureHandle>())
{
}

Texture2D::~Texture2D()
{
	MainThreadQueue::CheckDirect(MainThreadApi::Graphics, "Texture2D::~Texture2D");
	if (_givesTexelsAgain)
	{
		Locator::graphicsDevice::value().GetDataGivers().Remove(this);
	}
	if (IsValidHandle(_handle))
	{
		Locator::graphicsDevice::value().Destroy(_handle);
	}
}

void Texture2D::Create(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format, Wrapping wrapping, Filter filter,
                       const void* memory) noexcept
{
	CreateWithinFrame(width, height, layers, format, wrapping, filter, memory);
}

void Texture2D::CreateWithinFrame(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format, Wrapping wrapping,
                                  Filter filter, const void* memory) noexcept
{
	uint64_t flags = texture_flags::k_None;
	switch (wrapping)
	{
	case Wrapping::ClampEdge:
		flags |= texture_flags::k_ClampU | texture_flags::k_ClampV;
		break;
	case Wrapping::ClampBorder:
		flags |= texture_flags::k_BorderU | texture_flags::k_BorderV;
		break;
	case Wrapping::Repeat:
		break;
	case Wrapping::MirroredRepeat:
		flags |= texture_flags::k_MirrorU | texture_flags::k_MirrorV;
		break;
	}
	switch (filter)
	{
	case Filter::Nearest:
		flags |= texture_flags::k_Point;
		break;
	case Filter::Linear:
		break;
	default:
		assert(false);
	}
	// The size of the texture is known at once. The graphics library makes the texture on the main thread: a turn on
	// another thread gives that work to the main thread, which makes the texture before the next draw.
	Describe(width, height, layers, format);
	const auto* texels = static_cast<const DeviceMemory*>(memory);
	const auto bytes = texels != nullptr ? std::span<const uint8_t>(Locator::graphicsDevice::value().Bytes(texels))
	                                     : std::span<const uint8_t> {};
	_drawKey = draw_order::TextureKey(_name, width, height, layers, static_cast<uint32_t>(format), bytes);
	PostToMainThread(MainThreadApi::Graphics, [this, width, height, layers, format, flags, texels] {
		if (texels != nullptr)
		{
			UploadPacer::Pace(static_cast<uint32_t>(Locator::graphicsDevice::value().Bytes(texels).size()));
		}
		const auto& device = Locator::graphicsDevice::value();
		_handle = device.CreateTexture2D(width, height, layers, format, flags, texels);
		// Out of textures, it isn't made: only one that is can be named
		if (IsValidHandle(_handle))
		{
			device.SetName(_handle, _name);
		}
	});
}

void Texture2D::Describe(uint16_t width, uint16_t height, uint16_t layers, TextureFormat format) noexcept
{
	const auto size = CalculateTextureSize(width, height, layers, format);
	_resolution = glm::u16vec2(size.width, size.height);
	_numLayers = size.layers;
	_format = format;
	_stride = static_cast<uint16_t>(size.width * size.bitsPerPixel / 8);
	_storageSize = size.storageSize;
}

void Texture2D::Update(const void* data, uint32_t size) const
{
	UpdateLayerFromMemory(0, Locator::graphicsDevice::value().Copy(data, size), size);
}

void Texture2D::UpdateLayerRegion(uint16_t layer, glm::u16vec2 origin, glm::u16vec2 size, const void* data,
                                  uint32_t bytes) const
{
	const auto* memory = Locator::graphicsDevice::value().Copy(data, bytes);
	PostToMainThread(MainThreadApi::Graphics, [this, layer, origin, size, memory] {
		Locator::graphicsDevice::value().UpdateTexture2D(_handle, layer, origin, size, memory);
	});
}

void Texture2D::SetTexelsGivenAgain() const
{
	PostToMainThread(MainThreadApi::Graphics, [this] {
		if (IsValidHandle(_handle))
		{
			Locator::graphicsDevice::value().SetTexelsGivenAgain(_handle);
		}
	});
}

void Texture2D::SetTexelSource(TexelSource source)
{
	if (!Locator::graphicsDevice::has_value() || !source)
	{
		return;
	}
	_source = std::move(source);
	PostToMainThread(MainThreadApi::Graphics, [this] {
		// A texture of data only, or one that the device could not make, has no texels on the device
		if (!IsValidHandle(_handle))
		{
			return;
		}
		auto& device = Locator::graphicsDevice::value();
		device.SetTexelsGivenAgain(_handle);
		device.GetDataGivers().Add(this, [this](resources::Rereads& rereads) {
			try
			{
				GiveTexelsAgain(_source(rereads));
			}
			catch (const std::exception& error)
			{
				if (const auto logger = spdlog::get("graphics"))
				{
					logger->error("{}: the texels cannot be read again: {}", _name, error.what());
				}
			}
		});
		_givesTexelsAgain = true;
	});
}

void Texture2D::GiveTexelsAgain(std::span<const uint8_t> texels) const
{
	if (_numLayers == 0 || texels.size() < _storageSize)
	{
		if (const auto logger = spdlog::get("graphics"))
		{
			logger->error("{}: {} bytes of texels read again, {} bytes expected", _name, texels.size(), _storageSize);
		}
		return;
	}
	const auto layerBytes = static_cast<uint32_t>(texels.size() / _numLayers);
	for (uint16_t layer = 0; layer < _numLayers; ++layer)
	{
		UpdateLayer(layer, texels.data() + (static_cast<size_t>(layer) * layerBytes), layerBytes);
	}
}

void Texture2D::UpdateLayer(uint16_t layer, const void* data, uint32_t size) const
{
	UpdateLayerFromMemory(layer, Locator::graphicsDevice::value().Copy(data, size), std::nullopt);
}

void Texture2D::UpdateLayerFromMemory(uint16_t layer, const void* memory) const
{
	UpdateLayerFromMemory(layer, memory, std::nullopt);
}

void Texture2D::UpdateLayersFromMemory(uint16_t firstLayer, uint16_t count, const void* memory) const
{
	const auto* texels = static_cast<const DeviceMemory*>(memory);
	PostToMainThread(MainThreadApi::Graphics, [this, firstLayer, count, texels] {
		Locator::graphicsDevice::value().UpdateTexture2DLayers(_handle, firstLayer, count, _resolution, texels);
	});
}

void Texture2D::UpdateLayerFromMemory(uint16_t layer, const void* memory, std::optional<uint32_t> paced) const
{
	const auto* texels = static_cast<const DeviceMemory*>(memory);
	PostToMainThread(MainThreadApi::Graphics, [this, layer, texels, paced] {
		if (paced.has_value())
		{
			UploadPacer::Pace(*paced);
		}
		Locator::graphicsDevice::value().UpdateTexture2D(_handle, layer, glm::u16vec2(0, 0), _resolution, texels);
	});
}

void Texture2D::DumpTexture() const
{
	assert(!_name.empty());
	if (!Locator::graphicsDevice::has_value())
	{
		return;
	}
	const auto& device = Locator::graphicsDevice::value();
	std::vector<uint8_t> pixels;
	pixels.resize(_storageSize);
	// A read gives one layer
	for (uint16_t i = 0; i < _numLayers; ++i)
	{
		device.ReadTexture(_handle, i, &pixels[static_cast<size_t>(i) * _stride * _resolution.y]);
	}
	device.Frame();
	// TODO(bwrsandman): get the number of components from _info.format
	const auto numComponents = 4u;
	for (uint16_t i = 0; i < _numLayers; ++i)
	{
		auto filename = "dump/" + _name + "_" + std::to_string(i) + ".png";
		SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Writing texture layer {} to {}.", i, filename.c_str());
		auto* currentPixels = &pixels[i * _stride * _resolution.y];
		auto writeResult =
		    stbi_write_png(filename.c_str(), _resolution.x, _resolution.y, numComponents, currentPixels, _stride);
		if (writeResult == 0)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "Writing texture to {} failed!", filename.c_str());
			break;
		}
	}
}

} // namespace openblack::graphics
