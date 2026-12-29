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
#include <optional>
#include <span>
#include <vector>

#include <glm/vec2.hpp>

#include "Enums.h"

/// The piles of food and wood: how far each rises out of the ground for what it holds, how it eases there, how its grain
/// flows, where poured food and wood go, and the thud each makes. Pure rules, which the miracles' world carries out.
namespace openblack::magic::piles
{

/// A pile holding anything at all shows at least this share of what it holds of its fill
inline constexpr float k_LeastShown = 0.05f;

/// How much of its height a pile shows above the ground for what it holds of what it is drawn full at. Food rises fast
/// at first and slows; wood rises evenly. Neither rises beyond full, however much more it holds.
[[nodiscard]] float ProportionRaised(ResourceType type, uint32_t amount, uint32_t fullAmount);

/// The size a pot (a handful in the hand among them) is drawn at for what it holds: a quarter, and one more for every
/// so much as its kind says, up to five times
[[nodiscard]] float PotScale(uint32_t amount, uint32_t scaleEvery);

/// The size that a pot takes when what it holds changes, by its pot scale. A pile keeps its size, because it rises out of
/// the ground instead: none for a pile.
[[nodiscard]] std::optional<float> SizeAfterChange(PotType type, uint32_t amount, uint32_t scaleEvery);

/// Whether the frame draws a pot that holds an amount:
/// - A pot that holds nothing is not drawn in a hand. This applies to the hand of a god and the hand of a creature.
/// - On the land, a plain pot that holds nothing is not drawn either. A pile on the land is drawn for its rise.
/// A handful that a creature pulls from a field holds no food, so the creature's hand shows nothing.
[[nodiscard]] bool PotDrawn(PotType type, uint32_t amount, bool held);

/// How far under the ground a pile sits for the share of its height it shows
[[nodiscard]] float SunkOffset(float proportion, float height);

/// The height of a pile's place above the land, from what it holds and its model's height: as far under the land as it
/// sinks (a negative value). Only food and wood piles sink; any other pot stands on the land, at 0.
[[nodiscard]] float PlaceAltitude(PotType type, ResourceType resource, uint32_t amount, uint32_t fullAmount, float height);

/// The radius of a pot's edge on the ground from its model's radius: a food pile is as wide as it is raised by what it
/// holds; any other pot has its model's radius
[[nodiscard]] float EdgeRadius(PotType type, uint32_t amount, uint32_t fullAmount, float radius);

/// A pile easing to how far under the ground it sits, from where and how fast it was, over a second of game time: its
/// offset follows a polynomial in time that ends at the target, still and without acceleration
struct Rise
{
	float start {0.0f};
	float speed {0.0f};
	/// The polynomial's terms after the speed: acceleration, jerk and snap
	float acceleration {0.0f};
	float jerk {0.0f};
	float snap {0.0f};
	float target {0.0f};
	float time {0.0f};
	float duration {0.0f};
	/// Where it is and how fast it moves now
	float offset {0.0f};
	float currentSpeed {0.0f};
};

/// A pile made fully under the ground, still
[[nodiscard]] Rise SunkRise(float height);
/// Eases from where the pile is now, at the speed it moves, to a new offset
void RiseTo(Rise& rise, float target);
/// Some seconds of game time on
void StepRise(Rise& rise, float seconds);
/// Whether any of it shows above the ground
[[nodiscard]] bool Shown(const Rise& rise, float height);
/// How far below its place a pile is drawn: as far as it has sunk into the ground, and not at all once wholly under
/// it. A pile in the hand (a handful) is drawn whole where the hand holds it, as it only rises out of the ground.
[[nodiscard]] std::optional<float> DrawnSink(const Rise& rise, float height, bool held);

/// How far the texture of a pile of grain has flowed down it, by how far the pile is sunk: a quarter of the texture
/// when fully under the ground, none when fully up
inline constexpr float k_GrainFlowSpan = 0.25f;
[[nodiscard]] float GrainFlow(float offset, float height);
/// The piles whose grain flows: a storage pit's food and the food a miracle makes
[[nodiscard]] bool GrainFlows(PotInfo type);

/// The thud of a pile made or added to, a sample of the in-game bank: a big one for 200 or more, otherwise a small
/// one, picked by the tick count
inline constexpr uint32_t k_BigThud = 200;
[[nodiscard]] uint32_t PileSoundSample(ResourceType type, uint32_t amount, uint32_t tick);
/// Only a pile of food or wood makes a thud when it gets food or wood. A pot that is not a pile, as a fish or a log
/// that a creature puts down, makes no thud. The piles in the hand make no thud.
[[nodiscard]] bool Thuds(PotInfo type, PotType potType);

/// Food and wood poured at a point go first to what takes them in the map cell under it, then in the cells about it,
/// spiralling out: these are the nine cells, from the point's own, as whole cells across and along
inline constexpr float k_CellSize = 10.0f;
inline constexpr std::array<glm::ivec2, 9> k_SearchCells = {{
    {0, 0},
    {-1, 0},
    {-1, -1},
    {0, -1},
    {1, -1},
    {1, 0},
    {1, 1},
    {0, 1},
    {-1, 1},
}};
/// The map cell a point lies in
[[nodiscard]] glm::ivec2 CellOf(glm::vec2 xz);
/// How far out a store or pile takes what is poured: its radius on the ground times this, more for a pot or pile
inline constexpr float k_PotReachMultiplier = 2.0f;
inline constexpr float k_StoreReachMultiplier = 1.2f;
/// A model's radius on the ground: the larger of its half width and half depth, scaled. A pile of food's shrinks with
/// how much of it is raised.
[[nodiscard]] float RadiusOnGround(glm::vec2 halfExtent, float scale);
/// What takes a resource that is poured, of a thing in the map's cells
enum class PourTaker : uint8_t
{
	None,
	/// A store of the resource that is not a pot, as a storage pit or a building that goes up
	Store,
	/// A pot of the resource: a pile, or a pot that is not a pile, as a handful that the hand put down
	Pot,
};
/// What a thing does with a poured resource. A pot is never a store here: the piles of a store take it as pots do.
[[nodiscard]] PourTaker TakerOfPour(ResourceType poured, std::optional<ResourceType> potResource, bool storesIt);
/// Whether the reach of a pot for a pour shrinks with how much of it is raised: only a pile of food rises
[[nodiscard]] bool ReachFollowsRise(ResourceType poured, bool isPile);
/// Whether a point poured at is within a store's or pile's reach: its radius on the ground times its multiplier, from
/// the point it is measured from, across the land only
[[nodiscard]] bool WithinReach(glm::vec2 at, glm::vec2 from, float radius, float multiplier);

/// A pile that leads on to another of the same store holds no more than it is drawn full at; the last of a store's and
/// the miracles' piles hold all they are given
[[nodiscard]] bool IsCapped(PotInfo nextPotForResource);
/// What a pile takes of what it is given. A capped pile that holds more than its maximum gives back what is over it: the
/// amount is then the negative difference as an unsigned number. When the caller adds it to the pile and subtracts it from
/// what is left to give, the pile holds its maximum and nothing is lost.
[[nodiscard]] uint32_t AmountTaken(uint32_t holds, uint32_t given, uint32_t maximum, bool capped);

/// One of a store's piles as it is filled: what it is drawn full at and whether it holds no more than that
struct PileRoom
{
	uint32_t maximum {0};
	bool capped {true};
};
/// What each of a store's empty piles holds once an amount is shared out among them in turn: each takes what it can,
/// the rest going on to the next, so only the last uncapped pile holds more than it is drawn full at
[[nodiscard]] std::vector<uint32_t> ShareAmongPiles(uint32_t amount, std::span<const PileRoom> piles);

/// A pile's life is what it holds of what it is drawn full at, so more than whole for one holding more than that. A
/// kind of pile drawn full at nothing has no life.
[[nodiscard]] float Life(uint32_t amount, uint32_t fullAmount);

/// What a pile gains or loses when its life is set: the life it loses (or gains) times what it is drawn full at, cut to
/// a whole number, and never less than one once it changes at all
struct HeldChange
{
	uint32_t removed {0};
	uint32_t added {0};
};
[[nodiscard]] HeldChange ChangeForLife(uint32_t amount, uint32_t fullAmount, float life);
/// What a pile loses to damage, as fire or a miracle does it: its life less the damage, or all of it when the damage is
/// more than it has
[[nodiscard]] HeldChange ChangeForDamage(uint32_t amount, uint32_t fullAmount, float damage);

/// The models a miracle's piles are drawn at: food three tenths of its size, wood seven
inline constexpr float k_MagicFoodScale = 0.3f;
inline constexpr float k_MagicWoodScale = 0.7f;

/// Whether a pot sets up the reaction of its kind when it is made: only a pile of food or wood whose kind has a reaction,
/// and only when its maker asks for it. A free pile that a spill, a miracle or a land's script makes asks for it. A
/// store's piles, a handful and a pile a creature takes from do not.
[[nodiscard]] bool ReactsWhenMade(PotType type, Reaction reaction, bool makerAsks);

/// Whether a pile goes when a person or the hand takes from it. A pile on its own goes when it holds nothing.
/// A pile that a store or a building site keeps stays.
[[nodiscard]] bool GoesWhenEmptied(uint32_t left, bool kept);

/// Whether a pile of a store calls the people near it when the store stops working. The pile must hold something, and
/// its kind must have a reaction.
[[nodiscard]] bool CallsWhenStoreStops(uint32_t amount, Reaction reaction);

} // namespace openblack::magic::piles
