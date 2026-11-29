/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FinishedBuildings.h"

#include <algorithm>
#include <utility>

#include "ECS/Registry.h"

namespace openblack::ecs
{
namespace
{
/// The notes that the registry keeps for the reader
struct FinishedBuildingsNotes
{
	/// The things whose building ended, with repeats, in the order of the notes
	std::vector<entt::entity> things;
	/// More buildings ended than the registry keeps
	bool tooMany {false};
};
} // namespace

void finished_buildings::Note(Registry& registry, entt::entity building)
{
	auto* notes = registry.Underlying().ctx().find<FinishedBuildingsNotes>();
	if (notes == nullptr || notes->tooMany)
	{
		return;
	}
	if (notes->things.size() >= k_MostKept)
	{
		notes->tooMany = true;
		notes->things = {};
		return;
	}
	notes->things.push_back(building);
}

std::optional<std::vector<entt::entity>> finished_buildings::Take(Registry& registry)
{
	auto& context = registry.Underlying().ctx();
	auto* notes = context.find<FinishedBuildingsNotes>();
	if (notes == nullptr)
	{
		// The registry starts to keep the notes now
		context.emplace<FinishedBuildingsNotes>();
		return std::vector<entt::entity> {};
	}
	auto things = std::exchange(notes->things, {});
	if (std::exchange(notes->tooMany, false))
	{
		return std::nullopt;
	}
	std::erase_if(things, [&registry](entt::entity thing) { return !registry.Valid(thing); });
	std::ranges::sort(things);
	const auto [repeatsFirst, repeatsLast] = std::ranges::unique(things);
	things.erase(repeatsFirst, repeatsLast);
	return things;
}

} // namespace openblack::ecs
