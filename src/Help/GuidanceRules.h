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

#include <array>
#include <optional>
#include <span>

#include <glm/vec3.hpp>

#include "Enums.h"
#include "PlayerSlots.h"

/// The guidance: the advisors' running commentary on what happens in the game (towns attacked, buildings wrecked, the
/// player turning from good or evil, the moon) and the villagers' voices of guidance. Each kind of guidance waits a
/// while after it was last heard before it is heard again, longer for most at random, needs a help level, and many are
/// kept quiet on the first land of the story.
namespace openblack::guidance
{

/// The kinds of guidance, each with its own wait since it was last heard
enum class Kind : uint8_t
{
	TownDesireSound = 0,
	ResourceDropSound = 1,
	TownAttackedSound = 2,
	TotemRaisedSound = 3,
	NewDiscipleSound = 4,
	BeliefSound = 5,
	/// The heartbeat of the temple. Each turn that the heart sounds, the game records the turn for this kind, but no sound
	/// waits for it.
	Sound6 = 6,
	DeathInVillageSound = 7,
	/// Any of the advisors' remarks below: each must wait for this one as well as for its own
	AnyRemark = 8,
	OurTownAttacked = 9,
	OurCreatureAttacked = 10,
	OurCreatureAttackingThem = 11,
	LosingVillagers = 12,
	AttackingTown = 13,
	LowOnFood = 14,
	LowOnWood = 15,
	InjuredPeople = 16,
	LowOnPeople = 17,
	VillagersUnhappy = 18,
	LosingBelief = 19,
	OtherVillages = 20,
	CreatureFight = 21,
	GeneralBad = 22,
	GeneralGood = 23,
	KillingPeople = 24,
	GoodBeingEvil = 25,
	EvilBeingGood = 26,
	WorshippersDying = 27,
	VeryGood = 28,
	VeryEvil = 29,
	DestroyBuilding = 30,
	/// A remark said with no text
	NoText = 31,
	/// The remarks said at most once a land
	OneOff = 32,
};
constexpr size_t k_KindCount = 33;

struct KindRule
{
	/// The least number of game turns between two of this kind
	uint32_t leastGap;
	/// The help level the player must have chosen
	uint32_t helpLevel;
	/// Heard on the first land of the story too
	bool onFirstLand;
};
[[nodiscard]] const KindRule& Rule(Kind kind);

/// Whether the land is the first land of a story played alone, where the game keeps most remarks quiet. A skirmish
/// and a network game are never such a land, also when their land number is the first land's.
[[nodiscard]] constexpr bool QuietFirstLand(int32_t landNumber, bool networkGame, bool skirmish)
{
	constexpr int32_t k_FirstLand = 1;
	return landNumber == k_FirstLand && !networkGame && !skirmish;
}

/// The random part of the wait: five times the least gap, shrunk by the cube of a draw of 0 to 1 so long waits are
/// rarer, cut to a whole number of turns. The wait is the least gap plus a local random number below this.
[[nodiscard]] uint32_t GapSpread(uint32_t leastGap, float draw);

/// Whether a kind may be heard now: the player's help level is enough (none while the scripts keep the help system
/// off), it isn't kept quiet on the first land of a one-player story, and it was heard longer ago than the wait
[[nodiscard]] bool MayPlay(const KindRule& rule, uint32_t helpLevel, bool firstLandOfStory, uint32_t wait,
                           uint32_t turnsSinceHeard);

/// When a kind counts as last heard on a new land or after a load: a random number of turns (below its least gap)
/// before now, at most back to the first turn. The game draws one number and compares the turn with it. Only when the
/// turn is after that number, the game draws a second number and goes back by the second number.
template <typename Draw>
[[nodiscard]] constexpr uint32_t FirstStamp(uint32_t turn, Draw&& draw)
{
	if (static_cast<int32_t>(turn - static_cast<uint32_t>(draw())) <= 0)
	{
		return 0;
	}
	return turn - static_cast<uint32_t>(draw());
}

/// The advisors' remarks a kind says, its texts in the game's info (one row of 34, ended by a 0)
constexpr size_t k_RemarkSlots = 34;
using RemarkTexts = std::array<uint32_t, k_RemarkSlots>;
/// The remarks' row of a kind, for the kinds of advisors' remarks
[[nodiscard]] std::optional<size_t> RemarkRow(Kind kind);
/// How many of a row's texts may be picked: those before its first 0, but never the 34th, which is never said even in a
/// full row
[[nodiscard]] size_t RemarkChoices(const RemarkTexts& texts);
/// The range of the random pick of a remark that a value chooses. The value is held between 0 and 1. A higher value
/// lets the pick go further along the row.
[[nodiscard]] int32_t RemarkChoicesByValue(size_t choices, float value);

/// From this food shortage up, a town of the player here makes the advisors warn of low food
constexpr float k_LowOnFoodShortage = 0.95f;
/// Whether the food shortage of a town (see town_desire::DesireForFood) is high enough for the warning
[[nodiscard]] constexpr bool WarnsLowOnFood(float shortage)
{
	return shortage >= k_LowOnFoodShortage;
}
/// The value that chooses the text of the low food warning: the shortage, at most 2, less 0.9
[[nodiscard]] float LowOnFoodValue(float shortage);
/// From this wood shortage up, a town of the player here makes the advisors warn of low wood
constexpr float k_LowOnWoodShortage = 0.95f;
/// Whether the wood shortage of a town (see town_desire::WoodShortage) is high enough for the warning
[[nodiscard]] constexpr bool WarnsLowOnWood(float shortage)
{
	return shortage >= k_LowOnWoodShortage;
}
/// The value that chooses the text of the low wood warning: the shortage, at most 2, less 1
[[nodiscard]] float LowOnWoodValue(float shortage);

/// What the advisors know when a creature harms a town
struct CreatureAttackFacts
{
	/// The scripts let the advisors talk about the creature
	bool remarksOn {true};
	/// The player of the creature, none for a creature of no player
	std::optional<PlayerNames> creatureOwner;
	/// The creature is the creature of the player that owns the town
	bool townOwnersCreature {false};
	/// The player at this computer
	PlayerNames here {PlayerNames::PLAYER_ONE};
};
/// Whether the advisors can remark on the creature of the player here as it attacks a town: the scripts let them, the
/// creature has a player, it is not the creature of the town's own player, and its player is the player here
[[nodiscard]] constexpr bool CreatureAttackRemarked(const CreatureAttackFacts& facts)
{
	return facts.remarksOn && facts.creatureOwner.has_value() && !facts.townOwnersCreature &&
	       *facts.creatureOwner == facts.here;
}

/// What the advisors know when a player harms a town
struct OurTownAttackFacts
{
	/// The player that owns the town
	PlayerNames townOwner {PlayerNames::NEUTRAL};
	/// The player that caused the harm, none when no player caused it
	std::optional<PlayerNames> causedBy;
	/// The player at this computer
	PlayerNames here {PlayerNames::PLAYER_ONE};
	/// The town has people
	bool hasPeople {false};
};
/// Whether the advisors look at the harm as an attack on a town of the player here: the town is of the player here, a
/// different player caused the harm, and the town has people. The wait of the remark comes after this test.
[[nodiscard]] constexpr bool OurTownAttackAsks(const OurTownAttackFacts& facts)
{
	return facts.townOwner == facts.here && facts.causedBy.has_value() && *facts.causedBy != facts.here && facts.hasPeople;
}
/// The aggression of the attacker against the town must be more than this value for the remark. The town reads the
/// aggression before it adds the new attack.
constexpr float k_OurTownAttackedAggression = 1.0f;
[[nodiscard]] constexpr bool OurTownAttackRemarked(float attackerAggression)
{
	return attackerAggression > k_OurTownAttackedAggression;
}

/// Whether the unhappiness of a town (see town_desire::Process) is more than the threshold of the town's info, at which
/// the advisors say that the villagers are unhappy
[[nodiscard]] constexpr bool WarnsVillagersUnhappy(float unhappiness, float threshold)
{
	return unhappiness > threshold;
}

/// How far the player's alignment is drifting: it keeps 0.95 of the drift so far and adds this turn's change
[[nodiscard]] constexpr float Drift(float drift, float change)
{
	return 0.95f * drift + change;
}
/// The remark on the player's alignment, if any: once the drift is more than twice the most an alignment can change in
/// a turn, a player already past 0.4 (or 0.75 when drifting the same way) towards good or evil is told off for
/// drifting the other way, or remarked on for going further. Positive alignment is good. Going further picks the
/// remark the other way round: a good player going better hears the very evil remarks.
[[nodiscard]] std::optional<Kind> AlignmentRemark(float drift, float alignment, float maxChangePerTurn);

/// The remarks said at most once a land, each with its chance when its moment comes
enum class OneOff : uint8_t
{
	NotVeryGood = 0,
	UpTooLate = 1,
	Sunrise = 2,
	QuitTheYacking = 3,
	/// The full moon at night, when the computer's clock says it is night as well: "There's a full moon tonight...".
	/// The original game had this remark and the next the wrong way round, the full moon warning of miracles nearby and
	/// another player's hand speaking of the full moon; each now says its own (a deviation the user chose)
	FullMoon = 4,
	/// Another player's hand close to the player's: "I detect Miracles being used near you..."
	HandNearby = 5,
	EnemyLeaving = 6,
};
constexpr size_t k_OneOffCount = 7;
struct OneOffRule
{
	uint32_t text;
	float chance;
};
[[nodiscard]] const OneOffRule& Rule(OneOff oneOff);
/// A one-off is said when a draw of 0 to 1 is at most its chance
[[nodiscard]] constexpr bool OneOffSaid(float draw, float chance)
{
	return draw <= chance;
}

/// The advisors look for the hands of the other players near the point under the cursor once in this many turns
constexpr uint32_t k_HandWatchTurns = 10000;
/// A hand of another player nearer than this many metres to the point under the cursor is near
constexpr float k_HandWatchReach = 100.0f;
/// Whether the advisors look for the hands of the other players at a turn
[[nodiscard]] constexpr bool HandWatchTurn(uint32_t turn)
{
	return turn % k_HandWatchTurns == 0;
}
/// Whether a hand of another player at a distance from the point under the cursor is near
[[nodiscard]] constexpr bool HandWatches(float distance)
{
	return distance < k_HandWatchReach;
}

/// The advisors warn of a loss of a town or of a villager only nearer than this many metres to the point under the cursor
constexpr float k_WarnReach = 300.0f;
/// The point that the advisors measure a warning from: the point under the cursor. When the cursor is not on a point of
/// the world, the game puts this point at the origin of the world.
[[nodiscard]] inline glm::vec3 WarnPoint(std::optional<glm::vec3> underCursor)
{
	return underCursor.value_or(glm::vec3(0.0f));
}
/// Whether a thing at a distance from the warn point is near enough for a warning
[[nodiscard]] constexpr bool InWarnReach(float distance)
{
	return distance < k_WarnReach;
}

/// Whether the computer's clock says it is night: before six in the morning, from eleven at night, and also the quarter
/// hour from 20:45 (as the game reckons it)
[[nodiscard]] bool ClockSaysNight(int hour, int minute);

/// The moon is looked at again this many turns after it was remarked on
constexpr int32_t k_MoonRemarkWait = 600000;
struct MoonLook
{
	bool remark;
	/// The turns until the moon is looked at again
	int32_t wait;
};
/// A look at the moon during the game's night: with the computer's clock at night and the real moon's phase (0 to 2 pi,
/// pi full) within 0.15 of full, the full moon remark; otherwise looked at again the cube of the phase's distance from
/// full times 12000 turns later (at once for a waxing moon, whose distance is negative)
[[nodiscard]] MoonLook LookAtMoon(float phase, bool clockSaysNight);

/// The advisors look for a town that loses its belief in the player this often, in game turns
constexpr uint32_t k_LosingBeliefEvery = 10;
/// The number of players that a town of a land believes in, the neutral player last
constexpr size_t k_BeliefPlayers = player_slots::k_LandSlots;
/// The belief of a town in each player number of a network game with the most players
using TownBeliefs = std::array<float, player_slots::k_PlayerNumbers>;
/// The town that the advisors warn of as losing its belief in the player: the first town, in the order of the player's
/// list, in which another player (the neutral player too) has more belief than the belief in the player less the
/// margin. The rule looks only at the first `players` player numbers: the players of the game. None when no town is so.
[[nodiscard]] std::optional<size_t> LosingBeliefTown(std::span<const TownBeliefs> towns, size_t player, size_t players,
                                                     float margin);

/// The line that the advisors of the player here say when the belief of a town gives it to another player: a bad line
/// when the player here lost the town, else a good line when the player here took it, else none
[[nodiscard]] std::optional<Kind> TownChangedHandsLine(PlayerNames loser, PlayerNames taker, PlayerNames own);

} // namespace openblack::guidance
