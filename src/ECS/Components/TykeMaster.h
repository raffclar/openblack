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

#include <optional>

#include <entt/entity/entity.hpp>

namespace openblack::ecs::components
{

/// In Creature Isle, a young creature (a tyke) that a script links to an older creature, its master. The tyke follows
/// its master and learns from it.
struct TykeMaster
{
	/// The creature that is the master of this tyke
	entt::entity master {entt::null};
	/// The tyke follows its master. A new link turns this on.
	bool follow {true};
	/// The tyke does what it learned from an action of its master. The mark goes when its action ends.
	bool copiesMaster {false};
	/// The place of this link among the links of all tykes. A link that a script made earlier has a lower number.
	uint32_t order {0};
};

/// In Creature Isle, the link values that the mind file of a creature keeps, as the last change of the link left them. No
/// rule of the game reads them. A creature with no record has the values of a new creature.
struct TykeLinkRecord
{
	/// The place of the master in the list of creatures when the link started, or the place that the last mind file
	/// gave. The place is -1 when the creature has no master.
	int32_t masterPlace {-1};
	/// Whether the creature followed its master when the link stopped, or the value that the last mind file gave
	bool follow {false};
};

/// In Creature Isle, the game turn when a master last saw to each problem of its tyke. Empty when it never did.
struct TykeCare
{
	std::optional<uint32_t> healed;
	std::optional<uint32_t> fed;
	std::optional<uint32_t> rested;
};

/// In Creature Isle, a creature that a script made a tyke. It is no longer a tyke when a script stops it following its
/// master. A tyke learns a miracle from fewer sightings than a grown creature.
struct Tyke
{
};

} // namespace openblack::ecs::components
