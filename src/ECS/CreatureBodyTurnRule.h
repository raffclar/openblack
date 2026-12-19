/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Creature/CreaturePhysiology.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "Locator.h"

namespace openblack::ecs
{

/// Whether the bodies of the creatures have their turn now. The edition selects the rule for the cut scenes of the
/// scripts. A program with no edition service plays the base game.
[[nodiscard]] inline bool CreatureBodiesTurn()
{
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	bool scriptWideScreen = false;
	if (Locator::cinematicDirectorSystem::has_value())
	{
		const auto& director = Locator::cinematicDirectorSystem::value();
		scriptWideScreen = director.IsWideScreenOn() && director.GetWideScreenOwner() != 0;
	}
	return creature_physiology::BodyTurns(creature_physiology::CutSceneStopsBody(edition), scriptWideScreen);
}

} // namespace openblack::ecs
