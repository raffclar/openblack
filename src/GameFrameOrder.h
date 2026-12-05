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

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>

/// The order of the steps of one frame. The game does its frame in a fixed order of stages: the input, the turns, the
/// camera, the poses of the creatures, the hand, the draw and then the keys of the camera. What one stage changes, the next
/// stages see in the same frame. Each step of openblack's frame has the stage of the game that it does. A step whose stage is
/// not known keeps its place between its neighbours. The order keeps no game state, so that the game and the tests use it both.
namespace openblack::game_frame
{

/// The stages of the game's frame, in the game's order. The game reads the mouse buttons and does the frame updates of
/// the interface after it draws a frame. Nothing changes between that point and the input of the next frame, so
/// openblack does them after the input, before the turns.
enum class Stage : uint8_t
{
	/// The keys and the mouse buttons that the player pressed
	Input,
	/// The menus and the dialogs of the interface take the input of the frame
	FrameUpdates,
	/// The turns of the game that are due, zero or one in a frame
	Turns,
	/// The game time of the frame, which is zero while the game is paused
	FrameTime,
	/// The camera moves, with the movement of the mouse in this frame, and shakes
	Camera,
	/// The draw starts. The real time of the frame is measured, a film shows its frames, and the creatures get their poses
	/// between their last two turns, before the hand moves.
	DrawStart,
	/// The hand goes to the point under the cursor, as the camera now sees it
	PreDraw,
	/// The world is drawn. The effects move on as the draw shows them, after the hand moved.
	Draw,
	/// The keys of the camera. Their steps move the camera in the next frame.
	CameraKeys,
	/// The end of the frame: the alignment of the player goes into the profile
	EndFrame,
};

/// The steps of openblack's frame
enum class Step : uint8_t
{
	FrameClock,
	Input,
	KeyCommands,
	DebugGui,
	Interface,
	Turns,
	SendCommands,
	FrameTime,
	CameraMouse,
	CameraPaths,
	CameraControllers,
	Camera,
	CameraShake,
	Temple,
	FilmClock,
	DrawClock,
	Video,
	CreaturePoses,
	Hand,
	HighDetail,
	Bookmarks,
	FrameEffects,
	ScreenMarks,
	Entities,
	ScreenFade,
	PauseText,
	Audio,
	Online,
	CameraKeys,
	ProfileAlignment,

	_Count
};

/// The names of the steps, in the order of the enumeration, for the logs of the tools
inline constexpr std::array<std::string_view, static_cast<size_t>(Step::_Count)> k_StepNames {
    "FrameClock",
    "Input",
    "KeyCommands",
    "DebugGui",
    "Interface",
    "Turns",
    "SendCommands",
    "FrameTime",
    "CameraMouse",
    "CameraPaths",
    "CameraControllers",
    "Camera",
    "CameraShake",
    "Temple",
    "FilmClock",
    "DrawClock",
    "Video",
    "CreaturePoses",
    "Hand",
    "HighDetail",
    "Bookmarks",
    "FrameEffects",
    "ScreenMarks",
    "Entities",
    "ScreenFade",
    "PauseText",
    "Audio",
    "Online",
    "CameraKeys",
    "ProfileAlignment",
};

/// The name of a step of the frame
[[nodiscard]] constexpr std::string_view Name(Step step)
{
	return step < Step::_Count ? k_StepNames.at(static_cast<size_t>(step)) : std::string_view("unknown");
}

/// A step of the frame and the stage of the game that it does. No stage: the place of the step in the game's frame is
/// not known, and the step keeps its place between its neighbours.
struct Place
{
	Step step;
	std::optional<Stage> stage;
};

/// The frame, step by step
inline constexpr std::array k_Frame = std::to_array<Place>({
    // The clock of the frame and the debug inspector, before the input. They are openblack's own and have no place in the
    // game's frame.
    {.step = Step::FrameClock, .stage = std::nullopt},
    // The keys, the mouse buttons and the pointer
    {.step = Step::Input, .stage = Stage::Input},
    // The shortcut keys that change the world make the commands of the player, before the turns
    {.step = Step::KeyCommands, .stage = Stage::Input},
    // The debug windows are openblack's own and have no place in the game's frame
    {.step = Step::DebugGui, .stage = std::nullopt},
    {.step = Step::Interface, .stage = Stage::FrameUpdates},
    {.step = Step::Turns, .stage = Stage::Turns},
    // The commands that the player made go after the turns of this frame. Thus the next turn does them, and the turns of
    // this frame do not.
    {.step = Step::SendCommands, .stage = Stage::Turns},
    {.step = Step::FrameTime, .stage = Stage::FrameTime},
    // The movement of the mouse turns, tilts and zooms the camera in the same frame
    {.step = Step::CameraMouse, .stage = Stage::Camera},
    // A miracle's camera path, the editor's camera and the creature's camera
    {.step = Step::CameraPaths, .stage = Stage::Camera},
    {.step = Step::CameraControllers, .stage = Stage::Camera},
    {.step = Step::Camera, .stage = Stage::Camera},
    // The camera shakes near a blast, before the hand looks through it
    {.step = Step::CameraShake, .stage = Stage::Camera},
    // The temple's camera can take the player out of the temple
    {.step = Step::Temple, .stage = Stage::Camera},
    // The clock of a full-screen film counts the frames that are due. It is not part of the draw, and it continues while
    // the window is minimised.
    {.step = Step::FilmClock, .stage = std::nullopt},
    // The real time since the last frame that the game drew. The steps before this one use the time of the last draw.
    {.step = Step::DrawClock, .stage = Stage::DrawStart},
    // A full-screen film shows its frames, fades and ends, as the draw starts
    {.step = Step::Video, .stage = Stage::DrawStart},
    // The creatures' fights, walks, animations, hair and the sounds of their animations
    {.step = Step::CreaturePoses, .stage = Stage::DrawStart},
    {.step = Step::Hand, .stage = Stage::PreDraw},
    // The villagers that a script drew in high detail are drawn as usual once its cinema bars are gone, as the land is
    // drawn
    {.step = Step::HighDetail, .stage = Stage::Draw},
    // The markers of the bookmarks throb by the game time of this frame, as the draw shows them
    {.step = Step::Bookmarks, .stage = Stage::Draw},
    // The effects that the draw moves on: the weather, the fires, the villagers and the animals, the marks and the texts
    {.step = Step::FrameEffects, .stage = Stage::Draw},
    // The numbers and the marks that rise over things, by the game time of the frame
    {.step = Step::ScreenMarks, .stage = Stage::Draw},
    {.step = Step::Entities, .stage = Stage::Draw},
    // The colour over the screen fades by the real time of the draw, after the world is drawn
    {.step = Step::ScreenFade, .stage = Stage::Draw},
    // The words of the pause and the speed, as the draw finishes
    {.step = Step::PauseText, .stage = Stage::Draw},
    // The sound library's own work: the voices that finished are let go and the sounds follow the listener. The game's
    // sound library does this work itself, outside the game's frame.
    {.step = Step::Audio, .stage = std::nullopt},
    // The web client and the lobby client do their work. The game's network library did this work itself, outside the
    // game's frame.
    {.step = Step::Online, .stage = std::nullopt},
    // The keys of the camera act after the camera moved, so their steps move the camera in the next frame
    {.step = Step::CameraKeys, .stage = Stage::CameraKeys},
    {.step = Step::ProfileAlignment, .stage = Stage::EndFrame},
});

/// True when the steps with a stage follow the stages of the game
[[nodiscard]] constexpr bool InGameOrder(std::span<const Place> frame)
{
	std::optional<Stage> last;
	for (const auto& place : frame)
	{
		if (!place.stage.has_value())
		{
			continue;
		}
		if (last.has_value() && *place.stage < *last)
		{
			return false;
		}
		last = place.stage;
	}
	return true;
}

/// What the player can do with the camera keys in this frame
struct CameraKeyState
{
	/// The player is in the temple
	bool inTemple;
	/// The interface takes the player's input, which a script can stop
	bool interfaceActive;
	/// A box has the keyboard, as the last key that went down found it (see box_keyboard::Latch)
	bool boxHasKeyboard;
};

/// True when the camera reads its keys after its step. In the temple, without the interface or while a box has the
/// keyboard, the camera does not read its keys and does not push. Its next step then gets no key steps.
[[nodiscard]] constexpr bool CameraReadsKeys(const CameraKeyState& state)
{
	return !state.inTemple && state.interfaceActive && !state.boxHasKeyboard;
}

/// Whether a step is part of the frame's graphics: it moves the camera, starts the draw, puts the hand under the cursor
/// or draws the world. The game does none of these steps while its window is minimised. The turns, the keys, the
/// film's clock and the other steps continue.
[[nodiscard]] constexpr bool IsGraphics(Step step)
{
	for (const auto& place : k_Frame)
	{
		if (place.step == step)
		{
			return place.stage == Stage::Camera || place.stage == Stage::DrawStart || place.stage == Stage::PreDraw ||
			       place.stage == Stage::Draw;
		}
	}
	return false;
}

/// True for the steps that move the world between two turns: the creatures' poses, the effects of the frame and the
/// things that the land draws. The start of each turn puts the world back where the last turn left it. While a turn
/// waits between two of its players to continue, these steps wait too, so that the rest of the turn sees the world as
/// the first part left it (deviation row 288). The frame draws the world as it is. The hand step continues, because the
/// reports of the hand go to the turns, but what the hands hold waits too.
[[nodiscard]] constexpr bool WaitsForWholeTurn(Step step)
{
	return step == Step::CreaturePoses || step == Step::FrameEffects || step == Step::Entities;
}

/// True for the steps that wait for the end of a stopped turn in a game that steps deterministically: the commands of
/// the keys, the interface and all the steps after the turns. Thus the frames of a stopped turn do the steps of one
/// frame of a turn that does not stop, and the steps after the turns get the time of the frame in which the turn
/// started. The clock of the frame, the input, the debug windows and the turns continue.
[[nodiscard]] constexpr bool WaitsForWholeStepTurn(Step step)
{
	return step == Step::KeyCommands || step == Step::Interface ||
	       static_cast<uint8_t>(step) > static_cast<uint8_t>(Step::Turns);
}

/// Whether the frame does its graphics: not while the window is minimised, unless a picture of the frame is necessary.
/// A run with a fixed frame time draws each frame also while the window is minimised. The renderer keeps some of what it
/// drew before, such as the shadows on the land. Thus a picture of the run is the same whatever the desktop did with the
/// window.
[[nodiscard]] constexpr bool DoesGraphics(bool minimised, bool pictureWanted, bool fixedFrameTime)
{
	return !minimised || pictureWanted || fixedFrameTime;
}

/// The state of the window and the run that decides which steps of the graphics a frame does
struct GraphicsWindow
{
	/// The window is minimised
	bool minimised {false};
	/// The inspector, a challenge, the creature's page or a saved game waits for a picture of this frame
	bool pictureWanted {false};
	/// Each frame takes a fixed game time, as in a tool's simulation run
	bool fixedFrameTime {false};
	/// A desktop game with one player. While its window is minimised, it stops all of its loop. A network game and the
	/// web game continue their turns, because the other players and the server continue (deviation rows 305 and 315).
	bool stopsWhenMinimised {false};
};

/// The stage of the game that a step does, or none for openblack's own steps
[[nodiscard]] constexpr std::optional<Stage> StageOf(Step step)
{
	for (const auto& place : k_Frame)
	{
		if (place.step == step)
		{
			return place.stage;
		}
	}
	return std::nullopt;
}

/// True when the game stops all of its loop in this frame: the turns, the keys, the input of the frame and the draw. The
/// game does this while its window is minimised, and continues after the window is restored. The turn timer continues
/// to count during the stop. After the restore, the game plays the turns that are due, one in each frame, when the timer
/// is no more than 2 seconds in front of the turns. Else the game gives up the lost time and starts again from the
/// next turn (see TimeSystem::IsTurnDue). A run with a fixed frame time does not stop.
[[nodiscard]] constexpr bool StopsGame(GraphicsWindow window)
{
	return window.minimised && window.stopsWhenMinimised && !window.fixedFrameTime;
}

/// True when all sound stops in this frame: the frame where the game stops for a minimised window (see StopsGame). The
/// sound effects, the voices, the atmosphere and the music stop at once, with no fade. At the restore, no sound starts
/// again by itself. The turns that follow start the sounds that they choose, as at all other times. A network game and
/// the web game do not stop, thus their sound continues.
[[nodiscard]] constexpr bool StopsAllSound(bool gameStoppedBefore, bool gameStops)
{
	return gameStops && !gameStoppedBefore;
}

/// Whether the frame does this step. While the window is minimised, a desktop game with one player stops all of its
/// game steps (see StopsGame). A minimised network game or web game stops only its graphics, and its turns continue.
///
/// The camera steps and the hand step make the camera and the hand that the player reports to the turns. Thus:
/// - A frame that only draws a picture for a minimised window does not move the camera or the hand. The time when the
///   picture is necessary does not change the world.
/// - A run with a fixed frame time does all of its steps, whatever the desktop does with the window. Two such runs
///   with the same seed give the same turns.
[[nodiscard]] constexpr bool DoesStep(Step step, GraphicsWindow window)
{
	const auto stage = StageOf(step);
	if (StopsGame(window))
	{
		// While the game stops, only openblack's own steps continue: the clock of the frame, the debug windows, the film's
		// clock, the sound library and the network library. A picture that is necessary is drawn, but no turn, key or
		// input of the frame runs.
		if (!stage.has_value())
		{
			return true;
		}
		return window.pictureWanted && (*stage == Stage::DrawStart || *stage == Stage::Draw);
	}
	if (!IsGraphics(step) || !window.minimised || window.fixedFrameTime)
	{
		return true;
	}
	return window.pictureWanted && stage.has_value() && (*stage == Stage::DrawStart || *stage == Stage::Draw);
}

/// Does each step of the frame, in the order of the frame. A step that returns false stops the frame.
template <typename Do>
bool PlayFrame(Do&& step)
{
	return std::ranges::all_of(k_Frame, [&step](const auto& place) { return step(place.step); });
}

static_assert(k_Frame.size() == static_cast<size_t>(Step::_Count), "Each step has one place in the frame");
static_assert(InGameOrder(k_Frame), "The steps of the frame follow the game's stages");

} // namespace openblack::game_frame
