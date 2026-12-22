/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GameInput.h"

#include <cctype>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include <SDL_events.h>
#include <SDL_gamecontroller.h>
#include <SDL_keyboard.h>
#include <SDL_mouse.h>

#include "Camera/Camera.h"
#include "Debug/DebugGuiInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "Editor/EditorEntities.h"
#include "Gestures/GesturePaths.h"
#include "Gestures/GestureRecorder.h"
#include "Gestures/GestureRequests.h"
#include "Input/GameActionMapInterface.h"
#include "Input/InjectedInput.h"
#include "Input/InputDeviceInterface.h"
#include "Input/KeyBindings.h"
#include "Input/ScriptedMouse.h"
#include "Inspector/StartupBoxInput.h"
#include "Locator.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack;
using namespace openblack::inspector;

namespace
{

/// The gestures there are, by their numbers
constexpr uint32_t k_FirstGesture = 1;
constexpr uint32_t k_LastGesture = 23;

std::string Lower(std::string_view text)
{
	std::string lower(text);
	std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return lower;
}

uint32_t WindowId()
{
	return Locator::windowing::has_value() ? Locator::windowing::value().GetID() : 0;
}

/// While the inspector moves the pointer, the debug windows follow the pointer of the inspector, not the real pointer.
/// Then a click of the inspector on a debug window goes to that window.
void DebugWindowsFollowDrivenPointer(bool follow)
{
	if (Locator::debugGui::has_value())
	{
		Locator::debugGui::value().FollowDrivenPointer(follow);
	}
}

std::optional<GestureType> GestureNamed(std::string_view name)
{
	const auto wanted = Lower(name);
	for (auto number = k_FirstGesture; number <= k_LastGesture; ++number)
	{
		const auto gesture = static_cast<GestureType>(number);
		if (Lower(gesture::Name(gesture)) == wanted)
		{
			return gesture;
		}
	}
	return std::nullopt;
}

const input::KeyBinding* ActionNamed(std::string_view name)
{
	const auto wanted = Lower(name);
	const auto& bindings = Locator::gameActionSystem::has_value()
	                           ? Locator::gameActionSystem::value().GetKeyBindings()
	                           : std::span<const input::KeyBinding>(input::DefaultKeyBindings());
	const auto found = std::ranges::find_if(bindings, [&wanted](const auto& binding) { return Lower(binding.name) == wanted; });
	return found != bindings.end() ? &*found : nullptr;
}

} // namespace

std::string GameInput::Apply(const InputEvent& event)
{
	if (!Locator::gameActionSystem::has_value())
	{
		return "there are no controls";
	}
	auto& actions = Locator::gameActionSystem::value();
	auto pointer = actions.GetScriptedPointer().value_or(input::GameActionInterface::ScriptedPointer {
	    .position = glm::ivec2(actions.GetMousePosition()),
	});
	const auto takeMouse = [&actions, &pointer]() {
		actions.SetScriptedPointer(pointer);
		DebugWindowsFollowDrivenPointer(true);
	};
	const bool mouseTiming = event.timing == InputEvent::Timing::Mouse;
	// With a real mouse's timing, the scripted mouse is taken where the pointer is, and its moves and buttons are sent as
	// events whose state the game takes as they are pumped, after the action map has read the pointer for the frame
	const auto sendAsMouse = [&actions, &pointer, this](SDL_Event sent) {
		if (!actions.GetScriptedPointer().has_value())
		{
			actions.SetScriptedPointer(pointer);
		}
		DebugWindowsFollowDrivenPointer(true);
		// Written as the window would report it, should the scripted mouse be handed back before it is pumped
		// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the lines above set the pointer with all its fields
		pointer = input::QueuedAhead(*actions.GetScriptedPointer(), ScreenSize());
		std::ignore = input::Pump(pointer, sent, ScreenSize());
		input::Device().PushEvent(sent);
	};

	switch (event.kind)
	{
	case InputEvent::Kind::PointerTo:
	{
		if (mouseTiming)
		{
			// A step of a drag or a path moves the mouse on by the step, wherever the game has put the cursor meanwhile;
			// a move to a pixel goes there from where the pointer will be once what was sent before is pumped
			const auto ahead = actions.GetScriptedPointer().has_value()
			                       ? input::QueuedAhead(*actions.GetScriptedPointer(), ScreenSize()).position
			                       : pointer.position;
			const auto by = event.stepFrom.has_value() ? event.position - *event.stepFrom : event.position - ahead;
			// The window reports no move that doesn't move the pointer, but the mouse is still the inspector's
			if (by == glm::ivec2(0))
			{
				if (!actions.GetScriptedPointer().has_value())
				{
					takeMouse();
				}
				return {};
			}
			sendAsMouse(input::PumpedMotion(by, WindowId()));
			return {};
		}
		const auto moved = event.position - pointer.position;
		pointer.position = event.position;
		takeMouse();
		// The game follows the pointer by its moves, as it does the mouse's
		SDL_Event motion {};
		motion.type = SDL_MOUSEMOTION;
		motion.motion.windowID = WindowId();
		motion.motion.state = pointer.buttons;
		motion.motion.x = pointer.position.x;
		motion.motion.y = pointer.position.y;
		motion.motion.xrel = moved.x;
		motion.motion.yrel = moved.y;
		input::MarkInjected(motion);
		input::Device().PushEvent(motion);
		return {};
	}
	case InputEvent::Kind::ButtonDown:
	case InputEvent::Kind::ButtonUp:
	{
		const bool down = event.kind == InputEvent::Kind::ButtonDown;
		if (mouseTiming)
		{
			sendAsMouse(input::PumpedButton(event.button, down, event.clicks, WindowId()));
			return {};
		}
		pointer.buttons = down ? (pointer.buttons | SDL_BUTTON(event.button)) : (pointer.buttons & ~SDL_BUTTON(event.button));
		takeMouse();
		SDL_Event button {};
		button.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
		button.button.windowID = WindowId();
		button.button.button = event.button;
		button.button.state = down ? SDL_PRESSED : SDL_RELEASED;
		button.button.clicks = event.clicks;
		button.button.x = pointer.position.x;
		button.button.y = pointer.position.y;
		input::MarkInjected(button);
		input::Device().PushEvent(button);
		return {};
	}
	case InputEvent::Kind::KeyDown:
	case InputEvent::Kind::KeyUp:
	{
		const auto scancode = input::Device().ScancodeFromName(event.key);
		if (scancode == SDL_SCANCODE_UNKNOWN)
		{
			return "no key " + event.key;
		}
		const bool down = event.kind == InputEvent::Kind::KeyDown;
		const auto code = static_cast<int>(scancode);
		std::erase(_heldKeys, code);
		if (down)
		{
			_heldKeys.push_back(code);
		}
		actions.HoldScriptedKey(code, down);
		// The modifiers are those of all the keys that the game holds, the testbed's too, as one keyboard's are
		const auto mod = actions.ScriptedModifiers();
		input::Device().SetModState(static_cast<SDL_Keymod>(mod));
		auto key = input::MakeInjectedKey({
		    .scancode = scancode,
		    .sym = input::Device().KeyFromScancode(scancode),
		    .down = down,
		    .mod = mod,
		    .windowId = WindowId(),
		});
		input::Device().PushEvent(key);
		return {};
	}
	case InputEvent::Kind::Wheel:
	{
		takeMouse();
		SDL_Event wheel {};
		wheel.type = SDL_MOUSEWHEEL;
		wheel.wheel.windowID = WindowId();
		wheel.wheel.y = event.notches;
		wheel.wheel.preciseY = static_cast<float>(event.notches);
		input::MarkInjected(wheel);
		input::Device().PushEvent(wheel);
		return {};
	}
	case InputEvent::Kind::Action:
	{
		const auto* binding = ActionNamed(event.name);
		if (binding == nullptr)
		{
			return "no action " + event.name;
		}
		// Pressed for a frame through the action's own key, or held for the frame without one
		actions.QueuePress(binding->action);
		return {};
	}
	case InputEvent::Kind::Gesture:
	{
		const auto gesture = GestureNamed(event.name);
		if (!gesture.has_value() || !Locator::gestureSystem::has_value())
		{
			return "no gesture " + event.name;
		}
		auto& gestures = Locator::gestureSystem::value();
		// The hand that draws the gesture is not on a creature: it lets go of a hold that a command started
		LetGoOfCommandHold();
		// Drawn as the debug windows and the testbed draw it: across the middle of the screen
		const auto aspect = gestures.GetScreenAspect();
		const glm::vec2 middle = gesture::ReferenceScreen(aspect) * 0.5f;
		constexpr float k_Size = 320.0f;
		auto path = gesture::TraceGesture(gestures.GetTemplates(), *gesture, middle, k_Size, aspect);
		if (!path.has_value() && *gesture == GestureType::Circle)
		{
			path = gesture::TraceCircle(middle, k_Size * 0.5f, true);
		}
		else if (!path.has_value() && *gesture == GestureType::Scribble)
		{
			path = gesture::TraceScribble(middle, k_Size, 5);
		}
		if (!path.has_value())
		{
			return "no template to draw " + event.name + " from";
		}
		gestures.DrawPath(std::move(*path), event.holdAction);
		return {};
	}
	case InputEvent::Kind::Release:
		Release();
		return {};
	case InputEvent::Kind::Pad:
	{
		const auto button = input::ControllerButtonNamed(event.name);
		if (!button.has_value())
		{
			return "no controller button " + event.name;
		}
		// Down, then up, as the events of a real controller come
		for (const bool down : {true, false})
		{
			SDL_Event pad {};
			pad.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
			pad.cbutton.button = *button;
			pad.cbutton.state = down ? SDL_PRESSED : SDL_RELEASED;
			input::MarkInjected(pad);
			input::Device().PushEvent(pad);
		}
		return {};
	}
	case InputEvent::Kind::Text:
	{
		// The letters go in pieces of at most 30 bytes, each cut between two whole UTF-8 characters. The last byte of
		// each event marks it as the game's own.
		static_assert(startup_box::k_MostTextEventBytes == sizeof(SDL_TextInputEvent::text) - 2);
		for (const auto& piece : startup_box::TextPieces(event.text, startup_box::k_MostTextEventBytes))
		{
			SDL_Event text {};
			text.type = SDL_TEXTINPUT;
			text.text.windowID = WindowId();
			std::ranges::copy(piece, text.text.text);
			input::MarkInjected(text);
			input::Device().PushEvent(text);
		}
		return {};
	}
	}
	return "unknown input";
}

void GameInput::Release()
{
	auto& actions = Locator::gameActionSystem::value();
	// Every key and button held lets go, then the mouse is the player's again
	for (const auto key : std::exchange(_heldKeys, {}))
	{
		actions.HoldScriptedKey(key, false);
		auto up = input::MakeInjectedKey({
		    .scancode = static_cast<SDL_Scancode>(key),
		    .sym = input::Device().KeyFromScancode(static_cast<SDL_Scancode>(key)),
		    .down = false,
		    .mod = actions.ScriptedModifiers(),
		    .windowId = WindowId(),
		});
		input::Device().PushEvent(up);
	}
	input::Device().SetModState(static_cast<SDL_Keymod>(actions.ScriptedModifiers()));
	// A hold on a creature that a command started has no button to let go, so it lets go here
	LetGoOfCommandHold();
	// The buttons held once what was sent is pumped, which the mouse's timing may not have yet
	if (const auto applied = actions.GetScriptedPointer(); applied.has_value())
	{
		const auto pointer = std::optional(input::QueuedAhead(*applied, ScreenSize()));
		for (uint8_t button = SDL_BUTTON_LEFT; button <= SDL_BUTTON_X2; ++button)
		{
			if ((pointer->buttons & SDL_BUTTON(button)) == 0)
			{
				continue;
			}
			SDL_Event up {};
			up.type = SDL_MOUSEBUTTONUP;
			up.button.windowID = WindowId();
			up.button.button = button;
			up.button.state = SDL_RELEASED;
			up.button.clicks = 1;
			up.button.x = pointer->position.x;
			up.button.y = pointer->position.y;
			input::MarkInjected(up);
			input::Device().PushEvent(up);
		}
	}
	actions.SetScriptedPointer(std::nullopt);
	DebugWindowsFollowDrivenPointer(false);
}

void GameInput::LetGoOfCommandHold()
{
	if (Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsHeldByCommand())
	{
		Locator::creatureHandSystem::value().Release();
	}
}

glm::ivec2 GameInput::ScreenSize() const
{
	return Locator::windowing::has_value() ? Locator::windowing::value().GetSize() : glm::ivec2(1, 1);
}

std::optional<glm::ivec2> GameInput::WorldToScreen(glm::vec3 point) const
{
	if (!Locator::camera::has_value())
	{
		return std::nullopt;
	}
	// Through the view drawn: an override's while one is shown, so that the pointer goes where the point is seen
	std::optional<OverrideForPointer> shown;
	if (_camera != nullptr)
	{
		shown.emplace(*_camera);
	}
	const auto size = glm::vec2(ScreenSize());
	glm::vec3 screen {0.0f};
	if (!Locator::camera::value().ProjectWorldToScreen(point, {0.0f, 0.0f, size.x, size.y}, screen))
	{
		return std::nullopt;
	}
	return glm::clamp(glm::ivec2(glm::round(glm::vec2(screen))), glm::ivec2(0), glm::ivec2(size) - 1);
}

float GameInput::GroundHeight(glm::vec2 point) const
{
	return editor::LandHeight(point);
}

bool GameInput::HasKey(std::string_view name) const
{
	return input::Device().ScancodeFromName(name) != SDL_SCANCODE_UNKNOWN;
}

bool GameInput::HasAction(std::string_view name) const
{
	return ActionNamed(name) != nullptr;
}

bool GameInput::HasGesture(std::string_view name) const
{
	return GestureNamed(name).has_value();
}

std::vector<std::string> GameInput::ActionNames() const
{
	std::vector<std::string> names;
	const auto bindings = Locator::gameActionSystem::has_value()
	                          ? Locator::gameActionSystem::value().GetKeyBindings()
	                          : std::span<const input::KeyBinding>(input::DefaultKeyBindings());
	for (const auto& binding : bindings)
	{
		names.emplace_back(binding.name);
	}
	return names;
}

std::vector<std::string> GameInput::GestureNames() const
{
	std::vector<std::string> names;
	for (auto number = k_FirstGesture; number <= k_LastGesture; ++number)
	{
		names.emplace_back(gesture::Name(static_cast<GestureType>(number)));
	}
	return names;
}

void GameInput::SetLockMode(std::string_view mode)
{
	if (!Locator::gameActionSystem::has_value())
	{
		return;
	}
	const auto lock = mode == "locked" ? input::LockMode::Locked
	                  : mode == "auto" ? input::LockMode::Auto
	                                   : input::LockMode::Unlocked;
	Locator::gameActionSystem::value().SetInputLockMode(lock);
}

Json GameInput::LockState() const
{
	return InputLockState();
}

std::optional<uint32_t> GameInput::InputStepsOfLastFrame() const
{
	if (!Locator::time::has_value())
	{
		return std::nullopt;
	}
	return Locator::time::value().GetInputSteps().count;
}

Json openblack::inspector::InputLockState()
{
	if (!Locator::gameActionSystem::has_value())
	{
		return nullptr;
	}
	const auto& actions = Locator::gameActionSystem::value();
	return {{"mode", input::Name(actions.GetInputLockMode())}, {"locked", actions.IsPlayerInputBlocked()}};
}

std::string GameInput::WindowTakingButton(uint8_t button) const
{
	if (!Locator::debugGui::has_value())
	{
		return {};
	}
	// A press where the pointer will be once what was sent before is pumped
	const auto at = QueuedPointer();
	SDL_Event press {};
	press.type = SDL_MOUSEBUTTONDOWN;
	press.button.windowID = WindowId();
	press.button.button = button;
	press.button.state = SDL_PRESSED;
	press.button.clicks = 1;
	press.button.x = at.x;
	press.button.y = at.y;
	input::MarkInjected(press);
	return Locator::debugGui::value().WindowTakingEvent(press);
}

glm::ivec2 GameInput::QueuedPointer() const
{
	if (!Locator::gameActionSystem::has_value())
	{
		return glm::ivec2 {0};
	}
	const auto& actions = Locator::gameActionSystem::value();
	return actions.GetScriptedPointer().has_value() ? input::QueuedAhead(*actions.GetScriptedPointer(), ScreenSize()).position
	                                                : actions.GetPointerPosition();
}

std::string GameInput::WindowUnder(std::optional<glm::ivec2> at) const
{
	if (!Locator::debugGui::has_value())
	{
		return {};
	}
	const auto point = at.value_or(QueuedPointer());
	return Locator::debugGui::value().WindowUnder(point.x, point.y);
}

Json GameInput::State() const
{
	Json state = Json::object();
	if (Locator::gameActionSystem::has_value())
	{
		const auto& actions = Locator::gameActionSystem::value();
		const auto scripted = actions.GetScriptedPointer();
		const auto pointer = actions.GetPointerPosition();
		state["pointer"] = {pointer.x, pointer.y};
		state["scripted"] = scripted.has_value();
		// With a real mouse's timing, where the pointer goes and the buttons it holds once what was sent is pumped
		if (scripted.has_value())
		{
			const auto ahead = input::QueuedAhead(*scripted, ScreenSize());
			if (ahead.position != scripted->position || ahead.buttons != scripted->buttons)
			{
				state["queued"] = {{"pointer", {ahead.position.x, ahead.position.y}}, {"buttons", ahead.buttons}};
			}
		}
		state["buttons"] = actions.GetPointerButtons();
		// A double click waits here until the camera takes it
		state["double_click"] = actions.GetUnbindable(input::UnbindableActionMap::DOUBLE_CLICK);
		// While a box has the keyboard, no action reads as held
		state["box_keyboard"] = actions.BoxHasKeyboard();
		// A debug window that takes a press of a button for itself keeps it from the game
		Json takenBy = Json::object();
		for (const auto& [name, button] : {std::pair {"left", SDL_BUTTON_LEFT}, std::pair {"middle", SDL_BUTTON_MIDDLE},
		                                   std::pair {"right", SDL_BUTTON_RIGHT}})
		{
			if (auto window = WindowTakingButton(static_cast<uint8_t>(button)); !window.empty())
			{
				takenBy[name] = std::move(window);
			}
		}
		if (!takenBy.empty())
		{
			state["presses_taken_by_window"] = std::move(takenBy);
		}
		// The hand takes no press while the pointer is over a debug window
		if (auto window = WindowUnder(std::nullopt); !window.empty())
		{
			state["pointer_over_window"] = std::move(window);
		}
		state["actions_held"] = Json::array();
		for (const auto& binding : actions.GetKeyBindings())
		{
			if (actions.Get(binding.action))
			{
				state["actions_held"].push_back(binding.name);
			}
		}
	}
	state["keys_held"] = Json::array();
	for (const auto key : _heldKeys)
	{
		state["keys_held"].push_back(std::string(input::Device().ScancodeName(static_cast<SDL_Scancode>(key))));
	}
	if (Locator::handSystem::has_value())
	{
		// The hand of this computer, which its pointer moves
		const auto positions = Locator::handSystem::value().GetOwnHandPositions();
		if (positions[0].has_value())
		{
			state["hand"] = {positions[0]->x, positions[0]->y, positions[0]->z};
		}
	}
	if (Locator::handGrabSystem::has_value())
	{
		const auto held = Locator::handGrabSystem::value().GetHeld();
		state["held"] = held.has_value() ? Json(entt::to_integral(*held)) : Json(nullptr);
	}
	if (Locator::pickingSystem::has_value())
	{
		const auto& pick = Locator::pickingSystem::value().GetPick();
		state["pick"] = {
		    {"object", pick.object.has_value() ? Json(entt::to_integral(*pick.object)) : Json(nullptr)},
		    {"land", pick.land.has_value() ? Json::array({pick.land->x, pick.land->y, pick.land->z}) : Json(nullptr)},
		};
		// Whether the hand would take the thing under it: with the right button (Action), never the left, which grips
		// the land
		if (pick.object.has_value() && Locator::handGrabSystem::has_value())
		{
			const auto& hand = Locator::handGrabSystem::value();
			// A press on a pile, a field or a fish farm takes a handful out of it
			const bool scoops = hand.WouldScoop(*pick.object);
			const auto why = scoops ? std::string() : hand.WhyNotTake(*pick.object);
			state["pick"]["grab"] = {{"takes", why.empty()}, {"button", "right"}, {"scoops", scoops}};
			if (!why.empty())
			{
				state["pick"]["grab"]["why_not"] = why;
			}
		}
		// A town's totem under the cursor is not taken into the hand: the Action button takes hold of it to slide it.
		// Whether the hand of the god of this computer would take hold of it.
		if (pick.object.has_value() && Locator::villageTotemSystem::has_value())
		{
			const auto& totems = Locator::villageTotemSystem::value();
			if (const auto totem = totems.TotemOf(*pick.object); totem.has_value())
			{
				const auto own =
				    Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
				const auto why = totems.WhyNotGrip(*totem, own);
				state["pick"]["totem"] = {{"id", entt::to_integral(*totem)}, {"grips", why.empty()}, {"button", "right"}};
				if (!why.empty())
				{
					state["pick"]["totem"]["why_not"] = std::string(why);
				}
			}
		}
	}
	return state;
}
