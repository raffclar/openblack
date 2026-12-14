/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TownCentreLinks.h"

#include <algorithm>

#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Registry.h"

using namespace openblack::ecs::town_centre_links;
using namespace openblack::ecs::components;

namespace
{
/// Sorts the links by their keys and keeps one link for each key: the first in the walk, or the last in the walk
void KeepOneForEachKey(std::vector<Links::Link>& links, bool keepFirst)
{
	std::ranges::sort(links, [keepFirst](const Links::Link& a, const Links::Link& b) {
		if (a.key != b.key)
		{
			return a.key < b.key;
		}
		return keepFirst ? a.place < b.place : a.place > b.place;
	});
	const auto repeated = std::ranges::unique(links, {}, &Links::Link::key);
	links.erase(repeated.begin(), repeated.end());
}

entt::entity Find(const std::vector<Links::Link>& links, uint32_t key)
{
	const auto found = std::ranges::lower_bound(links, key, {}, &Links::Link::key);
	return found != links.end() && found->key == key ? found->linked : entt::entity {entt::null};
}
} // namespace

Links Links::Of(const Registry& registry)
{
	Links links;
	links.Refresh(registry);
	return links;
}

void Links::Refresh(const Registry& registry)
{
	_totems.clear();
	_towns.clear();
	const auto& underlying = registry.Underlying();
	const auto addTotem = [this](entt::entity totem, const VillageTotem& standing) {
		_totems.push_back(
		    {.key = entt::to_integral(standing.townCentre), .place = static_cast<uint32_t>(_totems.size()), .linked = totem});
	};
	const auto addTown = [this](entt::entity entity, const Town& town) {
		_towns.push_back({.key = town.id, .place = static_cast<uint32_t>(_towns.size()), .linked = entity});
	};
	// The totems: the walk keeps the first totem of each centre. When the store of the totems leads, the walk tests the
	// centre before it looks for the transform.
	const auto* totems = underlying.storage<VillageTotem>();
	const auto* transforms = underlying.storage<Transform>();
	if (totems != nullptr && transforms != nullptr && !(transforms->size() < totems->size()))
	{
		for (const auto [totem, standing] : underlying.view<const VillageTotem>().each())
		{
			if (transforms->contains(totem))
			{
				addTotem(totem, standing);
			}
		}
	}
	else
	{
		registry.Each<const VillageTotem, const Transform>(
		    [&addTotem](entt::entity totem, const VillageTotem& standing, const Transform& /*plinth*/) {
			    addTotem(totem, standing);
		    });
	}
	KeepOneForEachKey(_totems, true);
	// The towns: the walk keeps the last town of each number
	const auto* towns = underlying.storage<Town>();
	const auto* impressions = underlying.storage<TownImpression>();
	if (towns != nullptr && impressions != nullptr && !(impressions->size() < towns->size()))
	{
		for (const auto [entity, town] : underlying.view<const Town>().each())
		{
			if (impressions->contains(entity))
			{
				addTown(entity, town);
			}
		}
	}
	else
	{
		registry.Each<const Town, const TownImpression>(
		    [&addTown](entt::entity entity, const Town& town, const TownImpression& /*impression*/) { addTown(entity, town); });
	}
	KeepOneForEachKey(_towns, false);
}

entt::entity Links::TotemOf(entt::entity centre) const
{
	return Find(_totems, entt::to_integral(centre));
}

entt::entity Links::TownOf(uint32_t townId) const
{
	return Find(_towns, townId);
}
