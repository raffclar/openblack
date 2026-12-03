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

namespace openblack::thread_priority
{

/// The priority that a thread asks the system for, relative to the other threads of the process
enum class Level : uint8_t
{
	/// The default priority. The scope does not change the thread.
	Normal,
	/// One small step above the default. This is not the time-critical level.
	AboveNormal,
};

/// The priority of the game thread on Windows. When the machine is busy, Windows can stop a thread of normal priority
/// for 3 ms to 8 ms to run other programs. Thus a frame goes past 10 ms. One small step above normal keeps the game
/// thread on a processor. The game thread waits for its frames, thus it does not take all of a processor. The threads
/// that the game thread waits for in each frame use the same level: the render thread, the workers and the side thread.
inline constexpr Level k_GameThreadLevel = Level::AboveNormal;

/// Gives the thread that makes the scope a different priority, and gives the thread its previous priority when the scope
/// ends. Only Windows changes the priority. On the other systems, and in a web browser, the scope does nothing.
class Scope
{
public:
	explicit Scope(Level level) noexcept;
	~Scope();
	Scope(const Scope&) = delete;
	Scope& operator=(const Scope&) = delete;
	Scope(Scope&&) = delete;
	Scope& operator=(Scope&&) = delete;

	/// Whether the scope changed the priority of the thread
	[[nodiscard]] bool Changed() const noexcept { return _changed; }

private:
	int _previous {0};
	bool _changed {false};
};

} // namespace openblack::thread_priority
