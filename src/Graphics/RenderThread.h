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

#include <functional>
#include <memory>

#include "Common/ThreadPriority.h"

namespace openblack::graphics
{

/// What the render thread does in each step of its loop
enum class RenderStep : uint8_t
{
	/// The renderer did not start yet. The thread waits a short time and tries again.
	NotStarted,
	/// The thread drew a frame, or it waited for one and got none. It continues.
	Continue,
	/// The renderer stopped. The thread ends.
	Stopped,
};

/// A thread that the game owns and that draws the frames of bgfx.
///
/// When bgfx makes its own render thread, that thread has the default priority. When other programs load the machine,
/// the system stops it for many milliseconds, and the game thread waits for it at the end of each frame. This thread
/// runs at the level of the game thread. Thus the system stops it as seldom as it stops the game thread.
///
/// The first step tells bgfx that this thread is its render thread. Thus make the thread before the renderer starts,
/// and destroy it after the renderer stopped.
class RenderThread
{
public:
	/// One step of the loop. The step must only return Stopped when the renderer stopped.
	using Step = std::function<RenderStep()>;

	/// Starts the thread at the level and waits until it did its first step
	RenderThread(thread_priority::Level level, Step first, Step step);
	/// Tells the thread to stop and waits until it ends. The step that runs now ends first.
	~RenderThread();
	RenderThread(const RenderThread&) = delete;
	RenderThread& operator=(const RenderThread&) = delete;
	RenderThread(RenderThread&&) = delete;
	RenderThread& operator=(RenderThread&&) = delete;

	/// The thread got its priority from the system
	[[nodiscard]] bool PriorityChanged() const noexcept;
	/// The last step returned Stopped
	[[nodiscard]] bool Stopped() const noexcept;

	/// A thread that draws the frames of bgfx. Make it before bgfx::init. Make only one in a process: bgfx keeps the
	/// first thread that draws its frames until the process ends.
	[[nodiscard]] static std::unique_ptr<RenderThread> ForBgfx(thread_priority::Level level);

private:
	struct State;
	std::unique_ptr<State> _state;
};

} // namespace openblack::graphics
