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
#include <span>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>

#include "Particles/ParticleDrawer.h"

/// The order of the draws that the objects of the land's draw list make. The game draws the list one object at a time.
/// Each object draws its models, its effects and its other parts in turn. Thus at an equal key the draws of an object
/// come after the draws of the objects before it in the list. The draws of one object come in the order of its parts.
/// The scene submits each kind of draw in one walk. It gives each draw a turn of its own, and the turns give the
/// game's order to the draws at an equal key.
namespace openblack::graphics::listed_draw_order
{

/// The parts of an object round one slot of its effects: four parts before the effect, the effect, three parts after it
constexpr uint32_t k_PartsOfSlot = 8;
constexpr uint32_t k_EffectPart = 4;
/// The slots of the effects of one object
constexpr uint32_t k_Slots = 1u << particles::draw::k_SlotBits;
/// The place in the land's draw list of a thing that the list does not hold. Its draws come after the draws of the
/// listed things.
constexpr uint32_t k_NotListed = particles::draw::k_NotListed;

/// The step of a part that the object draws before the effect of a slot. A lower part comes first.
[[nodiscard]] constexpr uint32_t BeforeEffect(uint32_t slot, uint32_t part = 0)
{
	return (slot * k_PartsOfSlot) + (part < k_EffectPart ? part : k_EffectPart - 1);
}

/// The step of the effect of a slot
[[nodiscard]] constexpr uint32_t Effect(uint32_t slot)
{
	return (slot * k_PartsOfSlot) + k_EffectPart;
}

/// The step of a part that the object draws after the effect of a slot. A lower part comes first.
[[nodiscard]] constexpr uint32_t AfterEffect(uint32_t slot, uint32_t part = 0)
{
	constexpr uint32_t k_PartsAfter = k_PartsOfSlot - k_EffectPart - 1;
	return (slot * k_PartsOfSlot) + k_EffectPart + 1 + (part < k_PartsAfter ? part : k_PartsAfter - 1);
}

/// The step of a part that the object draws last. It is above the step of every other part of every slot.
[[nodiscard]] constexpr uint32_t EndOfObject()
{
	return k_Slots * k_PartsOfSlot;
}

/// The step of the smoke of a chimney. A house draws it after its fire and before its read-out. A creature draws the
/// smoke of its fart last of all, after its other effects.
[[nodiscard]] constexpr uint32_t ChimneySmokeStep(bool ofCreature)
{
	return ofCreature ? EndOfObject() : AfterEffect(0, 0);
}

/// The draws that the land makes before the objects of its draw list, in the game's order. The land draws the columns
/// over the temples, then the rings on the water at once, then it adds the ghosts of the things that went to its sort.
enum class BeforeList : uint8_t
{
	TempleColumns,
	WaterRings,
	Ghosts,
};

/// The count of the turns that the draws before the list take
constexpr uint32_t k_TurnsBeforeList = static_cast<uint32_t>(BeforeList::Ghosts) + 1;

/// The turn of a draw before the list, from the first turn of the pass. The draws of the list take the turns after them.
[[nodiscard]] constexpr uint32_t TurnBeforeList(uint32_t firstTurn, BeforeList step)
{
	return firstTurn + static_cast<uint32_t>(step);
}

/// The key of a draw: the place of its object in the land's draw list, then the step of the draw in its object
[[nodiscard]] constexpr uint64_t Key(uint32_t listPlace, uint32_t step)
{
	return (static_cast<uint64_t>(listPlace) << 32u) | step;
}

/// The key of the effects of a particle group of a listed object, from the place that the particle frame gives the group
/// (the place of the object in the list, then the slot of the effect)
[[nodiscard]] constexpr uint64_t EffectKey(uint32_t groupPlace)
{
	return Key(groupPlace >> particles::draw::k_SlotBits, Effect(groupPlace & (k_Slots - 1)));
}

/// The places of the things of the land's draw list, ordered by the thing, for a quick search
class ListPlaces
{
public:
	/// Takes the list as it was last made, nearest blocks first
	void Fill(std::span<const entt::entity> list);
	void Clear()
	{
		_places.clear();
		_list.clear();
	}
	/// The place of a thing in the list, k_NotListed when the list does not hold it
	[[nodiscard]] uint32_t PlaceOf(entt::entity entity) const;

private:
	std::vector<std::pair<entt::entity, uint32_t>> _places;
	/// The list that the places were last made from
	std::vector<entt::entity> _list;
};

/// The kinds of draws that come among the objects of the land's draw list
enum class Source : uint8_t
{
	/// A particle group of a listed object, by its index in the particle frame
	ParticleGroup,
	/// The dome of a globe
	GlobeDome,
	/// The seed in a globe
	GlobeSeed,
	/// The rings of the power-up of a globe
	GlobeRings,
	/// The seed over an icon
	IconSeed,
	/// The rings of the power-up of an icon
	IconRings,
	/// The pulse that shrinks into an icon while it charges
	IconPulse,
	/// The beam of a scroll
	ScrollBeam,
	/// The smoke of a chimney
	ChimneySmoke,
	/// The read-out over a house
	KnockReadout,
	/// The seed over an opened reward chest
	RewardSeed,
};

constexpr size_t k_Sources = static_cast<size_t>(Source::RewardSeed) + 1;

/// One draw, or a run of draws of one part, of a thing among the listed objects
struct Draw
{
	uint64_t key;
	Source source;
	uint32_t index;
};

/// The turns of the draws among the listed objects in one pass. Each draw gets a turn of its own, in the order of the keys.
/// Draws of an equal key keep the order that they were added in.
class Turns
{
public:
	/// Starts again with no draws
	void Clear();
	void Add(uint64_t key, Source source, uint32_t index);
	/// Puts the draws in order and gives them their turns from the first turn on. Returns the turn after the last.
	uint32_t Give(uint32_t firstTurn);
	/// The turn of a draw that Give gave. A draw that was not added takes the turn after the last.
	[[nodiscard]] uint32_t TurnOf(Source source, uint32_t index) const;
	[[nodiscard]] size_t Count() const { return _draws.size(); }

private:
	std::vector<Draw> _draws;
	std::array<std::vector<uint32_t>, k_Sources> _turns;
	uint32_t _after {0};
};

} // namespace openblack::graphics::listed_draw_order
