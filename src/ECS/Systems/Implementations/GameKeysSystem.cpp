/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "GameKeysSystem.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include <SDL.h>
#include <spdlog/spdlog.h>

#include "3D/TempleInteriorInterface.h"
#include "3D/TempleRoom.h"
#include "Camera/Camera.h"
#include "Commands/PlayerCommands.h"
#include "Common/DeveloperToolsGate.h"
#include "Common/Platform.h"
#include "Creature/LeashKeys.h"
#include "Debug/DebugGuiInterface.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Sky.h"
#include "ECS/GameSpeed.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/NightSkySystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SkySystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "ECS/Systems/WaterWakeSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "EngineConfig.h"
#include "Game.h"
#include "GameDetail.h"
#include "Graphics/NightSky.h"
#include "Graphics/RendererInterface.h"
#include "Graphics/Underwater.h"
#include "Input/DeveloperKeys.h"
#include "Input/GameActionMapInterface.h"
#include "Input/KeyBindings.h"
#include "Input/PlatformKeys.h"
#include "Input/ShortcutKeys.h"
#include "Locator.h"
#include "Temple/TempleKeys.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using openblack::game_detail::LocalInputPlayer;

namespace
{
/// EXPERIMENT (not for merge): the night sky's debug keys, F12 with a modifier while the experiment is on:
/// - Shift: an eclipse of the moon now, which takes two minutes;
/// - Control: a storm of meteors for a minute;
/// - Alt: the next night to show (night_sky::Showcases), which sets the date and the hour;
/// - Control and Shift: the next choice of the moon's halo and coronae;
/// - Control and Alt: the next strength of the glow of the villages;
/// - Shift and Alt: ten times more satellites, or back.
void NightSkyKey(uint16_t mod)
{
	if (!Locator::nightSkySystem::has_value())
	{
		return;
	}
	auto& night = Locator::nightSkySystem::value();
	const bool shift = (mod & KMOD_SHIFT) != 0;
	const bool control = (mod & KMOD_CTRL) != 0;
	const bool alt = (mod & KMOD_ALT) != 0;
	const auto log = spdlog::get("graphics");
	if (control && shift)
	{
		const auto next = static_cast<MoonOpticsChoice>((static_cast<int>(night.GetMoonOptics()) + 1) % 4);
		night.SetMoonOptics(next);
		constexpr std::array<std::string_view, 4> k_Names {"as the weather gives them", "the halo", "the coronae",
		                                                   "the halo and the coronae"};
		SPDLOG_LOGGER_INFO(log, "Night sky: the moon's optics: {}", k_Names.at(static_cast<size_t>(next)));
	}
	else if (control && alt)
	{
		const float glow = night.GetTownGlow() >= 0.99f ? 0.0f : night.GetTownGlow() + 0.5f;
		night.SetTownGlow(glow);
		SPDLOG_LOGGER_INFO(log, "Night sky: the glow of the villages: {}", glow);
	}
	else if (shift && alt)
	{
		night.SetManySatellites(!night.HasManySatellites());
		SPDLOG_LOGGER_INFO(log, "Night sky: {} satellites", night.HasManySatellites() ? "ten times more" : "the usual");
	}
	else if (shift)
	{
		night.TriggerLunarEclipse();
	}
	else if (control)
	{
		night.StartMeteorBurst();
	}
	else if (alt && Locator::skySystem::has_value())
	{
		const auto& showcase = graphics::night_sky::Showcases()[night.NextShowcase()];
		auto& registry = Locator::entitiesRegistry::value();
		if (auto* moon = registry.TryGet<ecs::components::Moon>(Locator::skySystem::value().GetMoon()); moon != nullptr)
		{
			moon->dateOverride = showcase.unixDay != 0 ? std::optional(showcase.unixDay) : std::nullopt;
			moon->passedDays = 0;
			moon->lastHour = -1.0f;
		}
		Locator::skyClockSystem::value().SetTime(showcase.hour);
		SPDLOG_LOGGER_INFO(log, "Night sky: {} at {:.1f}", showcase.name, showcase.hour);
	}
}
} // namespace

bool GameKeysSystem::KeyDown(const SDL_Event& event, bool inTemple)
{
	// Out of the temple, an action of the options screen that has the key and its modifier comes first. In the temple
	// the keys do other things.
	const auto binding = inTemple ? input::KeyDownBinding::None : BindingOfKeyDown(event);
	// EXPERIMENT (not for merge): while the water experiment is on, F9 is the key of the experiment and not the key of
	// the action that zooms to the library. With the experiment off, F9 does the work of the original game.
	if (event.key.keysym.sym == SDLK_F9 && Locator::underwaterSystem::has_value() &&
	    Locator::underwaterSystem::value().IsEnabled())
	{
		return ProcessKeyPress(event, input::KeyDownBinding::None);
	}
	if (binding == input::KeyDownBinding::TakesKey)
	{
		return true;
	}
	// The M key opens the miracle selection, and the R key calls the last miracle again
	if ((event.key.keysym.scancode == SDL_SCANCODE_M || event.key.keysym.scancode == SDL_SCANCODE_R) && !inTemple &&
	    Locator::gestureSystem::has_value())
	{
		auto& gestures = Locator::gestureSystem::value();
		if (event.key.keysym.scancode == SDL_SCANCODE_M)
		{
			gestures.OpenSelectionByKey(LocalInputPlayer());
		}
		else
		{
			gestures.RepeatMiracleByKey(LocalInputPlayer());
		}
		return true;
	}
	return ProcessKeyPress(event, binding);
}

input::KeyDownBinding GameKeysSystem::BindingOfKeyDown(const SDL_Event& event)
{
	// Escape does its work before the actions get the key
	if (event.key.keysym.sym == SDLK_ESCAPE || !Locator::gameActionSystem::has_value())
	{
		return input::KeyDownBinding::None;
	}
	const auto blocked = Locator::cameraHelpSystem::has_value() ? Locator::cameraHelpSystem::value().Get().BlockedActions()
	                                                            : input::BindableActionMap::NONE;
	const bool scriptHoldsScreen =
	    Locator::cinematicDirectorSystem::has_value() && !Locator::cinematicDirectorSystem::value().IsInterfaceActive();
	return input::KeyDownBindingFor(Locator::gameActionSystem::value().GetKeyBindings(), event.key.keysym.scancode,
	                                event.key.keysym.mod, blocked, scriptHoldsScreen);
}

bool GameKeysSystem::ProcessKeyPress(const SDL_Event& event, input::KeyDownBinding binding)
{
	auto& window = Locator::windowing::value();
	auto& camera = Locator::camera::value();
	switch (event.key.keysym.sym)
	{
	case SDLK_ESCAPE:
		// Not while a script has the cinema bars in for its scene
		if (!Locator::cinematicDirectorSystem::value().IsInterfaceActive())
		{
			break;
		}
		return false;
	case SDLK_f:
		// A key that the player bound to an action of the game stays the game's
		if (Locator::config::value().background ||
		    input::developer_keys::GameUsesKey(Locator::gameActionSystem::value().GetKeyBindings(), k_Platform,
		                                       event.key.keysym.scancode, event.key.keysym.mod))
		{
			break;
		}
		window.SetDisplayMode(windowing::DisplayMode::Fullscreen);
		break;
	case SDLK_p:
		// The game pauses only with no Shift, Ctrl or Alt held
		if ((event.key.keysym.mod & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT)) == 0)
		{
			Locator::time::value().SetPlayerPause(!Locator::time::value().IsPaused());
		}
		break;
	// EXPERIMENT (not for merge): F9 puts the camera under the sea by the shore of the first land; shift and F9
	// turn the experiment's water on or off; control and F9 turn off its effects one at a time, to measure them;
	// control, alt and F9 turn them off the other way round; alt and F9 step through its quality tiers; shift,
	// alt and F9 change the cover of the volumetric clouds; control, shift and F9 change the aurora between its
	// pass at half size and its full march; control, shift, alt and F9 show the noctilucent clouds at full
	// strength or as the night has them
	case SDLK_F9:
		if (Locator::underwaterSystem::has_value())
		{
			auto& underwater = Locator::underwaterSystem::value();
			if ((event.key.keysym.mod & KMOD_SHIFT) != 0 && (event.key.keysym.mod & KMOD_CTRL) != 0 &&
			    (event.key.keysym.mod & KMOD_ALT) != 0)
			{
				// The noctilucent clouds at full strength, or back to the night's own
				const bool forced = underwater.GetNoctilucentOverride().has_value();
				underwater.SetNoctilucentOverride(forced ? std::nullopt : std::optional(1.0f));
				SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Underwater experiment: noctilucent clouds {}",
				                   forced ? "of the night" : "at full strength");
			}
			else if ((event.key.keysym.mod & KMOD_SHIFT) != 0 && (event.key.keysym.mod & KMOD_ALT) != 0)
			{
				// The next debug choice of the volumetric clouds' cover
				underwater.CycleCloudCover();
			}
			else if ((event.key.keysym.mod & KMOD_SHIFT) != 0 && (event.key.keysym.mod & KMOD_CTRL) != 0)
			{
				// The aurora's full march at the screen's full size, to compare it with its pass at half size
				underwater.SetAuroraFullSize(!underwater.IsAuroraFullSize());
			}
			else if ((event.key.keysym.mod & KMOD_SHIFT) != 0)
			{
				underwater.SetEnabled(!underwater.IsEnabled());
			}
			else if ((event.key.keysym.mod & KMOD_CTRL) != 0 && (event.key.keysym.mod & KMOD_ALT) != 0)
			{
				// Back through the effects: the newest effects are a step or two from none
				underwater.CycleEffectOffBack();
			}
			else if ((event.key.keysym.mod & KMOD_CTRL) != 0)
			{
				underwater.CycleEffectOff();
			}
			else if ((event.key.keysym.mod & KMOD_ALT) != 0)
			{
				underwater.CycleQuality();
			}
			else if (underwater.IsEnabled())
			{
				camera.Place(graphics::underwater::k_ShoreEye, graphics::underwater::k_ShoreFocus);
			}
		}
		break;
	// EXPERIMENT (not for merge): F10 starts the camera's tour above and under the sea by the shore; shift and F10
	// the tour out along the sea bed; control and F10 bring a storm for forty seconds; alt and F10 drop the mobile
	// objects near the camera's focus into the physics
	case SDLK_F10:
		if (Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled())
		{
			auto& underwater = Locator::underwaterSystem::value();
			const bool shift = (event.key.keysym.mod & KMOD_SHIFT) != 0;
			// Shift, alt and F10 throw the things near the focus into the water; shift, control and F10
			// play the explorers' boat film, for the wakes, the splashes and the hulls
			const bool control = (event.key.keysym.mod & KMOD_CTRL) != 0;
			if (shift && !control && (event.key.keysym.mod & KMOD_ALT) != 0 && Locator::waterWakeSystem::has_value())
			{
				Locator::waterWakeSystem::value().DropDebugThings();
			}
			else if ((event.key.keysym.mod & KMOD_CTRL) != 0 && (event.key.keysym.mod & KMOD_ALT) != 0 &&
			         Locator::waterWakeSystem::has_value())
			{
				// Control, alt and F10 drop the things near the focus in a row from 15 units; with shift, from 3
				Locator::waterWakeSystem::value().DropDebugRow(shift ? 3.0f : 15.0f);
			}
			else if (shift && (event.key.keysym.mod & KMOD_CTRL) != 0 && Locator::waterWakeSystem::has_value())
			{
				Locator::waterWakeSystem::value().PlayDebugBoat();
			}
			else if ((event.key.keysym.mod & KMOD_CTRL) != 0)
			{
				underwater.StartDebugStorm();
			}
			else if ((event.key.keysym.mod & KMOD_ALT) != 0)
			{
				underwater.DropDebugFloaters();
			}
			else
			{
				underwater.StartTour((event.key.keysym.mod & KMOD_SHIFT) != 0 ? graphics::underwater::Tour::FarSeabed
				                                                              : graphics::underwater::Tour::Shore);
			}
		}
		break;
	// EXPERIMENT (not for merge): with the experiment's water on, control, alt and F11 show each part of the day sky in
	// turn (day_sky::ShowcaseStep). With shift too, they start an eclipse of the sun for 90 seconds, or stop it.
	case SDLK_F11:
		if (Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled() &&
		    (event.key.keysym.mod & KMOD_CTRL) != 0 && (event.key.keysym.mod & KMOD_ALT) != 0)
		{
			auto& underwater = Locator::underwaterSystem::value();
			if ((event.key.keysym.mod & KMOD_SHIFT) != 0)
			{
				const bool running = underwater.GetStartedEclipse().has_value();
				underwater.StartEclipse(running ? std::nullopt
				                                : std::optional(graphics::solar_eclipse::Trigger {.seconds = 90.0}));
				SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Day sky: the eclipse of the sun {}", running ? "stops" : "starts");
			}
			else
			{
				auto& controls = underwater.GetDaySkyControls();
				controls = graphics::day_sky::ShowcaseStep(static_cast<uint8_t>(controls.showcase + 1));
				SPDLOG_LOGGER_INFO(spdlog::get("graphics"), "Day sky: {}", graphics::day_sky::ShowcaseName(controls.showcase));
			}
		}
		break;
	// EXPERIMENT (not for merge): with the experiment's water on, F12 makes the hand tap the water where the middle of
	// the view meets the sea's level, to show the splash. With a modifier, F12 controls the night sky (NightSkyKey).
	case SDLK_F12:
		if (Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled() &&
		    (event.key.keysym.mod & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT)) != 0)
		{
			NightSkyKey(event.key.keysym.mod);
		}
		else if (Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled() &&
		         Game::Instance() != nullptr)
		{
			const auto origin = camera.GetOrigin();
			const auto forward = camera.GetForward();
			const float level = Locator::underwaterSystem::value().GetSeaLevel();
			Game::Instance()->DebugTapWater(forward.y < -0.01f ? origin + forward * ((level - origin.y) / forward.y)
			                                                   : camera.GetFocus());
		}
		break;
	default:
	{
		namespace keys = input::platform_keys;
		const auto key = event.key.keysym.sym;
		const auto mod = event.key.keysym.mod;
		const keys::Modifiers held {
		    .shift = (mod & KMOD_SHIFT) != 0,
		    .ctrl = (mod & KMOD_CTRL) != 0,
		    .alt = (mod & KMOD_ALT) != 0,
		};
		// F1 is the game's Help key, so the renderer's statistics are on another key. It is a debug key: a build
		// without the developer tools, and a live network game, ignore it. A key that the player bound to an
		// action of the game stays the game's.
		if (key == keys::RendererStatisticsKey(k_Platform))
		{
			if (developer_tools::Allowed(developer_tools::Action::DebugKey) &&
			    !input::developer_keys::GameUsesKey(Locator::gameActionSystem::value().GetKeyBindings(), k_Platform,
			                                        event.key.keysym.scancode, mod))
			{
				// With Ctrl and Shift, the key makes the graphics device again, to test the recovery from a lost
				// device
				auto& renderer = Locator::rendererInterface::value();
				if (keys::IsDeviceRestoreKey(k_Platform, key, held))
				{
					renderer.RequestDeviceRestore(graphics::device_restore::Request::MakeAgain);
				}
				else
				{
					renderer.SetDebug(!renderer.GetDebug());
				}
			}
			break;
		}
		// The slower key halves the game's speed, to half of normal at the least. The faster key doubles it, to
		// twice normal at the most. These keys do not act when an action has the key. In a network game the speed sets
		// the time between two turns of every player.
		if (const auto speed = keys::SpeedKeyFor(k_Platform, key, held);
		    speed != keys::SpeedKey::None && binding == input::KeyDownBinding::None)
		{
			const float now = ecs::game_speed::Get();
			ecs::game_speed::Set(speed == keys::SpeedKey::Slower ? std::max(now * 0.5f, 0.5f) : std::min(now + now, 2.0f));
			break;
		}
		if (key >= SDLK_1 && key <= SDLK_7)
		{
			if (!BookmarkKeysAllowed() || !Locator::cameraBookmarkSystem::value().IsEnabled())
			{
				break;
			}
			auto& bookmarks = Locator::cameraBookmarkSystem::value();
			const auto slot = static_cast<size_t>(key - SDLK_1);
			switch (keys::BookmarkKeyFor(k_Platform, held))
			{
			case keys::BookmarkKey::Clear:
				if (bookmarks.IsSet(slot))
				{
					bookmarks.ClearBookmark(slot);
				}
				break;
			case keys::BookmarkKey::Set:
			{
				// The bookmark keeps the point under the cursor from the last report of the hand, or the thing under the
				// hand. It keeps the camera from the eye that the last frame drew.
				const auto& hands = Locator::handSystem::value();
				if (const auto point = hands.GetReportedPointUnderCursor(hands.GetOwnPlayer()); point.has_value())
				{
					std::optional<entt::entity> thing;
					if (Locator::pickingSystem::has_value())
					{
						thing = Locator::pickingSystem::value().GetPick().object;
					}
					bookmarks.SetBookmark(slot, *point, thing, camera.GetOrigin(Camera::Interpolation::Drawn));
				}
				break;
			}
			case keys::BookmarkKey::ToggleFollow:
				bookmarks.ToggleFollow(slot);
				break;
			case keys::BookmarkKey::Jump:
				bookmarks.JumpTo(slot);
				break;
			case keys::BookmarkKey::None:
				break;
			}
			break;
		}
		const auto move = keys::BookmarkMoveFor(k_Platform, key, held);
		if (move == keys::BookmarkMove::None || !BookmarkKeysAllowed())
		{
			break;
		}
		auto& bookmarks = Locator::cameraBookmarkSystem::value();
		switch (move)
		{
		case keys::BookmarkMove::Back:
			bookmarks.JumpBack();
			break;
		case keys::BookmarkMove::Previous:
			bookmarks.JumpToPrevious();
			break;
		case keys::BookmarkMove::Next:
			bookmarks.JumpToNext();
			break;
		case keys::BookmarkMove::NextTown:
		{
			std::optional<entt::entity> thing;
			if (Locator::pickingSystem::has_value())
			{
				thing = Locator::pickingSystem::value().GetPick().object;
			}
			bookmarks.FlyToNextTown(thing);
			break;
		}
		case keys::BookmarkMove::None:
			break;
		}
		break;
	}
	}
	return true;
}

bool GameKeysSystem::BookmarkKeysAllowed()
{
	if (!Locator::cinematicDirectorSystem::value().IsInterfaceActive())
	{
		return false;
	}
	if (!Locator::cameraHelpSystem::has_value())
	{
		return true;
	}
	const auto& help = Locator::cameraHelpSystem::value().Get();
	return help.cameraKeys && help.placeKeys;
}

namespace
{
/// What the keys of the temple's rooms depend on now
openblack::temple::keys::RoomKeyFacts TempleRoomKeyFacts(bool insideTemple)
{
	openblack::temple::keys::RoomKeyFacts facts {.insideTemple = insideTemple};
	if (Locator::cinematicDirectorSystem::has_value())
	{
		const auto& director = Locator::cinematicDirectorSystem::value();
		facts.scriptBars = director.IsWideScreenOn() && director.GetWideScreenOwner() != 0;
	}
	if (Locator::entitiesRegistry::has_value())
	{
		const auto& registry = Locator::entitiesRegistry::value();
		facts.gameOver = registry.Context().gameOver;
		if (Locator::worshipSiteSystem::has_value())
		{
			const auto own = Locator::worshipSiteSystem::value().TempleOf(LocalInputPlayer());
			if (own != entt::null)
			{
				const auto* progress = registry.TryGet<const ecs::components::BuildProgress>(own);
				facts.templeBuilt = progress == nullptr || progress->built >= 1.0f;
			}
		}
	}
	return facts;
}
} // namespace

void GameKeysSystem::UpdateTempleRoomKeys()
{
	if (!Locator::temple::has_value())
	{
		return;
	}
	// The keys for the temple's rooms take the player into the temple at that room's path in, and inside the temple
	// they cut to the room
	constexpr std::array<std::pair<input::BindableActionMap, TempleRoom>, 6> k_RoomKeys {{
	    {input::BindableActionMap::ZOOM_TO_INSIDE_TEMPLE, TempleRoom::Main},
	    {input::BindableActionMap::ZOOM_TO_CREATURE_ROOM, TempleRoom::CreatureCave},
	    {input::BindableActionMap::ZOOM_TO_CHALLENGE_ROOM, TempleRoom::Challenge},
	    {input::BindableActionMap::ZOOM_TO_SAVE_GAME_ROOM, TempleRoom::SaveGame},
	    {input::BindableActionMap::ZOOM_TO_OPTIONS_ROOM, TempleRoom::Options},
	    {input::BindableActionMap::ZOOM_TO_LIBRARY, TempleRoom::Credits},
	}};
	const auto& actions = Locator::gameActionSystem::value();
	auto& temple = Locator::temple::value();
	for (const auto& [action, room] : k_RoomKeys)
	{
		if (!actions.Get(action) || !actions.GetChanged(action))
		{
			continue;
		}
		if (!openblack::temple::keys::RoomKeyActs(TempleRoomKeyFacts(temple.Active())))
		{
			return;
		}
		if (temple.Active())
		{
			// The player is in the temple already: all the boxes close first, also for the same room
			if (Locator::cinematicDirectorSystem::has_value())
			{
				Locator::cinematicDirectorSystem::value().AllBoxesClosed();
			}
			temple.GoToRoom(room);
		}
		else
		{
			temple.ActivateAfterFrame(room);
		}
		return;
	}
}

void GameKeysSystem::SubmitKeyCommands()
{
	// While the debug windows have the keyboard, the controls do not change, so a key that the player pressed would read
	// as a new press on each frame
	if (Locator::debugGui::value().StealsFocus() || !Locator::gameActionSystem::has_value())
	{
		return;
	}
	// Inside the temple, only the press of a mouse button or the wheel does the leash actions
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	using input::BindableActionMap;
	const auto& actions = Locator::gameActionSystem::value();
	auto& commands = Locator::playerCommandSystem::value();
	// The leash shortcuts
	for (const auto action :
	     {BindableActionMap::LEASH_UNLEASH_CREATURE, BindableActionMap::PREVIOUS_LEASH, BindableActionMap::NEXT_LEASH})
	{
		if (const auto key = creature_leash::KeyFor(action);
		    key.has_value() && actions.GetChanged(action) && actions.Get(action) &&
		    input::PressDoesAction(inTemple, input::PressedByMouse(actions, action)))
		{
			commands.Submit(player_commands::LeashKey {.key = *key});
		}
	}
}
