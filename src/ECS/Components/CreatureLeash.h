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
#include <bitset>
#include <optional>

#include <entt/core/hashed_string.hpp>
#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Creature/CreatureDesires.h"
#include "Creature/LeashRope.h"
#include "Creature/LeashRules.h"
#include "Creature/TempleLeashes.h"
#include "Enums.h"

namespace openblack::ecs::components
{

/// A creature's leashes: which it can be put on, the one it wears if any, how it is being led, and the area it is kept
/// within
struct CreatureLeash
{
	/// The leash texture and its alpha, Data/Textures/leash.raw and leasha.raw, which the raw textures load as
	static constexpr entt::id_type k_TextureId = entt::hashed_string("raw/leash");
	static constexpr entt::id_type k_AlphaTextureId = entt::hashed_string("raw/leasha");

	/// The leashes the creature knows, by their place in creature_leash::k_Types. Without the learning leash it can't
	/// be leashed at all.
	std::bitset<creature_leash::k_Types.size()> known;

	/// The leash it wears
	struct Worn
	{
		LeashType type {LeashType::Rope};
		/// The player holding it
		PlayerNames holder {PlayerNames::PLAYER_ONE};
		/// Whether the leash makes the creature do anything, as scripts set
		bool works {true};
		/// What it is tied to, or held in the hand when none
		std::optional<entt::entity> tiedTo;
		/// The rest length and the full length of the leash's rope. The frames draw the rope with these lengths (see
		/// CreatureLeashRope).
		float slackLength {32.5f};
		float maxLength {77.0f};
		/// In Creature Isle, each player has one leash, and it leads all the creatures of the player. Another creature of
		/// the player wears this leash, and this creature has a copy of it. A copy has no rope, and a save does not keep it.
		bool shared {false};
	};
	std::optional<Worn> worn;
	/// The game turn that a leash of the creature was last tied to a thing. It stays while no leash is on, and a leash
	/// put on later keeps it.
	uint32_t lastTiedTurn {0};
	/// Whether a leash put on makes the creature do anything, as scripts set. It is kept while no leash is on, and a
	/// leash put on takes it.
	bool leashWorks {true};
	/// The leash picked to put on next, at the citadel or by the hotkeys
	LeashType selected {LeashType::Rope};
	/// The area the creature is kept within, none when the radius is 0
	glm::vec3 confinementCentre {0.0f};
	float confinementRadius {0.0f};
	/// Where its home is, which it is kept at while it starts to grow up
	std::optional<glm::vec3> home;
	/// The same home as the map keeps it, in fixed point, when the home came from a map position. A save writes it as
	/// it is, because metres cannot keep every map position far from the corner of the map.
	std::optional<map_coords::MapCoords> homeOnMap;
	/// The place that the creature walks back to, when it walks back into the area that holds it. The place goes when
	/// the action of the walk ends: the creature arrives, it cannot get there, or a different action starts.
	std::optional<glm::vec3> returnTo;
	/// The mind's count of agendas when the walk back started, which identifies the action of the walk
	uint32_t returnSerial {0};

	/// The order given with the leash that the creature carries out, and where it is marked
	struct Order
	{
		/// The mind's count of agendas as it took the order, which a later agenda moves on from
		uint32_t serial {0};
		/// It was told to fight, which lasts as long as the fight does
		bool fight {false};
		/// What it was sent to, or where on the land
		std::optional<entt::entity> object;
		glm::vec3 point {0.0f};
		/// The ring its player sees and the footprint inside it
		entt::entity ring {entt::null};
		entt::entity footprint {entt::null};
	};
	std::optional<Order> order;

	/// What the creature last said about an order, for its help to tell the player
	enum class Help : uint8_t
	{
		None,
		/// The desire it acts on
		CurrentDesire,
		/// It couldn't get where it was sent
		Inaccessible,
	};
	Help help {Help::None};
	std::optional<creature_desires::Desire> helpDesire;
};

/// A sprite of the marker over where a creature was sent with the leash
struct LeashMarker
{
	entt::entity creature {entt::null};
};

/// One of the three leashes hanging at a citadel, which its player taps to pick that leash
struct LeashPost
{
	/// The collar mesh the posts are drawn with, Data/Misc/leash.l3d, each with its own band of the leash texture and its
	/// own slide of it
	static constexpr entt::id_type k_MeshId = entt::hashed_string("misc/leash");
	/// The leash texture with its alpha, which the collars are drawn with in place of their own skin
	static constexpr entt::id_type k_TextureId = entt::hashed_string("raw/leash+alpha");

	LeashType type {LeashType::Rope};
	PlayerNames owner {PlayerNames::PLAYER_ONE};
	bool selected {false};
	/// Where it hangs on the temple
	glm::vec3 point {0.0f};
	/// How it tumbles and glows
	temple_leashes::Look look {};
	/// It hangs there now: its player has a creature that knows it
	bool hung {false};
	/// The glow of smoke about it
	entt::entity glow {entt::null};
	/// The temple that it hangs on. It goes with that temple. It is null for a leash that hangs at points of its own.
	entt::entity temple {entt::null};
};

} // namespace openblack::ecs::components
