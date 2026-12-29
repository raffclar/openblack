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

#include <algorithm>
#include <array>
#include <optional>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Common/Edition.h"
#include "Common/GUtilsDistance.h"
#include "Enums.h"

/// The rules of a villager under a script's control: playing the clips a script asks for, the states that may take it
/// out of the script's hands, and how scripts measure distance and speed
namespace openblack::ecs::villager_script_rules
{

/// A script's distance below this is no distance at all
constexpr float k_NoDistance = 0.5f;

/// The distance a script measures between two points: along the ground only, and none at all under half a metre, so a
/// script waiting for something to reach a place sees it there once it has stepped onto it
[[nodiscard]] inline float ScriptDistance(const glm::vec3& from, const glm::vec3& to)
{
	const float distance = gutils::Hypotenuse(to.x - from.x, to.z - from.z);
	return distance < k_NoDistance ? 0.0f : distance;
}

/// A speed a script gives in metres a turn, as the wall-hugging walk holds speeds: the game keeps it in whole map units a
/// turn, which the walk holds in hundredths of the map units of one metre a second
[[nodiscard]] constexpr float ScriptSpeedToWalkSpeed(float metresPerTurn)
{
	if (metresPerTurn <= 0.0f)
	{
		return 0.0f;
	}
	constexpr int32_t k_MaxWholeSpeed = 0xffff;
	constexpr float k_WholePerWalkUnit = static_cast<float>(0x10000) * 0.01f;
	const auto whole = std::min(gutils::ConvertMetersToWholeDistance(metresPerTurn), k_MaxWholeSpeed);
	return static_cast<float>(whole) / k_WholePerWalkUnit;
}

/// The walk's speed back in metres a turn, as a script reads it
[[nodiscard]] constexpr float WalkSpeedToScriptSpeed(float walkSpeed)
{
	constexpr float k_WholePerWalkUnit = static_cast<float>(0x10000) * 0.01f;
	return gutils::ConvertWholeDistanceToMeters(static_cast<int32_t>(walkSpeed * k_WholePerWalkUnit));
}

/// Whether a walker stands within one turn's step of the goal of its walk, measured along the ground in whole map units
/// as the walk keeps them: a walker that close has got there
[[nodiscard]] constexpr bool WithinAStepOfGoal(glm::vec2 position, glm::vec2 goal, float walkSpeed)
{
	constexpr float k_WholePerWalkUnit = static_cast<float>(0x10000) * 0.01f;
	const auto dx =
	    static_cast<float>(gutils::ConvertMetersToWholeDistance(position.x) - gutils::ConvertMetersToWholeDistance(goal.x));
	const auto dz =
	    static_cast<float>(gutils::ConvertMetersToWholeDistance(position.y) - gutils::ConvertMetersToWholeDistance(goal.y));
	const auto step = static_cast<float>(static_cast<int32_t>(walkSpeed * k_WholePerWalkUnit));
	return (dx * dx) + (dz * dz) < step * step;
}

/// The same for a goal in whole map units, as the walk keeps it
[[nodiscard]] constexpr bool WithinAStepOfGoalPlace(glm::vec2 position, glm::ivec2 goal, float walkSpeed)
{
	constexpr float k_WholePerWalkUnit = static_cast<float>(0x10000) * 0.01f;
	const auto dx = static_cast<float>(gutils::ConvertMetersToWholeDistance(position.x) - goal.x);
	const auto dz = static_cast<float>(gutils::ConvertMetersToWholeDistance(position.y) - goal.y);
	const auto step = static_cast<float>(static_cast<int32_t>(walkSpeed * k_WholePerWalkUnit));
	return (dx * dx) + (dz * dz) < step * step;
}

/// The same for a walker at a map position, both in whole map units as the walk keeps them
[[nodiscard]] constexpr bool PlaceWithinAStepOfGoal(glm::ivec2 place, glm::ivec2 goal, float walkSpeed)
{
	constexpr float k_WholePerWalkUnit = static_cast<float>(0x10000) * 0.01f;
	const auto dx = static_cast<float>(place.x - goal.x);
	const auto dz = static_cast<float>(place.y - goal.y);
	const auto step = static_cast<float>(static_cast<int32_t>(walkSpeed * k_WholePerWalkUnit));
	return (dx * dx) + (dz * dz) < step * step;
}

/// Where a script sees a walker on the ground: at the goal of its walk once it is within a turn's step of it, so a
/// script waiting for it to reach a place sees it there exactly; otherwise where it is
[[nodiscard]] constexpr glm::vec2 ScriptSeenPlace(glm::vec2 position, glm::vec2 goal, float walkSpeed)
{
	return WithinAStepOfGoal(position, goal, walkSpeed) ? goal : position;
}

/// One turn of playing a script's clip: the plays left after it, and the state to go into once the clip playing ends
struct ScriptClipStep
{
	uint32_t playsLeft;
	std::optional<VillagerStates> then;
};

/// A villager playing a script's clip counts one more play each time it starts the clip: with more to come it plays it
/// again, after the last it stands waiting for the script. With no plays left it does nothing more; a script asking for
/// endless plays gives a count that never runs out
[[nodiscard]] constexpr ScriptClipStep StepScriptClip(uint32_t playsLeft)
{
	if (playsLeft == 0)
	{
		return {.playsLeft = 0, .then = std::nullopt};
	}
	--playsLeft;
	return {.playsLeft = playsLeft, .then = playsLeft == 0 ? VillagerStates::InScript : VillagerStates::ScriptPlayAnim};
}

/// The rules of the script states that are not the same in each game
struct EditionRules
{
	/// A villager that goes from a script state into another script state keeps its place and its script's values in
	/// mind again. It then has no state to go back to. In the base game, the villager does not change what it keeps.
	bool keepsWorkOnScriptChange {false};
	/// A clip that does not loop starts again from its start when the state counts a play. In the base game, the clip
	/// plays on and holds its last pose.
	bool restartsClipEachPlay {false};
};

/// The rules of each game
[[nodiscard]] constexpr EditionRules EditionRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.keepsWorkOnScriptChange = true, .restartsClipEachPlay = true};
	}
	return {};
}

/// Whether the clip of a villager starts again when the state counts a play: only by the rule of the game, only for a
/// clip that does not loop, and not on the turn that the state started
[[nodiscard]] constexpr bool RestartsClipForPlay(const EditionRules& rules, bool looping, uint32_t turnsSinceStateChange)
{
	return rules.restartsClipEachPlay && !looping && turnsSinceStateChange > 0;
}

/// Whether a villager takes the state that a script gives. It must be on the land, not held, not in flight and not
/// carried off. A villager that falls in its death does not take it, but a dead body on the land takes it. A drowning
/// villager takes it too: a script that makes a villager over the sea controls it at once, so it does not drown.
[[nodiscard]] constexpr bool CanTakeScriptState(bool onLand, bool dying)
{
	return onLand && !dying;
}

/// Whether a villager takes the walk order of a script: it is on the land and does not drown. The state that the villager
/// is in can then refuse the walk, as a dead body does.
[[nodiscard]] constexpr bool CanTakeWalkOrder(bool onLand, bool drowning)
{
	return onLand && !drowning;
}

/// Whether a walk order that a script gives to a villager in the air waits until the villager lands. Only a live
/// villager that a script controls and that flies in the physics keeps the order. A villager in a hand or in a
/// tornado does not keep it. The game loses every such order (deviation row 283).
[[nodiscard]] constexpr bool KeepsMoveUntilLanding(bool scriptControlled, bool inPhysics, bool heldOrCarried, bool dead)
{
	return scriptControlled && inPhysics && !heldOrCarried && !dead;
}

/// Whether a walk order that a script gives puts a villager back on the map first. A creature can lose a person from
/// its hand when it eats other food. The person stays out of the map and out of sight, and the game refuses the walk
/// (vanilla-bugs row 3086). openblack puts the person down from where he left the hand and keeps the order until he
/// lands (deviation row 328). A dead villager stays where it is.
[[nodiscard]] constexpr bool PutsBackForWalk(bool lostFromCreatureHand, bool dead)
{
	return lostFromCreatureHand && !dead;
}

/// Whether a villager put into a state by a script carries on with the walk it was on: only the walking states walk.
/// Put into any other, the villager stops where it is, as its new state takes no steps.
[[nodiscard]] constexpr bool KeepsWalking(VillagerStates state)
{
	return state == VillagerStates::MoveToPos || state == VillagerStates::MoveToObject ||
	       state == VillagerStates::MoveOnStructure;
}

/// Whether a villager has played the clip a script asked for: not while a clip plays out, nor while plays are left
[[nodiscard]] constexpr bool HasPlayedScriptClip(VillagerStates top, uint32_t playsLeft)
{
	if (top == VillagerStates::WaitForAnimation)
	{
		return false;
	}
	if (top == VillagerStates::ScriptPlayAnim)
	{
		return playsLeft == 0;
	}
	return true;
}

/// The states that hand a villager back to its script the same way when it leaves them
constexpr std::array k_ScriptHeldStates = {VillagerStates::InScript, VillagerStates::MoveAlongPath,
                                           VillagerStates::ScriptGoAndMoveAlongPath};

/// Whether two states let go of a villager the same way: both held by a script, or both playing a script's clip
[[nodiscard]] constexpr bool LeaveTheSameWay(VillagerStates a, VillagerStates b)
{
	const auto held = [](VillagerStates state) {
		return std::ranges::find(k_ScriptHeldStates, state) != k_ScriptHeldStates.end();
	};
	if (held(a) && held(b))
	{
		return true;
	}
	return a == VillagerStates::ScriptPlayAnim && b == VillagerStates::ScriptPlayAnim;
}

/// Whether a villager goes into two states the same way: both held by a script, both wandering round a script's place,
/// both playing a script's clip, or both dancing in a script's dance
[[nodiscard]] constexpr bool EnterTheSameWay(VillagerStates a, VillagerStates b)
{
	const auto held = [](VillagerStates state) {
		return std::ranges::find(k_ScriptHeldStates, state) != k_ScriptHeldStates.end();
	};
	if (held(a) && held(b))
	{
		return true;
	}
	return a == b && (a == VillagerStates::ScriptWanderAroundPosition || a == VillagerStates::ScriptPlayAnim ||
	                  a == VillagerStates::InDance);
}

/// Whether a villager that goes into a script state goes back to the work it kept when something took it out of the
/// script's hands: the state must be the kept one, and the villager must not come from a state it goes into the same
/// way
[[nodiscard]] constexpr bool GoesBackToKeptWork(VillagerStates from, VillagerStates into, VillagerStates returnTo)
{
	return !EnterTheSameWay(from, into) && returnTo == into;
}

/// Whether a villager that goes back to its kept work has a goal to walk to: a goal at the corner of the map with no
/// height above the land is no goal
[[nodiscard]] constexpr bool HasKeptGoal(const map_coords::MapCoords& goal)
{
	return goal != map_coords::MapCoords {};
}

/// Whether a villager that leaves a script's hands keeps the place where it stands and not the goal of its walk: its walk
/// has no goal. A villager that goes back to play a clip keeps its goal.
[[nodiscard]] constexpr bool KeepsOwnPlace(const map_coords::MapCoords& goal, VillagerStates returnTo)
{
	return !HasKeptGoal(goal) && returnTo != VillagerStates::ScriptPlayAnim;
}

/// The place a villager keeps when it leaves a script's hands: the goal of its walk, or where it stands when it has no
/// goal. A villager that goes back to play a clip keeps no goal.
[[nodiscard]] constexpr map_coords::MapCoords KeptGoal(const map_coords::MapCoords& goal, const map_coords::MapCoords& standing,
                                                       VillagerStates returnTo)
{
	return KeepsOwnPlace(goal, returnTo) ? standing : goal;
}

/// The clip a villager plays again when it goes back to play a script's clip: the kept clip, or the first clip when the
/// kept clip is not one of the game's clips
[[nodiscard]] constexpr int32_t KeptClipToPlay(int32_t clip, int32_t clipCount)
{
	return clip >= 0 && clip < clipCount ? clip : 0;
}

/// What a state says about a villager a script holds
struct StateRules
{
	bool isScriptState;
	bool isScriptInterruptable;
};

/// Whether a villager a script holds may leave for another state: only for another of the script's states, one the
/// script lets interrupt it, being picked up, or a state it leaves the same way as the one it works towards
[[nodiscard]] constexpr bool ScriptLetsGo(VillagerStates finalState, VillagerStates next, StateRules nextRules)
{
	return nextRules.isScriptState || nextRules.isScriptInterruptable || next == VillagerStates::InHand ||
	       LeaveTheSameWay(finalState, next);
}

/// A whole turn in radians, the most bearing a wandering villager draws (as a single-precision float)
constexpr float k_FullTurn = 6.2831855f;

/// Turns a villager wandering round a script's place stands at each stop: the fewest the script gave and up to one
/// fewer than its most, drawn from the game's numbers (which draw nothing for a range of none)
[[nodiscard]] constexpr uint16_t WanderPause(uint32_t fewest, uint32_t most, const auto& gameRand)
{
	return static_cast<uint16_t>(fewest + gameRand(most - fewest));
}

/// One turn of wandering round a script's place, with the turns it still had to stand: whether it sets off for a new
/// stop this turn, once those turns have run out, and the turns left after it
struct WanderTurn
{
	bool setsOff;
	uint16_t turnsLeft;
};

[[nodiscard]] constexpr WanderTurn StepWander(uint16_t turnsLeft)
{
	if (turnsLeft == 0)
	{
		return {.setsOff = true, .turnsLeft = 0};
	}
	return {.setsOff = false, .turnsLeft = static_cast<uint16_t>(turnsLeft - 1)};
}

/// What a villager does when a script lets it go, after it leaves its flock
enum class ReleaseOutcome : uint8_t
{
	/// It stays as it is: it is in the physics or in its home
	Stays,
	/// It decides at once what to do in its town
	DecidesInTown,
	/// It has no town, so it starts to wander as a vagrant
	BecomesVagrant,
	/// It has no life, so it dies
	Dies,
};

/// The facts about a villager that the release rule reads
struct ReleaseFacts
{
	bool inPhysics {false};
	bool atHome {false};
	float life {0.0f};
	bool hasTown {false};
};

/// What a villager does when a script lets it go. A villager in the physics or in its home stays as it is. Other
/// villagers with life go back to their town, or wander when they have no town. Villagers with no life die.
[[nodiscard]] constexpr ReleaseOutcome ReleaseOutcomeOf(const ReleaseFacts& facts)
{
	if (facts.inPhysics || facts.atHome)
	{
		return ReleaseOutcome::Stays;
	}
	// A life that is not more than zero (or not a number) kills the villager
	if (!(facts.life > 0.0f))
	{
		return ReleaseOutcome::Dies;
	}
	return facts.hasTown ? ReleaseOutcome::DecidesInTown : ReleaseOutcome::BecomesVagrant;
}

} // namespace openblack::ecs::villager_script_rules
