/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "GameFrameOrder.h"

using namespace openblack::game_frame;

namespace
{

/// Records the steps that the frame does, in the order that it does them
class FrameRecorder
{
public:
	bool operator()(Step step)
	{
		_steps.push_back(step);
		return !_stopAt.has_value() || step != *_stopAt;
	}

	/// The frame stops after this step
	void StopAt(Step step) { _stopAt = step; }

	[[nodiscard]] const std::vector<Step>& Steps() const { return _steps; }

	/// Where the step is in the record
	[[nodiscard]] std::ptrdiff_t IndexOf(Step step) const
	{
		return std::distance(_steps.begin(), std::ranges::find(_steps, step));
	}

	[[nodiscard]] bool Before(Step first, Step second) const { return IndexOf(first) < IndexOf(second); }

private:
	std::vector<Step> _steps;
	std::optional<Step> _stopAt;
};

FrameRecorder PlayOneFrame()
{
	FrameRecorder recorder;
	EXPECT_TRUE(PlayFrame([&recorder](Step step) { return recorder(step); }));
	return recorder;
}

} // namespace

TEST(GameFrameOrder, EachStepHappensOnceInAFrame)
{
	const auto recorder = PlayOneFrame();
	ASSERT_EQ(recorder.Steps().size(), static_cast<size_t>(Step::_Count));
	for (size_t i = 0; i < static_cast<size_t>(Step::_Count); ++i)
	{
		const auto step = static_cast<Step>(i);
		EXPECT_EQ(std::ranges::count(recorder.Steps(), step), 1) << "step " << i;
	}
}

TEST(GameFrameOrder, TheFrameDoesItsStepsInTheOrderOfTheList)
{
	const auto recorder = PlayOneFrame();
	ASSERT_EQ(recorder.Steps().size(), k_Frame.size());
	for (size_t i = 0; i < k_Frame.size(); ++i)
	{
		EXPECT_EQ(recorder.Steps().at(i), k_Frame.at(i).step) << "place " << i;
	}
}

TEST(GameFrameOrder, TheStepsFollowTheStagesOfTheGame)
{
	EXPECT_TRUE(InGameOrder(k_Frame));
}

TEST(GameFrameOrder, AStepOfAnEarlierStageAfterALaterOneIsOutOfOrder)
{
	constexpr std::array k_Wrong = std::to_array<Place>({
	    {.step = Step::Camera, .stage = Stage::Camera},
	    {.step = Step::Turns, .stage = Stage::Turns},
	});
	EXPECT_FALSE(InGameOrder(k_Wrong));
	// A step with no stage keeps its place and does not count
	constexpr std::array k_Unknown = std::to_array<Place>({
	    {.step = Step::Turns, .stage = Stage::Turns},
	    {.step = Step::DebugGui, .stage = std::nullopt},
	    {.step = Step::Camera, .stage = Stage::Camera},
	});
	EXPECT_TRUE(InGameOrder(k_Unknown));
}

TEST(GameFrameOrder, AStepThatStopsTheFrameEndsIt)
{
	FrameRecorder recorder;
	recorder.StopAt(Step::Turns);
	EXPECT_FALSE(PlayFrame([&recorder](Step step) { return recorder(step); }));
	EXPECT_EQ(recorder.Steps().back(), Step::Turns);
	EXPECT_EQ(std::ranges::count(recorder.Steps(), Step::Camera), 0);
}

TEST(GameFrameOrder, TheInputAndTheInterfaceComeBeforeTheTurns)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Input, Step::Interface));
	EXPECT_TRUE(recorder.Before(Step::Interface, Step::Turns));
}

TEST(GameFrameOrder, TheCameraMovesAfterTheTurnsAndTheFrameTime)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Turns, Step::FrameTime));
	EXPECT_TRUE(recorder.Before(Step::FrameTime, Step::CameraMouse));
	EXPECT_TRUE(recorder.Before(Step::CameraMouse, Step::Camera));
	EXPECT_TRUE(recorder.Before(Step::Turns, Step::Temple));
}

TEST(GameFrameOrder, TheHandGoesUnderTheCursorAfterTheCameraMovesAndBeforeTheDraw)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Camera, Step::Hand));
	EXPECT_TRUE(recorder.Before(Step::Hand, Step::Entities));
}

TEST(GameFrameOrder, TheKeysOfTheCameraActAfterTheCameraMoves)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Camera, Step::CameraKeys));
	EXPECT_TRUE(recorder.Before(Step::Entities, Step::CameraKeys));
	// So the steps of this frame's keys move the camera in the next frame, after the next frame's turns
	EXPECT_EQ(recorder.Steps().back(), Step::ProfileAlignment);
}

TEST(GameFrameOrder, TheCameraReadsItsKeysOnlyOutsideTheTempleWithTheInterfaceAndNoBox)
{
	EXPECT_TRUE(CameraReadsKeys({.inTemple = false, .interfaceActive = true, .boxHasKeyboard = false}));
	EXPECT_FALSE(CameraReadsKeys({.inTemple = true, .interfaceActive = true, .boxHasKeyboard = false}));
	EXPECT_FALSE(CameraReadsKeys({.inTemple = false, .interfaceActive = false, .boxHasKeyboard = false}));
	EXPECT_FALSE(CameraReadsKeys({.inTemple = false, .interfaceActive = true, .boxHasKeyboard = true}));
}

TEST(GameFrameOrder, TheCameraShakesBeforeTheHandLooksThroughIt)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Camera, Step::CameraShake));
	EXPECT_TRUE(recorder.Before(Step::CameraShake, Step::Hand));
}

TEST(GameFrameOrder, TheCreaturesGetTheirPosesBeforeTheHandAndTheEffectsMoveAfterIt)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Camera, Step::CreaturePoses));
	EXPECT_TRUE(recorder.Before(Step::CreaturePoses, Step::Hand));
	EXPECT_TRUE(recorder.Before(Step::Hand, Step::FrameEffects));
	EXPECT_TRUE(recorder.Before(Step::Hand, Step::ScreenMarks));
	// The draw shows what the effects did in this frame
	EXPECT_TRUE(recorder.Before(Step::FrameEffects, Step::Entities));
	EXPECT_TRUE(recorder.Before(Step::ScreenMarks, Step::Entities));
}

TEST(GameFrameOrder, TheScreenMarksRiseByTheGameTimeOfTheFrame)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::FrameTime, Step::ScreenMarks));
}

TEST(GameFrameOrder, AFilmShowsItsFramesAfterTheCameraAndBeforeTheCreaturesArePosed)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Camera, Step::Video));
	EXPECT_TRUE(recorder.Before(Step::Video, Step::PauseText));
	EXPECT_TRUE(recorder.Before(Step::Video, Step::CreaturePoses));
}

TEST(GameFrameOrder, TheHighDetailTheFadeAndThePauseWordsAreInTheDraw)
{
	const auto recorder = PlayOneFrame();
	// The land's draw lets the high-detail villagers go, after the creatures are posed and the hand moved
	EXPECT_TRUE(recorder.Before(Step::Hand, Step::HighDetail));
	EXPECT_TRUE(recorder.Before(Step::HighDetail, Step::Entities));
	// The words of the pause and the speed fade as the interface finishes the draw
	// The fade steps after the world is drawn and before the words of the pause
	EXPECT_TRUE(recorder.Before(Step::Entities, Step::ScreenFade));
	EXPECT_TRUE(recorder.Before(Step::ScreenFade, Step::PauseText));
	EXPECT_TRUE(recorder.Before(Step::Entities, Step::PauseText));
	EXPECT_TRUE(recorder.Before(Step::PauseText, Step::CameraKeys));
	for (const auto step : {Step::HighDetail, Step::ScreenFade, Step::PauseText})
	{
		EXPECT_TRUE(IsGraphics(step)) << static_cast<int>(step);
	}
}

TEST(GameFrameOrder, TheBookmarksThrobAsTheDrawShowsThem)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Hand, Step::Bookmarks));
	EXPECT_TRUE(recorder.Before(Step::Bookmarks, Step::Entities));
}

// While the window is minimised the game does not move the camera, start the draw, put the hand under the cursor or draw
// the world
TEST(GameFrameOrder, TheGraphicsAreTheCameraTheDrawStartThePreDrawAndTheDraw)
{
	for (const auto step :
	     {Step::CameraMouse, Step::CameraPaths, Step::CameraControllers, Step::Camera, Step::Temple, Step::DrawClock,
	      Step::Video, Step::CreaturePoses, Step::Hand, Step::HighDetail, Step::Entities, Step::ScreenFade, Step::PauseText})
	{
		EXPECT_TRUE(IsGraphics(step)) << static_cast<int>(step);
	}
	for (const auto step : {Step::FrameClock, Step::Input, Step::Interface, Step::Turns, Step::FrameTime, Step::FilmClock,
	                        Step::CameraKeys, Step::ProfileAlignment, Step::Audio, Step::Online})
	{
		EXPECT_FALSE(IsGraphics(step)) << static_cast<int>(step);
	}
}

// The draw measures its real time after the camera moved, so the camera steps by the time of the last draw
TEST(GameFrameOrder, TheDrawMeasuresItsRealTimeAfterTheCameraAndBeforeTheFilmAndTheHand)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Camera, Step::DrawClock));
	EXPECT_TRUE(recorder.Before(Step::CameraShake, Step::DrawClock));
	EXPECT_TRUE(recorder.Before(Step::FilmClock, Step::Video));
	EXPECT_TRUE(recorder.Before(Step::DrawClock, Step::Video));
	EXPECT_TRUE(recorder.Before(Step::DrawClock, Step::Hand));
}

// A minimised window skips the graphics, except in a frame that a picture is necessary from
TEST(GameFrameOrder, AMinimisedWindowSkipsTheGraphicsUnlessAPictureIsWanted)
{
	EXPECT_TRUE(DoesGraphics(false, false, false));
	EXPECT_FALSE(DoesGraphics(true, false, false));
	EXPECT_TRUE(DoesGraphics(true, true, false));
}

// A run with a fixed frame time draws each frame while the desktop minimises its window. The renderer keeps some of what
// it drew before, so a picture of the run does not change with the window.
TEST(GameFrameOrder, ARunWithAFixedFrameTimeDrawsEveryFrameWhileTheWindowIsMinimised)
{
	EXPECT_TRUE(DoesGraphics(true, false, true));
	EXPECT_TRUE(DoesGraphics(true, true, true));
	EXPECT_TRUE(DoesGraphics(false, false, true));
}

// A run with a fixed frame time does every step while the desktop minimises its window, so that the camera and the hand
// that the turns read do not change with the window
TEST(GameFrameOrder, ARunWithAFixedFrameTimeDoesEveryStepWhileTheWindowIsMinimised)
{
	for (const auto& place : k_Frame)
	{
		EXPECT_TRUE(DoesStep(place.step, {.minimised = true, .fixedFrameTime = true})) << static_cast<int>(place.step);
		EXPECT_TRUE(DoesStep(place.step, {.minimised = true, .pictureWanted = true, .fixedFrameTime = true}))
		    << static_cast<int>(place.step);
		EXPECT_TRUE(DoesStep(place.step, {.minimised = false})) << static_cast<int>(place.step);
	}
}

// A minimised window does no graphics. The turns, the keys and the film's clock continue.
TEST(GameFrameOrder, AMinimisedWindowDoesOnlyTheStepsThatAreNotGraphics)
{
	for (const auto& place : k_Frame)
	{
		EXPECT_EQ(DoesStep(place.step, {.minimised = true}), !IsGraphics(place.step)) << static_cast<int>(place.step);
	}
}

// A picture for a minimised window draws the world, but the camera and the hand stay where they were. Thus the time
// when a saved game waits for its picture does not change what the turns read.
TEST(GameFrameOrder, APictureForAMinimisedWindowDoesNotMoveTheCameraOrTheHand)
{
	const GraphicsWindow picture {.minimised = true, .pictureWanted = true};
	for (const auto step : {Step::CameraMouse, Step::CameraPaths, Step::CameraControllers, Step::Camera, Step::CameraShake,
	                        Step::Temple, Step::Hand})
	{
		EXPECT_FALSE(DoesStep(step, picture)) << static_cast<int>(step);
	}
	for (const auto step : {Step::DrawClock, Step::Video, Step::CreaturePoses, Step::HighDetail, Step::Entities,
	                        Step::ScreenFade, Step::PauseText})
	{
		EXPECT_TRUE(DoesStep(step, picture)) << static_cast<int>(step);
	}
	EXPECT_TRUE(DoesStep(Step::Turns, picture));
	EXPECT_TRUE(DoesStep(Step::SendCommands, picture));
}

// While its window is minimised, a desktop game with one player stops all of its loop: no turn, key, input of the frame
// or draw. Only openblack's own steps continue: the clock of the frame, the debug windows, the film's clock, the sound
// library and the network library.
TEST(GameFrameOrder, AMinimisedGameAloneStopsAllOfItsLoop)
{
	const GraphicsWindow alone {.minimised = true, .stopsWhenMinimised = true};
	EXPECT_TRUE(StopsGame(alone));
	for (const auto& place : k_Frame)
	{
		EXPECT_EQ(DoesStep(place.step, alone), !place.stage.has_value()) << static_cast<int>(place.step);
	}
	for (const auto step : {Step::Input, Step::KeyCommands, Step::Interface, Step::Turns, Step::SendCommands, Step::FrameTime,
	                        Step::CameraKeys, Step::ProfileAlignment})
	{
		EXPECT_FALSE(DoesStep(step, alone)) << static_cast<int>(step);
	}
	for (const auto step : {Step::FrameClock, Step::DebugGui, Step::FilmClock, Step::Audio, Step::Online})
	{
		EXPECT_TRUE(DoesStep(step, alone)) << static_cast<int>(step);
	}
}

// All sound stops in the frame where the game stops for a minimised window. Nothing more happens while the game stays
// stopped, and no sound starts again at the restore.
TEST(GameFrameOrder, AllSoundStopsOnceAsTheGameAloneStops)
{
	EXPECT_TRUE(StopsAllSound(false, true));
	EXPECT_FALSE(StopsAllSound(true, true));
	EXPECT_FALSE(StopsAllSound(true, false));
	EXPECT_FALSE(StopsAllSound(false, false));
}

// A minimised network game, a minimised web game and a run with a fixed frame time do not stop, thus their sound
// continues
TEST(GameFrameOrder, TheSoundContinuesWhenAMinimisedGameDoesNotStop)
{
	for (const GraphicsWindow window : {GraphicsWindow {.minimised = true, .stopsWhenMinimised = false},
	                                    GraphicsWindow {.minimised = true, .fixedFrameTime = true, .stopsWhenMinimised = true}})
	{
		EXPECT_FALSE(StopsAllSound(false, StopsGame(window)));
	}
	EXPECT_TRUE(StopsAllSound(false, StopsGame({.minimised = true, .stopsWhenMinimised = true})));
}

// After the restore, the game alone does all of its steps again
TEST(GameFrameOrder, ARestoredGameAloneDoesAllOfItsSteps)
{
	const GraphicsWindow restored {.minimised = false, .stopsWhenMinimised = true};
	EXPECT_FALSE(StopsGame(restored));
	for (const auto& place : k_Frame)
	{
		EXPECT_TRUE(DoesStep(place.step, restored)) << static_cast<int>(place.step);
	}
}

// A picture that is necessary while the game alone stops is drawn, but no turn, key or camera step runs for it
TEST(GameFrameOrder, APictureWhileTheGameAloneStopsRunsNoTurnAndNoKey)
{
	const GraphicsWindow picture {.minimised = true, .pictureWanted = true, .stopsWhenMinimised = true};
	for (const auto step : {Step::DrawClock, Step::Video, Step::CreaturePoses, Step::HighDetail, Step::Entities,
	                        Step::ScreenFade, Step::PauseText, Step::FilmClock})
	{
		EXPECT_TRUE(DoesStep(step, picture)) << static_cast<int>(step);
	}
	for (const auto step : {Step::Input, Step::KeyCommands, Step::Turns, Step::SendCommands, Step::FrameTime, Step::Camera,
	                        Step::Hand, Step::CameraKeys})
	{
		EXPECT_FALSE(DoesStep(step, picture)) << static_cast<int>(step);
	}
}

// A run with a fixed frame time does not stop while the desktop minimises its window, so that two runs give the same turns
TEST(GameFrameOrder, ARunWithAFixedFrameTimeDoesNotStopWhileTheWindowIsMinimised)
{
	const GraphicsWindow run {.minimised = true, .fixedFrameTime = true, .stopsWhenMinimised = true};
	EXPECT_FALSE(StopsGame(run));
	for (const auto& place : k_Frame)
	{
		EXPECT_TRUE(DoesStep(place.step, run)) << static_cast<int>(place.step);
	}
}

// A network game and the web game continue their turns and keys while minimised, and stop only their graphics
// (deviation rows 305 and 315)
TEST(GameFrameOrder, AMinimisedNetworkOrWebGameContinuesItsTurns)
{
	const GraphicsWindow network {.minimised = true, .stopsWhenMinimised = false};
	EXPECT_FALSE(StopsGame(network));
	EXPECT_TRUE(DoesStep(Step::Turns, network));
	EXPECT_TRUE(DoesStep(Step::KeyCommands, network));
	EXPECT_TRUE(DoesStep(Step::Input, network));
	EXPECT_FALSE(DoesStep(Step::Camera, network));
}

TEST(GameFrameOrder, TheKeysSendTheirCommandsBeforeTheTurnsAndTheBlockGoesAfterThem)
{
	const auto recorder = PlayOneFrame();
	EXPECT_TRUE(recorder.Before(Step::Input, Step::KeyCommands));
	EXPECT_TRUE(recorder.Before(Step::KeyCommands, Step::Turns));
	// The turns of the frame do not see the commands of the frame: the block goes after them
	EXPECT_TRUE(recorder.Before(Step::Turns, Step::SendCommands));
	EXPECT_TRUE(recorder.Before(Step::SendCommands, Step::FrameTime));
	// The hand's frame comes after the block went, so its commands wait for the block of the next frame
	EXPECT_TRUE(recorder.Before(Step::SendCommands, Step::Hand));
}

// While a turn waits between two players to continue, only the steps that move the world between turns wait. The
// input, the camera, the hand, the turns and the draw continue.
TEST(GameFrameOrder, OnlyTheStepsThatMoveTheWorldWaitForAWholeTurn)
{
	std::vector<Step> waiting;
	for (const auto& place : k_Frame)
	{
		if (WaitsForWholeTurn(place.step))
		{
			waiting.push_back(place.step);
		}
	}
	const std::vector<Step> expected {Step::CreaturePoses, Step::FrameEffects, Step::Entities};
	EXPECT_EQ(waiting, expected);
	// The hand reports to the turns, so it continues
	EXPECT_FALSE(WaitsForWholeTurn(Step::Hand));
	// A game that steps deterministically also holds every step after the turns, but not the turns or the steps before
	EXPECT_FALSE(WaitsForWholeStepTurn(Step::FrameClock));
	EXPECT_FALSE(WaitsForWholeStepTurn(Step::Input));
	EXPECT_FALSE(WaitsForWholeStepTurn(Step::DebugGui));
	EXPECT_FALSE(WaitsForWholeStepTurn(Step::Turns));
	EXPECT_TRUE(WaitsForWholeStepTurn(Step::KeyCommands));
	EXPECT_TRUE(WaitsForWholeStepTurn(Step::Interface));
	EXPECT_TRUE(WaitsForWholeStepTurn(Step::SendCommands));
	EXPECT_TRUE(WaitsForWholeStepTurn(Step::Hand));
	EXPECT_TRUE(WaitsForWholeStepTurn(Step::ProfileAlignment));
	EXPECT_FALSE(WaitsForWholeTurn(Step::Turns));
	EXPECT_FALSE(WaitsForWholeTurn(Step::Input));
	EXPECT_FALSE(WaitsForWholeTurn(Step::Camera));
	EXPECT_FALSE(WaitsForWholeTurn(Step::SendCommands));
}
