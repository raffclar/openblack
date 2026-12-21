/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Dice.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <numbers>

#include "ECS/Components/Physics.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"

using namespace openblack::ecs::components;

namespace openblack::ecs::dice
{
namespace
{
constexpr float k_HalfTurn = std::numbers::pi_v<float>;
constexpr float k_FullTurn = 2.0f * k_HalfTurn;
constexpr float k_QuarterTurn = 0.5f * k_HalfTurn;
constexpr float k_ThreeQuarterTurns = 1.5f * k_HalfTurn;
/// An angle this near to a quarter of a turn, in radians, lies on a face
constexpr float k_NearQuarter = 0.8f;
constexpr size_t k_Quarters = 4;
/// The faces by the quarter about x, then the quarter about z
constexpr std::array<int32_t, k_Quarters * k_Quarters> k_Faces {1, 5, 6, 2, 4, 4, 4, 4, 6, 2, 1, 5, 3, 3, 3, 3};

/// The same angle from 0 to a full turn
float FromZero(float angle)
{
	return angle < 0.0f ? angle + k_FullTurn : angle;
}
} // namespace

std::optional<uint32_t> QuarterOf(float angle)
{
	const bool negative = angle < 0.0f;
	const float size = std::abs(angle);
	if (size < k_NearQuarter)
	{
		return 0;
	}
	const auto isNear = [low = size - k_NearQuarter, high = size + k_NearQuarter](float quarter) {
		return low < quarter && quarter < high;
	};
	if (isNear(k_QuarterTurn))
	{
		return negative ? 3 : 1;
	}
	if (isNear(k_HalfTurn))
	{
		return 2;
	}
	if (isNear(k_ThreeQuarterTurns))
	{
		return negative ? 1 : 3;
	}
	return std::nullopt;
}

int32_t FaceAt(float xAngle, float zAngle)
{
	const auto x = QuarterOf(xAngle);
	const auto z = QuarterOf(zAngle);
	return x.has_value() && z.has_value() ? k_Faces.at(*x * k_Quarters + *z) : k_NoFace;
}

glm::vec2 AnglesOf(int32_t face)
{
	const auto index = static_cast<size_t>(std::distance(k_Faces.begin(), std::ranges::find(k_Faces, face)));
	if (index == k_Faces.size())
	{
		return glm::vec2(0.0f);
	}
	const size_t xQuarter = index / k_Quarters;
	const size_t zQuarter = index % k_Quarters;
	return {static_cast<float>(xQuarter) * k_QuarterTurn, static_cast<float>(zQuarter) * k_QuarterTurn};
}

void CountHalfTurns(Die& die, float xAngle, float zAngle)
{
	const float x = FromZero(xAngle);
	const float z = FromZero(zAngle);
	if (die.lastXAngle <= k_HalfTurn && x > k_HalfTurn)
	{
		++die.xHalfTurns;
	}
	if (die.lastZAngle <= k_HalfTurn && z > k_HalfTurn)
	{
		++die.zHalfTurns;
	}
	die.lastXAngle = x;
	die.lastZAngle = z;
}

bool IsRolled(const Die& die)
{
	return !die.rollCheck || (die.xHalfTurns > 0 && die.zHalfTurns > 0 && die.xHalfTurns + die.zHalfTurns >= k_RollHalfTurns);
}

void ProcessTurn(Registry& registry, systems::DynamicsSystemInterface& dynamics)
{
	registry.Each<Die, const InPhysics>([&registry, &dynamics](entt::entity entity, Die& die) {
		// Only the hand of a player makes a roll. A die that a creature or a script lets go does not count.
		if (const auto* body = dynamics.Find(entity); body != nullptr && body->Has(PhysicsEntry::k_FromHand))
		{
			const auto angles = placed_turn::AnglesOf(registry, entity);
			CountHalfTurns(die, angles.x, angles.z);
		}
	});
}

int32_t FaceOf(const Registry& registry, entt::entity die)
{
	const auto* state = registry.TryGet<const Die>(die);
	if (state == nullptr || registry.AllOf<InPhysics>(die) || !IsRolled(*state))
	{
		return k_NoFace;
	}
	const auto angles = placed_turn::AnglesOf(registry, die);
	return FaceAt(angles.x, angles.z);
}

void ShowFace(Registry& registry, systems::DynamicsSystemInterface& dynamics, entt::entity die, int32_t face)
{
	const auto turned = AnglesOf(face);
	placed_turn::SetAngles(registry, die, {turned.x, placed_turn::AnglesOf(registry, die).y, turned.y});
	if (const auto started = dynamics.InitialisePhysics(die, {}); started.entry != nullptr)
	{
		dynamics.SettleOnLand(*started.entry, false, false);
		dynamics.RaiseClearOfWhatIsUnder(*started.entry);
	}
	if (auto* state = registry.TryGet<Die>(die); state != nullptr)
	{
		state->xHalfTurns = k_RollHalfTurns;
		state->zHalfTurns = k_RollHalfTurns;
	}
}

void StartRoll(Registry& registry, entt::entity thing)
{
	if (auto* die = registry.TryGet<Die>(thing); die != nullptr)
	{
		die->xHalfTurns = 0;
		die->zHalfTurns = 0;
	}
}

} // namespace openblack::ecs::dice
