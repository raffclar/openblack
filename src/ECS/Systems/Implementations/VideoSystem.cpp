/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "VideoSystem.h"

#include <memory>
#include <thread>
#include <utility>

#include <entt/core/hashed_string.hpp>
#include <spdlog/spdlog.h>

#include "Common/MachineClock.h"
#include "Common/SleepDebt.h"
#include "ECS/Components/Creature.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/FilmCreatureSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gui/ScreenFade.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameMusic.h"
#include "Video/FallingSpellAudio.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{
/// A falling spell's film whose frame rate is unknown is timed at 24 frames a second
constexpr int32_t k_FallbackFps = 24;

entt::id_type VideoId(const std::filesystem::path& path)
{
	return entt::hashed_string(path.generic_string().c_str()).value();
}

VideoSystem::Hooks GameHooks()
{
	return {
	    .isPaused = []() { return Locator::time::value().IsPaused(); },
	    .setPaused = [](bool paused) { Locator::time::value().SetPlayerPause(paused); },
	    .isWideScreenOn = []() { return Locator::cinematicDirectorSystem::value().IsWideScreenOn(); },
	    .setWideScreen = [](bool on) { Locator::cinematicDirectorSystem::value().SetWideScreen(on, 0); },
	    .snapWideScreen = []() { Locator::cinematicDirectorSystem::value().SnapWideScreen(); },
	    .releaseScriptMusic =
	        []() {
		        if (Locator::scriptMusicSystem::has_value())
		        {
			        Locator::scriptMusicSystem::value().Start(audio::MusicType::None);
		        }
	        },
	    .forgetMusic =
	        []() {
		        if (Locator::gameMusic::has_value())
		        {
			        Locator::gameMusic::value().ForgetPlaying();
		        }
	        },
	    .openFile = [](const std::filesystem::path& path) -> std::shared_ptr<const bink::BinkFile> {
		    auto& fileSystem = Locator::filesystem::value();
		    if (!fileSystem.Exists(path))
		    {
			    SPDLOG_LOGGER_WARN(spdlog::get("game"), "The video {} isn't there", path.generic_string());
			    return nullptr;
		    }
		    try
		    {
			    const auto [it, loaded] =
			        Locator::resources::value().GetVideos().Load(VideoId(path), resources::VideoLoader::FromDiskTag {}, path);
			    return it->second ? static_cast<std::shared_ptr<const bink::BinkFile>>(it->second.handle()) : nullptr;
		    }
		    catch (const std::exception& error)
		    {
			    SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Can't read the video {}: {}", path.generic_string(), error.what());
			    return nullptr;
		    }
	    },
	    .closeFile = [](const std::filesystem::path& path) { Locator::resources::value().GetVideos().Erase(VideoId(path)); },
	    .playerHasCreature =
	        []() {
		        const auto local =
		            (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE);
		        auto& registry = Locator::entitiesRegistry::value();
		        bool found = false;
		        registry.Each<const ecs::components::Creature>(
		            [&found, local](const ecs::components::Creature& creature) { found = found || creature.owner == local; });
		        return found;
	        },
	    .fallingSpellPath = []() { return std::filesystem::path(k_FallingSpellFilm); },
	    .fallingSpellCue = [audio =
	                            std::make_shared<video::FallingSpellAudio>()](video::FallingSpellCue cue) { audio->Play(cue); },
	    .whiteFadeReached = []() { return Locator::screenFade::has_value() && Locator::screenFade::value().GetTurns() > 0; },
	    .fallingSpellStarted = []() { Locator::filmCreatureSystem::value().Start(); },
	    .fallingSpellFrame =
	        [](int32_t filmMs, std::chrono::steady_clock::time_point now) {
		        Locator::filmCreatureSystem::value().Update(filmMs, now);
	        },
	    .fallingSpellEnded = []() { Locator::filmCreatureSystem::value().End(); },
	    .waitStep =
	        [debt = std::make_shared<SleepDebt>()]() {
		        debt->Sleep(video::k_FrameWaitSleep, [](std::chrono::milliseconds time) {
			        const auto start = std::chrono::steady_clock::now();
			        std::this_thread::sleep_for(time);
			        return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
		        });
		        return std::chrono::steady_clock::now();
	        },
	    .fixedClock = []() { return machine_clock::FixedFrameTime(); },
	};
}
} // namespace

VideoSystem::VideoSystem()
    : VideoSystem(GameHooks())
{
}

VideoSystem::VideoSystem(Hooks hooks, video::DecodeMode mode)
    : _hooks(std::move(hooks))
    , _decodeMode(mode)
{
}

void VideoSystem::RegisterScriptFilms()
{
	if (!_filmsEnabled || !Locator::resources::has_value() || !Locator::filesystem::has_value())
	{
		return;
	}
	auto& fileSystem = Locator::filesystem::value();
	auto& videos = Locator::resources::value().GetVideos();
	for (const auto film : {k_IntroFilm, k_FallingSpellFilm})
	{
		const std::filesystem::path path(film);
		if (!fileSystem.Exists(path))
		{
			continue;
		}
		// The size of the file is the most that the load reads
		std::error_code error;
		const auto bytes = std::filesystem::file_size(fileSystem.FindPath(path), error);
		videos.RegisterLoad(VideoId(path), error ? 0 : static_cast<size_t>(bytes), resources::VideoLoader::FromDiskTag {},
		                    path);
	}
}

bool VideoSystem::Play(const std::filesystem::path& path)
{
	_isIntro = false;
	if (_video)
	{
		Delete();
	}
	_alpha = 1.0f;
	_previousPause = _hooks.isPaused();
	_hooks.setPaused(true);
	if (_hooks.forgetMusic)
	{
		_hooks.forgetMusic();
	}

	// A video exists even when its file can't be opened: with no frames it ends at the next update
	_finishedPending = false;
	auto& video = _video.emplace(Video {.path = path});
	_framesReady = 0;
	if (_filmsEnabled)
	{
		video.file = _hooks.openFile(path);
	}
	if (video.file)
	{
		video.fps = static_cast<int32_t>(video.file->IntegerFps());
		video.frameCount = static_cast<int32_t>(video.file->FrameCount());
		if (!video.file->IsComplete())
		{
			video.frameEnds.resize(video.file->FrameCount());
			for (uint32_t i = 0; i < video.file->FrameCount(); ++i)
			{
				video.frameEnds[i] = video.file->FrameOffset(i + 1);
			}
		}
#if defined(OPENBLACK_BINK_DECODER)
		std::string error;
		if (auto reader = bink::FrameReader::Create(video.file, &error))
		{
			// With a fixed clock, the frame shown is the frame due, not the newest that a thread decoded in time
			const auto mode = FixedClock() ? video::DecodeMode::Inline : _decodeMode;
			video.frames = std::make_unique<video::FrameQueue>(std::move(*reader), mode);
		}
		else
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "The video {} plays black: {}", path.generic_string(), error);
		}
#endif
	}
	_schedule = video::DefaultSchedule(video.frameCount, video.fps);
	_playing.store(true, std::memory_order_release);

	_previousWideScreen = _hooks.isWideScreenOn();
	if (!_previousWideScreen)
	{
		_hooks.setWideScreen(true);
	}
	// Even when a script had them coming in already, they are all the way in from the first frame
	_hooks.snapWideScreen();
	return video.file != nullptr;
}

void VideoSystem::ScheduleIntro()
{
	// With films turned off the intro ends at once, as any other film does. In the first game of a new player, an intro
	// whose file did not open also ends at once
	if (!_video || !_filmsEnabled || (_firstGame && !_video->file))
	{
		return;
	}
	_schedule = video::IntroSchedule(_video->fps);
	_isIntro = true;
}

void VideoSystem::StartFallingSpell()
{
	if (!_hooks.playerHasCreature())
	{
		return;
	}
	EndFallingSpell();
	_fallingSpell = true;
	_timeline = {};
	Play(_hooks.fallingSpellPath());
	if (_hooks.fallingSpellStarted)
	{
		_hooks.fallingSpellStarted();
	}
	if (_video)
	{
		_schedule = video::WithoutFade(_schedule);
	}
}

void VideoSystem::EndFallingSpell()
{
	if (!_fallingSpell)
	{
		return;
	}
	_fallingSpell = false;
	if (_hooks.fallingSpellEnded)
	{
		_hooks.fallingSpellEnded();
	}
	// The film then fades as Escape would fade any other
	Skip();
}

void VideoSystem::Update(std::chrono::steady_clock::time_point now)
{
	if (_finishedPending)
	{
		Finished();
	}
	if (_video)
	{
		DecodeDue(now);
	}
	if (_video)
	{
		_alpha = 1.0f;
		switch (video::PhaseAt(_video->frame, _schedule))
		{
		case video::Phase::Ended:
			_alpha = 0.0f;
			Delete();
			break;
		case video::Phase::Fading:
			// The game runs again under the fade
			if (_hooks.isPaused() != _previousPause)
			{
				_hooks.setPaused(_previousPause);
			}
			_alpha = video::VideoAlpha(_video->frame, _schedule);
			break;
		case video::Phase::Playing:
			break;
		}
	}
	// While the video covers the screen, the game waits for a frame before it draws. The alpha stays as it was before
	// the wait
	// While the clock of a file that streams waits for its packets, no frame can come: the game draws at once
	if (_video && !_video->buffering && video::WaitsForFrame(_alpha, _fallingSpell, _framesReady))
	{
		WaitForFrame(now);
	}
	// The picture of this update is drawn: the next frames count from now
	if (_video)
	{
		_framesReady = 0;
	}
	if (_fallingSpell)
	{
		UpdateFallingSpell(now);
	}
}

void VideoSystem::CountDueFrames(std::chrono::steady_clock::time_point now)
{
	if (_video)
	{
		DecodeDue(now);
	}
}

void VideoSystem::UpdateFallingSpell(std::chrono::steady_clock::time_point now)
{
	if (!_video)
	{
		_timeline.AdvanceWithoutFilm();
	}
	else
	{
		const int32_t fps = _video->fps > 0 ? _video->fps : k_FallbackFps;
		const auto filmMs = video::FilmMilliseconds(_video->frame, fps);
		// The film's creature moves on and its camera follows the path before the sounds of the time
		if (_hooks.fallingSpellFrame)
		{
			_hooks.fallingSpellFrame(filmMs, now);
		}
		_cues.clear();
		_timeline.Advance(filmMs, _hooks.whiteFadeReached(), _cues);
		for (const auto cue : _cues)
		{
			_hooks.fallingSpellCue(cue);
		}
	}
	if (!_video || _timeline.HasEnded())
	{
		EndFallingSpell();
	}
}

void VideoSystem::WaitForFrame(std::chrono::steady_clock::time_point now)
{
	// With a fixed clock, no frame can come while the game waits
	if (!_hooks.waitStep || FixedClock())
	{
		return;
	}
	auto time = now;
	for (int32_t i = 0; i < video::k_FrameWaitTries; ++i)
	{
		if (_video)
		{
			DecodeDue(time);
		}
		time = _hooks.waitStep();
		if (_framesReady != 0)
		{
			return;
		}
	}
}

bool VideoSystem::FixedClock() const
{
	return _hooks.fixedClock && _hooks.fixedClock();
}

void VideoSystem::DecodeDue(std::chrono::steady_clock::time_point now)
{
	auto& video = *_video;
	// A file that did not open has no frames to count: its counter stays where it is. The intro's schedule then holds
	// it, black and paused, until Escape ends it
	if (!video.file || HoldsForStream(now))
	{
		return;
	}
	if (!video.start)
	{
		video.start = now;
	}
	const auto& header = video.file->GetHeader();
	const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - *video.start);
	const auto due = static_cast<int32_t>(video::FramesDue(elapsed, header.fpsNumerator > 0 ? header.fpsNumerator : 1,
	                                                       header.fpsDenominator > 0 ? header.fpsDenominator : 1));
	// Every frame due is counted, however late; the picture is the newest of them decoded so far. A file that streams
	// stops the count at the first frame whose packet did not arrive, and the next update holds the clock there. After
	// a skip, or when the stream stopped, the count does not stop
	const bool streams = !video.frameEnds.empty() && !video.file->HasFailed();
	const bool holds = streams && !video.freeClock;
	while (_video->frame < due)
	{
		if (_video->frame > _schedule.end)
		{
			Delete();
			return;
		}
		if (holds && !_video->file->HasFrame(static_cast<uint32_t>(_video->frame)))
		{
			break;
		}
		++_video->frame;
		++_framesReady;
	}
	if (_video->frames && _video->frame > 0)
	{
		// The picture does not wait for a packet that did not arrive: it is the newest frame that has its packet
		auto shown = static_cast<uint32_t>(_video->frame - 1);
		while (streams && shown > 0 && !_video->file->HasFrame(shown))
		{
			--shown;
		}
		_video->shown = _video->frames->Latest(shown);
	}
}

bool VideoSystem::HoldsForStream(std::chrono::steady_clock::time_point now)
{
	auto& video = *_video;
	const auto& file = *video.file;
	if (video.frameEnds.empty())
	{
		return false;
	}
	// The next frame to count shows the packet with the same number
	const auto next = static_cast<uint32_t>(video.frame);
	// After a skip, or after the stream stopped, the clock does not wait
	if (!video.buffering && video.start && (video.freeClock || file.HasFrame(next)))
	{
		return false;
	}
	const auto& header = file.GetHeader();
	if (!video.buffering)
	{
		video.buffering = true;
		const auto logger = spdlog::get("game");
		if (video.start && logger)
		{
			logger->warn("The video {} waits for its stream at frame {}", video.path.generic_string(), next);
		}
	}
	// A stream that stopped gives no more packets: the video plays on, and each frame that is not there fails
	// After a skip, the fade runs by the clock at once
	if (!video.freeClock && !file.HasFailed() &&
	    !video::StreamCoversPlay(video.frameEnds, next, file.BytesRead(), file.ReadSpeed(), header.fpsNumerator,
	                             header.fpsDenominator))
	{
		return true;
	}
	video.buffering = false;
	if (file.HasFailed())
	{
		video.freeClock = true;
	}
	// The clock continues from the frame where it stopped
	if (video.start)
	{
		video.start = now - video::TimeOfFramesDue(next, header.fpsNumerator, header.fpsDenominator);
	}
	else if (const auto logger = spdlog::get("game"))
	{
		logger->info("The video {} starts with {} of its {} bytes", video.path.generic_string(), file.BytesRead(), file.Size());
	}
	return false;
}

void VideoSystem::Delete()
{
	if (!_video)
	{
		return;
	}
	const auto path = _video->path;
	const bool opened = _video->file != nullptr;
	_video.reset();
	_playing.store(false, std::memory_order_release);
	_finishedPending = true;
	_firstGame = false;
	if (opened)
	{
		_hooks.closeFile(path);
	}
}

void VideoSystem::Finished()
{
	_hooks.setPaused(_previousPause);
	if (_hooks.isWideScreenOn() != _previousWideScreen)
	{
		_hooks.setWideScreen(_previousWideScreen);
	}
	_firstGame = false;
	_finishedPending = false;
}

bool VideoSystem::Escape(bool shift, bool ctrl)
{
	if (!_video)
	{
		return false;
	}
	// With Shift or Ctrl held, Escape does nothing at all. In the first game of a new player, Escape also skips the
	// intro
	if (shift || ctrl)
	{
		return true;
	}
	Skip();
	_hooks.releaseScriptMusic();
	return true;
}

void VideoSystem::Skip()
{
	if (_fallingSpell)
	{
		EndFallingSpell();
		return;
	}
	if (!_video)
	{
		return;
	}
	const auto schedule = video::SkipSchedule(_video->frame, _schedule, _video->frameCount);
	if (!schedule)
	{
		Delete();
		return;
	}
	_schedule = *schedule;
	_video->freeClock = true;
	if (_hooks.isPaused() != _previousPause)
	{
		_hooks.setPaused(_previousPause);
	}
}

void VideoSystem::Stop()
{
	Delete();
}

bool VideoSystem::CoversScreen() const
{
	return _video.has_value() && _alpha == 1.0f && !_fallingSpell;
}

std::optional<VideoPicture> VideoSystem::GetPicture() const
{
	if (!_video || _alpha <= 0.0f)
	{
		return std::nullopt;
	}
	const auto* shown = _video->shown;
	const bool hasPicture = shown != nullptr && shown->goodFrames > 0;
	VideoPicture picture {
	    .serial = hasPicture ? shown->goodFrames : 0,
	    .alpha = video::DrawAlpha(_alpha, _fallingSpell),
	};
	if (_video->file)
	{
		picture.width = _video->file->Width();
		picture.height = _video->file->Height();
	}
	if (hasPicture)
	{
		picture.y = shown->planes[0];
		picture.u = shown->planes[1];
		picture.v = shown->planes[2];
		picture.yStride = shown->strides[0];
		picture.chromaStride = shown->strides[1];
	}
	return picture;
}

std::optional<VideoSystemInterface::Status> VideoSystem::GetStatus() const
{
	if (!_video)
	{
		return std::nullopt;
	}
	return Status {
	    .frame = _video->frame,
	    .frameCount = _video->frameCount,
	    .fps = _video->fps,
	    .schedule = _schedule,
	    .alpha = _alpha,
	    .fallingSpell = _fallingSpell,
	    .fallingSpellState = _timeline.State(),
	};
}
