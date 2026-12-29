/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CreatureHelpSystem.h"

#include <array>
#include <string>

#include <LHVM.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/TempleInteriorInterface.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Commands/PlayerCommands.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreaturePlanner.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureHelp.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ReportedCamera.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/DialogueControlSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "ScriptHeaders/ScriptStart.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace help = openblack::creature_help;
using creature_desires::Desire;

namespace
{
constexpr uint32_t k_TurnsPerSecond =
    static_cast<uint32_t>(std::chrono::milliseconds(std::chrono::seconds(1)) / TimeSystemInterface::k_TurnDuration);
/// The messages kept for the inspector
constexpr size_t k_ToldKept = 16;
uint32_t Turn()
{
	return Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
}

/// The help talks only of the local player's creature: their first, as everything about "the player's creature" does
bool IsPlayersCreature(entt::entity creature)
{
	if (!Locator::playerSystem::has_value())
	{
		return false;
	}
	const auto& players = Locator::playerSystem::value();
	return players.GetPrimaryCreature((Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer()
	                                                                    : PlayerNames::PLAYER_ONE)) == creature;
}

/// A script holds the dialogue, or has the cinema bars in
bool DialogueTaken()
{
	if (!Locator::dialogueControlSystem::has_value())
	{
		return false;
	}
	const auto owner =
	    Locator::cinematicDirectorSystem::has_value() ? Locator::cinematicDirectorSystem::value().GetWideScreenOwner() : 0u;
	return Locator::dialogueControlSystem::value().IsControlled(owner);
}

bool InsideTemple()
{
	return Locator::temple::has_value() && Locator::temple::value().Active();
}

bool InView(const ecs::Registry& registry, entt::entity creature)
{
	const auto* transform = registry.TryGet<const Transform>(creature);
	const auto* body = registry.TryGet<const Creature>(creature);
	if (transform == nullptr || body == nullptr)
	{
		return false;
	}
	// A camera of the creature's player looks at it: the camera that the player last reported, in a game alone too
	const auto camera = ecs::ReportedPlayerCamera(body->owner);
	return camera.has_value() && help::LooksAt(camera->origin, camera->focus, transform->position);
}

/// The name of the action of the current plan, or of the last plan when the creature has no plan now. Empty when the
/// creature has no mind.
std::string_view PlanAction(const CreatureMindState* mind)
{
	const auto* tables = Locator::creatureMindSystem::has_value() ? Locator::creatureMindSystem::value().GetTables() : nullptr;
	if (mind == nullptr || tables == nullptr)
	{
		return {};
	}
	const auto action = creature_planner::ActionInView(mind->planner);
	if (action >= tables->actions.size())
	{
		return {};
	}
	return tables->actions.at(action).name;
}

/// The help of the player is off, or its level is 0
bool PlayersHelpOff()
{
	return Locator::chlapi::has_value() && !Locator::chlapi::value().IsHelpSystemOn();
}

/// The creature does a forced plan to eat, and it has no leash on
bool HasQuietMeal(const ecs::Registry& registry, entt::entity creature, const CreatureMindState* mind)
{
	const auto* leash = registry.TryGet<const CreatureLeash>(creature);
	return mind != nullptr && mind->planForced && (leash == nullptr || !leash->worn.has_value()) &&
	       help::IsQuietMeal(PlanAction(mind));
}

/// The creature is the master of a tyke, and it shows anger
bool ScoldsTyke(const ecs::Registry& registry, entt::entity creature, const CreatureMindState* mind)
{
	if (!help::IsScold(PlanAction(mind)))
	{
		return false;
	}
	bool hasTyke = false;
	registry.Each<const TykeMaster>(
	    [creature, &hasTyke](const TykeMaster& link) { hasTyke = hasTyke || link.master == creature; });
	return hasTyke;
}

/// The plans that hold back the help: the action of the current plan, or of the last plan, is to die or to sleep. A
/// creature that lies knocked out has the plan to die.
bool OutOrAsleep(const ecs::Registry& registry, entt::entity creature)
{
	if (registry.AllOf<CreatureKnockedOut>(creature))
	{
		return true;
	}
	return help::PlanHoldsBackHelp(PlanAction(registry.TryGet<const CreatureMindState>(creature)));
}

const GCreatureInfo* SpeciesInfo(const ecs::Registry& registry, entt::entity creature)
{
	const auto* body = registry.TryGet<const Creature>(creature);
	if (body == nullptr || !Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	return LoadedCreatureRow(creature::InfoRow(body->species));
}

help::BodyThresholds ThresholdsOf(const GCreatureInfo* info)
{
	if (info == nullptr)
	{
		return {};
	}
	return {
	    .seconds = info->helpBodyProblemSeconds,
	    .lowEnergy = info->helpLowEnergy,
	    .veryLowEnergy = info->helpVeryLowEnergy,
	    .lowLife = info->helpLowLife,
	    .veryLowLife = info->helpVeryLowLife,
	    .tired = info->helpTired,
	    .veryTired = info->helpVeryTired,
	    .thirsty = info->helpThirsty,
	    .veryThirsty = info->helpVeryThirsty,
	};
}

std::optional<help::Body> BodyOf(const ecs::Registry& registry, entt::entity creature)
{
	const auto* needs = registry.TryGet<const CreatureNeeds>(creature);
	if (needs == nullptr || !needs->started)
	{
		return std::nullopt;
	}
	return help::Body {
	    .energy = needs->needs.energy,
	    .life = needs->needs.life,
	    .exhaustion = needs->needs.exhaustion,
	    .dehydration = needs->needs.dehydration,
	};
}

/// A miracle's own text of the creature having learnt it, or nearly
std::optional<uint32_t> MiracleText(help::Kind kind, uint32_t miracle)
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value();
	if (!magic::HasMagicType(info, static_cast<MagicType>(miracle)))
	{
		return std::nullopt;
	}
	const auto& effect = magic::GetMagicEffectInfo(info, static_cast<MagicType>(miracle));
	return static_cast<uint32_t>(kind == help::Kind::LessonMagicAction ? effect.creatureLearntEnum
	                                                                   : effect.creatureNearlyLearntEnum);
}

/// The help script that says a message's text, with the text's number as its argument
void Say(std::string_view script, uint32_t text)
{
	if (!Locator::vm::has_value())
	{
		return;
	}
	auto& vm = Locator::vm::value();
	vm.Pushf(static_cast<float>(text));
	vm.StartScript(std::string(script), script::start::StartableScripts());
}

bool NetworkGame()
{
	return Locator::time::has_value() && Locator::time::value().IsNetworkGame();
}

/// The player saw the newest action of the creature, because the help told what the creature wants. In a network game,
/// each computer tells only the help of its own player. Thus a command marks the mind on every computer at the same
/// turn. The game server has no player, so it sends no command.
void MarkNewestActionSeen(entt::entity creature, PlayerNames owner, CreatureMindState& mind)
{
	if (!mind.learnt.has_value() || mind.learnt->contexts.empty())
	{
		return;
	}
	auto& newest = mind.learnt->contexts.back();
	if (!NetworkGame())
	{
		newest.seen = true;
		return;
	}
	if (Locator::handSystem::has_value() && Locator::handSystem::value().IsOwnPlayer(owner) &&
	    Locator::playerCommandSystem::has_value())
	{
		Locator::playerCommandSystem::value().Submit(
		    player_commands::CreatureActionSeen {.creature = creature, .action = newest.action});
	}
}

help::Memory& MemoryOf(ecs::Registry& registry, entt::entity creature)
{
	if (auto* help = registry.TryGet<CreatureHelpMemory>(creature); help != nullptr)
	{
		return help->memory;
	}
	return registry.Assign<CreatureHelpMemory>(creature).memory;
}
} // namespace

void CreatureHelpSystem::SaveState(reflection::BinaryWriter& out) const
{
	// The creature's help is only for the creature of the player at this computer, and the switch is of this player's
	// options. Thus the whole section is a presentation part.
	out.BeginPresentation();
	reflection::Save(out, _helpOn);
	reflection::Save(out, _toldTurn);
	reflection::Save(out, _told);
	out.EndPresentation();
}

bool CreatureHelpSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _helpOn);
	reflection::Load(in, _toldTurn);
	reflection::Load(in, _told);
	return !in.Failed();
}

void CreatureHelpSystem::Raise(entt::entity creature, const help::Message& message)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(creature) || !registry.AllOf<Creature>(creature))
	{
		return;
	}
	const auto turn = Turn();
	auto& memory = MemoryOf(registry, creature);
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	const help::Situation situation {
	    .helpOn = _helpOn,
	    .insideTemple = InsideTemple(),
	    .playersHelpOff = _quiet.followsHelpLevel && PlayersHelpOff(),
	    .quietMeal = _quiet.followsPlan && HasQuietMeal(registry, creature, mind),
	    .scoldsTyke = _quiet.followsPlan && ScoldsTyke(registry, creature, mind),
	    .playersCreature = IsPlayersCreature(creature),
	    .stage = mind != nullptr ? mind->developmentPhase : help::k_HelpStage,
	    .outOrAsleep = OutOrAsleep(registry, creature),
	    .dialogueTaken = DialogueTaken(),
	    .handOnCreature = Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsLocked(creature),
	    .raisedThisTurn = _toldTurn == turn,
	    .scriptControlled = registry.AllOf<ScriptControlled>(creature),
	    .inDevelopmentScript = mind != nullptr && mind->inDevelopmentScript,
	    .inView = InView(registry, creature),
	};
	const auto toldLately = help::ToldLately(memory, message.kind, message.parameter, turn, k_TurnsPerSecond);
	switch (help::Decide(message, situation, toldLately))
	{
	case help::Outcome::Tell:
		help::MarkTold(memory, message.kind, message.parameter, turn);
		_toldTurn = turn;
		Tell(creature, message);
		break;
	case help::Outcome::Stack:
		help::Stack(memory, message, turn, k_TurnsPerSecond);
		break;
	case help::Outcome::Drop:
		break;
	}
}

void CreatureHelpSystem::Tell(entt::entity creature, const help::Message& message)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& info = help::Info(message.kind);
	std::optional<uint32_t> text;
	// The message counts as told, but it has no text, and it does not mark the mind
	const auto telling = help::SaysNothing(message.kind, message.parameter, _quiet) ? help::Telling::Nothing : info.telling;
	switch (telling)
	{
	case help::Telling::Nothing:
	case help::Telling::Unsaid:
		break;
	case help::Telling::StageScript:
	{
		const auto land = static_cast<uint32_t>(registry.Context().mapScriptGlobals.landNumber);
		// The lesson scripts do not start in a network game. Thus the mind, which is the same on every computer, stays as
		// it is.
		if (const auto script = help::StageScript(message.kind, land);
		    script.has_value() && Locator::vm::has_value() && !NetworkGame())
		{
			Locator::vm::value().StartScript(std::string(*script), script::start::StartableScripts());
			if (auto* mind = registry.TryGet<CreatureMindState>(creature); mind != nullptr)
			{
				mind->inDevelopmentScript = true;
			}
		}
		break;
	}
	case help::Telling::PointAtCreature:
	case help::Telling::JustText:
	{
		const bool miracle =
		    message.kind == help::Kind::LessonMagicAction || message.kind == help::Kind::NearlyLearntMagicAction;
		text = help::Text(message.kind, message.parameter,
		                  miracle ? MiracleText(message.kind, message.parameter) : std::nullopt, _numbers);
		if (text.has_value())
		{
			Say(telling == help::Telling::PointAtCreature ? "HelpForCreaturePointAtCreature" : "HelpForCreatureJustText",
			    *text);
		}
		// The help about what the creature wants or why it acts also marks its mind
		const auto marks = help::MarksOfTelling(message.kind, NetworkGame());
		if (auto* mind = registry.TryGet<CreatureMindState>(creature); mind != nullptr)
		{
			if (marks.newestSeen)
			{
				MarkNewestActionSeen(creature, registry.Get<const Creature>(creature).owner, *mind);
			}
			mind->showingDesire = mind->showingDesire || marks.showsDesire;
		}
		break;
	}
	}
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Creature help: kind {} parameter {} text {}", static_cast<int>(message.kind),
	                    message.parameter, text.value_or(0));
	_told.push_back({.creature = creature, .kind = message.kind, .parameter = message.parameter, .text = text, .turn = Turn()});
	if (_told.size() > k_ToldKept)
	{
		_told.erase(_told.begin());
	}
}

void CreatureHelpSystem::ProcessTurn()
{
	if (!Locator::playerSystem::has_value() || !Locator::entitiesRegistry::has_value())
	{
		return;
	}
	const auto& players = Locator::playerSystem::value();
	const auto creature = players.GetPrimaryCreature(
	    (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE));
	if (creature.has_value() && Locator::entitiesRegistry::value().Valid(*creature))
	{
		UpdateCreature(*creature);
	}
}

void CreatureHelpSystem::CreatureTurn(entt::entity creature)
{
	if (!Locator::playerSystem::has_value() || !Locator::entitiesRegistry::has_value())
	{
		return;
	}
	// The help tells of the primary creature of the player at this machine
	const auto& players = Locator::playerSystem::value();
	if (players.GetPrimaryCreature((Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer()
	                                                                 : PlayerNames::PLAYER_ONE)) == creature &&
	    Locator::entitiesRegistry::value().Valid(creature))
	{
		UpdateCreature(creature);
	}
}

void CreatureHelpSystem::UpdateCreature(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* mind = registry.TryGet<CreatureMindState>(creature);
	// A creature a script controls thinks nothing of its own, help included
	if (mind == nullptr || !mind->desires.has_value() || registry.AllOf<ScriptControlled>(creature))
	{
		return;
	}
	const auto turn = Turn();

	// While a hand holds the creature, its turn does not raise the waiting messages and does not watch it for help.
	// The lock stays after the release until the creature is still. Thus the lesson of a stroke waits for the end of
	// the lock.
	const bool held = Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsLocked(creature);

	// The first waiting message is raised again. Whatever becomes of it, it is done waiting.
	if (const auto waiting = help::WaitingToRaise(MemoryOf(registry, creature), held, DialogueTaken()); waiting.has_value())
	{
		const auto entry = MemoryOf(registry, creature).entries.at(static_cast<size_t>(waiting->kind)).at(waiting->index);
		Raise(creature,
		      {.kind = waiting->kind, .parameter = entry.parameter, .thing = entry.thing, .position = entry.position});
		help::Settle(MemoryOf(registry, creature), *waiting, turn);
	}

	const auto watch = [&]() {
		const auto* info = SpeciesInfo(registry, creature);
		auto& memory = MemoryOf(registry, creature);
		// A problem with its body, at most every two minutes
		if (const auto body = BodyOf(registry, creature); body.has_value())
		{
			const auto since = help::WholeSeconds(turn, memory.physicalProblemTurn, k_TurnsPerSecond);
			if (const auto problem = help::BodyProblemNow(*body, ThresholdsOf(info), since); problem.has_value())
			{
				Raise(creature, {.kind = help::Kind::PhysicalProblem, .parameter = static_cast<uint32_t>(*problem)});
				MemoryOf(registry, creature).physicalProblemTurn = turn;
				return;
			}
		}
		// The hand kept over it, it is told what the creature wants and why
		const auto& desires = *mind->desires;
		const auto telling = mind->planner.current.has_value()
		                         ? help::TellingOfHandOver(mind->planner.current->desire, mind->planForced, _quiet)
		                         : help::HandOverTelling::Skip;
		if (memory.handOver >= help::k_HandOverToTell && telling != help::HandOverTelling::Skip && !DialogueTaken())
		{
			const auto desire = mind->planner.current->desire;
			const auto& state = desires[desire];
			const auto source = creature_learning::DominantSource(state);
			const auto type = source.has_value() ? state.sources.at(*source).type : creature_learning::k_NoTellingSource;
			if (type != creature_learning::k_NoTellingSource && telling == help::HandOverTelling::Tell)
			{
				Raise(creature, {.kind = help::Kind::CurrentDesire, .parameter = static_cast<uint32_t>(desire)});
			}
			return;
		}
		// A prompt on how to look after it, at most every two minutes
		std::array<float, creature_desires::k_DesireCount> values {};
		std::array<bool, creature_desires::k_DesireCount> active {};
		for (size_t i = 0; i < creature_desires::k_DesireCount; ++i)
		{
			values.at(i) = desires.desires.at(i).value;
			active.at(i) = desires.IsActivated(i);
		}
		const auto dominant = static_cast<Desire>(help::DominantDesire(values, active));
		const auto applies = help::TutorialApplies({
		    .stage = mind->developmentPhase,
		    .wantsToBuildHome = dominant == Desire::BuildHome,
		    .wantsWater = dominant == Desire::Water,
		    .wantsToPoo = dominant == Desire::Poo,
		    .carrying = Locator::creatureObjectActionSystem::has_value() &&
		                Locator::creatureObjectActionSystem::value().GetCarried(creature).has_value(),
		});
		const auto seconds = info != nullptr ? info->helpTutorialSeconds : help::BodyThresholds {}.seconds;
		if (const auto prompt = help::TutorialNow(memory, applies, turn, k_TurnsPerSecond, seconds); prompt.has_value())
		{
			Raise(creature, {.kind = help::Kind::Tutorial, .parameter = static_cast<uint32_t>(*prompt)});
			auto& after = MemoryOf(registry, creature);
			after.tutorialTurn = turn;
			after.tutorialToldTurn.at(*prompt) = turn;
		}
	};
	if (!held)
	{
		watch();
	}

	// The help counts how steadily the hand of the creature's player stays over it. Only that hand counts. The turn knows
	// the thing under the cursor from the last pick of that player, so the count is the same on every computer.
	const auto* body = registry.TryGet<const Creature>(creature);
	const bool over = Locator::handSystem::has_value() && body != nullptr &&
	                  Locator::handSystem::value().GetReportedPickOf(body->owner) == creature;
	auto& memory = MemoryOf(registry, creature);
	memory.handOver = help::NextHandOver(memory.handOver, over);
}

void CreatureHelpSystem::PromptKnown(entt::entity creature, help::Prompt prompt)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (registry.Valid(creature))
	{
		MemoryOf(registry, creature).tutorialDone.at(static_cast<size_t>(prompt)) = true;
	}
}

void CreatureHelpSystem::Fainting(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(creature))
	{
		return;
	}
	if (const auto body = BodyOf(registry, creature); body.has_value())
	{
		if (const auto problem = help::FaintingProblem(*body); problem.has_value())
		{
			Raise(creature, {.kind = help::Kind::PhysicalProblem, .parameter = static_cast<uint32_t>(*problem)});
		}
	}
	// The game also says it was knocked out, but only once it lies dying, which holds that message back: never heard
	// For the same reason, the game also stops its message that the creature goes home: nobody hears it
}
