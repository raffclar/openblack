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
#include <string_view>

#include "Common/Edition.h"
#include "Creature/CreatureDesires.h"
#include "Creature/TykeFollow.h"

/// In Creature Isle, the rules by which a young creature (a tyke) learns from its master, and by which the master sees
/// to the tyke. The rules take values only, so that a test needs no game.
namespace openblack::creature_tyke
{

/// How the sightings of a miracle count in an edition
struct SightingRule
{
	/// The sightings needed have no fraction, and a tyke needs its own number of sightings
	bool wholeSightings {false};
	/// At the last sighting needed, a creature that sees a deed with a miracle copies the deed one time in two. Without
	/// this, it does not copy the deed.
	bool lastSightingCanCopy {true};
	/// The help and the meter show that the creature learnt the miracle only at the sighting that completes the count.
	/// Without this, the help also tells it at each later sighting, and the meter shows it at the first of them.
	bool showsLearntOnce {false};

	bool operator==(const SightingRule&) const = default;
};
/// The rule of the edition
[[nodiscard]] constexpr SightingRule SightingRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.wholeSightings = false, .lastSightingCanCopy = true, .showsLearntOnce = false};
	case edition::Edition::CreatureIsle:
		return {.wholeSightings = true, .lastSightingCanCopy = false, .showsLearntOnce = true};
	}
	return {};
}

/// A quarter of a turn, as a game angle. A creature that watches another creature must look within this angle of it.
constexpr int32_t k_WatchHalfAngle = 0x200;
/// Whether a creature that looks along a way sees a point along another way, both as game angles. It also sees each
/// point in its own map cell.
[[nodiscard]] bool Watches(uint16_t looking, uint16_t direction, bool sameCell);

/// The tyke learns from a master that is nearer than this, in metres
constexpr float k_LearnDistance = 300.0f;

/// What decides whether a tyke learns from an action that its master completed
struct Witness
{
	/// The action of the master, by its name in the table of the actions
	std::string_view action;
	/// A script controls the tyke
	bool scriptControlled {false};
	/// The tyke looks at its master (see Watches)
	bool watches {false};
	/// The distance in metres between the two
	float distance {0.0f};
	/// The tyke has a problem of the body (see HasBodyProblem)
	bool bodyProblem {false};
	/// An order forced the plan of the tyke
	bool planForced {false};
};
/// The tyke does not learn when the master notices a helpful action, shows that it hates a creature or is sick
[[nodiscard]] bool LearnsFromAction(const Witness& witness);

/// How the tyke learns from the action
enum class Lesson : uint8_t
{
	/// It uses the same teleport stone
	Teleport,
	/// It wants what its master wanted
	Desire,
	/// It does the same as its master did
	Plan,
	/// It learns nothing
	None,
};
/// The number of deeds that a creature can copy. An action with this number as its deed is the copy of no deed.
constexpr uint32_t k_NoDeed = 46;
/// The random number of a lesson is from 0 to 99. The tyke takes the desire of its master at this number and below.
constexpr uint32_t k_LessonRange = 100;
constexpr uint32_t k_LastDesireRoll = 50;
/// The lesson of an action that has no deed
[[nodiscard]] Lesson LessonOf(std::string_view action, creature_desires::Desire desire, uint32_t roll);
/// Whether the tyke can take the desire of its master. It does not take these: to be idle with the player, to
/// attract attention, to obey the player, to obey a creature, to tell the player, to play with the player and to follow
/// the player.
[[nodiscard]] bool TakesDesire(creature_desires::Desire desire);
/// The desire of the master stays dominant in the tyke for this many seconds
constexpr float k_TakenDesireSeconds = 5.0f;

/// What the deed copy of a tyke is at now, to decide on a new one
struct DeedChance
{
	/// The chance of the deed that the master did, from the table of the deeds
	float chance {0.0f};
	/// The tyke copies a deed now, and the chance of that deed
	bool copying {false};
	float currentChance {0.0f};
	/// The tyke is at the last stage: it copies the desire
	bool copiesDesire {false};
	/// The deed is the deed that the tyke copies now
	bool sameDeed {false};
};
/// Whether the tyke starts to copy the deed
[[nodiscard]] bool CopiesDeed(const DeedChance& chance);

/// The turns that the master waits until it sees to the same problem of its tyke again
constexpr uint32_t k_CareTurns = 300;
/// Whether the master can see to the problem at this turn. The last turn is empty when it never saw to it.
[[nodiscard]] bool CareIsDue(uint32_t turn, std::optional<uint32_t> last);

/// What the master does for its tyke
enum class Care : uint8_t
{
	None,
	Heal,
	Feed,
	Rest,
};
/// What decides the care that the tyke needs
struct CareNeed
{
	Body body {};
	bool healDue {false};
	bool feedDue {false};
	bool restDue {false};
};
/// The first problem of the body that is due: the life, then the energy, then the exhaustion
[[nodiscard]] Care CareFor(const CareNeed& need);

/// What decides whether the master shows the tyke that it did well
struct Praise
{
	/// The tyke does what it learned from its master
	bool tykeCopies {false};
	bool masterCopiesPlayer {false};
	bool masterPlanForced {false};
	/// The master does one of these now: it notices a helpful action, or it shows that it hates a creature
	std::string_view masterAction;
	creature_desires::Desire masterDesire {creature_desires::Desire::Impress};
	/// The desire of the plan of the tyke
	creature_desires::Desire tykeDesire {creature_desires::Desire::Impress};
};
[[nodiscard]] bool PraisesTyke(const Praise& praise);

/// What decides whether the master scolds a tyke that completed an action
struct Scold
{
	bool masterScriptControlled {false};
	bool tykeFights {false};
	/// The leash of the tyke is tied to a thing
	bool tykeTied {false};
	/// The master sees the tyke: it is near enough for its height, and the master looks towards it
	bool masterSees {false};
	bool masterCopiesPlayer {false};
	/// The sort of the thing that the tyke acted on, and the sort of the thing that the master would use for the same
	/// desire. Empty when there is no thing.
	std::optional<uint32_t> tykeSort;
	std::optional<uint32_t> masterSort;
	creature_desires::Desire desire {creature_desires::Desire::Impress};
};
[[nodiscard]] bool ScoldsTyke(const Scold& scold);
/// The scolded tyke learns from this feedback, as from a full slap of its player
constexpr float k_ScoldFeedback = -1.0f;

} // namespace openblack::creature_tyke
