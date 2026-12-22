/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <deque>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include <entt/core/fwd.hpp>
#include <glm/vec3.hpp>

namespace openblack::audio
{

/// One request to start a sound, as the tools see it
struct SoundStart
{
	/// The number of the request, from 1. Each request gets the next number.
	uint64_t serial {0};
	/// The game turn of the request
	uint32_t turn {0};
	/// The sound of the request
	entt::id_type sound {0};
	/// Where the sound plays, none for a sound with no place
	std::optional<glm::vec3> position;
	/// Empty when the sound started, else why it did not start
	std::string notStarted;
};

/// The last requests to start a sound, for the tools. A request that did not start is in the log too. The log keeps
/// only the newest requests, so a tool can see a short sound after it has stopped. The log is not a part of the world.
class SoundStartLog
{
public:
	/// The number of requests that the log keeps
	static constexpr size_t k_Capacity = 512;

	/// Add a request. When the log is full, the oldest request goes.
	void Record(uint32_t turn, entt::id_type sound, std::optional<glm::vec3> position, std::string notStarted)
	{
		_entries.push_back({
		    .serial = _nextSerial++,
		    .turn = turn,
		    .sound = sound,
		    .position = position,
		    .notStarted = std::move(notStarted),
		});
		if (_entries.size() > k_Capacity)
		{
			_entries.pop_front();
		}
	}

	/// The requests with a number larger than this number, oldest first
	[[nodiscard]] std::vector<SoundStart> After(uint64_t serial) const
	{
		auto newer = _entries | std::views::filter([serial](const SoundStart& start) { return start.serial > serial; });
		return {newer.begin(), newer.end()};
	}

	/// The number that the next request gets
	[[nodiscard]] uint64_t NextSerial() const { return _nextSerial; }

private:
	std::deque<SoundStart> _entries;
	uint64_t _nextSerial {1};
};

} // namespace openblack::audio
