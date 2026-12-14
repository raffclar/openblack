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
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Enums.h"

// How a villager takes up a reaction going on near it, by the reaction's table row. A villager sees a reaction within
// the row's distance by the row's priority, more urgently the nearer it is; it takes up a reaction of a kind again only
// once a cooldown since it last did has passed, and it keeps reacting for as long as the row says, longer for nearer
// things. It remembers the last three kinds it took up, each for 1800 turns. Pure rules, tested without the game.

namespace openblack::magic::villager_reaction
{

/// The turns that mean for ever
inline constexpr uint32_t k_Forever = 0x7FFFFFFF;

/// What a reaction's table row says about distance
struct Distance
{
	/// How far it reaches, and how much nearness counts, 0 to 1
	float maxDistance {0.0f};
	float importance {0.0f};
};

/// Whether a villager takes up a kind of reaction it heeds. Villagers do nothing about the hand picking something up,
/// the hand using a totem, the hand putting things in a storage pit or something crushed: they weigh such a reaction,
/// and remember having heeded its kind, but never hold it, so it neither moves nor impresses them (the creature
/// reacts to these).
[[nodiscard]] bool TakesUp(openblack::Reaction type);

/// Whether a town's building just finished makes its people react to it: a building of the town's own (a totem, storage
/// pit, crèche, workshop, wonder, graveyard, town centre or spell dispenser), not a home, nor a temple or a football
/// pitch
[[nodiscard]] bool ReactedToWhenBuilt(openblack::AbodeType type);

/// What a villager weighs when its town celebrates being won: whether it is a disciple, in a dance, of a town at all,
/// and whether the celebration is made by its own town itself (a town with no town centre; one with a centre celebrates
/// from the centre)
struct CelebrationWatch
{
	bool disciple {false};
	bool dancing {false};
	bool hasTown {false};
	bool madeByOwnTown {false};
};

/// How urgently a villager heeds a town's celebration: by the celebration row's priority, only a villager of the town
/// that isn't a disciple nor dancing, and only when the town itself made it. So a town celebrating from its centre draws
/// none of its people.
[[nodiscard]] uint8_t TownCelebrationPriority(const CelebrationWatch& watch, uint32_t tablePriority);

/// What a villager checks when a disciple near it starts its work
struct DroppedByHandWatch
{
	/// The disciple is about and not dying
	bool leaderAvailable {false};
	/// The watcher is a disciple
	bool watcherDisciple {false};
	/// The two have the same town, or the two have no town
	bool sameTown {false};
	/// The distance in metres from the watcher to the disciple
	float distance {0.0f};
	/// The watcher can change what it does: no script controls it and its state lets it change
	bool watcherFree {false};
	/// The watcher is about and not dying
	bool watcherAvailable {false};
	bool watcherChild {false};
	bool watcherSkeleton {false};
	bool watcherDead {false};
	/// The watcher plays in a football match
	bool watcherPlaysFootball {false};
};

/// The distance in metres in which a villager can follow a disciple to its work
constexpr float k_FollowDistance = 10.0f;

/// The priority that a villager gives to a disciple that starts its work. Only an adult villager of the same town, nearer
/// than 10 metres, that is free and is not a disciple, gives the priority of the table row. All other villagers give 0.
[[nodiscard]] uint8_t DroppedByHandPriority(const DroppedByHandWatch& watch, uint32_t tablePriority);

/// How urgently a villager heeds a burning thing in the hand: by the row's priority when it is no further than the row's
/// least running distance from the thing, or the thing moves at 3 metres a second or more; not at all otherwise
[[nodiscard]] uint8_t BurningInHandPriority(float distance, float leastRunDistance, float thingSpeed, uint32_t tablePriority);
/// How long a villager waits before heeding a burning thing in the hand again: not at all when it is nearer than the row's
/// least running distance or the thing moves faster than 3 metres a second, else the row's turns
[[nodiscard]] uint32_t BurningInHandAgainTurns(float distance, float leastRunDistance, float thingSpeed, uint32_t tableTurns);

/// The distance a villager is from a reaction as it is spread: half the sum of how far apart their map positions are
/// along each axis, in metres. Each whole map unit changes to metres before the subtraction.
[[nodiscard]] float SpreadDistance(const map_coords::MapCoords& villager, const map_coords::MapCoords& reaction);
/// The same for two points in metres. Each point first becomes a map position, as the game keeps it.
[[nodiscard]] float SpreadDistance(glm::vec2 villager, glm::vec2 reaction);

/// Whether a living thing can get a priority for a reaction at a distance: its kind reacts to the reaction, and the
/// distance is not more than the reach. This test comes before the rule of the kind, which thus does not run otherwise
[[nodiscard]] bool PassesReachGate(bool kindReacts, float maxDistance, float at);

/// How urgent a reaction is to a villager at a distance, 0 to 255: its kind's priority to the villager, up to half as
/// much again by its nearness; none beyond its reach or when the villager's kind doesn't react to it
[[nodiscard]] uint8_t Priority(uint8_t kindPriority, bool kindReacts, const Distance& distance, float at);

/// What a villager weighs when the hand has picked up one of its people: whether the one held is a villager still in the
/// hand, whether the watcher is of an age to make love, of the other sex and of the same player, and whether a script
/// controls the watcher
struct VillagerInHandWatch
{
	bool heldIsVillager {false};
	bool heldInHand {false};
	bool watcherSexuallyActive {false};
	bool otherSex {false};
	bool samePlayer {false};
	bool watcherScripted {false};
};

/// How urgently a villager heeds one of its people held in the hand: only a villager of an age to make love, of the other
/// sex and of the same player, not under a script, heeds a villager held, and it does so by the priority of the
/// breeder's row of the reaction table (the game reads that row for this reaction), as a byte, whatever the distance.
/// None for anyone else.
[[nodiscard]] uint8_t VillagerInHandPriority(const VillagerInHandWatch& watch, uint32_t breederPriority);

/// Whether a villager waiting for the one held in the hand as a mate keeps waiting, by how far that one now is, in metres
/// across the land, against the reaction's reach
[[nodiscard]] bool KeepsWaitingForMate(float distance, float reach);

/// The facts that decide whether a villager is free to take up a reaction
struct Availability
{
	/// The state that the villager goes to lets it react, and it is not a state that stops all reactions
	bool stateLetsItReact {false};
	/// The villager dies now
	bool dyingNow {false};
	/// A script controls the villager
	bool scriptControlled {false};
	/// The life of the villager, and the life below which it crawls with its wounds
	float life {0.0f};
	float crawlLife {0.0f};
};

/// Whether a villager is free to take up a reaction of a type. A villager that a script controls takes up no reaction.
/// When the script releases it, it reacts again. A villager with its life at the crawl life or below reacts only to
/// food.
[[nodiscard]] bool Available(const Availability& facts, openblack::Reaction type);

/// The kinds of reaction a villager has taken up lately and when
class Memory
{
public:
	/// Whether the villager may take up a reaction of a kind now, after a cooldown of turns since it last did: it
	/// remembers taking it up now when it may. Looking through what it remembers, oldest first, it forgets each other kind
	/// older than 1800 turns it passes before it comes to this kind; a kind new to it is remembered last, the oldest going
	/// once it remembers three.
	bool MayReactAgain(uint32_t type, uint32_t turn, uint32_t cooldown);
	/// The villager switched to a kind of reaction now
	void Record(uint32_t type, uint32_t turn);
	/// The villager let go of a kind of reaction now: when it remembers the kind, it remembers it as now; a kind it has
	/// forgotten stays forgotten
	void Refresh(uint32_t type, uint32_t turn);
	/// When the villager last took up a kind of reaction, 0 for not lately
	[[nodiscard]] uint32_t LastReacted(uint32_t type) const;

	/// A kind of reaction and the turn when the villager took it up
	struct Entry
	{
		uint32_t type {0};
		uint32_t turn {0};
	};
	/// What the villager remembers, oldest first, for a saved world
	[[nodiscard]] const std::vector<Entry>& Records() const { return _records; }
	/// Puts back what a saved world remembers
	void SetRecords(const std::vector<Entry>& records) { _records = records; }

private:
	/// A new kind is added once this many are remembered, the oldest going first
	static constexpr size_t k_Records = 3;
	static constexpr uint32_t k_ForgetAfter = 1800;
	void Remember(uint32_t type, uint32_t turn);
	/// Oldest first
	std::vector<Entry> _records;
};

} // namespace openblack::magic::villager_reaction
