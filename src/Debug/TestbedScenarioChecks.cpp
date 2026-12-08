/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TestbedScenarioChecks.h"

#include <algorithm>

#include <fmt/format.h>

namespace openblack::testbed_scenarios::checks
{

std::string_view Name(Verdict verdict)
{
	switch (verdict)
	{
	case Verdict::NoChecks:
		return "no checks";
	case Verdict::Waiting:
		return "waiting";
	case Verdict::Passed:
		return "passed";
	case Verdict::Failed:
		return "failed";
	}
	return "";
}

std::string_view Name(Quantity quantity)
{
	switch (quantity)
	{
	case Quantity::CreaturesAlive:
		return "creatures alive";
	case Quantity::ObjectsAlive:
		return "objects alive";
	case Quantity::Entities:
		return "things";
	case Quantity::CreatureEnergy:
		return "energy";
	case Quantity::CreatureThirst:
		return "thirst";
	case Quantity::CreatureExhaustion:
		return "exhaustion";
	case Quantity::CreaturePoo:
		return "poo";
	case Quantity::CreatureWarmth:
		return "warmth";
	case Quantity::CreatureSize:
		return "size";
	case Quantity::CreatureLife:
		return "life";
	case Quantity::CreatureDistance:
		return "distance to the point";
	case Quantity::CreatureMapPlaceLag:
		return "distance from the body to the map position";
	case Quantity::ObjectResource:
		return "food and wood held";
	case Quantity::ObjectDistance:
		return "distance of the object to the point";
	case Quantity::ObjectTemperature:
		return "temperature";
	case Quantity::ObjectLife:
		return "life of the object";
	case Quantity::FireNear:
		return "fire near the point";
	case Quantity::RewardChestsInATown:
		return "reward chests in a town";
	case Quantity::CreatureReaction:
		return "kind of reaction kept";
	case Quantity::HandShown:
		return "hand shown";
	case Quantity::RopeHeld:
		return "the hand holds the rope";
	case Quantity::TipBubbleGripped:
		return "the hand grips the tip bubble";
	case Quantity::TotemGripped:
		return "the hand grips a totem";
	case Quantity::ObjectPicked:
		return "the cursor picks the object";
	case Quantity::HandToolTipShown:
		return "the hand shows a tooltip";
	case Quantity::HandMiracle:
		return "the hand holds a miracle";
	case Quantity::PhysicalShields:
		return "the number of physical shields";
	case Quantity::CreatureInDuel:
		return "the creature fights its duel";
	case Quantity::CreatureFightHealth:
		return "the fight health of the creature";
	case Quantity::FootballMatchState:
		return "the state of the football match";
	case Quantity::CreatureDuels:
		return "duels started";
	case Quantity::HandMayTake:
		return "the hand may take the object";
	case Quantity::CreatureLessonsTold:
		return "lessons that the help told";
	case Quantity::FootprintsNear:
		return "footprints on the land near the point";
	case Quantity::ShieldSphereAt:
		return "a shield sphere around the point";
	case Quantity::SkirmishRules:
		return "the rules of a skirmish";
	case Quantity::GameDecided:
		return "the end of the game is decided";
	case Quantity::ProfileCreatureKnowsMiracle:
		return "the creature file of the profile knows the miracle";
	case Quantity::ScriptLocal:
		return "a local variable of a script";
	case Quantity::CreatureLeashed:
		return "the creature wears a leash";
	case Quantity::CreatureOutOfLeashArea:
		return "how far the creature is out of the area of its leash";
	case Quantity::TempleScriptHasDialogue:
		return "a script of the temple has the dialogue";
	case Quantity::FootballPlayersWaiting:
		return "football players that wait for the kick-off";
	case Quantity::FootballBallFromCentre:
		return "the distance from the football to the middle of the pitch";
	case Quantity::VillagerPregnant:
		return "the villager is a pregnant woman";
	case Quantity::CameraFromTemple:
		return "the distance from the point that the camera looks at to the temple of player one";
	case Quantity::VillagerAsleepAtHome:
		return "the villager sleeps in its home";
	case Quantity::ArtefactWorth:
		return "the worth of the artefact";
	case Quantity::ArtefactDancing:
		return "the dance of the artefact is under way";
	case Quantity::TownBeliefInPlayer:
		return "the belief of the town in the player";
	case Quantity::CreatureMindStill:
		return "the mind of the creature stands still";
	case Quantity::CreatureStoodStillOutsidePartnerPlan:
		return "the mind of the creature stood still and its plan was not about its partner";
	case Quantity::ArtefactsNear:
		return "the artefacts near the point";
	case Quantity::DomeBaseSpread:
		return "the spread of the heights over the land of the base of the dome's body";
	case Quantity::DomeBaseLandSpread:
		return "the spread of the heights of the land under the base of the dome's body";
	case Quantity::AnimalTopState:
		return "the main state of the animal";
	case Quantity::ObjectInPhysics:
		return "the object moves in the physics";
	case Quantity::ScaffoldYardPlace:
		return "the state of the yard place of the scaffold";
	case Quantity::TownCrecheHold:
		return "what the town holds as its crèche";
	case Quantity::TownGraveyardHold:
		return "what the town holds as its graveyard";
	case Quantity::TownCrecheWorks:
		return "the crèche of the town works";
	case Quantity::ObjectMapCells:
		return "the map cells of the object";
	}
	return "";
}

int ExitCodeOf(Verdict verdict)
{
	switch (verdict)
	{
	case Verdict::Passed:
		return 0;
	case Verdict::Failed:
		return 1;
	case Verdict::NoChecks:
	case Verdict::Waiting:
		break;
	}
	return 2;
}

std::optional<std::string> EndNote(Verdict verdict, uint32_t worldTurn)
{
	if (verdict != Verdict::Waiting)
	{
		return std::nullopt;
	}
	return fmt::format("the game ended at turn {} before the checks had a verdict: -n counts frames, not turns; "
	                   "give --sim-frame-ms 20 or --sim-until-turn for the same turns on each build",
	                   worldTurn);
}

bool Holds(const Check& check, double value)
{
	return (!check.atLeast.has_value() || value >= *check.atLeast) && (!check.atMost.has_value() || value <= *check.atMost);
}

namespace
{
std::string Limits(const Check& check)
{
	if (check.atLeast.has_value() && check.atMost.has_value())
	{
		return fmt::format("from {} to {}", *check.atLeast, *check.atMost);
	}
	if (check.atLeast.has_value())
	{
		return fmt::format("at least {}", *check.atLeast);
	}
	if (check.atMost.has_value())
	{
		return fmt::format("at most {}", *check.atMost);
	}
	return "any value";
}
} // namespace

std::string Describe(const Check& check, const Result& result)
{
	const std::string what = check.label.empty() ? std::string(Name(check.quantity)) : std::string(check.label);
	const std::string seen = result.observed.has_value() ? fmt::format("{:.3f}", *result.observed) : "no value";
	return fmt::format("{} {}: {} ({}) at turn {}", result.passed ? "pass" : "FAIL", what, seen, Limits(check), result.turn);
}

void Evaluator::Start(std::span<const Check> checks)
{
	_checks = checks;
	_results.assign(checks.size(), Result {});
	for (size_t i = 0; i < _results.size(); ++i)
	{
		_results[i].check = i;
	}
	_decided.assign(checks.size(), false);
}

void Clock::Start(uint32_t worldTurn)
{
	_startTurn = worldTurn;
	_lastTurn = worldTurn;
	_heldSeconds = 0.0;
}

void Clock::Advance(uint32_t worldTurn, bool templeHoldsWorld, float seconds)
{
	// A land that a command loads starts the world's turns again from 0. The count of the scenario continues from the
	// turns that went before. The count uses the wrap of unsigned numbers.
	if (worldTurn < _lastTurn)
	{
		_startTurn = worldTurn - (_lastTurn - _startTurn);
	}
	// A turn is a tenth of a second. Time counts only in a frame with no world turn, so that no time counts twice.
	if (templeHoldsWorld && worldTurn == _lastTurn && seconds > 0.0f)
	{
		_heldSeconds += seconds;
	}
	_lastTurn = worldTurn;
}

uint32_t Clock::Elapsed(uint32_t worldTurn) const
{
	// The small addition keeps a sum of frame times that is a hair under a whole turn from losing the turn
	return (worldTurn - _startTurn) + static_cast<uint32_t>(_heldSeconds * 10.0 + 1e-3);
}

void Evaluator::Update(uint32_t turnsSinceStart, const Probe& probe)
{
	for (size_t i = 0; i < _checks.size(); ++i)
	{
		const auto& check = _checks[i];
		if (_decided[i] || turnsSinceStart < check.afterTurns)
		{
			continue;
		}
		auto& result = _results[i];
		result.observed = probe ? probe(check) : std::nullopt;
		result.turn = turnsSinceStart;
		const bool holds = result.observed.has_value() && Holds(check, *result.observed);
		if (!check.byTurn.has_value())
		{
			result.passed = holds;
			_decided[i] = true;
			continue;
		}
		const bool lastRead = turnsSinceStart >= std::max(*check.byTurn, check.afterTurns);
		if (check.throughout)
		{
			// A read that does not hold decides the check. When each read held, the last turn decides it.
			result.passed = holds;
			_decided[i] = !holds || lastRead;
			continue;
		}
		if (holds)
		{
			result.passed = true;
			_decided[i] = true;
		}
		else if (lastRead)
		{
			result.passed = false;
			_decided[i] = true;
		}
	}
}

bool Evaluator::Done() const
{
	return std::ranges::all_of(_decided, [](bool decided) { return decided; });
}

Verdict Evaluator::GetVerdict() const
{
	if (_checks.empty())
	{
		return Verdict::NoChecks;
	}
	// One failure decides the verdict at once, though other checks still wait
	for (size_t i = 0; i < _results.size(); ++i)
	{
		if (_decided[i] && !_results[i].passed)
		{
			return Verdict::Failed;
		}
	}
	return Done() ? Verdict::Passed : Verdict::Waiting;
}

std::vector<std::string> Evaluator::Report(std::string_view scenario) const
{
	std::vector<std::string> lines;
	for (size_t i = 0; i < _checks.size(); ++i)
	{
		lines.push_back(
		    _decided[i] ? Describe(_checks[i], _results[i])
		                : fmt::format("waiting {}", _checks[i].label.empty() ? Name(_checks[i].quantity) : _checks[i].label));
	}
	lines.push_back(fmt::format("scenario {}: {}", scenario, Name(GetVerdict())));
	return lines;
}

Report MakeReport(const Evaluator& evaluator, std::string_view scenario)
{
	return {.scenario = std::string(scenario), .verdict = evaluator.GetVerdict(), .lines = evaluator.Report(scenario)};
}

} // namespace openblack::testbed_scenarios::checks
