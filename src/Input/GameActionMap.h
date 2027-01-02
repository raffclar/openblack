/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <bitset>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <SDL_events.h>
#include <SDL_keyboard.h>
#include <SDL_mouse.h>
#include <glm/vec3.hpp>

#include "AltHeldPresses.h"
#include "BoxKeyboard.h"
#include "CursorFreeze.h"
#include "FocusLoss.h"
#include "GameActionMapInterface.h"
#include "HandButtonMessages.h"
#include "Help/MouseMoves.h"
#include "KeyBuffer.h"
#include "MouseClicks.h"
#include "MouseMotion.h"
#include "PlatformKeys.h"
#include "PointerSpeed.h"
#include "Windowing/WindowPixels.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp"
#endif

namespace openblack::input
{
class GameActionMap final: public GameActionInterface
{

public:
	/// The defaults for a mouse with no wheel apply from the start when the system says that the mouse has no wheel
	explicit GameActionMap(bool systemSaysWheel = true, edition::Edition edition = edition::Edition::Base);
	GameActionMap(const GameActionMap&) = delete;
	GameActionMap& operator=(const GameActionMap&) = delete;

	[[nodiscard]] bool GetBindable(BindableActionMap action) const final;
	[[nodiscard]] bool GetUnbindable(UnbindableActionMap action) const final;
	[[nodiscard]] bool GetBindableChanged(BindableActionMap action) const final;
	[[nodiscard]] bool GetUnbindableChanged(UnbindableActionMap action) const final;
	[[nodiscard]] bool GetBindableRepeat(BindableActionMap action) const final;
	[[nodiscard]] bool GetUnbindableRepeat(UnbindableActionMap action) const final;
	[[nodiscard]] glm::uvec2 GetMousePosition() const final;
	[[nodiscard]] glm::ivec2 GetMouseDelta() const final;
	[[nodiscard]] glm::ivec2 GetMousePushDelta() const final;
	[[nodiscard]] uint32_t TakeMouseMoves() final;
	[[nodiscard]] std::span<const glm::ivec2> TakeInterfacePlaces() final;
	[[nodiscard]] uint32_t GetButtonMessages() const final;
	[[nodiscard]] std::span<const glm::ivec2> GetMousePlaces() const final;
	void DrawnMouseMessage(glm::ivec2 position) final;
	void ReplayedMousePlace(glm::ivec2 position) final;
	[[nodiscard]] float GetMouseWheelDelta() const final;
	[[nodiscard]] std::array<std::optional<glm::vec3>, 2> GetHandPositions() const final;
	void SplitInput(const input_steps::Steps& steps) final;
	void UseInputStep(std::optional<uint32_t> step) final;

	[[nodiscard]] std::span<const KeyBinding> GetKeyBindings() const final;
	void SetKeyBinding(BindableActionMap action, std::optional<KeyChord> key) final;
	void ResetKeyBindings() final;
	[[nodiscard]] const KeyBindingTable& GetDefaultKeyBindings() const final;
	void SetKeyBindings(const KeyBindingTable& bindings) final;
	void QueuePress(BindableActionMap action) final;
	[[nodiscard]] bool TakeDoubleClick() final;
	[[nodiscard]] bool HasQueuedPresses() const final;

	void SetScriptedPointer(std::optional<ScriptedPointer> pointer) final;
	void SetPlayerMouseBlocked(bool blocked) final { _playerMouseBlocked = blocked; }
	[[nodiscard]] std::optional<ScriptedPointer> GetScriptedPointer() const final;
	void PumpScriptedPointer() final;
	void HoldScriptedKey(int scancode, bool held) final;
	[[nodiscard]] uint16_t ScriptedModifiers() const final;
	void SetInputLockMode(LockMode mode) final;
	[[nodiscard]] LockMode GetInputLockMode() const final { return _lock.Mode(); }
	void UpdateInputLock(bool clientConnected, float seconds) final;
	[[nodiscard]] bool IsPlayerInputBlocked() const final { return _lock.Locked(); }
	[[nodiscard]] bool AdmitEvent(const SDL_Event& event) final;
	void ReadWheelOfFrame() final;
	void TakeFocusReleases(const std::function<void(SDL_Event&)>& take) final;
	[[nodiscard]] uint32_t GetDeskButtons() const final;
	void PointPlayerEvent(SDL_Event& event) final;
	void PairClicks(SDL_Event& event) final;
	[[nodiscard]] uint32_t PlainHeldButtons() const final { return _clicks.HeldButtons(); }
	[[nodiscard]] float GetPointerScale() const final;
	void SetPointerSpeedMultiplier(float multiplier) final { _pointerSpeedMultiplier = multiplier; }
	[[nodiscard]] float GetPointerSpeedMultiplier() const final { return _pointerSpeedMultiplier; }
	[[nodiscard]] glm::ivec2 GetPointerPosition() const final;
	[[nodiscard]] uint32_t GetPointerButtons() const final;
	[[nodiscard]] bool IsPointerKnown() const final;
	void WarpCursor(glm::ivec2 position) final;
	[[nodiscard]] std::optional<glm::ivec2> GetCursorWarp() const final;
	void SetBlockedActions(BindableActionMap actions) final { _blocked = actions; }
	void SetScriptHoldsScreen(bool held) final { _scriptHoldsScreen = held; }
	void BoxKeyDown(bool boxWantsKeys) final { _boxKeyboard.KeyDown(boxWantsKeys); }
	void StartKeyFrame() final { _keyBuffer.StartFrame(); }
	[[nodiscard]] bool KeepKeyDown(const SDL_Event& event) final;
	void BoxAnswered() final { _boxKeyboard.Answered(); }
	[[nodiscard]] bool BoxHasKeyboard() const final { return _boxKeyboard.Taken(); }
	void AllowCursorFreeze(bool allowed) final;
	void PinCursor(bool pinned) final;
	[[nodiscard]] glm::ivec2 GetCursorImagePosition() const final;
	[[nodiscard]] bool IsCursorFrozen() const final;

	void Frame() final;
	void ProcessEvent(const SDL_Event& event) final;
	[[nodiscard]] bool IsKeyHeld(int scancode) const final;
	void HoldKey(int scancode) final;
	[[nodiscard]] bool WheelTurned() const final { return _wheelTurned; }
	[[nodiscard]] uint32_t GetHeldMouseButtons() const final { return PointerState(nullptr); }
	[[nodiscard]] bool WaitedMousePress(BindableActionMap action) const final;
	void KeepHandEvent(const SDL_Event& event, bool movesPointer) final;
	void TakeHandEvents(const std::function<void(const SDL_Event&, bool)>& hand) final;
	[[nodiscard]] bool HandButtonsHeld() const final;

private:
	BindableActionMap _bindableMap = BindableActionMap::NONE;
	UnbindableActionMap _unbindableMap = UnbindableActionMap::NONE;
	BindableActionMap _bindableMapPrevious = BindableActionMap::NONE;
	UnbindableActionMap _unbindableMapPrevious = UnbindableActionMap::NONE;
	/// Puts the mouse's bindings in the lookups the mouse events use, after the table changes
	void ApplyMouseBindings();
	/// Lets go of the keys whose letting go went elsewhere, as to a text field of the debug windows
	void ReleaseKeysNoLongerHeld();
	/// The buttons held and where the pointer is, the mouse's or the scripted pointer's
	uint32_t PointerState(glm::ivec2* position) const;
	/// The window lost the focus: the frame's wheel and movement go, and the game lets go of the held buttons
	void LoseFocus();
	/// Makes the presses queued for testing, and lets go of last frame's
	void ApplyQueuedPresses();
	/// True while Alt is down, on either side
	[[nodiscard]] bool AltHeld() const;
	/// The one-press action that each mouse button and each turn of the wheel does now
	[[nodiscard]] alt_presses::SourceActions OnePressMouseActions() const;
	/// The first press of the mouse in this frame that does a one-press action, in the sequence of the game
	[[nodiscard]] std::optional<hand_messages::OnePressAction> OnePressActionOfFrame() const;
	/// Presses, for this frame, the one-press actions of the mouse that waited for a later frame
	void ActWaitedPresses(uint64_t actions);
	/// Lets go of the one-press actions of mouse presses that do not act in this frame after all
	void TakeBackMousePresses(uint64_t actions);
	/// Sends a press of a mouse input through the rule of the kept presses. The actions that the press added and that
	/// act once stay only when the rule lets them act.
	void PressThroughAlt(alt_presses::Source source, BindableActionMap added);

	/// What each of the options screen's actions is bound to, starting as the game's defaults
	/// The computer's system says that the mouse has a wheel
	bool _systemSaysWheel;
	/// The edition that gives the default controls
	edition::Edition _edition;
	KeyBindingTable _bindings;
	/// The keys down, as pressed, so their letting go can be made up when it goes elsewhere
	std::bitset<SDL_NUM_SCANCODES> _heldKeys;
	/// The keys that went down in this frame. A key that goes down and up in one frame shows as pressed for the frame,
	/// and its release waits for the next frame.
	std::bitset<SDL_NUM_SCANCODES> _keysDownThisFrame;
	/// Whether the second press of a double click came in this frame
	bool _doubleClickThisFrame {false};
	/// Whether the second press of a double click holds the left button, and whether its release came in this frame.
	/// That release sends a release message of the button, as each release does.
	bool _doubleClickHeld {false};
	bool _doubleClickReleaseThisFrame {false};
	/// The keys a script or the inspector holds down, which the keyboard doesn't
	std::bitset<SDL_NUM_SCANCODES> _scriptedKeys;
	std::vector<BindableActionMap> _queuedPresses;
	/// The events that let go of last frame's queued presses
	std::vector<SDL_Event> _queuedReleases;
	/// The actions without a key pressed for testing, let go of the next frame
	BindableActionMap _queuedHeld = BindableActionMap::NONE;
	/// The last frame took no step of the input, so a queued press that it held was not seen by the steps
	bool _noInputStepLastFrame {false};
	/// How many frames a queued press has been held for longer, while it waits for a step of the input
	uint32_t _queuedHoldFrames {0};
	std::unordered_map<int /*mousebutton*/, BindableActionMap> _mouseBindings;
	std::unordered_map<int /*mousebutton*/, std::pair<SDL_Keymod, BindableActionMap>> _mouseModBindings;
	uint8_t _currentMouseButtons = 0;
	std::array<std::optional<BindableActionMap>, 2> _mouseWheelBinding; // up, down
	glm::uvec2 _mousePosition;
	/// The mouse's own movement this frame, without the cursor's jumps when the game puts it somewhere
	MouseMotion _mouseMotion;
	/// The mouse's own movement this frame, which the screen's sides do not stop
	glm::ivec2 _pushMotion {0, 0};
	/// The places of the pointer that the interface gets: the help compares them to count the movements of the mouse,
	/// and the gestures take a sample at each
	help::MouseMoves _helpMouseMoves;
	/// The places that the interface got in this frame
	std::vector<glm::ivec2> _mousePlaces;
	/// Whether a pass of the interface took the places of the last TakeMouseMoves
	bool _interfaceTookPlaces {false};
	float _mouseWheelDelta = 0.0f;
	/// The mouse's wheel has turned since the game started
	bool _wheelTurned {false};
	/// The actions that the wheel pressed in this frame
	uint64_t _wheelActions {0};
	/// The one-press actions of the mouse wait while Alt is held, as the game does
	alt_presses::AltHeldPresses _altPresses;
	/// The one-press actions that act in this frame from mouse presses that waited for Alt
	uint64_t _waitedMousePresses {0};
	/// The rule that holds the messages of the hand's buttons while Alt is held
	hand_messages::HandButtonMessages _handMessages;
	/// Which presses of the mouse buttons are double clicks, with the time and the box of this system
	mouse_clicks::Clicks _clicks {mouse_clicks::SystemSettings()};
	/// A mouse event of this frame for the hand
	struct KeptHandEvent
	{
		SDL_Event event;
		bool movesPointer;
	};
	std::vector<KeptHandEvent> _handEvents;
	/// The last place of the pointer that a kept event told. The messages that waited come at this place.
	glm::ivec2 _handPointer {0};
	/// The double click of this frame marked itself when it came
	bool _doubleClickMarkedThisFrame {false};
	/// The count of the hand's button messages in this frame, when they came from the rule of the hand's messages
	std::optional<uint32_t> _handMessagesSent;
	/// Move or Action is held as the hand has them, when the messages of this frame came from the rule
	bool _handButtonsHeld {false};
	/// A script holds the screen, so no press of the mouse does a one-press action
	bool _scriptHoldsScreen {false};
	/// Where the cursor was at the end of the last frame, and whether the game put it somewhere in this frame
	glm::ivec2 _lastFramePosition {0, 0};
	bool _cursorJumped {false};
	/// The mouse of this frame divided across the fixed steps of the input, and the step that the mouse reads as now
	input_steps::MouseSplit _mouseSplit;
	std::array<input_steps::StepMouse, input_steps::k_MostSteps> _stepMice {};
	std::optional<uint32_t> _inputStep;
	/// Holds the cursor while the mouse turns the camera
	CursorFreeze _cursorFreeze;
	bool _cursorFreezeAllowed {false};
	/// Where the cursor is pinned, while it is
	std::optional<glm::ivec2> _cursorPinnedAt;
	bool _cursorPinned {false};
	std::optional<ScriptedPointer> _scriptedPointer;
	/// Whether the window has had the player's cursor over it: until then SDL knows nothing of where it is
	bool _playerCursorSeen {false};
	/// Whether the mouse of the player moved over the page. A web browser tells the position of the cursor only then.
	bool _pageMouseMoved {false};
	bool _playerMouseBlocked {false};
	/// Whether the window has the focus, from the last focus event that came. Until one comes, the window tells it.
	std::optional<bool> _windowFocus;
	/// The buttons of the desk mouse that the game let go of at a lost focus
	focus_loss::ReleasedButtons _releasedButtons;
	/// The let goes of the buttons at a lost focus, for the game to read after the focus event
	std::vector<SDL_Event> _focusReleases;
	/// Whether the game keeps the turn of the wheel of the desk mouse in this frame
	bool _deskWheelKept {true};
	std::optional<glm::ivec2> _cursorWarp;
	BindableActionMap _blocked = BindableActionMap::NONE;
	/// While a box has the keyboard, no action reads as held
	box_keyboard::Latch _boxKeyboard;
	key_buffer::Buffer _keyBuffer;
	/// The actions that read as not held now: the ones that the scripts block, or all while a box has the keyboard
	[[nodiscard]] uint64_t HiddenActions() const;
	/// Keeps the player's mouse and keyboard out while an agent drives the game
	InputLock _lock;
	/// Logs the lock opening or closing
	void LogLock(bool wasLocked) const;
	/// Once the lock has changed: an agent taking the game finds the pointer in the middle of the window
	void LockChanged(bool wasLocked);
	/// Until the window has had the player's cursor over it, the pointer rests in the middle of the window
	void RestPointerUntilCursorSeen();
	/// Puts the player's own cursor somewhere in the window, noting the jump so it isn't taken for the mouse moving
	void WarpPlayerCursor(glm::ivec2 position);

	/// The player's pointer moved by the mouse at the screen's pointer speed, while the window has the mouse
	pointer_speed::ScaledPointer _scaledPointer;
	/// Whether the window has the mouse: its movements come to the window alone and move the scaled pointer
	bool _pointerScaled {false};
	/// The multiplier on the screen-matched speed, for the session
	float _pointerSpeedMultiplier {pointer_speed::k_DefaultMultiplier};
	/// Whether the window may take the player's mouse now: it can hold the mouse, and no script or hand demonstration has
	/// the pointer
	[[nodiscard]] bool CanScalePointer() const;
	/// Whether the window keeps the mouse that it took: it can hold the mouse, and no script has the pointer. A hand
	/// demonstration does not let the mouse go, so that the pointer stays in the window.
	[[nodiscard]] bool KeepsScaledPointer() const;
	/// Whether the window can hold the player's mouse now: the window has the keyboard, no agent has the input, and the
	/// pointer's speed isn't the system cursor's
	[[nodiscard]] bool CanHoldMouse() const;
	/// The window takes the mouse, the pointer starting where the system's cursor is
	void StartScaledPointer(glm::ivec2 at);
	/// The window lets the mouse go, the system's cursor left where the pointer was
	void StopScaledPointer();

	/// The pointer lock of the web page. While the page holds it, the mouse moves the scaled pointer, as on the desktop
	/// while the window has the mouse.
	platform_keys::PointerHold _pointerHold;
	/// On the web, start or stop the scaled pointer as the page takes or frees the pointer
	void FollowPagePointerLock();
	/// On the web, the first Escape frees the pointer and the game does not see it. Returns true when the event is that
	/// Escape.
	[[nodiscard]] bool EscapeFreesPointer(const SDL_Event& event);
	/// The movements of the player's mouse in pixels of the back buffer. On the web the page gives them in CSS pixels.
	windowing::MovementToPixels _movementPixels;
	/// On the web, change the places and the movements of a mouse event of the player from CSS pixels to pixels of the
	/// back buffer. On the desktop the event does not change.
	void ToBackBufferPixels(SDL_Event& event);
};
} // namespace openblack::input
