/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>
#include <string>

#include <entt/fwd.hpp>

#include "Creature/CreatureBornWith.h"
#include "Creature/CreatureMorph.h"
#include "Enums.h"

namespace openblack::ecs::components
{

struct Creature
{
	/// The player the creature belongs to
	PlayerNames owner;
	/// Whether it is the one creature its owner can put a leash on. Each player has at most one; the leash system keeps
	/// it so, making a player's first creature theirs to lead.
	bool leashable {false};
	CreatureType species;
	entt::id_type mind;
	/// What the creature has become, which its body shows: alignment from -1 (evil) to 1 (good), fatness and strength
	/// from 0 to 1
	float alignment {0.0f};
	/// A change to its alignment still to come, as what its miracles did to the world moves it: it scales the change of a
	/// turn and is then gone
	float pendingAlignment {0.0f};
	float fatness {0.5f};
	float strength {0.5f};
	/// How big the creature is: 1 is about 15 units tall, whatever its species' mesh
	float size {1.0f};
	/// The order in which the game made the creatures: a creature made later has a larger number
	uint64_t made {0};
	/// Its place in the order of all the things the game made, which the game keeps with it in a save
	uint32_t creationIndex {0};
	/// The size its body is shown at. It follows its own size once a turn, at the start of its turn, smaller while it is in
	/// its temple's pen; a script that sets its size or height, a move without a walk and a loaded mind set it at once. So
	/// a growth later in the turn shows only from the next turn. None before its first turn, when its own size shows.
	std::optional<float> shownSize;
	/// The share of the player's creature's size a script keeps it growing or shrinking towards, turn by turn; none
	/// unless a script asks
	std::optional<float> autoScale;
	/// The magic mushrooms and toadstools it has eaten. Each full hundred makes it want to get high, and makes it mentally
	/// ill. This is the only count: the player's statistics and the creature's scroll in the temple show it too.
	uint32_t magicMushroomsEaten {0};
	/// How many objects its miracles have destroyed
	float objectsDestroyed {0.0f};
	/// How many times it started to eat a thing that its hand held
	float timesEaten {0.0f};
	/// Whether a miracle that takes the last of its life knocks it out; a script can make it unable to die, when such a
	/// miracle gives it back all its life instead
	bool canDie {true};
	/// Whether a script lets it go into a vortex that leads away from the land: while it is on the leash it may then go
	/// near one and be taken, rather than keep away. No creature may until a script says so
	bool mayGoThroughVortex {false};
	/// Its own name, shown in the fight panel and on the Creature Cave's scroll; empty shows no name
	std::u16string name;
	/// The values that its body got when the game made it, or that it took from the last mind file that it loaded
	creature_born::BornWith bornWith {};
	/// A value that is not 0 tells the draw to show its body with the environment map added over every part (see
	/// creature_environment_map). A new creature has 0, and a body takes the value from a mind file that has it.
	uint32_t environmentMap {0};
};

/// The size its body is shown at: its own size at the start of its turn, or the smaller one while it is in its temple's
/// pen. Whatever goes by how big the creature looks and moves (its height, weight, reach, pace, animation speed, how much
/// magic it can hold) takes this one; only its growth, eating, effort and what is saved of it keep to its own size. It is
/// kept within the sizes a creature can be drawn at, however big or small its own size is. Only a script that sets its
/// height puts it outside these sizes, until the start of its next turn.
[[nodiscard]] inline float ShownSize(const Creature& creature)
{
	return creature.shownSize.value_or(creature_morph::ClampScale(creature.size));
}

/// Shows its body at the size at once, kept within the sizes a creature can be drawn at
inline void ShowAtSize(Creature& creature, float size)
{
	creature.shownSize = creature_morph::ClampScale(size);
}
} // namespace openblack::ecs::components
