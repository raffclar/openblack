/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/common.hpp>
#include <glm/vec2.hpp>

#include "3D/BlockTexture.h"
#include "3D/LandIslandInterface.h"
#include "3D/SharedIndexLists.h"
#include "Visual/UploadMode.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack
{
struct LandData;
namespace land_mask
{
struct LandMask;
}
namespace graphics
{
class IndexBuffer;
class VertexBuffer;
} // namespace graphics

class LandIsland final: public LandIslandInterface
{
public:
	/// The land of a landscape file, with the marks of its mask when it has one
	explicit LandIsland(const std::filesystem::path& path, const land_mask::LandMask* mask = nullptr);
	explicit LandIsland(const LandData& data);
	~LandIsland() noexcept;

	void LoadFromFile(const std::filesystem::path& path, const land_mask::LandMask* mask = nullptr);

	[[nodiscard]] float GetHeightAt(glm::vec2) const override;
	[[nodiscard]] glm::vec3 GetNormalAt(glm::vec2) const override;
	[[nodiscard]] bool HeightInputs(const MapReach& reach, std::vector<std::byte>& bytes) const override;
	[[nodiscard]] const LandBlock* GetBlock(const glm::u8vec2& coordinates) const;
	[[nodiscard]] const lnd::LNDCell& GetCell(const glm::u16vec2& coordinates) const override;
	[[nodiscard]] const lnd::LNDCell* FindCell(const glm::u16vec2& coordinates) const override;
	[[nodiscard]] std::optional<uint8_t> FindBuiltAltitude(const glm::u16vec2& coordinates) const override;
	void SetCellAltitude(glm::u16vec2 coordinates, uint8_t altitude) override;
	void SetCellCountry(glm::u16vec2 coordinates, uint8_t country) override;
	void CommitAltitudeChanges() override;
	size_t RestoreBuiltAltitudes() override;
	[[nodiscard]] std::vector<land_reuse::CellAltitude> ChangedAltitudes() const override;
	size_t RestoreBuiltCountries() override;
	[[nodiscard]] std::vector<land_reuse::CellCountry> ChangedCountries() const override;
	[[nodiscard]] uint64_t LandDigest() const override { return _digest; }

	// Debug
	void DumpTextures() const override;
	void DumpMaps() const override;

private:
	void Build(const LandData& data);
	[[nodiscard]] std::vector<uint16_t> CreateHeightMap() const;
	[[nodiscard]] std::vector<uint8_t> CreateLuminosityMap() const;
	[[nodiscard]] std::vector<uint8_t> CreateCellColourMap() const;
	std::vector<LandBlock> _landBlocks;
	std::vector<lnd::LNDCountry> _countries;
	/// The lakes above the sea of a generated land
	land_lakes::LakeMap _lakes;
	std::vector<uint16_t> _materialTypes;

	/// One more than the index of each block of the map, [x * 32 + z], or 0 where there is no land
	std::array<uint16_t, 1024> _blockIndexLookup {0};

	/// What the blocks' textures are painted from, kept to paint them again when the land changes height
	std::vector<uint16_t> _materialTexels;
	std::vector<uint8_t> _bump;
	[[nodiscard]] block_texture::Sources TextureSources() const;
	/// Paints the texture of each block from the land into the layers of the block textures
	void PaintBlockTextures(const block_texture::Sources& sources);
	/// A rectangle of cells or corners, empty until something is added to it
	struct ChangedArea
	{
		glm::ivec2 minimum {std::numeric_limits<int>::max()};
		glm::ivec2 maximum {std::numeric_limits<int>::min()};
		void Add(glm::ivec2 point)
		{
			minimum = glm::min(minimum, point);
			maximum = glm::max(maximum, point);
		}
		[[nodiscard]] bool Empty() const { return maximum.x < minimum.x; }
	};
	/// Of each block, the cells whose corners changed height since its drawing last caught up
	std::vector<ChangedArea> _changedCells;
	/// The map's corners that changed height since the height map last caught up
	ChangedArea _changedCorners;
	/// Of each block, the altitude of each of its 17 by 17 cells when the land was built
	std::vector<std::vector<uint8_t>> _builtAltitudes;
	/// Of each block, the country of each of its 17 by 17 cells when the land was built
	std::vector<std::vector<uint8_t>> _builtCountries;
	/// The digest of the altitudes and the countries of the land now (see LandDigest)
	uint64_t _digest {0};
	/// Makes the digest of the land again from each cell corner of each block
	void MakeDigest();
	/// Sets the country of a cell of a block, [x * 17 + z], and notes the cells that its drawing must paint again.
	/// Returns true when the country changed.
	bool SetBlockCellCountry(size_t block, int x, int z, uint8_t country);
	/// Sets the altitude of a cell of a block, [x * 17 + z], and notes the cells that its drawing must make again.
	/// Returns true when the altitude changed.
	bool SetBlockCellAltitude(size_t block, int x, int z, uint8_t altitude);
	/// Gives each copy of a cell corner to a change of one block's cell, (block, x, z), which returns true when the cell
	/// changed. A changed corner is drawn again at the next commit.
	void SetCorner(glm::u16vec2 coordinates, const std::function<bool(size_t, int, int)>& change);

	// Renderer, Dynamics
public:
	[[nodiscard]] std::vector<LandBlock>& GetBlocks() override { return _landBlocks; }
	[[nodiscard]] const std::vector<LandBlock>& GetBlocks() const override { return _landBlocks; }
	[[nodiscard]] const std::vector<lnd::LNDCountry>& GetCountries() const override { return _countries; }
	[[nodiscard]] const land_lakes::LakeMap* GetLakeMap() const override { return _lakes.Empty() ? nullptr : &_lakes; }
	[[nodiscard]] std::span<const uint16_t> GetMaterialTypes() const override { return _materialTypes; }

	[[nodiscard]] const graphics::Texture2D& GetHeightMap() const override { return *_heightMap; }
	[[nodiscard]] const graphics::Texture2D& GetLuminosityMap() const override { return *_luminosityMap; }
	[[nodiscard]] const graphics::Texture2D& GetCellColourMap() const override { return *_cellColourMap; }
	[[nodiscard]] const graphics::Texture2D& GetBlockTextures() const override { return *_blockTextures; }
	[[nodiscard]] int GetBlockTextureSide() const override { return block_texture::SideOf(_textureResolution); }
	[[nodiscard]] const graphics::Texture2D* GetCoarsePages() const override { return _coarsePages.get(); }
	[[nodiscard]] glm::vec4 GetCoarsePageSlot(size_t block) const override
	{
		return block < _coarsePageSlots.size() ? _coarsePageSlots[block] : glm::vec4(0.0f);
	}
	void PaintBlockTexels(size_t block, std::span<uint16_t> texels) const override;
	void SetBlockTexels(size_t block, std::span<const uint16_t> texels) override;
	void SetBlockTexelsPart(size_t block, glm::ivec2 first, glm::ivec2 size, std::span<const uint16_t> texels) override;
	void PaintBlocksTexels(std::span<const size_t> blocks, const PaintTexels& paint, WorkerPool& pool) override;
	[[nodiscard]] std::vector<RepaintedBlock> TakeRepaintedBlocks() override;
	[[nodiscard]] CoarseRepaints TakeCoarseRepaints() override { return std::exchange(_coarseRepaints, {}); }
	void GiveDeviceDataAgain() override;

	[[nodiscard]] glm::mat4 GetOrthoView() const override { return _view; }
	[[nodiscard]] glm::mat4 GetOrthoProj() const override { return _proj; }
	[[nodiscard]] U16Extent2 GetIndexExtent() const override { return U16Extent2 {_extentIndexMin, _extentIndexMax}; }
	[[nodiscard]] Extent2 GetExtent() const override { return Extent2 {_extentMin, _extentMax}; }

	uint8_t GetNoise(glm::u8vec2 pos) override;

private:
	std::unique_ptr<graphics::Texture2D> _heightMap;
	std::unique_ptr<graphics::Texture2D> _luminosityMap;
	std::unique_ptr<graphics::Texture2D> _cellColourMap;
	std::unique_ptr<graphics::Texture2D> _blockTextures;
	/// The texels that each lane of a pool paints a block into, kept to use their memory again
	std::vector<std::vector<uint16_t>> _laneTexels;
	/// The resolution the blocks' textures are painted at, from the detail level when the land loads
	block_texture::Resolution _textureResolution {block_texture::Resolution::Full};
	std::unique_ptr<graphics::Texture2D> _coarsePages;
	/// The compressed blocks of each layer of the coarse pages. The land gives them to the graphics device again after a
	/// restore, because the device keeps no copy.
	std::vector<std::vector<uint8_t>> _coarsePageBlocks;
	std::vector<glm::vec4> _coarsePageSlots;
	/// Every block's vertices, a run of them each
	std::unique_ptr<graphics::VertexBuffer> _blockVertices;
	/// The blocks' triangle sets, each made once and shared by every block drawing the same triangles
	std::unique_ptr<SharedIndexLists<graphics::IndexBuffer>> _blockTriangles;

	/// The paints of the blocks' textures since the last TakeCoarseRepaints
	CoarseRepaints _coarseRepaints;
	/// The blocks whose textures were painted again with no footprints since the footprints last caught up
	std::vector<RepaintedBlock> _repaintedBlocks;
	/// With data only, as on the dedicated server, the land keeps the sizes of its maps and textures, and it makes no
	/// texture, no vertex buffer and no painted block on the graphics device
	graphics::UploadMode _uploads {graphics::UploadMode::Device};
	glm::mat4 _proj;
	glm::mat4 _view;
	glm::u16vec2 _extentIndexMin;
	glm::u16vec2 _extentIndexMax;
	glm::vec2 _extentMin;
	glm::vec2 _extentMax;

	std::array<uint8_t, 256 * 256> _noiseMap;
};
} // namespace openblack

/*
LH3DIsland methods:
AdjustAlti((void *))
BuildSoundTGA((char *))
Create((void))
CreateCommonPart((void))
CreateSmallBump((void))
Draw((void))
DrawUnderWater((void))
GetAltitude((LH3DMapCoords const &))
GetAltitudeAndSetColorSpecular((LH3DMapCoords const &,ulong *,ulong *))
GetCell((long,long))
GetColorAndSpecular((LH3DMapCoords const &,ulong *,ulong *))
GetColorAndSpecular((LHPoint const *,ulong *,ulong *))
GetCountry((long,long,uchar &))
GetFogValue((LHPoint const *,ulong,ulong *))
GetIndex((long,long))
GetNormal((LH3DMapCoords const &,LHPoint *))
GetTerrainMaterial((ulong,ulong))
IsCompressed((void))
LoadFromDisk((char *))
PreDraw((void))
RayCast((LHPoint const &,LHPoint const &,float *,float *))
RayCastFrom2DPoint((LHCoord const &,float *,float *,bool,float))
RayCastInternal((float,float,float,float,float,float))
Release((void))
ReleaseSmallBump((void))
RequestUpdateAllTextures((void))
SaveOnDisk((char *))
SetColor((long,long,uchar))
SetCountry((long,long,long))
SetFileToLoad((char *))
SetFogColor((float,float,float,ulong))
SetFogMinMax((float,float))
SetHeightAsByte((long,long,long))
UseLowResTexture((int))
*/
