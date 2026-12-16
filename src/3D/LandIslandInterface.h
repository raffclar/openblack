/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/mat4x4.hpp>
#include <landgen/HeightCurve.h>

#include "Extent.h"
#include "LandLakes.h"
#include "LandReuse.h"
#include "MapReach.h"

namespace openblack
{
class LandBlock;
class WorkerPool;
namespace graphics
{
class FrameBuffer;
class Texture2D;
} // namespace graphics
namespace lnd
{
struct LNDCell;
struct LNDCountry;
} // namespace lnd
class LandIslandInterface
{
public:
	virtual ~LandIslandInterface() = default;

	static const uint8_t k_CellCount;
	/// Cells along each side of the map
	static constexpr int32_t k_MapCellsPerSide = 512;
	static const float k_HeightUnit;
	static const float k_CellSize;
	/// The small bump detail drawn over the land near the camera: its colour and its alpha
	static constexpr entt::hashed_string k_SmallBumpTextureId = entt::hashed_string("raw/smallbump");
	static constexpr entt::hashed_string k_SmallBumpAlphaTextureId = entt::hashed_string("raw/smallbumpa");

	/// Whether a land is loaded; before the first one is, nothing else may be asked
	[[nodiscard]] virtual bool IsLoaded() const { return true; }
	/// The height of the land at a world position, as the game works it out
	[[nodiscard]] virtual float GetHeightAt(glm::vec2) const = 0;
	[[nodiscard]] virtual glm::vec3 GetNormalAt(glm::vec2) const = 0;
	/// Adds to the bytes the cell data that GetHeightAt reads for all the points in the reach. Two equal byte lists
	/// give equal heights at each point of the reach. Returns false when the land cannot give them; the default land
	/// cannot.
	[[nodiscard]] virtual bool HeightInputs(const MapReach& /*reach*/, std::vector<std::byte>& /*bytes*/) const
	{
		return false;
	}
	[[nodiscard]] virtual const lnd::LNDCell& GetCell(const glm::u16vec2& coordinates) const = 0;
	/// The cell at the given coordinates in the 17x17 cell array of its block, so the neighbours at +1 (z + 1),
	/// +17 (x + 1) and +18 are also valid. Null outside the map or where there is no block.
	[[nodiscard]] virtual const lnd::LNDCell* FindCell(const glm::u16vec2& coordinates) const = 0;
	/// The altitude of a cell corner when the land was built, before the game changed it. Nothing outside the map or
	/// where there is no block. A land that cannot change gives the altitude that it has now.
	[[nodiscard]] virtual std::optional<uint8_t> FindBuiltAltitude(const glm::u16vec2& coordinates) const;
	/// Sets a cell corner's altitude while the game runs, in every block that shares the corner. The land the game reads
	/// changes at once; its drawing follows at the next CommitAltitudeChanges. Lands that can't change ignore it.
	virtual void SetCellAltitude(glm::u16vec2 /*coordinates*/, uint8_t /*altitude*/) {}
	/// Sets the country of a cell corner while the game runs, in every block that shares the corner. The ground's texture
	/// follows at the next CommitAltitudeChanges. Lands that can't change ignore it.
	virtual void SetCellCountry(glm::u16vec2 /*coordinates*/, uint8_t /*country*/) {}
	/// The land's drawing catches up with the altitudes set since the last time: the shapes of the blocks that changed,
	/// the height map, and the blocks' textures, whose ground follows the height
	virtual void CommitAltitudeChanges() {}
	/// Puts each cell corner back to the altitude that it had when the land was built. Only the blocks that change are
	/// made again, as for CommitAltitudeChanges. Returns the count of the block cells that changed.
	virtual size_t RestoreBuiltAltitudes() { return 0; }
	/// The cell corners whose altitude is not the altitude of the land as the game built it, with their altitudes now.
	/// A corner on the edge of a block can come once for each block that keeps a copy of it.
	[[nodiscard]] virtual std::vector<land_reuse::CellAltitude> ChangedAltitudes() const { return {}; }
	/// Puts the country of each cell corner back to the country that it had when the land was built. Only the blocks that
	/// change are painted again, as for CommitAltitudeChanges. Returns the count of the block cells that changed.
	virtual size_t RestoreBuiltCountries() { return 0; }
	/// The cell corners whose country is not the country of the land as the game built it, with their countries now.
	/// A corner on the edge of a block can come once for each block that keeps a copy of it.
	[[nodiscard]] virtual std::vector<land_reuse::CellCountry> ChangedCountries() const { return {}; }
	/// The digest of the altitude and the country of each cell corner of the map (see land_reuse::CornerDigest). Two lands
	/// with the same altitudes and countries give the same digest. The checksum of each turn mixes it in.
	[[nodiscard]] virtual uint64_t LandDigest() const { return 0; }

	// Debug
	virtual void DumpTextures() const = 0;
	virtual void DumpMaps() const = 0;

	[[nodiscard]] virtual std::vector<LandBlock>& GetBlocks() = 0;
	[[nodiscard]] virtual const std::vector<LandBlock>& GetBlocks() const = 0;
	[[nodiscard]] virtual const std::vector<lnd::LNDCountry>& GetCountries() const = 0;
	/// The lakes above the sea, which only a generated land has. Nothing on a land with none.
	[[nodiscard]] virtual const land_lakes::LakeMap* GetLakeMap() const { return nullptr; }
	/// The height of the water at a place: the level of a lake above the sea there, or else the sea level, 0. The
	/// ground is under the water where it is lower than this.
	[[nodiscard]] float GetWaterLevelAt(glm::vec2 position) const
	{
		const auto* lakes = GetLakeMap();
		return lakes != nullptr ? lakes->WaterLevelAt(position) : land_lakes::k_SeaLevel;
	}
	/// Whether the corner of a cell is under the water of a lake above the sea. Always false on a land with no such lake.
	[[nodiscard]] bool IsUnderLake(glm::u16vec2 coordinates) const;
	/// The terrain type of each of the land's materials, which the countries blend by index: what the ground is
	/// made of, for its sounds. Empty when no land is loaded.
	[[nodiscard]] virtual std::span<const uint16_t> GetMaterialTypes() const { return {}; }

	[[nodiscard]] virtual const graphics::Texture2D& GetHeightMap() const = 0;
	/// Each cell corner's luminosity, laid out as the height map, 255 where there is no block
	[[nodiscard]] virtual const graphics::Texture2D& GetLuminosityMap() const = 0;
	/// Each cell corner's colour, laid out as the height map and black where there is no block. The game reads a
	/// cell's colour bytes with red and blue swapped, as Direct3D's colours keep them, and so does this.
	[[nodiscard]] virtual const graphics::Texture2D& GetCellColourMap() const = 0;
	/// The blocks' painted textures (see block_texture), a layer for each block in the order of GetBlocks
	[[nodiscard]] virtual const graphics::Texture2D& GetBlockTextures() const = 0;
	/// The coarse texture pages the landscape file keeps, a layer each, or null when it has none. The coarse land
	/// (detail level 0) draws every block from them.
	[[nodiscard]] virtual const graphics::Texture2D* GetCoarsePages() const { return nullptr; }
	/// Where a block's coarse texture is on the pages: x the layer, yz where its square starts (0 to 1 across the
	/// page), w 1; all 0 when there are no pages
	[[nodiscard]] virtual glm::vec4 GetCoarsePageSlot(size_t /*block*/) const { return glm::vec4(0.0f); }
	/// The texels along a side of each block's texture: 256, or 128 at the low resolution of the lowest detail levels
	[[nodiscard]] virtual int GetBlockTextureSide() const { return 256; }
	/// Paints a block's own texture again into ARGB texels at 4 bits a channel, with no footprints (see block_texture).
	/// The texels are GetBlockTextureSide on each side, a row for each texel along x.
	virtual void PaintBlockTexels(size_t /*block*/, std::span<uint16_t> /*texels*/) const {}
	/// Puts ARGB texels at 4 bits a channel in place of a block's texture, for example with its footprints painted in
	virtual void SetBlockTexels(size_t /*block*/, std::span<const uint16_t> /*texels*/) {}
	/// Puts ARGB texels at 4 bits a channel in place of a part of a block's texture, as SetBlockTexels does for all of it.
	/// The part starts at a row (along x) and a column (along z), and holds a row of `size.y` texels for each of its
	/// `size.x` rows.
	virtual void SetBlockTexelsPart(size_t /*block*/, glm::ivec2 /*first*/, glm::ivec2 /*size*/,
	                                std::span<const uint16_t> /*texels*/)
	{
	}
	/// Paints the texels of the block at an index of the blocks, GetBlockTextureSide on each side. The lanes of a pool
	/// call it at the same time for different indices.
	using PaintTexels = std::function<void(size_t index, std::span<uint16_t> texels)>;
	/// Puts the texels that paint gives for each block in place of its texture, as SetBlockTexels does. The lanes of the
	/// pool share the work.
	virtual void PaintBlocksTexels(std::span<const size_t> blocks, const PaintTexels& paint, WorkerPool& /*pool*/)
	{
		std::vector<uint16_t> texels(static_cast<size_t>(GetBlockTextureSide()) * static_cast<size_t>(GetBlockTextureSide()));
		for (size_t i = 0; i < blocks.size(); ++i)
		{
			paint(i, texels);
			SetBlockTexels(blocks[i], texels);
		}
	}
	/// A block whose texture the land painted again with no footprints
	struct RepaintedBlock
	{
		/// The texels of a rectangle of the block's cells, as the land painted them (see block_texture::PaintCellTexels)
		struct Cells
		{
			glm::ivec2 first {0};
			glm::ivec2 count {0};
			std::vector<uint16_t> texels;
		};
		size_t block {0};
		/// The cells that the land painted again, or none when it painted the whole block
		std::optional<Cells> cells;
	};
	/// The blocks whose textures the land painted again with no footprints since the last call, in the order it painted
	/// them: each block after a land loads, and the cells of the blocks that change height
	[[nodiscard]] virtual std::vector<RepaintedBlock> TakeRepaintedBlocks() { return {}; }
	/// The paints of the blocks' textures since the last call. Each paint also samples the block's coarse texture again.
	struct CoarseRepaints
	{
		/// A new land loaded, and its blocks have no coarse texture yet
		bool newLand {false};
		/// The blocks painted, in the order of the paints. A block can come more than one time.
		std::vector<size_t> blocks;
	};
	[[nodiscard]] virtual CoarseRepaints TakeCoarseRepaints() { return {}; }
	/// Gives the graphics data of the land again after a restore of the device: it paints the texture of each block as
	/// the land does when it loads, and gives the vertices and the triangles of the blocks. The graphics device keeps no
	/// copy of these, thus the renderer calls this after it makes the device again.
	virtual void GiveDeviceDataAgain() {}

	[[nodiscard]] virtual U16Extent2 GetIndexExtent() const = 0;
	[[nodiscard]] virtual glm::mat4 GetOrthoView() const = 0;
	[[nodiscard]] virtual glm::mat4 GetOrthoProj() const = 0;
	[[nodiscard]] virtual Extent2 GetExtent() const = 0;
	virtual uint8_t GetNoise(glm::u8vec2 pos) = 0;

	/// The height of the land at a map position, in 1/65536 of a cell. It is interpolated
	/// over the triangle of the cell the position is in, the way the land is drawn, with land at sea level flat unless
	/// told otherwise (as the game only does to find a fish farm's open sea).
	[[nodiscard]] float GetAltitude(int32_t mapX, int32_t mapZ, bool seaLevelFlat = true) const;
	/// The script's answer when it asks for the height of the land where there is no land
	static constexpr float k_NoScriptLandHeight = -10.0f;
	/// The height of the land at a point that a script asks for, in metres. The script gets k_NoScriptLandHeight when
	/// the cell of the point is off the map, has no block, or has its first corner at altitude 0.
	[[nodiscard]] float GetScriptLandHeight(glm::vec3 position) const;
	/// Adds to the bytes the cell data that GetAltitude reads for all the map points in the reach. Two equal byte lists
	/// give equal altitudes at each point of the reach. Returns false when the reach is too large to compare quickly.
	[[nodiscard]] bool AltitudeInputs(const MapReach& reach, std::vector<std::byte>& bytes) const;
	/// A world coordinate in 1/65536 of a cell (map_coords::ToFixed)
	[[nodiscard]] static int32_t ToMapCoords(float unit);
	/// The height the game draws land of a height in units at: land at or below sea level is drawn flat at height 0. On a
	/// land of the story, the height in units is the altitude of the cell.
	[[nodiscard]] static float GetDrawnAltitude(uint16_t units);

	/// The corners along each side of the map
	static constexpr int32_t k_MapCornersPerSide = k_MapCellsPerSide + 1;
	/// True when the land keeps the height of each corner in more units than its altitude byte holds: a generated land
	/// with high mountains. A land of the story has no height field: the height of a corner is its altitude.
	[[nodiscard]] bool HasHeightField() const { return !_heightUnits.empty(); }
	/// The height units of each altitude: one for each altitude unit on a land of the story
	[[nodiscard]] const landgen::HeightCurve& GetHeightCurve() const { return _heightCurve; }
	/// The height of a map corner in units of 0.67 m: the altitude of the cell on a land of the story, or the value of the
	/// height field. The cell is the cell of the corner (x, z), for example from FindCell.
	[[nodiscard]] uint16_t HeightUnitsOf(const lnd::LNDCell& cell, int32_t x, int32_t z) const;
	/// The height of a map corner in units of 0.67 m; 0 off the map or where there is no block
	[[nodiscard]] uint16_t CornerUnits(glm::u16vec2 corner) const;
	/// The height in metres of the highest ground that the land can have: 170.85 m on a land of the story
	[[nodiscard]] float HighestHeight() const;
	/// The height in units of a map corner when the land was built, as FindBuiltAltitude gives the altitude
	[[nodiscard]] std::optional<uint16_t> FindBuiltHeightUnits(const glm::u16vec2& coordinates) const;
	/// How many times the heights of the land changed. A copy of the heights compares it to know when to copy again.
	[[nodiscard]] uint64_t HeightChanges() const { return _heightChanges; }

protected:
	/// Counts a change of the heights of the land
	void NoteHeightChange() { ++_heightChanges; }
	/// Gives the land a height field: the height units of each corner, [x * 513 + z], and the curve of its altitudes.
	/// No units give a land of the story.
	void SetHeightField(const landgen::HeightCurve& curve, std::vector<uint16_t> units);
	/// Sets the height units of a corner of the height field to those of the altitude on the curve. A land with no
	/// height field does not change.
	void SetFieldAltitude(int32_t x, int32_t z, uint8_t altitude);
	[[nodiscard]] std::vector<uint16_t>& HeightField() { return _heightUnits; }
	[[nodiscard]] const std::vector<uint16_t>& BuiltHeightField() const { return _builtHeightUnits; }

private:
	landgen::HeightCurve _heightCurve;
	std::vector<uint16_t> _heightUnits;
	/// The height field when the land was built
	std::vector<uint16_t> _builtHeightUnits;
	uint16_t _highestUnits {255};
	uint64_t _heightChanges {0};
};
} // namespace openblack
