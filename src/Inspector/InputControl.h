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

#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <InspectorProvider.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace openblack::inspector
{

/// One input made as the player makes it: the pointer moved in the window, a mouse button or a key going down or up,
/// the wheel turned, an action of the options screen pressed, a gesture drawn, or the mouse handed back to the player
struct InputEvent
{
	enum class Kind : uint8_t
	{
		PointerTo,
		ButtonDown,
		ButtonUp,
		KeyDown,
		KeyUp,
		Wheel,
		Action,
		Gesture,
		Release,
		/// Letters that the keyboard types, as the text box with the focus gets them
		Text,
		/// A button of a game controller going down, then up: the name is SDL's ("a", "b", "dpdown")
		Pad,
	};
	/// When the game sees the pointer's moves and buttons
	enum class Timing : uint8_t
	{
		/// As a real mouse's: sent as events, whose state the game takes as they are pumped from the window's queue, after
		/// the action map has read the pointer for the frame. The game's events see a move that frame and the pointer's
		/// position the next, and a move goes on from wherever the game has put the cursor meanwhile
		Mouse,
		/// Set before the frame reads its input, so the action map sees the pointer there that same frame (the timing of
		/// recordings made before the mouse's timing came in)
		Immediate,
	};

	Kind kind {Kind::PointerTo};
	/// Where the pointer goes, in the window's pixels from its top left
	glm::ivec2 position {0, 0};
	/// A step of a drag or a path from this point: with the mouse's timing the pointer moves on by the step from wherever
	/// it is, as a hand moving the mouse would; without, it goes to position
	std::optional<glm::ivec2> stepFrom;
	/// The mouse button: 1 left, 2 middle, 3 right
	uint8_t button {0};
	/// The button's click count, as the mouse tells it: 2 for the second press of a double click and its letting go
	uint8_t clicks {1};
	/// The key, by its name as SDL names keys ("L", "Space", "Left Shift")
	std::string key;
	/// Notches of the wheel, away from the player positive
	int32_t notches {0};
	/// The action as the options screen names it, or the gesture's name
	std::string name;
	/// A gesture drawn with the Action button held throughout, as a circle readying a miracle is
	bool holdAction {false};
	/// The letters of a text event, in UTF-8
	std::string text;
	/// When the game sees the pointer's moves and buttons
	Timing timing {Timing::Mouse};

	bool operator==(const InputEvent& other) const = default;
};

[[nodiscard]] std::string_view KindName(InputEvent::Kind kind);
/// The timing's name: mouse or immediate
[[nodiscard]] std::string_view TimingName(InputEvent::Timing timing);
[[nodiscard]] Json ToJson(const InputEvent& event);
/// An event from its JSON, as ToJson writes it; none, with why not, when it doesn't read
[[nodiscard]] std::optional<InputEvent> InputEventFromJson(const Json& json, std::string& error);

/// An event made at a frame, counted from the start of a recording
struct RecordedInput
{
	uint64_t frame {0};
	InputEvent event;

	bool operator==(const RecordedInput& other) const = default;
};

/// Where the inspector's input goes: the game's action layer, the way the player's mouse and keyboard reach it
class InputTargetInterface
{
public:
	virtual ~InputTargetInterface() = default;
	/// Makes the event now; empty when it was made, else why not
	virtual std::string Apply(const InputEvent& event) = 0;
	[[nodiscard]] virtual glm::ivec2 ScreenSize() const = 0;
	/// Where a point of the world is in the window, as the camera sees it now; none when it is off the screen
	[[nodiscard]] virtual std::optional<glm::ivec2> WorldToScreen(glm::vec3 point) const = 0;
	/// The land's height at a point across the ground
	[[nodiscard]] virtual float GroundHeight(glm::vec2 point) const = 0;
	/// Whether there is a key, an action or a gesture of that name
	[[nodiscard]] virtual bool HasKey(std::string_view name) const = 0;
	[[nodiscard]] virtual bool HasAction(std::string_view name) const = 0;
	[[nodiscard]] virtual bool HasGesture(std::string_view name) const = 0;
	/// The names of the options screen's actions and of the gestures
	[[nodiscard]] virtual std::vector<std::string> ActionNames() const = 0;
	[[nodiscard]] virtual std::vector<std::string> GestureNames() const = 0;
	/// The pointer, the buttons held, the hand and what the cursor picks, as the game sees them now
	[[nodiscard]] virtual Json State() const = 0;
	/// The name of the open debug window that takes a press of the mouse button (1 left, 2 middle, 3 right) for itself,
	/// such as the editor, so that the game never gets it; empty when the game does
	[[nodiscard]] virtual std::string WindowTakingButton([[maybe_unused]] uint8_t button) const { return {}; }
	/// The name of the open debug window under a pixel, or under the place of the pointer once the input sent before is
	/// made. The hand takes no press while the pointer is over a debug window. Empty when no window is there.
	[[nodiscard]] virtual std::string WindowUnder([[maybe_unused]] std::optional<glm::ivec2> at) const { return {}; }
	/// The lock on the player's own mouse and keyboard: "locked", "auto" (while a client is connected) or "unlocked"
	virtual void SetLockMode(std::string_view mode) = 0;
	/// Its mode and whether it keeps the player's input out now
	[[nodiscard]] virtual Json LockState() const = 0;
	/// The steps of the player's input that the game took in its last frame, as the hand and the temple's camera read
	/// the input only on steps; none when the target does not count them
	[[nodiscard]] virtual std::optional<uint32_t> InputStepsOfLastFrame() const { return std::nullopt; }
};

/// The input to make at coming frames, and the record of what was made while recording. Each frame, every event due by
/// then is made in the order given.
class InputTimeline
{
public:
	/// When a scheduled event may be made
	enum class Wait : uint8_t
	{
		/// At its frame
		Frame,
		/// At its frame, but not before the game has taken a step of its input after the event before it. A key or a
		/// button let go of a frame after it went down then lasts long enough for what reads the input only on steps,
		/// as the temple's camera does, at any frame rate. The events after it move on by as many frames as it waits.
		InputStep,
	};
	/// An event to make at a frame; ones at the same frame keep their order
	void Schedule(uint64_t frame, InputEvent event, Wait wait = Wait::Frame);
	/// Makes the events due by this frame. Why any failed, if any did
	std::vector<std::string> Frame(uint64_t frame, InputTargetInterface& target);
	/// Makes an event at once, as part of a frame; empty when it was made, else why not
	std::string MakeNow(uint64_t frame, const InputEvent& event, InputTargetInterface& target);
	/// Forgets the events still to come
	void Clear() { _pending.clear(); }
	[[nodiscard]] size_t Pending() const { return _pending.size(); }
	[[nodiscard]] std::optional<uint64_t> LastScheduled() const;

	/// Records each event made from this frame on, by its frame counted from here
	void StartRecording(uint64_t frame);
	/// What was recorded, and recording stops
	std::vector<RecordedInput> StopRecording();
	[[nodiscard]] bool Recording() const { return _recordingFrom.has_value(); }
	[[nodiscard]] size_t Recorded() const { return _recorded.size(); }
	/// Writes down an event made, while recording
	void Made(uint64_t frame, const InputEvent& event);

private:
	struct Scheduled
	{
		uint64_t frame;
		InputEvent event;
		Wait wait {Wait::Frame};
		/// The steps counted when an event that waits for a step was first due
		std::optional<uint64_t> stepsWhenDue;
	};
	/// An event that waits for a step is made after this many frames without one all the same, so that input never
	/// stays held
	static constexpr uint64_t k_MostFramesForAStep = 2000;
	std::deque<Scheduled> _pending;
	/// The steps of the input that the game has taken, while the target counts them
	std::optional<uint64_t> _steps;
	std::optional<uint64_t> _recordingFrom;
	std::vector<RecordedInput> _recorded;
};

///   input.state                                       the pointer, buttons, hand and pick, and the input still to come
///   input.names                                       the actions and gestures that can be pressed and drawn
///   input.pointer {screen | world, timing?}           moves the pointer to a pixel, or to where a point of the land is
///   input.button  {button, action, timing?}           presses, lets go of, clicks or double-clicks a mouse button where
///                                                     the pointer is
///   input.key     {key | action, how}                 presses, lets go of or taps a key, or presses an action
///                                                     for a frame
///   input.wheel   {notches}                           turns the wheel
///   input.drag    {to, button, frames, timing?}       holds a button and moves the pointer there over some frames
///   input.path    {points, button?, frames, timing?}  moves the pointer along pixels, a button held throughout
///                                                     or not
///   input.gesture {name, hold_action?}                draws a gesture through the recogniser, as the hand would
///   input.release                                     hands the mouse back to the player
///   input.lock    {mode?}                             keeps the player's mouse and keyboard out: always, or while
///                                                     connected
///   input.unlock                                      lets the player's mouse and keyboard in
///   input.record  {action: start | stop}              records the input made, by frame, for replaying
///   input.replay  {events, timing?}                   makes recorded input again from the next frame on
/// All of it is made at the frame's start, before the game reads its input. The pointer's moves and buttons have a real
/// mouse's timing unless timing "immediate" is asked for (see InputEvent::Timing); keys, the wheel, actions and gestures
/// act that same frame. Input reaches the game in the order it was asked for: a request made while earlier input is
/// still to come (a click's letting go, a drag's steps) starts the frame after the last of it, so that a move asked for
/// right after a click never comes before the click is let go of. input.release alone cuts in, forgetting what waits.
class InputProvider final: public ProviderInterface
{
public:
	/// The most frames a drag or a path may take, and the most points a path may have
	static constexpr uint32_t k_LongestFrames = 6000;
	static constexpr size_t k_MostPoints = 4096;

	explicit InputProvider(InputTargetInterface& target);

	[[nodiscard]] std::string_view Name() const override { return "input"; }
	[[nodiscard]] std::vector<QueryDescription> Describe() const override;
	[[nodiscard]] QueryResult Run(std::string_view query, const QueryContext& context) override;

	/// Once a frame, as the inspector serves its requests: makes the input due
	void Frame(uint64_t frame);

	[[nodiscard]] const InputTimeline& Timeline() const { return _timeline; }

	/// Makes recorded input again, frame for frame, from the coming frame on, behind any input still to come. The frame
	/// it starts at, or none with why not.
	std::optional<uint64_t> Replay(const Json& events, InputEvent::Timing timing, std::string& error);
	/// Input that another tool made at a frame goes into the recording, as if this input had made it
	void Record(uint64_t frame, const InputEvent& event) { _timeline.Made(frame, event); }
	/// Records the input made from the coming frame on, which is the frame that a replay asked for now starts at
	void StartRecording();
	/// Stops the recording: each event made, by its frame from the start of the recording, as input.record answers it
	[[nodiscard]] std::vector<Json> StopRecording();

	/// Input made for other requests (gui.press clicking a control of the game's dialogs), all at the frame they start
	/// at, behind any input still to come. Empty when it was made or scheduled, else why not
	std::string Send(std::span<const InputEvent> events);

private:
	/// Where a request's point is in the window: a pixel, or a point of the land as it is on the screen
	[[nodiscard]] std::optional<glm::ivec2> ScreenPoint(const Json& params, std::string_view key, std::string& error) const;
	/// The frame a request's input starts at: the coming frame, or the frame after the last input still to come, so
	/// that input reaches the game in the order it was asked for
	[[nodiscard]] uint64_t StartFrame() const;
	/// Makes an event of a request at a frame: at once when that is the coming frame and nothing waits before it,
	/// recording it, else scheduled; the error if it couldn't be made
	std::string At(uint64_t frame, const InputEvent& event);
	/// Makes an event at once, cutting in before anything still to come
	std::string Now(const InputEvent& event);
	/// The answer with the input still to come and the frame the request's input started at
	[[nodiscard]] Json Answer(Json made, uint64_t start) const;

	InputTargetInterface& _target;
	InputTimeline _timeline;
	uint64_t _frame {0};
	/// The pointer as the inspector last put it, for drags that start from it
	std::optional<glm::ivec2> _pointer;
	/// The frame the pointer was last moved at (or will be, for a drag or a path), for the press that follows it
	std::optional<uint64_t> _pointerMovedAt;
};

} // namespace openblack::inspector
