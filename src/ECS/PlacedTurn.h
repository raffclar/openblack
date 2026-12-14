/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include "Common/X87Angle.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TurnAngles.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Registry.h"

/// How a placed thing turns and leans. The game keeps the angles of a placed thing and makes its turn from them.
namespace openblack::ecs::placed_turn
{

/// The stores of the components that tell how a thing turns, found one time. The game's thread can add stores to the
/// registry while a side thread reads these stores. The side thread must not look in the registry itself at that time.
using TurnLookups =
    ComponentLookups<components::Transform, components::TurnAngles, components::MobileStatic, components::MobileObject,
                     components::Pot, components::DeadTree, components::Ball, components::OneOffSpellSeed,
                     components::BuildingPiece, components::Reward, components::Vortex, components::TeleportStone>;

/// Whether a thing can lean about x and z as well as turn about the upright axis. These things can lean:
/// - mobile statics, rocks, dead trees, vortexes, teleport stones and the pieces that break off a building
/// - mobile objects, pots, footballs, one-shot miracle globes and reward chests
/// All other things stand upright. Their angles about x and z are always 0.
/// The source is the registry or the TurnLookups found from it.
template <typename Source>
[[nodiscard]] bool CanLean(const Source& source, entt::entity entity)
{
	return source.template AnyOf<components::MobileStatic, components::MobileObject, components::Pot, components::DeadTree,
	                             components::Ball, components::OneOffSpellSeed, components::BuildingPiece, components::Reward,
	                             components::Vortex, components::TeleportStone>(entity);
}

/// The angles that a thing keeps from the given angles. A thing that does not lean keeps only the angle about y.
[[nodiscard]] constexpr glm::vec3 KeptAngles(const glm::vec3& angles, bool canLean)
{
	return canLean ? angles : glm::vec3(0.0f, angles.y, 0.0f);
}

/// The game's turn of a thing from its kept angles. A thing that leans turns about z, then x, then y. A thing that does
/// not lean turns only about y.
[[nodiscard]] inline glm::mat3 TurnOf(const glm::vec3& kept, bool canLean)
{
	return canLean ? x87::GameTurnMatrix(kept.x, kept.y, kept.z) : x87::GameUprightTurn(kept.y);
}

/// The game's world axes of a placed thing: the turn from its kept angles with its scale in it. Each product of the
/// scale and the wide cosine or sine rounds to a float one time. The game uses the turn with no scale when the scale is
/// 1 or is not a number.
[[nodiscard]] inline glm::mat3 WorldAxesOf(const glm::vec3& kept, float scale, bool canLean)
{
	const float used = x87::EqualOrUnordered(scale, 1.0f) ? 1.0f : scale;
	return canLean ? x87::GameTurnMatrixScaled(kept.x, kept.y, kept.z, used) : x87::GameUprightTurnScaled(kept.y, used);
}

/// The game's world axes of a thing from the angles that it keeps, when the thing has the turn that these angles made.
/// The result is empty when the thing keeps no angles, or when a different turn replaced the turn of its angles.
[[nodiscard]] inline std::optional<glm::mat3> KeptWorldAxesOf(const components::TurnAngles* kept,
                                                              const components::Transform& transform, bool canLean)
{
	if (kept == nullptr || kept->turn != transform.rotation)
	{
		return std::nullopt;
	}
	return WorldAxesOf(kept->angles, transform.scale.x, canLean);
}

/// The angles and the turn that a thing takes from the axes of its body, each time the physics moves it
struct BodyTurn
{
	glm::vec3 angles {0.0f};
	glm::mat3 turn {1.0f};
};

/// The angles and the turn of a thing from the axes of its body. The game finds the angles of the body's matrix, keeps
/// the angles that the thing can have, and makes the thing's turn again from them. A thing that does not lean keeps
/// only its angle about y, thus it stands upright with the heading of its body.
[[nodiscard]] inline BodyTurn TurnFromBody(const glm::mat3& axes, bool canLean)
{
	const auto kept = KeptAngles(x87::GameTurnMatrixAngles(axes), canLean);
	return {.angles = kept, .turn = TurnOf(kept, canLean)};
}

/// The angles and the turn of a thing that a creature releases from its hand:
/// - The game finds the angles of the turn in the hand, with the scale of the thing in each value.
/// - A thrown thing takes the turn that its kept angles make.
/// - A thing that the creature lets go of keeps the turn that it had in the hand.
[[nodiscard]] inline BodyTurn TurnFromHeld(const glm::mat3& held, float scale, bool canLean, bool thrown)
{
	const auto kept = KeptAngles(x87::GameTurnMatrixAngles(held * scale), canLean);
	return {.angles = kept, .turn = thrown ? TurnOf(kept, canLean) : held};
}

/// The angles of a thing with this turn. The kept angles are correct while the thing has the turn that they made. When
/// a different turn replaces it, the angles come from the turn, as the game finds the angles of a matrix.
[[nodiscard]] inline glm::vec3 AnglesOf(const components::TurnAngles* kept, const glm::mat3& turn, bool canLean)
{
	if (kept != nullptr && kept->turn == turn)
	{
		return kept->angles;
	}
	return KeptAngles(x87::GameTurnMatrixAngles(turn), canLean);
}

/// The angles of a thing, in radians about x, y and z, as the scripts read them. The source is the registry or the
/// TurnLookups found from it.
template <typename Source>
[[nodiscard]] glm::vec3 AnglesOf(const Source& source, entt::entity entity)
{
	const auto* transform = source.template TryGet<const components::Transform>(entity);
	if (transform == nullptr)
	{
		return glm::vec3(0.0f);
	}
	return AnglesOf(source.template TryGet<const components::TurnAngles>(entity), transform->rotation, CanLean(source, entity));
}

/// Keep the angles of a thing that has the turn from these angles now. A thing that does not lean keeps only the angle
/// about y.
inline void KeepAngles(Registry& registry, entt::entity entity, const glm::vec3& angles)
{
	const auto* transform = registry.TryGet<const components::Transform>(entity);
	if (transform == nullptr)
	{
		return;
	}
	const components::TurnAngles value {.angles = KeptAngles(angles, CanLean(registry, entity)), .turn = transform->rotation};
	if (auto* kept = registry.TryGet<components::TurnAngles>(entity); kept != nullptr)
	{
		*kept = value;
		return;
	}
	registry.Assign<components::TurnAngles>(entity, value);
}

/// Turn a thing to the given angles with the game's turn, and keep the angles. A thing that does not lean keeps only the
/// angle about y.
inline void SetAngles(Registry& registry, entt::entity entity, const glm::vec3& angles)
{
	auto* transform = registry.TryGet<components::Transform>(entity);
	if (transform == nullptr)
	{
		return;
	}
	const bool canLean = CanLean(registry, entity);
	const auto kept = KeptAngles(angles, canLean);
	transform->rotation = TurnOf(kept, canLean);
	KeepAngles(registry, entity, kept);
	registry.SetDirty();
}

/// Stand a thing upright after a script puts it at a new place. The game makes the turn again from the angle about y
/// only, thus a thing that leans stands upright. The thing keeps its leans: a pull of the hand starts from them.
inline void StandUprightKeepingLeans(Registry& registry, entt::entity entity)
{
	auto* transform = registry.TryGet<components::Transform>(entity);
	if (transform == nullptr || !CanLean(registry, entity))
	{
		return;
	}
	const auto kept = AnglesOf(registry, entity);
	transform->rotation = x87::GameUprightTurn(kept.y);
	registry.AssignOrReplace<components::TurnAngles>(entity,
	                                                 components::TurnAngles {.angles = kept, .turn = transform->rotation});
	registry.SetDirty();
}

/// The turn that the game uses to find the map cells of a thing. The game finds the cells from the box of the model with
/// the scale and the angle about y only. Thus a thing that leans covers the cells of the same thing upright. A thing
/// that does not lean keeps its turn.
template <typename Source>
[[nodiscard]] glm::mat3 MapCellTurnOf(const Source& source, entt::entity entity)
{
	const auto* transform = source.template TryGet<const components::Transform>(entity);
	if (transform == nullptr)
	{
		return {1.0f};
	}
	if (!CanLean(source, entity))
	{
		return transform->rotation;
	}
	return x87::GameUprightTurn(AnglesOf(source, entity).y);
}

/// The angles of a thing after a turn about the upright axis by `radians`, in the direction of `glm::eulerAngleY`. The
/// game adds the turn to the angle about y and keeps the leans.
[[nodiscard]] constexpr glm::vec3 TurnedAboutUpright(const glm::vec3& angles, float radians)
{
	return {angles.x, angles.y - radians, angles.z};
}

} // namespace openblack::ecs::placed_turn
