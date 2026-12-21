/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>

#include <span>

/// Which part of a model gives the places of the vertices of a part
namespace openblack::mesh_part_vertices
{

struct Part
{
	/// Whether bones move the part
	bool hasBones;
	/// Whether the part has groups of vertices, each on a bone
	bool hasGroups;
	size_t vertices;
};

/// The part whose vertices place a part: itself, but for a part without bones that comes after a part with bones.
///
/// The game moves the vertices of each part of a model with bones into one list. A part without bones moves none, so its
/// triangles use the places that the part before it left there. The giants of Creature Isle have such parts: the boxes
/// about their bones. No model of the base game has one.
[[nodiscard]] constexpr size_t SourceOf(std::span<const Part> parts, size_t index)
{
	if (parts[index].hasBones || parts[index].hasGroups)
	{
		return index;
	}
	for (auto before = index; before > 0; --before)
	{
		const auto& part = parts[before - 1];
		if (part.hasBones && part.vertices >= parts[index].vertices)
		{
			return before - 1;
		}
	}
	return index;
}

} // namespace openblack::mesh_part_vertices
