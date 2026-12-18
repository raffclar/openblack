/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureBuildHelp.h"

using namespace openblack;
using namespace openblack::creature_build_help;
using creature_mind::Gaze;
using creature_mind::Movement;
using creature_mind::Step;

std::optional<std::vector<Step>> creature_build_help::HelpBuildHouse(Agenda agenda, uint32_t building)
{
	switch (agenda)
	{
	case Agenda::None:
		return std::nullopt;
	case Agenda::FaceThenBuild:
		return std::vector<Step> {
		    {.kind = Step::Kind::Move,
		     .seconds = k_FaceBuildingSeconds,
		     .movement = {.kind = Movement::Kind::TurnToFaceObject, .object = building},
		     .gaze = Gaze {.object = building}},
		    {.kind = Step::Kind::Static,
		     .seconds = k_CastUpSeconds,
		     .animation = k_CastUpStatic,
		     .sequence = {k_CastUpStatic - 1, k_CastUpStatic, k_CastUpStatic + 1}},
		    {.kind = Step::Kind::Build, .object = building},
		};
	}
	return std::nullopt;
}

float creature_build_help::ShareOfWood(uint32_t wood, float woodValue)
{
	if (wood == 0 || !(woodValue > 0.0f))
	{
		return 0.0f;
	}
	return static_cast<float>(wood) / woodValue;
}
