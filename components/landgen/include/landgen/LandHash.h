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

#include "landgen/Generator.h"

namespace openblack::landgen
{
/// The hashes of the parts of a generated land. Two computers that make the same land from the same settings get the
/// same hashes. When the hashes are different, the first different part shows the stage to examine.
struct LandHashes
{
	/// The height of each corner in height units
	uint64_t heights {0};
	/// The bytes of each cell: colour, luminosity, altitude, country, water and sound
	uint64_t cells {0};
	/// The rivers and the lakes above the sea
	uint64_t water {0};
	/// The trees, rocks and other features, the forests, the fairy rings, the pillars and the shrines
	uint64_t features {0};
	/// The cursed places, the swamps and their puffs of mist
	uint64_t cursed {0};
	/// The start areas, the temples, the towns, their buildings, people and fields
	uint64_t towns {0};
	/// The paths and their lanterns
	uint64_t paths {0};

	/// One hash of all the parts
	[[nodiscard]] uint64_t All() const;

	bool operator==(const LandHashes&) const = default;
};

/// The hashes of the parts of a land. The stage times are not in the hashes, because they change on each run.
[[nodiscard]] LandHashes HashesOf(const GeneratedLand& land);

/// The settings of a small land of 129 corners for a count of players, which the generator makes quickly. The tests and
/// the hash tool use it to compare the lands of two platforms.
[[nodiscard]] Settings SmallHashSettings(uint64_t seed, uint32_t players);
} // namespace openblack::landgen
