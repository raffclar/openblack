/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureSelfFast.h"

#include <cmath>

#include <algorithm>

#include "Common/GUtilsDistance.h"
#include "Creature/CreatureSubStates.h"

using openblack::creature_mind::Step;
using openblack::creature_sub_states::SubState;

bool openblack::creature_self_fast::SeenEnough(float seen, float needed)
{
	return seen >= std::max(needed - 1.0f, 1.0f);
}

bool openblack::creature_self_fast::MayCast(const Gate& gate)
{
	if (!gate.tykeOrOwned)
	{
		return false;
	}
	// The turns go by as whole numbers with no sign, as the game counts them
	if (gate.lastCast != 0 && gate.turnNow - gate.lastCast <= TurnsBetweenCasts(gate.turnMilliseconds))
	{
		return false;
	}
	return gate.knowsFast && gate.holdsNothing && !gate.scriptControlled && SeenEnough(gate.seen, gate.needed) && gate.canPay;
}

namespace
{
/// The distance of a walk from the creature, or none for a step that is not one of the two sorts of walk
std::optional<float> WalkDistance(const Step& step, const openblack::creature_self_fast::Places& places)
{
	using openblack::creature_mind::Movement;
	if (step.kind != Step::Kind::Move)
	{
		return std::nullopt;
	}
	switch (openblack::creature_mind::SubStateOf(step))
	{
	case SubState::MoveToPos:
	{
		if (step.movement.object.has_value())
		{
			return std::nullopt;
		}
		const glm::vec2 from {places.creature.x, places.creature.z};
		const glm::vec2 point = step.movement.kind == Movement::Kind::Nearby ? from + step.movement.point : step.movement.point;
		const float height = places.landHeight ? places.landHeight(point) : 0.0f;
		const glm::vec3 to {point.x, height, point.y};
		const glm::vec3 apart = to - places.creature;
		return std::sqrt(apart.x * apart.x + apart.y * apart.y + apart.z * apart.z);
	}
	case SubState::GoNearObject:
	{
		if (!step.movement.object.has_value() || !places.objectPlace)
		{
			return std::nullopt;
		}
		const auto place = places.objectPlace(*step.movement.object);
		if (!place.has_value())
		{
			return std::nullopt;
		}
		return openblack::gutils::GetDistanceInMetres(*place, glm::vec2 {places.creature.x, places.creature.z});
	}
	default:
		return std::nullopt;
	}
}
} // namespace

std::optional<size_t> openblack::creature_self_fast::FirstLongWalk(std::span<const Step> agenda, const Places& places)
{
	for (size_t i = 0; i < agenda.size(); ++i)
	{
		const auto distance = WalkDistance(agenda[i], places);
		if (distance.has_value() && *distance > k_LongWalk)
		{
			return i;
		}
	}
	return std::nullopt;
}

void openblack::creature_self_fast::CastBefore(std::vector<Step>& agenda, size_t walk, Step cast)
{
	if (walk > agenda.size())
	{
		return;
	}
	const size_t main = creature_mind::MainStep(agenda);
	const bool marked =
	    std::ranges::any_of(agenda, [](const Step& step) { return step.main || step.kind == Step::Kind::Cast; });
	cast.main = false;
	agenda.insert(agenda.begin() + static_cast<std::ptrdiff_t>(walk), std::move(cast));
	// An agenda with no main step has its last step as the main step. Mark that step, so that the cast does not take its
	// place.
	if (!marked && main + 1 < agenda.size())
	{
		agenda[main + 1].main = true;
	}
}
