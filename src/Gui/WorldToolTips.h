/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>
#include <vector>

#include <entt/entity/entity.hpp>

#include "Gui/ToolTips.h"
#include "Gui/WorldToolTipRules.h"

namespace openblack::gui::world_tooltip
{

/// A tooltip the hand submits for what it is over
struct Submission
{
	Numbered numbers;
	ToolTipAction action {ToolTipAction::None};
	/// It shows at once, over any other
	bool force {false};
	/// It has no number to write into its words: a tooltip of words only
	bool wordsOnly {false};
	/// It shows the words of this other tooltip in place of its own
	std::optional<uint32_t> otherWords {std::nullopt};
};

/// The names that the standing buildings show in the game that the program plays
[[nodiscard]] BuildingNames NamesOfBuildings();

/// What the hand shows over a thing of the world, in the order the game submits them: a temple's health, a village
/// centre's belief and population (over the centre or its totem), the way into the player's own temple, a village
/// store's food and wood, the prayer power that a worship site's altar stores, a pile's amount. The last four only while
/// the hand is in the player's influence (see NeedsInfluence). Nothing for anything else.
[[nodiscard]] std::vector<Submission> Over(entt::entity object, bool handInInfluence);

} // namespace openblack::gui::world_tooltip
