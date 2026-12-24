/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <bit>
#include <optional>
#include <span>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/AllMeshes.h"
#include "Enums.h"

// The animated scenery the land scripts place: the Norse gate of the creatures' glade, the gate stone plinth beside it,
// the piper's cave entrance and the phone box. A script opens or closes one; while it is drawn its model plays its clip
// on towards a resting place near the clip's end when open, and back to the start when closed. The plinth takes the
// three gate stones, stacked on its top, and sinks them as it opens. Pure functions, tested on their own.

namespace openblack::animated_static
{

/// The script's word for an open thing; anything else counts as closed for the clip, though only 0 is truly closed
constexpr int32_t k_Open = 1;
constexpr int32_t k_Closed = 0;
/// How many gate stones a plinth holds
constexpr size_t k_GateStoneSlots = 3;

/// The models of the gate stones laid in a plinth, in the order they were laid, each slot empty until filled
using GateStones = std::array<std::optional<MeshId>, k_GateStoneSlots>;

/// Where an open thing's clip comes to rest: two keyframes short of its last, in the clip's milliseconds
[[nodiscard]] uint32_t OpenRestingPlace(uint32_t playTime, size_t frameCount);

/// The clip's place after a frame of so many milliseconds of the game's clock: open, it plays on to its resting place
/// and stays there; otherwise it plays back to the start and stays there
[[nodiscard]] uint32_t StepClip(int32_t openState, uint32_t place, uint32_t elapsed, uint32_t restingPlace);

/// In Creature Isle, the ballista is the row of the animated statics after the rows of the base game. The base game has
/// no such row.
constexpr size_t k_BallistaRow = 16;
/// The models of the arm and of the pivot of the ballista, as numbers of the model pack of Creature Isle. The tower is
/// the model of the row.
constexpr uint32_t k_BallistaArmPackModel = 62;
constexpr uint32_t k_BallistaPivotPackModel = 63;
/// The clips of the arm of the ballista, as numbers of the animation pack of Creature Isle
constexpr int32_t k_BallistaPullBackPackClip = 13;
constexpr int32_t k_BallistaShootPackClip = 14;
/// The pivot stands this far up the tower, in the axes of the tower
constexpr float k_BallistaPivotUp = std::bit_cast<float>(0x4121F3B6u);
/// The arm stands this far up the tower, back from its front and to its side
constexpr float k_BallistaArmUp = std::bit_cast<float>(0x41230A3Du);
constexpr float k_BallistaArmBack = std::bit_cast<float>(0x3D79DB23u);
constexpr float k_BallistaArmSide = std::bit_cast<float>(0x3DAE147Bu);

/// Whether a row of the animated statics is the ballista
[[nodiscard]] constexpr bool IsBallista(size_t row) noexcept
{
	return row == k_BallistaRow;
}

/// The clip of the arm that a script starts when it sets the open state of the ballista: open shoots, anything else
/// pulls the arm back
[[nodiscard]] constexpr int32_t BallistaArmPackClip(int32_t openState) noexcept
{
	return openState == k_Open ? k_BallistaShootPackClip : k_BallistaPullBackPackClip;
}

/// A whole turn, as the game keeps it in a float
constexpr float k_AimWholeTurn = 6.28318548f;

/// The yaw of the aim of the ballista that a turn from a script gives: a whole turn less the turn. A script reads the
/// same turn back.
[[nodiscard]] constexpr float AimYawFromTurn(float radians) noexcept
{
	return k_AimWholeTurn - radians;
}
[[nodiscard]] constexpr float TurnFromAimYaw(float yaw) noexcept
{
	return k_AimWholeTurn - yaw;
}

/// The place of the clip of the arm after a frame. The arm plays its clip on to its resting place whatever the open
/// state of the ballista, and stays there.
[[nodiscard]] uint32_t StepBallistaClip(uint32_t place, uint32_t elapsed, uint32_t restingPlace);

/// Where the pivot and the arm of the ballista stand. The axes are the side, the up and the front of the tower,
/// without its size. The places turn as the tower does, but not with the aim of the ballista.
struct BallistaPlaces
{
	glm::vec3 pivot;
	glm::vec3 arm;
};
[[nodiscard]] BallistaPlaces BallistaPlacesOf(const glm::vec3& tower, const glm::mat3& axes);

/// The axes of the pivot and of the arm of the ballista. Both turn from the axes of the tower by the yaw of the aim. The
/// arm then tips about its side axis by the pitch of the aim. The tower itself does not turn.
struct BallistaAxes
{
	glm::mat3 pivot;
	glm::mat3 arm;
};
[[nodiscard]] BallistaAxes BallistaAxesOf(const glm::mat3& tower, float yaw, float pitch);

/// Whether it is still opening or closing: not resting at the start while closed nor at its resting place while open.
/// A closed thing resting at the open place counts as moving, as does an open one at the start.
[[nodiscard]] bool IsMoving(int32_t openState, uint32_t place, uint32_t restingPlace);

/// A thing dropped from the hand counts as a gate stone when its static kind is the gate stones' shared kind: the ape,
/// cow and tiger stones are, the uncarved rock is not
[[nodiscard]] bool IsGateStoneKind(MobileStaticInfo kind);

/// Lays a stone in the first empty slot; a full plinth takes nothing
[[nodiscard]] bool AddGateStone(GateStones& stones, MeshId stone);

/// What a plinth's stones are worth to the scripts: the ape stone 1, the tiger stone 2 and the cow stone 4, anything
/// else nothing, so 7 is all three
[[nodiscard]] uint32_t GateStoneValue(const GateStones& stones);

/// The model a thing collides with: the gate's open or closed model; the plinth's bare model while open or empty, its
/// one-stone model with a single stone and its two-stone model with more; the cave entrance's and the phone box's own;
/// none for the chess pieces
[[nodiscard]] std::optional<MeshId> CollisionModel(AnimatedStaticInfo type, int32_t openState, const GateStones& stones);

/// The stones drawn on a plinth this frame, each by its slot, lifted above the plinth's origin. While the plinth is
/// moving the stones sink with its clip; while it is closed they stand stacked on its top and the cursor can find
/// them, as the plinth itself. A plinth that is closed and still moving draws both. An open plinth at rest hides them.
struct StoneDraw
{
	size_t slot {0};
	float lift {0.0f};
	bool pickable {false};
};
struct PlinthLook
{
	int32_t openState {k_Closed};
	bool moving {false};
	uint32_t place {0};
	uint32_t playTime {0};
	/// Half the plinth model's height
	float plinthHalfHeight {0.0f};
	/// Half the height of each slot's stone model; none for an empty slot
	std::array<std::optional<float>, k_GateStoneSlots> stoneHalfHeights {};
};
[[nodiscard]] std::vector<StoneDraw> PlinthStoneDraws(const PlinthLook& look);

/// A circle a creature plans its route round
struct RouteCircle
{
	glm::vec2 centre {0.0f};
	float radius {0.0f};
};
/// Each of the gate's circles has this radius
constexpr float k_GateRouteRadius = 2.5f;
/// How many circles stand across the gate, and how many of the middle ones an open gate leaves out
constexpr size_t k_GateRouteCircles = 15;
constexpr size_t k_GateRouteGap = 5;
/// The circles a creature plans its route round for the Norse gate, in place of one circle for the whole of it: fifteen
/// across its width, the first at its middle and the others on alternate sides, a step further out each pair, the step
/// two fifteenths of half the model's width times the gate's size. They lie along the gate's own across direction,
/// sized as the gate is, so a resized gate's row is spread by its size twice. While it stands open and still the middle
/// five are left out, so the way through is clear.
[[nodiscard]] std::vector<RouteCircle> GateRouteCircles(glm::vec2 middle, glm::vec2 across, float halfWidth, float size,
                                                        bool openAndStill);

/// How the gate draws a lantern that it holds up. The lantern shows only on a frame when the gate is in the land's draw
/// list and on screen. The lantern takes the land's light and colour from the point where the gate stands, not from
/// its own point. The offset goes from the lantern to that point, on the land. Snow never shows on the lantern, because
/// the gate does not give it a snow level.
struct LanternLook
{
	bool shown {false};
	glm::vec2 lightOffset {0.0f};
	/// The most snow that can show on the lantern, of 255. The object shader shows no snow below a level of five.
	float snowCap {0.0f};
};
/// A snow cap that shows no snow
constexpr float k_NoSnowCap = 1.0f;
[[nodiscard]] LanternLook GateLanternLook(bool gateInDrawList, bool gateOnScreen, glm::vec2 gate, glm::vec2 lantern);

} // namespace openblack::animated_static
