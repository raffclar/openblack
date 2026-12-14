/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>

#include <entt/entity/entity.hpp>

#include "Physics/DamageMesh.h"

namespace openblack::ecs::components
{

/// A building a rock has broken: its model as loose triangles in the world, drawn in place of its whole model
struct BuildingDamage
{
	physics::damage::Mesh mesh;
	/// The rock that last broke it: struck again by the same rock hard enough, the two pass through each other
	entt::entity lastHitter {entt::null};
	/// The model it is drawn with, made from the broken triangles
	entt::id_type drawMesh {0};
	/// Counts the models made for it, each named apart
	uint32_t version {0};
};

/// How many broken models a building had. Each break of its whole model makes a new broken model. The count stays when
/// the building is whole again.
struct BrokenModels
{
	uint32_t made {0};
};

/// Where a piece that broke off a building takes its snow from, one time, when the frame first sees it
enum class PieceSnow : uint8_t
{
	/// The whole model of the building, as it was when the building broke. A blow gives this to a piece that it strikes
	/// off.
	BuildingModel,
	/// The broken model of the building, as it is now. A piece that falls off the broken model, or off a piece that a
	/// blow strikes off, takes this.
	BrokenModel,
	/// No snow. A piece that falls off a falling piece takes no snow.
	None,
};

/// A piece broken off a building, flying or lying where it fell until its time runs out
struct BuildingPiece
{
	/// Its triangles about its own centre
	physics::damage::Mesh mesh;
	/// The building it came from, none once that is gone or the piece has come to rest
	entt::entity parent {entt::null};
	/// The model of the building it came from, whose skins it is drawn with
	entt::id_type sourceMesh {0};
	/// Game turns before it goes
	uint32_t turnsLeft {0};
	/// The model it is drawn with
	entt::id_type drawMesh {0};
	/// Where it takes its snow from
	PieceSnow snow {PieceSnow::BuildingModel};
};

} // namespace openblack::ecs::components
