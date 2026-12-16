/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <entt/fwd.hpp>
#include <entt/resource/cache.hpp>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "LoadQueue.h"

namespace openblack::resources
{
[[nodiscard]] inline entt::id_type HashIdentifier(const std::string& identifier)
{
	return entt::hashed_string(identifier.c_str());
}

/// Takes the identifier by value, because a field of the packed info tables can have an address that no reference can have
template <typename T>
[[nodiscard]] constexpr entt::id_type HashIdentifier(T identifier)
{
	if constexpr (std::is_same_v<T, const char*> || std::is_same_v<T, char*>)
	{
		return entt::hashed_string(identifier);
	}
	else
	{
		// The hash of the number written in decimal digits. The draws ask for it every frame for many things, so the
		// digits are written here without a string.
		auto value = static_cast<uint32_t>(identifier);
		std::array<char, 10> digits {};
		size_t first = digits.size();
		do
		{
			digits.at(--first) = static_cast<char>('0' + (value % 10U));
			value /= 10U;
		} while (value != 0U);
		return entt::hashed_string::value(digits.data() + first, digits.size() - first);
	}
}

/// How a resource registered ahead of its use is loaded. It may run on a loading thread, so it may only read files and
/// the data it owns or shares unchanged, and make graphics resources; it must never touch the resource caches.
template <typename Resource>
using DeferredLoad = std::function<std::shared_ptr<Resource>()>;

namespace detail
{
/// One load of a registered resource, run once by whichever thread gets to it first
template <typename Resource>
class LoadJob
{
public:
	explicit LoadJob(DeferredLoad<Resource> load)
	    : _load(std::move(load))
	    , _result(_promise.get_future().share())
	{
	}

	/// Runs the load unless another thread already has; true when this call ran it
	bool Run() noexcept
	{
		if (_claimed.test_and_set())
		{
			return false;
		}
		try
		{
			_promise.set_value(_load());
		}
		catch (...)
		{
			_promise.set_exception(std::current_exception());
		}
		// What the load held on to, such as the pack it reads from, goes with it
		_load = nullptr;
		return true;
	}

	[[nodiscard]] bool Done() const { return _result.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

	/// The resource, waiting for the load to end; the load's error is thrown again
	[[nodiscard]] std::shared_ptr<Resource> Get() const { return _result.get(); }

private:
	DeferredLoad<Resource> _load;
	std::atomic_flag _claimed;
	std::promise<std::shared_ptr<Resource>> _promise;
	std::shared_future<std::shared_ptr<Resource>> _result;
};
} // namespace detail

/// A cache of resources by id. A resource is either loaded at once with Load, or registered with Register and loaded
/// when it is first asked for, or ahead of that on a loading thread once prefetched. Everything asking for a resource
/// gets the same answer either way: Contains is true from registration, and Handle or Find wait for the load, or run it
/// there and then, so what the game does never depends on how far loading has got. Only the main thread may use it.
template <typename ResourceLoader>
class ResourceManager
{
public:
	using ResourceType = typename ResourceLoader::ResourceType;
	using Pointer = std::shared_ptr<ResourceType>;

	template <typename... Args>
	[[maybe_unused]] decltype(auto) Load(entt::id_type identifier, Args&&... args)
	{
		// One registered already is loaded as it was registered, once. A streamed resource loads here too.
		Resolve(identifier, Wait::Always);
		// The draw reads the cache until its block of the loads ends
		WaitForOtherBlockEnd();
		return _resourceCache.load(identifier, std::forward<Args>(args)...);
	}

	template <typename... Args>
	[[maybe_unused]] decltype(auto) Erase(entt::id_type identifier, Args&&... args)
	{
		// The draw reads the cache until its block of the loads ends
		WaitForOtherBlockEnd();
		_deferred.erase(identifier);
		return _resourceCache.erase(identifier, std::forward<Args>(args)...);
	}

	template <typename T, typename... Args>
	[[maybe_unused]] decltype(auto) Load(T identifier, Args&&... args)
	{
		return Load(HashIdentifier(identifier), std::forward<Args>(args)...);
	}

	template <typename T, typename... Args>
	[[maybe_unused]] decltype(auto) Erase(T identifier, Args&&... args)
	{
		return Erase(HashIdentifier(identifier), std::forward<Args>(args)...);
	}

	/// Registers a resource to be loaded when first asked for, or ahead of that once prefetched. `bytes` is about how
	/// much it reads, for the loading budget. False when the id is already loaded or registered, which keeps the first.
	bool Register(entt::id_type identifier, DeferredLoad<ResourceType> load, size_t bytes = 0)
	{
		if (Contains(identifier))
		{
			return false;
		}
		_deferred.emplace(identifier, Deferred {.load = std::move(load), .bytes = bytes});
		return true;
	}

	template <typename T>
	bool Register(T identifier, DeferredLoad<ResourceType> load, size_t bytes = 0)
	{
		return Register(HashIdentifier(identifier), std::move(load), bytes);
	}

	/// Registers a resource to be loaded later by the cache's loader with these arguments, which are kept until then
	template <typename... Args>
	bool RegisterLoad(entt::id_type identifier, size_t bytes, Args... args)
	{
		return Register(
		    identifier, [... args = std::move(args)] { return ResourceLoader {}(args...); }, bytes);
	}

	template <typename T, typename... Args>
	bool RegisterLoad(T identifier, size_t bytes, Args... args)
	{
		return RegisterLoad(HashIdentifier(identifier), bytes, std::move(args)...);
	}

	/// Asks for a registered resource to be loaded on a loading thread, after those asked for before it
	void Prefetch(entt::id_type identifier)
	{
		if (const auto it = _deferred.find(identifier); it != _deferred.end() && !it->second.wanted)
		{
			it->second.wanted = true;
			_wanted.push_back(identifier);
		}
	}

	/// Keeps a registered resource out of PrefetchAll. It loads only when it is asked for, or when Prefetch names it.
	/// False when the id is not registered or is loaded already.
	bool Hold(entt::id_type identifier)
	{
		const auto it = _deferred.find(identifier);
		if (it == _deferred.end())
		{
			return false;
		}
		it->second.held = true;
		return true;
	}

	/// Lets a registered resource arrive after the time that it is first asked for. Until the loading threads load it,
	/// each question gets the stand-in and asks the threads for it. A question never waits for it, and Load does. The
	/// resource counts as held (see Hold), and LoadingCount does not count it. PrefetchAll asks for it after the other
	/// resources. At most k_MostStreamedLoads streamed resources load at one time. A cache with no loading threads never
	/// loads it. False when the id is not registered or is loaded
	/// already, or when the stand-in is null.
	/// The most streamed resources (see Stream) that the loading threads load at one time
	static constexpr size_t k_MostStreamedLoads = 2;

	bool Stream(entt::id_type identifier, Pointer standIn)
	{
		const auto it = _deferred.find(identifier);
		if (it == _deferred.end() || standIn == nullptr)
		{
			return false;
		}
		it->second.held = true;
		it->second.standIn = std::move(standIn);
		return true;
	}

	/// Asks for every registered resource to be loaded on the loading threads, except the held resources. The streamed
	/// resources (see Stream) come after the others.
	void PrefetchAll()
	{
		std::vector<entt::id_type> streamed;
		for (auto& [identifier, deferred] : _deferred)
		{
			if (deferred.wanted || (deferred.held && deferred.standIn == nullptr))
			{
				continue;
			}
			deferred.wanted = true;
			(deferred.standIn != nullptr ? streamed : _wanted).push_back(identifier);
		}
		_wanted.insert(_wanted.end(), streamed.begin(), streamed.end());
	}

	/// Hands the prefetched resources to the loading threads in the order they were asked for, until about `budget`
	/// bytes have gone (at least one goes). Returns the bytes handed over.
	size_t StartLoads(LoadQueue& queue, size_t budget)
	{
		_queue = &queue;
		PrefetchAsked();
		size_t started = 0;
		auto streaming = static_cast<size_t>(std::ranges::count(_running, true, &Running::streamed));
		// The resources that wait for a place, in their order
		std::vector<entt::id_type> waiting;
		size_t next = 0;
		for (; next < _wanted.size() && (started == 0 || started < budget); ++next)
		{
			const auto it = _deferred.find(_wanted[next]);
			if (it == _deferred.end() || it->second.job)
			{
				continue;
			}
			// A streamed resource can wait for the site for a long time, and its thread can do nothing else. Thus only a
			// few streamed resources load at one time, and the other threads stay for the other resources.
			const bool streamed = it->second.standIn != nullptr;
			if (streamed && streaming >= k_MostStreamedLoads)
			{
				waiting.push_back(it->first);
				continue;
			}
			streaming += streamed ? 1 : 0;
			auto job = std::make_shared<detail::LoadJob<ResourceType>>(std::move(it->second.load));
			it->second.job = job;
			const auto bytes = std::max<size_t>(it->second.bytes, 1);
			_running.push_back({.identifier = it->first, .bytes = bytes, .streamed = streamed});
			_runningBytes += bytes;
			queue.Submit([job] { job->Run(); });
			started += bytes;
		}
		_wanted.erase(_wanted.begin(), _wanted.begin() + static_cast<std::ptrdiff_t>(next));
		_wanted.insert(_wanted.begin(), waiting.begin(), waiting.end());
		return started;
	}

	/// Moves the resources the loading threads have finished into the cache; returns how many
	size_t Collect()
	{
		size_t collected = 0;
		std::erase_if(_running, [this, &collected](const Running& running) {
			const auto it = _deferred.find(running.identifier);
			// Erased, or erased and registered again, since it was handed over, or loaded where it was asked for
			if (it != _deferred.end() && it->second.job)
			{
				if (!it->second.job->Done())
				{
					return false;
				}
				Resolve(running.identifier, Wait::Always);
				++collected;
			}
			_runningBytes -= running.bytes;
			return true;
		});
		return collected;
	}

	/// Whether the resource is in the cache now, rather than only registered
	[[nodiscard]] bool IsLoaded(entt::id_type identifier) const { return _resourceCache.contains(identifier); }

	/// How many registered resources have not been loaded yet
	[[nodiscard]] size_t PendingCount() const { return _deferred.size(); }

	/// How many registered resources are held (see Hold) and are not loaded yet, also when Prefetch asked for them
	[[nodiscard]] size_t HeldCount() const
	{
		return static_cast<size_t>(std::ranges::count_if(_deferred, [](const auto& entry) { return entry.second.held; }));
	}

	/// How many prefetched resources are waiting for a loading thread or on one. The streamed resources (see Stream) are
	/// not in the count, so that nothing waits for them.
	[[nodiscard]] size_t LoadingCount() const
	{
		const auto streamed = [this](entt::id_type identifier) {
			const auto it = _deferred.find(identifier);
			return it != _deferred.end() && it->second.standIn != nullptr;
		};
		return static_cast<size_t>(std::ranges::count_if(_wanted, std::not_fn(streamed)) +
		                           std::ranges::count(_running, false, &Running::streamed));
	}

	/// How many streamed resources (see Stream) are not loaded yet
	[[nodiscard]] size_t StreamingCount() const
	{
		return static_cast<size_t>(
		    std::ranges::count_if(_deferred, [](const auto& entry) { return entry.second.standIn != nullptr; }));
	}

	/// About how many bytes the resources handed to the loading threads and not collected yet read
	[[nodiscard]] size_t LoadingBytes() const { return _runningBytes; }

	/// The resource, or the stand-in of a streamed resource that is not loaded yet (see Stream)
	[[nodiscard]] entt::resource<ResourceType> Handle(entt::id_type identifier)
	{
		if (auto standIn = Resolve(identifier))
		{
			return entt::resource<ResourceType> {std::move(standIn)};
		}
		return _resourceCache[identifier];
	}

	[[nodiscard]] entt::resource<const ResourceType> Handle(entt::id_type identifier) const
	{
		if (auto standIn = Resolve(identifier))
		{
			return entt::resource<const ResourceType> {std::move(standIn)};
		}
		return std::as_const(_resourceCache)[identifier];
	}

	[[nodiscard]] bool Contains(entt::id_type identifier) const
	{
		return _resourceCache.contains(identifier) || (!BlockedHere() && _deferred.contains(identifier));
	}

	/// While loads are blocked, the questions of the thread that blocks them find only the loaded resources: a registered
	/// resource that is not loaded yet does not load, and is not there. The draw blocks the loads, thus it does not change
	/// the cache. A question for such a resource while the loads are blocked is logged once for each resource. Each block
	/// must have its own end: the loads stay blocked until the last block ends. Only the draw on the main thread blocks
	/// the loads.
	///
	/// The turns can play on another thread beside the encode of the draw. Their questions find the same resources as
	/// without a block, so the synced results do not change. A load that a turn needs waits until the last block ends,
	/// because the draw reads the cache until then.
	void BlockLoads(bool blocked)
	{
		if (blocked)
		{
			if (_loadBlocks.load() == 0)
			{
				_blockThread = std::this_thread::get_id();
			}
			++_loadBlocks;
			return;
		}
		if (_loadBlocks.load() == 0)
		{
			return;
		}
		{
			const std::scoped_lock lock(_blockMutex);
			--_loadBlocks;
		}
		_blockEnded.notify_all();
	}

	/// Whether a block of the loads did not end (see BlockLoads)
	[[nodiscard]] bool LoadsBlocked() const { return _loadBlocks.load() > 0; }

	/// Loads each registered resource that is not loaded yet and that is not held (see Hold). Returns how many it loaded.
	/// A held resource that Prefetch asked for stays with the loading threads, so that this call does not wait for it.
	size_t LoadPending()
	{
		std::vector<entt::id_type> pending;
		for (const auto& [identifier, deferred] : _deferred)
		{
			if (!deferred.held)
			{
				pending.push_back(identifier);
			}
		}
		std::ranges::for_each(pending, [this](entt::id_type identifier) { Resolve(identifier); });
		return pending.size();
	}

	/// The resource, or null when there is none of the id: one lookup, for what runs for every draw. A streamed resource
	/// that is not loaded yet gives its stand-in (see Stream).
	[[nodiscard]] const ResourceType* Find(entt::id_type identifier) const
	{
		if (const auto standIn = Resolve(identifier))
		{
			return standIn.get();
		}
		const auto resource = std::as_const(_resourceCache)[identifier];
		return resource ? &*resource : nullptr;
	}

	/// The resource only when it is loaded already, else null. This question does not load a resource.
	[[nodiscard]] const ResourceType* FindLoaded(entt::id_type identifier) const
	{
		if (!_resourceCache.contains(identifier))
		{
			return nullptr;
		}
		const auto resource = std::as_const(_resourceCache)[identifier];
		return resource ? &*resource : nullptr;
	}

	template <typename T>
	[[nodiscard]] bool Contains(T identifier) const
	{
		return Contains(HashIdentifier(identifier));
	}

	/// Each resource loaded so far; those registered and not loaded yet are left out
	template <typename Func>
	void Each(Func func) const
	{
		for (const auto [i, r] : std::as_const(_resourceCache))
		{
			func(i, r);
		}
	}

	/// How many resources there are, loaded or registered
	[[nodiscard]] size_t Size() const { return _resourceCache.size() + _deferred.size(); }

	void Clear()
	{
		// The draw reads the cache until its block of the loads ends
		WaitForOtherBlockEnd();
		{
			const std::scoped_lock lock(_askedMutex);
			_asked.clear();
		}
		_wanted.clear();
		_running.clear();
		_runningBytes = 0;
		_deferred.clear();
		_resourceCache.clear();
	}

private:
	/// Puts a resource already made into the cache
	struct ReadyTag
	{
	};

	/// What the cache loads with: the resource's own loader, or a resource already made
	struct CacheLoader
	{
		using result_type = Pointer;

		template <typename... Args>
		result_type operator()(Args&&... args) const
		{
			return ResourceLoader {}(std::forward<Args>(args)...);
		}

		result_type operator()(ReadyTag /*unused*/, Pointer resource) const { return resource; }
	};

	struct Running
	{
		entt::id_type identifier;
		size_t bytes;
		/// A streamed resource (see Stream)
		bool streamed;
	};

	/// When a question for a registered resource that is not loaded waits for the load
	enum class Wait : uint8_t
	{
		/// Not for a streamed resource, which gives its stand-in
		ExceptStreamed,
		Always,
	};

	struct Deferred
	{
		DeferredLoad<ResourceType> load;
		size_t bytes {0};
		/// Set once it is handed to a loading thread
		std::shared_ptr<detail::LoadJob<ResourceType>> job;
		bool wanted {false};
		/// Set when PrefetchAll must not ask for it
		bool held {false};
		/// What a question gets until a streamed resource is loaded (see Stream), else null
		Pointer standIn;
	};

	/// Asks the loading threads for the streamed resources that questions found not loaded since the last call. The
	/// questions can come from other threads of the draw, so they only add to a list.
	void PrefetchAsked()
	{
		std::vector<entt::id_type> asked;
		{
			const std::scoped_lock lock(_askedMutex);
			asked.swap(_asked);
		}
		std::ranges::for_each(asked, [this](entt::id_type identifier) { Prefetch(identifier); });
	}

	/// Loads a registered resource that isn't loaded yet: waits for its loading thread, or loads it here when no thread
	/// has started it. One that fails to load is logged and left out. A streamed resource does not load here unless the
	/// wait is Always: the question gets its stand-in, and the loading threads get a request for it.
	Pointer Resolve(entt::id_type identifier, Wait wait = Wait::ExceptStreamed) const
	{
		if (_deferred.empty() || _resourceCache.contains(identifier))
		{
			return nullptr;
		}
		const auto it = _deferred.find(identifier);
		if (it == _deferred.end())
		{
			return nullptr;
		}
		if (it->second.standIn != nullptr && wait == Wait::ExceptStreamed)
		{
			if (!it->second.wanted)
			{
				const std::scoped_lock lock(_askedMutex);
				_asked.push_back(identifier);
			}
			return it->second.standIn;
		}
		if (BlockedHere())
		{
			if (_missedWhileBlocked.insert(identifier).second)
			{
				if (const auto logger = spdlog::get("graphics"))
				{
					logger->error("The draw asked for resource {}, which is not loaded. The fill must load it.", identifier);
				}
			}
			return nullptr;
		}
		WaitForBlockEnd();
		auto job = it->second.job ? std::move(it->second.job)
		                          : std::make_shared<detail::LoadJob<ResourceType>>(std::move(it->second.load));
		_deferred.erase(it);
		// A load running on a loading thread may be waiting to upload in a later frame: it can't, while this waits
		std::optional<graphics::UploadPacer::Hurry> hurry;
		if (_queue != nullptr && !job->Done())
		{
			hurry.emplace(_queue->GetUploadPacer());
		}
		job->Run();
		try
		{
			if (auto resource = job->Get())
			{
				_resourceCache.load(identifier, ReadyTag {}, std::move(resource));
			}
		}
		catch (const std::exception& error)
		{
			if (const auto logger = spdlog::get("game"))
			{
				logger->error("Unable to load resource {}: {}", identifier, error.what());
			}
		}
		return nullptr;
	}

	// Loading on first use fills the cache from what only reads it
	mutable entt::resource_cache<ResourceType, CacheLoader> _resourceCache;
	mutable std::unordered_map<entt::id_type, Deferred> _deferred;
	/// Prefetched in the order asked for, not handed to a loading thread yet
	std::vector<entt::id_type> _wanted;
	/// Handed to a loading thread, not collected yet
	std::vector<Running> _running;
	size_t _runningBytes {0};
	/// The threads the prefetched resources were handed to
	LoadQueue* _queue {nullptr};
	/// The calling thread blocked the loads, and the block did not end (see BlockLoads)
	[[nodiscard]] bool BlockedHere() const { return _loadBlocks.load() > 0 && std::this_thread::get_id() == _blockThread; }

	/// A change of the cache on a thread that did not block the loads waits until the last block ends. The thread that
	/// blocks the loads does not wait for itself.
	void WaitForOtherBlockEnd() const
	{
		if (!BlockedHere())
		{
			WaitForBlockEnd();
		}
	}

	/// A load on a thread that did not block the loads waits until the last block ends (see BlockLoads)
	void WaitForBlockEnd() const
	{
		if (_loadBlocks.load() == 0)
		{
			return;
		}
		std::unique_lock lock(_blockMutex);
		_blockEnded.wait(lock, [this] { return _loadBlocks.load() == 0; });
	}

	/// The blocks of the loads that did not end. While there is one, no question of the thread that blocks them loads a
	/// resource (see BlockLoads).
	std::atomic<uint32_t> _loadBlocks {0};
	/// The thread that blocks the loads
	std::thread::id _blockThread;
	mutable std::mutex _blockMutex;
	mutable std::condition_variable _blockEnded;
	/// The resources that a question asked for while the loads were blocked, logged once each
	mutable std::unordered_set<entt::id_type> _missedWhileBlocked;
	/// The streamed resources that questions found not loaded, for the next StartLoads (see PrefetchAsked)
	mutable std::vector<entt::id_type> _asked;
	mutable std::mutex _askedMutex;
};
} // namespace openblack::resources
