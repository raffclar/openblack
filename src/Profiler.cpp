/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Profiler.h"

#include <cassert>

#include <algorithm>

namespace
{
/// The scopes that a thread found last, and the number of their profiler
struct FoundScopes
{
	uint64_t profiler {0};
	void* scopes {nullptr};
};

/// The scopes that this thread found last
FoundScopes& FoundScopesOfThisThread()
{
	thread_local FoundScopes t_Found;
	return t_Found;
}

/// A new number for each profiler, so that a thread does not use the scopes of a profiler that is gone
uint64_t NextProfilerNumber()
{
	static std::atomic<uint64_t> s_Next {1};
	return s_Next.fetch_add(1, std::memory_order_relaxed);
}
} // namespace

openblack::Profiler::Profiler()
    : _mainThread(std::this_thread::get_id())
    , _number(NextProfilerNumber())
{
}

openblack::Profiler::~Profiler() = default;

openblack::Profiler::ThreadScopes& openblack::Profiler::ScopesOfThisThread()
{
	// The scopes of a thread stay until the profiler goes. Thus the thread keeps them and does not lock the list again.
	auto& foundScopes = FoundScopesOfThisThread();
	if (foundScopes.profiler == _number)
	{
		return *static_cast<ThreadScopes*>(foundScopes.scopes);
	}
	const auto thread = std::this_thread::get_id();
	const std::scoped_lock lock(_threadsMutex);
	auto found = std::ranges::find_if(_threads, [thread](const auto& scopes) { return scopes->thread == thread; });
	auto& scopes = found != _threads.end() ? **found : *_threads.emplace_back(std::make_unique<ThreadScopes>());
	scopes.thread = thread;
	foundScopes = {.profiler = _number, .scopes = &scopes};
	return scopes;
}

bool openblack::Profiler::Begin(Stage stage)
{
	if (!TimesStages())
	{
		return false;
	}
	if (!IsMainThread())
	{
		auto& scopes = ScopesOfThisThread();
		const std::scoped_lock lock(scopes.mutex);
		assert(scopes.open.size() < 255);
		scopes.open.push_back({.stage = stage,
		                       .level = static_cast<uint8_t>(scopes.open.size()),
		                       .start = std::chrono::steady_clock::now(),
		                       .end = {}});
		return true;
	}
	assert(_currentLevel < 255);
	auto& entry = _entries.at(_currentEntry).stages.at(static_cast<uint8_t>(stage));
	entry.level = _currentLevel;
	_currentLevel++;
	entry.start = std::chrono::steady_clock::now();
	entry.finalized = false;
	return true;
}

void openblack::Profiler::SetReader(Reader reader, bool reads)
{
	assert(IsMainThread());
	_readers.set(static_cast<size_t>(reader), reads);
}

void openblack::Profiler::End(Stage stage)
{
	if (!IsMainThread())
	{
		auto& scopes = ScopesOfThisThread();
		const std::scoped_lock lock(scopes.mutex);
		assert(!scopes.open.empty() && scopes.open.back().stage == stage);
		if (scopes.open.empty())
		{
			return;
		}
		auto scope = scopes.open.back();
		scopes.open.pop_back();
		scope.end = std::chrono::steady_clock::now();
		scopes.closed.push_back(scope);
		return;
	}
	assert(_currentLevel > 0);
	auto& entry = _entries.at(_currentEntry).stages.at(static_cast<uint8_t>(stage));
	assert(!entry.finalized);
	_currentLevel--;
	assert(entry.level == _currentLevel);
	entry.end = std::chrono::steady_clock::now();
	entry.finalized = true;
	entry.total += entry.end - entry.start;
	++entry.calls;
}

void openblack::Profiler::MergeInto(Entry& entry)
{
	assert(IsMainThread());
	// The list keeps its memory from frame to frame. Each swap gives a thread a clear list with memory, thus the threads
	// do not get new memory for each scope that they close.
	auto& closed = _mergedScopes;
	const std::scoped_lock lock(_threadsMutex);
	for (const auto& scopes : _threads)
	{
		{
			const std::scoped_lock scopesLock(scopes->mutex);
			closed.swap(scopes->closed);
		}
		// The scopes closed in the order of their ends; each stage keeps the last one, with the time of all of them
		for (const auto& scope : closed)
		{
			auto& stage = entry.stages.at(static_cast<uint8_t>(scope.stage));
			stage.level = static_cast<uint8_t>(std::min(255, _currentLevel + scope.level));
			stage.start = scope.start;
			stage.end = scope.end;
			stage.finalized = true;
			stage.total += scope.end - scope.start;
			++stage.calls;
		}
		closed.clear();
	}
}

void openblack::Profiler::MergeThreads()
{
	MergeInto(_entries.at(_currentEntry));
}

void openblack::Profiler::Frame()
{
	auto& prevEntry = _entries.at(_currentEntry);
	// The scopes that the other threads closed in the frame that ends belong to it
	MergeInto(prevEntry);
	_currentEntry = (_currentEntry + 1) % k_BufferSize;
	auto& entry = _entries.at(_currentEntry);
	prevEntry.frameEnd = entry.frameStart = std::chrono::steady_clock::now();
	// The clock times the stages of the new frame only when a tool reads them
	const bool timed = _readers.any() && !_stageClockOff;
	entry.stagesTimed = timed;
	_timesStages.store(timed, std::memory_order_relaxed);
	// The new frame's stages have taken no time yet
	for (auto& stage : entry.stages)
	{
		stage.total = {};
		stage.calls = 0;
		stage.finalized = false;
	}
}
