/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "RenderThread.h"

#include <atomic>
#include <chrono>
#include <thread>

#include <bgfx/bgfx.h>

namespace openblack::graphics
{

namespace
{
/// The time that the thread waits before it tries again when the renderer did not start
constexpr auto k_NotStartedWait = std::chrono::milliseconds(1);
/// The longest time that one step waits for a frame of the game thread. A request to stop is seen after this time.
constexpr int32_t k_FrameWaitMs = 100;
} // namespace

struct RenderThread::State
{
	std::atomic<bool> firstDone {false};
	std::atomic<bool> priorityChanged {false};
	std::atomic<bool> stopped {false};
	std::jthread thread;
};

RenderThread::RenderThread(thread_priority::Level level, Step first, Step step)
    : _state(std::make_unique<State>())
{
	auto& state = *_state;
	state.thread = std::jthread([&state, level, first = std::move(first), step = std::move(step)](const std::stop_token& stop) {
		const thread_priority::Scope priority(level);
		state.priorityChanged.store(priority.Changed());
		const bool stoppedFirst = first() == RenderStep::Stopped;
		// Set the stop before the constructor continues. Thus the constructor's caller sees the stop at once.
		state.stopped.store(stoppedFirst);
		state.firstDone.store(true);
		state.firstDone.notify_all();
		if (stoppedFirst)
		{
			return;
		}
		while (!stop.stop_requested())
		{
			const auto result = step();
			if (result == RenderStep::Stopped)
			{
				state.stopped.store(true);
				return;
			}
			if (result == RenderStep::NotStarted)
			{
				std::this_thread::sleep_for(k_NotStartedWait);
			}
		}
	});
	state.firstDone.wait(false);
}

RenderThread::~RenderThread()
{
	_state->thread.request_stop();
	if (_state->thread.joinable())
	{
		_state->thread.join();
	}
}

bool RenderThread::PriorityChanged() const noexcept
{
	return _state->priorityChanged.load();
}

bool RenderThread::Stopped() const noexcept
{
	return _state->stopped.load();
}

std::unique_ptr<RenderThread> RenderThread::ForBgfx(thread_priority::Level level)
{
	const auto stepOf = [](bgfx::RenderFrame::Enum result) {
		switch (result)
		{
		case bgfx::RenderFrame::NoContext:
			return RenderStep::NotStarted;
		case bgfx::RenderFrame::Exiting:
			return RenderStep::Stopped;
		default:
			return RenderStep::Continue;
		}
	};
	// A call before bgfx::init makes the calling thread the render thread of bgfx. Then bgfx does not make a thread.
	return std::make_unique<RenderThread>(
	    level, [] { return bgfx::renderFrame() == bgfx::RenderFrame::Exiting ? RenderStep::Stopped : RenderStep::Continue; },
	    [stepOf] { return stepOf(bgfx::renderFrame(k_FrameWaitMs)); });
}

} // namespace openblack::graphics
