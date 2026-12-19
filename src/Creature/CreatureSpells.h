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
#include <vector>

#include <entt/entity/entity.hpp>

#include "Common/Edition.h"
#include "Enums.h"

// The miracles cast on a creature: freeze, small and big ("miracle grow"), weak and strong, fat and thin, invisible,
// nice and nasty, itchy, and the never finished hungry, frightened, tired, ill and thirsty. Creature Isle adds Anti-Spell
// and Fast.
//
// Each comes over the creature in three parts: it eases in over a start time, holds for its time, then eases out again
// over a finish time, the creature put back as it was. Casting one that is already on the creature adds its time to
// it; casting another of the same kind (big while small, nice while nasty) cuts the first short and waits for it to
// finish before it starts. Pure functions of a creature's spells, so they are tested on their own.

namespace openblack::creature_spells
{

/// In the order of the game's tables
enum class Spell : uint8_t
{
	Freeze,
	Small,
	Big,
	Weak,
	Strong,
	Fat,
	Thin,
	Invisible,
	Nice,
	Nasty,
	Hungry,
	Frightened,
	Tired,
	Ill,
	Thirsty,
	Itchy,
	/// In Creature Isle, it ends the spells on the creature, and the creature refuses new spells while it is on
	AntiSpell,
	/// In Creature Isle, the creature moves at the speed of the largest creature
	Fast,

	_Count
};
inline constexpr size_t k_SpellCount = static_cast<size_t>(Spell::_Count);
/// The spells of the base game. A creature has a slot for each of these spells. It gets a slot for a spell that only
/// Creature Isle has when it takes that spell, so a creature of the base game keeps the slots that it had.
inline constexpr size_t k_BaseSpellCount = static_cast<size_t>(Spell::Itchy) + 1;

/// The spell a magic type casts on a creature, none for any other magic type
[[nodiscard]] std::optional<Spell> SpellOf(MagicType type);
[[nodiscard]] std::optional<Spell> SpellOf(CreatureReceiveSpellType type);

/// Spells of one kind can't be on a creature together
enum class Kind : uint8_t
{
	Size,
	Strength,
	/// Nice, nasty and itchy: what the creature wants. In Creature Isle, Anti-Spell and Fast are of this kind too.
	Mood,
	/// Freeze and invisible: how the creature is seen
	Look,
	/// Fat, thin and the unfinished spells
	Other,
};
[[nodiscard]] Kind KindOf(Spell spell);

/// What a spell does to the creature: wants the desire above all others, and pulls a body value towards a target
struct Effect
{
	/// The desire it makes fully dominant, none for none
	std::optional<uint8_t> desire;
	/// The game's sound action of the creature taking it, 0 for none
	int32_t soundAction {0};
};
[[nodiscard]] Effect EffectOf(Spell spell);
/// True when the spell stops what the creature does as it takes hold. Freeze always stops it. Nice, nasty and itchy stop
/// it only when no script controls the creature. The other spells never stop it.
[[nodiscard]] bool StopsAction(Spell spell, bool scriptControlled);

/// How far through a spell's three parts a creature is
enum class Phase : uint8_t
{
	Off,
	/// Cast, starting once its delay has passed
	Waiting,
	Starting,
	Holding,
	Finishing,
};

/// The times of a spell's parts, in seconds, from its tables
struct Timing
{
	float startSeconds {1.0f};
	float finishSeconds {1.0f};
};

/// One spell on a creature
struct Slot
{
	Phase phase {Phase::Off};
	/// Turns left of this part
	int32_t turnsLeft {0};
	/// Turns it holds for, once started
	int32_t holdTurns {0};
	/// The running miracle behind it, closed when the spell ends
	entt::entity miracle {entt::null};
	/// The creature's value before the spell began, put back as it ends
	float before {0.0f};
};

/// A spell cast while another of its kind was on the creature, waiting for that one to finish
struct Waiting
{
	Spell spell;
	int32_t holdTurns;
	entt::entity miracle;
	/// The time that the spell holds for, in seconds, as the player cast it. A saved game keeps the time in seconds.
	float seconds {0.0f};
};

/// A spell cast on a creature starts this long after it is cast
inline constexpr float k_StartDelaySeconds = 2.0f;
/// No spell may be cast on a creature with more than this many waiting
inline constexpr size_t k_MostWaiting = 5;

/// Every spell on a creature
struct Spells
{
	/// A slot for each spell in the order of the spells. The slots of the spells of Creature Isle come when the creature
	/// takes one of them.
	std::vector<Slot> slots = std::vector<Slot>(k_BaseSpellCount);
	std::vector<Waiting> waiting;
	/// Turns between a spell being cast and its start
	int32_t startDelayTurns {0};
	/// Whether a spell puts the creature back as it was when it ends; a script may turn this off, and then a spell that
	/// has held its time simply stops, leaving the creature as it made it
	bool reversion {true};

	/// The slot of the spell. The creature gets the slot when it has no slot for the spell.
	[[nodiscard]] Slot& operator[](Spell spell);
	/// The slot of the spell. A spell with no slot is off.
	[[nodiscard]] const Slot& operator[](Spell spell) const;
	[[nodiscard]] bool IsActive(Spell spell) const { return (*this)[spell].phase != Phase::Off; }
	[[nodiscard]] bool IsKindActive(Kind kind) const;
	/// Too many spells wait for another to be cast on it
	[[nodiscard]] bool QueueFull() const { return waiting.size() > k_MostWaiting; }
};

/// Seconds as whole turns
[[nodiscard]] int32_t TurnsOf(float seconds, float turnsPerSecond);
/// The turns that a spell holds for its time in seconds, cut to whole turns. A time of zero gives no turns. A time
/// below zero gives "for ever" (negative).
[[nodiscard]] int32_t HoldTurnsOf(float seconds, float turnsPerSecond);
/// Every spell on a creature is brought to its end: none holds on once started, and one holding now finishes at its next
/// turn. Whether none is on it any more.
bool TryFinishAll(Spells& spells);

/// What became of a spell cast on a creature
enum class Received : uint8_t
{
	/// It starts next turn
	Started,
	/// It was on the creature already: its time is added to it
	Extended,
	/// Another of its kind was on the creature, and finishes first
	Queued,
};
struct ReceiveResult
{
	Received received;
	/// A miracle the new one takes the place of, to close down
	entt::entity replaced {entt::null};
};
/// A spell whose miracle has gone holds no longer: it eases out next turn if it was holding
void FinishEarly(Slot& slot);

/// A spell is cast on the creature for some turns, behind a miracle; it starts after the spells' delay
ReceiveResult Receive(Spells& spells, Spell spell, int32_t holdTurns, entt::entity miracle, float seconds = 0.0f);

/// What a turn of the spells has the creature go through, in order
enum class Event : uint8_t
{
	/// The spell begins: its value is kept to put back, its desire wanted
	Start,
	/// It eases in or out: the creature's value is pulled the ratio of the way to the target
	Ease,
	/// It holds: what it does every turn it is on (itchy keeps the creature off the leash)
	Hold,
	/// It begins to wear off
	BeginFinish,
	/// It has worn off: the creature is put back as it was
	Finish,
};
struct TurnEvent
{
	Spell spell;
	Event event;
	/// How far the spell is over the creature, 0 to 1
	float ratio;
};
struct TurnResult
{
	std::vector<TurnEvent> events;
	/// The miracles of the spells that ended, to close down
	std::vector<entt::entity> ended;
};
/// One turn of a creature's spells
[[nodiscard]] TurnResult Step(Spells& spells, std::span<const Timing, k_SpellCount> timings, float turnsPerSecond);

/// How far a spell is over the creature: rising from 0 to 1 as it starts, 1 while it holds, falling back to 0 as it
/// finishes
[[nodiscard]] float Ratio(const Slot& slot, const Timing& timing, float turnsPerSecond);

// The spells' targets

/// Big makes a creature this much bigger, no bigger than its largest; small this much smaller, no smaller than its
/// smallest
inline constexpr float k_BigFactor = 1.8f;
inline constexpr float k_SmallFactor = 0.5555556f;
inline constexpr float k_WeakStrength = 0.1f;
inline constexpr float k_StrongStrength = 1.0f;
inline constexpr float k_FatFatness = 0.95f;
inline constexpr float k_ThinFatness = 0.1f;
/// Invisible fizzes the creature out to this much
inline constexpr float k_InvisibleFizz = 0.75f;
inline constexpr float k_NiceAlignment = 1.0f;
inline constexpr float k_NastyAlignment = -1.0f;
/// As a mood spell wears off its desire drops to the least dominant, below the others by this factor
inline constexpr float k_LeastDominantFactor = 1.3f;

/// A frozen creature's look: its colour multiplied by white thawed, by this dark icy blue fully frozen, with an icy
/// sheen added over it by how frozen it is
inline constexpr uint32_t k_FrozenColour = 0x354F8Du;
/// How frozen a creature is as a byte, which the frozen look is made from: the freeze from 0 to 1 times 255, to the
/// nearest whole number (a half goes to the even number)
[[nodiscard]] uint8_t FreezeLevel(float freeze);
/// The colour, 0xRRGGBB, the land's light on a creature is multiplied by at a freeze from 0 to 1: from white, all the way
/// to the icy colour when wholly frozen
[[nodiscard]] uint32_t FrozenTint(float freeze);
/// The alpha, of 255, of the ice that is added over a frozen creature: its freeze level times the white of the light,
/// over 256
[[nodiscard]] uint8_t IceAlpha(float freeze);

/// The size a size spell takes a creature to from its size before. Out of a fight small takes it down to its smallest
/// and big up to its largest, neither ever the other way; in a fight they take its size now down to five ninths or up to
/// 1.8 times, within the same limits.
[[nodiscard]] float SizeTarget(Spell spell, float before, float smallest, float largest,
                               std::optional<float> sizeInFight = std::nullopt);
/// The smallest and largest a size spell would take a creature now, as the scripts read them: its own limits out of a
/// fight, and in one its size now taken down to five ninths or up to 1.8 times, within those limits
[[nodiscard]] float SmallestSizeNow(float smallest, std::optional<float> sizeInFight);
[[nodiscard]] float LargestSizeNow(float largest, std::optional<float> sizeInFight);
/// A creature's smallest and largest sizes unless a script changes them
inline constexpr float k_SmallestSize = 0.2f;
inline constexpr float k_LargestSize = 2.4f;
/// The value a spell pulls the creature towards, for the spells that pull one: size (from SizeTarget), strength,
/// fatness, fizz, alignment, or the freeze
[[nodiscard]] std::optional<float> Target(Spell spell);
/// A value the ratio of the way from before to the target
[[nodiscard]] float Ease(float before, float target, float ratio);

/// What a creature's size, strength and alignment are saved as
struct SavedBody
{
	float size {1.0f};
	float strength {0.5f};
	float alignment {0.0f};
};
/// Whether a spell that waits for its delay counts as on when the game reads or writes the creature's own values
enum class WaitingSpell : uint8_t
{
	/// The waiting spell counts as on. It gives the value that its slot kept for its last spell, or zero.
	Counts,
	/// The waiting spell has kept no value yet. The game uses the value now.
	Skipped,
};
/// How the game reads and writes the creature's own size, strength and alignment while spells are on it
struct OwnValueRule
{
	WaitingSpell waitingSpell {WaitingSpell::Counts};
	bool operator==(const OwnValueRule&) const = default;
};
/// The rule of the edition. The base game counts a spell that waits for its delay. Creature Isle skips that spell.
[[nodiscard]] constexpr OwnValueRule OwnValueRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.waitingSpell = WaitingSpell::Counts};
	case edition::Edition::CreatureIsle:
		return {.waitingSpell = WaitingSpell::Skipped};
	}
	return {};
}
/// True when the spell counts as on for the creature's own values. A spell that waits for its delay counts only when
/// the rule says so.
[[nodiscard]] bool CountsAsOn(const Spells& spells, Spell spell, OwnValueRule rule);
/// The values a creature is saved with while spells are on it: those it had before the spells, so that it is saved as
/// itself. Size: before big, else small, while a size spell is on; strength: before strong, else weak; alignment:
/// before nice, else nasty. Anything else, and a kind on with neither of its two spells, as it is now. The rule tells
/// if a spell that waits for its delay counts as on.
[[nodiscard]] SavedBody ValuesToSave(const Spells& spells, const SavedBody& now, OwnValueRule rule);
/// The size that the game takes as the creature's own: the size before big, else before small, while a size spell is on
/// it. Else the size now. The rule tells if a spell that waits for its delay counts as on.
[[nodiscard]] float OwnSize(const Spells& spells, float now, OwnValueRule rule);
/// A new size goes to the creature's own size. While a size spell is on the creature, the size before big (else before
/// small) changes, and the size now stays. The spell then eases the creature to the new size as it ends. Else the size
/// now changes. The rule tells if a spell that waits for its delay counts as on.
void SetOwnSize(Spells& spells, float& now, float size, OwnValueRule rule);
/// In Creature Isle, the size that the scripts read as the actual height. This is the own size of Creature Isle.
[[nodiscard]] float ActualSize(const Spells& spells, float now);
/// In Creature Isle, a script gives the actual height. This sets the own size of Creature Isle.
void SetActualSize(Spells& spells, float& now, float size);
/// A new strength goes to the creature's own strength. While a strength spell is on the creature, the strength before
/// strong (else before weak) changes, and the strength now stays. Else the strength now changes. The rule tells if a
/// spell that waits for its delay counts as on.
void SetOwnStrength(Spells& spells, float& now, float strength, OwnValueRule rule);

} // namespace openblack::creature_spells
