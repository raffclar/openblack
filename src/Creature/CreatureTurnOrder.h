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

#include "Common/Edition.h"
#include "Creature/CreatureDesires.h"

/// The rules of a creature's mind turn that come before it decides what to do, and the extras when a plan ends well
namespace openblack::creature_turn_order
{
/// Before it grows up to the first stage, the desires of its body stay at 0 at the start of each turn. Each turn adds
/// only one turn of growth to them, so the creature does not act on them. The desires also stay at 0 while its body does
/// not have its turn (see creature_physiology::BodyTurns).
constexpr uint32_t k_FirstStageWithBody = 1;
void HoldBodyDesires(creature_desires::Desires& desires, const std::array<bool, creature_desires::k_DesireCount>& body,
                     uint32_t phase, bool bodyTurns);

/// What the mind of the creature does in a turn while the player's hand holds it
enum class HeldTurn : uint8_t
{
	/// The hand does not hold it: the mind thinks as usual
	Think,
	/// The mind stands still: the desires do not change and the creature decides nothing, so its plan stays
	StandStill,
	/// The mind stands still, but the creature shows what it wants once it has turned to the player
	ShowDesire,
};
[[nodiscard]] HeldTurn WhileHeld(bool held, bool showDesireOnHold);

/// A held creature shows what it wants when its body is at rest: no action plays, it does not turn, and no turn waits
/// for the end of an action.
[[nodiscard]] bool ShowsDesireOnHold(bool bodyPlaysAction, bool turns, bool turnWaits);

/// After the hand let go of it, the first turn that finds a plan with steps to do starts the agenda of that plan again
/// from its first step. The mark that the hand held it stays until then.
[[nodiscard]] bool RestartsAfterHold(bool heldSinceRestart, bool planHasSteps);

/// The rules that differ between the games, for the plan that starts again after a hold, and for a faint
struct HoldAndFaintRule
{
	/// A forced plan that starts again after a hold stays forced. In the base game, it is no longer forced. In the two
	/// games, it does not count at its end, also when its order said that it counts.
	bool restartStaysForced {false};
	/// A creature whose plan is to take a thing from the hand does not faint
	bool takeStopsFaint {false};

	bool operator==(const HoldAndFaintRule&) const = default;
};
[[nodiscard]] constexpr HoldAndFaintRule HoldAndFaintRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.restartStaysForced = true, .takeStopsFaint = true};
	}
	return {};
}

/// Whether the steps for a creature that has a problem occur: the copy timeout, and the faint from what its body lacks.
/// They occur for the creature of a player that is not the computer. In Creature Isle, they also occur for each tyke.
/// They do not occur while a script controls the creature.
[[nodiscard]] constexpr bool SeesToProblems(bool ownedByPlayer, bool computerPlayer, bool tyke, bool scripted) noexcept
{
	return ((ownedByPlayer && !computerPlayer) || tyke) && !scripted;
}

/// A plan with steps to do that serves a desire other than the desire to follow the player counts as a plan of its own
[[nodiscard]] bool OwnPlanRuns(bool planHasSteps, creature_desires::Desire desire);

/// The creature stops copying the player when this many seconds pass with no plan of its own since it last stopped
/// what it did. It then does not follow the player for a time.
constexpr float k_CopyTimeoutSeconds = 15.0f;
constexpr float k_NoFollowAfterCopyTimeoutSeconds = 60.0f;
/// One turn of the copy timeout. The count grows on each turn with no plan of its own, and it does not go back to 0
/// when a plan starts. It goes back to 0 only when the timeout occurs. Returns true on the turn the timeout occurs.
[[nodiscard]] bool StepCopyTimeout(uint32_t& turnsWithoutOwnPlan, bool ownPlanSinceStop, uint32_t wholeTurnsPerSecond);

/// What the end of a plan that the creature did to its end does, apart from the cost to its body
struct Completion
{
	/// The plan counts for the urge of its desire and for the rules of that desire
	bool counts {false};
	/// The life that the creature gets, if the plan changes its life
	std::optional<float> life;
	/// The temperature of the creature becomes the temperature of the climate at its position
	bool climateTemperature {false};
};
/// A forced plan counts only when the order that forced it said so. A plan for the desire to restore health adds half
/// of the full life. An action that makes the creature recover fully gives full life and the temperature of the climate.
constexpr float k_RestoreHealthLife = 0.5f;
constexpr float k_FullLife = 1.0f;
[[nodiscard]] Completion CompletionOf(creature_desires::Desire desire, bool forced, bool forcedCounts, bool fullRecovery,
                                      float life);

/// What the creature has when it is about to decide what to do
struct DecisionState
{
	/// An agenda runs, with steps still to do
	bool planRuns {false};
	/// The plan that runs is a forced plan
	bool planForced {false};
	/// The creature has a reaction
	bool reacting {false};
	/// The creature fainted, and since then did not come back to life and did not have a turn with no plan
	bool fainted {false};
};
/// With no agenda that runs, the creature stops the reaction that it has before it decides
[[nodiscard]] bool StopsReactionBeforeDecision(const DecisionState& state);
/// The creature does not decide, and does not do what waits for the end of its work, while it has a forced plan or a
/// reaction, or while it is marked as fainted (also with no agenda). The check of the copy of the player comes before
/// this and still occurs.
[[nodiscard]] bool SkipsDecision(const DecisionState& state);
/// When it completes its work, the creature does the thing that waits in place of its own decision. A plan for one
/// desire only, such as an order on a thing, does not do the thing that waits. A creature that a script controls does
/// not do it.
[[nodiscard]] bool DoesFollowUp(const DecisionState& state, bool forOneDesire, bool scriptControlled);
} // namespace openblack::creature_turn_order
