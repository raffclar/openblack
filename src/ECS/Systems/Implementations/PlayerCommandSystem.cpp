/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "PlayerCommandSystem.h"

#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <spdlog/spdlog.h>

#include "Commands/CommandOwnerRules.h"
#include "Common/DebugActRuns.h"
#include "Common/DebugActs.h"
#include "Common/DebugCheats.h"
#include "Common/DebugMagicWeatherActRuns.h"
#include "Common/DebugMagicWeatherActs.h"
#include "Common/DebugThingActRuns.h"
#include "Creature/ClanCreatureOrder.h"
#include "Creature/CreatureFileLoad.h"
#include "Creature/CreatureHandRules.h"
#include "Creature/CreatureLearning.h"
#include "Creature/LeashReport.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/LeftGame.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/ObserverInterfaces.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/CreatureFromFile.h"
#include "ECS/LeaverHand.h"
#include "ECS/ObserverInterfaceRules.h"
#include "ECS/PlayerRelations.h"
#include "ECS/ProfileAlignment.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/DebugCheatSystemInterface.h"
#include "ECS/Systems/EditorSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/GameEndSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MusicMoodSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PuzzleGameSystemInterface.h"
#include "ECS/Systems/PuzzleTotemSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "Editor/EditorCreatureActs.h"
#include "Editor/EditorCreatureEdits.h"
#include "Editor/EditorLandEdits.h"
#include "Editor/EditorMindLoads.h"
#include "Editor/EditorNetworkEdits.h"
#include "Editor/EditorScriptActs.h"
#include "Hand/HandSendWait.h"
#include "Input/LocalPlayer.h"
#include "Locator.h"
#include "Story/StoryLandSkip.h"

using namespace openblack::ecs::systems;
using namespace openblack::player_commands;

namespace
{
/// The help and the saves of this computer are for the god of this computer only. In a network game, this is the god
/// of the slot of this computer. The game server has no such god.
bool PlayerOfThisComputer(openblack::PlayerNames player)
{
	return openblack::input::IsLocalPlayer(
	    openblack::Locator::handSystem::has_value() ? &openblack::Locator::handSystem::value() : nullptr, player);
}

/// The words of the leash report for a command that can change the leash of the player's creature, or none for
/// another command
std::optional<std::string_view> LeashCommandWords(const Action& action)
{
	return std::visit(
	    [](const auto& command) -> std::optional<std::string_view> {
		    using Kind = std::decay_t<decltype(command)>;
		    if constexpr (std::is_same_v<Kind, LeashKey>)
		    {
			    switch (command.key)
			    {
			    case openblack::creature_leash::LeashKey::Leash:
				    return "presses the leash key";
			    case openblack::creature_leash::LeashKey::PreviousLeash:
				    return "presses the previous leash key";
			    case openblack::creature_leash::LeashKey::NextLeash:
				    return "presses the next leash key";
			    }
			    return "presses a leash key";
		    }
		    else if constexpr (std::is_same_v<Kind, LeashTap>)
		    {
			    return "taps a creature";
		    }
		    else if constexpr (std::is_same_v<Kind, LeashOrder>)
		    {
			    return "gives a leash order";
		    }
		    else if constexpr (std::is_same_v<Kind, LeashPostTap>)
		    {
			    return "taps a leash post";
		    }
		    else if constexpr (std::is_same_v<Kind, LeashPick>)
		    {
			    return "picks a leash";
		    }
		    else if constexpr (std::is_same_v<Kind, HandShakeOff>)
		    {
			    return "shakes the hand";
		    }
		    else if constexpr (std::is_same_v<Kind, IconChargeStop>)
		    {
			    return "stops the charge of an icon";
		    }
		    else if constexpr (std::is_same_v<Kind, TempleLeashOff>)
		    {
			    return "goes into the temple";
		    }
		    else if constexpr (std::is_same_v<Kind, LeashLength>)
		    {
			    return "lets go of the rope";
		    }
		    else
		    {
			    return std::nullopt;
		    }
	    },
	    action);
}

/// Write the leash of the player's creature after a leash command to the log. Each computer writes the same line for
/// the same command, so that a network check can compare the leash on the server and on each client.
void LogLeashCommand(openblack::PlayerNames player, std::string_view words, uint32_t turn)
{
	const auto logger = spdlog::get("game");
	if (logger == nullptr || !openblack::Locator::leashSystem::has_value())
	{
		return;
	}
	openblack::creature_leash::CommandReport report {
	    .player = static_cast<uint32_t>(player),
	    .command = words,
	    .turn = turn,
	};
	if (const auto creature = openblack::Locator::leashSystem::value().PlayersCreature(player); creature.has_value())
	{
		report.creature = entt::to_integral(*creature);
		const auto* leashes =
		    openblack::Locator::entitiesRegistry::value().TryGet<const openblack::ecs::components::CreatureLeash>(*creature);
		if (leashes != nullptr && leashes->worn.has_value())
		{
			const auto& worn = *leashes->worn;
			report.worn = openblack::creature_leash::WornReport {
			    .type = worn.type,
			    .holder = static_cast<uint32_t>(worn.holder),
			    .tiedTo = worn.tiedTo.has_value() ? std::optional(entt::to_integral(*worn.tiedTo)) : std::nullopt,
			};
		}
	}
	SPDLOG_LOGGER_INFO(logger, "{}", openblack::creature_leash::ReportLine(report));
}

/// Whether the hand of the player can hold the creature, so that the feedback of the player's release comes to it
[[nodiscard]] bool FeelsHand(const openblack::ecs::Registry& registry, openblack::PlayerNames player, entt::entity creature)
{
	const auto* body = registry.TryGet<const openblack::ecs::components::Creature>(creature);
	if (body == nullptr)
	{
		return false;
	}
	const bool allied =
	    body->owner != openblack::PlayerNames::NEUTRAL && openblack::Locator::playerSystem::has_value() &&
	    openblack::player_relations::IsAlly(openblack::Locator::playerSystem::value().AllyStrength(body->owner, player));
	return openblack::creature_hand::FeelsHandOf(body->owner, player, allied);
}

/// Write a command that the turn refuses to the log: the hand of a real player does not act on the thing
void LogRefused(openblack::PlayerNames player, std::string_view command, entt::entity thing, std::string_view why)
{
	if (const auto logger = spdlog::get("game"); logger != nullptr)
	{
		SPDLOG_LOGGER_WARN(logger, "The turn refuses the {} of player {} on thing {}: {}", command, static_cast<int>(player),
		                   entt::to_integral(thing), why);
	}
}

/// The player saw an action of the creature. Only the player of the creature can say this.
void MarkCreatureActionSeen(openblack::ecs::Registry& registry, openblack::PlayerNames player, const CreatureActionSeen& seen)
{
	// The creature can go from the world before the turn of the command
	if (!registry.Valid(seen.creature))
	{
		return;
	}
	const auto* body = registry.TryGet<const openblack::ecs::components::Creature>(seen.creature);
	auto* mind = registry.TryGet<openblack::ecs::components::CreatureMindState>(seen.creature);
	if (body != nullptr && body->owner == player && mind != nullptr && mind->learnt.has_value())
	{
		openblack::creature_learning::MarkSeenAsTold(mind->learnt->contexts, seen.action);
	}
}

/// Whether the hand of the player may take hold of the totem or set the share of its town: only a totem of a town of the
/// player
[[nodiscard]] bool MayUseTotem(openblack::PlayerNames player, entt::entity totem)
{
	const auto owner = openblack::Locator::villageTotemSystem::has_value()
	                       ? openblack::Locator::villageTotemSystem::value().TownOwnerOf(totem)
	                       : std::nullopt;
	return openblack::player_commands::owner_rules::MayUseTotem(owner, player);
}

/// The observers of the god of the observers, on the player of the god. The world adds them to the player at the first
/// command that needs them. None when the world has no player of the god.
openblack::ecs::components::ObserverInterfaces* ObserversOf(openblack::PlayerNames god)
{
	if (!openblack::Locator::playerSystem::has_value())
	{
		return nullptr;
	}
	const auto player = openblack::Locator::playerSystem::value().FindPlayer(god);
	if (!player.has_value())
	{
		return nullptr;
	}
	auto& registry = openblack::Locator::entitiesRegistry::value();
	if (auto* observers = registry.TryGet<openblack::ecs::components::ObserverInterfaces>(*player); observers != nullptr)
	{
		return observers;
	}
	return &registry.Assign<openblack::ecs::components::ObserverInterfaces>(*player);
}

/// Give the editor of this computer the answer to a request of its own command: the thing that the command made or
/// changed, or none. The answer changes nothing of the synced world.
void AnswerEditor(openblack::PlayerNames player, uint8_t observer, uint16_t request, entt::entity entity)
{
	using namespace openblack;
	if (request == 0 || !Locator::editorSystem::has_value() ||
	    !editor::HistoryTakesAnswer(editor::SentByThisComputer(player, observer)))
	{
		return;
	}
	Locator::editorSystem::value().AnswerRequest(request, entity);
}

/// Do an edit of the editor at the turn. The game server takes the edits only from a player with the editor claim.
void RunEditorEdit(openblack::PlayerNames player, uint8_t observer, const EditorEdit& edit, uint32_t turn)
{
	const auto thing = openblack::editor::ApplyEdit(edit);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} an edit of kind {} on thing {}", turn,
		                   static_cast<int>(player), thing.has_value() ? "does" : "cannot do", static_cast<int>(edit.kind),
		                   static_cast<uint32_t>(entt::to_integral(thing.value_or(edit.object))));
	}
	AnswerEditor(player, observer, edit.request, thing.value_or(entt::null));
}

/// Make a thing again from all that the editor kept of it, at the turn. The game server takes it only from a player with
/// the editor claim.
void RunEditorRemake(openblack::PlayerNames player, uint8_t observer, const EditorRemake& remake, uint32_t turn)
{
	const auto refusal = openblack::editor::RemakeRefusal(remake);
	const auto thing = refusal.has_value() ? entt::entity {entt::null} : openblack::editor::ApplyRemake(remake);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} a thing of kind {} and type {} again: {}", turn,
		                   static_cast<int>(player), thing != entt::null ? "makes" : "cannot make",
		                   static_cast<int>(remake.placeKind), remake.placeType,
		                   thing != entt::null ? fmt::format("thing {}", entt::to_integral(thing))
		                                       : std::string(refusal.value_or("the world refused it")));
	}
	AnswerEditor(player, observer, remake.request, thing);
}

/// Do an edit of a creature by the editor at the turn. The game server takes the edits only from a player with the editor
/// claim.
void RunEditorCreatureEdit(openblack::PlayerNames player, const EditorCreatureEdit& edit, uint32_t turn)
{
	if (!openblack::Locator::entitiesRegistry::has_value())
	{
		return;
	}
	const bool done = openblack::editor::ApplyCreatureEdit(openblack::Locator::entitiesRegistry::value(), edit);
	if (auto logger = spdlog::get("game"))
	{
		const auto value = openblack::creature_edit_values::ValueFrom(edit.value);
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} the {} of creature {}", turn, static_cast<int>(player),
		                   done ? "sets" : "cannot set",
		                   value.has_value() ? openblack::creature_edit_values::NameOf(*value) : "unknown value",
		                   static_cast<uint32_t>(entt::to_integral(edit.creature)));
	}
}

/// Do an act of the creature tools of the editor at the turn. The game server takes the acts only from a player with the
/// editor claim.
void RunEditorCreatureAct(openblack::PlayerNames player, const EditorCreatureAct& act, uint32_t turn)
{
	if (!openblack::Locator::entitiesRegistry::has_value())
	{
		return;
	}
	const auto result = openblack::editor::ApplyCreatureAct(openblack::Locator::entitiesRegistry::value(), act);
	if (auto logger = spdlog::get("game"))
	{
		const auto kind = openblack::creature_edit_acts::ActFrom(act.act);
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} the act {} on creature {}", turn,
		                   static_cast<int>(player), result.done ? "does" : "cannot do",
		                   kind.has_value() ? openblack::creature_edit_acts::NameOf(*kind) : "unknown act",
		                   static_cast<uint32_t>(entt::to_integral(act.creature)));
	}
}

/// Do an edit of a villager by the editor at the turn. The game server takes the edits only from a player with the editor
/// claim.
void RunEditorVillagerEdit(openblack::PlayerNames player, const EditorVillagerEdit& edit, uint32_t turn)
{
	if (!openblack::Locator::entitiesRegistry::has_value())
	{
		return;
	}
	const auto* actions =
	    openblack::Locator::livingActionSystem::has_value() ? &openblack::Locator::livingActionSystem::value() : nullptr;
	const bool done = openblack::editor::ApplyVillagerEdit(openblack::Locator::entitiesRegistry::value(), actions, edit);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} the field {} of villager {}", turn,
		                   static_cast<int>(player), done ? "sets" : "cannot set", static_cast<int>(edit.field),
		                   static_cast<uint32_t>(entt::to_integral(edit.villager)));
	}
}

/// Make a new creature of the creature tools of the editor at the turn. The game server takes the new creatures only from a
/// player with the editor claim.
void RunEditorCreatureSpawn(openblack::PlayerNames player, uint8_t observer, const EditorCreatureSpawn& spawn, uint32_t turn)
{
	const auto refusal = openblack::editor::CreatureSpawnRefusal(spawn);
	const auto creature = refusal.has_value() ? entt::entity {entt::null} : openblack::editor::ApplyCreatureSpawn(spawn);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} a creature of species {} for player {}: {}", turn,
		                   static_cast<int>(player), creature != entt::null ? "makes" : "cannot make",
		                   static_cast<int>(spawn.species), static_cast<int>(spawn.owner),
		                   creature != entt::null ? fmt::format("thing {}", entt::to_integral(creature))
		                                          : std::string(refusal.value_or("the world refused it")));
	}
	AnswerEditor(player, observer, spawn.request, creature);
}

/// Do a stroke of the land brush of the editor at the turn. The game server takes the strokes only from a player with the
/// editor claim.
void RunEditorLandStroke(openblack::PlayerNames player, const EditorLandStroke& stroke, uint32_t turn)
{
	const auto changed = openblack::editor::land_edits::RunLandStroke(stroke);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} a stroke of mode {} at ({}, {}): {} corners", turn,
		                   static_cast<int>(player), changed.has_value() ? "does" : "cannot do", static_cast<int>(stroke.mode),
		                   stroke.centre.x, stroke.centre.y, changed.value_or(0));
	}
}

/// Make a footpath or a stream of the editor at the turn. The game server takes the paths only from a player with the
/// editor claim.
void RunEditorPath(openblack::PlayerNames player, const EditorPath& path, uint32_t turn)
{
	const auto made = openblack::editor::land_edits::RunPath(path);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(
		    logger, "Turn {}: the editor of player {} {} a path of kind {} with {} points: {}", turn, static_cast<int>(player),
		    made.has_value() ? "makes" : "cannot make", static_cast<int>(path.kind), path.points.size(),
		    made.has_value() ? fmt::format("thing {}, {} links", entt::to_integral(made->entity), made->links)
		                     : std::string(openblack::editor::land_edits::PathRefusal(path).value_or("the world refused it")));
	}
}

/// Load a mind file of the editor into a creature, or into a new creature, at the turn. The game server takes the loads only
/// from a player with the editor claim, and sends the file to each computer before the turn.
void RunEditorMindLoad(openblack::PlayerNames player, const EditorMindLoad& load, uint32_t turn,
                       const TurnCommandSourceInterface* source)
{
	const auto file = source != nullptr ? source->EditorMindFile(load.file) : std::span<const uint8_t> {};
	const auto result = openblack::editor::mind_loads::RunMindLoad(load, file);
	if (auto logger = spdlog::get("game"))
	{
		const bool spawn = load.use == EditorMindLoad::Use::Spawn;
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} the mind file {:016x} {}: {}", turn,
		                   static_cast<int>(player), result.creature != entt::null ? "loads" : "cannot load", load.file,
		                   spawn ? "into a new creature" : "into a creature",
		                   result.creature != entt::null ? fmt::format("thing {}", entt::to_integral(result.creature))
		                                                 : std::string(result.refusal));
	}
}

/// Keep the result of an act of the editor of this computer, so that the Scripts tab shows it
void KeepEditorScriptReport(openblack::PlayerNames player, uint8_t observer, openblack::editor::script_acts::ActReport report)
{
	if (!openblack::Locator::editorSystem::has_value() || !openblack::editor::SentByThisComputer(player, observer))
	{
		return;
	}
	openblack::editor::script_acts::Keep(openblack::Locator::editorSystem::value().GetScriptActReports(), std::move(report));
}

/// Do an act of the Scripts tab of the editor on the script machine at the turn. The game server takes the acts only from a
/// player with the editor claim.
void RunEditorScript(openblack::PlayerNames player, uint8_t observer, const EditorScript& script, uint32_t turn)
{
	const auto result = openblack::editor::script_acts::RunScriptAct(script);
	KeepEditorScriptReport(player, observer, openblack::editor::script_acts::ReportOf(script, result, turn));
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} {} {} (address {}, index {}): {}", turn,
		                   static_cast<int>(player), result.done ? "does" : "cannot do",
		                   openblack::editor::script_acts::NameOf(script.act), script.id, script.address, script.index,
		                   result.done ? (result.task != 0 ? fmt::format("task {}", result.task) : std::string("done"))
		                               : std::string(result.refusal));
	}
}

/// Do an act of the Land script tab of the editor at the turn. The game server takes the acts only from a player with the
/// editor claim, and sends the text of an open to each computer before the turn.
void RunEditorLandScript(openblack::PlayerNames player, const EditorLandScript& script, uint32_t turn,
                         const TurnCommandSourceInterface* source)
{
	const auto file = source != nullptr && script.act == EditorLandScript::Act::Open
	                      ? source->EditorScriptFile(
	                            static_cast<uint8_t>(openblack::game_socket::EditorScriptFile::Kind::LandScript), script.file)
	                      : std::span<const uint8_t> {};
	const auto result = openblack::editor::script_acts::RunLandScript(script, file);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} the land script act {} (command {}): {}", turn,
		                   static_cast<int>(player), result.done ? "does" : "cannot do",
		                   openblack::editor::script_acts::NameOf(script.act), script.command,
		                   result.done ? fmt::format("{} commands", result.commands) : std::string(result.refusal));
	}
}

/// Change the program of the script machine at the turn. The game server takes the changes only from a player with the
/// editor claim, and sends the file to each computer before the turn.
void RunEditorScriptProgram(openblack::PlayerNames player, uint8_t observer, const EditorScriptProgram& program, uint32_t turn,
                            const TurnCommandSourceInterface* source)
{
	const auto kind = openblack::editor::script_acts::FileKindOf(program);
	const auto file = source != nullptr && kind.has_value()
	                      ? source->EditorScriptFile(static_cast<uint8_t>(*kind), program.file)
	                      : std::span<const uint8_t> {};
	const auto result = openblack::editor::script_acts::RunProgram(program, file);
	KeepEditorScriptReport(player, observer, openblack::editor::script_acts::ReportOf(program, result, turn));
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the editor of player {} {} {} with the file {:016x} (script {}): {}", turn,
		                   static_cast<int>(player), result.done ? "does" : "cannot do",
		                   openblack::editor::script_acts::NameOf(program.use), program.file, program.script,
		                   result.done ? std::string("done") : result.refusal);
	}
}

/// Turn a debug cheat of the player on or off at the turn. The game server takes the cheats only from a player with the editor
/// claim.
void RunDebugCheat(openblack::PlayerNames player, const DebugCheat& command, uint32_t turn)
{
	const auto cheat = openblack::debug_cheats::CheatFrom(command.cheat);
	if (!cheat.has_value() || !openblack::Locator::debugCheatSystem::has_value())
	{
		return;
	}
	const bool changed = openblack::Locator::debugCheatSystem::value().Set(player, *cheat, command.on);
	if (auto logger = spdlog::get("game"); logger != nullptr && changed)
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debug cheat {} of player {} is {}", turn,
		                   openblack::debug_cheats::NameOf(*cheat), static_cast<int>(player), command.on ? "on" : "off");
	}
}

/// Skip to a land of the story at the turn, as the debug cheat of the editor asks. Only a game of the story on this
/// computer alone does it. The game server refuses the command in every network game.
void RunDebugLandSkip(openblack::PlayerNames player, const DebugLandSkip& command, uint32_t turn)
{
	if (!openblack::Locator::entitiesRegistry::has_value() || !openblack::Locator::landSystem::has_value())
	{
		return;
	}
	const auto& context = openblack::Locator::entitiesRegistry::value().Context();
	const openblack::story_land_skip::GameFacts game {
	    .networkGame = openblack::Locator::time::has_value() && openblack::Locator::time::value().IsNetworkGame(),
	    .skirmish = context.skirmish,
	    .landNumber = context.mapScriptGlobals.landNumber,
	};
	const bool done = openblack::story_land_skip::WorldDoes(game, command.land) &&
	                  openblack::Locator::landSystem::value().StartStoryAtLand(command.land);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debug cheat of player {} {} from land {} to land {} of the story", turn,
		                   static_cast<int>(player), done ? "skips" : "cannot skip", game.landNumber,
		                   static_cast<int>(command.land));
	}
}

/// Do an act of the Advisors debug window at the turn. The game server takes the acts only from a player with the debugger
/// claim. A computer with no advisors, such as the game server, does nothing, but its log line is the same as on the other
/// computers.
void RunDebugAdvisor(openblack::PlayerNames player, const DebugAdvisor& act, uint32_t turn)
{
	const auto refusal = openblack::debug_acts::AdvisorActRefusal(act);
	if (!refusal.has_value())
	{
		std::ignore = openblack::debug_acts::RunAdvisorAct(act);
	}
	const bool done = !refusal.has_value();
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the act {} of advisor {}{}", turn,
		                   static_cast<int>(player), done ? "does" : "cannot do", openblack::debug_acts::NameOf(act.act),
		                   static_cast<int>(act.advisor), refusal.has_value() ? fmt::format(": {}", *refusal) : std::string());
	}
}

/// Do a change of the debug menus of the world at the turn. The game server takes the changes only from a player with the
/// debugger claim.
void RunDebugWorld(openblack::PlayerNames player, const DebugWorld& act, uint32_t turn)
{
	const auto refusal = openblack::debug_acts::WorldActRefusal(act);
	const bool done = !refusal.has_value() && openblack::debug_acts::RunWorldAct(act);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the change {} ({}, {}, {}){}", turn,
		                   static_cast<int>(player), done ? "does" : "cannot do", openblack::debug_acts::NameOf(act.act),
		                   static_cast<int>(act.player), static_cast<int>(act.index), act.value,
		                   refusal.has_value() ? fmt::format(": {}", *refusal) : std::string());
	}
}

/// Run a line of land script commands of the debug Console at the turn. The game server takes the lines only from a player
/// with the debugger claim.
void RunDebugConsoleLine(openblack::PlayerNames player, const DebugConsoleLine& line, uint32_t turn)
{
	const auto error = openblack::debug_acts::RunConsoleLine(line);
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the console line \"{}\"{}", turn,
		                   static_cast<int>(player), error.has_value() ? "cannot run" : "runs", line.text,
		                   error.has_value() ? fmt::format(": {}", *error) : std::string());
	}
}

/// Log a debug act at the turn. Each computer writes the same line, so that a check can compare the logs.
void LogDebugAct(openblack::PlayerNames player, std::string_view window, std::string_view act, std::string_view values,
                 std::optional<std::string_view> refusal, uint32_t turn)
{
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the {} act {} ({}){}", turn, static_cast<int>(player),
		                   refusal.has_value() ? "cannot do" : "does", window, act, values,
		                   refusal.has_value() ? fmt::format(": {}", *refusal) : std::string());
	}
}

/// Do an act of the Magic debug window at the turn, for the player of the command. The game server takes the acts only
/// from a player with the debugger claim.
void RunDebugMagic(openblack::PlayerNames player, const DebugMagic& act, uint32_t turn)
{
	const auto refusal = openblack::debug_acts::RunMagicAct(player, act);
	LogDebugAct(player, "Magic", openblack::debug_acts::NameOf(act.act),
	            fmt::format("miracle {}, at {:.2f} {:.2f} {:.2f}, creature {}, value {}, {}", static_cast<int>(act.magic),
	                        act.position.x, act.position.y, act.position.z, entt::to_integral(act.creature), act.value,
	                        act.on ? "on" : "off"),
	            refusal, turn);
}

/// Do an act of the town miracles of the Magic debug window at the turn
void RunDebugTownMiracle(openblack::PlayerNames player, const DebugTownMiracle& act, uint32_t turn)
{
	const auto outcome = openblack::debug_acts::RunTownMiracle(act);
	std::string changed;
	for (const auto type : outcome.changed)
	{
		changed += fmt::format("{}{}", changed.empty() ? "" : " ", static_cast<int>(type));
	}
	LogDebugAct(player, "Magic", act.give ? "town_give" : "town_take",
	            fmt::format("town {}, miracle {}, changed [{}]{}", act.town, static_cast<int>(act.magic), changed,
	                        outcome.siteIsNew ? ", new worship site" : ""),
	            outcome.error.empty() ? std::nullopt : std::optional<std::string_view>(outcome.error), turn);
}

/// Do an act of the Weather debug window at the turn
void RunDebugWeather(openblack::PlayerNames player, const DebugWeather& act, uint32_t turn)
{
	const auto refusal = openblack::debug_acts::RunWeatherAct(act);
	LogDebugAct(player, "Weather", openblack::debug_acts::NameOf(act.act),
	            fmt::format("rain {}, snow {}, cloud {}, storm {}, {}", static_cast<int>(act.rain), static_cast<int>(act.snow),
	                        static_cast<int>(act.overcast), entt::to_integral(act.storm), act.on ? "on" : "off"),
	            refusal, turn);
}

/// Do an act of the Moon debug window at the turn
void RunDebugSky(openblack::PlayerNames player, const DebugSky& act, uint32_t turn)
{
	const auto refusal = openblack::debug_acts::RunSkyAct(act);
	LogDebugAct(player, "Moon", openblack::debug_acts::NameOf(act.act),
	            fmt::format("hour {}, date {}, {}", act.hour, act.date, act.on ? "on" : "off"), refusal, turn);
}

/// The words of the end of a log line of an act of the debug windows: the refusal, or nothing
std::string RefusalWords(const std::optional<std::string_view>& refusal)
{
	return refusal.has_value() ? fmt::format(": {}", *refusal) : std::string();
}

/// Do a throw of the Physics debug window at the turn. The game server takes the throws only from a player with the
/// debugger claim.
void RunDebugPhysics(openblack::PlayerNames player, const DebugPhysics& act, uint32_t turn)
{
	const auto refusal = openblack::debug_thing_acts::PhysicsRefusal(act);
	const bool done = !refusal.has_value() && openblack::debug_thing_acts::Run(act, player).done;
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the throw of thing {} (type {}) at ({}, {}){}", turn,
		                   static_cast<int>(player), done ? "does" : "cannot do", static_cast<uint32_t>(act.object), act.type,
		                   act.place.x, act.place.y, RefusalWords(refusal));
	}
}

/// Do an act of the Particles tab at the turn. The game server takes the acts only from a player with the debugger claim.
void RunDebugParticle(openblack::PlayerNames player, const DebugParticle& act, uint32_t turn)
{
	const auto refusal = openblack::debug_thing_acts::ParticleRefusal(act);
	const bool done = !refusal.has_value() && openblack::debug_thing_acts::Run(act).done;
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the particle act {} ({}, type {}, effect {}){}", turn,
		                   static_cast<int>(player), done ? "does" : "cannot do", openblack::debug_thing_acts::NameOf(act.act),
		                   act.file.empty() ? "no file" : act.file, static_cast<int>(act.type), act.effect,
		                   RefusalWords(refusal));
	}
}

/// Do an act of the Temple villagers debug window at the turn. The game server takes the acts only from a player with the
/// debugger claim.
void RunDebugTempleVillager(openblack::PlayerNames player, const DebugTempleVillager& act, uint32_t turn)
{
	const auto refusal = openblack::debug_thing_acts::TempleVillagerRefusal(act);
	openblack::debug_thing_acts::ActResult result;
	if (!refusal.has_value())
	{
		result = openblack::debug_thing_acts::Run(act, player);
	}
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the temple act {} (town {}, villager {}, {} made){}",
		                   turn, static_cast<int>(player), result.done ? "does" : "cannot do",
		                   openblack::debug_thing_acts::NameOf(act.act), static_cast<uint32_t>(act.town),
		                   static_cast<uint32_t>(act.villager), result.made.size(), RefusalWords(refusal));
	}
}

/// Do an act of the Path finding debug window at the turn. The game server takes the acts only from a player with the
/// debugger claim.
void RunDebugVillagerPath(openblack::PlayerNames player, const DebugVillagerPath& act, uint32_t turn)
{
	const auto refusal = openblack::debug_thing_acts::VillagerPathRefusal(act);
	const bool done = !refusal.has_value() && openblack::debug_thing_acts::Run(act).done;
	if (auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "Turn {}: the debugger of player {} {} the path act {} of villager {}{}", turn,
		                   static_cast<int>(player), done ? "does" : "cannot do", openblack::debug_thing_acts::NameOf(act.act),
		                   static_cast<uint32_t>(act.villager), RefusalWords(refusal));
	}
}

/// Do one command of an observer at a turn. Each observer has its own hand and camera, so its report changes only the
/// place of its own hand and camera, never the hand of the god. The game server sends only the commands that an observer
/// sends (player_commands::ObserverSends), and the come and the go of an observer. The world leaves out any other
/// command of an observer.
void RunObserver(const Command& command, uint32_t turn, const TurnCommandSourceInterface* source)
{
	std::visit(
	    [&command, turn, source](const auto& action) {
		    using Kind = std::decay_t<decltype(action)>;
		    if constexpr (std::is_same_v<Kind, ObserverIn>)
		    {
			    if (auto* observers = ObserversOf(command.player); observers != nullptr)
			    {
				    openblack::observer_interfaces::Come(*observers, command.observer, action.name);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, ObserverOut>)
		    {
			    if (auto* observers = ObserversOf(command.player); observers != nullptr)
			    {
				    openblack::observer_interfaces::Go(*observers, command.observer);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandReport>)
		    {
			    if (auto* observers = ObserversOf(command.player); observers != nullptr)
			    {
				    openblack::observer_interfaces::Report(*observers, command.observer, action.handPoint, action.camera);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, EditorEdit>)
		    {
			    RunEditorEdit(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorCreatureEdit>)
		    {
			    RunEditorCreatureEdit(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorCreatureAct>)
		    {
			    RunEditorCreatureAct(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorCreatureSpawn>)
		    {
			    RunEditorCreatureSpawn(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorRemake>)
		    {
			    RunEditorRemake(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorVillagerEdit>)
		    {
			    RunEditorVillagerEdit(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorLandStroke>)
		    {
			    RunEditorLandStroke(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorPath>)
		    {
			    RunEditorPath(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorMindLoad>)
		    {
			    RunEditorMindLoad(command.player, action, turn, source);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorScript>)
		    {
			    RunEditorScript(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorLandScript>)
		    {
			    RunEditorLandScript(command.player, action, turn, source);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorScriptProgram>)
		    {
			    RunEditorScriptProgram(command.player, command.observer, action, turn, source);
		    }
		    else if constexpr (std::is_same_v<Kind, ChatSpeech> || std::is_same_v<Kind, ChatTaunt>)
		    {
			    // A line of the chat changes nothing of the synced world. It has the name of the god of the observers.
			    if (openblack::Locator::chatSystem::has_value())
			    {
				    openblack::Locator::chatSystem::value().Receive(command.player, action);
			    }
		    }
	    },
	    command.action);
}

/// The commands that start the wait of the hand that sends them (see hand_send_wait)
[[nodiscard]] bool SendWaitCovers(const Action& action)
{
	return std::holds_alternative<HandLetGo>(action) || std::holds_alternative<HandGive>(action) ||
	       std::holds_alternative<HandApply>(action) || std::holds_alternative<HandCast>(action) ||
	       std::holds_alternative<FightGround>(action);
}

/// What the hand of a player holds now: a thing, else a miracle
[[nodiscard]] std::optional<entt::entity> HeldBy(openblack::PlayerNames player)
{
	if (openblack::Locator::handGrabSystem::has_value())
	{
		if (const auto held = openblack::Locator::handGrabSystem::value().GetHeldOf(player); held.has_value())
		{
			return held;
		}
	}
	if (openblack::Locator::magicSystem::has_value())
	{
		return openblack::Locator::magicSystem::value().GetHeldSeedOf(player);
	}
	return std::nullopt;
}

/// Whether a hand already holds a thing in a lock: a creature, or a pile, a field or a fish farm that it scoops from
[[nodiscard]] bool LockedByAHand(const openblack::ecs::Registry& registry, entt::entity object)
{
	if (registry.AllOf<openblack::ecs::components::Creature>(object))
	{
		return openblack::Locator::creatureHandSystem::has_value() &&
		       openblack::Locator::creatureHandSystem::value().IsLocked(object);
	}
	if (!openblack::Locator::handGrabSystem::has_value())
	{
		return false;
	}
	const auto& hands = openblack::Locator::handGrabSystem::value();
	for (uint8_t i = 0; i < static_cast<uint8_t>(openblack::PlayerNames::_COUNT); ++i)
	{
		if (hands.GetLockedOnOf(static_cast<openblack::PlayerNames>(i)) == object)
		{
			return true;
		}
	}
	return false;
}

/// The command of a hand that can end the interface lock of the hand at the turn, and the thing of the command
[[nodiscard]] std::optional<std::pair<openblack::hand_send_wait::TurnCommand, entt::entity>> LockCommandOf(const Action& action)
{
	using openblack::hand_send_wait::TurnCommand;
	return std::visit(
	    [](const auto& command) -> std::optional<std::pair<TurnCommand, entt::entity>> {
		    using Kind = std::decay_t<decltype(command)>;
		    if constexpr (std::is_same_v<Kind, HandLetGo>)
		    {
			    return std::pair {TurnCommand::LetGo, command.object};
		    }
		    else if constexpr (std::is_same_v<Kind, HandCast>)
		    {
			    // A cast at a point of the land is a let go of the seed, and a cast on a thing is a use of it
			    return std::pair {command.object == entt::null ? TurnCommand::LetGo : TurnCommand::Apply, command.object};
		    }
		    else if constexpr (std::is_same_v<Kind, HandApply>)
		    {
			    return std::pair {TurnCommand::Apply, command.target};
		    }
		    else if constexpr (std::is_same_v<Kind, HandGive>)
		    {
			    return std::pair {TurnCommand::Give, command.creature};
		    }
		    else if constexpr (std::is_same_v<Kind, HandLock>)
		    {
			    return std::pair {TurnCommand::Lock, command.object};
		    }
		    else if constexpr (std::is_same_v<Kind, HandUnlock>)
		    {
			    return std::pair {TurnCommand::Unlock, command.object};
		    }
		    else if constexpr (std::is_same_v<Kind, HandCastUnlock>)
		    {
			    return std::pair {TurnCommand::CastUnlock, command.seed};
		    }
		    else if constexpr (std::is_same_v<Kind, GiveCallOff>)
		    {
			    return std::pair {TurnCommand::GiveCallOff, command.creature};
		    }
		    else
		    {
			    return std::nullopt;
		    }
	    },
	    action);
}

/// At the turn, before a command of a hand acts: the interface lock of the hand ends when the turn cannot do the command
void EndLockOfRefusedCommand(const Command& command)
{
	if (!openblack::Locator::handSystem::has_value())
	{
		return;
	}
	const auto lockCommand = LockCommandOf(command.action);
	if (!lockCommand.has_value())
	{
		return;
	}
	const auto& registry = openblack::Locator::entitiesRegistry::value();
	const auto [kind, thing] = *lockCommand;
	const auto held = HeldBy(command.player);
	const bool thingThere = thing != entt::null && registry.Valid(thing);
	const openblack::hand_send_wait::TurnFacts facts {
	    .thingThere = thingThere,
	    .holdsSomething = held.has_value(),
	    .heldThere = held.has_value() && registry.Valid(*held),
	    .thingLocked = thingThere && kind == openblack::hand_send_wait::TurnCommand::Lock && LockedByAHand(registry, thing),
	};
	if (openblack::hand_send_wait::TurnEndsLock(kind, facts))
	{
		openblack::Locator::handSystem::value().EndInterfaceLock(command.player);
	}
}

/// Do one command for the player that sent it, at a turn
void Run(const Command& command, uint32_t turn, const TurnCommandSourceInterface* source)
{
	if (command.observer != 0)
	{
		RunObserver(command, turn, source);
		return;
	}
	// The hand of the sender keeps the turn before the command acts, also when the command then does nothing
	if (SendWaitCovers(command.action) && openblack::Locator::handSystem::has_value())
	{
		openblack::Locator::handSystem::value().MarkSendDone(command.player, turn);
	}
	EndLockOfRefusedCommand(command);
	auto& registry = openblack::Locator::entitiesRegistry::value();
	std::visit(
	    [&](const auto& action) {
		    using Kind = std::decay_t<decltype(action)>;
		    if constexpr (std::is_same_v<Kind, LeashKey>)
		    {
			    if (openblack::Locator::leashSystem::has_value())
			    {
				    openblack::Locator::leashSystem::value().PressKey(command.player, action.key);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, LeashTap>)
		    {
			    if (openblack::Locator::leashSystem::has_value() && registry.Valid(action.creature))
			    {
				    openblack::Locator::leashSystem::value().TapCreature(command.player, action.creature);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, CreatureFeedback>)
		    {
			    // The creature can go from the world before the start of the turn. Only the player of the creature, or an
			    // ally, holds it, so the feedback of another player does not come to it.
			    if (openblack::Locator::creatureMindSystem::has_value() && registry.Valid(action.creature))
			    {
				    if (FeelsHand(registry, command.player, action.creature))
				    {
					    openblack::Locator::creatureMindSystem::value().SendReleaseFeedback(action.creature, action.amount);
				    }
				    else if (const auto logger = spdlog::get("game"); logger != nullptr)
				    {
					    SPDLOG_LOGGER_WARN(logger,
					                       "Player {} cannot hold creature {}: the feedback of the player does not come to it",
					                       static_cast<int>(command.player), entt::to_integral(action.creature));
				    }
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandTake> || std::is_same_v<Kind, HandLetGo> ||
		                       std::is_same_v<Kind, HandTap> || std::is_same_v<Kind, HandGive>)
		    {
			    // The tap or the take of a fireball catches it into the hand of miracles
			    if constexpr (std::is_same_v<Kind, HandTake> || std::is_same_v<Kind, HandTap>)
			    {
				    if (registry.Valid(action.object) &&
				        registry.AllOf<openblack::ecs::components::MagicFireBall>(action.object))
				    {
					    if (openblack::Locator::magicSystem::has_value())
					    {
						    openblack::Locator::magicSystem::value().DoCatchFireBall(command.player, action.object);
					    }
					    return;
				    }
			    }
			    // The hand checks that the thing is still there, and that its own state still asks for the command
			    if (!openblack::Locator::handGrabSystem::has_value())
			    {
				    return;
			    }
			    auto& hand = openblack::Locator::handGrabSystem::value();
			    if constexpr (std::is_same_v<Kind, HandTake>)
			    {
				    hand.DoTake(command.player, action.object);
			    }
			    else if constexpr (std::is_same_v<Kind, HandLetGo>)
			    {
				    hand.DoLetGo(command.player, action);
			    }
			    else if constexpr (std::is_same_v<Kind, HandTap>)
			    {
				    hand.DoTap(command.player, action.object);
			    }
			    else
			    {
				    hand.DoGive(command.player, action.creature, action.object, action.leftHand);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, LeashOrder>)
		    {
			    if (openblack::Locator::leashSystem::has_value())
			    {
				    openblack::Locator::leashSystem::value().DoOrder(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, CreatureBruise>)
		    {
			    if (openblack::Locator::creatureHandSystem::has_value() && registry.Valid(action.creature))
			    {
				    openblack::Locator::creatureHandSystem::value().DoBruise(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, SeedGesture>)
		    {
			    if (openblack::Locator::magicSystem::has_value())
			    {
				    openblack::Locator::magicSystem::value().DoSeedGesture(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandCast>)
		    {
			    if (openblack::Locator::magicSystem::has_value())
			    {
				    openblack::Locator::magicSystem::value().DoCast(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandCastUnlock>)
		    {
			    if (openblack::Locator::magicSystem::has_value())
			    {
				    openblack::Locator::magicSystem::value().DoCastUnlock(command.player, action.seed);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandSpotVisual>)
		    {
			    // The hand makes the puff of a grip of the land or of a cast that failed. Each computer and the game server
			    // make it at the same turn, so its random numbers come from the shared seed.
			    if (openblack::Locator::effectRequestSystem::has_value())
			    {
				    openblack::Locator::effectRequestSystem::value().Show({.type = action.type, .position = action.point});
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, ChatSpeech> || std::is_same_v<Kind, ChatTaunt>)
		    {
			    // A line of the chat changes nothing of the synced world
			    if (openblack::Locator::chatSystem::has_value())
			    {
				    openblack::Locator::chatSystem::value().Receive(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandClick>)
		    {
			    if (openblack::Locator::handGrabSystem::has_value())
			    {
				    openblack::Locator::handGrabSystem::value().DoClick(command.player, action,
				                                                        openblack::Locator::time::value().GetTurn());
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, CreatureReaction>)
		    {
			    if (!openblack::Locator::creatureHandSystem::has_value())
			    {
				    return;
			    }
			    // Only the hand that can hold the creature strokes or slaps it, so only that hand makes it react. The
			    // reaction of another hand counts as done for the reactions that its computer sent.
			    if (registry.Valid(action.creature) && !FeelsHand(registry, command.player, action.creature))
			    {
				    LogRefused(command.player, "creature reaction", action.creature, "the hand cannot hold the creature");
				    openblack::Locator::creatureHandSystem::value().DoReaction(
				        command.player,
				        CreatureReaction {.creature = entt::null, .animation = 0, .mirrored = false, .interruptsAfter = 0.0});
				    return;
			    }
			    openblack::Locator::creatureHandSystem::value().DoReaction(command.player, action);
		    }
		    else if constexpr (std::is_same_v<Kind, FightGround>)
		    {
			    if (openblack::Locator::creatureFightSystem::has_value())
			    {
				    openblack::Locator::creatureFightSystem::value().DoGroundPress(command.player, action.creature,
				                                                                   action.point, action.replace);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, FightMove>)
		    {
			    if (openblack::Locator::creatureFightSystem::has_value())
			    {
				    openblack::Locator::creatureFightSystem::value().DoMove(
				        command.player, action.target,
				        {.kind = static_cast<openblack::creature_fight::Move::Kind>(action.kind), .value = action.value},
				        action.replace);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, FightCharge>)
		    {
			    if (openblack::Locator::creatureFightSystem::has_value())
			    {
				    openblack::Locator::creatureFightSystem::value().DoCharge(command.player,
				                                                              static_cast<float>(action.heldMs));
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, TotemShare>)
		    {
			    // A puzzle totem takes the height for the share
			    if (registry.Valid(action.totem) && registry.AllOf<openblack::ecs::components::PuzzleTotem>(action.totem))
			    {
				    if (openblack::Locator::puzzleTotemSystem::has_value())
				    {
					    openblack::Locator::puzzleTotemSystem::value().DoShare(action.totem, action.share);
				    }
				    return;
			    }
			    if (openblack::Locator::villageTotemSystem::has_value() && registry.Valid(action.totem))
			    {
				    if (!MayUseTotem(command.player, action.totem))
				    {
					    LogRefused(command.player, "totem share", action.totem, "the totem is not of a town of the player");
					    return;
				    }
				    openblack::Locator::villageTotemSystem::value().DoShare(command.player, action.totem, action.share);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandApply>)
		    {
			    // The miracle in the hand is used on the thing, else the thing that the hand holds
			    if (openblack::Locator::magicSystem::has_value() &&
			        openblack::Locator::magicSystem::value().DoApplySeed(command.player, action.target))
			    {
				    return;
			    }
			    if (openblack::Locator::handGrabSystem::has_value() && registry.Valid(action.target))
			    {
				    openblack::Locator::handGrabSystem::value().DoApply(command.player, action.target);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandLock> || std::is_same_v<Kind, HandUnlock>)
		    {
			    // The hand holds a creature to stroke or slap it, and scoops from anything else. The hand checks that the
			    // thing is still there, and that it still asks for the lock.
			    // A town's totem: the world sees the hand take hold of it, and its end needs nothing more
			    if (registry.Valid(action.object) && registry.AllOf<openblack::ecs::components::VillageTotem>(action.object))
			    {
				    // The hand of the player stops its wait for this turn, also when the turn refuses the lock
				    if (openblack::Locator::villageTotemSystem::has_value())
				    {
					    openblack::Locator::villageTotemSystem::value().DoLockTurn(command.player, action.object,
					                                                               std::is_same_v<Kind, HandLock>);
				    }
				    if constexpr (std::is_same_v<Kind, HandLock>)
				    {
					    if (!MayUseTotem(command.player, action.object))
					    {
						    LogRefused(command.player, "totem grip", action.object, "the totem is not of a town of the player");
					    }
					    else if (openblack::Locator::villageTotemSystem::has_value())
					    {
						    openblack::Locator::villageTotemSystem::value().DoGrip(command.player, action.object);
					    }
				    }
				    return;
			    }
			    // A puzzle totem: the world sees that a hand holds it, until the hand lets go
			    if (registry.Valid(action.object) && registry.AllOf<openblack::ecs::components::PuzzleTotem>(action.object))
			    {
				    if (openblack::Locator::puzzleTotemSystem::has_value())
				    {
					    openblack::Locator::puzzleTotemSystem::value().DoHeld(action.object, std::is_same_v<Kind, HandLock>);
				    }
				    return;
			    }
			    if (registry.Valid(action.object) && registry.AllOf<openblack::ecs::components::Creature>(action.object))
			    {
				    if (openblack::Locator::creatureHandSystem::has_value())
				    {
					    auto& creatures = openblack::Locator::creatureHandSystem::value();
					    if constexpr (std::is_same_v<Kind, HandLock>)
					    {
						    creatures.DoLock(command.player, action.object);
					    }
					    else
					    {
						    creatures.DoUnlock(command.player, action.object);
					    }
				    }
				    return;
			    }
			    if (!openblack::Locator::handGrabSystem::has_value())
			    {
				    return;
			    }
			    if constexpr (std::is_same_v<Kind, HandLock>)
			    {
				    openblack::Locator::handGrabSystem::value().DoLock(command.player, action.object);
			    }
			    else
			    {
				    openblack::Locator::handGrabSystem::value().DoUnlock(command.player, action.object);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandLockRelease>)
		    {
			    // The button that holds a creature let go: the creature stops its look at the hand, and the lock stays
			    if (openblack::Locator::creatureHandSystem::has_value())
			    {
				    openblack::Locator::creatureHandSystem::value().DoLockRelease(command.player, action.creature);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandTwist>)
		    {
			    if (openblack::Locator::handGrabSystem::has_value())
			    {
				    openblack::Locator::handGrabSystem::value().DoTwist(command.player, action.object, action.moved);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandReport>)
		    {
			    if (openblack::Locator::handSystem::has_value())
			    {
				    openblack::Locator::handSystem::value().Report(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, ViewReport>)
		    {
			    if (openblack::Locator::handSystem::has_value())
			    {
				    openblack::Locator::handSystem::value().ReportView(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HelpReport>)
		    {
			    // Only the computer of the player counts what the player did
			    if (openblack::Locator::helpProfileSystem::has_value() && PlayerOfThisComputer(command.player))
			    {
				    openblack::Locator::helpProfileSystem::value().DoReport(action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, CreatureActionSeen>)
		    {
			    MarkCreatureActionSeen(registry, command.player, action);
		    }
		    else if constexpr (std::is_same_v<Kind, FishScare>)
		    {
			    // The shoals of the fish puzzle of every computer take the scare in this turn
			    if (openblack::Locator::puzzleGameSystem::has_value())
			    {
				    openblack::Locator::puzzleGameSystem::value().ScareFish(action.point);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, PuzzleTap>)
		    {
			    // The maze puzzles of every computer take the tapped place in this turn
			    if (openblack::Locator::puzzleGameSystem::has_value())
			    {
				    openblack::Locator::puzzleGameSystem::value().TapPlace(
				        openblack::map_coords::MapCoords {.x = action.placeX, .z = action.placeZ});
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, DialogueClick>)
		    {
			    // The dialogue of the help texts is of this computer: only the computer of the player takes the click
			    if (openblack::Locator::helpTextSystem::has_value() && PlayerOfThisComputer(command.player))
			    {
				    openblack::Locator::helpTextSystem::value().TakeClick(action.click, action.skipKey);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HelpQuery>)
		    {
			    // Only the computer of the player says the help
			    if (openblack::Locator::helpMessageSystem::has_value() && PlayerOfThisComputer(command.player))
			    {
				    openblack::Locator::helpMessageSystem::value().DoHelpQuery(action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, PlayerJoined>)
		    {
			    // The god of the player gets hands of its own
			    if (openblack::Locator::handSystem::has_value())
			    {
				    std::ignore = openblack::Locator::handSystem::value().MakeHandsOf(command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, PlayerLeft>)
		    {
			    // The god of the player is defeated, and its slot stays closed. A land can have no god for the slot.
			    std::optional<entt::entity> god;
			    registry.Each<const openblack::ecs::components::Player>(
			        [&god, &command](entt::entity entity, const openblack::ecs::components::Player& player) {
				        if (player.name == command.player)
				        {
					        god = entity;
				        }
			        });
			    if (god.has_value() && !registry.AllOf<openblack::ecs::components::LeftGame>(*god))
			    {
				    // The view of each computer tells the players, with the standing of the god before the leave
				    if (openblack::Locator::gameEndSystem::has_value())
				    {
					    openblack::Locator::gameEndSystem::value().HumanLeft(command.player);
				    }
				    registry.Assign<openblack::ecs::components::LeftGame>(*god, turn);
				    // The hand of the human lets go: the leash comes off, the charges stop and what it holds goes
				    std::ignore = openblack::ecs::leaver_hand::ReleaseHandInGame(command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, ObserversJoined>)
		    {
			    // The god of the observers is a human god with no citadel: the land makes its player when it has none,
			    // and the god gets hands of its own
			    if (openblack::Locator::playerSystem::has_value())
			    {
				    std::ignore = openblack::Locator::playerSystem::value().EnsurePlayer(command.player);
			    }
			    if (openblack::Locator::handSystem::has_value())
			    {
				    std::ignore = openblack::Locator::handSystem::value().MakeHandsOf(command.player);
			    }
			    if (openblack::Locator::gameEndSystem::has_value())
			    {
				    openblack::Locator::gameEndSystem::value().ObserversJoined(command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, ObserversLeft>)
		    {
			    // The hand of the last observer lets go, as the hand of any human who leaves. The box that tells the
			    // players comes from the leave of the observer itself.
			    std::ignore = openblack::ecs::leaver_hand::ReleaseHandInGame(command.player);
			    if (auto* observers = ObserversOf(command.player); observers != nullptr)
			    {
				    openblack::observer_interfaces::AllGone(*observers);
			    }
			    if (openblack::Locator::gameEndSystem::has_value())
			    {
				    openblack::Locator::gameEndSystem::value().ObserversLeft();
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandPick>)
		    {
			    if (openblack::Locator::handSystem::has_value())
			    {
				    openblack::Locator::handSystem::value().ReportPick(command.player, action.object);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, MiracleRequest> || std::is_same_v<Kind, MiracleRepeat>)
		    {
			    if (!openblack::Locator::spellIconSystem::has_value())
			    {
				    return;
			    }
			    // The turn checks again that an icon of the player may give the miracle, then asks for it. A repeat asks
			    // for the last miracle that went into the player's hand, as the player is at this turn.
			    auto& icons = openblack::Locator::spellIconSystem::value();
			    auto seed = openblack::SpellSeedType::None;
			    if constexpr (std::is_same_v<Kind, MiracleRequest>)
			    {
				    seed = action.seed;
			    }
			    else
			    {
				    seed = icons.LastSeedGained(command.player);
			    }
			    if (icons.ValidForRequest(command.player, seed))
			    {
				    icons.RequestSeed(command.player, seed);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, LeashPick>)
		    {
			    // The creature of the player changes to the leash that the picker chose, if it knows that leash and no
			    // nice or nasty spell is on it
			    if (openblack::Locator::leashSystem::has_value())
			    {
				    openblack::Locator::leashSystem::value().PickType(command.player, action.type);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, HandShakeOff>)
		    {
			    // A miracle in the hand goes, and what its seed still holds goes back to the player's worship
			    if (openblack::Locator::magicSystem::has_value())
			    {
				    openblack::Locator::magicSystem::value().ShakeOffHeldSeedOf(command.player);
			    }
			    if (openblack::Locator::handGrabSystem::has_value())
			    {
				    openblack::Locator::handGrabSystem::value().DoShakeOff(command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, IconChargeStop>)
		    {
			    // The icon at the sites of the player's temple that started its charge for the hand last stops it
			    if (openblack::Locator::spellIconSystem::has_value() && openblack::Locator::worshipSiteSystem::has_value())
			    {
				    const auto temple = openblack::Locator::worshipSiteSystem::value().TempleOf(command.player);
				    std::ignore = openblack::Locator::spellIconSystem::value().CancelLatestChargeFor(temple, command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, CreatureFightCheat>)
		    {
			    if (openblack::Locator::creatureFightSystem::has_value())
			    {
				    openblack::Locator::creatureFightSystem::value().DoFightCheat(command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, TempleLeashOff>)
		    {
			    // The player went into their temple: the turn checks again that the player holds the leash
			    if (openblack::Locator::leashSystem::has_value())
			    {
				    openblack::Locator::leashSystem::value().TakeOffAtTemple(command.player);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, LeashPostTap>)
		    {
			    if (openblack::Locator::leashSystem::has_value() && registry.Valid(action.post))
			    {
				    openblack::Locator::leashSystem::value().TapPost(command.player, action.post);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, GiveCallOff>)
		    {
			    if (!openblack::Locator::handGrabSystem::has_value())
			    {
				    return;
			    }
			    // The hand gives things only to the creature of its own player. The call-off of a gift to another creature
			    // does not stop what that creature does.
			    const auto* body = registry.Valid(action.creature)
			                           ? registry.TryGet<const openblack::ecs::components::Creature>(action.creature)
			                           : nullptr;
			    if (body != nullptr && !openblack::player_commands::owner_rules::MayCallOffGift(body->owner, command.player))
			    {
				    LogRefused(command.player, "gift call-off", action.creature, "the creature is not of the player");
				    openblack::Locator::handGrabSystem::value().DoGiveCallOff(command.player, entt::null);
				    return;
			    }
			    openblack::Locator::handGrabSystem::value().DoGiveCallOff(command.player, action.creature);
		    }
		    else if constexpr (std::is_same_v<Kind, CreatureTattoo>)
		    {
			    if (openblack::Locator::creatureSkinSystem::has_value() && registry.Valid(action.creature))
			    {
				    openblack::Locator::creatureSkinSystem::value().DoTattoo(command.player, action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, LeashLength>)
		    {
			    if (openblack::Locator::leashSystem::has_value())
			    {
				    openblack::Locator::leashSystem::value().DoLeashLength(command.player, action.length);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, QuickSave> || std::is_same_v<Kind, QuickLoad>)
		    {
			    // Only the player of this computer saves or loads the games of this computer
			    if (!openblack::Locator::saveGameSystem::has_value() || !PlayerOfThisComputer(command.player))
			    {
				    return;
			    }
			    auto& saves = openblack::Locator::saveGameSystem::value();
			    if constexpr (std::is_same_v<Kind, QuickSave>)
			    {
				    std::ignore = saves.DoQuickSave();
			    }
			    else
			    {
				    saves.DoQuickLoad();
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, MusicMood>)
		    {
			    if (openblack::Locator::musicMoodSystem::has_value())
			    {
				    openblack::Locator::musicMoodSystem::value().DoMusicMood(action);
			    }
		    }
		    else if constexpr (std::is_same_v<Kind, EditorEdit>)
		    {
			    RunEditorEdit(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorCreatureEdit>)
		    {
			    RunEditorCreatureEdit(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorCreatureAct>)
		    {
			    RunEditorCreatureAct(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorCreatureSpawn>)
		    {
			    RunEditorCreatureSpawn(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorRemake>)
		    {
			    RunEditorRemake(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorVillagerEdit>)
		    {
			    RunEditorVillagerEdit(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorLandStroke>)
		    {
			    RunEditorLandStroke(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorPath>)
		    {
			    RunEditorPath(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorMindLoad>)
		    {
			    RunEditorMindLoad(command.player, action, turn, source);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorScript>)
		    {
			    RunEditorScript(command.player, command.observer, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorLandScript>)
		    {
			    RunEditorLandScript(command.player, action, turn, source);
		    }
		    else if constexpr (std::is_same_v<Kind, EditorScriptProgram>)
		    {
			    RunEditorScriptProgram(command.player, command.observer, action, turn, source);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugCheat>)
		    {
			    RunDebugCheat(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugLandSkip>)
		    {
			    RunDebugLandSkip(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugAdvisor>)
		    {
			    RunDebugAdvisor(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugWorld>)
		    {
			    RunDebugWorld(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugConsoleLine>)
		    {
			    RunDebugConsoleLine(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugMagic>)
		    {
			    RunDebugMagic(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugTownMiracle>)
		    {
			    RunDebugTownMiracle(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugWeather>)
		    {
			    RunDebugWeather(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugSky>)
		    {
			    RunDebugSky(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugPhysics>)
		    {
			    RunDebugPhysics(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugParticle>)
		    {
			    RunDebugParticle(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugTempleVillager>)
		    {
			    RunDebugTempleVillager(command.player, action, turn);
		    }
		    else if constexpr (std::is_same_v<Kind, DebugVillagerPath>)
		    {
			    RunDebugVillagerPath(command.player, action, turn);
		    }
	    },
	    command.action);
	if (const auto words = LeashCommandWords(command.action); words.has_value())
	{
		LogLeashCommand(command.player, *words, turn);
	}
}

} // namespace

void PlayerCommandSystem::Submit(Action action)
{
	// A network game sends the command to the server at once (MI-2)
	if (_source != nullptr)
	{
		_source->Send(action);
		return;
	}
	_queue.Submit(_sender, std::move(action));
}

void PlayerCommandSystem::SendOpenBlock()
{
	_queue.Send();
}

void PlayerCommandSystem::SetSource(TurnCommandSourceInterface* source)
{
	_source = source;
	// The commands that waited for a single player turn do not go into the network game
	_queue.Clear();
}

void PlayerCommandSystem::RunSent(uint32_t turn)
{
	auto commands = _source != nullptr ? _source->TakeTurn(turn) : _queue.TakeSent();
	if (const auto received = _received.find(turn); received != _received.end())
	{
		commands.insert(commands.end(), received->second.begin(), received->second.end());
		_received.erase(received);
	}
	if (_listener)
	{
		_listener(turn, commands);
	}
	// The humans of the network session join at the start of the game, before all other work of the turn: each gets its
	// hands, then the slots with no player fill. The game knows its humans and its computer gods before its first turn,
	// so each command of the first turn finds them in the game.
	std::vector<PlayerNames> joined;
	for (const auto& command : commands)
	{
		if (std::holds_alternative<PlayerJoined>(command.action))
		{
			Run(command, turn, _source);
			joined.push_back(command.player);
		}
	}
	if (!joined.empty() && openblack::Locator::computerPlayerSystem::has_value())
	{
		openblack::Locator::computerPlayerSystem::value().HumansJoined(joined);
	}
	for (const auto& command : commands)
	{
		if (!std::holds_alternative<PlayerJoined>(command.action))
		{
			Run(command, turn, _source);
		}
	}
	// The worship sites and the prayer power of each player keep the flags that the debug cheats of the player give
	if (openblack::Locator::debugCheatSystem::has_value())
	{
		openblack::Locator::debugCheatSystem::value().ProcessTurn();
	}
	StartGodsAtSentAlignments(joined);
	BringCreatures(joined);
	// The creature of a skirmish comes after the commands of the turn, before the computer gods start
	if (std::exchange(_playersCreatureDue, false) && _source == nullptr)
	{
		BringPlayersCreature();
	}
}

void PlayerCommandSystem::BringPlayersCreature()
{
	if (!openblack::Locator::creatureCarryOverSystem::has_value())
	{
		return;
	}
	auto& carryOver = openblack::Locator::creatureCarryOverSystem::value();
	const auto brought = openblack::ecs::creature_from_file::BringKept(_sender, carryOver.KeptOrRead());
	// In Creature Isle, the tyke comes after its master when the player asked for it in the skirmish box. With no master,
	// the god brings no tyke.
	if (carryOver.TakeTykeAsked() && brought.creature.has_value())
	{
		openblack::ecs::creature_from_file::BringTyke(_sender, *brought.creature, carryOver.ReadTyke());
	}
}

void PlayerCommandSystem::StartGodsAtSentAlignments(std::span<const PlayerNames> joined)
{
	if (_source == nullptr || joined.empty())
	{
		return;
	}
	// Each god starts at the alignment that its player sent before the start, and a god with no player at 0. Then the
	// players' statistics note the alignments they start the game at. The creatures come after this.
	auto& registry = openblack::Locator::entitiesRegistry::value();
	openblack::profile_alignment::StartGods(registry, [this](PlayerNames god) { return _source->StartAlignment(god); });
	openblack::player_statistics::GameStarts(registry);
}

void PlayerCommandSystem::BringCreatures(std::span<const PlayerNames> joined)
{
	if (_source == nullptr)
	{
		return;
	}
	// After the slots with no player filled, the god of each human brings the creature that its player sent before the
	// start, in the order of the joins. Start data that holds the order to make a new clan creature makes that creature.
	for (const auto god : joined)
	{
		const auto file = _source->StartCreatureFile(god);
		if (file.empty())
		{
			continue;
		}
		const auto clanOrder = openblack::clan_creature_order::Read(file);
		const auto brought = clanOrder.has_value() ? openblack::ecs::creature_from_file::BringClanOrder(god, *clanOrder)
		                                           : openblack::ecs::creature_from_file::Bring(god, file);
		// Only the creature of this computer's own god came from this player's files, and only with no clan
		const auto kept =
		    openblack::creature_file_load::KeptByThisComputer({.ownGod = _source->OwnGod() == god,
		                                                       .clanOrder = clanOrder.has_value(),
		                                                       .ownGodPlaysForClan = _source->OwnGodPlaysForClan()});
		if (brought.creature.has_value() && kept && openblack::Locator::creatureCarryOverSystem::has_value())
		{
			openblack::Locator::creatureCarryOverSystem::value().SetBroughtCreature(*brought.creature);
		}
	}
}

void PlayerCommandSystem::Receive(uint32_t turn, std::vector<Command> commands)
{
	auto& waiting = _received[turn];
	waiting.insert(waiting.end(), std::make_move_iterator(commands.begin()), std::make_move_iterator(commands.end()));
}

void PlayerCommandSystem::Reset()
{
	_queue.Clear();
}
