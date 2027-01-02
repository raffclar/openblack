/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "GameActionMap.h"

#include <algorithm>
#include <array>
#include <functional>
#include <tuple>
#include <utility>
#include <vector>

#include <SDL_events.h>
#include <SDL_mouse.h>
#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <spdlog/spdlog.h>

#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "InjectedInput.h"
#include "InputDeviceInterface.h"
#include "Locator.h"
#include "ScriptedMouse.h"
#include "Web/WebPointer.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack::input;

namespace
{

// A background run (a tool or an agent) never holds or moves the user's mouse
bool IsBackground()
{
	using openblack::Locator;
	return Locator::config::has_value() && Locator::config::value().background;
}

void WarpMouse(int x, int y)
{
	using openblack::Locator;
	// A web page cannot move the pointer. There the game moves only its own pointer.
	if constexpr (openblack::k_Platform == openblack::Platform::Web)
	{
		return;
	}
	if (!Locator::windowing::has_value())
	{
		return;
	}
	Device().WarpPointer(static_cast<SDL_Window*>(Locator::windowing::value().GetHandle()), {x, y}, IsBackground());
}

// The clock that the help times the messages of the mouse with: the game's ticks, which follow the fixed frame time
// in a deterministic run
uint32_t HelpClockNow()
{
	using openblack::Locator;
	return Locator::time::has_value() ? Locator::time::value().GetTicks() : Device().Ticks();
}

glm::ivec2 WindowSize()
{
	using openblack::Locator;
	return Locator::windowing::has_value() ? Locator::windowing::value().GetSize() : glm::ivec2(1, 1);
}

/// A place in the window's units (CSS pixels on the web) in pixels of the back buffer
glm::ivec2 WindowPointToPixels(glm::ivec2 point)
{
	using openblack::Locator;
	if (!Locator::windowing::has_value())
	{
		return point;
	}
	return openblack::windowing::PointToPixels(point, Locator::windowing::value().GetPixelScale());
}

} // namespace

GameActionMap::GameActionMap(bool systemSaysWheel, edition::Edition edition)
    : _systemSaysWheel(systemSaysWheel)
    , _edition(edition)
    , _bindings(DefaultKeyBindings(k_Platform, systemSaysWheel, edition))
{
	ApplyMouseBindings();
}

void GameActionMap::ApplyMouseBindings()
{
	_mouseBindings.clear();
	_mouseModBindings.clear();
	constexpr std::array<std::pair<MouseInput, int>, 3> k_Buttons {{
	    {MouseInput::LeftButton, SDL_BUTTON_LMASK},
	    {MouseInput::MiddleButton, SDL_BUTTON_MMASK},
	    {MouseInput::RightButton, SDL_BUTTON_RMASK},
	}};
	for (const auto& [mouse, mask] : k_Buttons)
	{
		if (const auto actions = ActionsForMouse(_bindings, mouse); actions != BindableActionMap::NONE)
		{
			_mouseBindings.emplace(mask, actions);
		}
	}
	const auto wheel = [this](MouseInput mouse) -> std::optional<BindableActionMap> {
		const auto actions = ActionsForMouse(_bindings, mouse);
		return actions != BindableActionMap::NONE ? std::optional(actions) : std::nullopt;
	};
	_mouseWheelBinding[0] = wheel(MouseInput::WheelUp);
	_mouseWheelBinding[1] = wheel(MouseInput::WheelDown);
}

std::span<const KeyBinding> GameActionMap::GetKeyBindings() const
{
	return _bindings;
}

void GameActionMap::SetKeyBinding(BindableActionMap action, std::optional<KeyChord> key)
{
	if (const auto index = IndexOf(_bindings, action))
	{
		// Whatever the old key held of the action is let go
		_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) & ~static_cast<uint64_t>(action));
		_bindings.at(*index).key = key;
	}
}

void GameActionMap::ResetKeyBindings()
{
	_bindings = GetDefaultKeyBindings();
	ApplyMouseBindings();
}

const KeyBindingTable& GameActionMap::GetDefaultKeyBindings() const
{
	// The mouse has a wheel when the system says so, or when the wheel has turned since the game started
	return DefaultKeyBindings(k_Platform, _systemSaysWheel || _wheelTurned, _edition);
}

void GameActionMap::SetKeyBindings(const KeyBindingTable& bindings)
{
	// Every action lets go, so that no action stays held by an input that is no longer its own
	_bindableMap = BindableActionMap::NONE;
	_bindings = bindings;
	ApplyMouseBindings();
}

void GameActionMap::QueuePress(BindableActionMap action)
{
	_queuedPresses.emplace_back(action);
}

bool GameActionMap::TakeDoubleClick()
{
	const bool marked = GetUnbindable(UnbindableActionMap::DOUBLE_CLICK);
	_unbindableMap = static_cast<UnbindableActionMap>(static_cast<uint8_t>(_unbindableMap) &
	                                                  ~static_cast<uint8_t>(UnbindableActionMap::DOUBLE_CLICK));
	return marked;
}

bool GameActionMap::KeepKeyDown(const SDL_Event& event)
{
	const auto mod = event.key.keysym.mod;
	return _keyBuffer.Add({
	    .key = static_cast<uint32_t>(event.key.keysym.scancode),
	    .modifiers = key_buffer::Modifiers((mod & KMOD_SHIFT) != 0, (mod & KMOD_CTRL) != 0, (mod & KMOD_ALT) != 0),
	});
}

bool GameActionMap::HasQueuedPresses() const
{
	return !_queuedPresses.empty() || !_queuedReleases.empty() || _queuedHeld != BindableActionMap::NONE;
}

void GameActionMap::ReleaseKeysNoLongerHeld()
{
	// Without a window holding the keyboard, SDL knows nothing of the keys
	auto& device = Device();
	if (device.KeyboardFocus() == nullptr)
	{
		return;
	}
	const auto state = device.KeyboardState();
	const auto count = static_cast<int>(state.size());
	for (int key = 0; key < std::min(count, static_cast<int>(_heldKeys.size())); ++key)
	{
		if (_heldKeys.test(static_cast<size_t>(key)) && state[static_cast<size_t>(key)] == 0 &&
		    !_scriptedKeys.test(static_cast<size_t>(key)))
		{
			SDL_Event letGo {};
			letGo.type = SDL_KEYUP;
			letGo.key.keysym.scancode = static_cast<SDL_Scancode>(key);
			ProcessEvent(letGo);
		}
	}
}

void GameActionMap::ApplyQueuedPresses()
{
	// A queued press stays held until a step of the input has seen it, as a key that the player presses stays down for
	// longer than one step. A frame with no step leaves it held for the next frame, up to a limit.
	constexpr uint32_t k_MostHoldFrames = 2000;
	const bool noStep = std::exchange(_noInputStepLastFrame, false);
	const bool holding = !_queuedReleases.empty() || _queuedHeld != BindableActionMap::NONE;
	if (holding && noStep && _queuedHoldFrames < k_MostHoldFrames)
	{
		++_queuedHoldFrames;
		return;
	}
	_queuedHoldFrames = 0;
	for (const auto& event : std::exchange(_queuedReleases, {}))
	{
		ProcessEvent(event);
	}
	_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
	                                              ~static_cast<uint64_t>(std::exchange(_queuedHeld, BindableActionMap::NONE)));
	for (const auto action : std::exchange(_queuedPresses, {}))
	{
		const auto index = IndexOf(_bindings, action);
		if (!index.has_value())
		{
			continue;
		}
		const auto& binding = _bindings.at(*index);
		if (binding.key.has_value())
		{
			// The key goes down with its modifier held, through the same lookup as the player's keys
			constexpr std::array<std::pair<Modifier, uint16_t>, 4> k_Modifiers {{
			    {Modifier::None, KMOD_NONE},
			    {Modifier::Ctrl, KMOD_LCTRL},
			    {Modifier::Shift, KMOD_LSHIFT},
			    {Modifier::Alt, KMOD_LALT},
			}};
			SDL_Event press {};
			press.type = SDL_KEYDOWN;
			press.key.keysym.scancode = binding.key->key;
			press.key.keysym.mod =
			    std::ranges::find(k_Modifiers, binding.key->modifier, &std::pair<Modifier, uint16_t>::first)->second;
			ProcessEvent(press);
			auto release = press;
			release.type = SDL_KEYUP;
			_queuedReleases.emplace_back(release);
			// The made up key isn't held on the keyboard, and only its queued release lets it go
			_heldKeys.reset(static_cast<size_t>(binding.key->key));
		}
		else if (binding.mouse == MouseInput::WheelUp || binding.mouse == MouseInput::WheelDown)
		{
			SDL_Event wheel {};
			wheel.type = SDL_MOUSEWHEEL;
			wheel.wheel.y = binding.mouse == MouseInput::WheelUp ? 1 : -1;
			wheel.wheel.preciseY = static_cast<float>(wheel.wheel.y);
			ProcessEvent(wheel);
		}
		else
		{
			// A mouse button or an unbound action is held for the frame
			_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) | static_cast<uint64_t>(action));
			_queuedHeld = static_cast<BindableActionMap>(static_cast<uint64_t>(_queuedHeld) | static_cast<uint64_t>(action));
		}
	}
}

bool GameActionMap::GetBindable(BindableActionMap action) const
{
	auto held = static_cast<uint64_t>(_bindableMap);
	// A step of the input sees the actions that the wheel pressed only when it takes the wheel
	if (_inputStep.has_value())
	{
		held = (held & ~_wheelActions) | _stepMice.at(*_inputStep).wheelActions;
	}
	return (held & static_cast<uint64_t>(action) & ~HiddenActions()) != 0;
}

uint64_t GameActionMap::HiddenActions() const
{
	return _boxKeyboard.Taken() ? ~uint64_t {0} : static_cast<uint64_t>(_blocked);
}

bool GameActionMap::GetUnbindable(UnbindableActionMap action) const
{
	return (static_cast<uint8_t>(_unbindableMap) & static_cast<uint8_t>(action)) != 0;
}

bool GameActionMap::GetBindableChanged(BindableActionMap action) const
{
	return ((static_cast<uint64_t>(_bindableMap) ^ static_cast<uint64_t>(_bindableMapPrevious)) &
	        static_cast<uint64_t>(action) & ~HiddenActions()) != 0;
}

bool GameActionMap::GetUnbindableChanged(UnbindableActionMap action) const
{
	return ((static_cast<uint8_t>(_unbindableMap) ^ static_cast<uint8_t>(_unbindableMapPrevious)) &
	        static_cast<uint8_t>(action)) != 0;
}

bool GameActionMap::GetBindableRepeat(BindableActionMap action) const
{
	return ((static_cast<uint64_t>(_bindableMap) & static_cast<uint64_t>(_bindableMapPrevious)) &
	        static_cast<uint64_t>(action) & ~HiddenActions()) != 0;
}

bool GameActionMap::GetUnbindableRepeat(UnbindableActionMap action) const
{
	return ((static_cast<uint8_t>(_unbindableMap) & static_cast<uint8_t>(_unbindableMapPrevious)) &
	        static_cast<uint8_t>(action)) != 0;
}

glm::uvec2 GameActionMap::GetMousePosition() const
{
	if (_inputStep.has_value())
	{
		return {glm::max(_stepMice.at(*_inputStep).position, glm::ivec2(0))};
	}
	return _mousePosition;
}

void GameActionMap::SetScriptedPointer(std::optional<ScriptedPointer> pointer)
{
	// On the web the page keeps the pointer lock while a script has the pointer. Then the player's pointer continues
	// from the place where the script left it.
	if constexpr (k_Platform == Platform::Web)
	{
		if (!pointer.has_value() && _scriptedPointer.has_value() && _pointerScaled)
		{
			_scaledPointer.Place(_scriptedPointer->position);
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The script gave the pointer back at {}, {}", _scriptedPointer->position.x,
			                   _scriptedPointer->position.y);
		}
	}
	_scriptedPointer = pointer;
}

std::optional<GameActionMap::ScriptedPointer> GameActionMap::GetScriptedPointer() const
{
	return _scriptedPointer;
}

void GameActionMap::PumpScriptedPointer()
{
	PumpQueued(_scriptedPointer, Locator::windowing::has_value() ? Locator::windowing::value().GetSize() : glm::ivec2(1, 1));
}

uint32_t GameActionMap::PointerState(glm::ivec2* position) const
{
	if (_scriptedPointer.has_value())
	{
		if (position != nullptr)
		{
			*position = _scriptedPointer->position;
		}
		return _scriptedPointer->buttons;
	}
	// With the player's mouse kept out, the pointer stays where it was and holds nothing
	if (_lock.Locked())
	{
		if (position != nullptr)
		{
			*position = glm::ivec2(_mousePosition);
		}
		return 0;
	}
	// Until the window has had the player's cursor, SDL has it in the top left corner; it rests in the middle instead
	if (!_playerCursorSeen)
	{
		if (position != nullptr)
		{
			*position = RestingPointer(WindowSize());
		}
		// A background run holds no buttons of the mouse of the desk
		return IsBackground() ? 0 : _releasedButtons.Held(Device().Mouse().buttons);
	}
	if (position != nullptr && _pointerScaled)
	{
		*position = _scaledPointer.Position();
		return _releasedButtons.Held(Device().Mouse().buttons);
	}
	if (position != nullptr)
	{
		const auto [buttons, at] = Device().Mouse();
		*position = at;
		if constexpr (k_Platform == Platform::Web)
		{
			*position = WindowPointToPixels(*position);
		}
		return _releasedButtons.Held(buttons);
	}
	return _releasedButtons.Held(Device().Mouse().buttons);
}

void GameActionMap::RestPointerUntilCursorSeen()
{
	if (_playerCursorSeen)
	{
		return;
	}
	// SDL knows where the cursor is from the first time the window has it under it
	if (Locator::windowing::has_value())
	{
		const auto* window = Locator::windowing::value().GetHandle();
		// A background run never takes the cursor of the desk, also when the cursor is over the window
		_playerCursorSeen =
		    PlayerCursorSeen(k_Platform, IsBackground(), window != nullptr && Device().MouseFocus() == window, _pageMouseMoved);
	}
	if (!_playerCursorSeen && !_scriptedPointer.has_value())
	{
		_mousePosition = glm::uvec2(RestingPointer(WindowSize()));
	}
}

void GameActionMap::LockChanged(bool wasLocked)
{
	// The player's cursor is kept out wherever it was, maybe on an edge of the window, which would turn or tilt the
	// camera; the agent's pointer starts in the middle, unless it has already taken the pointer
	if (!wasLocked && _lock.Locked() && !_scriptedPointer.has_value())
	{
		_mousePosition = glm::uvec2(RestingPointer(WindowSize()));
		_cursorPinnedAt.reset();
	}
	LogLock(wasLocked);
}

void GameActionMap::LogLock(bool wasLocked) const
{
	const auto logger = spdlog::get("game");
	if (logger == nullptr || wasLocked == _lock.Locked())
	{
		return;
	}
	if (_lock.Locked())
	{
		SPDLOG_LOGGER_INFO(logger, "Input locked: an agent drives the game; the player's mouse and keyboard are kept out "
		                           "(Ctrl+Alt+Shift+F12 takes the game back)");
	}
	else
	{
		SPDLOG_LOGGER_INFO(logger, "Input unlocked: the player's mouse and keyboard reach the game ({})", Name(_lock.Mode()));
	}
}

void GameActionMap::SetInputLockMode(LockMode mode)
{
	const bool was = _lock.Locked();
	_lock.SetMode(mode);
	LockChanged(was);
}

void GameActionMap::UpdateInputLock(bool clientConnected, float seconds)
{
	const bool was = _lock.Locked();
	_lock.Update(clientConnected, seconds);
	LockChanged(was);
}

bool GameActionMap::EscapeFreesPointer(const SDL_Event& event)
{
	if (event.type != SDL_KEYDOWN || event.key.keysym.sym != SDLK_ESCAPE || event.key.repeat != 0 || IsInjected(event))
	{
		return false;
	}
	_pointerHold.SetLocked(web::PointerLocked());
	if (platform_keys::EscapeOutcomeFor(k_Platform, _pointerHold.Held()) != platform_keys::EscapeOutcome::FreePointer)
	{
		return false;
	}
	_pointerHold.AskFree();
	web::FreePointer();
	FollowPagePointerLock();
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Escape freed the pointer; a click on the game takes it again");
	return true;
}

void GameActionMap::FollowPagePointerLock()
{
	_pointerHold.SetLocked(web::PointerLocked());
	const bool held = _pointerHold.Held();
	if (held && !_pointerScaled)
	{
		// The pointer starts at the click that took the pointer. When the page does not know the click, the pointer starts
		// where the game's cursor was, or in the middle of the window before the game saw the cursor.
		const auto click = web::PointerLockClick();
		const auto start = click.has_value() ? WindowPointToPixels(*click)
		                                     : (_playerCursorSeen ? glm::ivec2(_mousePosition) : RestingPointer(WindowSize()));
		_scaledPointer.Place(start);
		_pointerScaled = true;
		_playerCursorSeen = true;
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The page locked the pointer: the game moves its own pointer from {}, {}",
		                   start.x, start.y);
	}
	else if (!held && _pointerScaled)
	{
		_pointerScaled = false;
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game does not hold the pointer now");
	}
}

bool GameActionMap::AdmitEvent(const SDL_Event& event)
{
	if constexpr (k_Platform == Platform::Web)
	{
		if (EscapeFreesPointer(event))
		{
			return false;
		}
	}
	// A hand demonstration moves the hand: the player's own mouse is kept out, the demonstration's moves let in. A
	// background run never takes the mouse of the desk, so only the inspector's mouse moves its pointer
	if ((_playerMouseBlocked || IsBackground()) && IsDeskMouseEvent(event))
	{
		return false;
	}
	if (event.type == SDL_WINDOWEVENT &&
	    (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || event.window.event == SDL_WINDOWEVENT_FOCUS_LOST))
	{
		_windowFocus = event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED;
		if constexpr (k_Platform != Platform::Web)
		{
			if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
			{
				LoseFocus();
			}
		}
	}
	// The game let go of the buttons at a lost focus. The let go that the window system sends later does not come in.
	if constexpr (k_Platform != Platform::Web)
	{
		if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) && IsDeskMouseEvent(event) &&
		    !_releasedButtons.Admit(event.type == SDL_MOUSEBUTTONDOWN, event.button.button))
		{
			return false;
		}
	}
	// A window in the background gets no turn of the wheel of the desk mouse
	if (event.type == SDL_MOUSEWHEEL && IsDeskMouseEvent(event))
	{
		const bool focus = _windowFocus.value_or(!Locator::windowing::has_value() || Locator::windowing::value().HasFocus());
		if (!DeskWheelReachesGame(k_Platform, focus) || !_deskWheelKept)
		{
			return false;
		}
	}
	const bool was = _lock.Locked();
	const auto verdict = _lock.Filter(event);
	if (verdict == LockVerdict::Release)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Input lock released by Ctrl+Alt+Shift+F12: the player has the game");
		LogLock(was);
	}
	return verdict == LockVerdict::Pass;
}

void GameActionMap::ReadWheelOfFrame()
{
	_deskWheelKept = true;
	if constexpr (k_Platform != Platform::Web)
	{
		// The game reads the wheel once a frame. The window system sends each turn as an event, so the events in the queue
		// make the reading of this frame.
		Device().PumpEvents();
		float notches = 0.0f;
		for (const auto& event : PeekQueue())
		{
			if (event.type == SDL_MOUSEWHEEL && IsDeskMouseEvent(event))
			{
				notches += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.preciseY : event.wheel.preciseY;
			}
		}
		_deskWheelKept = focus_loss::KeepsWheelReading(notches);
		if (const auto logger = spdlog::get("input"); !_deskWheelKept && logger != nullptr)
		{
			SPDLOG_LOGGER_DEBUG(logger, "The game ignores a turn of the wheel of {} notches in one frame", notches);
		}
	}
}

void GameActionMap::LoseFocus()
{
	// A background run, a scripted pointer or the input lock keeps the desk mouse out of the game
	if (IsBackground() || _scriptedPointer.has_value() || _lock.Locked() || _playerMouseBlocked)
	{
		return;
	}
	// The frame's turn of the wheel and movement of the mouse go
	_mouseWheelDelta = 0.0f;
	_wheelActions = 0;
	_bindableMap =
	    static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
	                                   ~(static_cast<uint64_t>(_mouseWheelBinding[0].value_or(BindableActionMap::NONE)) |
	                                     static_cast<uint64_t>(_mouseWheelBinding[1].value_or(BindableActionMap::NONE))));
	_mouseMotion.Clear();
	_pushMotion = glm::ivec2(0);
	// The game lets go of each held button
	const auto letGo = _releasedButtons.LoseFocus(Device().Mouse().buttons);
	const uint32_t windowId = Locator::windowing::has_value() ? Locator::windowing::value().GetID() : 0;
	const auto position = GetPointerPosition();
	for (uint8_t button = SDL_BUTTON_LEFT; button <= SDL_BUTTON_X2; ++button)
	{
		if ((letGo & SDL_BUTTON(button)) == 0)
		{
			continue;
		}
		SDL_Event release {};
		release.type = SDL_MOUSEBUTTONUP;
		release.button.windowID = windowId;
		release.button.button = button;
		release.button.state = SDL_RELEASED;
		release.button.clicks = mouse_clicks::k_PlainPress;
		release.button.x = position.x;
		release.button.y = position.y;
		_focusReleases.push_back(release);
	}
	if (const auto logger = spdlog::get("game"); letGo != 0 && logger != nullptr)
	{
		SPDLOG_LOGGER_INFO(logger, "The window lost the focus: the game lets go of the mouse buttons {:#x}", letGo);
	}
}

void GameActionMap::TakeFocusReleases(const std::function<void(SDL_Event&)>& take)
{
	for (auto& release : std::exchange(_focusReleases, {}))
	{
		take(release);
	}
}

uint32_t GameActionMap::GetDeskButtons() const
{
	return _releasedButtons.Held(Device().Mouse().buttons);
}

bool GameActionMap::CanScalePointer() const
{
	if (!Locator::windowing::has_value() || _lock.Locked() || _scriptedPointer.has_value() || _playerMouseBlocked)
	{
		return false;
	}
	const auto* window = static_cast<SDL_Window*>(Locator::windowing::value().GetHandle());
	return window != nullptr && Device().KeyboardFocus() == window &&
	       pointer_speed::Scale(Locator::windowing::value().GetSize(), _pointerSpeedMultiplier) != 1.0f;
}

void GameActionMap::StartScaledPointer(glm::ivec2 at)
{
	_scaledPointer.Place(at);
	// The movements are the mouse's own, without the system's pointer speed and acceleration (the user's choice), before
	// the screen's scale
	Device().UseRawRelativeMotion();
	if (!Device().SetRelativePointer(true, IsBackground()))
	{
		return;
	}
	_pointerScaled = true;
	_playerCursorSeen = true;
}

void GameActionMap::StopScaledPointer()
{
	_pointerScaled = false;
	// Unless the mouse turns the camera, which holds it in the window until the turn ends
	if (_cursorFreeze.IsFrozen())
	{
		return;
	}
	const auto at = _scaledPointer.Position();
	WarpMouse(at.x, at.y);
	Device().SetRelativePointer(false, IsBackground());
}

void GameActionMap::ToBackBufferPixels(SDL_Event& event)
{
	if (!Locator::windowing::has_value())
	{
		return;
	}
	const auto scale = Locator::windowing::value().GetPixelScale();
	if (event.type == SDL_MOUSEMOTION)
	{
		const auto at = windowing::PointToPixels({event.motion.x, event.motion.y}, scale);
		const auto by = _movementPixels.Move({event.motion.xrel, event.motion.yrel}, scale);
		event.motion.x = at.x;
		event.motion.y = at.y;
		event.motion.xrel = by.x;
		event.motion.yrel = by.y;
	}
	else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
	{
		const auto at = windowing::PointToPixels({event.button.x, event.button.y}, scale);
		event.button.x = at.x;
		event.button.y = at.y;
	}
	else if (event.type == SDL_MOUSEWHEEL)
	{
		const auto at = windowing::PointToPixels({event.wheel.mouseX, event.wheel.mouseY}, scale);
		event.wheel.mouseX = at.x;
		event.wheel.mouseY = at.y;
	}
}

void GameActionMap::PointPlayerEvent(SDL_Event& event)
{
	if (IsInjected(event))
	{
		return;
	}
	// On the web the page takes and frees the pointer. The screens that take the events themselves call no frame of the
	// action map, so the lock state is read here too.
	if constexpr (k_Platform == Platform::Web)
	{
		ToBackBufferPixels(event);
		FollowPagePointerLock();
	}
	else
	{
		if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST && _pointerScaled)
		{
			StopScaledPointer();
			return;
		}
		// The window takes the mouse as the player clicks in it
		if (event.type == SDL_MOUSEBUTTONDOWN && !_pointerScaled && CanScalePointer())
		{
			StartScaledPointer({event.button.x, event.button.y});
		}
	}
	if (!_pointerScaled)
	{
		return;
	}
	if (event.type == SDL_MOUSEMOTION)
	{
		// The mouse's own movement, before the pointer's speed and the screen's sides
		_pushMotion += glm::ivec2(event.motion.xrel, event.motion.yrel);
		const auto before = _scaledPointer.Position();
		const auto after = _scaledPointer.Move({event.motion.xrel, event.motion.yrel}, GetPointerScale(),
		                                       Locator::windowing::value().GetSize());
		event.motion.x = after.x;
		event.motion.y = after.y;
		// While the mouse turns the camera, the camera takes the mouse's own movement; else the pointer's
		if (!_cursorFreeze.IsFrozen())
		{
			event.motion.xrel = after.x - before.x;
			event.motion.yrel = after.y - before.y;
		}
	}
	else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
	{
		const auto at = _scaledPointer.Position();
		event.button.x = at.x;
		event.button.y = at.y;
	}
	else if (event.type == SDL_MOUSEWHEEL)
	{
		const auto at = _scaledPointer.Position();
		event.wheel.mouseX = at.x;
		event.wheel.mouseY = at.y;
	}
}

void GameActionMap::PairClicks(SDL_Event& event)
{
	if (event.type == SDL_MOUSEBUTTONUP)
	{
		event.button.clicks = _clicks.Up(event.button.button);
		return;
	}
	if (event.type != SDL_MOUSEBUTTONDOWN)
	{
		return;
	}
	// A tool tells the count of clicks that it wants. The window system's own count does not follow the game's rule:
	// it continues to count after two, and its time and box are not those of Windows.
	if (IsInjected(event))
	{
		event.button.clicks = _clicks.ToolDown(event.button.button, event.button.clicks);
		return;
	}
	event.button.clicks = _clicks.Down(
	    {.button = event.button.button, .milliseconds = event.button.timestamp, .position = {event.button.x, event.button.y}});
}

float GameActionMap::GetPointerScale() const
{
	if (!_pointerScaled || !Locator::windowing::has_value())
	{
		return 1.0f;
	}
	return pointer_speed::Scale(Locator::windowing::value().GetSize(), _pointerSpeedMultiplier);
}

glm::ivec2 GameActionMap::GetPointerPosition() const
{
	glm::ivec2 position {0, 0};
	PointerState(&position);
	return position;
}

uint32_t GameActionMap::GetPointerButtons() const
{
	return PointerState(nullptr);
}

bool GameActionMap::IsPointerKnown() const
{
	return _playerCursorSeen || _scriptedPointer.has_value() || _lock.Locked();
}

void GameActionMap::HoldScriptedKey(int scancode, bool held)
{
	if (scancode > 0 && static_cast<size_t>(scancode) < _scriptedKeys.size())
	{
		_scriptedKeys.set(static_cast<size_t>(scancode), held);
	}
}

uint16_t GameActionMap::ScriptedModifiers() const
{
	return ModifiersOfHeldKeys(_scriptedKeys);
}

void GameActionMap::WarpCursor(glm::ivec2 position)
{
	_mousePosition = position;
	_cursorWarp = position;
	if (_scriptedPointer.has_value())
	{
		_scriptedPointer->position = position;
		// The game follows the pointer by its moves, which a warp of the real one makes too
		SDL_Event event {};
		event.type = SDL_MOUSEMOTION;
		event.motion.state = _scriptedPointer->buttons;
		event.motion.x = position.x;
		event.motion.y = position.y;
		MarkInjected(event);
		Device().PushEvent(event);
		return;
	}
	if (!_lock.Locked())
	{
		WarpPlayerCursor(position);
	}
}

void GameActionMap::WarpPlayerCursor(glm::ivec2 position)
{
	if (!Locator::windowing::has_value())
	{
		return;
	}
	// While the window has the mouse, the pointer is put there and the system's cursor with it, which the window doesn't
	// report as the pointer moving
	if (_pointerScaled)
	{
		_scaledPointer.Place(position);
		WarpMouse(position.x, position.y);
		return;
	}
	// The window reports the jump as the pointer moving, with the next events; it isn't the mouse moving. While a hand
	// demonstration keeps the player's mouse out, those events never arrive
	const auto before = Device().Mouse().position;
	WarpMouse(position.x, position.y);
	const auto after = Device().Mouse().position;
	if (!_playerMouseBlocked)
	{
		_mouseMotion.Put(after - before);
	}
}

glm::ivec2 GameActionMap::GetCursorImagePosition() const
{
	return _cursorPinnedAt.value_or(glm::ivec2(_mousePosition));
}

std::optional<glm::ivec2> GameActionMap::GetCursorWarp() const
{
	return _cursorWarp;
}

void GameActionMap::PinCursor(bool pinned)
{
	_cursorPinned = pinned;
	if (!pinned)
	{
		_cursorPinnedAt.reset();
	}
}

void GameActionMap::AllowCursorFreeze(bool allowed)
{
	_cursorFreezeAllowed = allowed;
}

bool GameActionMap::IsCursorFrozen() const
{
	return _cursorFreeze.IsFrozen();
}

glm::ivec2 GameActionMap::GetMouseDelta() const
{
	return _inputStep.has_value() ? _stepMice.at(*_inputStep).delta : _mouseMotion.Delta();
}

glm::ivec2 GameActionMap::GetMousePushDelta() const
{
	return _inputStep.has_value() ? _stepMice.at(*_inputStep).pushDelta : _pushMotion;
}

uint32_t GameActionMap::TakeMouseMoves()
{
	_mousePlaces = _helpMouseMoves.TakePlaces();
	_interfaceTookPlaces = false;
	return _helpMouseMoves.CountMoves(_mousePlaces);
}

uint32_t GameActionMap::GetButtonMessages() const
{
	if (_handMessagesSent.has_value())
	{
		return *_handMessagesSent;
	}
	const auto changed = [this](BindableActionMap action) { return GetHandButtonChanged(action) ? 1u : 0u; };
	return changed(BindableActionMap::ACTION) + changed(BindableActionMap::MOVE) + (_doubleClickThisFrame ? 1u : 0u) +
	       (_doubleClickReleaseThisFrame ? 1u : 0u);
}

std::span<const glm::ivec2> GameActionMap::TakeInterfacePlaces()
{
	if (_interfaceTookPlaces)
	{
		return {};
	}
	_interfaceTookPlaces = true;
	return _mousePlaces;
}

std::span<const glm::ivec2> GameActionMap::GetMousePlaces() const
{
	return _mousePlaces;
}

void GameActionMap::DrawnMouseMessage(glm::ivec2 position)
{
	_helpMouseMoves.Message(HelpClockNow(), position);
}

void GameActionMap::ReplayedMousePlace(glm::ivec2 position)
{
	_helpMouseMoves.Place(position);
}

float GameActionMap::GetMouseWheelDelta() const
{
	return _inputStep.has_value() ? _stepMice.at(*_inputStep).wheel : _mouseWheelDelta;
}

void GameActionMap::SplitInput(const input_steps::Steps& steps)
{
	_inputStep.reset();
	_noInputStepLastFrame = steps.count == 0;
	_stepMice = _mouseSplit.Split(
	    {
	        .from = _lastFramePosition,
	        .to = glm::ivec2(_mousePosition),
	        .jumped = _cursorJumped || _cursorWarp.has_value(),
	        .delta = _mouseMotion.Delta(),
	        .pushDelta = _pushMotion,
	        .wheel = _mouseWheelDelta,
	        .wheelActions = _wheelActions,
	    },
	    steps);
}

void GameActionMap::UseInputStep(std::optional<uint32_t> step)
{
	_inputStep = step.has_value() && *step < input_steps::k_MostSteps ? step : std::nullopt;
}

void GameActionMap::Frame()
{
	_keysDownThisFrame.reset();
	_waitedMousePresses = 0;
	_doubleClickThisFrame = false;
	_doubleClickReleaseThisFrame = false;
	_cursorWarp.reset();
	if constexpr (k_Platform == Platform::Web)
	{
		FollowPagePointerLock();
	}
	else if (_pointerScaled && !CanScalePointer())
	{
		StopScaledPointer();
	}
	ReleaseKeysNoLongerHeld();
	RestPointerUntilCursorSeen();

	// Lets go of the buttons whose letting go went elsewhere, as to the menu or the debug windows
	const auto heldButtons = PointerState(nullptr);
	for (uint8_t button = SDL_BUTTON_LEFT; button <= SDL_BUTTON_X2; ++button)
	{
		if ((_currentMouseButtons & SDL_BUTTON(button)) != 0 && (heldButtons & SDL_BUTTON(button)) == 0)
		{
			SDL_Event letGo {};
			letGo.type = SDL_MOUSEBUTTONUP;
			letGo.button.button = button;
			letGo.button.clicks = mouse_clicks::k_PlainPress;
			ProcessEvent(letGo);
		}
	}

	if ((PointerState(nullptr) & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) == (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK))
	{
		_unbindableMap = static_cast<UnbindableActionMap>(static_cast<uint8_t>(_unbindableMap) |
		                                                  static_cast<uint8_t>(UnbindableActionMap::TWO_BUTTON_CLICK));
		_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
		                                              ~(static_cast<uint64_t>(_mouseModBindings[SDL_BUTTON_LMASK].second) |
		                                                static_cast<uint64_t>(_mouseModBindings[SDL_BUTTON_RMASK].second)));
		_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
		                                              ~(static_cast<uint64_t>(_mouseBindings[SDL_BUTTON_LMASK]) |
		                                                static_cast<uint64_t>(_mouseBindings[SDL_BUTTON_RMASK])));
	}
	else
	{
		_unbindableMap = static_cast<UnbindableActionMap>(static_cast<uint8_t>(_unbindableMap) &
		                                                  ~static_cast<uint8_t>(UnbindableActionMap::TWO_BUTTON_CLICK));
	}

	// The held actions, by their names in the options screen, when the input log is on
	if (const auto logger = spdlog::get("input");
	    logger != nullptr && (_bindableMap != BindableActionMap::NONE || _unbindableMap != UnbindableActionMap::NONE))
	{
		SPDLOG_LOGGER_DEBUG(logger, "GameActionMap:");
		for (const auto& binding : _bindings)
		{
			if (GetBindable(binding.action))
			{
				SPDLOG_LOGGER_DEBUG(logger, "\t{}", binding.name);
			}
		}
		if (GetUnbindable(UnbindableActionMap::DOUBLE_CLICK))
		{
			SPDLOG_LOGGER_DEBUG(logger, "\tDOUBLE_CLICK");
		}
		if (GetUnbindable(UnbindableActionMap::TWO_BUTTON_CLICK))
		{
			SPDLOG_LOGGER_DEBUG(logger, "\tTWO_BUTTON_CLICK");
		}
	}

	{
		glm::ivec2 absoluteMousePosition;
		PointerState(&absoluteMousePosition);
		const auto screenSize =
		    Locator::windowing::has_value() ? Locator::windowing::value().GetSize() : glm::ivec2(1.0f, 1.0f);
		// Turning the camera around the hand with the middle button, or turning and zooming it with both buttons, the
		// mouse's movement turns the camera and the cursor and the hand stay where they were. Once it ends, the
		// pointer is put back where the cursor was held, so the hand carries on from there.
		const bool turning = _cursorFreezeAllowed && (GetBindable(BindableActionMap::ROTATE_AROUND_MOUSE_ON) ||
		                                              GetUnbindable(UnbindableActionMap::TWO_BUTTON_CLICK));
		const auto cursor = _cursorFreeze.Update(turning, absoluteMousePosition);
		if (cursor.started && !_scriptedPointer.has_value())
		{
			// The pointer is held in the window while the mouse's movement still comes through, as the mouse's own
			// movement without the system's acceleration
			Device().UseRawRelativeMotion();
			// On the web the pointer lock of the page holds the pointer, when the page has it
			if constexpr (k_Platform != Platform::Web)
			{
				Device().SetRelativePointer(true, IsBackground());
			}
		}
		if (cursor.warpTo.has_value() && _scriptedPointer.has_value())
		{
			_scriptedPointer->position = *cursor.warpTo;
		}
		else if (cursor.warpTo.has_value())
		{
			// The window keeps the mouse if it had it before the turn
			if constexpr (k_Platform != Platform::Web)
			{
				if (!_pointerScaled)
				{
					Device().SetRelativePointer(false, IsBackground());
				}
			}
			WarpPlayerCursor(*cursor.warpTo);
		}
		_lastFramePosition = glm::ivec2(_mousePosition);
		_cursorJumped = cursor.warpTo.has_value();
		_mousePosition = glm::clamp(cursor.cursor, glm::zero<decltype(screenSize)>(), screenSize);
		// A pinned cursor's image stays where it was pinned; the pointer itself is still followed
		if (_cursorPinned && !_cursorPinnedAt.has_value())
		{
			_cursorPinnedAt = glm::ivec2(_mousePosition);
		}
		// A still mouse sends its messages while the window has the keys and the player's mouse reaches the game, the
		// camera does not hold the cursor and no hand demonstration plays
		const auto* window =
		    Locator::windowing::has_value() ? static_cast<SDL_Window*>(Locator::windowing::value().GetHandle()) : nullptr;
		const bool stillMessages = help::SendsStillMessages({
		    .windowHasKeys = window != nullptr && Device().KeyboardFocus() == window,
		    .playerInputBlocked = _lock.Locked(),
		    .cursorFrozen = _cursorFreeze.IsFrozen(),
		    .playerMouseBlocked = _playerMouseBlocked,
		});
		_helpMouseMoves.Wait(HelpClockNow(), glm::ivec2(_mousePosition), stillMessages);
	}
	_mouseMotion.NewFrame();
	_pushMotion = glm::ivec2(0);
	_mouseWheelDelta = 0.0f;
	_wheelActions = 0;
	_inputStep.reset();
	_bindableMapPrevious = _bindableMap;
	_bindableMap =
	    static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
	                                   ~(static_cast<uint64_t>(_mouseWheelBinding[0].value_or(BindableActionMap::NONE)) |
	                                     static_cast<uint64_t>(_mouseWheelBinding[1].value_or(BindableActionMap::NONE))));

	// After the frame's starting state is kept, so that the presses show as changes
	ApplyQueuedPresses();
	// Without Alt, a mouse press that waited for this frame does its action
	ActWaitedPresses(_altPresses.NewFrame(AltHeld(), OnePressMouseActions()));
}

bool GameActionMap::AltHeld() const
{
	return _heldKeys.test(SDL_SCANCODE_LALT) || _heldKeys.test(SDL_SCANCODE_RALT);
}

alt_presses::SourceActions GameActionMap::OnePressMouseActions() const
{
	// The game does only the first action bound to the input, and only when that action is a one-press action that acts
	const auto acts = [this](MouseInput mouse) -> uint64_t {
		return static_cast<uint64_t>(MousePressAction(GetKeyBindings(), mouse, _blocked, _scriptHoldsScreen));
	};
	return {acts(MouseInput::LeftButton), acts(MouseInput::RightButton), acts(MouseInput::MiddleButton),
	        acts(MouseInput::WheelUp), acts(MouseInput::WheelDown)};
}

void GameActionMap::ActWaitedPresses(uint64_t actions)
{
	if (actions == 0)
	{
		return;
	}
	// The actions are held for this frame, and the next frame lets go of them
	_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) | actions);
	_queuedHeld = static_cast<BindableActionMap>(static_cast<uint64_t>(_queuedHeld) | actions);
	_waitedMousePresses |= actions;
}

void GameActionMap::PressThroughAlt(alt_presses::Source source, BindableActionMap added)
{
	const auto onePress = static_cast<uint64_t>(OnePressActions(added));
	const auto pressed = _altPresses.Press(source, AltHeld(), OnePressMouseActions());
	TakeBackMousePresses(pressed.takenBack);
	_bindableMap = static_cast<BindableActionMap>((static_cast<uint64_t>(_bindableMap) & ~onePress) | pressed.acts);
	if (source == alt_presses::Source::WheelUp || source == alt_presses::Source::WheelDown)
	{
		_wheelActions = (_wheelActions & ~onePress) | pressed.acts;
	}
	ActWaitedPresses(pressed.waitedActs);
}

void GameActionMap::TakeBackMousePresses(uint64_t actions)
{
	if (actions == 0)
	{
		return;
	}
	_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) & ~actions);
	_queuedHeld = static_cast<BindableActionMap>(static_cast<uint64_t>(_queuedHeld) & ~actions);
	_wheelActions &= ~actions;
	_waitedMousePresses &= ~actions;
}

bool GameActionMap::WaitedMousePress(BindableActionMap action) const
{
	return (_waitedMousePresses & static_cast<uint64_t>(action)) != 0;
}

void GameActionMap::KeepHandEvent(const SDL_Event& event, bool movesPointer)
{
	if (event.type == SDL_MOUSEMOTION)
	{
		_handPointer = {event.motion.x, event.motion.y};
	}
	else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
	{
		_handPointer = {event.button.x, event.button.y};
	}
	_handEvents.push_back({.event = event, .movesPointer = movesPointer});
}

void GameActionMap::TakeHandEvents(const std::function<void(const SDL_Event&, bool)>& hand)
{
	using hand_messages::Button;
	using hand_messages::Input;
	using hand_messages::Message;
	const auto buttonOf = [](uint8_t button) -> std::optional<Button> {
		if (button == SDL_BUTTON_RIGHT)
		{
			return Button::Action;
		}
		if (button == SDL_BUTTON_LEFT)
		{
			return Button::Move;
		}
		return std::nullopt;
	};
	const auto events = std::exchange(_handEvents, {});
	std::vector<Input> inputs;
	inputs.reserve(events.size());
	for (const auto& kept : events)
	{
		const auto& event = kept.event;
		if (event.type == SDL_MOUSEMOTION)
		{
			inputs.push_back({
			    .kind = Input::Kind::Motion,
			    .actionDown = (event.motion.state & SDL_BUTTON_RMASK) != 0,
			    .moveDown = (event.motion.state & SDL_BUTTON_LMASK) != 0,
			});
		}
		else if (const auto button = (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
		                                 ? buttonOf(event.button.button)
		                                 : std::nullopt;
		         button.has_value())
		{
			const auto kind = event.type == SDL_MOUSEBUTTONUP                    ? Input::Kind::LetGo
			                  : mouse_clicks::IsDoublePress(event.button.clicks) ? Input::Kind::DoublePress
			                                                                     : Input::Kind::Press;
			inputs.push_back({.kind = kind, .button = *button});
		}
	}

	// The motions tell the buttons as the hand has them before the messages of this frame
	const bool actionHandDown = _handMessages.HandDown(Button::Action);
	const bool moveHandDown = _handMessages.HandDown(Button::Move);
	const auto sent = _handMessages.Frame(inputs, AltHeld(), HelpClockNow(), OnePressActionOfFrame());
	const bool markedThisFrame = std::exchange(_doubleClickMarkedThisFrame, false);
	_handMessagesSent.reset();
	if (!sent.has_value())
	{
		for (const auto& kept : events)
		{
			hand(kept.event, kept.movesPointer);
		}
		return;
	}

	// The double click of this frame waits with the other messages, also when it marked itself before Alt went down
	if (markedThisFrame)
	{
		_unbindableMap = static_cast<UnbindableActionMap>(static_cast<uint8_t>(_unbindableMap) &
		                                                  ~static_cast<uint8_t>(UnbindableActionMap::DOUBLE_CLICK));
	}
	_handButtonsHeld = actionHandDown || moveHandDown;
	for (const auto& kept : events)
	{
		const auto& event = kept.event;
		if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) && buttonOf(event.button.button).has_value())
		{
			continue;
		}
		if (event.type == SDL_MOUSEMOTION)
		{
			auto motion = event;
			constexpr auto k_Left = static_cast<uint32_t>(SDL_BUTTON_LMASK);
			constexpr auto k_Right = static_cast<uint32_t>(SDL_BUTTON_RMASK);
			motion.motion.state =
			    (motion.motion.state & ~(k_Left | k_Right)) | (moveHandDown ? k_Left : 0u) | (actionHandDown ? k_Right : 0u);
			hand(motion, kept.movesPointer);
			continue;
		}
		hand(event, kept.movesPointer);
	}
	// The messages come after the motions of the frame, at the last place of the pointer
	for (const auto& message : *sent)
	{
		SDL_Event event {};
		event.type = message.message == Message::Up ? SDL_MOUSEBUTTONUP : SDL_MOUSEBUTTONDOWN;
		event.button.timestamp = Device().Ticks();
		event.button.button = message.button == Button::Action ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
		event.button.state = message.message == Message::Up ? SDL_RELEASED : SDL_PRESSED;
		event.button.clicks = message.message == Message::Double ? mouse_clicks::k_DoublePress : mouse_clicks::k_PlainPress;
		event.button.x = _handPointer.x;
		event.button.y = _handPointer.y;
		hand(event, false);
		_handButtonsHeld = _handButtonsHeld || message.message != Message::Up;
		if (message.button == Button::Move && message.message == Message::Double)
		{
			_unbindableMap = static_cast<UnbindableActionMap>(static_cast<uint8_t>(_unbindableMap) |
			                                                  static_cast<uint8_t>(UnbindableActionMap::DOUBLE_CLICK));
		}
	}
	_handMessagesSent = static_cast<uint32_t>(sent->size());
	_handButtonsHeld = _handButtonsHeld || _handMessages.HandDown(Button::Action) || _handMessages.HandDown(Button::Move);
}

bool GameActionMap::HandButtonsHeld() const
{
	// A box that has the keyboard hides the actions, but not the buttons of the hand. Thus a click acts in the temple after
	// the player types the name of a saved game and the box closes.
	if (!_handMessagesSent.has_value())
	{
		return GetHandButton(BindableActionMap::MOVE) || GetHandButton(BindableActionMap::ACTION);
	}
	return _handButtonsHeld;
}

bool GameActionMap::GetHandButton(BindableActionMap action) const
{
	return (static_cast<uint64_t>(_bindableMap) & static_cast<uint64_t>(action)) != 0;
}

bool GameActionMap::GetHandButtonChanged(BindableActionMap action) const
{
	return ((static_cast<uint64_t>(_bindableMap) ^ static_cast<uint64_t>(_bindableMapPrevious)) &
	        static_cast<uint64_t>(action)) != 0;
}

std::optional<hand_messages::OnePressAction> GameActionMap::OnePressActionOfFrame() const
{
	// The game examines the presses in this sequence, and stops at the first press that acts
	constexpr std::array<std::tuple<alt_presses::Source, MouseInput, std::optional<hand_messages::Button>>,
	                     alt_presses::k_SourceCount>
	    k_Sources {{
	        {alt_presses::Source::LeftButton, MouseInput::LeftButton, hand_messages::Button::Move},
	        {alt_presses::Source::RightButton, MouseInput::RightButton, hand_messages::Button::Action},
	        {alt_presses::Source::MiddleButton, MouseInput::MiddleButton, std::nullopt},
	        {alt_presses::Source::WheelUp, MouseInput::WheelUp, std::nullopt},
	        {alt_presses::Source::WheelDown, MouseInput::WheelDown, std::nullopt},
	    }};
	const auto acted = _altPresses.ActedThisFrame();
	for (const auto& [source, mouse, button] : k_Sources)
	{
		if ((acted & (1u << static_cast<uint8_t>(source))) != 0 &&
		    MousePressActs(GetKeyBindings(), mouse, _blocked, _scriptHoldsScreen))
		{
			return hand_messages::OnePressAction {.button = button};
		}
	}
	return std::nullopt;
}

bool GameActionMap::IsKeyHeld(int scancode) const
{
	return scancode >= 0 && static_cast<size_t>(scancode) < _heldKeys.size() && _heldKeys.test(static_cast<size_t>(scancode));
}

void GameActionMap::HoldKey(int scancode)
{
	if (scancode >= 0 && static_cast<size_t>(scancode) < _heldKeys.size())
	{
		_heldKeys.set(static_cast<size_t>(scancode));
	}
}

void GameActionMap::ProcessEvent(const SDL_Event& event)
{
	if (event.type == SDL_MOUSEMOTION && IsDeskMouseEvent(event))
	{
		_pageMouseMoved = true;
	}
	if (event.type == SDL_KEYDOWN)
	{
		const auto key = event.key.keysym.scancode;
		_heldKeys.set(static_cast<size_t>(key));
		_keysDownThisFrame.set(static_cast<size_t>(key));
		// A key that goes down again before its waiting release stays held
		std::erase_if(_queuedReleases, [key](const SDL_Event& release) {
			return release.type == SDL_KEYUP && release.key.keysym.scancode == key;
		});
		// The held actions of the key, and the one-press action that the key and its modifier find
		_bindableMap = static_cast<BindableActionMap>(
		    (static_cast<uint64_t>(_bindableMap) & ~static_cast<uint64_t>(ActionsForKey(_bindings, key))) |
		    static_cast<uint64_t>(ActionsPressedByKeyDown(_bindings, key, event.key.keysym.mod, _blocked)));
		// The game reads Alt once a frame, after the mouse's presses. Thus Alt stops the mouse presses of this frame too.
		if (key == SDL_SCANCODE_LALT || key == SDL_SCANCODE_RALT)
		{
			TakeBackMousePresses(_altPresses.AltDown(OnePressMouseActions()));
		}
	}
	// The second press of a double click with the left button marks the double click, and presses none of the button's
	// actions again. The mark outlasts the press: it stays, through the button's letting go, until the camera takes it.
	// The second press holds the button until its release, which sends a release message.
	else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
	         mouse_clicks::IsDoublePress(event.button.clicks))
	{
		_doubleClickThisFrame = true;
		_doubleClickHeld = true;
		// While the messages of the hand's buttons wait, the double click waits with them
		if (!AltHeld() && !_handMessages.Waits(false))
		{
			_unbindableMap = static_cast<UnbindableActionMap>(static_cast<uint8_t>(_unbindableMap) |
			                                                  static_cast<uint8_t>(UnbindableActionMap::DOUBLE_CLICK));
			_doubleClickMarkedThisFrame = true;
		}
	}
	else if (event.type == SDL_MOUSEBUTTONDOWN)
	{
		const auto before = static_cast<uint64_t>(_bindableMap);
		const auto mod = Device().ModState();
		const uint8_t buttonMask = SDL_BUTTON(event.button.button);
		const uint8_t newComboMask = _currentMouseButtons | buttonMask;
		if (newComboMask != buttonMask)
		{
			if (_mouseModBindings.contains(newComboMask) && (_mouseModBindings[newComboMask].first & mod) != 0)
			{
				_bindableMap = static_cast<BindableActionMap>(
				    // Remove non-modded action
				    (static_cast<uint64_t>(_bindableMap) & ~static_cast<uint64_t>(_mouseBindings[newComboMask])) |
				    // Add modded action
				    static_cast<uint64_t>(_mouseModBindings[newComboMask].second));
				// Remove non-combo keys
				for (uint8_t i = 0; i < SDL_BUTTON_X2; ++i)
				{
					const uint8_t keyMask = (1 << i);
					if ((newComboMask & keyMask) != 0u && _mouseModBindings.contains(keyMask) &&
					    (_mouseModBindings[keyMask].first & mod) != 0)
					{
						_bindableMap = static_cast<BindableActionMap>(
						    static_cast<uint64_t>(_bindableMap) & ~static_cast<uint64_t>(_mouseModBindings[keyMask].second));
					}
				}
			}
			else if (_mouseBindings.contains(newComboMask))
			{
				_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) |
				                                              static_cast<uint64_t>(_mouseBindings[newComboMask]));
				// Remove non-combo keys
				for (uint8_t i = 0; i < SDL_BUTTON_X2; ++i)
				{
					const uint8_t keyMask = (1 << i);
					if ((newComboMask & keyMask) != 0u && _mouseBindings.contains(keyMask))
					{
						_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
						                                              ~static_cast<uint64_t>(_mouseBindings[keyMask]));
					}
				}
			}
		}
		else if (_mouseModBindings.contains(buttonMask) && (_mouseModBindings[buttonMask].first & mod) != 0)
		{
			_bindableMap = static_cast<BindableActionMap>(
			    // Remove non-modded action
			    (static_cast<uint64_t>(_bindableMap) & ~static_cast<uint64_t>(_mouseBindings[buttonMask])) |
			    // Add modded action
			    static_cast<uint64_t>(_mouseModBindings[buttonMask].second));
		}
		else if (_mouseBindings.contains(buttonMask))
		{
			_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) |
			                                              static_cast<uint64_t>(_mouseBindings[buttonMask]));
		}
		_currentMouseButtons |= buttonMask;
		// While Alt is held, the one-press actions of the button wait for Alt to go up
		constexpr std::array<std::pair<uint8_t, alt_presses::Source>, 3> k_Sources {{
		    {SDL_BUTTON_LEFT, alt_presses::Source::LeftButton},
		    {SDL_BUTTON_RIGHT, alt_presses::Source::RightButton},
		    {SDL_BUTTON_MIDDLE, alt_presses::Source::MiddleButton},
		}};
		if (const auto source =
		        std::ranges::find(k_Sources, event.button.button, &std::pair<uint8_t, alt_presses::Source>::first);
		    source != k_Sources.end())
		{
			PressThroughAlt(source->second, static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) & ~before));
		}
	}
	else if (event.type == SDL_MOUSEWHEEL)
	{
		_mouseWheelDelta += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.preciseY : event.wheel.preciseY;
		// A turn of the wheel shows that the mouse has one
		_wheelTurned = _wheelTurned || event.wheel.preciseY != 0.0f;
		const auto wheelAction = event.wheel.y > 0   ? _mouseWheelBinding[0].value_or(BindableActionMap::NONE)
		                         : event.wheel.y < 0 ? _mouseWheelBinding[1].value_or(BindableActionMap::NONE)
		                                             : BindableActionMap::NONE;
		_wheelActions |= static_cast<uint64_t>(wheelAction);
		if (event.wheel.y > 0)
		{
			_bindableMap =
			    static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) |
			                                   static_cast<uint64_t>(_mouseWheelBinding[0].value_or(BindableActionMap::NONE)));
			// While Alt is held, a turn of the wheel goes to the held actions only
			PressThroughAlt(alt_presses::Source::WheelUp, _mouseWheelBinding[0].value_or(BindableActionMap::NONE));
		}
		else if (event.wheel.y < 0)
		{
			_bindableMap =
			    static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) |
			                                   static_cast<uint64_t>(_mouseWheelBinding[1].value_or(BindableActionMap::NONE)));
			PressThroughAlt(alt_presses::Source::WheelDown, _mouseWheelBinding[1].value_or(BindableActionMap::NONE));
		}
	}
	else if (event.type == SDL_KEYUP)
	{
		const auto key = event.key.keysym.scancode;
		_heldKeys.reset(static_cast<size_t>(key));
		// When Alt goes up, the mouse presses that waited for it act
		if ((key == SDL_SCANCODE_LALT || key == SDL_SCANCODE_RALT) && !AltHeld())
		{
			ActWaitedPresses(_altPresses.AltUp(OnePressMouseActions()));
		}
		// The game keeps each key press until the frame reads it, so a key that goes down and up in one frame is not lost.
		// Its actions stay pressed for this frame and the next frame lets go of them.
		if (_keysDownThisFrame.test(static_cast<size_t>(key)))
		{
			_queuedReleases.emplace_back(event);
			return;
		}
		_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
		                                              ~static_cast<uint64_t>(ActionsForKey(_bindings, key)));
	}
	else if (event.type == SDL_MOUSEBUTTONUP)
	{
		const uint8_t buttonMask = SDL_BUTTON(event.button.button);
		if (event.button.button == SDL_BUTTON_LEFT && std::exchange(_doubleClickHeld, false))
		{
			_doubleClickReleaseThisFrame = true;
		}
		if (_mouseBindings.contains(buttonMask))
		{
			_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
			                                              ~static_cast<uint64_t>(_mouseModBindings[buttonMask].second));
			_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
			                                              ~static_cast<uint64_t>(_mouseBindings[buttonMask]));
		}
		// Remove combo keys
		for (uint8_t i = 0; i < SDL_BUTTON_X2; ++i)
		{
			const uint8_t keyMask = (1 << i);
			const uint8_t comboMask = keyMask | buttonMask;
			if (buttonMask != comboMask && _mouseBindings.contains(comboMask))
			{
				_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
				                                              ~static_cast<uint64_t>(_mouseModBindings[comboMask].second));
				_bindableMap = static_cast<BindableActionMap>(static_cast<uint64_t>(_bindableMap) &
				                                              ~static_cast<uint64_t>(_mouseBindings[comboMask]));
			}
		}
		_currentMouseButtons &= ~buttonMask;
	}
	else if (event.type == SDL_MOUSEMOTION)
	{
		// Several moves can come in a frame, and the frame's delta is all of them
		_mouseMotion.Moved({event.motion.xrel, event.motion.yrel});
		// The player's own movements of the mouse send the messages. A hand demonstration sends its places itself.
		if (!_playerMouseBlocked && !_cursorFreeze.IsFrozen())
		{
			const bool fixedFrameTime = Locator::time::has_value() && Locator::time::value().GetFixedFrameTime().has_value();
			_helpMouseMoves.Message(help::MessageTime(event.motion.timestamp, Device().Ticks(), HelpClockNow(), fixedFrameTime),
			                        {event.motion.x, event.motion.y});
		}
		// While the window has the mouse, its own movement was taken as the event came in
		if (!_pointerScaled)
		{
			_pushMotion += glm::ivec2(event.motion.xrel, event.motion.yrel);
		}
	}
}

std::array<std::optional<glm::vec3>, 2> GameActionMap::GetHandPositions() const
{
	// The hands that this computer moves
	auto handPositions = Locator::handSystem::value().GetOwnHandPositions();

	return {{
	    handPositions[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Left)],
	    handPositions[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Right)],
	}};
}
