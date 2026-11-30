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

#include <algorithm>
#include <limits>
#include <span>
#include <vector>

#include <entt/core/fwd.hpp>
#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>

/// The walk over the things with a model that fills their instances in each frame. Most of the things that it visits are
/// outside the land's draw list: they show nothing, or they only keep a slot for a thing too far off. The walk keeps,
/// in the order of its visits, what it found for each thing. A later frame then visits only the things that can show,
/// and the things that a change marked, and copies the slots that it kept for the others.
namespace openblack::graphics::instance_walk
{

/// What the walk found for a thing
enum class Kind : uint8_t
{
	/// Not known: the next visit finds it
	Unknown,
	/// The thing can show, or what it gives can change in each frame. Each frame visits it.
	Live,
	/// The thing shows nothing and gives nothing
	Skipped,
	/// The thing keeps a slot for a thing too far off, with a model that stays the same
	Gone,
};

/// The slot that a thing too far off keeps at the back of the instances of its model
struct GoneSlot
{
	entt::id_type mesh {0};
	glm::mat4 model {1.0f};
};

/// The visits of the walk in their order, and what the walk found for each thing
class Walk
{
public:
	struct Entry
	{
		entt::entity entity {entt::null};
		Kind kind {Kind::Unknown};
		/// The slot of a thing too far off, in GoneSlots
		uint32_t gone {k_NoSlot};
		/// The land's draw list holds the thing. Then what the walk found holds only until the next frame that draws all
		/// of the list.
		bool listed {false};
		/// The thing is a pot. A slot for a pot too far off shows only while the pot shows.
		bool pot {false};
	};

	/// What the kept visits depend on, other than the marks of the things
	struct Key
	{
		/// The registry and the count of the changes to the order of its walk
		const void* registry {nullptr};
		uint64_t order {0};
		/// The land's draw list, which decides which things can show
		std::span<const entt::entity> list;
		/// The things that the draw of another thing draws, sorted
		std::span<const entt::entity> parts;
	};

	/// Whether the kept visits are for this key
	[[nodiscard]] bool For(const Key& key) const
	{
		return _started && key.registry == _registry && key.order == _order && std::ranges::equal(key.list, _list) &&
		       std::ranges::equal(key.parts, _parts);
	}

	/// Keep these visits, in this order, for this key. Each thing is not known.
	void Start(const Key& key, std::span<const entt::entity> visits, uint64_t epoch = 0)
	{
		Forget();
		_started = true;
		_epoch = epoch;
		_registry = key.registry;
		_order = key.order;
		_list.assign(key.list.begin(), key.list.end());
		_parts.assign(key.parts.begin(), key.parts.end());
		_entries.reserve(visits.size());
		for (const auto entity : visits)
		{
			const auto number = NumberOf(entity);
			if (number >= _at.size())
			{
				_at.resize(number + 1, k_NoEntry);
			}
			_at[number] = static_cast<uint32_t>(_entries.size());
			_entries.push_back({.entity = entity});
		}
	}

	/// Keep no visits: the next frame starts again
	void Forget()
	{
		for (const auto& entry : _entries)
		{
			_at[NumberOf(entry.entity)] = k_NoEntry;
		}
		_entries.clear();
		_slots.clear();
		_list.clear();
		_parts.clear();
		_started = false;
	}

	[[nodiscard]] bool Started() const noexcept { return _started; }
	/// The land's draw list and the count of the order changes that the kept visits are for
	[[nodiscard]] std::span<const entt::entity> List() const noexcept { return _list; }
	[[nodiscard]] uint64_t Order() const noexcept { return _order; }

	/// The things with these entity numbers can have changed. The next visit finds them again, but a skipped thing that
	/// `staysSkipped` accepts stays skipped. Gives how many things too far off became not known.
	template <typename StaysSkipped>
	uint32_t Unknown(std::span<const uint32_t> numbers, const StaysSkipped& staysSkipped)
	{
		uint32_t gone = 0;
		for (const auto number : numbers)
		{
			if (number >= _at.size() || _at[number] == k_NoEntry)
			{
				continue;
			}
			auto& entry = _entries[_at[number]];
			if (entry.kind == Kind::Skipped && staysSkipped(entry.entity))
			{
				continue;
			}
			gone += entry.kind == Kind::Gone ? 1 : 0;
			entry.kind = Kind::Unknown;
		}
		return gone;
	}
	/// The things with these entity numbers can have changed. The next visit finds them again.
	uint32_t Unknown(std::span<const uint32_t> numbers)
	{
		return Unknown(numbers, [](entt::entity /*entity*/) { return false; });
	}

	/// The frames that drew all of the land's draw list, when the visits of the listed things were last found
	[[nodiscard]] uint64_t Epoch() const noexcept { return _epoch; }
	/// A frame drew all of the land's draw list: the next visit finds each listed thing again
	void NewEpoch(uint64_t epoch)
	{
		if (epoch == _epoch)
		{
			return;
		}
		_epoch = epoch;
		for (auto& entry : _entries)
		{
			if (entry.listed)
			{
				entry.kind = Kind::Unknown;
			}
		}
	}

	/// Any thing can have changed
	void AllUnknown()
	{
		std::ranges::for_each(_entries, [](Entry& entry) { entry.kind = Kind::Unknown; });
	}

	[[nodiscard]] std::span<Entry> Entries() noexcept { return _entries; }
	[[nodiscard]] std::span<const Entry> Entries() const noexcept { return _entries; }

	/// The thing keeps a slot for a thing too far off
	void SetGone(Entry& entry, entt::id_type mesh, const glm::mat4& model)
	{
		if (entry.gone == k_NoSlot)
		{
			entry.gone = static_cast<uint32_t>(_slots.size());
			_slots.emplace_back();
		}
		_slots[entry.gone] = {.mesh = mesh, .model = model};
		entry.kind = Kind::Gone;
	}

	[[nodiscard]] const GoneSlot& SlotOf(const Entry& entry) const { return _slots[entry.gone]; }

	/// How many things the visits have of each kind
	[[nodiscard]] uint32_t CountOf(Kind kind) const
	{
		return static_cast<uint32_t>(std::ranges::count(_entries, kind, &Entry::kind));
	}

private:
	static constexpr uint32_t k_NoEntry = std::numeric_limits<uint32_t>::max();
	static constexpr uint32_t k_NoSlot = std::numeric_limits<uint32_t>::max();

	[[nodiscard]] static size_t NumberOf(entt::entity entity) { return static_cast<size_t>(entt::to_entity(entity)); }

	bool _started {false};
	const void* _registry {nullptr};
	uint64_t _order {0};
	uint64_t _epoch {0};
	std::vector<entt::entity> _list;
	std::vector<entt::entity> _parts;
	std::vector<Entry> _entries;
	std::vector<GoneSlot> _slots;
	/// The place in _entries of each entity number, k_NoEntry for none
	std::vector<uint32_t> _at;
};

} // namespace openblack::graphics::instance_walk
