/*******************************************************************************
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
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/OrientedText.h"
#include "Enums.h"

namespace openblack
{
namespace lnd
{
struct LNDCell;
}

/// What a marker on the temple's map stands for, each a mesh of data/citadel/icons
enum class TempleMapMarkerKind : uint8_t
{
	Temple,
	Creature,
	Challenge,
};

/// A marker on the temple's map, in the main room, and its colour
struct TempleMapMarker
{
	TempleMapMarkerKind kind;
	glm::vec3 position;
	glm::u8vec3 colour;
	/// Where the glow under it is drawn, in the room: a tenth above the marker, but a challenge's at the challenge's own
	/// place in the world, as the game draws it (far outside the room, so it is never seen)
	std::optional<glm::vec3> glow;
};

/// How the map shows the influence of the players in the main room. The map moves a point of the world to the offset
/// plus the point times the scale. The map does not turn the point.
struct TempleMapInfluence
{
	glm::vec3 offset;
	float scale;
	[[nodiscard]] glm::vec3 ToRoom(glm::vec3 world) const { return offset + (world * scale); }
};

/// The island in relief over the main room's pool.
///
/// The map has a vertex at every eighth cell of the land, two a block, 65 by 65 over the 32 by 32 blocks there can be.
/// It is framed on the blocks the island has, so that its diagonal is 11 units however big the island, and centred in
/// the room. Every frame it takes the land's heights and brightness afresh, and fades out at the coast.
class TempleMap
{
public:
	/// The cell of the land at cell coordinates, null where there is no block (LandIslandInterface::FindCell)
	using FindCell = std::function<const lnd::LNDCell*(glm::u16vec2)>;
	/// The height in units of 0.67 m of the map corner at cell coordinates, whose cell FindCell gave
	/// (LandIslandInterface::HeightUnitsOf). Without it, the height of a corner is the altitude of its cell.
	using HeightUnits = std::function<uint16_t(const lnd::LNDCell&, glm::u16vec2)>;
	static constexpr int32_t k_Vertices = 65;
	static constexpr int32_t k_Blocks = 32;
	/// How long the map's diagonal is, in the room's units
	static constexpr float k_Diagonal = 11.0f;
	/// The world units to a vertex of the map: 8 cells of 10
	static constexpr float k_WorldPerVertex = 80.0f;
	/// The world units the land's texture spans, along x and z
	static constexpr float k_TextureSpan = k_WorldPerVertex * (k_Vertices - 1);
	/// The colour of the glow under each marker on the map: a dim, warm grey. The game gives it as blue 0x61, green
	/// 0x6E and red 0x7C.
	static constexpr glm::u8vec3 k_MarkerGlowColour {0x7C, 0x6E, 0x61};

	/// Frames the map on the blocks the land has. False without any.
	bool Frame(const FindCell& findCell);

	/// Takes the land's heights and brightness, and gives the map's triangles in the main room, textured by
	/// the land seen from above, its u along x and v along z across the texture's span. The heights come from
	/// heightUnits, as the land's mesh reads them. The fade at the coast follows the altitude of each cell.
	void Build(const FindCell& findCell, std::vector<OrientedTextVertex>& triangles, const HeightUnits& heightUnits = {});

	/// Where a point of the world, in x and z, lies on the map, at the height of the map's land
	/// there as last built
	[[nodiscard]] glm::vec3 ToMap(glm::vec2 world) const;
	/// The point of the world in x and z under a point of the map
	[[nodiscard]] glm::vec2 ToWorld(glm::vec3 map) const;
	/// The room's units to a world unit across the map
	[[nodiscard]] float GetWorldScale() const { return _scale / k_WorldPerVertex; }
	/// How the map shows the influence of the players: the world's origin goes to the map's point above it, and all
	/// the axes take the map's scale
	[[nodiscard]] TempleMapInfluence GetInfluencePlacement() const
	{
		return {.offset = ToMap(glm::vec2(0.0f)), .scale = GetWorldScale()};
	}

	/// The colour the map marks a player's things in: the player's colour, black as white, lightened a quarter of the
	/// way to white. Without a player, white. Some lands of the story (landNumber) swap the colours of some players.
	[[nodiscard]] static glm::u8vec3 MarkerColour(std::optional<PlayerNames> player, int32_t landNumber);
	/// Where a marker of a thing at a point of the world stands on the map: on the cell the thing is in
	[[nodiscard]] glm::vec3 MarkerPosition(glm::vec2 world) const;

private:
	/// The map's units to a vertex, and the vertex at its centre, doubled
	float _scale {0.0f};
	glm::ivec2 _centre {0, 0};
	/// The land's height in units at each vertex, as last built, rows along z
	std::array<uint16_t, static_cast<size_t>(k_Vertices* k_Vertices)> _heightUnits {};
};

} // namespace openblack
