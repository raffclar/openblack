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
#include <cstdint>

#include <optional>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Enums.h"
#include "SpellRules.h"

namespace openblack::magic
{

/// Who an effect comes from, whose alignment what it does moves
struct EffectSource
{
	PlayerNames player {PlayerNames::NEUTRAL};
	/// The creature that cast it, if a creature did: its own alignment moves rather than its player's
	entt::entity casterCreature {entt::null};
	/// What applied it: the thing a blow came from, or the thing that made the miracle (a creature, an object or the
	/// spell icon that made the seed). None at all for a fall onto the land, or for a miracle whose maker is gone. With
	/// it, the people round react to it rather than to what it struck, and a town counts an attack only when a thing
	/// that stands somewhere applied the harm. Without it, nothing applied the effect.
	std::optional<entt::entity> appliedBy;
	/// The effect's player applied it, and no thing did: a miracle from a seed that no spell icon made, or a script's
	/// miracle with no thing to cast it. Nobody reacts to the player and no town counts an attack. The creature of that
	/// player is not frightened by it.
	bool appliedByPlayer {false};
	/// The effect comes from no player at all, as a fall nobody caused: no player's alignment moves and nobody is
	/// remembered for the harm
	bool playerless {false};
	/// The effect is a thing striking a creature in the physics: a creature fighting takes it neither as a blow of the
	/// fight nor out of its life
	bool blow {false};
	/// Where the effect came from, which only a blow gives: the centre of the striking thing's body. Without it the
	/// effect is taken as coming from the corner of the map
	std::optional<glm::vec3> point;
	/// The magic of the miracle that applies it, if a miracle does
	std::optional<MagicType> magicType;
	/// A building that takes the harm counts as smashed by a creature: a creature kicked it, or a creature threw what
	/// struck it
	bool creatureSmash {false};
};

/// The thing that applied an effect: what applied it when no miracle did, else the creature that cast the miracle. None
/// for a fall onto the land or a miracle that no creature cast.
[[nodiscard]] constexpr entt::entity ApplierOf(const EffectSource& source)
{
	return source.appliedBy.value_or(source.casterCreature);
}

/// Whether the player of this creature applied the effect themself: then the creature does not become frightened or
/// angry, and in a fight a harmless effect still reaches it
[[nodiscard]] constexpr bool AppliedByOwnPlayer(const EffectSource& source, PlayerNames owner)
{
	return source.appliedByPlayer && source.player == owner;
}

/// The player whose alignment the effect moves when no creature cast it: the effect's player, also the neutral player.
/// An effect from no player moves no player's alignment.
[[nodiscard]] constexpr std::optional<PlayerNames> AlignmentPlayerOf(const EffectSource& source)
{
	if (source.playerless)
	{
		return std::nullopt;
	}
	return source.player;
}

/// The source of the strike of a storm's bolt. The neutral player strikes, but nothing applies it, so the strike does
/// not count as an attack on a town.
[[nodiscard]] constexpr EffectSource StormBoltSource()
{
	return EffectSource {.player = PlayerNames::NEUTRAL, .appliedBy = entt::entity {entt::null}};
}

/// A drop of the water miracle's rain
struct WaterDrop
{
	glm::vec3 position {0.0f};
	/// The objects whose edge it falls this near take the water
	float reach {0.0f};
	/// A ring left on the land, growing by this, when it is time for one
	std::optional<float> ringGrowth;
	/// The power-up's water grows any tree past its full size, and plants none
	bool extreme {false};
	/// The miracle it falls from, and who cast it
	entt::entity spell {entt::null};
	EffectSource source;
};

/// What the miracles do to the world and ask of it. The game backs it with the land, the creatures, villagers, trees,
/// piles and the other systems; tests use a fake. Where the game has nothing yet to act on, such as fire, the game's
/// world does what it can and says so.
class MagicWorldInterface
{
public:
	MagicWorldInterface() = default;
	MagicWorldInterface(const MagicWorldInterface&) = delete;
	MagicWorldInterface& operator=(const MagicWorldInterface&) = delete;
	MagicWorldInterface(MagicWorldInterface&&) = delete;
	MagicWorldInterface& operator=(MagicWorldInterface&&) = delete;
	virtual ~MagicWorldInterface() = default;

	[[nodiscard]] virtual float LandHeight(glm::vec2 xz) const = 0;
	/// The height of the land at a map position. The altitude of the position has no effect.
	[[nodiscard]] virtual float GroundAt(const map_coords::MapCoords& place) const
	{
		return LandHeight(map_coords::ToMetres(place));
	}
	/// A map position as a point of the world: x and z in metres, and y the land there plus the altitude
	[[nodiscard]] glm::vec3 PointOf(const map_coords::MapCoords& place) const
	{
		const auto xz = map_coords::ToMetres(place);
		return {xz.x, GroundAt(place) + place.altitude, xz.y};
	}
	/// On the map at all
	[[nodiscard]] virtual bool InBounds(glm::vec3 point) const = 0;
	/// Land above the sea, where piles can be put down
	[[nodiscard]] virtual bool IsDryLand(glm::vec3 point) const = 0;
	/// Land rather than water by its cell: what a miracle that must be held over land needs
	[[nodiscard]] virtual bool IsLand(glm::vec3 point) const = 0;
	/// Within a player's influence, where most of its miracles may be cast
	[[nodiscard]] virtual bool InInfluence(PlayerNames player, glm::vec3 point) const = 0;
	/// On the map at all, by the cell of a map position
	[[nodiscard]] virtual bool InBoundsAt(const map_coords::MapCoords& place) const
	{
		const auto xz = map_coords::ToMetres(place);
		return InBounds({xz.x, 0.0f, xz.y});
	}
	/// Land rather than water, by the cell of a map position
	[[nodiscard]] virtual bool IsLandAt(const map_coords::MapCoords& place) const
	{
		const auto xz = map_coords::ToMetres(place);
		return IsLand({xz.x, 0.0f, xz.y});
	}
	/// Within a player's influence at a map position
	[[nodiscard]] virtual bool InInfluenceAt(PlayerNames player, const map_coords::MapCoords& place) const
	{
		const auto xz = map_coords::ToMetres(place);
		return InInfluence(player, {xz.x, 0.0f, xz.y});
	}
	/// Whether the hand, at its point, is in its player's influence: while it keeps any of it past the border it is
	[[nodiscard]] virtual bool HandInInfluence(PlayerNames player, glm::vec3 hand) const { return InInfluence(player, hand); }
	/// The hand used what it holds on the land, which counts as a turn more for what it keeps past the border
	virtual void HeldThingUsedOnLand(PlayerNames /*player*/) {}
	/// Where an object stands, none once it has gone
	[[nodiscard]] virtual std::optional<glm::vec3> PositionOf(entt::entity object) const = 0;

	/// An effect on one object, which heals and hurts it by how it stands up to each kind, and moves the alignment of
	/// whoever it comes from by what it did; whether it took it
	virtual bool ApplyEffect(entt::entity object, const EffectValues& values, const EffectSource& source) = 0;
	/// Whether an object takes an effect that a miracle aims at it. An empty pot, a field with no food under an effect
	/// that burns, and a villager in its home do not.
	[[nodiscard]] virtual bool TakesEffect(entt::entity object, const EffectValues& values) const = 0;
	/// An effect at a map position: every object it reaches takes it, found in the land's cells round the position (see
	/// AreaEffect.h). The objects that took it.
	virtual std::vector<entt::entity> ApplyEffectAt(const map_coords::MapCoords& place, const EffectValues& values,
	                                                const EffectSource& source) = 0;
	/// A drop of rain lands: it waters the trees and fields within reach, the people watch it put out what burns and,
	/// when asked, it leaves a ring on the land. Its cooling is its effect's burn, given round the point.
	virtual void Water(const WaterDrop& drop) = 0;
	/// The living things the heal heals within a radius of a map position, no more than a number, as the game finds them:
	/// through the land's cells in a spiral out from the cell of the position (see HealTargets.h)
	[[nodiscard]] virtual std::vector<entt::entity> HealTargets(const map_coords::MapCoords& place, float radius,
	                                                            size_t maximum) const = 0;
	/// The heal cures a living thing of poison
	virtual void CurePoison(entt::entity /*object*/) {}
	/// A player's miracle of a kind reached an object, the last its effect reached: the player's creature may learn the
	/// deed that shows (MiracleDeeds.h)
	virtual void PlayerAffected(entt::entity /*object*/, MagicType /*type*/, PlayerNames /*player*/) {}
	/// Food or wood poured at a point by a player, into the stores and onto the piles of it about there, the rest onto a
	/// new pile unless in the water; whether any was put down. A new pile of food that speeds up the people who take
	/// from it sparkles.
	virtual bool AddResource(ResourceType type, glm::vec3 point, uint32_t amount, bool speedUp, PlayerNames player) = 0;
	/// Whether a miracle may destroy an object, as a tornado does what it picks up and a blast's wave what it shatters:
	/// anything but a creature, a field or a part of a citadel, nor a thing that a script holds in a cutscene unless a
	/// script controls the miracle
	[[nodiscard]] virtual bool CanBeDestroyedBySpell(entt::entity /*object*/, entt::entity /*spell*/) const { return false; }
};

} // namespace openblack::magic
