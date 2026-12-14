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
#include <optional>
#include <span>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"

// What stands in each of the map's cells, in the order the game keeps it, which is the order every search of a cell
// meets things in. Each cell has two lists: the buildings, trees, features and other things that stay put, then
// everything that moves. A search of a cell goes through the first list, then the second.
//
// Where a thing goes in its lists depends on what it is:
// - buildings, features, trees and the like go to the front of the first list of every cell they cover, so the
//   newest is met first;
// - piles, bubbles and other things that count as staying put but can be carried go to the back of the first list,
//   behind everything already there;
// - the living and the other things that move go to the front of the second list, so whoever came into the cell last
//   is met first.
// Taking a thing out keeps the others in their order. A thing that moves to another cell is taken out and put in again
// the same way, so it goes to the front (or back) of its new cell.
//
// A building covers the cells its outline touches: the outline is a circle the size of the larger side of the model's
// box, or, for a box more than 1.4 times as long as it is wide, a row of circles the width of the box along its
// length, tested against a circle of 7.1 units at the middle of each cell round it. A thing that touches no cell's
// circle is put in the cell in the middle of the square looked at.
//
// Pure structures and functions, tested on their own.

namespace openblack::ecs::map_cells
{

/// Where a thing goes in a cell
enum class Placement : uint8_t
{
	/// The front of the list of things that stay put: buildings, features and trees
	FixedFront,
	/// The back of the list of things that stay put: piles, bubbles and other things that can be carried
	FixedBack,
	/// The front of the list of things that move
	MobileFront,
};

/// A land block is this many cells a side
inline constexpr int32_t k_BlockCells = 16;
/// The land has at most this many blocks a side
inline constexpr int32_t k_BlocksPerSide = 32;

/// What stands on each of the land's blocks, in the order the game keeps it for drawing. Every time a thing goes into a
/// cell it goes to the back of its block's list, unless it was the last to go into that block; every time it is taken
/// out of a cell, the last of the block's list takes its place, unless it was the last taken out of that block. So a
/// building covering several cells of a block is in its list once. Things in cells of no block the land has (open sea)
/// go to one list of their own. A thing taken out of a block it isn't in drops the last of the block's list, as the
/// game's does; that can't happen while things go in and come out through the cells.
class BlockLists
{
public:
	BlockLists();

	/// The blocks the land has, by their column and row; until told, every block holds its own. Set before anything
	/// goes in.
	void SetLandBlocks(std::span<const glm::ivec2> blocks);
	[[nodiscard]] bool LandBlocksKnown() const { return _landBlocksKnown; }

	void Insert(glm::ivec2 cell, entt::entity entity);
	void Remove(glm::ivec2 cell, entt::entity entity);
	/// The things on a block the land has, none for one it hasn't
	[[nodiscard]] std::span<const entt::entity> OnBlock(glm::ivec2 block) const;
	/// The things in cells of no block the land has
	[[nodiscard]] std::span<const entt::entity> OffBlocks() const { return _off.things; }
	void Clear();

private:
	struct List
	{
		std::vector<entt::entity> things;
		entt::entity lastIn {entt::null};
		entt::entity lastOut {entt::null};

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.things, self.lastIn, self.lastOut);
		}
	};
	[[nodiscard]] List& ListOf(glm::ivec2 cell);

	std::vector<List> _blocks;
	std::vector<bool> _onLand;
	bool _landBlocksKnown {false};
	List _off;

public:
	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self._blocks, self._onLand, self._landBlocksKnown, self._off);
	}
};

/// The things of one cell in one row of memory: the things that stay put, then the things that move. A cell with few
/// things keeps them in the cell itself, so a read of the cell does not go to a second place in memory. The order is
/// the same as two lists, one after the other.
class CellThings
{
public:
	/// A cell keeps this many things in itself; a cell with more keeps all of them in a list of its own
	static constexpr size_t k_Inside = 4;

	/// Everything in the cell: the things that stay put, then the things that move
	[[nodiscard]] std::span<const entt::entity> All() const
	{
		return {_outside.empty() ? _inside.data() : _outside.data(), _count};
	}
	[[nodiscard]] std::span<const entt::entity> Fixed() const { return All().first(_fixed); }
	[[nodiscard]] std::span<const entt::entity> Mobile() const { return All().subspan(_fixed); }
	/// Whether the cell keeps its things in itself
	[[nodiscard]] bool Inside() const { return _outside.empty(); }

	void Insert(Placement placement, entt::entity entity);
	/// Takes out the first copy of a thing, keeping the others in their order. A thing that stays put is looked for
	/// before a thing that moves. Returns false, with no change, when the thing is not in the cell.
	bool Remove(entt::entity entity);
	/// Puts in these lists in place of all that the cell holds
	void Assign(std::span<const entt::entity> fixed, std::span<const entt::entity> mobile);

private:
	void InsertAt(uint32_t place, entt::entity entity);
	void EraseAt(uint32_t place);

	std::array<entt::entity, k_Inside> _inside {};
	/// All the things of the cell when it holds more than k_Inside, else empty
	std::vector<entt::entity> _outside;
	uint32_t _count {0};
	/// How many of the things at the start stay put
	uint32_t _fixed {0};
};

/// The two lists of every cell of the map
class CellLists
{
public:
	explicit CellLists(uint32_t cellsPerSide = map_coords::k_MapCells);

	/// What stands on each land block, kept as things go in and come out of the cells
	[[nodiscard]] const BlockLists& Blocks() const { return _blocks; }
	[[nodiscard]] BlockLists& Blocks() { return _blocks; }

	/// A cell's index, x times the cells a side plus z; none off the map
	[[nodiscard]] std::optional<uint32_t> IndexOf(glm::ivec2 cell) const;

	void Insert(uint32_t cell, entt::entity entity, Placement placement);
	/// Takes a thing out of a cell, from whichever list it is in, keeping the others in their order
	void Remove(uint32_t cell, entt::entity entity);
	[[nodiscard]] std::span<const entt::entity> Fixed(uint32_t cell) const;
	[[nodiscard]] std::span<const entt::entity> Mobile(uint32_t cell) const;
	/// Everything in a cell as a search meets it: the things that stay put, then the things that move
	[[nodiscard]] std::vector<entt::entity> All(uint32_t cell) const;
	/// Puts everything in a cell into the list, in the same order as All. The list loses what it held before.
	void AllInto(uint32_t cell, std::vector<entt::entity>& out) const;
	void Clear();

	[[nodiscard]] uint32_t CellsPerSide() const { return _cellsPerSide; }

	/// The two lists of a cell, as a saved game keeps them
	struct SavedCell
	{
		uint32_t cell {0};
		std::vector<entt::entity> fixed;
		std::vector<entt::entity> mobile;

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.cell, self.fixed, self.mobile);
		}
	};
	/// Every cell that holds things, in the order that the cells took their first things, with its lists in order
	[[nodiscard]] std::vector<SavedCell> SavedCells() const;
	/// Puts back the cells that SavedCells gave, in place of every list of a cell. The lists of the blocks stay.
	/// Returns false, with no change, when a cell is not on the map.
	bool RestoreCells(std::span<const SavedCell> cells);

private:
	/// Adds the cell to the list of the used cells, once only
	void MarkUsed(uint32_t cell);

	[[nodiscard]] glm::ivec2 CellAt(uint32_t cell) const;

	uint32_t _cellsPerSide;
	std::vector<CellThings> _cells;
	/// One for each cell that is in the list of the used cells. A cell that is not used has no things, so a read of the
	/// cell looks only here. This list is small, thus a search of many cells reads less memory.
	std::vector<uint8_t> _cellUsed;
	BlockLists _blocks;
	/// The cells that have had anything in them, the only ones there is anything to clear. Each cell is in it once, in
	/// the order that the cells took their first things.
	std::vector<uint32_t> _used;
};

/// The outline of a building on the ground, from its model's box, placed and scaled
struct Outline
{
	/// The middle of the box on the ground
	glm::vec2 centre {0.0f};
	/// Half the box's width (along the model's x) and depth (along its z), scaled
	glm::vec2 halfSize {0.0f};
	/// Half the box's diagonal, scaled: the cells looked at are those within it, and a unit more, of the middle
	float halfDiagonal {0.0f};
	/// Which way the model's x points across the land, a unit long
	glm::vec2 axis {1.0f, 0.0f};
};

/// The outline of a model's box, centred at `boxCentre` with half sides `boxHalfSize` (unscaled), for the model placed
/// at a position (taken to the map's whole units, as the game keeps it), turned and scaled
[[nodiscard]] Outline OutlineOfBox(glm::vec3 position, const glm::mat3& rotation, float scale, glm::vec3 boxCentre,
                                   glm::vec3 boxHalfSize);

/// The radius of the circle at the middle of each cell that a building's outline is tested against
inline constexpr float k_CellTestRadius = 7.1f;
/// A box longer than this many times its width is a row of circles rather than one
inline constexpr float k_RoundBoxRatio = 1.4f;

/// A circle of the outline, on the ground
struct Circle
{
	glm::vec2 centre {0.0f};
	float radius {0.0f};
};

/// The circles a building's outline is made of: one, or a row along the box's length. The first is the bounding circle
/// that a cell must touch before the row is tried, and is all there is for a round box.
struct OutlineCircles
{
	Circle bounds;
	std::vector<Circle> row;
};
[[nodiscard]] OutlineCircles CirclesOf(const Outline& outline);

/// Whether a cell's circle touches an outline
[[nodiscard]] bool Touches(const OutlineCircles& circles, glm::ivec2 cell);

/// The cells a building covers, x by x and in each x by z, the order the building goes into them
[[nodiscard]] std::vector<glm::ivec2> CellsCovered(const Outline& outline, uint32_t cellsPerSide = map_coords::k_MapCells);

} // namespace openblack::ecs::map_cells
