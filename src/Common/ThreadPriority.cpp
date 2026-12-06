/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ThreadPriority.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace openblack::thread_priority
{

#if defined(_WIN32)
namespace
{
[[nodiscard]] constexpr int WindowsPriority(Level level) noexcept
{
	switch (level)
	{
	case Level::AboveNormal:
		return THREAD_PRIORITY_ABOVE_NORMAL;
	case Level::Normal:
		break;
	}
	return THREAD_PRIORITY_NORMAL;
}
} // namespace

Scope::Scope(Level level) noexcept
{
	if (level == Level::Normal)
	{
		return;
	}
	HANDLE thread = GetCurrentThread();
	const int previous = GetThreadPriority(thread);
	if (previous == THREAD_PRIORITY_ERROR_RETURN)
	{
		return;
	}
	_previous = previous;
	_changed = SetThreadPriority(thread, WindowsPriority(level)) != 0;
}

Scope::~Scope()
{
	if (_changed)
	{
		SetThreadPriority(GetCurrentThread(), _previous);
	}
}
namespace
{
[[nodiscard]] constexpr DWORD WindowsClass(Level level) noexcept
{
	switch (level)
	{
	case Level::AboveNormal:
		return ABOVE_NORMAL_PRIORITY_CLASS;
	case Level::Normal:
		break;
	}
	return NORMAL_PRIORITY_CLASS;
}
} // namespace

ProcessScope::ProcessScope(Level level) noexcept
{
	if (level == Level::Normal)
	{
		return;
	}
	HANDLE process = GetCurrentProcess();
	const DWORD previous = GetPriorityClass(process);
	if (previous == 0)
	{
		return;
	}
	_previous = previous;
	_changed = SetPriorityClass(process, WindowsClass(level)) != 0;
}

ProcessScope::~ProcessScope()
{
	if (_changed)
	{
		SetPriorityClass(GetCurrentProcess(), _previous);
	}
}
#else
Scope::Scope([[maybe_unused]] Level level) noexcept {}

Scope::~Scope() = default;

ProcessScope::ProcessScope([[maybe_unused]] Level level) noexcept {}

ProcessScope::~ProcessScope() = default;
#endif

} // namespace openblack::thread_priority
