/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Resources/Loaders.h"

#include <cmath>
#include <cstring>

#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <BinkFile.h>
#include <CM2File.h>
#include <DanceFile.h>
#include <DanceShapeFile.h>
#include <EDTFile.h>
#include <EXCFile.h>
#include <GLWFile.h>
#include <GestureFile.h>
#include <HNDFile.h>
#include <HelpDudeFile.h>
#include <L3DFile.h>
#include <MorphFile.h>
#include <OnlineMapThumbnail.h>
#include <PackFile.h>
#include <ParticleFile.h>
#include <PhysicsConstantsFile.h>
#include <RawImage.h>
#include <SASFile.h>
#include <StackedBitmap.h>
#include <entt/core/hashed_string.hpp>
#include <spdlog/spdlog.h>

#include "3D/L3DMesh.h"
#include "3D/LandLightTable.h"
#include "3D/LandMask.h"
#include "3D/Light.h"
#include "3D/LowResolutionTextures.h"
#include "3D/SkyDome.h"
#include "3D/SkyPicturePack.h"
#include "Common/Bitmap16B.h"
#include "Common/PlayerProfiles.h"
#include "Common/StringUtils.h"
#include "Common/Zip.h"
#include "ECS/Components/Player.h"
#include "ECS/CreatureMindLimitsRule.h"
#include "FileSystem/FileSystemInterface.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Graphics/Texture2D.h"
#include "Gui/LandThumbnail.h"
#include "Help/AdvisorModel.h"
#include "Locator.h"
#include "Physics/Materials.h"
#include "Resources/Rereads.h"
#include "Sound/ClipSounds.h"
#include "Sound/MusicTimingFile.h"
#include "Sound/SoundDecoder.h"

using namespace openblack;
using namespace openblack::filesystem;
using namespace openblack::resources;

namespace
{
/// What the loaders make from the data that they read. A world with no configuration makes the objects on the graphics
/// device.
[[nodiscard]] graphics::UploadMode Uploads()
{
	return graphics::ConfiguredUploads();
}

[[nodiscard]] bool KeepsDataOnly()
{
	return Uploads() == graphics::UploadMode::DataOnly;
}

/// The side and the channels of a raw picture, from the number of its bytes
struct RawShape
{
	uint16_t side;
	size_t channels;
};

[[nodiscard]] RawShape RawShapeOf(size_t bytes)
{
	constexpr std::array<uint16_t, 10> k_Sides = {{1024, 512, 256, 128, 64, 40, 32, 14, 12, 6}};

	const auto side = std::ranges::find_if(k_Sides, [bytes](uint16_t candidate) {
		const auto pixels = static_cast<size_t>(candidate) * candidate;
		return bytes == pixels || bytes == 3 * pixels;
	});
	if (side == k_Sides.end())
	{
		throw std::runtime_error("Unable to load texture: Ambiguous size and format: " + std::to_string(bytes));
	}
	return {.side = *side, .channels = bytes / (static_cast<size_t>(*side) * *side)};
}

/// The texels of a raw picture as its texture keeps them, at the depth of colour that the game gives the picture
[[nodiscard]] std::vector<uint8_t> RawTexels(std::vector<uint8_t> data, size_t channels, graphics::texel_depth::Depth depth)
{
	if (depth == graphics::texel_depth::Depth::FiveBits)
	{
		const auto packed = graphics::texel_depth::PackRgb555(data, channels);
		const auto* first = reinterpret_cast<const uint8_t*>(packed.data());
		return {first, first + (packed.size() * sizeof(packed[0]))};
	}
	graphics::texel_depth::Reduce(data, depth);
	return data;
}

/// The texels of a picture and its alpha picture, at half their size when `halve` is true. The side changes to the
/// side of the texels.
[[nodiscard]] std::vector<uint8_t> TexelsWithAlpha(std::vector<uint8_t> colourBytes, std::vector<uint8_t> alphaBytes,
                                                   uint16_t& side, bool halve, const std::filesystem::path& rawTexturePath)
{
	// At half its size the picture and its alpha each take every second texel of each second row
	if (halve)
	{
		auto halfColours = low_resolution_textures::Halve(colourBytes, side);
		auto halfAlpha = low_resolution_textures::Halve(alphaBytes, side);
		if (!halfColours || !halfAlpha)
		{
			throw std::runtime_error("Unexpected size of " + rawTexturePath.string() + " or its alpha");
		}
		colourBytes = std::move(*halfColours);
		alphaBytes = std::move(*halfAlpha);
		side /= 2;
	}
	const auto colours = rawimage::DecodeRgb(colourBytes, side, side);
	const auto alpha = rawimage::DecodeGrey(alphaBytes, side, side);
	if (!colours || !alpha)
	{
		throw std::runtime_error("Unexpected size of " + rawTexturePath.string() + " or its alpha");
	}
	std::vector<uint8_t> texels;
	texels.reserve(colours->pixels.size() * 4);
	for (size_t i = 0; i < colours->pixels.size(); ++i)
	{
		const auto& rgb = colours->pixels.at(i);
		texels.insert(texels.end(), {rgb[0], rgb[1], rgb[2], alpha->pixels.at(i)});
	}
	graphics::texel_depth::Reduce(texels, graphics::texel_depth::Depth::FourBits);
	return texels;
}

/// Reads the files of the sky pack in a folder. An empty file counts as a missing file.
sky_picture_pack::Reader SkyPackReader(std::filesystem::path folder,
                                       std::function<std::vector<uint8_t>(const std::filesystem::path&)> readFile)
{
	return [folder = std::move(folder),
	        readFile = std::move(readFile)](std::string_view file) -> std::optional<std::vector<uint8_t>> {
		auto bytes = readFile(folder / file);
		if (bytes.empty())
		{
			return std::nullopt;
		}
		return bytes;
	};
}

/// The texels of the layers of 16-bit bitmaps, each at the given side
[[nodiscard]] std::vector<uint16_t>
BitmapLayerTexels(std::span<const std::filesystem::path> layerPaths, uint16_t side,
                  const std::function<std::vector<uint8_t>(const std::filesystem::path&)>& read,
                  const Texture2DLoader::BitmapStep& eachPicture)
{
	const size_t layerTexels = static_cast<size_t>(side) * side;
	std::vector<uint16_t> texels(layerTexels * layerPaths.size(), 0);
	for (size_t layer = 0; layer < layerPaths.size(); ++layer)
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading texture layer: {}", layerPaths[layer].generic_string());
		const auto data = read(layerPaths[layer]);
		Bitmap16B bitmap(data.data());
		if (eachPicture)
		{
			eachPicture(std::span(bitmap.Data(), static_cast<size_t>(bitmap.Width()) * bitmap.Height()), bitmap.Width(),
			            bitmap.Height());
		}
		const auto count = std::min(layerTexels, static_cast<size_t>(bitmap.Width()) * bitmap.Height());
		std::copy_n(bitmap.Data(), count, texels.begin() + static_cast<std::ptrdiff_t>(layer * layerTexels));
	}
	return texels;
}

/// The bytes of the texels of 16-bit bitmaps as their texture keeps them: as they are, or a byte for each channel on a
/// device without the 16-bit format
[[nodiscard]] std::vector<uint8_t> BitmapTextureBytes(const std::vector<uint16_t>& texels, bool deviceHas1555)
{
	if (deviceHas1555)
	{
		const auto* first = reinterpret_cast<const uint8_t*>(texels.data());
		return {first, first + (texels.size() * sizeof(texels[0]))};
	}
	std::vector<uint8_t> bytes(texels.size() * 4);
	for (size_t i = 0; i < texels.size(); ++i)
	{
		std::ranges::copy(Texel1555Bytes(texels[i]), bytes.begin() + static_cast<std::ptrdiff_t>(i * 4));
	}
	return bytes;
}
} // namespace

L3DLoader::result_type L3DLoader::operator()(FromBufferTag, const std::string& debugName,
                                             const std::vector<uint8_t>& data) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(debugName, false, Uploads());
	if (!mesh->LoadFromBuffer(data))
	{
		throw std::runtime_error("Unable to load mesh");
	}

	return mesh;
}

namespace
{
/// The bytes unzipped of the bytes of a .zzz file: its size unzipped, then the zipped data
std::vector<uint8_t> Unzipped(const std::vector<uint8_t>& file)
{
	uint32_t decompressedSize = 0;
	if (file.size() < sizeof(decompressedSize))
	{
		throw std::runtime_error("The zipped file is too small");
	}
	std::memcpy(&decompressedSize, file.data(), sizeof(decompressedSize));
	return zip::Inflate(std::vector<uint8_t>(file.begin() + sizeof(decompressedSize), file.end()), decompressedSize);
}

/// The bytes of a zipped .zzz file: its size unzipped, then the zipped data
std::vector<uint8_t> ReadZipped(const std::filesystem::path& path)
{
	auto stream = Locator::filesystem::value().Open(path, Stream::Mode::Read);
	uint32_t decompressedSize = 0;
	stream->Read(&decompressedSize);
	auto buffer = std::vector<uint8_t>(stream->Size() - sizeof(decompressedSize));
	stream->Read(buffer.data(), buffer.size());
	return zip::Inflate(buffer, decompressedSize);
}
} // namespace

L3DLoader::result_type L3DLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(path.stem().string(), false, Uploads());
	auto pathExt = string_utils::LowerCase(path.extension().string());

	if (pathExt == ".l3d")
	{
		if (!mesh->LoadFromFilesystem(path))
		{
			throw std::runtime_error("Unable to load mesh");
		}
	}
	else if (pathExt == ".zzz")
	{
		if (!mesh->LoadFromBuffer(ReadZipped(path)))
		{
			throw std::runtime_error("Unable to load decompressed mesh");
		}
	}

	// After a restore of the graphics device the mesh reads its file again
	mesh->SetFileSource([path, zipped = pathExt == ".zzz"](Rereads& rereads) {
		auto bytes = rereads.File(path);
		return zipped ? Unzipped(bytes) : bytes;
	});
	return mesh;
}

L3DLoader::result_type L3DLoader::operator()(FromDynamicFileTag, const std::string& debugName, const l3d::L3DFile& file) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(debugName, true, Uploads());
	if (!mesh->Load(file))
	{
		throw std::runtime_error("Unable to load mesh");
	}
	return mesh;
}

L3DLoader::result_type L3DLoader::operator()(FromPreparedDynamicTag, const std::string& debugName,
                                             graphics::PreparedL3DMesh prepared) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(debugName, true, Uploads());
	if (!mesh->Finish(std::move(prepared)))
	{
		throw std::runtime_error("Unable to load mesh");
	}
	return mesh;
}

L3DLoader::result_type L3DLoader::operator()(FromSharedPreparedDynamicTag, const std::string& debugName,
                                             const graphics::PreparedL3DMesh& prepared) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(debugName, true, Uploads());
	if (!mesh->FinishShared(prepared))
	{
		throw std::runtime_error("Unable to load mesh");
	}
	return mesh;
}

L3DLoader::result_type L3DLoader::operator()(FromSharedTag, std::shared_ptr<graphics::L3DMesh> shared) const
{
	return shared;
}

L3DLoader::result_type L3DLoader::operator()(FromMadeTag, const std::string& debugName, const graphics::L3DMesh& skinSource,
                                             std::span<const std::vector<graphics::L3DSubMesh::MadePrimitive>> subMeshes) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(debugName, false, Uploads());
	if (!mesh->LoadMade(skinSource, subMeshes))
	{
		throw std::runtime_error("Unable to make mesh");
	}
	return mesh;
}

L3DLoader::result_type L3DLoader::operator()(FromFileWithSkinsOfTag, const std::string& debugName, const l3d::L3DFile& file,
                                             const graphics::L3DMesh& skinSource) const
{
	auto mesh = std::make_shared<graphics::L3DMesh>(debugName, false, Uploads());
	if (!mesh->LoadWithSkinsOf(file, skinSource))
	{
		throw std::runtime_error("Unable to load mesh");
	}
	return mesh;
}

L3DFileLoader::result_type L3DFileLoader::operator()(FromFileTag, const l3d::L3DFile& file) const
{
	return std::make_shared<l3d::L3DFile>(file);
}

L3DFileLoader::result_type L3DFileLoader::operator()(FromCopyTag, std::shared_ptr<l3d::L3DFile> copy) const
{
	return copy;
}

L3DFileLoader::result_type L3DFileLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<l3d::L3DFile>();
	const auto result = string_utils::LowerCase(path.extension().string()) == ".zzz"
	                        ? file->Open(ReadZipped(path))
	                        : file->Open(Locator::filesystem::value().ReadAll(path));
	if (result != l3d::L3DResult::Success)
	{
		throw std::runtime_error("Unable to read L3D file: " + std::string(l3d::ResultToStr(result)));
	}
	return file;
}

Bitmap16BLoader::result_type Bitmap16BLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	const auto data = Locator::filesystem::value().ReadAll(path);
	return std::make_shared<Bitmap16B>(data.data());
}

ClipSoundsLoader::result_type ClipSoundsLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	const auto data = Locator::filesystem::value().ReadAll(path);
	const auto file = sas::Parse(data);
	return file.has_value() ? std::make_shared<audio::clip_sounds::ClipSoundTable>(*file)
	                        : std::make_shared<audio::clip_sounds::ClipSoundTable>();
}

ClipSoundsLoader::result_type ClipSoundsLoader::operator()(EmptyTag) const
{
	return std::make_shared<audio::clip_sounds::ClipSoundTable>();
}

MusicTimingLoader::result_type MusicTimingLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	const auto data = Locator::filesystem::value().ReadAll(path);
	auto timing = audio::ReadMusicTiming(data);
	return timing.has_value() ? std::make_shared<audio::MusicTiming>(std::move(*timing))
	                          : std::make_shared<audio::MusicTiming>();
}

MusicTimingLoader::result_type MusicTimingLoader::operator()(EmptyTag) const
{
	return std::make_shared<audio::MusicTiming>();
}

PhysicsMaterialsLoader::result_type PhysicsMaterialsLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	const auto data = Locator::filesystem::value().ReadAll(path);
	return std::make_shared<physics::MaterialTable>(physconst::Parse(data, physics::k_MaterialRows));
}

PhysicsMaterialsLoader::result_type PhysicsMaterialsLoader::operator()(EmptyTag) const
{
	return std::make_shared<physics::MaterialTable>();
}

LandLightPaletteLoader::result_type LandLightPaletteLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	return std::make_shared<LandLightPalette>(Locator::filesystem::value().ReadAll(path));
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromPackTag, const std::string& name,
                                                         const pack::G3DTexture& g3dTexture) const
{
	// some assumptions:
	// - no mipmaps
	// - no cubemap or volume textures
	// - always dxt1 or dxt3
	// - all are compressed
	auto texture2D = std::make_shared<graphics::Texture2D>(name);
	graphics::TextureFormat internalFormat;
	if (g3dTexture.ddsHeader.format.fourCC.data() == std::string("DXT1"))
	{
		internalFormat = graphics::TextureFormat::BlockCompression1;
	}
	else if (g3dTexture.ddsHeader.format.fourCC.data() == std::string("DXT3"))
	{
		internalFormat = graphics::TextureFormat::BlockCompression2;
	}
	else if (g3dTexture.ddsHeader.format.fourCC.data() == std::string("DXT5"))
	{
		internalFormat = graphics::TextureFormat::BlockCompression3;
	}
	else
	{
		throw std::runtime_error("Unsupported compressed texture format");
	}

	const auto width = static_cast<uint16_t>(g3dTexture.ddsHeader.width);
	const auto height = static_cast<uint16_t>(g3dTexture.ddsHeader.height);
	if (KeepsDataOnly())
	{
		texture2D->Describe(width, height, 1, internalFormat);
	}
	else
	{
		texture2D->Create(
		    width, height, 1, internalFormat, graphics::Wrapping::Repeat, graphics::Filter::Linear,
		    Locator::graphicsDevice::value().Copy(g3dTexture.ddsData.data(), static_cast<uint32_t>(g3dTexture.ddsData.size())));
	}
	// Its alpha as the game reads it into 4 bits a channel, which trees' shadows are cut out by
	const auto compression =
	    internalFormat == graphics::TextureFormat::BlockCompression1   ? graphics::tree_shadows::Compression::Dxt1
	    : internalFormat == graphics::TextureFormat::BlockCompression2 ? graphics::tree_shadows::Compression::Dxt3
	                                                                   : graphics::tree_shadows::Compression::Dxt5;
	texture2D->SetAlphaMask(graphics::tree_shadows::MaskOfCompressed(g3dTexture.ddsData, g3dTexture.ddsHeader.width,
	                                                                 g3dTexture.ddsHeader.height, compression));
	return texture2D;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromDiskTag, const std::filesystem::path& rawTexturePath,
                                                         graphics::texel_depth::Depth depth) const
{
	auto texture = (*this)(FromBufferTag {}, ("raw" / rawTexturePath.stem()).string(),
	                       Locator::filesystem::value().ReadAll(rawTexturePath), depth);
	// After a restore of the graphics device the texture reads its file again
	texture->SetTexelSource([rawTexturePath, depth](Rereads& rereads) {
		auto data = rereads.File(rawTexturePath);
		const auto shape = RawShapeOf(data.size());
		return RawTexels(std::move(data), shape.channels, depth);
	});
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromDiskHalvedTag, const std::filesystem::path& rawTexturePath,
                                                         graphics::texel_depth::Depth depth) const
{
	auto halved = low_resolution_textures::Halve(Locator::filesystem::value().ReadAll(rawTexturePath));
	if (!halved)
	{
		return (*this)(FromDiskTag {}, rawTexturePath, depth);
	}
	auto texture = (*this)(FromBufferTag {}, ("raw" / rawTexturePath.stem()).string(), std::move(*halved), depth);
	// After a restore of the graphics device the texture reads its file again and halves it again
	texture->SetTexelSource([rawTexturePath, depth](Rereads& rereads) {
		auto again = low_resolution_textures::Halve(rereads.File(rawTexturePath));
		if (!again)
		{
			throw std::runtime_error("Unexpected size of " + rawTexturePath.string());
		}
		const auto shape = RawShapeOf(again->size());
		return RawTexels(std::move(*again), shape.channels, depth);
	});
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromBufferTag, const std::string& name, std::vector<uint8_t> data,
                                                         graphics::texel_depth::Depth depth) const
{
	const auto [side, channels] = RawShapeOf(data.size());

	auto texture = std::make_shared<graphics::Texture2D>(name);
	if (depth == graphics::texel_depth::Depth::FiveBits)
	{
		if (KeepsDataOnly())
		{
			texture->Describe(side, side, 1, graphics::TextureFormat::BGR5A1);
			return texture;
		}
		const auto packed = RawTexels(std::move(data), channels, depth);
		texture->Create(side, side, 1, graphics::TextureFormat::BGR5A1, graphics::Wrapping::Repeat, graphics::Filter::Linear,
		                Locator::graphicsDevice::value().Copy(packed.data(), static_cast<uint32_t>(packed.size())));
		return texture;
	}
	// The small grey images that the game also reads itself keep their texels as the file has them
	std::vector<uint8_t> kept;
	if (channels == 1 && side <= streamed_art::k_LargestKeptSide)
	{
		kept.assign(data.begin(), data.end());
	}
	texture->SetTexels(std::move(kept));
	const auto format = channels == 3 ? graphics::TextureFormat::RGB8 : graphics::TextureFormat::R8;
	if (KeepsDataOnly())
	{
		texture->Describe(side, side, 1, format);
		return texture;
	}
	const auto texels = RawTexels(std::move(data), channels, depth);
	texture->Create(side, side, 1, format, graphics::Wrapping::Repeat, graphics::Filter::Linear,
	                Locator::graphicsDevice::value().Copy(texels.data(), static_cast<uint32_t>(texels.size())));
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromDiskKeptTag, const std::filesystem::path& rawTexturePath) const
{
	auto texture = std::make_shared<graphics::Texture2D>(("source" / rawTexturePath.stem()).string());
	texture->SetTexels(Locator::filesystem::value().ReadAll(rawTexturePath));
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(StandInTag, streamed_art::TextureKind kind) const
{
	auto texture =
	    std::make_shared<graphics::Texture2D>(kind == streamed_art::TextureKind::Colour ? "StandInColour" : "StandInAlpha");
	constexpr auto k_Side = streamed_art::k_StandInSide;
	if (KeepsDataOnly())
	{
		texture->Describe(k_Side, k_Side, 1, graphics::TextureFormat::RGBA8);
		return texture;
	}
	const auto texels = streamed_art::StandInTexels(kind);
	texture->Create(k_Side, k_Side, 1, graphics::TextureFormat::RGBA8, graphics::Wrapping::Repeat, graphics::Filter::Linear,
	                Locator::graphicsDevice::value().Copy(texels.data(), static_cast<uint32_t>(texels.size())));
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromMadeTag, const std::string& name, std::vector<uint8_t> data,
                                                         graphics::texel_depth::Depth depth) const
{
	const auto made = std::make_shared<const std::vector<uint8_t>>(data);
	auto texture = (*this)(FromBufferTag {}, name, std::move(data), depth);
	if (KeepsDataOnly())
	{
		return texture;
	}
	// No file holds these bytes, thus the texture keeps them and gives its texels again from them after a restore
	texture->SetTexelSource([made, depth](Rereads&) {
		const auto shape = RawShapeOf(made->size());
		return RawTexels(*made, shape.channels, depth);
	});
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromDiskWithAlphaTag tag, const std::filesystem::path& rawTexturePath,
                                                         const std::filesystem::path& alphaPath, uint16_t side,
                                                         bool halve) const
{
	return (*this)(tag, rawTexturePath, alphaPath, side, halve, graphics::Wrapping::Repeat);
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromDiskWithAlphaTag, const std::filesystem::path& rawTexturePath,
                                                         const std::filesystem::path& alphaPath, uint16_t side, bool halve,
                                                         graphics::Wrapping wrapping) const
{
	auto& fileSystem = Locator::filesystem::value();
	const auto fileSide = side;
	const auto texels =
	    TexelsWithAlpha(fileSystem.ReadAll(rawTexturePath), fileSystem.ReadAll(alphaPath), side, halve, rawTexturePath);
	auto texture = std::make_shared<graphics::Texture2D>(("raw" / rawTexturePath.stem()).string() + "+alpha");
	if (KeepsDataOnly())
	{
		texture->Describe(side, side, 1, graphics::TextureFormat::RGBA8);
		return texture;
	}
	texture->Create(side, side, 1, graphics::TextureFormat::RGBA8, wrapping, graphics::Filter::Linear,
	                Locator::graphicsDevice::value().Copy(texels.data(), static_cast<uint32_t>(texels.size())));
	// After a restore of the graphics device the texture reads its two files again
	texture->SetTexelSource([rawTexturePath, alphaPath, fileSide, halve](Rereads& rereads) {
		auto side = fileSide;
		return TexelsWithAlpha(rereads.File(rawTexturePath), rereads.File(alphaPath), side, halve, rawTexturePath);
	});
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromBitmapLayersTag, const std::string& name,
                                                         std::span<const std::filesystem::path> layerPaths, uint16_t side,
                                                         const BitmapStep& eachPicture) const
{
	auto& fileSystem = Locator::filesystem::value();
	const auto read = [&fileSystem](const std::filesystem::path& path) { return fileSystem.ReadAll(path); };
	const auto texels = BitmapLayerTexels(layerPaths, side, read, eachPicture);
	auto texture = std::make_shared<graphics::Texture2D>(name);
	const auto layers = static_cast<uint16_t>(layerPaths.size());
	if (KeepsDataOnly())
	{
		texture->Describe(side, side, layers, graphics::TextureFormat::BGR5A1);
		return texture;
	}
	const bool deviceHas1555 =
	    Locator::graphicsDevice::value().HasTextureFormat(graphics::TextureFormat::BGR5A1, graphics::TextureUse::Texture2D);
	if (!deviceHas1555)
	{
		// A device without the 16-bit format (WebGL 2) gets a byte for each channel
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The device has no 16-bit texture format: {} keeps a byte for each channel",
		                   name);
	}
	const auto bytes = BitmapTextureBytes(texels, deviceHas1555);
	texture->Create(side, side, layers, deviceHas1555 ? graphics::TextureFormat::BGR5A1 : graphics::TextureFormat::RGBA8,
	                graphics::Wrapping::ClampEdge, graphics::Filter::Linear,
	                Locator::graphicsDevice::value().Copy(bytes.data(), static_cast<uint32_t>(bytes.size())));
	// After a restore of the graphics device the texture reads its bitmaps again
	texture->SetTexelSource([paths = std::vector<std::filesystem::path>(layerPaths.begin(), layerPaths.end()), side,
	                         deviceHas1555, eachPicture](Rereads& rereads) {
		const auto again = BitmapLayerTexels(
		    paths, side, [&rereads](const std::filesystem::path& path) { return rereads.File(path); }, eachPicture);
		return BitmapTextureBytes(again, deviceHas1555);
	});
	return texture;
}

Texture2DLoader::result_type Texture2DLoader::operator()(FromSkyPackTag, const std::string& name,
                                                         const std::filesystem::path& folder) const
{
	auto& fileSystem = Locator::filesystem::value();
	const auto largestTexture = KeepsDataOnly() ? sky_picture_pack::k_LargestSide * sky_picture_pack::k_TargetSides
	                                            : Locator::graphicsDevice::value().MaxTextureSize();
	auto loaded = sky_picture_pack::Load(SkyPackReader(folder,
	                                                   [&fileSystem](const std::filesystem::path& path) {
		                                                   return fileSystem.Exists(path) ? fileSystem.ReadAll(path)
		                                                                                  : std::vector<uint8_t> {};
	                                                   }),
	                                     largestTexture);
	if (!loaded.pack.has_value())
	{
		const auto problem = loaded.problem.value_or(sky_picture_pack::Problem::MissingPicture);
		throw std::runtime_error(std::string(sky_picture_pack::Describe(problem)) + ": " +
		                         sky_picture_pack::PictureFiles().at(loaded.picture));
	}
	const auto side = static_cast<uint16_t>(loaded.pack->side);
	const auto layers = static_cast<uint16_t>(sky_dome::k_Pictures);
	// A pack with pictures of 16 bits for each channel keeps all their steps as half floats
	const auto format = loaded.pack->halfFloats ? graphics::TextureFormat::RGBA16F : graphics::TextureFormat::RGBA8;
	auto texture = std::make_shared<graphics::Texture2D>(name);
	if (KeepsDataOnly())
	{
		texture->Describe(side, side, layers, format);
		return texture;
	}
	const auto& texels = loaded.pack->texels;
	texture->Create(side, side, layers, format, graphics::Wrapping::ClampEdge, graphics::Filter::Linear,
	                Locator::graphicsDevice::value().Copy(texels.data(), static_cast<uint32_t>(texels.size())));
	// After a restore of the graphics device the texture reads its pictures again
	texture->SetTexelSource([folder, largestTexture](Rereads& rereads) {
		auto again = sky_picture_pack::Load(
		    SkyPackReader(folder, [&rereads](const std::filesystem::path& path) { return rereads.File(path); }),
		    largestTexture);
		return again.pack.has_value() ? std::move(again.pack->texels) : std::vector<uint8_t> {};
	});
	return texture;
}

L3DAnimLoader::result_type L3DAnimLoader::operator()(FromBufferTag, const std::vector<uint8_t>& data) const
{
	auto animation = std::make_shared<L3DAnim>();
	animation->LoadFromBuffer(data);
	return animation;
}

L3DAnimLoader::result_type L3DAnimLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto animation = std::make_shared<L3DAnim>();

	if (!animation->LoadFromFilesystem(path))
	{
		throw std::runtime_error("Unable to load animation");
	}

	return animation;
}

LevelLoader::result_type LevelLoader::operator()(FromDiskTag, const std::filesystem::path& path, Level::LandType landType) const
{
	return std::make_shared<Level>(Level::ParseLevel(path, landType));
}

CreatureMindLoader::result_type CreatureMindLoader::operator()(FromDiskTag, const std::filesystem::path& creatureMindPath) const
{
	auto mind = std::make_shared<creature::CreatureMind>();
	// Each game reads the mind files of its own versions
	const auto limits = ecs::CreatureMindLimits();
	mind->result = creaturemind::ReadFile(creatureMindPath, mind->data, creaturemind::MindNames::Always, limits);
	if (!mind->Loaded())
	{
		const auto why = ecs::IsleSpeciesRefusal(mind->data.speciesRow, mind->result, limits);
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "Creature mind {}: {}", player_profiles::PathForLog(creatureMindPath),
		                   why.value_or(creaturemind::ResultToStr(mind->result)));
	}
	return mind;
}

namespace
{
using CreatureRig = creature::CreatureRig;

/// A triangle of a mesh's first submesh, as the creature file names it: its primitive and the vertices and vertex
/// groups counted in it
struct TriangleRef
{
	std::array<const l3d::L3DVertex*, 3> vertices;
	std::array<uint32_t, 3> bones;
	uint32_t skinId;
};

std::optional<TriangleRef> FindTriangle(const l3d::L3DFile& file, const morph::MeshIntersect& intersect)
{
	if (file.GetSubmeshHeaders().empty())
	{
		return std::nullopt;
	}
	const auto primitives = file.GetPrimitiveSpan(0);
	if (intersect.primitive >= primitives.size())
	{
		return std::nullopt;
	}
	uint32_t vertexOffset = 0;
	uint32_t groupOffset = 0;
	for (uint32_t i = 0; i < intersect.primitive; ++i)
	{
		vertexOffset += primitives[i].numVertices;
		groupOffset += primitives[i].numGroups;
	}
	const auto& primitive = primitives[intersect.primitive];
	const auto vertices = file.GetVertexSpan(0);
	const auto groups = file.GetVertexGroupSpan(0);
	TriangleRef triangle {.vertices = {}, .bones = {}, .skinId = primitive.material.skinID};
	for (size_t i = 0; i < 3; ++i)
	{
		const auto vertex = intersect.vertices.at(i);
		const auto group = intersect.vertexGroups.at(i);
		if (vertex >= primitive.numVertices || vertexOffset + vertex >= vertices.size())
		{
			return std::nullopt;
		}
		triangle.vertices.at(i) = &vertices[vertexOffset + vertex];
		// Meshes without bones place every vertex with the first
		triangle.bones.at(i) =
		    group < primitive.numGroups && groupOffset + group < groups.size() ? groups[groupOffset + group].boneIndex : 0;
	}
	return triangle;
}

std::optional<CreatureRig::Eyes> LoadEyes(const morph::CreatureEyes& eyes,
                                          const std::array<std::optional<l3d::L3DFile>, CreatureRig::k_MeshCount>& meshes)
{
	const auto& base = meshes.front();
	if (!base.has_value())
	{
		return std::nullopt;
	}
	CreatureRig::Eyes result {
	    .scale = eyes.scale,
	    .points = {},
	    .lidAngles = {.open = eyes.lidAngles[0][1], .closed = eyes.lidAngles[1][1], .calm = eyes.lidAngles[2][1]},
	};
	for (size_t p = 0; p < eyes.points.size(); ++p)
	{
		const auto& source = eyes.points.at(p);
		auto& point = result.points.at(p);
		point = {.enabled = false,
		         .depth = source.depth,
		         .vertices = {},
		         .bones = {},
		         .u = source.intersect.u,
		         .v = source.intersect.v,
		         .skinId = 0,
		         .skinPoint = glm::vec2(0.0f)};
		if (!source.enabled)
		{
			continue;
		}
		const auto baseTriangle = FindTriangle(*base, source.intersect);
		if (!baseTriangle)
		{
			continue;
		}
		point.enabled = true;
		point.bones = baseTriangle->bones;
		for (size_t m = 0; m < meshes.size(); ++m)
		{
			// Variants share the base's vertices and their order; a missing one is the base
			const auto triangle = meshes.at(m).has_value() ? FindTriangle(*meshes.at(m), source.intersect) : std::nullopt;
			const auto& from = triangle ? *triangle : *baseTriangle;
			for (size_t i = 0; i < 3; ++i)
			{
				const auto& position = from.vertices.at(i)->position;
				point.vertices.at(m).at(i) = glm::vec3(position.x, position.y, position.z);
			}
		}
		const auto uvOf = [&baseTriangle](size_t i) {
			const auto& coordinate = baseTriangle->vertices.at(i)->texCoord;
			return glm::vec2(coordinate.x, coordinate.y);
		};
		point.skinId = baseTriangle->skinId;
		point.skinPoint = creature_skin::SkinPoint(uvOf(0), uvOf(1), uvOf(2), point.u, point.v);
	}
	return result;
}
/// A triangle's vertices in every mesh, in the space of the bone that moves each, and those bones. Variants share the
/// base's vertices and their order; a missing one is the base.
struct MeshTriangle
{
	std::array<std::array<glm::vec3, 3>, CreatureRig::k_MeshCount> vertices;
	std::array<uint32_t, 3> bones;
};

std::optional<MeshTriangle> TriangleInMeshes(const morph::MeshIntersect& intersect,
                                             const std::array<std::optional<l3d::L3DFile>, CreatureRig::k_MeshCount>& meshes)
{
	const auto& base = meshes.front();
	const auto baseTriangle = base.has_value() ? FindTriangle(*base, intersect) : std::nullopt;
	if (!baseTriangle)
	{
		return std::nullopt;
	}
	MeshTriangle result {.vertices = {}, .bones = baseTriangle->bones};
	for (size_t m = 0; m < meshes.size(); ++m)
	{
		const auto triangle = meshes.at(m).has_value() ? FindTriangle(*meshes.at(m), intersect) : std::nullopt;
		const auto& from = triangle ? *triangle : *baseTriangle;
		for (size_t i = 0; i < 3; ++i)
		{
			const auto& position = from.vertices.at(i)->position;
			result.vertices.at(m).at(i) = glm::vec3(position.x, position.y, position.z);
		}
	}
	return result;
}

std::vector<CreatureRig::HairGroup> LoadHair(std::span<const morph::HairGroup> groups,
                                             const std::array<std::optional<l3d::L3DFile>, CreatureRig::k_MeshCount>& meshes)
{
	std::vector<CreatureRig::HairGroup> result;
	for (const auto& group : groups)
	{
		// A group without segments has no strands to draw
		if (group.header.segmentCount == 0 || group.hairs.empty())
		{
			continue;
		}
		auto& hair = result.emplace_back();
		hair.segmentCount = group.header.segmentCount;
		hair.textured = group.header.mappingIndex == 1;
		for (size_t v = 0; v < hair.looks.size(); ++v)
		{
			const auto& variant = group.header.variants.at(v);
			hair.looks.at(v) = {
			    .colour = {variant.red, variant.green, variant.blue},
			    .length = variant.length,
			    .damping = variant.damping,
			    .stiffness = variant.stiffness,
			    .thickness = variant.thickness,
			};
		}
		for (const auto& source : group.hairs)
		{
			const auto triangle = TriangleInMeshes(source.intersection, meshes);
			if (!triangle)
			{
				continue;
			}
			CreatureRig::HairStrand strand {
			    .turned = (source.flags & 1u) != 0,
			    .angles = {},
			    .vertices = triangle->vertices,
			    .bones = triangle->bones,
			    .u = source.intersection.u,
			    .v = source.intersection.v,
			};
			for (size_t v = 0; v < strand.angles.size(); ++v)
			{
				const auto& angles = source.angles.at(v);
				strand.angles.at(v) = glm::vec3(angles[0], angles[1], angles[2]);
			}
			hair.strands.push_back(strand);
		}
		if (hair.strands.empty())
		{
			result.pop_back();
		}
	}
	return result;
}
} // namespace

CreatureRigLoader::result_type CreatureRigLoader::operator()(FromBufferTag, const std::vector<uint8_t>& block,
                                                             const std::filesystem::path& specDirectory,
                                                             const std::filesystem::path& meshDirectory,
                                                             const std::filesystem::path& femaleMesh) const
{
	morph::MorphFile file;
	const auto result = file.Open(block, specDirectory);
	if (result != morph::MorphResult::Success)
	{
		throw std::runtime_error("Unable to read creature animations: " + std::string(morph::ResultToStr(result)));
	}

	auto rig = std::make_shared<CreatureRig>();
	const auto& header = file.GetHeader();
	rig->baseMeshName = header.baseMeshName.data();
	std::array<std::string, CreatureRig::k_MeshCount> meshNames;
	meshNames.front() = rig->baseMeshName;
	rig->hasMesh.front() = true;
	for (size_t i = 0; i < header.variantMeshNames.size(); ++i)
	{
		meshNames.at(i + 1) = header.variantMeshNames.at(i).data();
		rig->hasMesh.at(i + 1) = !meshNames.at(i + 1).empty();
	}

	size_t animationCount = 0;
	for (const auto& set : file.GetAnimationSpecs().animationSets)
	{
		animationCount += set.animations.size();
		for (const auto& line : set.animations)
		{
			rig->specLines.push_back({.name = line.name, .type = static_cast<char>(line.type), .set = set.name});
		}
	}
	for (size_t mesh = 0; mesh < CreatureRig::k_AnimatedMeshCount; ++mesh)
	{
		auto& animations = rig->animations.at(mesh);
		animations.resize(animationCount);
		for (size_t i = 0; i < animationCount; ++i)
		{
			const auto* source =
			    mesh == 0 ? file.GetBaseAnimation(i) : file.GetVariantAnimation(static_cast<uint32_t>(mesh - 1), i);
			if (source != nullptr && !source->keyframes.empty())
			{
				animations[i] = skeletal_animation::FromMorph(*source);
			}
		}
	}

	rig->meshNames = meshNames;

	// The sounds on moments of the animations
	const auto& extraData = file.GetExtraData();
	rig->soundEvents.resize(extraData.size());
	for (size_t i = 0; i < extraData.size(); ++i)
	{
		for (const auto& data : extraData[i])
		{
			rig->soundEvents[i].push_back({
			    .kind = static_cast<creature_audio::EventKind>(data.type),
			    .timeMs = static_cast<int32_t>(data.frame),
			    .action = static_cast<audio::SoundAction>(data.action),
			    .mode = static_cast<int32_t>(data.mode),
			});
		}
	}
	rig->soundObject = static_cast<int32_t>(file.GetHairHeader().soundObject);
	rig->soundBankName = file.GetSoundBankName();
	rig->leashBone = file.GetLeashBone();
	if (const auto& points = file.GetCreatureActionPoints(); points.has_value() && points->rightEye >= 0)
	{
		rig->rightEye = static_cast<uint32_t>(points->rightEye);
	}
	if (const auto& blows = file.GetCreatureBlows(); blows.has_value())
	{
		auto& types = rig->blowWoundTypes.emplace();
		std::ranges::transform(*blows, types.begin(), [](const morph::CreatureBlow& blow) { return blow.woundType; });
		auto& strikes = rig->blowStrikes.emplace();
		std::ranges::transform(*blows, strikes.begin(), [](const morph::CreatureBlow& blow) {
			return CreatureRig::BlowStrike {.landMs = blow.landTime, .bone = blow.strikingBone};
		});
	}
	rig->fileTail = file.GetCreatureTail();
	rig->creatureVersion = file.GetCreatureVersion();

	if (const auto& sites = file.GetTattooSites(); sites.has_value())
	{
		auto& tattooSites = rig->tattooSites.emplace();
		for (size_t i = 0; i < tattooSites.size(); ++i)
		{
			const auto& site = sites->at(i);
			tattooSites.at(i) = {
			    .enabled = site.enabled,
			    .u = site.u,
			    .v = site.v,
			    .skin = site.skin,
			    .size = site.size,
			    .mirror = site.mirror,
			    .rotation = static_cast<uint8_t>(site.rotation & 3u),
			};
		}
	}

	// The bones it acts with and when its object animations take hold or let go
	if (const auto& points = file.GetCreatureActionPoints(); points.has_value())
	{
		const std::array bones {points->rightHand, points->rightFoot, points->rightArmpit,
		                        points->belly,     points->head,      points->groin};
		if (std::ranges::all_of(bones, [](int32_t bone) { return bone >= 0; }))
		{
			const auto bone = [](int32_t value) { return static_cast<uint32_t>(value); };
			const auto ms = [](int32_t value) { return static_cast<float>(std::max(value, 0)); };
			rig->actionPoints = CreatureRig::ActionPoints {
			    .rightHand = bone(points->rightHand),
			    .rightFoot = bone(points->rightFoot),
			    .rightArmpit = bone(points->rightArmpit),
			    .belly = bone(points->belly),
			    .head = bone(points->head),
			    .groin = bone(points->groin),
			    .pickUpMs = ms(points->pickUpTime),
			    .destroyMs = ms(points->destroyTime),
			    .discardMs = ms(points->discardTime),
			    .eatMs = ms(points->eatTime),
			    .throwMs = ms(points->throwTime),
			    .bowlMs = ms(points->bowlTime),
			    .putDownMs = ms(points->putDownTime),
			    .catchMs = ms(points->catchTimes[1]),
			    .takeFromHandMs = ms(points->catchTimes[0]),
			    .kickMs = ms(points->kickTime),
			    .pointMs = ms(points->pointTime),
			};
		}
	}

	if (const auto& points = file.GetCreatureActionPoints(); points.has_value() && points->kissTime >= 0)
	{
		rig->kissMs = static_cast<float>(points->kissTime);
	}
	rig->danceMoveFactors = file.GetDanceMoveFactors();

	// The eyes, the hair, the point that kisses and the point that sick comes out of sit on triangles of the meshes
	const auto& eyes = file.GetCreatureEyes();
	const auto& kiss = file.GetCreatureKissPoint();
	const auto& puke = file.GetCreaturePukePoint();
	if (eyes.has_value() || !file.GetHairGroups().empty() || kiss.has_value() || puke.has_value())
	{
		auto& fileSystem = Locator::filesystem::value();
		std::array<std::optional<l3d::L3DFile>, CreatureRig::k_MeshCount> meshes;
		for (size_t i = 0; i < meshNames.size(); ++i)
		{
			// The body file can give the name in another letter case than the file on the disk
			const auto path = filesystem::FileSystemInterface::PathInAnyCase(meshDirectory, meshNames.at(i) + ".l3d");
			if (meshNames.at(i).empty() || !fileSystem.Exists(path))
			{
				continue;
			}
			auto& mesh = meshes.at(i).emplace();
			if (mesh.Open(fileSystem.ReadAll(path)) != l3d::L3DResult::Success)
			{
				meshes.at(i).reset();
			}
		}
		if (eyes.has_value())
		{
			rig->eyes = LoadEyes(*eyes, meshes);
		}
		rig->hairGroups = LoadHair(file.GetHairGroups(), meshes);
		// The mesh of a female creature has the triangles of the base mesh of the species in the same order
		if (!femaleMesh.empty())
		{
			std::array<std::optional<l3d::L3DFile>, CreatureRig::k_MeshCount> femaleMeshes;
			if (femaleMeshes.front().emplace().Open(fileSystem.ReadAll(femaleMesh)) == l3d::L3DResult::Success)
			{
				rig->female = CreatureRig::FemaleSurface {
				    .eyes = eyes.has_value() ? LoadEyes(*eyes, femaleMeshes) : std::nullopt,
				    .hairGroups = LoadHair(file.GetHairGroups(), femaleMeshes),
				};
			}
		}
		if (kiss.has_value())
		{
			if (const auto triangle = TriangleInMeshes(*kiss, meshes))
			{
				rig->kissPoint = CreatureRig::KissPoint {
				    .vertices = triangle->vertices, .bones = triangle->bones, .u = kiss->u, .v = kiss->v};
			}
		}
		if (puke.has_value())
		{
			if (const auto triangle = TriangleInMeshes(*puke, meshes))
			{
				rig->pukePoint = CreatureRig::KissPoint {
				    .vertices = triangle->vertices, .bones = triangle->bones, .u = puke->u, .v = puke->v};
			}
		}
	}
	return rig;
}

CreatureSkinArtLoader::result_type CreatureSkinArtLoader::operator()(FromDiskTag, const Paths& paths) const
{
	auto& fileSystem = Locator::filesystem::value();
	constexpr uint32_t k_Size = creature_marks::k_AtlasSize;
	const auto rgb = [&fileSystem](const std::filesystem::path& path, uint32_t width, uint32_t height) {
		auto image = rawimage::DecodeRgb(fileSystem.ReadAll(path), width, height);
		if (!image)
		{
			throw std::runtime_error("Unexpected size of " + path.string());
		}
		return std::move(image->pixels);
	};
	const auto grey = [&fileSystem](const std::filesystem::path& path, uint32_t width, uint32_t height) {
		auto image = rawimage::DecodeGrey(fileSystem.ReadAll(path), width, height);
		if (!image)
		{
			throw std::runtime_error("Unexpected size of " + path.string());
		}
		return std::move(image->pixels);
	};
	auto art = std::make_shared<creature_skin::Art>();
	auto symbols = rgb(paths.symbols, k_Size, k_Size);
	// The designs that the game ships with, before the player's own pictures go into the sheet
	for (uint32_t design = 0; design < art->shippedDesigns.size(); ++design)
	{
		art->shippedDesigns.at(design) = creature_tattoo::DesignFromAtlas(symbols, k_Size, design, paths.lowDetail);
	}
	for (uint32_t design = 0; design < paths.pictures.size(); ++design)
	{
		if (const auto& picture = paths.pictures.at(design); picture.has_value())
		{
			creature_tattoo::PutPicture(symbols, k_Size, design, *picture);
		}
	}
	for (uint32_t design = 0; design < art->designs.size(); ++design)
	{
		art->designs.at(design) = creature_tattoo::DesignFromAtlas(symbols, k_Size, design, paths.lowDetail);
	}
	art->damage.fresh = {.colours = rgb(paths.freshDamage, k_Size, k_Size),
	                     .alpha = grey(paths.freshDamageAlpha, k_Size, k_Size)};
	art->damage.old = {.colours = rgb(paths.oldDamage, k_Size, k_Size), .alpha = grey(paths.oldDamageAlpha, k_Size, k_Size)};
	art->palette = rgb(paths.palette, creature_tattoo::k_PaletteColumns, creature_tattoo::k_PaletteRows);
	return art;
}

SoundLoader::result_type SoundLoader::operator()(BaseLoader<audio::Sound>::FromBufferTag,
                                                 const pack::AudioBankSampleHeader& header,
                                                 const std::vector<std::vector<uint8_t>>& buffer) const
{
	auto sound = std::make_shared<audio::Sound>();
	// Let's clean up the names as they're very difficult to read from the debug GUI
	sound->name = std::filesystem::path(header.name.data()).filename().string();
	sound->id = header.id;
	sound->priority = header.priority;
	sound->sampleRate = static_cast<int>(header.sampleRate);
	sound->bitRate = 0;
	sound->volume = 1.f;
	sound->pitch = header.pitch;
	sound->pitchDeviation = header.pitchDeviation;
	sound->overrideFlags = header.overrideFlags;
	sound->headerVolume = header.volume;
	sound->headerPan = header.pan;
	sound->headerPosition = header.pos;
	sound->userParam = header.userParam;
	sound->loop = header.loop;
	sound->minDistance = header.minDist;
	sound->maxDistance = header.maxDist;
	sound->distanceScale = header.scale;
	sound->loopType = header.loopType;
	// The part the sample loops over while it loops, which it plays on past once let go
	sound->loopStart = header.lStart;
	sound->loopEnd = header.lEnd;
	sound->group = static_cast<uint16_t>(header.group);
	sound->waveFormat = static_cast<uint16_t>(header.waveFormat);
	sound->buffer = buffer;
	return sound;
}

SoundLoader::result_type SoundLoader::operator()(FromBankFileTag, const std::filesystem::path& bank, uint64_t waveData,
                                                 const pack::AudioBankSampleHeader& header, BankSample keep) const
{
	auto stream = Locator::filesystem::value().GetData(bank);
	std::vector<uint8_t> bytes(header.size);
	stream->seekg(static_cast<std::streamoff>(waveData + header.offset));
	stream->read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	if (!*stream)
	{
		throw std::runtime_error(fmt::format("Unable to read sample {} of {}", header.id, bank.string()));
	}
	auto sound = (*this)(FromBufferTag {}, header, {});
	sound->bank = entt::hashed_string(bank.filename().string().c_str()).value();
	sound->buffer.push_back(std::move(bytes));
	if (keep == BankSample::Length)
	{
		audio::KeepLengthOnly(*sound);
	}
	else if (keep == BankSample::Decoded)
	{
		auto decoded = std::make_shared<std::vector<audio::DecodeResult>>();
		decoded->reserve(sound->buffer.size());
		for (const auto& part : sound->buffer)
		{
			decoded->push_back(audio::DecodeSound(part, sound->sampleRate));
		}
		sound->decoded = std::move(decoded);
	}
	return sound;
}

LightLoader::result_type LightLoader::operator()(BaseLoader<Lights>::FromDiskTag, const std::filesystem::path& path) const
{
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading lights from file: {}", path.string());
	glw::GLWFile glw;

	const auto result = glw.ReadFile(*Locator::filesystem::value().GetData(path));
	if (result != glw::GLWResult::Success)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to open glw file from filesystem {}: {}", path.string(),
		                    glw::ResultToStr(result));
		throw glw::ResultToStr(result);
	}
	auto lights = std::make_shared<Lights>();
	for (const auto& entry : glw.GetGlows())
	{
		lights->emitters.emplace_back(MakeLightEmitter(entry));
	}
	return lights;
}

CameraPathLoader::result_type CameraPathLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto cameraPath = std::make_shared<CameraPath>(path.stem().string());
	if (!cameraPath->LoadFromFile(path))
	{
		throw std::runtime_error("Unable to load camera path");
	}

	return cameraPath;
}

FilmCameraPathLoader::result_type FilmCameraPathLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	const auto bytes = Locator::filesystem::value().ReadAll(path);
	const auto file = cam::ReadCM2(bytes);
	if (!file.has_value())
	{
		throw std::runtime_error("Unable to load film camera path");
	}
	return std::make_shared<FilmCameraPath>(*file);
}

CameraEditLoader::result_type CameraEditLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<edt::EDTFile>();
	if (const auto result = file->Open(Locator::filesystem::value().ReadAll(path)); result != edt::EDTResult::Success)
	{
		throw std::runtime_error("Unable to load the camera editor's file " + path.string() + ": " +
		                         std::string(edt::ResultToStr(result)));
	}
	return file;
}

CameraZoneLoader::result_type CameraZoneLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<exc::EXCFile>();
	if (const auto result = file->Open(Locator::filesystem::value().ReadAll(path)); result != exc::EXCResult::Success)
	{
		throw std::runtime_error("Unable to load the camera zones " + path.string() + ": " +
		                         std::string(exc::ResultToStr(result)));
	}
	return file;
}

DanceFileLoader::result_type DanceFileLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<dance::DanceFile>();
	if (const auto result = file->Open(Locator::filesystem::value().ReadAll(path)); result != dance::DanceResult::Success)
	{
		throw std::runtime_error("Unable to load the dance " + path.string() + ": " + std::string(dance::ResultToStr(result)));
	}
	return file;
}

DanceShapeLoader::result_type DanceShapeLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<dance::DanceShapeFile>();
	if (const auto result = file->Open(Locator::filesystem::value().ReadAll(path)); result != dance::DanceResult::Success)
	{
		throw std::runtime_error("Unable to load the dance shape " + path.string() + ": " +
		                         std::string(dance::ResultToStr(result)));
	}
	return file;
}

HandDemoLoader::result_type HandDemoLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<hnd::HNDFile>();
	if (const auto result = file->Open(Locator::filesystem::value().ReadAll(path)); result != hnd::HNDResult::Success)
	{
		throw std::runtime_error("Unable to load the hand demonstration " + path.string() + ": " +
		                         std::string(hnd::ResultToStr(result)));
	}
	return file;
}

LandMaskLoader::result_type LandMaskLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto mask = land_mask::Parse(Locator::filesystem::value().ReadAll(path));
	if (!mask.has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The land mask {} does not have the size of a mask", path.generic_string());
		return nullptr;
	}
	return std::make_shared<land_mask::LandMask>(std::move(*mask));
}

LandThumbnailLoader::result_type LandThumbnailLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	const auto bytes = Locator::filesystem::value().ReadAll(path);
	const auto file = onlinemap::ParseThumbnail(std::as_bytes(std::span(bytes)));
	if (!file.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The land thumbnail {} is not a thumbnail file", path.generic_string());
		return nullptr;
	}
	auto picture = gui::land_thumbnail::Paint(*file, ecs::components::Player::k_Colours);
	auto thumbnail = std::make_shared<gui::land_thumbnail::LandThumbnail>();
	thumbnail->side = picture.side;
	thumbnail->description = std::string(file->description);
	thumbnail->texture = std::make_shared<graphics::Texture2D>("Land thumbnail " + path.stem().string());
	if (KeepsDataOnly())
	{
		thumbnail->texture->Describe(gui::land_thumbnail::k_TextureSide, gui::land_thumbnail::k_TextureSide, 1,
		                             graphics::TextureFormat::BGRA4);
		return thumbnail;
	}
	// As in the game, the texture repeats at its edges and its texels blend
	thumbnail->texture->Create(gui::land_thumbnail::k_TextureSide, gui::land_thumbnail::k_TextureSide, 1,
	                           graphics::TextureFormat::BGRA4, graphics::Wrapping::Repeat, graphics::Filter::Linear,
	                           Locator::graphicsDevice::value().Copy(
	                               picture.texels.data(), static_cast<uint32_t>(picture.texels.size() * sizeof(uint16_t))));
	return thumbnail;
}

VideoLoader::result_type VideoLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	std::string error;
#if defined(__EMSCRIPTEN__)
	// The site sends a large file in blocks, and the page gets each block when the game first reads it. The video thus
	// streams: it reads its header and its tables now, and a thread reads the next blocks in order while it plays
	constexpr uint32_t k_SiteBlockSize = 1024 * 1024;
	std::shared_ptr<filesystem::Stream> stream = Locator::filesystem::value().Open(path, filesystem::Stream::Mode::Read);
	const auto size = stream->Size();
	auto read = [stream = std::move(stream)](uint64_t offset, std::span<uint8_t> out) {
		try
		{
			stream->Seek(static_cast<size_t>(offset), filesystem::Stream::SeekMode::Begin);
			stream->Read(out.data(), out.size());
			return true;
		}
		catch (const std::exception& readError)
		{
			// The thread of the stream can still read while the game closes, after its log is gone
			if (const auto logger = spdlog::get("game"))
			{
				logger->error("Can't read a block of a video: {}", readError.what());
			}
			return false;
		}
	};
	auto file = bink::BinkFile::Stream(std::move(read), size, k_SiteBlockSize, &error);
#else
	auto file = bink::BinkFile::Parse(Locator::filesystem::value().ReadAll(path), &error);
#endif
	if (!file)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Can't play the video {}: {}", path.generic_string(), error);
		return nullptr;
	}
	return std::make_shared<bink::BinkFile>(std::move(*file));
}

GestureTemplatesLoader::result_type GestureTemplatesLoader::operator()(FromDiskTag, const std::filesystem::path& path) const
{
	auto file = std::make_shared<gestures::GestureFile>();
	if (const auto result = file->Open(Locator::filesystem::value().ReadAll(path));
	    result != gestures::GestureFileResult::Success)
	{
		throw std::runtime_error("Unable to load gesture templates " + path.string() + ": " +
		                         std::string(gestures::ResultToStr(result)));
	}
	return file;
}

ParticleFileLoader::result_type ParticleFileLoader::operator()(FromDiskTag, const std::filesystem::path& directory,
                                                               const std::string& name) const
{
	auto& fileSystem = Locator::filesystem::value();
	std::string text;
	if (const auto loose = directory / (name + ".txt"); fileSystem.Exists(loose))
	{
		const auto bytes = fileSystem.ReadAll(loose);
		text.assign(bytes.begin(), bytes.end());
	}
	else
	{
		const auto bytes = fileSystem.ReadAll(directory / (name + "_txt.zzz"));
		const auto compressed = psys::SplitCompressed(bytes);
		if (!compressed.has_value())
		{
			throw std::runtime_error("Particle file " + name + " is too short");
		}
		const auto inflated =
		    zip::Inflate(std::vector<uint8_t>(compressed->deflated.begin(), compressed->deflated.end()), compressed->textSize);
		text.assign(inflated.begin(), inflated.end());
	}
	auto file = psys::ParticleFile::Parse(text);
	if (!file.has_value())
	{
		throw std::runtime_error("Particle file " + name + " cannot be read");
	}
	return std::make_shared<psys::ParticleFile>(std::move(*file));
}

ParticleBitmapLoader::result_type ParticleBitmapLoader::operator()(FromDiskTag, const std::filesystem::path& path,
                                                                   const Layout& layout) const
{
	const auto bytes = Locator::filesystem::value().ReadAll(path);
	auto bitmap = psys::LoadStackedBitmap(bytes, layout.pitch, layout.channels, layout.framesInFile, layout.framesInUse);
	if (!bitmap.has_value())
	{
		throw std::runtime_error("Light map " + path.string() + " is not the size its effect says");
	}
	return std::make_shared<psys::StackedBitmap>(std::move(*bitmap));
}

AdvisorModelLoader::result_type AdvisorModelLoader::operator()(FromBufferTag, const std::string& debugName,
                                                               const std::vector<uint8_t>& data) const
{
	auto model = std::make_shared<help::spirits::AdvisorModel>();
	if (const auto result = helpdude::ReadHelpDudeFile(data, model->file); result != helpdude::HelpDudeResult::Success)
	{
		throw std::runtime_error("Unable to read the advisor " + debugName + ": " + std::string(helpdude::ResultToStr(result)));
	}
	model->data = help::spirits::DudeData::FromFile(model->file);
	if (model->file.hasData && !model->file.mesh.empty())
	{
		auto mesh = L3DLoader {}(L3DLoader::FromBufferTag {}, debugName, model->file.mesh);
		model->rig = help::spirits::MakeSpiritRig(mesh->GetBoneParents(), mesh->GetBoneMatrices());
		// After a restore of the graphics device the mesh reads its part of the advisor's file again
		mesh->SetFileSource([path = std::filesystem::path(debugName)](Rereads& rereads) {
			helpdude::HelpDudeFile file;
			if (helpdude::ReadHelpDudeFile(rereads.File(path), file) != helpdude::HelpDudeResult::Success)
			{
				return std::vector<uint8_t> {};
			}
			return std::move(file.mesh);
		});
		model->mesh = std::move(mesh);
	}
	return model;
}
