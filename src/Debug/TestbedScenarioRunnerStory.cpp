/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed runner: the commands of the story and the world: the films, the temple, the help, the saves, the towns and the
// advisors.

#include <cmath>

#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

#include <MindFile.h>
#include <fmt/format.h>

#include "3D/FlatLand.h"
#include "3D/GeneratedLandChoices.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/ScreenPick.h"
#include "3D/TempleInteriorInterface.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/DoubleClickFlight.h"
#include "Commands/PlayerCommands.h"
#include "Commands/TurnCodec.h"
#include "Common/FileDialog.h"
#include "Common/PortableMath.h"
#include "Creature/CaveCreature.h"
#include "Creature/CreatureActivity.h"
#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureFeedback.h"
#include "Creature/CreatureFight.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureScriptPlay.h"
#include "Debug/FightAutopilotInterface.h"
#include "Debug/TownMiracles.h"
#include "ECS/Archetypes/CitadelArchetype.h"
#include "ECS/Archetypes/SkyArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Footpath.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/CreatureFromFile.h"
#include "ECS/Dances.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFind.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimatedStaticSystemInterface.h"
#include "ECS/Systems/BoatLaunchSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"
#include "ECS/Systems/CreatureCaveSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/DebugCheatSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/HandDemoSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/InspectorSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/TempleDestructionSystemInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gui/GameTexts.h"
#include "Help/Spirits.h"
#include "Input/GameActionMapInterface.h"
#include "Input/InputDeviceInterface.h"
#include "Input/KeyBindings.h"
#include "LHScriptX/Script.h"
#include "Locator.h"
#include "Magic/TownBelief.h"
#include "Online/NetworkLand.h"
#include "PlayerSlots.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/ScriptInterfaceLevels.h"
#include "TestbedScenarioRunner.h"
#include "TestbedScenarioRunnerParts.h"
#include "Visual/RendererRequestsInterface.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;
using namespace openblack::testbed_scenarios::runner_parts;

bool Runner::GiveStoryCommand(const Command& command)
{
	if (command.kind == Kind::PlayBoatFilm)
	{
		Log(fmt::format("{:.1f}s: {}", _seconds, PlayBoatFilm(command)));
		return true;
	}
	if (command.kind == Kind::EnterTemple)
	{
		const auto room = static_cast<TempleRoom>(command.value);
		if (Locator::temple::has_value())
		{
			auto& temple = Locator::temple::value();
			// In the temple, no room is a walk through the main room's way out, and the main room is a walk back to it
			// from a room of pictures
			if (temple.Active() && (room == TempleRoom::Unknown || room == TempleRoom::Main))
			{
				temple.EnterRoom(room);
			}
			else if (temple.Active())
			{
				temple.GoToRoom(room);
			}
			else
			{
				temple.ActivateAfterFrame(room);
			}
		}
		Log(fmt::format("{:.1f}s: the player goes into temple room {}", _seconds, command.value));
		return true;
	}
	if (command.kind == Kind::Reframe)
	{
		Frame(_scenario->framing.shot, _scenario->framing.creature, _scenario->framing.distance);
		Log(fmt::format("{:.1f}s: the camera is put back", _seconds));
		return true;
	}
	if (command.kind == Kind::RestoreDeviceInDomeFollow)
	{
		_deviceRestoreAsked =
		    command.value == 1 ? graphics::device_restore::Request::Lose : graphics::device_restore::Request::MakeAgain;
		Log(fmt::format("{:.1f}s: the graphics device is made again when the dome next follows the sky", _seconds));
		return true;
	}
	if (command.kind == Kind::SetSkyPictures)
	{
		const bool upscaled = command.value == 1;
		const bool hasPack =
		    Locator::resources::value().GetTextures().Contains(ecs::archetypes::SkyArchetype::k_PackDomeTextureId.value());
		Locator::config::value().upscaledSkyPictures = upscaled;
		Log(fmt::format("{:.1f}s: the sky shows {}", _seconds,
		                !upscaled ? "the game's own pictures"
		                : hasPack ? "the pictures of the sky pack"
		                          : "the game's own pictures, as no sky pack loaded"));
		return true;
	}
	if (command.kind == Kind::RestoreDevice)
	{
		const bool lose = command.value == 1;
		if (Locator::rendererRequests::has_value())
		{
			Locator::rendererRequests::value().RequestDeviceRestore(lose ? graphics::device_restore::Request::Lose
			                                                             : graphics::device_restore::Request::MakeAgain);
		}
		Log(fmt::format("{:.1f}s: the graphics device is {}", _seconds, lose ? "lost and made again" : "made again"));
		return true;
	}
	if (command.kind == Kind::BindMoveKey)
	{
		if (!Locator::gameActionSystem::has_value())
		{
			return true;
		}
		auto& actions = Locator::gameActionSystem::value();
		auto bindings = input::DefaultKeyBindings();
		const auto key = static_cast<SDL_Scancode>(command.value);
		if (key != SDL_SCANCODE_UNKNOWN)
		{
			std::ranges::copy(actions.GetKeyBindings(), bindings.begin());
			for (auto& binding : bindings)
			{
				if (binding.action == input::BindableActionMap::MOVE)
				{
					binding.key = input::KeyChord {.key = key};
					binding.mouse = input::MouseInput::None;
				}
			}
		}
		actions.SetKeyBindings(bindings);
		Log(fmt::format("{:.1f}s: the move action is on {}", _seconds,
		                key != SDL_SCANCODE_UNKNOWN ? input::Device().ScancodeName(key) : std::string_view("its own buttons")));
		return true;
	}
	if (command.kind == Kind::BindMouseButton)
	{
		if (!Locator::gameActionSystem::has_value())
		{
			return true;
		}
		auto& actions = Locator::gameActionSystem::value();
		auto bindings = input::DefaultKeyBindings();
		const auto action = static_cast<input::BindableActionMap>(command.value);
		constexpr std::array k_Buttons {input::MouseInput::None, input::MouseInput::LeftButton, input::MouseInput::MiddleButton,
		                                input::MouseInput::RightButton};
		const auto button = k_Buttons.at(std::clamp<size_t>(static_cast<size_t>(command.amount), 0, k_Buttons.size() - 1));
		if (command.value != 0)
		{
			std::ranges::copy(actions.GetKeyBindings(), bindings.begin());
			for (auto& binding : bindings)
			{
				// The button leaves any other action that had it
				if (binding.mouse == button)
				{
					binding.mouse = input::MouseInput::None;
				}
				if (binding.action == action)
				{
					binding.key = std::nullopt;
					binding.mouse = button;
				}
			}
		}
		actions.SetKeyBindings(bindings);
		Log(fmt::format("{:.1f}s: {}", _seconds,
		                command.value != 0
		                    ? fmt::format("the action {:#x} is on mouse button {}", command.value, command.amount)
		                    : std::string("the game's bindings are back")));
		return true;
	}
	if (command.kind == Kind::PickTempleMapPlace)
	{
		if (Locator::temple::has_value() && Locator::temple::value().Active())
		{
			Locator::temple::value().PickMapPlace(MapPoint(_middle, command.point));
		}
		Log(fmt::format("{:.1f}s: {}", _seconds, Name(command.kind)));
		return true;
	}
	if (command.kind == Kind::PutLoadedArena)
	{
		Log(fmt::format("{:.1f}s: {}: {}", _seconds, Name(command.kind), PutLoadedArena(command)));
		return true;
	}
	if (command.kind == Kind::SetHour)
	{
		if (Locator::skyClockSystem::has_value())
		{
			Locator::skyClockSystem::value().SetTime(command.hour);
		}
		Log(fmt::format("{:.1f}s: the hour is {:.1f}", _seconds, command.hour));
		return true;
	}
	if (command.kind == Kind::Advisor)
	{
		Log(fmt::format("{:.1f}s: {}: {}", _seconds, Name(command.kind), GiveAdvisorCommand(command)));
		return true;
	}
	if (command.kind == Kind::SetOpenClose || command.kind == Kind::LayGateStone)
	{
		GiveSceneryCommand(command);
		return true;
	}
	if (command.kind == Kind::SetAlignment)
	{
		if (Locator::alignmentSystem::has_value())
		{
			Locator::alignmentSystem::value().SetPlayerAlignment(command.player, command.alignment);
		}
		Log(fmt::format("{:.1f}s: the alignment is {:.2f}", _seconds, command.alignment));
		return true;
	}
	if (command.kind == Kind::SaveGame || command.kind == Kind::LoadGame)
	{
		const auto slot = static_cast<uint32_t>(command.value);
		const bool saving = command.kind == Kind::SaveGame;
		bool done = false;
		if (Locator::saveGameSystem::has_value())
		{
			auto& saves = Locator::saveGameSystem::value();
			done = saving ? saves.Save(slot, u"Testbed") : saves.Load(slot);
		}
		Log(fmt::format("{:.1f}s: {} slot {}: {}", _seconds, saving ? "save into" : "load from", slot,
		                done ? "done" : "failed"));
		return true;
	}
	if (command.kind == Kind::PlayLogoEffect)
	{
		if (_stage != nullptr)
		{
			_stage->PlayLogoEffect();
		}
		Log(fmt::format("{:.1f}s: the logo effect played", _seconds));
		return true;
	}
	if (command.kind == Kind::ContinueGame)
	{
		const bool loaded = _stage != nullptr && _stage->ContinueFromExitSave();
		Log(fmt::format("{:.1f}s: continue from the save on exit: {}", _seconds,
		                loaded ? "loaded, the menu shows" : "a new game"));
		return true;
	}
	if (command.kind == Kind::QuickSave)
	{
		// As the key: the key checks the rules, and the command saves at the next turn
		const bool sent = Locator::saveGameSystem::has_value() && Locator::playerCommandSystem::has_value() &&
		                  Locator::saveGameSystem::value().PressQuickSave();
		if (sent)
		{
			Locator::playerCommandSystem::value().Submit(player_commands::QuickSave {});
		}
		Log(fmt::format("{:.1f}s: quick save: {}", _seconds, sent ? "sent" : "refused"));
		return true;
	}
	if (command.kind == Kind::SetTownBeliefInRival)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto& towns = registry.Context().towns;
		if (const auto town = towns.find(k_ScenarioTownId); town != towns.end() && registry.Valid(town->second))
		{
			if (auto* impression = registry.TryGet<ecs::components::TownImpression>(town->second))
			{
				magic::town_belief::SetInPlayer(impression->belief, PlayerNames::PLAYER_TWO, command.amount);
			}
		}
		Log(fmt::format("{:.1f}s: the town believes {:.2f} in the second player", _seconds, command.amount));
		return true;
	}
	if (command.kind == Kind::GiveLandTown)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto id = ecs::script_find::TownIdFromScript(static_cast<float>(command.value));
		const auto& towns = registry.Context().towns;
		auto* impression = [&]() -> ecs::components::TownImpression* {
			const auto town = towns.find(id);
			return town != towns.end() && registry.Valid(town->second)
			           ? registry.TryGet<ecs::components::TownImpression>(town->second)
			           : nullptr;
		}();
		if (impression != nullptr)
		{
			for (size_t i = 0; i < magic::town_belief::k_PlayerCount; ++i)
			{
				const auto other = static_cast<PlayerNames>(i);
				magic::town_belief::Set(impression->belief, other, other == command.player ? command.amount : 0.0f);
			}
		}
		Log(fmt::format("{:.1f}s: the land's town {} believes {:.2f} in the player{}", _seconds, command.value, command.amount,
		                impression != nullptr ? "" : " (no such town)"));
		return true;
	}
	if (command.kind == Kind::EndGuidanceWaits)
	{
		if (Locator::guidanceSystem::has_value())
		{
			Locator::guidanceSystem::value().EndWaits();
		}
		Log(fmt::format("{:.1f}s: the guidance's waits are over", _seconds));
		return true;
	}
	if (command.kind == Kind::RunHelpMessage)
	{
		const bool started =
		    Locator::helpMessageSystem::has_value() && Locator::helpMessageSystem::value().RunMessageSet(command.value);
		Log(fmt::format("{:.1f}s: the help message set {} {}", _seconds, command.value, started ? "runs" : "doesn't run"));
		return true;
	}
	if (command.kind == Kind::DestroyTemple)
	{
		// The scenario's temple, or the land's temple of the god of the slot when the scenario made no temples
		std::optional<entt::entity> temple;
		if (command.value < _temples.size())
		{
			temple = _temples.at(command.value);
		}
		else if (const auto god = player_slots::PlayerOfSlot(command.value); _temples.empty() && god.has_value())
		{
			Locator::entitiesRegistry::value().Each<const ecs::components::Temple>(
			    [&temple, god](entt::entity entity, const ecs::components::Temple& each) {
				    if (each.owner == *god)
				    {
					    temple = entity;
				    }
			    });
		}
		const bool known = temple.has_value();
		if (known && Locator::templeDestructionSystem::has_value())
		{
			Locator::templeDestructionSystem::value().Start(*temple);
		}
		Log(fmt::format("{:.1f}s: temple {} {}", _seconds, command.value, known ? "starts being destroyed" : "isn't there"));
		return true;
	}
	if (command.kind == Kind::MakeTemple)
	{
		// The temple comes into being after the land started, as a land script makes a citadel
		const auto at = MapPoint(_middle, command.point);
		const glm::vec3 position {at.x, Locator::terrainSystem::value().GetHeightAt(at), at.y};
		_temples.push_back(
		    ecs::archetypes::CitadelArchetype::Create(position, command.player, command.amount, glm::vec3(1.0f)));
		Log(fmt::format("{:.1f}s: a temple comes into being at ({:.0f}, {:.0f})", _seconds, at.x, at.y));
		return true;
	}
	if (command.kind == Kind::LookAtTempleScroll)
	{
		if (Locator::temple::has_value())
		{
			Locator::temple::value().LookAtScroll(command.value);
		}
		Log(fmt::format("{:.1f}s: the temple's camera looks at scroll {}", _seconds, command.value));
		return true;
	}
	if (command.kind == Kind::TempleFreeCamera)
	{
		if (Locator::temple::has_value())
		{
			Locator::temple::value().SetFreeCamera(command.value != 0);
		}
		Log(fmt::format("{:.1f}s: the free camera in the temple is {}", _seconds, command.value != 0 ? "on" : "off"));
		return true;
	}
	if (command.kind == Kind::InfiniteInfluenceCheat)
	{
		if (Locator::debugCheatSystem::has_value())
		{
			Locator::debugCheatSystem::value().Set(command.player, debug_cheats::Cheat::InfiniteInfluence, command.value != 0);
		}
		Log(fmt::format("{:.1f}s: the cheat of infinite influence is {}", _seconds, command.value != 0 ? "on" : "off"));
		return true;
	}
	if (command.kind == Kind::LoadGeneratedLand)
	{
		// The player of the command is the last player of the land
		const auto players = static_cast<int32_t>(command.player) + 1;
		// The object gives the type of the land plus 1, and the seed picks the type for object 0
		const auto landType = static_cast<int32_t>(command.object) - 1;
		const bool archipelago = landType == generated_land::k_ArchipelagoType;
		// The game's own mind file takes the place of the creature that the profile keeps
		if (!command.mindFile.empty() && Locator::creatureCarryOverSystem::has_value())
		{
			const auto path =
			    Locator::filesystem::value().GetPath<filesystem::Path::CreatureMind>(true) / std::string(command.mindFile);
			auto mind = std::make_shared<creaturemind::MindFileData>();
			if (creaturemind::ReadFile(path, *mind) == creaturemind::MindResult::Success)
			{
				// The game is played as the profile picked now, so that the start of a skirmish keeps the mind file
				auto& carryOver = Locator::creatureCarryOverSystem::value();
				carryOver.StartGame();
				carryOver.Keep(std::move(mind));
			}
		}
		const bool loaded = Locator::landSystem::has_value() &&
		                    Locator::landSystem::value().LoadGeneratedLand({.seed = static_cast<uint64_t>(command.value),
		                                                                    .players = players,
		                                                                    .landType = landType,
		                                                                    .archipelago = archipelago ? 1 : 0});
		// The creatures of the testbed went with it. The commands and the checks name the creature of player one.
		if (loaded)
		{
			_creatures.clear();
			_slotCreatures.clear();
			_onLoadedLand = true;
		}
		Log(fmt::format("{:.1f}s: generated land {}: {}", _seconds, command.value, loaded ? "loaded" : "not loaded"));
		return true;
	}
	if (command.kind == Kind::HumansJoin)
	{
		// The land of a network session waits for its humans, and then player one joins
		const bool joined = Locator::computerPlayerSystem::has_value();
		if (joined)
		{
			constexpr std::array k_Humans {PlayerNames::PLAYER_ONE};
			auto& minds = Locator::computerPlayerSystem::value();
			minds.WaitForHumans({});
			minds.HumansJoined(k_Humans);
		}
		Log(fmt::format("{:.1f}s: player one joins: {}", _seconds, joined ? "joined" : "no computer players"));
		return true;
	}
	if (command.kind == Kind::LoadMapLand)
	{
		// The land loads as the story land of a scenario loads, with its scripts from the start
		const auto& fileSystem = Locator::filesystem::value();
		const auto path = network_land::PathOf(command.land, fileSystem.GetPath<filesystem::Path::Scripts>());
		const bool loaded = path.has_value() && Locator::landSystem::has_value() &&
		                    Locator::landSystem::value().LoadMapWithFreshScripts(*path, land_change::Kind::NewGame);
		Log(fmt::format("{:.1f}s: land {}: {}", _seconds, command.land, loaded ? "loaded" : "not loaded"));
		return true;
	}
	if (command.kind == Kind::ZoomToTempleCaveTarget)
	{
		if (Locator::temple::has_value())
		{
			Locator::temple::value().ZoomToCaveTarget(command.value);
		}
		Log(fmt::format("{:.1f}s: the temple's camera zooms to target {} of the creature's room", _seconds, command.value));
		return true;
	}
	if (command.kind == Kind::LookAtSaveGamePicture)
	{
		if (Locator::temple::has_value())
		{
			Locator::temple::value().LookAtSaveGamePicture(static_cast<uint32_t>(command.value));
		}
		Log(fmt::format("{:.1f}s: the temple's camera looks at the picture of save slot {}", _seconds, command.value));
		return true;
	}
	if (command.kind == Kind::ReadTip)
	{
		// A sign far under the land, tapped once by the player
		const auto text = static_cast<uint32_t>(command.value);
		const auto category = static_cast<uint32_t>(std::lround(command.amount));
		const bool read = Locator::scriptHighlightSystem::has_value();
		if (read)
		{
			auto& highlights = Locator::scriptHighlightSystem::value();
			const auto sign =
			    highlights.Create(static_cast<uint32_t>(HighlightInfo::DidYouKnowSign), {0.0f, -1000.0f, 0.0f}, 0);
			highlights.SetProperties(sign, text, category);
			highlights.Tap(sign, true);
		}
		Log(fmt::format("{:.1f}s: tip {} of category {} {}", _seconds, text, category, read ? "read" : "not read"));
		return true;
	}
	if (command.kind == Kind::RunText)
	{
		// Not alone on its line, as the lessons' texts are shown. A text can wait for a click.
		const int32_t withInteraction = command.waitsForClick ? 1 : 0;
		const bool shown =
		    Locator::helpTextSystem::has_value() && Locator::helpTextSystem::value().IsStarted() &&
		    Locator::helpTextSystem::value().RunText(false, static_cast<uint32_t>(command.value), withInteraction);
		Log(fmt::format("{:.1f}s: help text {} {}", _seconds, command.value, shown ? "shown" : "not shown"));
		return true;
	}
	if (command.kind == Kind::PlayHandDemo)
	{
		if (Locator::handDemoSystem::has_value())
		{
			Locator::handDemoSystem::value().Play(command.handDemo, 0, false, false);
			// The demonstration's pointer is not over the debug windows of the testbed: they would take its moves
			KeepDebugWindowsOffTheMouse(true);
			_demoOwnsPointer = true;
		}
		Log(fmt::format("{:.1f}s: the hand demonstration {} plays", _seconds, command.handDemo));
		return true;
	}
	if (command.kind == Kind::FlyToBookmark)
	{
		const auto at = MapPoint(_middle, command.point);
		const glm::vec3 focus {at.x, Locator::terrainSystem::value().GetHeightAt(at), at.y};
		const glm::vec3 origin = focus + glm::vec3(0.0f, 50.0f, -80.0f);
		// The number key of the bookmark flies the camera. With no bookmarks, the camera flies as the key would fly it.
		if (Locator::cameraBookmarkSystem::has_value())
		{
			auto& bookmarks = Locator::cameraBookmarkSystem::value();
			bookmarks.SetBookmark(static_cast<size_t>(command.value), focus, std::nullopt, origin);
			bookmarks.JumpTo(static_cast<size_t>(command.value));
		}
		else
		{
			Locator::camera::value().GetModel().SetFlight(origin, focus, camera_fly::k_BookmarkRise);
		}
		Log(fmt::format("{:.1f}s: the camera flies to bookmark {} at ({:.0f}, {:.0f}, {:.0f})", _seconds, command.value + 1,
		                focus.x, focus.y, focus.z));
		return true;
	}
	if (command.kind == Kind::TabToTown)
	{
		if (Locator::cameraBookmarkSystem::has_value())
		{
			Locator::cameraBookmarkSystem::value().FlyToNextTown(std::nullopt);
		}
		Log(fmt::format("{:.1f}s: the player presses the Tab key", _seconds));
		return true;
	}
	if (command.kind == Kind::SetInterfaceLevel)
	{
		if (Locator::cameraHelpSystem::has_value())
		{
			auto& help = Locator::cameraHelpSystem::value().Get();
			const bool known = help.SetInterfaceLevel(static_cast<int32_t>(command.value));
			if (known && Locator::playerSystem::has_value())
			{
				script::interface_levels::Apply(
				    Locator::entitiesRegistry::value(),
				    Locator::playerSystem::value().FindPlayer(PlayerNames::PLAYER_ONE).value_or(entt::null),
				    static_cast<int32_t>(command.value));
			}
			Log(fmt::format("{:.1f}s: the interface level is {}{}, the hand reaches {:.0f}", _seconds, command.value,
			                known ? "" : " (a level the game does not know)", help.handReach));
		}
		return true;
	}
	if (command.kind == Kind::PlayIntroFilm)
	{
		if (Locator::videoSystem::has_value())
		{
			auto& videos = Locator::videoSystem::value();
			videos.Play("Data/INTRO.bik");
			videos.ScheduleIntro();
		}
		Log(fmt::format("{:.1f}s: the intro film plays", _seconds));
		return true;
	}
	if (command.kind == Kind::PlayFallingSpellFilm)
	{
		// The script's film starts and the script's fade goes at once
		if (Locator::videoSystem::has_value())
		{
			Locator::videoSystem::value().StartFallingSpell();
		}
		if (Locator::cinematicDirectorSystem::has_value())
		{
			Locator::cinematicDirectorSystem::value().FadeBackToNormal(0);
		}
		Log(fmt::format("{:.1f}s: the falling spell's film starts", _seconds));
		return true;
	}
	if (command.kind == Kind::WideScreen)
	{
		// Held by a script, as the land's scripts hold them, under a number no script task has: a task of that number
		// stopping would take the bars away with it
		constexpr uint32_t k_ScriptOwner = std::numeric_limits<uint32_t>::max();
		if (Locator::cinematicDirectorSystem::has_value())
		{
			Locator::cinematicDirectorSystem::value().SetWideScreen(command.value != 0, k_ScriptOwner);
		}
		Log(fmt::format("{:.1f}s: the cinema bars slide {}", _seconds, command.value != 0 ? "in" : "out"));
		return true;
	}
	if (command.kind == Kind::ScriptFade)
	{
		const auto seconds = static_cast<int8_t>(std::lround(command.amount));
		if (Locator::cinematicDirectorSystem::has_value())
		{
			auto& director = Locator::cinematicDirectorSystem::value();
			if (command.value != 0)
			{
				director.FadeTo(0, 0, 0, seconds);
			}
			else
			{
				director.FadeBackToNormal(seconds);
			}
		}
		Log(fmt::format("{:.1f}s: the script's fade goes {} over {} s", _seconds, command.value != 0 ? "to black" : "back",
		                seconds));
		return true;
	}
	if (command.kind == Kind::ScriptScreenText)
	{
		if (Locator::cinematicDirectorSystem::has_value())
		{
			const std::u16string words(command.action.begin(), command.action.end());
			Locator::cinematicDirectorSystem::value().WriteText(
			    words, command.point, glm::vec2(command.velocity.x, command.velocity.y), command.amount, 0.0f);
		}
		Log(fmt::format("{:.1f}s: a script writes \"{}\" across the screen", _seconds, command.action));
		return true;
	}
	// With a value of 1, the scenario's object catches fire, with or without a creature. With a value of 2, it catches
	// at the most heat of its fire, so that it burns for a time.
	if (command.kind == Kind::SetAlight && (command.value == 1 || command.value == 2))
	{
		const auto burning = ObjectAt(command.object);
		if (Locator::fireSystem::has_value() && burning.has_value())
		{
			Locator::fireSystem::value().SetOnFire(*burning, command.value == 2 ? 1.0f : 0.0f);
		}
		Log(fmt::format("{:.1f}s: object {} {}", _seconds, command.object,
		                Locator::fireSystem::has_value() && burning.has_value() ? "alight" : "no fire"));
		return true;
	}
	// With a value of 3, the first worship site catches fire at the most heat of its fire
	if (command.kind == Kind::SetAlight && command.value == 3)
	{
		auto site = entt::entity {entt::null};
		Locator::entitiesRegistry::value().Each<const ecs::components::WorshipSite>(
		    [&site](entt::entity entity, const ecs::components::WorshipSite&) {
			    if (site == entt::null)
			    {
				    site = entity;
			    }
		    });
		const bool alight = Locator::fireSystem::has_value() && site != entt::null;
		if (alight)
		{
			Locator::fireSystem::value().SetOnFire(site, 1.0f);
		}
		Log(fmt::format("{:.1f}s: the worship site {}", _seconds, alight ? "alight" : "no fire"));
		return true;
	}
	return false;
}

void Runner::GiveSceneryCommand(const Command& command)
{
	const auto object = ObjectAt(command.object);
	if (!object.has_value() || !Locator::animatedStaticSystem::has_value())
	{
		Log(fmt::format("{:.1f}s: no such object", _seconds));
		return;
	}
	auto& scenery = Locator::animatedStaticSystem::value();
	if (command.kind == Kind::SetOpenClose)
	{
		const bool done = scenery.SetOpenState(*object, static_cast<int32_t>(command.value));
		Log(fmt::format("{:.1f}s: {} object {}{}", _seconds, command.value == 1 ? "opened" : "closed", command.object,
		                done ? "" : ", which isn't animated scenery"));
		return;
	}
	// As the hand gives it: laid in the plinth, the stone is used up, leaving its ghost
	const auto plinth = ObjectAt(command.value);
	if (plinth.has_value() && scenery.LayGateStone(*plinth, *object))
	{
		ecs::world_objects::LeaveGhost(*object);
		ecs::world_objects::Remove(*object);
		Log(fmt::format("{:.1f}s: object {} laid in the plinth, now worth {}", _seconds, command.object,
		                scenery.GateStoneValue(*plinth).value_or(0)));
		return;
	}
	Log(fmt::format("{:.1f}s: object {} isn't taken by object {}", _seconds, command.object, command.value));
}

std::string Runner::PlayBoatFilm(const Command& command) const
{
	if (!Locator::boatLaunchSystem::has_value() || !Locator::terrainSystem::has_value())
	{
		return "no boat film";
	}
	const auto dock = MapPoint(_middle, command.point);
	// The sailing clip starts the boat about 67 metres west and 59 south of where it is played from: played from there,
	// the boat sets off from the lake's north-east corner and crosses it to the south west
	constexpr glm::vec2 k_SailingClipStart {-67.3f, -59.4f};
	const auto corner = flat_land::k_LakeCentre + flat_land::k_LakeHalfExtent;
	const auto sailing = corner - k_SailingClipStart;
	const ecs::systems::BoatLaunchSystemInterface::Places places {
	    .dock = {dock.x, Locator::terrainSystem::value().GetHeightAt(dock), dock.y},
	    .sailingStart = {sailing.x, 0.0f, sailing.y},
	};
	Locator::boatLaunchSystem::value().Play(places);
	return fmt::format("the explorers' boat film plays from ({:.0f}, {:.0f})", dock.x, dock.y);
}

std::string Runner::RecordChallenge(const Command& command) const
{
	if (!Locator::terrainSystem::has_value())
	{
		return "no land";
	}
	// The camera is put over the place first, and the picture is of the frame drawn from there
	const auto at = MapPoint(_middle, command.point);
	const auto focus = glm::vec3(at.x, Locator::terrainSystem::value().GetHeightAt(at), at.y);
	const auto position = focus + glm::vec3(0.0f, 50.0f, 70.0f);
	auto& camera = Locator::camera::value();
	camera.SetOrigin(position);
	camera.SetFocus(focus);
	script::challenge_snapshots::Snapshot snapshot;
	snapshot.challenge = static_cast<uint32_t>(command.value);
	snapshot.reminderScript = "";
	snapshot.success = command.amount;
	snapshot.alignment = command.alignment;
	snapshot.position = position;
	snapshot.focus = focus;
	snapshot.quest = command.ctrl;
	// The title is the number of a help text. The dedicated server has no game interface, so it reads the names from
	// the same text scripts. Thus the server and the game record the same title.
	const auto* shown = _stage != nullptr ? _stage->GetTexts() : nullptr;
	const auto loaded = shown == nullptr ? std::optional(gui::LoadGameTexts()) : std::nullopt;
	const auto& texts = shown != nullptr ? *shown : *loaded;
	if (const auto number = HelpTextNumber(texts.GetHelpNames(), command.title); number.has_value())
	{
		snapshot.title = *number;
	}
	chlapi::CHLApi::RecordChallenge(snapshot, script::challenge_snapshots::Call::Start);
	return fmt::format("challenge {} ({}), {:.0f}% done{}", command.value, command.title, command.amount * 100.0f,
	                   command.ctrl ? ", a quest" : "");
}

std::string Runner::GiveAdvisorCommand(const Command& command) const
{
	if (!Locator::advisorSystem::has_value())
	{
		return "no advisors";
	}
	auto& control = Locator::advisorSystem::value().GetController();
	// The scripts name the good advisor 1 and the evil one 2
	const int32_t type = command.value == 0 ? 1 : 2;
	const auto* const who = command.value == 0 ? "the good advisor" : "the evil advisor";
	using Action = Command::AdvisorAction;
	switch (command.advisor)
	{
	case Action::Out:
		control.SpiritEject(type, false);
		return fmt::format("{} comes out", who);
	case Action::Appear:
		control.SpiritEject(type, true);
		return fmt::format("{} appears", who);
	case Action::Home:
		control.SpiritHome(type, false);
		return fmt::format("{} goes home", who);
	case Action::Vanish:
		control.SpiritHome(type, true);
		return fmt::format("{} vanishes", who);
	case Action::Cling:
		control.SpiritCling(type, command.point.x, command.point.y);
		return fmt::format("{} clings at ({:.2f}, {:.2f})", who, command.point.x, command.point.y);
	case Action::Fly:
		control.SpiritFly(type, command.point.x, command.point.y);
		return fmt::format("{} flies to ({:.2f}, {:.2f})", who, command.point.x, command.point.y);
	case Action::PointOnScreen:
	{
		const auto& screen = control.GetScreen();
		control.SpiritScreenPoint(type, glm::ivec2(static_cast<int32_t>(static_cast<float>(screen.width) * command.point.x),
		                                           static_cast<int32_t>(static_cast<float>(screen.height) * command.point.y)));
		return fmt::format("{} points at ({:.2f}, {:.2f}) on the screen", who, command.point.x, command.point.y);
	}
	case Action::PointAtLand:
	case Action::LookAtLand:
	{
		const auto at = MapPoint(_middle, command.point);
		const float height = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(at) : 0.0f;
		const glm::vec3 position(at.x, height, at.y);
		if (command.advisor == Action::LookAtLand)
		{
			control.SpiritLookAtPosition(type, position);
			return fmt::format("{} looks at ({:.0f}, {:.0f})", who, at.x, at.y);
		}
		control.SpiritPointPosition(type, position, command.gentle);
		return fmt::format("{} points at ({:.0f}, {:.0f}){}", who, at.x, at.y, command.gentle ? " out in the world" : "");
	}
	case Action::PointAtObject:
	{
		const auto object = ObjectAt(command.object);
		if (!object.has_value())
		{
			return fmt::format("{} has no object to point at", who);
		}
		control.SpiritPointObject(type, entt::to_integral(*object), command.gentle);
		return fmt::format("{} points at object {}", who, command.object);
	}
	case Action::PlayAnim:
		control.SpiritPlayAnim(type, command.point.x, command.point.y, command.anim, command.amount);
		return fmt::format("{} plays {}", who, help::spirits::AnimName(command.anim));
	case Action::Feel:
		control.Dude(type == 1 ? help::spirits::k_GoodDude : help::spirits::k_EvilDude).SetEmotion(command.anim, 1.0f);
		return fmt::format("{} feels {}", who, help::spirits::EmotionName(command.anim));
	}
	return "";
}
