/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DrawnLocalWalk.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <ranges>
#include <utility>

#include "ECS/Components/WalkPath.h"
#include "ECS/Registry.h"

using namespace openblack::ecs::local_draw_walk;

namespace
{

/// A sorted copy of the things of each group. A listed thing finds its groups by a binary search, because the list can
/// hold many thousands of things.
struct Lookup
{
	std::vector<size_t> bySlot;
	std::vector<std::vector<entt::entity>> sorted;

	explicit Lookup(std::span<const Group> groups)
	    : bySlot(groups.size())
	{
		std::iota(bySlot.begin(), bySlot.end(), size_t {0});
		std::ranges::stable_sort(bySlot, {}, [groups](size_t index) { return groups[index].slot; });
		sorted.reserve(groups.size());
		for (const auto& group : groups)
		{
			auto& copy = sorted.emplace_back(group.things.begin(), group.things.end());
			std::ranges::sort(copy);
		}
	}

	[[nodiscard]] bool Has(size_t group, entt::entity thing) const { return std::ranges::binary_search(sorted[group], thing); }
};

} // namespace

std::vector<Visit> openblack::ecs::local_draw_walk::Order(std::span<const entt::entity> list,
                                                          std::span<const entt::entity> tracks, std::span<const Group> groups,
                                                          bool listDecides, const std::function<bool(entt::entity)>& decides)
{
	std::vector<Visit> order;
	const Lookup lookup(groups);
	if (!listDecides)
	{
		for (const auto group : lookup.bySlot)
		{
			for (const auto thing : groups[group].things)
			{
				order.push_back({.group = group, .thing = thing, .part = Part::Elsewhere});
			}
		}
		return order;
	}
	const auto visitAll = [&](std::span<const entt::entity> things, Part part) {
		for (const auto thing : things)
		{
			for (const auto group : lookup.bySlot)
			{
				if (lookup.Has(group, thing))
				{
					order.push_back({.group = group, .thing = thing, .part = part});
				}
			}
		}
	};
	visitAll(list, Part::List);
	visitAll(tracks, Part::Track);
	std::vector<entt::entity> onTracks(tracks.begin(), tracks.end());
	std::ranges::sort(onTracks);
	for (const auto group : lookup.bySlot)
	{
		if (!groups[group].elsewhere)
		{
			continue;
		}
		for (const auto thing : groups[group].things)
		{
			if (!std::ranges::binary_search(onTracks, thing) && !decides(thing))
			{
				order.push_back({.group = group, .thing = thing, .part = Part::Elsewhere});
			}
		}
	}
	return order;
}

std::vector<entt::entity> openblack::ecs::local_draw_walk::LeftOut(std::span<const entt::entity> things,
                                                                   std::span<const Visit> order, size_t group)
{
	std::vector<entt::entity> visited;
	for (const auto& visit : order)
	{
		if (visit.group == group)
		{
			visited.push_back(visit.thing);
		}
	}
	std::ranges::sort(visited);
	std::vector<entt::entity> left;
	std::ranges::copy_if(things, std::back_inserter(left),
	                     [&visited](entt::entity thing) { return !std::ranges::binary_search(visited, thing); });
	return left;
}

std::vector<entt::entity> openblack::ecs::local_draw_walk::TrackThings(const Registry& registry)
{
	std::vector<std::pair<uint32_t, entt::entity>> placed;
	const auto walks = registry.Underlying().view<const components::WalkPath>();
	for (const auto thing : walks)
	{
		const auto& walk = walks.get<const components::WalkPath>(thing);
		if (!walk.living)
		{
			placed.emplace_back(walk.listPlace, thing);
		}
	}
	// The end of a walk removes a thing from the list, and the other things keep their order. Thus the order comes from
	// the places, not from the store of the walks.
	std::ranges::stable_sort(placed, std::ranges::greater {}, &std::pair<uint32_t, entt::entity>::first);
	std::vector<entt::entity> things;
	things.reserve(placed.size());
	std::ranges::transform(placed, std::back_inserter(things), &std::pair<uint32_t, entt::entity>::second);
	return things;
}

uint32_t openblack::ecs::local_draw_walk::TrackListPlace(const Registry& registry, entt::entity thing)
{
	uint32_t highest = 0;
	const auto walks = registry.Underlying().view<const components::WalkPath>();
	for (const auto walker : walks)
	{
		const auto& walk = walks.get<const components::WalkPath>(walker);
		if (walk.living)
		{
			continue;
		}
		if (walker == thing)
		{
			return walk.listPlace;
		}
		highest = std::max(highest, walk.listPlace);
	}
	return highest + 1;
}

void Walk::Add(Slot slot, std::vector<entt::entity> things, Step step, Done done, bool elsewhere)
{
	_steps.push_back(
	    {.slot = slot, .things = std::move(things), .step = std::move(step), .done = std::move(done), .elsewhere = elsewhere});
}

void Walk::Run(std::span<const entt::entity> list, std::span<const entt::entity> tracks, bool listDecides,
               const std::function<bool(entt::entity)>& decides)
{
	std::vector<Group> groups;
	groups.reserve(_steps.size());
	for (const auto& added : _steps)
	{
		groups.push_back({.slot = added.slot, .things = added.things, .elsewhere = added.elsewhere});
	}
	const auto order = Order(list, tracks, groups, listDecides, decides);
	for (const auto& visit : order)
	{
		_steps[visit.group].step(visit.thing, visit.part);
	}
	for (size_t group = 0; group < _steps.size(); ++group)
	{
		if (_steps[group].done)
		{
			_steps[group].done(LeftOut(_steps[group].things, order, group));
		}
	}
}

void Walk::Clear()
{
	_steps.clear();
}

float openblack::ecs::local_draw_walk::SortKey(glm::vec3 point, glm::vec3 camera)
{
	const float dx = point.x - camera.x;
	const float dy = point.y - camera.y;
	const float dz = point.z - camera.z;
	const float xy = (dx * dx) + (dy * dy);
	return xy + (dz * dz);
}

void SortedPass::Add(float key, Step step)
{
	// The new step goes before the first step whose key is smaller than its key. When no key is smaller, it goes to the
	// end. Each compare with a key that is not a number fails, so the new step goes before the first such step.
	const auto place = std::ranges::find_if(_steps, [key](const Added& added) {
		// The compare must stay negated, because a key that is not a number makes it true
		return !(added.key >= key); // NOLINT(readability-simplify-boolean-expr): keys that are not numbers
	});
	_steps.insert(place, {.key = key, .step = std::move(step)});
}

void SortedPass::Run()
{
	// A step can add no step to this frame's pass, so the steps move out first
	auto steps = std::move(_steps);
	_steps.clear();
	for (const auto& added : steps)
	{
		added.step();
	}
}
