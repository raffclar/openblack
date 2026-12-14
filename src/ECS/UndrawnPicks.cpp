/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "UndrawnPicks.h"

#include <algorithm>
#include <numeric>

namespace openblack::ecs::undrawn_picks
{

void TestOrder(std::span<const entt::entity> drawn, std::span<const Shape> shapes, std::vector<Turn>& order)
{
	order.clear();
	order.reserve(drawn.size() + shapes.size());
	// The shapes sorted by the drawn thing that they go with. The shapes of one thing keep their order.
	std::vector<std::size_t> byDrawn(shapes.size());
	std::iota(byDrawn.begin(), byDrawn.end(), std::size_t {0});
	const auto drawnWith = [&shapes](std::size_t shape) { return shapes[shape].drawnWith; };
	std::ranges::stable_sort(byDrawn, {}, drawnWith);
	for (std::size_t i = 0; i < drawn.size(); ++i)
	{
		if (!byDrawn.empty())
		{
			for (const auto shape : std::ranges::equal_range(byDrawn, drawn[i], {}, drawnWith))
			{
				order.push_back({.drawnIndex = i, .undrawn = shapes[shape].entity});
			}
		}
		order.push_back({.drawnIndex = i, .undrawn = std::nullopt});
	}
}

} // namespace openblack::ecs::undrawn_picks
