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

#include <span>
#include <vector>

#include "landgen/Biomes.h"
#include "landgen/Grid.h"
#include "landgen/Lakes.h"
#include "landgen/Terrain.h"

/// The sand round the lakes above the sea. Each lake gets the same edge as the sea shore: wet sand on its bed and its
/// shore, then a beach of the same width rule as the beaches of the sea. The rule measures each height from the level of
/// the nearest lake, not from the sea level.
namespace openblack::landgen::lakeshore
{
/// The ground of the land that the rule reads, one value at each corner
struct Ground
{
	/// The altitudes that the game draws
	const Grid<float>& altitudes;
	/// The largest difference of altitude to the next corner
	const Grid<float>& slopes;
	const Grid<float>& temperature;
	/// The width of a beach at each corner, in corners from the water, as the beaches of the sea have
	const Grid<float>& beachWidths;
};

enum class Shore : uint8_t
{
	/// Not a part of the edge of a lake
	Land,
	/// The water and the shore of a lake: wet sand, as the bed of the sea
	Bed,
	/// The beach round a lake: sand, as the beaches of the sea
	Beach,
};

struct Shores
{
	Grid<Shore> shore;
	/// The distance to the water of the nearest lake, in corners. A corner far from all lakes has a very large value.
	Grid<float> distance;
};

/// Finds the edge of each lake. A corner is a beach when all of these conditions are true:
/// - It is not more than the beach width from the water of a lake.
/// - It is above the level of that lake, by less than the beach altitude over the sea level of the thresholds.
/// - It is gentler than the beach slope and warmer than the beach temperature.
/// - It is below the alpine altitude.
/// Other ground near the water is wet sand, as the coast of the sea: the ground on the corners of the shore steps of the
/// sea, lower than the top of the wet sand of the coast over the level.
[[nodiscard]] Shores Find(const Ground& ground, std::span<const lakes::Lake> lakes, const biomes::Thresholds& thresholds);

struct StepSettings
{
	/// The shore of a lake is this far over its level, as the lakes give it
	float freeboard {0.25f};
	/// The steepest face from the ground near the water to the ground behind it, in height units for each corner. It is
	/// the steepest such face round the lakes of the eight vanilla lands (139 altitude units, 9.3 m for each metre, on the
	/// land for two gods). Zero or less gives no limit.
	float steepest {139.0f};
	/// The water next to the land is this far under the shore, in height units. On the eight vanilla lands, each corner
	/// of water next to the land (round the sea and round each lake) is one altitude under the first shore step, and the
	/// water farther out is two altitudes under it.
	float edgeBelow {1.0f};
	/// The water farther from the land is this far under the shore, in height units. On the eight vanilla lands, the
	/// water two or more corners from the land is at altitude 0, two altitudes under the first shore step.
	float floorBelow {2.0f};
	/// The spread of the end of the flat strip round a lake. Out of the first terrain::k_StepRings rings, a corner is in
	/// the steps when it is as near to the water as the edge of its part of the shore (see terrain::StripEdgeAt). On the
	/// eight vanilla lands, the ground round the lakes has the spread of the sea coasts: 66% and 69% at altitude 4 or lower
	/// four corners from the water, against 65% and 63% round the sea. With no edges, the steps end four corners from the
	/// water.
	std::span<const terrain::StripEdge> stripEdges {};
	/// The seed and the waves across the map of the noise that puts each corner of a shore at its place in the spread
	uint64_t seed {0};
	float frequency {9.0f};
};

/// Gives each lake the shore steps of the sea, measured from the shore of the lake. The rule lowers the ground near the
/// water and does not lift it:
/// - The first three corners from the water are at the height of the shore. The game draws them flush with the water.
/// - The fourth corner is one altitude over the shore, as the first ground above the sea. Each corner of the first three
///   rings round the water (see terrain::k_StepRings) is in the steps, so the diagonal corner three corners away gets
///   the fourth step.
/// - Behind the steps, a corner goes down only when its face to a lower corner is steeper than the steepest face of the
///   settings. Round the lakes of the vanilla lands, the ground behind the fourth corner rises as the land does, often in a
///   steep wall.
/// No corner of a lake changes, and no corner goes under the shore of a lake that is near it. Thus no lake spills over.
/// The ground in the places to keep (for example the flat ground of a start) does not change. The ground in the places
/// of `stepped` (for example the flat ground of the towns) gets the shore steps, but does not go down behind them. On
/// the lands of the story, the ground in the shore steps has the steps, also next to a town.
/// The result is the list of the corners that went down.
[[nodiscard]] std::vector<uint32_t> ShoreSteps(Grid<float>& heights, std::span<const lakes::Lake> lakes,
                                               std::span<const lakes::Keep> keep, const StepSettings& settings,
                                               std::span<const lakes::Keep> stepped = {});

/// Gives the bed of each lake the edge of the sea bed. A corner of water (at or under the level of its lake) that
/// touches a corner that is not water of that lake (one of its eight neighbours) goes up to edgeBelow under the shore,
/// but never over the level. Thus the ground next to the water is not steep, as round the sea. A corner of water that is
/// higher than that does not change. The result is the list of the corners that went up.
[[nodiscard]] std::vector<uint32_t> EdgeTheBeds(Grid<float>& heights, std::span<const lakes::Lake> lakes,
                                                const StepSettings& settings);

/// Gives the bed of each lake the floor of the sea bed. A corner of water (at or under the level of its lake) that does
/// not touch a corner that is not water of that lake goes to floorBelow under the shore, but never over the level. The
/// water of the lake does not change, because each such corner stays under the level. The result is the list of the
/// corners that changed.
[[nodiscard]] std::vector<uint32_t> FloorTheBeds(Grid<float>& heights, std::span<const lakes::Lake> lakes,
                                                 const StepSettings& settings);
} // namespace openblack::landgen::lakeshore
