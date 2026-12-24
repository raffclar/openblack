/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TykeRelease.h"

#include <utility>
#include <vector>

#include <entt/core/type_info.hpp>

#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"

using namespace openblack::ecs;
using namespace openblack::ecs::components;

void tyke_release::ReleaseTykesOf(Registry& registry, entt::entity master)
{
	auto& underlying = registry.Underlying();
	auto* links = underlying.storage(entt::type_hash<TykeMaster>::value());
	if (links == nullptr || links->empty())
	{
		return;
	}
	auto& linkStore = static_cast<entt::storage_for_t<TykeMaster>&>(*links);
	std::vector<std::pair<entt::entity, bool>> tykes;
	for (const auto [tyke, link] : linkStore.each())
	{
		if (link.master == master && tyke != master)
		{
			tykes.emplace_back(tyke, link.follow);
		}
	}
	auto* marks = underlying.storage(entt::type_hash<Tyke>::value());
	auto* records = underlying.storage(entt::type_hash<TykeLinkRecord>::value());
	for (const auto& [tyke, follow] : tykes)
	{
		linkStore.remove(tyke);
		if (marks != nullptr)
		{
			marks->remove(tyke);
		}
		if (records != nullptr && records->contains(tyke))
		{
			auto& record = static_cast<entt::storage_for_t<TykeLinkRecord>&>(*records).get(tyke);
			record.masterPlace = -1;
			record.follow = follow;
		}
	}
}
