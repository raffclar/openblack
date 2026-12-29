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

#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "Enums.h"
#include "Scenery/AnimatedStaticRules.h"

namespace openblack::ecs::components
{

/// Scenery a script opens and closes: a gate, the gate stone plinth, the piper's cave entrance or the phone box
struct AnimatedStatic
{
	AnimatedStaticInfo type;
	/// The word the scripts last set: open (1) or closed (0). It picks the model the thing collides with and which way
	/// its clip plays.
	int32_t openState {animated_static::k_Closed};
	/// The gate stones laid in a plinth; always empty for anything else
	animated_static::GateStones gateStones {};
};

/// How an animated static is drawn: its place in its clip in milliseconds, and its bones posed from it. With no bones it
/// is drawn in the pose its model rests in.
struct AnimatedStaticPose
{
	uint32_t place {0};
	/// Where its clip comes to rest when open, in the same milliseconds
	uint32_t restingPlace {0};
	/// It is in the land's draw list as it was last made, and was on screen when last drawn with the whole list; only then
	/// does its clip play on, as the game advances it only as it is drawn
	bool inDrawList {false};
	bool onScreen {false};
	std::vector<glm::mat4> bones;
	/// The models of the gate stones drawn on a plinth this frame, things of the drawn registry
	std::vector<entt::entity> stones;
	/// In Creature Isle, the arm of the ballista plays the pull-back clip in place of the shoot clip
	bool armPullsBack {false};
	/// In Creature Isle, the pivot and the arm of the ballista, things of the drawn registry. These and the stones are of
	/// one run of the game on one computer, so a load of a world forgets them, and the next frame makes the things again.
	entt::entity pivot {entt::null};
	entt::entity arm {entt::null};
};

/// In Creature Isle, the aim of the pivot and the arm of the ballista, in radians. The scripts set it through the turn
/// and the lean of the ballista, and the ballista itself does not turn. The pivot and the arm turn by the yaw. The arm
/// also tips by the pitch. Both start at 0.
struct AimedArm
{
	float yaw {0.0f};
	float pitch {0.0f};
};

/// In Creature Isle, the pivot or the arm of a ballista, a thing of the drawn registry. It takes the land's light of the
/// point where the pivot stands.
struct BallistaPart
{
	enum class Role : uint8_t
	{
		Pivot,
		Arm,
	};
	entt::entity ballista {entt::null};
	Role role {Role::Pivot};
	glm::vec3 lightFrom {0.0f};
};

/// A gate stone drawn on a plinth: one of the models of the stones laid in it, placed each frame, found by the cursor as
/// the plinth itself while it stands closed. It is a thing of the drawn registry, and `plinth` is a thing of the land.
struct PlinthStone
{
	entt::entity plinth {entt::null};
	bool pickable {false};
};

/// A lantern that the Norse gate holds up. The gate draws it with the land's light of the point where the gate stands,
/// and only while the gate shows on screen. The cursor does not find it.
struct GateLantern
{
	entt::entity gate {entt::null};
};

} // namespace openblack::ecs::components
