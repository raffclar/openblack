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
#include <functional>
#include <optional>
#include <span>
#include <variant>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "BindableActions.h"
#include "Common/InputSteps.h"
#include "InputLock.h"
#include "KeyBindings.h"

union SDL_Event;

namespace openblack::input
{

class GameActionInterface
{
	template <typename T, typename... Args>
	static T GetAnyAccumulateActions(Args... actions)
	{
		T accumulator = T::NONE;
		((accumulator = static_cast<T>(static_cast<std::underlying_type_t<T>>(accumulator) |
		                               static_cast<std::underlying_type_t<T>>(actions))),
		 ...);
		return accumulator;
	}

public:
	virtual ~GameActionInterface() = default;

	// clang-format is having trouble with requires
	// clang-format off
	template <typename... Args>
	    requires(... && (std::is_same_v<Args, BindableActionMap> || std::is_same_v<Args, UnbindableActionMap>))
	[[nodiscard]] bool GetAny(Args... actions) const
	{
		const auto bindableAccumulator = GetAnyAccumulateActions<BindableActionMap>(actions...);
		const auto unbindableAccumulator = GetAnyAccumulateActions<UnbindableActionMap>(actions...);
		return GetBindable(bindableAccumulator) || GetUnbindable(unbindableAccumulator);
	}
	// clang-format on

	[[nodiscard]] bool Get(ActionMap action) const
	{
		return std::visit(
		    [&](auto&& arg) {
			    using T = std::decay_t<decltype(arg)>;
			    if constexpr (std::is_same_v<T, BindableActionMap>)
			    {
				    return GetBindable(arg);
			    }
			    else if constexpr (std::is_same_v<T, UnbindableActionMap>)
			    {
				    return GetUnbindable(arg);
			    }
		    },
		    action);
	}

	[[nodiscard]] bool GetChanged(ActionMap action) const
	{
		return std::visit(
		    [&](auto&& arg) {
			    using T = std::decay_t<decltype(arg)>;
			    if constexpr (std::is_same_v<T, BindableActionMap>)
			    {
				    return GetBindableChanged(arg);
			    }
			    else if constexpr (std::is_same_v<T, UnbindableActionMap>)
			    {
				    return GetUnbindableChanged(arg);
			    }
		    },
		    action);
	}

	[[nodiscard]] bool GetRepeat(ActionMap action) const
	{
		return std::visit(
		    [&](auto&& arg) {
			    using T = std::decay_t<decltype(arg)>;
			    if constexpr (std::is_same_v<T, BindableActionMap>)
			    {
				    return GetBindableRepeat(arg);
			    }
			    else if constexpr (std::is_same_v<T, UnbindableActionMap>)
			    {
				    return GetUnbindableRepeat(arg);
			    }
		    },
		    action);
	}

	[[nodiscard]] virtual bool GetBindable(BindableActionMap action) const = 0;
	[[nodiscard]] virtual bool GetUnbindable(UnbindableActionMap action) const = 0;
	[[nodiscard]] virtual bool GetBindableChanged(BindableActionMap action) const = 0;
	[[nodiscard]] virtual bool GetUnbindableChanged(UnbindableActionMap action) const = 0;
	[[nodiscard]] virtual bool GetBindableRepeat(BindableActionMap action) const = 0;
	[[nodiscard]] virtual bool GetUnbindableRepeat(UnbindableActionMap action) const = 0;
	[[nodiscard]] virtual glm::uvec2 GetMousePosition() const = 0;
	[[nodiscard]] virtual glm::ivec2 GetMouseDelta() const = 0;
	/// The mouse's own movement this frame, with the part that the screen's sides stopped the pointer from following:
	/// while the window has the mouse, the mouse's movement before the pointer's speed; else the pointer's movement
	[[nodiscard]] virtual glm::ivec2 GetMousePushDelta() const { return GetMouseDelta(); }
	/// The movements of the mouse that the help counts in this frame. Each call takes them, so the next call gives the
	/// ones that came after it.
	[[nodiscard]] virtual uint32_t TakeMouseMoves() { return 0; }
	/// The places of the pointer that the interface got with the last call of TakeMouseMoves, in window pixels, in the
	/// sequence that they came. The gestures take a sample at each of these places.
	[[nodiscard]] virtual std::span<const glm::ivec2> GetMousePlaces() const { return {}; }
	/// The places of TakeMouseMoves that no pass of the interface took yet. The first pass of the interface after
	/// TakeMouseMoves takes them all, and a later pass gets none: the turn's pass when the frame does a turn, else the
	/// frame's pass.
	[[nodiscard]] virtual std::span<const glm::ivec2> TakeInterfacePlaces() { return GetMousePlaces(); }
	/// The messages of the mouse buttons that the interface gets in this frame: a press or a release of the Action
	/// button, a press or a release of the Move button, a double click of the left button, and the release of the second
	/// press of that double click. Each kind sends one message at most.
	[[nodiscard]] virtual uint32_t GetButtonMessages() const { return 0; }
	/// A message of the mouse from a path that the testbed draws as if with the hand, at the place in window pixels. The
	/// message comes at the time of the clock that the help reads, as a message of the player's mouse does.
	virtual void DrawnMouseMessage(glm::ivec2 /*position*/) {}
	/// A place of the mouse that a hand demonstration replays, at the place in window pixels. The interface gets the
	/// place at once, as each recorded move is one message of its own.
	virtual void ReplayedMousePlace(glm::ivec2 /*position*/) {}
	/// Mouse wheel notches turned this frame, positive away from the user
	[[nodiscard]] virtual float GetMouseWheelDelta() const = 0;
	[[nodiscard]] virtual std::array<std::optional<glm::vec3>, 2> GetHandPositions() const = 0;
	/// Divides the mouse of this frame across the fixed steps of the input that the frame takes (see input_steps). Call it
	/// one time a frame.
	virtual void SplitInput([[maybe_unused]] const input_steps::Steps& steps) {}
	/// While a step is set, the mouse reads as the part of the frame that the step takes: the cursor, its movements and
	/// the wheel. With no step, the mouse reads as the whole frame again.
	virtual void UseInputStep([[maybe_unused]] std::optional<uint32_t> step) {}

	/// The options screen's actions and what each is bound to now
	[[nodiscard]] virtual std::span<const KeyBinding> GetKeyBindings() const { return DefaultKeyBindings(); }
	/// Binds an action to a key chord, or unbinds its key
	virtual void SetKeyBinding([[maybe_unused]] BindableActionMap action, [[maybe_unused]] std::optional<KeyChord> key) {}
	/// Puts every binding back to the game's defaults
	virtual void ResetKeyBindings() {}
	/// The game's defaults for the mouse as it is now: the defaults for a mouse with no wheel apply when the system says
	/// that the mouse has no wheel and the wheel has not turned since the game started
	[[nodiscard]] virtual const KeyBindingTable& GetDefaultKeyBindings() const { return DefaultKeyBindings(); }
	/// Replaces every binding, the keys and the mouse inputs, as the Controls page or the profile gives them
	virtual void SetKeyBindings([[maybe_unused]] const KeyBindingTable& bindings) {}
	/// Presses an action's key for one frame, as if the player had, so its handling can be tried out
	virtual void QueuePress([[maybe_unused]] BindableActionMap action) {}
	/// Whether a double click is waiting, and takes it: a double click is marked as its second press comes and stays
	/// marked, whatever the button does next, until the camera takes it. DOUBLE_CLICK reads the mark without taking it.
	[[nodiscard]] virtual bool TakeDoubleClick() { return false; }
	/// Whether presses are waiting to be made
	[[nodiscard]] virtual bool HasQueuedPresses() const { return false; }

	/// A pointer the testbed's scenarios move and press in place of the mouse: where it is in the window and the
	/// buttons held, as SDL's button masks
	struct ScriptedPointer
	{
		glm::ivec2 position {0, 0};
		uint32_t buttons {0};
	};
	/// Reads the scripted pointer in place of the mouse, or the mouse again
	virtual void SetScriptedPointer([[maybe_unused]] std::optional<ScriptedPointer> pointer) {}
	/// While set (a hand demonstration plays), the player's own mouse moves, buttons and wheel don't reach the game; the
	/// game's own injected ones still do
	virtual void SetPlayerMouseBlocked([[maybe_unused]] bool blocked) {}
	[[nodiscard]] virtual std::optional<ScriptedPointer> GetScriptedPointer() const { return std::nullopt; }
	/// Just before the frame takes its events from the window's queue: the scripted pointer takes its moves and buttons
	/// sent as pumped events (see ScriptedMouse), as SDL takes a real mouse's as it pumps them
	virtual void PumpScriptedPointer() {}
	/// While an agent drives the game through the debug inspector, the player's mouse and keyboard are kept out (see
	/// InputLock): their events are dropped before the game, the debug windows and the camera see them, and the pointer
	/// stays where the game's own input last put it
	virtual void SetInputLockMode([[maybe_unused]] LockMode mode) {}
	[[nodiscard]] virtual LockMode GetInputLockMode() const { return LockMode::Unlocked; }
	/// Once a frame with the inspector: whether a client is connected, and the seconds since the last frame
	virtual void UpdateInputLock([[maybe_unused]] bool clientConnected, [[maybe_unused]] float seconds) {}
	/// Whether the player's input is kept out now
	[[nodiscard]] virtual bool IsPlayerInputBlocked() const { return false; }
	/// Whether an event from the window's queue reaches the game, under the lock
	[[nodiscard]] virtual bool AdmitEvent([[maybe_unused]] const SDL_Event& event) { return true; }
	/// Just before the frame takes its events from the window's queue: reads the turn of the wheel of the desk mouse that
	/// waits in the queue. On the desktop the game ignores a forward turn of about 17 notches or more in one frame (see
	/// focus_loss::KeptWheelUnits), and AdmitEvent then drops the frame's wheel events of the desk mouse.
	virtual void ReadWheelOfFrame() {}
	/// The let goes of the desk mouse's held buttons that the game makes when the desktop window loses the focus. Read
	/// them after each event from the window's queue, and give them to the game as the window's own events.
	virtual void TakeFocusReleases([[maybe_unused]] const std::function<void(SDL_Event&)>& take) {}
	/// The buttons of the desk mouse that the game reads as held, as SDL's masks. A button that the game let go of at a
	/// lost focus reads up until the window system sends its let go or a new press.
	[[nodiscard]] virtual uint32_t GetDeskButtons() const { return 0; }
	/// Puts the player's mouse events at the pointer the game follows: while the window has the mouse, the pointer moves
	/// at the screen's pointer speed, so the same mouse movement sweeps the same share of the view as on the game's
	/// 800x600 screen. Called for each admitted event before the game sees it
	virtual void PointPlayerEvent([[maybe_unused]] SDL_Event& event) {}
	/// Gives each press and each letting go of a mouse button the count of clicks that the game gets from Windows: 2 for
	/// the second press of a double click, else 1 (see mouse_clicks::Clicks). Call it for each event from the window's
	/// queue, after PointPlayerEvent and before the game reads the event.
	virtual void PairClicks([[maybe_unused]] SDL_Event& event) {}
	/// The mouse buttons that plain presses hold, as a mask of SDL_BUTTON values. The second press of a double click does
	/// not hold its button.
	[[nodiscard]] virtual uint32_t PlainHeldButtons() const { return 0; }
	/// How many pixels the player's pointer moves for each pixel the mouse would move the system's cursor: the screen's
	/// pointer speed while the window has the mouse, else 1
	[[nodiscard]] virtual float GetPointerScale() const { return 1.0f; }
	/// The multiplier on the screen-matched pointer speed, for the debug windows to try other speeds
	virtual void SetPointerSpeedMultiplier([[maybe_unused]] float multiplier) {}
	[[nodiscard]] virtual float GetPointerSpeedMultiplier() const { return 1.0f; }
	/// Where the pointer the game follows is in the window, and its buttons held as SDL's masks: the mouse's, the scripted
	/// pointer's, or none held while the player's devices are kept out
	[[nodiscard]] virtual glm::ivec2 GetPointerPosition() const { return {GetMousePosition()}; }
	[[nodiscard]] virtual uint32_t GetPointerButtons() const { return 0; }
	/// Whether the pointer is known yet: the player's cursor has been over the window, or a script or the debug inspector
	/// holds the pointer. Until then the pointer the game reports only rests in the middle of the window
	[[nodiscard]] virtual bool IsPointerKnown() const { return true; }
	/// A key held by a script or the debug inspector rather than on the keyboard, by its SDL scancode: it stays held until
	/// its own key-up comes, though the keyboard says it is up
	virtual void HoldScriptedKey([[maybe_unused]] int scancode, [[maybe_unused]] bool held) {}
	/// The modifiers that the keys held by a script or the debug inspector make, as SDL's modifier bits. The game's own key
	/// events carry them, as a real key's event carries the modifiers that the keyboard holds.
	[[nodiscard]] virtual uint16_t ScriptedModifiers() const { return 0; }
	/// Whether a key is held, by its SDL scancode: it went down and its key-up has not come
	[[nodiscard]] virtual bool IsKeyHeld([[maybe_unused]] int scancode) const { return false; }
	/// A key went down. The scripts see the key as held also when the game takes the key before the action map, as the game
	/// does with Escape in play. The key up comes to the action map as usual.
	virtual void HoldKey([[maybe_unused]] int scancode) {}
	/// Whether the mouse's wheel has turned since the game started
	[[nodiscard]] virtual bool WheelTurned() const { return false; }
	/// The mouse buttons that are down now, as SDL button masks, also while a dialog takes the mouse's events
	[[nodiscard]] virtual uint32_t GetHeldMouseButtons() const { return 0; }
	/// True when the press of the action in this frame came from a mouse press that waited for Alt to go up
	[[nodiscard]] virtual bool WaitedMousePress([[maybe_unused]] BindableActionMap action) const { return false; }
	/// Keeps a press, a let go or a motion of the mouse for the hand. The hand gets the frame's events at the end of the
	/// frame. The pointer moves with a kept motion when movesPointer is true.
	virtual void KeepHandEvent([[maybe_unused]] const SDL_Event& event, [[maybe_unused]] bool movesPointer) {}
	/// Gives the hand the events of this frame that it can have now, in sequence. While Alt is held, the presses and let
	/// goes of the hand's buttons wait. The first frame without Alt sends their messages after the motions.
	virtual void TakeHandEvents([[maybe_unused]] const std::function<void(const SDL_Event&, bool)>& hand) {}
	/// True when the hand has a press of Move or Action and not its let go. While the hand's messages wait, as with Alt
	/// held, this does not change. When a frame sends the messages that waited, a press in them reads as held for that
	/// frame, also when its let go comes in the same frame.
	/// A box that has the keyboard hides the actions of the player, but it does not hide these buttons.
	[[nodiscard]] virtual bool HandButtonsHeld() const { return GetAny(BindableActionMap::MOVE, BindableActionMap::ACTION); }
	/// As Get for Move and Action, but a box that has the keyboard does not hide them. The grip of the land, the gestures
	/// and the leash follow the messages of the mouse buttons, and not the actions of the player.
	[[nodiscard]] virtual bool GetHandButton(BindableActionMap action) const { return GetBindable(action); }
	/// As GetChanged for Move and Action, but a box that has the keyboard does not hide them
	[[nodiscard]] virtual bool GetHandButtonChanged(BindableActionMap action) const { return GetBindableChanged(action); }
	/// Puts the cursor, and the pointer, somewhere in the window, as the camera does dragging round the screen's edge
	virtual void WarpCursor([[maybe_unused]] glm::ivec2 position) {}
	/// Where the cursor was put this frame, if it was
	[[nodiscard]] virtual std::optional<glm::ivec2> GetCursorWarp() const { return std::nullopt; }
	/// Actions the land's scripts don't allow now, which read as not held
	virtual void SetBlockedActions([[maybe_unused]] BindableActionMap actions) {}
	/// Whether a script holds the screen now. Then no press of the mouse does a one-press action.
	virtual void SetScriptHoldsScreen([[maybe_unused]] bool held) {}
	/// A key goes down, a repeat of a held key too: whether a box on the screen takes the keyboard now. The answer
	/// stays until the next key goes down. While a box has the keyboard, every action reads as not held
	virtual void BoxKeyDown([[maybe_unused]] bool boxWantsKeys) {}
	/// A new frame of input starts: no key went down in it yet
	virtual void StartKeyFrame() {}
	/// A key goes down, a repeat of a held key too. False when the key does nothing: it is the same key, with the same
	/// modifiers, as the last key down that the frame keeps, or the frame keeps the full number of key downs
	[[nodiscard]] virtual bool KeepKeyDown([[maybe_unused]] const SDL_Event& event) { return true; }
	/// The player answers a message box of the game, which gives the keyboard back at once
	virtual void BoxAnswered() {}
	/// Whether a box has the keyboard, as the last key that went down found it
	[[nodiscard]] virtual bool BoxHasKeyboard() const { return false; }
	/// Whether the camera the player has can be turned with the mouse, which holds the cursor still while it is
	virtual void AllowCursorFreeze([[maybe_unused]] bool allowed) {}
	/// The cursor is held still while the mouse turns the camera, and the pointer's position isn't followed
	[[nodiscard]] virtual bool IsCursorFrozen() const { return false; }
	/// The cursor's image is pinned where it is as the hand scoops, and is free again once let go. Only the drawn image
	/// stays: the pointer the hand, the gestures and the camera follow keeps moving with the mouse
	virtual void PinCursor([[maybe_unused]] bool pinned) {}
	/// Where the cursor's image is drawn: where it was pinned, else at the pointer. openblack draws the hand as the cursor
	/// and no separate image
	[[nodiscard]] virtual glm::ivec2 GetCursorImagePosition() const { return {GetMousePosition()}; }

	virtual void Frame() = 0;
	virtual void ProcessEvent(const SDL_Event& event) = 0;
};
} // namespace openblack::input
