/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The video system with fake hooks and a fake clock, over small synthetic Bink files

#include <cstdint>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include "BinkTestFiles.h"
#include "ECS/Systems/Implementations/VideoSystem.h"
#include "Video/VideoRules.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace
{
/// The game around the video system
struct FakeGame
{
	bool paused {false};
	bool wideScreen {false};
	int snaps {0};
	int musicReleased {0};
	int musicForgotten {0};
	bool hasCreature {true};
	bool whiteReached {false};
	std::vector<video::FallingSpellCue> cues;
	int filmStarts {0};
	int filmEnds {0};
	std::vector<int32_t> filmTimes;
	std::vector<std::filesystem::path> closed;
	std::map<std::filesystem::path, std::shared_ptr<const bink::BinkFile>> files;
	/// When set, the wait for a frame steps this clock on by the sleep of each step
	std::optional<Clock::time_point> waitClock;
	int waitSteps {0};
	/// The game's clock moves by a fixed time each frame
	bool fixedClock {false};

	VideoSystem::Hooks Hooks()
	{
		return {
		    .isPaused = [this]() { return paused; },
		    .setPaused = [this](bool value) { paused = value; },
		    .isWideScreenOn = [this]() { return wideScreen; },
		    .setWideScreen = [this](bool on) { wideScreen = on; },
		    .snapWideScreen = [this]() { ++snaps; },
		    .releaseScriptMusic = [this]() { ++musicReleased; },
		    .forgetMusic = [this]() { ++musicForgotten; },
		    .openFile = [this](const std::filesystem::path& path) -> std::shared_ptr<const bink::BinkFile> {
			    const auto it = files.find(path);
			    return it != files.end() ? it->second : nullptr;
		    },
		    .closeFile = [this](const std::filesystem::path& path) { closed.push_back(path); },
		    .playerHasCreature = [this]() { return hasCreature; },
		    .fallingSpellPath = []() { return std::filesystem::path("fall.bik"); },
		    .fallingSpellCue = [this](video::FallingSpellCue cue) { cues.push_back(cue); },
		    .whiteFadeReached = [this]() { return whiteReached; },
		    .fallingSpellStarted = [this]() { ++filmStarts; },
		    .fallingSpellFrame = [this](int32_t filmMs, Clock::time_point) { filmTimes.push_back(filmMs); },
		    .fallingSpellEnded = [this]() { ++filmEnds; },
		    .waitStep = waitClock.has_value() ? std::function<Clock::time_point()>([this]() {
			    ++waitSteps;
			    *waitClock += video::k_FrameWaitSleep;
			    return *waitClock;
		    })
		                                      : nullptr,
		    .fixedClock = [this]() { return fixedClock; },
		};
	}
};

/// A 16x16 video of `frames` frames at `fps`
std::shared_ptr<const bink::BinkFile> MakeVideo(uint32_t frames, uint32_t fps)
{
	std::vector<std::vector<uint8_t>> packets;
	for (uint32_t i = 0; i < frames; ++i)
	{
		packets.push_back(bink::test::FillFrame(static_cast<uint8_t>(16 + i % 200), 128, 128));
	}
	auto file = bink::BinkFile::Parse(bink::test::MakeBik(packets, {.fpsNumerator = fps}));
	EXPECT_TRUE(file.has_value());
	return std::make_shared<const bink::BinkFile>(std::move(*file));
}

/// Updates at `fps` frames a second from `start` for `frames` frames
Clock::time_point Play(VideoSystem& videos, Clock::time_point start, int frames, int fps)
{
	auto now = start;
	for (int i = 0; i < frames; ++i)
	{
		now = start + std::chrono::microseconds((1'000'000LL * i + fps - 1) / fps);
		videos.Update(now);
	}
	return now;
}

const Clock::time_point k_Start {};
} // namespace

TEST(VideoSystem, PlayPausesAndBringsTheBarsInAtOnce)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(300, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_TRUE(videos.Play("a.bik"));
	EXPECT_TRUE(videos.IsPlaying());
	EXPECT_TRUE(game.paused);
	EXPECT_TRUE(game.wideScreen);
	EXPECT_EQ(game.snaps, 1);
	// The music that plays is forgotten, so that the land's music starts again later
	EXPECT_EQ(game.musicForgotten, 1);
	EXPECT_TRUE(videos.CoversScreen());
	EXPECT_FALSE(videos.HidesWorld());
	// Before its first picture it draws black
	auto picture = videos.GetPicture();
	ASSERT_TRUE(picture.has_value());
	EXPECT_TRUE(picture->y.empty());
	EXPECT_EQ(picture->alpha, 0xFF);
	videos.Update(k_Start);
	picture = videos.GetPicture();
	ASSERT_TRUE(picture.has_value());
	EXPECT_FALSE(picture->y.empty());
	EXPECT_EQ(picture->y[0], 16);
	EXPECT_EQ(picture->serial, 1u);
	EXPECT_EQ(picture->width, 16u);
}

TEST(VideoSystem, TheBarsSnapEvenWhenAlreadyOn)
{
	FakeGame game;
	game.wideScreen = true;
	game.files["a.bik"] = MakeVideo(10, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	EXPECT_EQ(game.snaps, 1);
	// They were on: they stay on afterwards
	Play(videos, k_Start, 40, 24);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_TRUE(game.wideScreen);
	EXPECT_FALSE(game.paused);
}

TEST(VideoSystem, AFileThatDoesntOpenEndsAtOnce)
{
	FakeGame game;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_FALSE(videos.Play("missing.bik"));
	EXPECT_TRUE(videos.IsPlaying());
	EXPECT_TRUE(game.paused);
	videos.Update(k_Start);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_FALSE(videos.GetPicture().has_value());
	// The pause and the bars go back on the update after
	EXPECT_TRUE(game.paused);
	EXPECT_TRUE(game.wideScreen);
	videos.Update(k_Start + 16ms);
	EXPECT_FALSE(game.paused);
	EXPECT_FALSE(game.wideScreen);
	EXPECT_TRUE(game.closed.empty());
}

TEST(VideoSystem, FramesFollowTheRealClockAndNoneIsSkipped)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(300, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	videos.Update(k_Start);
	EXPECT_EQ(videos.GetStatus()->frame, 1);
	videos.Update(k_Start + 41ms);
	EXPECT_EQ(videos.GetStatus()->frame, 1);
	videos.Update(k_Start + 42ms);
	EXPECT_EQ(videos.GetStatus()->frame, 2);
	// A long stall: every frame due is decoded, the last one shown
	videos.Update(k_Start + 2s);
	EXPECT_EQ(videos.GetStatus()->frame, 49);
	EXPECT_EQ(videos.GetPicture()->serial, 49u);
	EXPECT_EQ(videos.GetPicture()->y[0], 16 + 48);
}

TEST(VideoSystem, WhileItCoversTheScreenTheGameWaitsForTheNextFrame)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(300, 24);
	game.waitClock = k_Start + 10ms;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	// The first frame is ready: no wait
	videos.Update(k_Start);
	EXPECT_EQ(game.waitSteps, 0);
	EXPECT_EQ(videos.GetStatus()->frame, 1);
	// No new frame at 10 ms: the game tries every 500 microseconds until the second frame is due at 41.67 ms. The
	// try at 42 ms finds it, after 64 sleeps, and the sleep after that try is the last
	videos.Update(k_Start + 10ms);
	EXPECT_EQ(game.waitSteps, 65);
	EXPECT_EQ(videos.GetStatus()->frame, 2);
	EXPECT_EQ(videos.GetPicture()->serial, 2u);
}

TEST(VideoSystem, WithAFixedClockTheGameDoesNotWaitForAFrame)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(300, 24);
	game.waitClock = k_Start + 10ms;
	game.fixedClock = true;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	videos.Update(k_Start);
	// No frame can come while the fixed clock waits: the game draws the first frame again
	videos.Update(k_Start + 10ms);
	EXPECT_EQ(game.waitSteps, 0);
	EXPECT_EQ(videos.GetStatus()->frame, 1);
	videos.Update(k_Start + 42ms);
	EXPECT_EQ(videos.GetStatus()->frame, 2);
}

TEST(VideoSystem, WithAFixedClockThePictureIsTheFrameDueAlsoWhenAThreadDecodes)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(300, 24);
	game.fixedClock = true;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Worker);
	videos.Play("a.bik");
	// Each update shows the frame due at once, not the newest frame that a thread decoded in time
	for (int i = 0; i < 40; ++i)
	{
		const auto now = k_Start + std::chrono::milliseconds(20 * i);
		videos.Update(now);
		const auto due = video::FramesDue(std::chrono::milliseconds(20 * i), 24, 1);
		ASSERT_TRUE(videos.GetPicture().has_value());
		EXPECT_EQ(videos.GetPicture()->serial, due) << "update " << i;
	}
}

TEST(VideoSystem, AFrameThatCameBeforeTheUpdateNeedsNoWait)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(300, 24);
	game.waitClock = k_Start;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	videos.Update(k_Start);
	// The clock of the film counts the second frame earlier in the game's frame
	videos.CountDueFrames(k_Start + 42ms);
	videos.Update(k_Start + 43ms);
	EXPECT_EQ(game.waitSteps, 0);
	EXPECT_EQ(videos.GetStatus()->frame, 2);
}

TEST(VideoSystem, AMissingIntroWaitsHalfASecondEachUpdate)
{
	FakeGame game;
	game.waitClock = k_Start;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("intro.bik");
	videos.ScheduleIntro();
	// No frame comes: all 1000 tries, 500 microseconds each
	videos.Update(k_Start);
	EXPECT_EQ(game.waitSteps, 1000);
	EXPECT_EQ(*game.waitClock, k_Start + 500ms);
	videos.Update(*game.waitClock);
	EXPECT_EQ(game.waitSteps, 2000);
	EXPECT_TRUE(videos.CoversScreen());
	// Escape ends it at once, with no wait
	EXPECT_TRUE(videos.Escape(false, false));
	videos.Update(*game.waitClock);
	EXPECT_EQ(game.waitSteps, 2000);
}

TEST(VideoSystem, NoWaitWhileTheVideoFades)
{
	FakeGame game;
	// Three frames at one a second: the fade starts before the first frame
	game.files["a.bik"] = MakeVideo(3, 1);
	game.waitClock = k_Start;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	videos.Update(k_Start);
	videos.Update(k_Start + 100ms);
	EXPECT_EQ(game.waitSteps, 0);
}

TEST(VideoSystem, TheFallingSpellsFilmDoesNotWait)
{
	FakeGame game;
	game.files["fall.bik"] = MakeVideo(300, 24);
	game.waitClock = k_Start;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.StartFallingSpell();
	videos.Update(k_Start);
	videos.Update(k_Start + 10ms);
	EXPECT_EQ(game.waitSteps, 0);
}

TEST(VideoSystem, FadesOverItsLastFiveSecondsAndGivesThePauseBack)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(240, 24); // 10 s: the fade from frame 120
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 120, .end = 240}));
	auto now = Play(videos, k_Start, 120, 24);
	EXPECT_EQ(videos.GetStatus()->frame, 120);
	EXPECT_TRUE(game.paused);
	EXPECT_TRUE(videos.CoversScreen());
	videos.Update(now + 42ms);
	// Fading: the game runs again under it, the world is drawn
	EXPECT_FALSE(game.paused);
	EXPECT_FALSE(videos.CoversScreen());
	EXPECT_EQ(videos.GetStatus()->alpha, 1.0f - 1.0f / 121.0f);
	EXPECT_EQ(videos.GetPicture()->alpha, 252);
	now = Play(videos, now, 200, 24);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_EQ(game.closed, std::vector<std::filesystem::path> {"a.bik"});
	EXPECT_FALSE(game.wideScreen);
}

TEST(VideoSystem, TheIntroEndsAtSixtySeconds)
{
	FakeGame game;
	game.files["intro.bik"] = MakeVideo(1601, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("intro.bik");
	videos.ScheduleIntro();
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 1392, .end = 1440}));
	Play(videos, k_Start, 1439, 24);
	ASSERT_TRUE(videos.IsPlaying());
	EXPECT_EQ(videos.GetStatus()->frame, 1439);
	videos.Update(k_Start + 60s);
	EXPECT_FALSE(videos.IsPlaying());
}

TEST(VideoSystem, WhileTheWindowIsMinimisedTheFilmEndsButThePauseAndTheBarsWaitForTheDraw)
{
	FakeGame game;
	game.files["intro.bik"] = MakeVideo(1601, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("intro.bik");
	videos.ScheduleIntro();
	videos.Update(k_Start);
	ASSERT_TRUE(game.paused);
	ASSERT_TRUE(game.wideScreen);
	// The window is minimised: only the clock of the film counts. The fade does not give the pause back
	videos.CountDueFrames(k_Start + 59s);
	ASSERT_TRUE(videos.IsPlaying());
	EXPECT_GT(videos.GetStatus()->frame, videos.GetStatus()->schedule.fadeStart);
	EXPECT_TRUE(game.paused);
	// The clock ends the film after its last frame and closes the file
	videos.CountDueFrames(k_Start + 61s);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_EQ(game.closed, std::vector<std::filesystem::path> {"intro.bik"});
	// The pause and the bars stay until the window draws again
	EXPECT_TRUE(game.paused);
	EXPECT_TRUE(game.wideScreen);
	videos.Update(k_Start + 120s);
	EXPECT_FALSE(game.paused);
	EXPECT_FALSE(game.wideScreen);
}

TEST(VideoSystem, AMissingIntroWaitsForEscape)
{
	FakeGame game;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_FALSE(videos.Play("intro.bik"));
	videos.ScheduleIntro();
	// Timed at one frame a second, but with no file no frame is counted: it stays, paused, however long
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 58, .end = 60}));
	videos.Update(k_Start);
	videos.Update(k_Start + 120s);
	EXPECT_TRUE(videos.IsPlaying());
	EXPECT_TRUE(videos.CoversScreen());
	EXPECT_EQ(videos.GetStatus()->frame, 0);
	EXPECT_TRUE(game.paused);
	// Escape: the fade would end at the file's last frame, which is none, so it ends at once
	EXPECT_TRUE(videos.Escape(false, false));
	videos.Update(k_Start + 121s);
	EXPECT_FALSE(videos.IsPlaying());
	videos.Update(k_Start + 122s);
	EXPECT_FALSE(game.paused);
}

TEST(VideoSystem, AMissingIntroOfAFirstGameEndsAtOnce)
{
	// The game sets the first-game rule when no player profile exists, before the film starts
	FakeGame game;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.SetFirstGame(true);
	EXPECT_FALSE(videos.Play("intro.bik"));
	videos.ScheduleIntro();
	EXPECT_TRUE(game.paused);
	// With no file, the intro ends at the first update, and the next update starts the game again
	videos.Update(k_Start);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_FALSE(videos.CoversScreen());
	videos.Update(k_Start + 1s);
	EXPECT_FALSE(game.paused);
	EXPECT_EQ(game.musicReleased, 0);
}

TEST(VideoSystem, EscapeSkipsTheIntroOfAFirstGame)
{
	FakeGame game;
	game.files["intro.bik"] = MakeVideo(1601, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.SetFirstGame(true);
	EXPECT_TRUE(videos.Play("intro.bik"));
	videos.ScheduleIntro();
	auto now = Play(videos, k_Start, 100, 24);
	EXPECT_TRUE(game.paused);
	// Escape skips the intro as in any other game: the film fades out over 48 frames, the game runs under the fade
	EXPECT_TRUE(videos.Escape(false, false));
	EXPECT_EQ(game.musicReleased, 1);
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 100, .end = 148}));
	EXPECT_FALSE(game.paused);
	Play(videos, now, 60, 24);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_FALSE(game.paused);
}

TEST(VideoSystem, WithFilmsOffTheIntroEndsAtOnce)
{
	FakeGame game;
	game.files["intro.bik"] = MakeVideo(1601, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.SetFilmsEnabled(false);
	videos.Play("intro.bik");
	videos.ScheduleIntro();
	videos.Update(k_Start);
	EXPECT_FALSE(videos.IsPlaying());
}

TEST(VideoSystem, EscapeFadesOutOverFortyEightFrames)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(1000, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_FALSE(videos.Escape(false, false)); // nothing to skip
	videos.Play("a.bik");
	auto now = Play(videos, k_Start, 100, 24);
	// With Shift or Ctrl held it takes the key and does nothing
	EXPECT_TRUE(videos.Escape(true, false));
	EXPECT_TRUE(videos.Escape(false, true));
	EXPECT_EQ(videos.GetStatus()->schedule, video::DefaultSchedule(1000, 24));
	EXPECT_EQ(game.musicReleased, 0);

	EXPECT_TRUE(videos.Escape(false, false));
	EXPECT_EQ(game.musicReleased, 1);
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 100, .end = 148}));
	EXPECT_FALSE(game.paused);
	// A second Escape while fading ends it at once
	videos.Update(now + 42ms);
	EXPECT_TRUE(videos.Escape(false, false));
	EXPECT_FALSE(videos.IsPlaying());
}

TEST(VideoSystem, EndingClearsTheFirstGame)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(4, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	videos.SetFirstGame(true);
	Play(videos, k_Start, 10, 24);
	ASSERT_FALSE(videos.IsPlaying());
	// The rule went with the first video: a missing intro after it waits for Escape, as in any other game
	EXPECT_FALSE(videos.Play("intro.bik"));
	videos.ScheduleIntro();
	videos.Update(k_Start + 1s);
	videos.Update(k_Start + 2s);
	EXPECT_TRUE(videos.IsPlaying());
}

TEST(VideoSystem, AReplacedVideoLeavesTheGamePaused)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(1000, 24);
	game.files["b.bik"] = MakeVideo(10, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.Play("a.bik");
	videos.Update(k_Start);
	// The second keeps the first's pause and bars as what to go back to
	videos.Play("b.bik");
	EXPECT_EQ(game.closed, std::vector<std::filesystem::path> {"a.bik"});
	Play(videos, k_Start + 1s, 40, 24);
	EXPECT_FALSE(videos.IsPlaying());
	EXPECT_TRUE(game.paused);
	EXPECT_TRUE(game.wideScreen);
}

TEST(VideoSystem, FilmsTurnedOffPlayAsMissing)
{
	FakeGame game;
	game.files["a.bik"] = MakeVideo(100, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.SetFilmsEnabled(false);
	EXPECT_FALSE(videos.Play("a.bik"));
	videos.Update(k_Start);
	EXPECT_FALSE(videos.IsPlaying());
}

TEST(VideoSystem, TheFallingSpell)
{
	FakeGame game;
	game.files["fall.bik"] = MakeVideo(1200, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	game.hasCreature = false;
	videos.StartFallingSpell();
	EXPECT_FALSE(videos.IsPlaying());

	game.hasCreature = true;
	videos.StartFallingSpell();
	ASSERT_TRUE(videos.IsPlaying());
	EXPECT_TRUE(videos.HidesWorld());
	EXPECT_FALSE(videos.CoversScreen());
	EXPECT_TRUE(game.paused);
	// No fade of its own
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 1200, .end = 1200}));
	auto now = Play(videos, k_Start, 324, 24);
	EXPECT_EQ(videos.GetPicture()->alpha, 0x50);
	EXPECT_EQ(game.cues, (std::vector {video::FallingSpellCue::CitadelExplode, video::FallingSpellCue::Volcano}));
	EXPECT_EQ(videos.GetStatus()->fallingSpellState, 1);

	// At 43.9 s the white fade starts; once it is white the spell ends and the film fades as Escape fades it
	now = Play(videos, now, 740, 24);
	EXPECT_EQ(videos.GetStatus()->fallingSpellState, 3);
	game.whiteReached = true;
	videos.Update(now + 42ms);
	EXPECT_FALSE(videos.HidesWorld());
	ASSERT_TRUE(videos.IsPlaying());
	const auto status = videos.GetStatus();
	EXPECT_EQ(status->schedule.end - status->schedule.fadeStart, 48);
	EXPECT_EQ(videos.GetPicture()->alpha, 0xFF);
	EXPECT_FALSE(game.paused);
}

TEST(VideoSystem, EscapeEndsTheFallingSpell)
{
	FakeGame game;
	game.files["fall.bik"] = MakeVideo(1200, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	videos.StartFallingSpell();
	Play(videos, k_Start, 100, 24);
	EXPECT_TRUE(videos.Escape(false, false));
	EXPECT_FALSE(videos.HidesWorld());
	EXPECT_TRUE(videos.IsPlaying());
	EXPECT_EQ(videos.GetStatus()->schedule, (video::Schedule {.fadeStart = 100, .end = 148}));
}

TEST(VideoSystem, TheFallingSpellsCreatureFollowsItsFilm)
{
	FakeGame game;
	game.files["fall.bik"] = MakeVideo(1200, 24);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	game.hasCreature = false;
	videos.StartFallingSpell();
	EXPECT_EQ(game.filmStarts, 0);

	game.hasCreature = true;
	videos.StartFallingSpell();
	EXPECT_EQ(game.filmStarts, 1);
	Play(videos, k_Start, 25, 24);
	// Each frame gives the film's time, from the frames shown at 24 a second
	ASSERT_FALSE(game.filmTimes.empty());
	EXPECT_TRUE(std::ranges::is_sorted(game.filmTimes));
	EXPECT_EQ(game.filmTimes.back(), 1041);
	EXPECT_EQ(game.filmEnds, 0);
	EXPECT_TRUE(videos.Escape(false, false));
	EXPECT_EQ(game.filmEnds, 1);
}

namespace
{
/// The bytes of a 16x16 video of `frames` frames at `fps`
std::vector<uint8_t> VideoBytes(uint32_t frames, uint32_t fps)
{
	std::vector<std::vector<uint8_t>> packets;
	for (uint32_t i = 0; i < frames; ++i)
	{
		packets.push_back(bink::test::FillFrame(static_cast<uint8_t>(16 + i % 200), 128, 128));
	}
	return bink::test::MakeBik(packets, {.fpsNumerator = fps});
}

/// A video that streams the bytes of `bytes` one byte at a time, with the header and the tables at once
std::shared_ptr<const bink::BinkFile> StreamVideo(bink::test::GatedBytes& bytes, uint32_t frames)
{
	bytes.Open(bink::BinkFile::k_HeaderSize + (frames + 1) * 4);
	auto file = bink::BinkFile::Stream(bytes.Reader(), bytes.Size(), 1);
	EXPECT_TRUE(file.has_value());
	return std::make_shared<const bink::BinkFile>(std::move(*file));
}
} // namespace

TEST(VideoSystem, AStreamHoldsTheFirstFrameUntilItsPacketsWillArriveInTime)
{
	FakeGame game;
	const auto data = VideoBytes(48, 24);
	bink::test::GatedBytes bytes(data);
	const auto file = StreamVideo(bytes, 48);
	game.files["s.bik"] = file;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_TRUE(videos.Play("s.bik"));
	videos.Update(k_Start);
	EXPECT_EQ(videos.GetStatus()->frame, 0);
	videos.Update(k_Start + 1s);
	EXPECT_EQ(videos.GetStatus()->frame, 0);
	EXPECT_TRUE(videos.GetPicture()->y.empty());

	bytes.Open(data.size());
	ASSERT_TRUE(file->WaitForFrame(47));
	// The clock starts at the first update that has the packets
	const auto start = k_Start + 2s;
	videos.Update(start);
	EXPECT_EQ(videos.GetStatus()->frame, 1);
	videos.Update(start + 1s);
	EXPECT_EQ(videos.GetStatus()->frame, 25);
	EXPECT_EQ(videos.GetPicture()->y[0], 16 + 24);
}

TEST(VideoSystem, AStreamThatStopsHoldsTheClockAtTheFrameAndContinuesFromIt)
{
	FakeGame game;
	const auto data = VideoBytes(48, 24);
	bink::test::GatedBytes bytes(data);
	const auto file = StreamVideo(bytes, 48);
	game.files["s.bik"] = file;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_TRUE(videos.Play("s.bik"));
	// The packets of the first ten frames arrive at once: the stream is fast enough for the rest
	bytes.Open(file->FrameOffset(10));
	ASSERT_TRUE(file->WaitForFrame(9));
	videos.Update(k_Start);
	ASSERT_EQ(videos.GetStatus()->frame, 1);
	// The packet of frame 10 does not arrive: the count stops after frame 9
	videos.Update(k_Start + 1s);
	EXPECT_EQ(videos.GetStatus()->frame, 10);
	videos.Update(k_Start + 2s);
	EXPECT_EQ(videos.GetStatus()->frame, 10);
	EXPECT_EQ(videos.GetPicture()->serial, 10u);

	bytes.Open(data.size());
	ASSERT_TRUE(file->WaitForFrame(47));
	// The video continues from frame 10, with no jump
	const auto resume = k_Start + 3s;
	videos.Update(resume);
	EXPECT_EQ(videos.GetStatus()->frame, 10);
	videos.Update(resume + 1s);
	EXPECT_EQ(videos.GetStatus()->frame, 34);
}

TEST(VideoSystem, EscapeWhileAStreamWaitsFadesByTheClock)
{
	FakeGame game;
	const auto data = VideoBytes(240, 24);
	bink::test::GatedBytes bytes(data);
	const auto file = StreamVideo(bytes, 240);
	game.files["s.bik"] = file;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_TRUE(videos.Play("s.bik"));
	bytes.Open(file->FrameOffset(10));
	ASSERT_TRUE(file->WaitForFrame(9));
	videos.Update(k_Start);
	videos.Update(k_Start + 1s);
	videos.Update(k_Start + 2s);
	ASSERT_EQ(videos.GetStatus()->frame, 10);

	// No more packets arrive. Escape fades the video over 48 frames by the clock, on the last frame that arrived
	EXPECT_TRUE(videos.Escape(false, false));
	EXPECT_FALSE(game.paused);
	const auto escape = k_Start + 3s;
	videos.Update(escape);
	EXPECT_EQ(videos.GetStatus()->frame, 10);
	videos.Update(escape + 1s);
	EXPECT_EQ(videos.GetStatus()->frame, 34);
	EXPECT_LT(videos.GetStatus()->alpha, 1.0f);
	EXPECT_EQ(videos.GetPicture()->serial, 10u);
	videos.Update(escape + 3s);
	EXPECT_FALSE(videos.IsPlaying());
	bytes.Open(data.size());
}

TEST(VideoSystem, AStreamThatFailsPlaysOnToItsEnd)
{
	FakeGame game;
	const auto data = VideoBytes(240, 24);
	bink::test::GatedBytes bytes(data);
	const auto file = StreamVideo(bytes, 240);
	game.files["s.bik"] = file;
	VideoSystem videos(game.Hooks(), video::DecodeMode::Inline);
	EXPECT_TRUE(videos.Play("s.bik"));
	bytes.Open(file->FrameOffset(10));
	ASSERT_TRUE(file->WaitForFrame(9));
	videos.Update(k_Start);
	videos.Update(k_Start + 1s);
	ASSERT_EQ(videos.GetStatus()->frame, 10);

	// The stream stops: the clock continues from frame 10, and the picture stays on the last frame that arrived
	bytes.Fail();
	ASSERT_FALSE(file->WaitForFrame(10));
	const auto failed = k_Start + 2s;
	videos.Update(failed);
	EXPECT_EQ(videos.GetStatus()->frame, 10);
	videos.Update(failed + 1s);
	EXPECT_EQ(videos.GetStatus()->frame, 34);
	EXPECT_EQ(videos.GetPicture()->serial, 10u);
	videos.Update(failed + 11s);
	EXPECT_FALSE(videos.IsPlaying());
}

TEST(VideoSystem, AStreamThatWaitsCanStop)
{
	FakeGame game;
	const auto data = VideoBytes(48, 24);
	bink::test::GatedBytes bytes(data);
	game.files["s.bik"] = StreamVideo(bytes, 48);
	VideoSystem videos(game.Hooks(), video::DecodeMode::Worker);
	EXPECT_TRUE(videos.Play("s.bik"));
	videos.Update(k_Start);
	videos.Update(k_Start + 1s);
	// The worker of the frames waits for a packet: the stop does not wait for it
	videos.Stop();
	EXPECT_FALSE(videos.IsPlaying());
	game.files.clear();
	bytes.Open(data.size());
}
