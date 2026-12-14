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

#include <chrono>
#include <optional>
#include <span>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/SkeletalAnimation.h"

namespace openblack
{
namespace morph
{
class MorphFile;
} // namespace morph

/// Poses the god hand the way Black & White does it.
///
/// The hand animations live in Data/CTR/hh.hbn, named by Data/hndspec5.txt. Each hand state plays a cycle (a C
/// animation) and leans the hand with the two pose ranges that follow it in the spec (L animations, _lr and _fb).
/// The lean comes from how far a spring-smoothed copy of the cursor trails the real one, so the hand sways as the
/// mouse moves and settles when it stops.
class HandAnimation
{
public:
	/// Cycles of hndspec5.txt, each followed by its _lr and _fb pose ranges
	enum class Cycle : uint8_t
	{
		Wiggle = 0,
		Point = 3,
		HoldAbove = 6,
		HoldSide = 9,
		CanPickUp = 12,
		HoldFingers = 15,
		Stroke = 24,
		Tickle = 27,
		Slap = 33,
		Grip = 42,
		Rotate = 45,
		Pitch = 48,
		Zoom = 51,
		TapHouse = 57,
		Horn = 60,
		Phile = 63,
	};

	/// The hand states that drive the cycles: the normal state while hovering and the camera state while dragging the
	/// camera, which lean the hand opposite ways sideways, the creature state while held to a creature, which does not
	/// lean it at all, and the temple state in the rooms of the temple, which leans as the normal state does. Each state
	/// starts its time through its cycles again when the hand goes into it.
	enum class State : uint8_t
	{
		Normal,
		Camera,
		Creature,
		Temple,
	};

	using Animation = skeletal_animation::Animation;
	using Pose = skeletal_animation::Pose;

	/// boneParents and restMatrices are those of the hand mesh, Hand_Boned_Base2.l3d
	bool Load(const morph::MorphFile& file, const std::vector<uint32_t>& boneParents,
	          const std::vector<glm::mat4>& restMatrices);
	[[nodiscard]] bool IsLoaded() const { return !_skeleton.Empty(); }

	/// Advances the animation by a frame. cursor is the mouse position in window pixels. The fingers' pinch of a leash's
	/// rope (HoldFingers) doesn't play: it is held still at pinchShare of its length.
	void Update(std::chrono::microseconds dt, State state, Cycle cycle, glm::ivec2 cursor, float pinchShare = 0.0f);
	/// A frame of the hand that holds a thing: a still frame of a cycle, without lean. The blend of the drawn hand is not
	/// part of the animation (see hand_blend).
	void UpdateHeld(std::chrono::microseconds dt, Cycle cycle, uint32_t timeMs, glm::ivec2 cursor);
	/// The spring-smoothed copy of the cursor catches it up at once, so no lean is left to build up from
	void SettleCursor(glm::ivec2 cursor);
	/// The hand goes out of its state, for example when it is not drawn. The next Update starts the time of its state
	/// again. A frame of the hand that holds a thing (see UpdateHeld) also takes the hand out of its state.
	void Leave() { _left = true; }
	/// How far the cursor runs ahead of the spring-smoothed copy of it, in pixels: positive when the smoothed copy is to the
	/// right of the cursor, and when the cursor is below it
	[[nodiscard]] glm::vec2 GetCursorLag() const { return _cursorLag; }
	/// The middle of the bones at the ends of the hand's skeleton, the fingertips, in the pose's model space
	[[nodiscard]] glm::vec3 LeafBoneCentre() const;

	/// Model space matrices of the hand's bones, in the form L3DMesh::GetBoneMatrices gives the rest pose
	[[nodiscard]] const std::vector<glm::mat4>& GetBoneMatrices() const { return _boneMatrices; }
	[[nodiscard]] const Animation* GetAnimation(size_t specIndex) const;

	/// The hand is scaled so its rest pose bones span 3.2 units from top to bottom, growing past 150 units from the
	/// camera so that it stays about as large on screen
	[[nodiscard]] static float SizeAtDistance(float distanceFromCamera);
	/// The scale of the hand mesh for a distance from the camera
	[[nodiscard]] float ScaleAtDistance(float distanceFromCamera) const;
	/// The scale of the hand mesh for a hand size: the standard height divided by the rest height first, then times the
	/// size, as the game multiplies them. The hand's own size factor, which the game keeps at one, changes nothing.
	[[nodiscard]] static float DrawnScale(float restHeight, float size);
	[[nodiscard]] float DrawnScale(float size) const { return DrawnScale(_restHeight, size); }
	/// Returns the height that sets the size of the hand. This is the distance from the lowest to the highest rest
	/// bone. The origin of the hand counts as a bone.
	[[nodiscard]] static float RestHeight(std::span<const glm::mat4> restMatrices);

	// Debug introspection
	[[nodiscard]] State GetState() const { return _state; }
	[[nodiscard]] Cycle GetCycle() const { return _cycle; }
	/// The time through the cycle of the state, in whole milliseconds
	[[nodiscard]] uint32_t GetCycleTimeMs() const;
	[[nodiscard]] glm::vec2 GetLean() const { return _lean; }

	/// What leans the hand in a frame
	struct Lean
	{
		/// The clamped cursor lag in pixels, positive to the right and down
		glm::vec2 lag;
		/// The height of the spring-smoothed cursor in window pixels, from the top of the window
		float smoothedHeight;
	};
	/// The two lean pose ranges that a lean applies
	struct LeanLayers
	{
		bool sideways;
		bool forward;
	};
	/// The sideways pose range applies when the sideways lag is not almost 0. The forward pose range applies when the
	/// height of the smoothed cursor is not almost 0, thus not when the smoothed cursor is at the top row of the window.
	[[nodiscard]] static LeanLayers LeanLayersFor(const Lean& lean);

	/// The spring-smoothed copy of the cursor and its speed, in window pixels
	struct CursorSpring
	{
		glm::vec2 position;
		glm::vec2 velocity;
	};
	/// One step of the spring that pulls the smoothed cursor to the cursor. The smoothed cursor moves with its speed and
	/// stays 80 pixels or less from the cursor. Then the spring adds to the speed, and the damping removes a part of it.
	[[nodiscard]] static CursorSpring StepSpring(CursorSpring spring, float seconds, glm::vec2 mouse);

	/// The local poses of the bones for a cycle at a time and lean, without cross-fading
	[[nodiscard]] std::vector<Pose> EvaluatePoses(Cycle cycle, uint32_t timeMs, std::optional<Lean> lean) const;

private:
	void ApplyCycle(const Animation& animation, uint32_t timeMs, std::vector<Pose>& poses) const;
	void ApplyLean(const Animation& animation, uint32_t timeMs, std::vector<Pose>& poses) const;
	void ComposeBoneMatrices(const std::vector<Pose>& poses);
	/// The spring-smoothed cursor follows the cursor for some seconds
	void StepCursorSpring(float seconds, glm::vec2 mouse);

	std::vector<std::optional<Animation>> _animations;
	skeletal_animation::Skeleton _skeleton;
	std::vector<glm::mat4> _boneMatrices;
	/// Height of the rest pose's bones in mesh units, as the game measures it when posing the hand
	float _restHeight {1.0f};

	State _state {State::Normal};
	Cycle _cycle {Cycle::Wiggle};
	/// The time through the cycles. It starts again whenever the hand goes into a state.
	std::chrono::microseconds _cycleTime {};
	/// The hand went out of its state after the last Update
	bool _left {false};

	bool _springStarted {false};
	glm::vec2 _smoothedCursor {0.0f, 0.0f};
	glm::vec2 _smoothedVelocity {0.0f, 0.0f};
	glm::vec2 _lean {0.0f, 0.0f};
	glm::vec2 _cursorLag {0.0f, 0.0f};
};

} // namespace openblack
