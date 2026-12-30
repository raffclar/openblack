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

#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Enums.h"
#include "Magic/SpellChants.h"
#include "Magic/SpellRules.h"
#include "Particles/ParticleSpellLink.h"

namespace openblack::ecs::components
{

/// Who casts a miracle and pays for it
struct SpellCaster
{
	enum class Kind : uint8_t
	{
		/// Gone: the miracle closes down
		None,
		/// A player, by hand or, for the neutral player, by script
		Player,
		/// A creature (its casting comes later)
		Creature,
		/// Any other object, which gives it all the prayer power it asks for
		Object,
	};
	Kind kind {Kind::None};
	PlayerNames player {PlayerNames::NEUTRAL};
	/// The creature or object, none for a player
	entt::entity entity {entt::null};
	/// A player's miracle cast from a seed made without an icon of their worship (a seed from a globe or a dispenser when
	/// they have no icon for it): the player made that seed themself, and tops up its miracle with nothing
	bool withoutIcon {false};
	/// A player's miracle from a seed made at a worship site's icon: the site tops it up
	entt::entity worshipSite {entt::null};
	/// A spell icon made the miracle: a seed that an icon made cast it. A creature does not learn such a miracle when no
	/// seed is linked to it.
	bool madeBySpellIcon {false};
	/// The worship site's spell icon that made the seed, which the motes of prayer power fly from to the miracle. None
	/// for a miracle not topped up by a site.
	entt::entity icon {entt::null};
};

/// A running miracle. Its places are map positions, and its directions are in the world.
struct Spell
{
	MagicType magicType {MagicType::None};
	magic::SpellClass spellClass {magic::SpellClass::General};
	SpellCaster caster;
	magic::SpellChants chants;
	/// Seconds it has run, and how long it may, negative for until its prayer power runs out
	float age {0.0f};
	float duration {-1.0f};
	/// How big it was cast: a shield's radius, a fireball's size
	float magnitude {magic::k_DefaultSpellMagnitude};
	/// The map position where it acts now: where it was cast, then where its last event happened. A storm takes the map
	/// position of its cloud, and a flock takes the map position of its leader.
	map_coords::MapCoords place;
	/// The map position where it was cast. While the hand holds it, it follows the hand.
	map_coords::MapCoords castPlace;
	/// The map position where it was cast first. It does not move.
	map_coords::MapCoords originalCastPlace;
	/// The way it was cast, and the movement of its last event
	glm::vec3 direction {0.0f};
	glm::vec3 movement {1.0f, 0.0f, 0.0f};
	/// What it hands its particle effect each turn
	particles::ProcessInfo processInfo;
	/// Its particle effect, 0 for none
	uint32_t effect {0};
	/// A further effect at the point it was cast that plays out by itself, such as a storm's swirl, 0 for none
	uint32_t castEffect {0};
	/// The seed in the hand that cast it, if any
	entt::entity seed {entt::null};
	/// The object it was cast on, if any: a creature spell goes once its creature has
	entt::entity target {entt::null};
	/// The thing that cast it, as the scripts see it (see spell_creator::CreatorOf). None once its caster is gone.
	entt::entity creator {entt::null};
	bool closedDown {false};
	/// Its magic type starts a particle effect: it lives while that does
	bool hasParticleType {false};
	/// Cast by the hand of a player. Each computer casts it for the hand of any player, thus it is the same on all
	/// computers. Only the cast of the player of this computer shows as its own (see spells::IsCastOfThisComputer).
	bool fromLocalHand {false};
	/// Held in this computer's hand: a locked miracle (lightning, water, food, wood) follows the hand
	bool castFromHand {false};
	/// The reaction the living near it are having to it, 0 for none yet
	uint32_t reaction {0};
	bool humanCasting {false};
	/// How many objects it may still make, -1 for no limit
	int maxObjectsToCreate {-1};
	/// The prayer power that a worship site spent on it since its last mote, for each turn's upkeep and for its events.
	/// Each time one is more than a hundred, a mote flies from the site's icon and it starts again from none.
	float upkeepMotes {0.0f};
	float eventMotes {0.0f};

	// What some kinds of miracle keep
	/// Food and wood: the first grain has landed
	bool resourceFirstDone {false};
	/// Water: its age when its last drop left a ring on the land
	float lastRipple {0.0f};
	/// The forest: it has planted its trees, and how many of them still stand
	bool forestPlanted {false};
	uint32_t objectCount {0};
};

/// The mark of a miracle that makes no reaction of the living near it, at the cast and at its events. In Creature Isle, a
/// script cast can make such a miracle. The saved games know the mark by its name, thus the name stays.
struct SpellWithoutEventReaction
{
};

} // namespace openblack::ecs::components
