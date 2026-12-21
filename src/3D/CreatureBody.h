/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <map>
#include <string>
#include <string_view>

#include <entt/core/hashed_string.hpp>
#include <entt/fwd.hpp>

#include "Enums.h"

namespace openblack::creature
{
class CreatureBody
{
public:
	enum class Appearance : uint32_t
	{
		Unknown,
		Base,
		Good,
		Evil,
		Strong,
		Weak,
		Fat,
		Thin
	};
};

/**
 * Returns an ECS ID representing the mesh resource for the given creature mesh file name.
 * For example, "A_Tiger2_Evil" returns the "evil" variant mesh resource ID and
 * "A_Tiger2_Base" returns the "base" variant.
 * @param fileName The creature mesh file name
 * @return A unique ID pointing to the mesh
 */
entt::id_type GetIdFromMeshName(const std::string& fileName);
entt::id_type GetIdFromType(CreatureType species, CreatureBody::Appearance appearance);
/// The species a creature mesh file name is of, as GetIdFromMeshName reads it, or Unknown
[[nodiscard]] CreatureType GetSpeciesFromMeshName(const std::string& fileName);
/// The id of what moves the species' body (creature::CreatureRig)
[[nodiscard]] entt::id_type GetRigId(CreatureType species);

/// In Creature Isle, the mesh of a female creature, by its file and its id. This one mesh replaces all seven meshes of the
/// species, and it has the bones of the tiger.
inline constexpr CreatureType k_FemaleSpecies = CreatureType::Tiger;
inline constexpr std::string_view k_FemaleMeshName = "bunny";
inline constexpr entt::id_type k_FemaleMeshId = entt::hashed_string::value("creature/female");

/// The species' row in the game's creature tables, which start with the Giant Ape and then follow the species in order.
/// The two species of Creature Isle follow the Gorilla, in rows 17 and 18.
[[nodiscard]] constexpr size_t InfoRow(CreatureType species)
{
	if (species == CreatureType::GiantApe)
	{
		return 0;
	}
	const auto value = static_cast<size_t>(species);
	return species < CreatureType::GiantApe ? value : value - 1;
}
} // namespace openblack::creature
