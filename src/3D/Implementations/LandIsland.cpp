/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1
#define STB_IMAGE_WRITE_IMPLEMENTATION

#include "LandIsland.h"

#include <cmath>
#include <cstddef>

#include <algorithm>
#include <iterator>
#include <numeric>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <glm/common.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/transform.hpp>
#include <glm/vector_relational.hpp>
#include <spdlog/spdlog.h>
#include <stb_image_write.h>

#include "3D/BlockTexture.h"
#include "3D/LandBlock.h"
#include "3D/LandData.h"
#include "3D/LandHeights.h"
#include "3D/LandNormal.h"
#include "3D/LandReuse.h"
#include "3D/MapCoords.h"
#include "Common/IntegerSteps.h"
#include "Common/MainThreadQueue.h"
#include "Common/PortableRotations.h"
#include "Common/WorkerPools.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Graphics/IndexBuffer.h"
#include "Graphics/LandTexelFormat.h"
#include "Graphics/Mesh.h"
#include "Graphics/Texture2D.h"
#include "Graphics/VertexBuffer.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::graphics;

const uint8_t LandIslandInterface::k_CellCount = 16;
const float LandIslandInterface::k_HeightUnit = 0.67f;
const float LandIslandInterface::k_CellSize = 10.0f;

namespace
{
constexpr int32_t k_MapSize = 0x200;
// Land at or below this altitude is at sea level. The game draws it at height 0, and GetAltitude treats it the same
// in cells no higher than land_heights::k_SeaLevelClampAltitude, unless asked for the land's own altitudes.
constexpr uint8_t k_SeaLevelAltitude = land_heights::k_SeaLevelAltitude;
} // namespace

int32_t LandIslandInterface::ToMapCoords(float unit)
{
	return map_coords::ToFixed(unit);
}

float LandIslandInterface::GetDrawnAltitude(uint16_t units)
{
	return units <= k_SeaLevelAltitude ? 0.0f : static_cast<float>(units) * k_HeightUnit;
}

uint16_t LandIslandInterface::HeightUnitsOf(const lnd::LNDCell& cell, int32_t x, int32_t z) const
{
	if (_heightUnits.empty() || x < 0 || z < 0 || x >= k_MapCornersPerSide || z >= k_MapCornersPerSide)
	{
		return cell.altitude;
	}
	return _heightUnits[(static_cast<size_t>(x) * k_MapCornersPerSide) + static_cast<size_t>(z)];
}

uint16_t LandIslandInterface::CornerUnits(glm::u16vec2 corner) const
{
	const auto* cell = FindCell(corner);
	return cell == nullptr ? uint16_t {0} : HeightUnitsOf(*cell, corner.x, corner.y);
}

float LandIslandInterface::HighestHeight() const
{
	return static_cast<float>(_highestUnits) * k_HeightUnit;
}

void LandIslandInterface::SetHeightField(const landgen::HeightCurve& curve, std::vector<uint16_t> units)
{
	_heightCurve = curve;
	_heightUnits = std::move(units);
	_builtHeightUnits = _heightUnits;
	NoteHeightChange();
	_highestUnits = _heightUnits.empty() ? uint16_t {255}
	                                     : std::max(curve.WholeUnitsOf(landgen::k_TopAltitude), std::ranges::max(_heightUnits));
}

std::optional<uint16_t> LandIslandInterface::FindBuiltHeightUnits(const glm::u16vec2& coordinates) const
{
	const auto altitude = FindBuiltAltitude(coordinates);
	if (!altitude.has_value() || _builtHeightUnits.empty())
	{
		return altitude;
	}
	return _builtHeightUnits[(static_cast<size_t>(coordinates.x) * k_MapCornersPerSide) + coordinates.y];
}

void LandIslandInterface::SetFieldAltitude(int32_t x, int32_t z, uint8_t altitude)
{
	if (_heightUnits.empty() || x < 0 || z < 0 || x >= k_MapCornersPerSide || z >= k_MapCornersPerSide)
	{
		return;
	}
	_heightUnits[(static_cast<size_t>(x) * k_MapCornersPerSide) + static_cast<size_t>(z)] =
	    _heightCurve.WholeUnitsOf(static_cast<float>(altitude));
	NoteHeightChange();
}

bool LandIslandInterface::IsUnderLake(glm::u16vec2 coordinates) const
{
	const auto* lakes = GetLakeMap();
	if (lakes == nullptr)
	{
		return false;
	}
	const auto lake = lakes->LakeOfCorner(coordinates.x, coordinates.y);
	const auto* cell = lake.has_value() ? FindCell(coordinates) : nullptr;
	return cell != nullptr &&
	       GetDrawnAltitude(HeightUnitsOf(*cell, coordinates.x, coordinates.y)) < lakes->GetLakes()[*lake].level;
}

bool LandIslandInterface::AltitudeInputs(const MapReach& reach, std::vector<std::byte>& bytes) const
{
	if (reach.Empty())
	{
		return true;
	}
	// The cell of a map point, as GetAltitude finds it
	const auto cellOf = [](int32_t map) {
		return static_cast<int32_t>(static_cast<int16_t>(static_cast<uint32_t>(map) >> 16));
	};
	const auto firstX = cellOf(reach.minX);
	const auto lastX = cellOf(reach.maxX);
	const auto firstZ = cellOf(reach.minZ);
	const auto lastZ = cellOf(reach.maxZ);
	// A very large reach costs more to compare than to calculate again
	constexpr int32_t k_MostCells = 4096;
	if ((lastX - firstX + 1) * (lastZ - firstZ + 1) > k_MostCells)
	{
		return false;
	}
	// For each cell: a tag, then the four corner altitudes and the split that GetAltitude reads
	enum class Tag : uint8_t
	{
		OffMap,
		NoBlock,
		Cell,
	};
	for (int32_t x = firstX; x <= lastX; ++x)
	{
		for (int32_t z = firstZ; z <= lastZ; ++z)
		{
			if (x < 0 || x >= k_MapSize || z < 0 || z >= k_MapSize)
			{
				bytes.push_back(static_cast<std::byte>(Tag::OffMap));
				continue;
			}
			const auto* cell = FindCell({static_cast<uint16_t>(x), static_cast<uint16_t>(z)});
			if (cell == nullptr)
			{
				bytes.push_back(static_cast<std::byte>(Tag::NoBlock));
				continue;
			}
			bytes.insert(bytes.end(), {static_cast<std::byte>(Tag::Cell), static_cast<std::byte>(cell[0].altitude),
			                           static_cast<std::byte>(cell[1].altitude), static_cast<std::byte>(cell[17].altitude),
			                           static_cast<std::byte>(cell[18].altitude),
			                           static_cast<std::byte>(cell[0].properties.split != 0 ? 1 : 0)});
			if (HasHeightField())
			{
				// The height field has more units than the altitude bytes: two bytes for each corner
				for (const auto units : {HeightUnitsOf(cell[0], x, z), HeightUnitsOf(cell[1], x, z + 1),
				                         HeightUnitsOf(cell[17], x + 1, z), HeightUnitsOf(cell[18], x + 1, z + 1)})
				{
					bytes.insert(bytes.end(), {static_cast<std::byte>(units & 0xFFu), static_cast<std::byte>(units >> 8u)});
				}
			}
		}
	}
	return true;
}

float LandIslandInterface::GetAltitude(int32_t mapX, int32_t mapZ, bool seaLevelFlat) const
{
	const auto cellX = static_cast<int16_t>(static_cast<uint32_t>(mapX) >> 16);
	const auto cellZ = static_cast<int16_t>(static_cast<uint32_t>(mapZ) >> 16);
	if (cellX < 0 || cellX >= k_MapSize || cellZ < 0 || cellZ >= k_MapSize)
	{
		return 0.0f;
	}
	const auto* cell = FindCell({static_cast<uint16_t>(cellX), static_cast<uint16_t>(cellZ)});
	if (cell == nullptr)
	{
		return 0.0f;
	}

	// Neighbours within the block's 17x17 cell array: +1 is z + 1, +17 is x + 1
	// The height of each corner in units: its altitude on a land of the story
	const land_heights::CellCorners corners {
	    .u00 = HeightUnitsOf(cell[0], cellX, cellZ),
	    .u01 = HeightUnitsOf(cell[1], cellX, cellZ + 1),
	    .u10 = HeightUnitsOf(cell[17], cellX + 1, cellZ),
	    .u11 = HeightUnitsOf(cell[18], cellX + 1, cellZ + 1),
	    .split = cell[0].properties.split != 0,
	};
	return land_heights::AltitudeInCell(static_cast<uint32_t>(mapX) & 0xFFFF, static_cast<uint32_t>(mapZ) & 0xFFFF, corners,
	                                    seaLevelFlat);
}

float LandIslandInterface::GetScriptLandHeight(glm::vec3 position) const
{
	// The script finds the cell with a tenth of each coordinate, truncated. At the edge of a cell, this cell can be
	// different from the cell of the map position.
	constexpr float k_CellsPerMetre = 0.1f;
	const auto cellX = map_coords::FtoL(position.x * k_CellsPerMetre);
	const auto cellZ = map_coords::FtoL(position.z * k_CellsPerMetre);
	if (cellX < 0 || cellX >= k_MapSize || cellZ < 0 || cellZ >= k_MapSize)
	{
		return k_NoScriptLandHeight;
	}
	const auto* cell = FindCell({static_cast<uint16_t>(cellX), static_cast<uint16_t>(cellZ)});
	if (cell == nullptr || cell->altitude == 0)
	{
		return k_NoScriptLandHeight;
	}
	return GetAltitude(ToMapCoords(position.x), ToMapCoords(position.z));
}

LandIsland::LandIsland(const std::filesystem::path& path)
{
	LoadFromFile(path);
}

LandIsland::LandIsland(const LandData& data)
{
	Build(data);
}

LandIsland::~LandIsland() noexcept = default;

void LandIsland::LoadFromFile(const std::filesystem::path& path)
{
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading Land from file: {}", path.string());
	lnd::LNDFile lnd;

	const auto result = lnd.ReadFile(*Locator::filesystem::value().GetData(path));
	if (result != lnd::LNDResult::Success)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to open lnd file from filesystem {}: {}", path.string(),
		                    lnd::ResultToStr(result));
		throw lnd::ResultToStr(result);
	}
	Build(LandData::FromLnd(lnd));
}

void LandIsland::Build(const LandData& data)
{
	_blockIndexLookup = data.blockIndexLookup;
	_lakes = land_lakes::LakeMap(data.lakes);
	// A place of the table that names a block that the land does not have holds no block. A damaged or hostile landscape
	// file thus cannot make a look-up read past the last block.
	const auto& lndBlocks = data.blocks;
	std::ranges::replace_if(
	    _blockIndexLookup, [count = lndBlocks.size()](auto index) { return index > count; }, uint16_t {0});

	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "[LandIsland] loading {} blocks", lndBlocks.size());
	_landBlocks.resize(lndBlocks.size());
	// A page of a quarter of a million indices holds about two hundred triangle sets
	constexpr uint32_t k_TrianglePageIndices = 1u << 18;
	// The pages of a land stay far below the limit of 4096 shared index buffers of the graphics library, which all of the
	// game uses. A land has at most 1024 blocks, each block has at most k_TriangleSets sets, and a set has at most two
	// triangles for each of the 16 by 16 cells of the block. Thus a land has at most 576 pages, also a generated land.
	// The pages are a part of the island, thus the old land releases its pages before the next land draws.
	constexpr size_t k_MostSetIndices = (land_detail::k_CornersPerSide - 1) * (land_detail::k_CornersPerSide - 1) * 2 * 3;
	constexpr size_t k_MostIndices =
	    std::tuple_size_v<decltype(_blockIndexLookup)> * LandBlock::k_TriangleSets * k_MostSetIndices;
	static_assert((k_MostIndices + k_TrianglePageIndices - 1) / k_TrianglePageIndices <= 576);
	_blockTriangles = std::make_unique<SharedIndexLists<graphics::IndexBuffer>>(k_TrianglePageIndices);
	constexpr size_t k_FieldCorners = static_cast<size_t>(k_MapCornersPerSide) * k_MapCornersPerSide;
	SetHeightField(data.heightCurve, data.heightUnits.size() == k_FieldCorners ? data.heightUnits : std::vector<uint16_t> {});
	for (size_t i = 0; i < _landBlocks.size(); i++)
	{
		_landBlocks[i].SetLndBlock(lndBlocks[i]);
		_landBlocks[i].SetTriangleSets(*_blockTriangles);
		if (HasHeightField())
		{
			// The box of a block of a height field reaches to its highest corner of the field
			const auto first = _landBlocks[i].GetBlockPosition() * static_cast<int>(k_CellCount);
			uint16_t highest = 0;
			for (int x = 0; x <= static_cast<int>(k_CellCount); ++x)
			{
				for (int z = 0; z <= static_cast<int>(k_CellCount); ++z)
				{
					const auto& cell = lndBlocks[i].cells.at(ToIndex(x * 17 + z));
					highest = std::max(highest, HeightUnitsOf(cell, first.x + x, first.y + z));
				}
			}
			_landBlocks[i].SetHighestUnits(highest);
		}
	}

	_extentIndexMin.x = std::numeric_limits<uint16_t>::max();
	_extentIndexMin.y = std::numeric_limits<uint16_t>::max();
	_extentIndexMax.x = 0;
	_extentIndexMax.y = 0;
	for (auto& b : _landBlocks)
	{
		if (_extentIndexMin.x > b.GetLndBlock()->blockX)
		{
			_extentIndexMin.x = static_cast<uint16_t>(b.GetLndBlock()->blockX);
			_extentMin.x = b.GetMapPosition().x;
		}
		if (_extentIndexMax.x < b.GetLndBlock()->blockX)
		{
			_extentIndexMax.x = static_cast<uint16_t>(b.GetLndBlock()->blockX);
			_extentMax.x = b.GetMapPosition().x;
		}
		if (_extentIndexMin.y > b.GetLndBlock()->blockZ)
		{
			_extentIndexMin.y = static_cast<uint16_t>(b.GetLndBlock()->blockZ);
			_extentMin.y = b.GetMapPosition().y;
		}
		if (_extentIndexMax.y < b.GetLndBlock()->blockZ)
		{
			_extentIndexMax.y = static_cast<uint16_t>(b.GetLndBlock()->blockZ);
			_extentMax.y = b.GetMapPosition().y;
		}
	}
	_extentMax += k_CellSize * k_CellCount;

	const auto indexSize = _extentIndexMax - _extentIndexMin + glm::u16vec2(1, 1);

	// With data only, each map and texture keeps its size and makes nothing on the device
	_uploads = graphics::ConfiguredUploads();
	const bool device = _uploads == graphics::UploadMode::Device;
	const auto mapWidth = static_cast<uint16_t>(indexSize.x * k_CellCount + 1);
	const auto mapHeight = static_cast<uint16_t>(indexSize.y * k_CellCount + 1);
	_heightMap = std::make_unique<Texture2D>("Height Map");
	_luminosityMap = std::make_unique<Texture2D>("Luminosity Map");
	_cellColourMap = std::make_unique<Texture2D>("Cell Colour Map");
	if (device)
	{
		// The height map is made empty and filled after, so it can be filled again when the land changes height
		const auto heightMapData = CreateHeightMap();
		_heightMap->Create(mapWidth, mapHeight, 1, graphics::k_LandTwoValueFormat, Wrapping::ClampEdge, Filter::Nearest,
		                   nullptr);
		_heightMap->Update(heightMapData.data(), static_cast<uint32_t>(heightMapData.size() * sizeof(uint16_t)));

		const auto luminosityMapData = CreateLuminosityMap();
		_luminosityMap->Create(
		    mapWidth, mapHeight, 1, graphics::TextureFormat::R8, Wrapping::ClampEdge, Filter::Nearest,
		    Locator::graphicsDevice::value().Copy(luminosityMapData.data(), static_cast<uint32_t>(luminosityMapData.size())));

		const auto cellColourMapData = CreateCellColourMap();
		_cellColourMap->Create(
		    mapWidth, mapHeight, 1, graphics::TextureFormat::RGBA8, Wrapping::ClampEdge, Filter::Nearest,
		    Locator::graphicsDevice::value().Copy(cellColourMapData.data(), static_cast<uint32_t>(cellColourMapData.size())));

		// The land makes the maps again from its cells after a restore of the graphics device, thus the device keeps no
		// copy
		for (const auto* map : {_heightMap.get(), _luminosityMap.get(), _cellColourMap.get()})
		{
			map->SetTexelsGivenAgain();
		}
	}
	else
	{
		_heightMap->Describe(mapWidth, mapHeight, 1, graphics::k_LandTwoValueFormat);
		_luminosityMap->Describe(mapWidth, mapHeight, 1, graphics::TextureFormat::R8);
		_cellColourMap->Describe(mapWidth, mapHeight, 1, graphics::TextureFormat::RGBA8);
	}

	_proj = glm::ortho(_extentMin.x, _extentMax.x, _extentMin.y, _extentMax.y);
	_view = portable_math::Rotate(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "[LandIsland] loading {} countries", data.countries.size());
	_countries = data.countries;
	_materialTypes.clear();
	std::ranges::transform(data.materials, std::back_inserter(_materialTypes),
	                       [](const lnd::LNDMaterial& material) { return material.type; });

	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "[LandIsland] loading {} textures", data.materials.size());
	_materialTexels.resize(lnd::LNDMaterial::k_Width * lnd::LNDMaterial::k_Height * data.materials.size());
	for (size_t i = 0; i < data.materials.size(); i++)
	{
		std::memcpy(&_materialTexels[lnd::LNDMaterial::k_Width * lnd::LNDMaterial::k_Height * i],
		            data.materials[i].texels.data(), sizeof(data.materials[i].texels[0]) * data.materials[i].texels.size());
	}
	std::ranges::copy(data.noise, _noiseMap.begin());
	_bump = data.bump;

	// Paint each block's texture from the countries, the materials, the noise and the bump map. The texture is made
	// empty and its layers filled after, so a block can be painted again when the land under it changes height.
	// The lowest detail levels paint the textures at the low resolution
	_textureResolution = Locator::config::has_value() && Locator::config::value().detail.lowResTextures
	                         ? block_texture::Resolution::Low
	                         : block_texture::Resolution::Full;
	const auto sources = TextureSources();
	const auto side = static_cast<uint16_t>(block_texture::SideOf(_textureResolution));
	_blockTextures = std::make_unique<Texture2D>("LandIslandBlockTextures");
	_repaintedBlocks.clear();
	if (device)
	{
		// EXPERIMENT (not for merge): one more layer after the blocks' layers holds the ground under the sea, painted with
		// the land's own material, for the experiment's sea bed
		_blockTextures->Create(side, side, static_cast<uint16_t>(_landBlocks.size() + 1), TextureFormat::RGBA8,
		                       Wrapping::ClampEdge, Filter::Linear, nullptr);
		// The land paints the blocks again from its data after a restore of the graphics device. Thus the device keeps
		// no copy of the texels, which are hundreds of megabytes on a large land.
		_blockTextures->SetTexelsGivenAgain();
		PaintBlockTextures(sources);
		PaintSeaFloorLayer(sources);
		// The footprints are painted into the blocks after
		_coarseRepaints = {.newLand = true, .blocks = {}};
		for (size_t i = 0; i < _landBlocks.size(); ++i)
		{
			_repaintedBlocks.push_back({.block = i, .cells = std::nullopt});
			_coarseRepaints.blocks.push_back(i);
		}
	}
	else
	{
		_blockTextures->Describe(side, side, static_cast<uint16_t>(_landBlocks.size()), TextureFormat::RGBA8);
	}

	// The coarse texture pages the landscape file keeps, a layer each, and where each block's square of them is. A block
	// naming a page the file doesn't have takes the first.
	_coarsePages.reset();
	_coarsePageBlocks.clear();
	_coarsePageSlots.assign(_landBlocks.size(), glm::vec4(0.0f));
	constexpr uint16_t k_CoarsePageSide = 256;
	std::vector<std::pair<uint32_t, lnd::LNDLowResolutionTexels>> coarsePages;
	for (const auto& page : data.coarsePages)
	{
		const auto texels = lnd::GetTexels(page);
		if (texels.has_value() && texels->width == k_CoarsePageSide && texels->height == k_CoarsePageSide)
		{
			coarsePages.emplace_back(page.header.index, *texels);
		}
	}
	if (!coarsePages.empty())
	{
		_coarsePages = std::make_unique<Texture2D>("LandIslandCoarsePages");
		if (device)
		{
			_coarsePages->Create(k_CoarsePageSide, k_CoarsePageSide, static_cast<uint16_t>(coarsePages.size()),
			                     TextureFormat::BlockCompression2, Wrapping::ClampEdge, Filter::Linear, nullptr);
			for (size_t layer = 0; layer < coarsePages.size(); ++layer)
			{
				const auto& blocks = coarsePages[layer].second.blocks;
				_coarsePages->UpdateLayer(static_cast<uint16_t>(layer), blocks.data(), static_cast<uint32_t>(blocks.size()));
				_coarsePageBlocks.emplace_back(blocks.begin(), blocks.end());
			}
			_coarsePages->SetTexelsGivenAgain();
		}
		else
		{
			_coarsePages->Describe(k_CoarsePageSide, k_CoarsePageSide, static_cast<uint16_t>(coarsePages.size()),
			                       TextureFormat::BlockCompression2);
		}
		for (size_t i = 0; i < _landBlocks.size(); ++i)
		{
			const auto& block = *_landBlocks[i].GetLndBlock();
			const auto page =
			    std::ranges::find(coarsePages, block.lowResTexture, &std::pair<uint32_t, lnd::LNDLowResolutionTexels>::first);
			const auto layer = page != coarsePages.end() ? std::distance(coarsePages.begin(), page) : 0;
			_coarsePageSlots[i] = glm::vec4(static_cast<float>(layer), block.fuLrs, block.fvLrs, 1.0f);
		}
	}

	// The blocks' vertices, one after another in one buffer, which changes where the land changes height
	_blockVertices.reset();
	if (device)
	{
		const auto vertexCount = _landBlocks.size() * LandBlock::k_VertexCount;
		const auto* vertexMemory =
		    Locator::graphicsDevice::value().Alloc(static_cast<uint32_t>(vertexCount * sizeof(LandVertex)));
		const auto vertices =
		    std::span(reinterpret_cast<LandVertex*>(Locator::graphicsDevice::value().Bytes(vertexMemory).data()), vertexCount);
		for (size_t i = 0; i < _landBlocks.size(); ++i)
		{
			_landBlocks[i].BuildMesh(*this, vertices.subspan(i * LandBlock::k_VertexCount, LandBlock::k_VertexCount));
		}
		VertexDecl decl;
		decl.emplace_back(VertexAttrib::Attribute::Position, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
		decl.emplace_back(VertexAttrib::Attribute::TexCoord0, static_cast<uint8_t>(1), VertexAttrib::Type::Float);
		_blockVertices = std::make_unique<VertexBuffer>("LandBlocks", vertexMemory, decl, true);
		// The land builds the vertices again after a restore of the graphics device, thus the device keeps no copy
		_blockVertices->SetContentsGivenAgain();
	}
	_changedCells.assign(_landBlocks.size(), {});
	_changedCorners = {};
	// The altitudes of the land as it is built, which a load of a world state of this land puts back
	_builtAltitudes.clear();
	std::ranges::transform(_landBlocks, std::back_inserter(_builtAltitudes), [](const LandBlock& block) {
		std::vector<uint8_t> altitudes;
		std::ranges::transform(block.GetLndBlock()->cells, std::back_inserter(altitudes), &lnd::LNDCell::altitude);
		return altitudes;
	});
	// The countries of the land as it is built, which a load of a world state of this land puts back
	_builtCountries.clear();
	std::ranges::transform(_landBlocks, std::back_inserter(_builtCountries), [](const LandBlock& block) {
		std::vector<uint8_t> countries;
		std::ranges::transform(block.GetLndBlock()->cells, std::back_inserter(countries),
		                       [](const lnd::LNDCell& cell) { return static_cast<uint8_t>(cell.properties.country); });
		return countries;
	});
	MakeDigest();
	if (device)
	{
		for (size_t i = 0; i < _landBlocks.size(); ++i)
		{
			_landBlocks[i].SetVertices(*_blockVertices, static_cast<uint32_t>(i * LandBlock::k_VertexCount));
		}
		Locator::graphicsDevice::value().Frame();
	}
}

float LandIsland::GetHeightAt(glm::vec2 vec) const
{
	return GetAltitude(ToMapCoords(vec.x), ToMapCoords(vec.y));
}

bool LandIsland::HeightInputs(const MapReach& reach, std::vector<std::byte>& bytes) const
{
	return AltitudeInputs(reach, bytes);
}

glm::vec3 LandIsland::GetNormalAt(glm::vec2 vec) const
{
	// The flat normal of the cell triangle under the point, straight up off the map
	const auto mapX = ToMapCoords(vec.x);
	const auto mapZ = ToMapCoords(vec.y);
	const auto cellX = static_cast<int16_t>(static_cast<uint32_t>(mapX) >> 16);
	const auto cellZ = static_cast<int16_t>(static_cast<uint32_t>(mapZ) >> 16);
	if (cellX < 0 || cellX >= k_MapSize || cellZ < 0 || cellZ >= k_MapSize)
	{
		return {0.0f, 1.0f, 0.0f};
	}
	const auto* cell = FindCell({static_cast<uint16_t>(cellX), static_cast<uint16_t>(cellZ)});
	if (cell == nullptr)
	{
		return {0.0f, 1.0f, 0.0f};
	}
	// Neighbours within the block's 17x17 cell array: +1 is z + 1, +17 is x + 1
	return land_normal::OfCell(static_cast<uint32_t>(mapX) & 0xFFFF, static_cast<uint32_t>(mapZ) & 0xFFFF,
	                           cell[0].properties.split != 0, HeightUnitsOf(cell[0], cellX, cellZ),
	                           HeightUnitsOf(cell[1], cellX, cellZ + 1), HeightUnitsOf(cell[17], cellX + 1, cellZ),
	                           HeightUnitsOf(cell[18], cellX + 1, cellZ + 1));
}

uint8_t LandIsland::GetNoise(glm::u8vec2 pos)
{
	return _noiseMap.at(pos.x * 256 + pos.y);
}

const LandBlock* LandIsland::GetBlock(const glm::u8vec2& coordinates) const
{
	// our blocks can only be between [0-31, 0-31]
	if (coordinates.x > 31 || coordinates.y > 31)
	{
		return nullptr;
	}

	const auto blockIndex = _blockIndexLookup.at(coordinates.x * 32 + coordinates.y);
	if (blockIndex == 0)
	{
		return nullptr;
	}

	return &_landBlocks[blockIndex - 1];
}

constexpr lnd::LNDCell EmptyCell() noexcept
{
	lnd::LNDCell cell {};
	cell.properties.fullWater = true;
	return cell;
}

constexpr lnd::LNDCell k_EmptyCell = EmptyCell();

const lnd::LNDCell& LandIsland::GetCell(const glm::u16vec2& coordinates) const
{
	const auto* cell = FindCell(coordinates);
	return cell != nullptr ? *cell : k_EmptyCell;
}

const lnd::LNDCell* LandIsland::FindCell(const glm::u16vec2& coordinates) const
{
	if (coordinates.x > 511 || coordinates.y > 511)
	{
		return nullptr;
	}

	const auto mapCoordinates = coordinates >> static_cast<uint16_t>(0x4);
	const auto cellCoordinates = static_cast<glm::u8vec2>(coordinates) & static_cast<uint8_t>(0xF);
	const auto lookupIndex = mapCoordinates.x << 5u | mapCoordinates.y;
	const auto cellIndex = cellCoordinates.x * 0x11u + cellCoordinates.y;

	const auto blockIndex = _blockIndexLookup.at(lookupIndex);

	if (blockIndex == 0)
	{
		return nullptr;
	}
	assert(_landBlocks.size() >= blockIndex);
	return &_landBlocks[blockIndex - 1].GetCells()[cellIndex];
}

std::optional<uint8_t> LandIsland::FindBuiltAltitude(const glm::u16vec2& coordinates) const
{
	if (coordinates.x > 511 || coordinates.y > 511)
	{
		return std::nullopt;
	}
	const auto mapCoordinates = coordinates >> static_cast<uint16_t>(0x4);
	const auto cellCoordinates = static_cast<glm::u8vec2>(coordinates) & static_cast<uint8_t>(0xF);
	const auto blockIndex = _blockIndexLookup.at(mapCoordinates.x << 5u | mapCoordinates.y);
	if (blockIndex == 0)
	{
		return std::nullopt;
	}
	return _builtAltitudes.at(blockIndex - 1).at(cellCoordinates.x * 0x11u + cellCoordinates.y);
}

void LandIsland::SetCellAltitude(glm::u16vec2 coordinates, uint8_t altitude)
{
	SetCorner(coordinates,
	          [this, altitude](size_t block, int x, int z) { return SetBlockCellAltitude(block, x, z, altitude); });
}

void LandIsland::SetCellCountry(glm::u16vec2 coordinates, uint8_t country)
{
	SetCorner(coordinates, [this, country](size_t block, int x, int z) { return SetBlockCellCountry(block, x, z, country); });
}

bool LandIsland::SetBlockCellCountry(size_t block, int x, int z, uint8_t country)
{
	if (!_landBlocks.at(block).SetCellCountry(ToIndex(x * 17 + z), country))
	{
		return false;
	}
	// The country paints the ground of the cells round the corner
	auto& cells = _changedCells.at(block);
	constexpr int k_LastCell = block_texture::k_BlockCells - 1;
	cells.Add(glm::clamp(glm::ivec2(x - 1, z - 1), 0, k_LastCell));
	cells.Add(glm::clamp(glm::ivec2(x, z), 0, k_LastCell));
	return true;
}

void LandIsland::MakeDigest()
{
	// Each block gives its own 16 by 16 corners. The 17th row and column are copies of the corners of the next blocks.
	_digest = 0;
	for (const auto& block : _landBlocks)
	{
		const auto& cells = block.GetLndBlock()->cells;
		const auto first = block.GetBlockPosition() * static_cast<int>(k_CellCount);
		for (int x = 0; x < static_cast<int>(k_CellCount); ++x)
		{
			for (int z = 0; z < static_cast<int>(k_CellCount); ++z)
			{
				const auto& cell = cells.at(ToIndex(x * 17 + z));
				_digest ^= land_reuse::CornerDigest(static_cast<uint16_t>(first.x + x), static_cast<uint16_t>(first.y + z),
				                                    cell.altitude, static_cast<uint8_t>(cell.properties.country));
			}
		}
	}
}

void LandIsland::SetCorner(glm::u16vec2 coordinates, const std::function<bool(size_t, int, int)>& change)
{
	if (coordinates.x >= k_MapSize || coordinates.y >= k_MapSize)
	{
		return;
	}
	// The digest of the land takes the corner of the block that the corner is in. The copies in other blocks change with it.
	const auto partOf = [this, coordinates]() -> std::optional<uint64_t> {
		const auto* cell = FindCell(coordinates);
		if (cell == nullptr)
		{
			return std::nullopt;
		}
		return land_reuse::CornerDigest(coordinates.x, coordinates.y, cell->altitude,
		                                static_cast<uint8_t>(cell->properties.country));
	};
	const auto before = partOf();
	// A block keeps a 17th row and column of its neighbours' first cells: a corner on a block's edge is in up to four
	// blocks, and each copy changes, with the cells of each block it is a corner of. A copy that already has the
	// value does not change, so its block is not built and painted again for no change.
	bool changedAny = false;
	const auto setIn = [this, &change, &changedAny](int blockX, int blockZ, int x, int z) {
		if (blockX < 0 || blockZ < 0 || blockX >= 32 || blockZ >= 32)
		{
			return;
		}
		const auto blockIndex = _blockIndexLookup.at(ToIndex(blockX * 32 + blockZ));
		if (blockIndex == 0)
		{
			return;
		}
		changedAny = change(blockIndex - 1u, x, z) || changedAny;
	};
	const int blockX = coordinates.x >> 4;
	const int blockZ = coordinates.y >> 4;
	const int x = coordinates.x & 0xF;
	const int z = coordinates.y & 0xF;
	setIn(blockX, blockZ, x, z);
	if (x == 0)
	{
		setIn(blockX - 1, blockZ, 16, z);
	}
	if (z == 0)
	{
		setIn(blockX, blockZ - 1, x, 16);
	}
	if (x == 0 && z == 0)
	{
		setIn(blockX - 1, blockZ - 1, 16, 16);
	}
	if (changedAny)
	{
		_changedCorners.Add(glm::ivec2(coordinates));
		if (const auto after = partOf(); before.has_value() && after.has_value())
		{
			_digest ^= *before ^ *after;
		}
	}
}

bool LandIsland::SetBlockCellAltitude(size_t block, int x, int z, uint8_t altitude)
{
	if (!_landBlocks.at(block).SetCellAltitude(ToIndex(x * 17 + z), altitude))
	{
		return false;
	}
	NoteHeightChange();
	// The height field of a generated land follows the new altitude through its curve
	const auto corner = _landBlocks[block].GetBlockPosition() * static_cast<int>(k_CellCount) + glm::ivec2(x, z);
	SetFieldAltitude(corner.x, corner.y, altitude);
	auto& cells = _changedCells.at(block);
	constexpr int k_LastCell = block_texture::k_BlockCells - 1;
	cells.Add(glm::clamp(glm::ivec2(x - 1, z - 1), 0, k_LastCell));
	cells.Add(glm::clamp(glm::ivec2(x, z), 0, k_LastCell));
	return true;
}

size_t LandIsland::RestoreBuiltAltitudes()
{
	// Each copy of a corner is in the cells of its own block, so each block puts back its own cells. The corners on the
	// edges of a block go back in each block that keeps a copy.
	size_t restored = 0;
	for (size_t block = 0; block < _landBlocks.size(); ++block)
	{
		const auto& built = _builtAltitudes.at(block);
		const auto& cells = _landBlocks[block].GetLndBlock()->cells;
		const auto corner = _landBlocks[block].GetBlockPosition() * static_cast<int>(k_CellCount);
		for (const auto index : land_reuse::ChangedCells(cells, built))
		{
			const int x = index / 17;
			const int z = index % 17;
			if (SetBlockCellAltitude(block, x, z, built[index]))
			{
				_changedCorners.Add(corner + glm::ivec2(x, z));
				++restored;
			}
		}
	}
	// The height field goes back to the heights of the land as it was built, not to the heights of the curve
	auto& field = HeightField();
	for (size_t i = 0; i < field.size(); ++i)
	{
		if (field[i] != BuiltHeightField()[i])
		{
			field[i] = BuiltHeightField()[i];
			NoteHeightChange();
			_changedCorners.Add(
			    glm::ivec2(static_cast<int>(i / k_MapCornersPerSide), static_cast<int>(i % k_MapCornersPerSide)));
		}
	}
	MakeDigest();
	CommitAltitudeChanges();
	return restored;
}

size_t LandIsland::RestoreBuiltCountries()
{
	// Each copy of a corner is in the cells of its own block, so each block puts back its own cells
	size_t restored = 0;
	for (size_t block = 0; block < _landBlocks.size(); ++block)
	{
		const auto& built = _builtCountries.at(block);
		const auto& cells = _landBlocks[block].GetLndBlock()->cells;
		const auto corner = _landBlocks[block].GetBlockPosition() * static_cast<int>(k_CellCount);
		for (const auto index : land_reuse::ChangedCountryCells(cells, built))
		{
			const int x = index / 17;
			const int z = index % 17;
			if (SetBlockCellCountry(block, x, z, built[index]))
			{
				_changedCorners.Add(corner + glm::ivec2(x, z));
				++restored;
			}
		}
	}
	MakeDigest();
	CommitAltitudeChanges();
	return restored;
}

std::vector<land_reuse::CellCountry> LandIsland::ChangedCountries() const
{
	std::vector<land_reuse::CellCountry> changed;
	for (size_t block = 0; block < _landBlocks.size(); ++block)
	{
		const auto& cells = _landBlocks[block].GetLndBlock()->cells;
		const auto corner = _landBlocks[block].GetBlockPosition() * static_cast<int>(k_CellCount);
		const auto indices = land_reuse::ChangedCountryCells(cells, _builtCountries.at(block));
		const auto corners =
		    land_reuse::CountriesOfBlock(static_cast<uint16_t>(corner.x), static_cast<uint16_t>(corner.y), indices, cells);
		changed.insert(changed.end(), corners.begin(), corners.end());
	}
	return changed;
}

std::vector<land_reuse::CellAltitude> LandIsland::ChangedAltitudes() const
{
	std::vector<land_reuse::CellAltitude> changed;
	for (size_t block = 0; block < _landBlocks.size(); ++block)
	{
		const auto& cells = _landBlocks[block].GetLndBlock()->cells;
		const auto corner = _landBlocks[block].GetBlockPosition() * static_cast<int>(k_CellCount);
		const auto indices = land_reuse::ChangedCells(cells, _builtAltitudes.at(block));
		const auto corners =
		    land_reuse::CornersOfBlock(static_cast<uint16_t>(corner.x), static_cast<uint16_t>(corner.y), indices, cells);
		changed.insert(changed.end(), corners.begin(), corners.end());
	}
	return changed;
}

void LandIsland::CommitAltitudeChanges()
{
	MainThreadQueue::CheckDirect(MainThreadApi::Graphics, "LandIsland::CommitAltitudeChanges");
	if (_changedCorners.Empty())
	{
		return;
	}
	// An encode on the encode thread reads the blocks that change, thus it ends first
	if (Locator::graphicsDevice::has_value())
	{
		Locator::graphicsDevice::value().FinishWorkBeside();
	}
	// With data only, the land has no vertices and no textures to change. Only the record of the changes goes.
	if (_uploads == graphics::UploadMode::DataOnly)
	{
		std::ranges::fill(_changedCells, decltype(_changedCells)::value_type {});
		_changedCorners = {};
		return;
	}
	const auto sources = TextureSources();
	std::vector<uint8_t> rgba;
	for (size_t i = 0; i < _landBlocks.size(); ++i)
	{
		auto& changed = _changedCells[i];
		if (changed.Empty())
		{
			continue;
		}
		const auto* vertexMemory =
		    Locator::graphicsDevice::value().Alloc(static_cast<uint32_t>(LandBlock::k_VertexCount * sizeof(LandVertex)));
		auto* vertexBytes = Locator::graphicsDevice::value().Bytes(vertexMemory).data();
		_landBlocks[i].BuildMesh(*this, std::span(reinterpret_cast<LandVertex*>(vertexBytes), LandBlock::k_VertexCount));
		_blockVertices->Update(static_cast<uint32_t>(i * LandBlock::k_VertexCount), vertexMemory);
		// The ground's materials follow the height, so the changed cells are painted again. A block's texture has a
		// row for each texel along x, so x is the texture's height and z its width.
		const auto cellCount = changed.maximum - changed.minimum + 1;
		const auto perCell = block_texture::TexelsPerCellOf(_textureResolution);
		std::vector<uint16_t> texels(static_cast<size_t>(cellCount.x * cellCount.y) * perCell * perCell);
		block_texture::PaintCellTexels(_landBlocks[i].GetLndBlock()->cells, sources, changed.minimum, cellCount, texels);
		rgba.resize(texels.size() * 4);
		block_texture::ToRgba(texels, rgba);
		_blockTextures->UpdateLayerRegion(
		    static_cast<uint16_t>(i), glm::u16vec2(changed.minimum.y * perCell, changed.minimum.x * perCell),
		    glm::u16vec2(cellCount.y * perCell, cellCount.x * perCell), rgba.data(), static_cast<uint32_t>(rgba.size()));
		_coarseRepaints.blocks.push_back(i);
		// The game paints the whole block again, with its footprints, when the land under it changes height. At the full
		// resolution the painted cells go with the block, so that its texture without footprints is not painted again in
		// full. The low resolution has no such cells: the footprints paint the whole block again.
		if (_textureResolution == block_texture::Resolution::Full)
		{
			_repaintedBlocks.push_back(
			    {.block = i,
			     .cells = RepaintedBlock::Cells {.first = changed.minimum, .count = cellCount, .texels = std::move(texels)}});
		}
		else
		{
			_repaintedBlocks.push_back({.block = i, .cells = std::nullopt});
		}
		changed = {};
	}
	// The height map's changed corners, a texel each, two 16-bit values a texel: its height in units and its cell's split
	const auto first =
	    glm::max(_changedCorners.minimum - glm::ivec2(_extentIndexMin) * static_cast<int>(k_CellCount), glm::ivec2(0));
	const auto resolution = glm::ivec2(_heightMap->GetResolution());
	const auto last =
	    glm::min(_changedCorners.maximum - glm::ivec2(_extentIndexMin) * static_cast<int>(k_CellCount), resolution - 1);
	if (glm::all(glm::lessThanEqual(first, last)))
	{
		const auto size = last - first + 1;
		std::vector<uint16_t> heights(static_cast<size_t>(size.x * size.y) * 2, 0);
		for (int z = 0; z < size.y; ++z)
		{
			for (int x = 0; x < size.x; ++x)
			{
				const auto corner = first + glm::ivec2(x, z) + glm::ivec2(_extentIndexMin) * static_cast<int>(k_CellCount);
				const auto& cell = GetCell(glm::u16vec2(corner));
				const auto texel = static_cast<size_t>(z * size.x + x) * 2;
				heights[texel] = HeightUnitsOf(cell, corner.x, corner.y);
				heights[texel + 1] = cell.properties.split != 0 ? 255 : 0;
			}
		}
		_heightMap->UpdateLayerRegion(0, glm::u16vec2(first), glm::u16vec2(size), heights.data(),
		                              static_cast<uint32_t>(heights.size() * sizeof(uint16_t)));
	}
	_changedCorners = {};
}

void LandIsland::DumpTextures() const
{
	_blockTextures->DumpTexture();
}

std::vector<uint16_t> LandIsland::CreateHeightMap() const
{
	// 16x16 cells but the last is shared
	// max of 32x32 block grid
	// max of 512 x 512 pixels
	// extra pixel at the end of the map
	std::vector<uint16_t> data;
	const auto extentSize = _extentIndexMax - _extentIndexMin + glm::u16vec2(1, 1);
	const auto resolution = extentSize * static_cast<uint16_t>(k_CellCount) + static_cast<uint16_t>(1);
	// Two 16-bit values a corner: its height in units, and whether its cell is split the other way
	data.resize(static_cast<size_t>(resolution.x) * resolution.y * 2, 0);

	for (const auto& block : _landBlocks)
	{
		const auto blockOffset = static_cast<glm::u16vec2>(block.GetBlockPosition() * 16);
		const auto mapPos = block.GetBlockPosition() - static_cast<glm::ivec2>(_extentIndexMin);
		for (int y = 0; y < k_CellCount; y++)
		{
			for (int x = 0; x < k_CellCount; x++)
			{
				const auto offset = glm::u16vec2(x, y);
				const auto cellPos = mapPos * static_cast<int>(k_CellCount) + static_cast<glm::ivec2>(offset);
				const auto& cell = GetCell(blockOffset + offset);
				const auto texel = static_cast<size_t>((cellPos.y * resolution.x) + cellPos.x) * 2;
				if (texel + 1 < data.size())
				{
					const auto corner = blockOffset + offset;
					data.at(texel) = HeightUnitsOf(cell, corner.x, corner.y);
					data.at(texel + 1) = cell.properties.split != 0 ? 255 : 0;
				}
			}
		}
	}
	return data;
}

std::vector<uint8_t> LandIsland::CreateLuminosityMap() const
{
	// As the height map: a texel for each cell's corner, with the far edge's from the next block's cells
	const auto extentSize = _extentIndexMax - _extentIndexMin + glm::u16vec2(1, 1);
	const auto resolution = extentSize * static_cast<uint16_t>(k_CellCount) + static_cast<uint16_t>(1);
	std::vector<uint8_t> data(static_cast<size_t>(resolution.x) * resolution.y, 0xFF);
	for (const auto& block : _landBlocks)
	{
		const auto blockOffset = static_cast<glm::u16vec2>(block.GetBlockPosition() * 16);
		const auto mapPos = block.GetBlockPosition() - static_cast<glm::ivec2>(_extentIndexMin);
		for (int y = 0; y < k_CellCount; y++)
		{
			for (int x = 0; x < k_CellCount; x++)
			{
				const auto offset = glm::u16vec2(x, y);
				const auto cellPos = mapPos * static_cast<int>(k_CellCount) + static_cast<glm::ivec2>(offset);
				data.at(ToIndex(cellPos.y * resolution.x + cellPos.x)) = GetCell(blockOffset + offset).luminosity;
			}
		}
	}
	return data;
}

std::vector<uint8_t> LandIsland::CreateCellColourMap() const
{
	// As the luminosity map, four bytes a texel
	const auto extentSize = _extentIndexMax - _extentIndexMin + glm::u16vec2(1, 1);
	const auto resolution = extentSize * static_cast<uint16_t>(k_CellCount) + static_cast<uint16_t>(1);
	std::vector<uint8_t> data(static_cast<size_t>(resolution.x) * resolution.y * 4, 0);
	for (const auto& block : _landBlocks)
	{
		const auto blockOffset = static_cast<glm::u16vec2>(block.GetBlockPosition() * 16);
		const auto mapPos = block.GetBlockPosition() - static_cast<glm::ivec2>(_extentIndexMin);
		for (int y = 0; y < k_CellCount; y++)
		{
			for (int x = 0; x < k_CellCount; x++)
			{
				const auto offset = glm::u16vec2(x, y);
				const auto cellPos = mapPos * static_cast<int>(k_CellCount) + static_cast<glm::ivec2>(offset);
				const auto& cell = GetCell(blockOffset + offset);
				const auto at = static_cast<size_t>(cellPos.y * resolution.x + cellPos.x) * 4;
				// Red and blue swapped, as the game reads them
				data.at(at) = cell.b;
				data.at(at + 1) = cell.g;
				data.at(at + 2) = cell.r;
				data.at(at + 3) = 0xFF;
			}
		}
	}
	return data;
}

void LandIsland::DumpMaps() const
{
	auto data = CreateHeightMap();
	FILE* fptr = fopen("dump.raw", "wb");
	fwrite(data.data(), data.size() * sizeof(data[0]), 1, fptr);
	fclose(fptr);
}

void LandIsland::PaintSeaFloorLayer(const block_texture::Sources& sources)
{
	// EXPERIMENT (not for merge): the layer after the blocks' layers is the ground under the sea, in the country that
	// most of the cells at sea level are in. Only the full texture size has it.
	if (_countries.empty() || block_texture::SideOf(_textureResolution) != block_texture::k_Side)
	{
		return;
	}
	std::vector<lnd::LNDCell> allCells;
	for (const auto& block : _landBlocks)
	{
		const auto& cells = block.GetLndBlock()->cells;
		allCells.insert(allCells.end(), std::begin(cells), std::end(cells));
	}
	std::vector<uint8_t> texels(block_texture::k_BlockBytes);
	const auto country = std::min<size_t>(block_texture::SeaFloorCountry(allCells), _countries.size() - 1);
	block_texture::PaintSeaFloor(_countries[country], sources, texels);
	_blockTextures->UpdateLayer(static_cast<uint16_t>(_landBlocks.size()), texels.data(), static_cast<uint32_t>(texels.size()));
}

void LandIsland::PaintBlockTextures(const block_texture::Sources& sources)
{
	// A pool of threads paints the blocks, each block straight into the memory that the device then takes
	const auto& device = Locator::graphicsDevice::value();
	const auto blockBytes = block_texture::BlockBytesOf(_textureResolution);
	const auto painters = MakeWorkerPool();
	const auto cellsOf = [this](size_t block) {
		return std::span<const lnd::LNDCell>(_landBlocks[block].GetLndBlock()->cells);
	};
	if (device.UpdatesLayerRuns())
	{
		// The OpenGL renderer gives a run of blocks to the device in one update. In Firefox with WebGL 2, one update
		// for each block kept the game waiting for the GPU process for more than 10 seconds when Land 1 loaded.
		const auto runs = block_texture::RunsOf(_landBlocks.size(), blockBytes, block_texture::k_MaxRunBytes);
		std::vector<const graphics::DeviceMemory*> painted(runs.size());
		std::vector<std::span<uint8_t>> paintedBytes(_landBlocks.size());
		for (size_t i = 0; i < runs.size(); ++i)
		{
			painted[i] = device.Alloc(static_cast<uint32_t>(runs[i].count * blockBytes));
			const auto bytes = device.Bytes(painted[i]);
			for (size_t j = 0; j < runs[i].count; ++j)
			{
				paintedBytes[runs[i].first + j] = bytes.subspan(j * blockBytes, blockBytes);
			}
		}
		block_texture::BuildBlocks(_landBlocks.size(), cellsOf, sources, *painters,
		                           [&paintedBytes](size_t block) { return paintedBytes[block]; });
		for (size_t i = 0; i < runs.size(); ++i)
		{
			_blockTextures->UpdateLayersFromMemory(static_cast<uint16_t>(runs[i].first), static_cast<uint16_t>(runs[i].count),
			                                       painted[i]);
		}
		return;
	}
	std::vector<const graphics::DeviceMemory*> painted(_landBlocks.size());
	std::ranges::generate(painted, [&device, blockBytes] { return device.Alloc(static_cast<uint32_t>(blockBytes)); });
	std::vector<std::span<uint8_t>> paintedBytes(painted.size());
	std::ranges::transform(painted, paintedBytes.begin(), [&device](const auto* memory) { return device.Bytes(memory); });
	block_texture::BuildBlocks(_landBlocks.size(), cellsOf, sources, *painters,
	                           [&paintedBytes](size_t block) { return paintedBytes[block]; });
	for (size_t block = 0; block < painted.size(); ++block)
	{
		_blockTextures->UpdateLayerFromMemory(static_cast<uint16_t>(block), painted[block]);
	}
}

void LandIsland::GiveDeviceDataAgain()
{
	if (_uploads == graphics::UploadMode::DataOnly || _blockTextures == nullptr || _landBlocks.empty())
	{
		return;
	}
	PaintBlockTextures(TextureSources());
	const auto heights = CreateHeightMap();
	_heightMap->GiveTexelsAgain(std::span(reinterpret_cast<const uint8_t*>(heights.data()), heights.size() * sizeof(uint16_t)));
	_luminosityMap->GiveTexelsAgain(CreateLuminosityMap());
	_cellColourMap->GiveTexelsAgain(CreateCellColourMap());
	if (_coarsePages != nullptr)
	{
		for (size_t layer = 0; layer < _coarsePageBlocks.size(); ++layer)
		{
			const auto& blocks = _coarsePageBlocks[layer];
			_coarsePages->UpdateLayer(static_cast<uint16_t>(layer), blocks.data(), static_cast<uint32_t>(blocks.size()));
		}
	}
	if (_blockVertices != nullptr)
	{
		const auto& device = Locator::graphicsDevice::value();
		const auto vertexCount = _landBlocks.size() * LandBlock::k_VertexCount;
		const auto* vertexMemory = device.Alloc(static_cast<uint32_t>(vertexCount * sizeof(LandVertex)));
		const auto vertices = std::span(reinterpret_cast<LandVertex*>(device.Bytes(vertexMemory).data()), vertexCount);
		for (size_t i = 0; i < _landBlocks.size(); ++i)
		{
			_landBlocks[i].BuildMesh(*this, vertices.subspan(i * LandBlock::k_VertexCount, LandBlock::k_VertexCount));
		}
		_blockVertices->Update(vertexMemory);
	}
	if (_blockTriangles != nullptr)
	{
		_blockTriangles->ForEach(
		    [](std::span<const uint16_t> indices, const LandBlock::TriangleRun& run) { run.page->Write(run.first, indices); });
	}
}

block_texture::Sources LandIsland::TextureSources() const
{
	return {
	    .countries = _countries,
	    .materials = _materialTexels,
	    .noise = _noiseMap,
	    .bump = _bump,
	    .resolution = _textureResolution,
	};
}

void LandIsland::PaintBlockTexels(size_t block, std::span<uint16_t> texels) const
{
	if (block >= _landBlocks.size())
	{
		return;
	}
	block_texture::BuildBlockTexels(_landBlocks[block].GetLndBlock()->cells, TextureSources(), texels);
}

void LandIsland::SetBlockTexels(size_t block, std::span<const uint16_t> texels)
{
	if (block >= _landBlocks.size() || _blockTextures == nullptr)
	{
		return;
	}
	// The texels go straight into the memory that the device then takes, with no copy between
	const auto& device = Locator::graphicsDevice::value();
	const auto* memory = device.Alloc(static_cast<uint32_t>(block_texture::BlockBytesOf(_textureResolution)));
	block_texture::ToBlockRgba(texels, device.Bytes(memory));
	_blockTextures->UpdateLayerFromMemory(static_cast<uint16_t>(block), memory);
	_coarseRepaints.blocks.push_back(block);
}

void LandIsland::SetBlockTexelsPart(size_t block, glm::ivec2 first, glm::ivec2 size, std::span<const uint16_t> texels)
{
	if (block >= _landBlocks.size() || _blockTextures == nullptr || size.x <= 0 || size.y <= 0 ||
	    texels.size() < static_cast<size_t>(size.x) * static_cast<size_t>(size.y))
	{
		return;
	}
	// A block's texture has a row for each texel along x, so x is the texture's height and z its width
	std::vector<uint8_t> rgba(static_cast<size_t>(size.x) * static_cast<size_t>(size.y) * 4);
	block_texture::ToRgba(texels.first(static_cast<size_t>(size.x) * static_cast<size_t>(size.y)), rgba);
	_blockTextures->UpdateLayerRegion(static_cast<uint16_t>(block), glm::u16vec2(first.y, first.x),
	                                  glm::u16vec2(size.y, size.x), rgba.data(), static_cast<uint32_t>(rgba.size()));
	_coarseRepaints.blocks.push_back(block);
}

void LandIsland::PaintBlocksTexels(std::span<const size_t> blocks, const PaintTexels& paint, WorkerPool& pool)
{
	if (_blockTextures == nullptr)
	{
		return;
	}
	// The memory comes from the device on this thread. Each lane paints a block into its own texels, then puts them into
	// the memory of the block, and this thread gives the memory to the device.
	const auto& device = Locator::graphicsDevice::value();
	const auto bytes = static_cast<uint32_t>(block_texture::BlockBytesOf(_textureResolution));
	std::vector<const graphics::DeviceMemory*> memories(blocks.size(), nullptr);
	std::vector<std::span<uint8_t>> rgba(blocks.size());
	for (size_t i = 0; i < blocks.size(); ++i)
	{
		if (blocks[i] < _landBlocks.size())
		{
			memories[i] = device.Alloc(bytes);
			rgba[i] = device.Bytes(memories[i]);
		}
	}
	const auto side = static_cast<size_t>(block_texture::SideOf(_textureResolution));
	_laneTexels.resize(std::max(_laneTexels.size(), pool.GetLaneCount()));
	for (auto& texels : _laneTexels)
	{
		texels.resize(side * side);
	}
	pool.ForEach(blocks.size(), [this, &paint, &rgba, &memories](size_t i, size_t lane) {
		if (memories[i] == nullptr)
		{
			return;
		}
		auto& texels = _laneTexels[lane];
		paint(i, texels);
		block_texture::ToBlockRgba(texels, rgba[i]);
	});
	for (size_t i = 0; i < blocks.size(); ++i)
	{
		if (memories[i] != nullptr)
		{
			_blockTextures->UpdateLayerFromMemory(static_cast<uint16_t>(blocks[i]), memories[i]);
			_coarseRepaints.blocks.push_back(blocks[i]);
		}
	}
}

std::vector<LandIslandInterface::RepaintedBlock> LandIsland::TakeRepaintedBlocks()
{
	return std::exchange(_repaintedBlocks, {});
}
