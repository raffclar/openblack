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

/// The system that the program runs on
enum class System : uint8_t
{
	Windows,
	Linux,
	MacOS,
	Web,
};

/// The program that the process runs
enum class Program : uint8_t
{
	/// The desktop game that a player plays
	DesktopGame,
	/// The dedicated server of the multiplayer games
	DedicatedServer,
	/// A unit test or a tool
	Other,
};

/// The system that this build is for
[[nodiscard]] constexpr System CurrentSystem() noexcept
{
#if defined(__EMSCRIPTEN__)
	return System::Web;
#elif defined(_WIN32)
	return System::Windows;
#elif defined(__APPLE__)
	return System::MacOS;
#else
	return System::Linux;
#endif
}

/// The priority class of the process. Only the desktop game on Windows uses the class one small step above normal.
/// When all processors are busy, this class keeps the game threads before the threads of other programs. The game
/// thread waits for its frames, thus the game does not take all of the processors. The other systems need extra
/// rights for a raise. The server and the tools must not take processor time from the game.
[[nodiscard]] constexpr Level ProcessLevel(System system, Program program) noexcept
{
	return system == System::Windows && program == Program::DesktopGame ? Level::AboveNormal : Level::Normal;
}

/// Gives the process a different priority class, and gives the process its previous class when the scope ends. Only
/// Windows changes the class. On the other systems, and in a web browser, the scope does nothing.
class ProcessScope
{
public:
	explicit ProcessScope(Level level) noexcept;
	~ProcessScope();
	ProcessScope(const ProcessScope&) = delete;
	ProcessScope& operator=(const ProcessScope&) = delete;
	ProcessScope(ProcessScope&&) = delete;
	ProcessScope& operator=(ProcessScope&&) = delete;

	/// Whether the scope changed the priority class of the process
	[[nodiscard]] bool Changed() const noexcept { return _changed; }

private:
	uint32_t _previous {0};
	bool _changed {false};
};

} // namespace openblack::thread_priority
