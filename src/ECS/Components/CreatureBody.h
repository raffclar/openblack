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

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "3D/SkeletalAnimation.h"
#include "Common/Zoomer.h"
#include "Creature/CreatureEyes.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreatureSway.h"
#include "ECS/Components/Transform.h"

namespace openblack::ecs::components
{

/// How a creature's body is drawn: its base mesh pulled towards its evil or good, thin or fat and weak or strong
/// meshes, as the creature has become
struct CreatureMorph
{
	/// The fatness the body shows, which follows the creature's own a little each turn
	float shownFatness {0.5f};
	/// How far along each axis the body is drawn
	creature_morph::Morph drawn {};
	/// How far the vertices of the body are pulled towards the mesh of each axis. Each refresh of the vertices takes
	/// all three targets, also the targets of the axes that do not move. Thus these values can differ from the drawn
	/// axes by a small amount.
	creature_morph::Morph vertices {};
	/// The weak to strong look the body shows, -1 to 1. The body takes the look of the strength at the end of each game
	/// turn that the hand does not hold the creature. A change of the strength by an amount (a spell, a script, carrying,
	/// an action) also gives the look at once. A creature that a script makes from another takes the look of the other
	/// until its first turn. Without it, the body shows its strength.
	std::optional<float> strengthLook {};
	/// The evil to good look the body shows, -1 to 1. The body takes the look of the alignment at the end of each game
	/// turn that the hand does not hold the creature. The alignment moves after this, so the look shows the alignment of
	/// the turn before. The evil tests of the fights read this look. Without it, the body shows its alignment.
	std::optional<float> alignmentLook {};
	/// The evil to good target that the skin and the hair got at their last paint, -1 to 1. The skin blends towards the
	/// evil or good skin by this value, and the hair takes its look and its angles from it. A new alignment paints them.
	/// These also paint them: a heal step, a mind file, the end of a drag in the tattoo editor and the exit from the
	/// temple. Thus the value can differ from the drawn evil to good axis by a small amount.
	float paintedAlignment {0.0f};
	/// Goes up each time the animations and rest pose have to follow the body anew
	uint32_t revision {0};
};

/// How a creature's body is posed. The animations follow the body's evil to good and thin to fat axes, built again
/// when they change.
struct CreatureAnimation
{
	/// What the body plays: standing and breathing, an action, or sitting
	creature_layers::BodyAction body {};
	/// The body got to the moment of its action since the last game turn: the middle of an action played once, the
	/// start of a kiss, or a blow that hits. The pictures for the creature's web page wait for this moment.
	bool actionMoment {false};
	/// Animations played together, each by its weight, in place of the body's own when there are any (as walking
	/// blends into running)
	struct Slot
	{
		size_t animation;
		float timeMs;
		float weight;
		bool mirrored;
		/// A turn's or step's pair: the animation blended keyframe by keyframe towards this one by blendWeight
		std::optional<size_t> blendedWith {};
		float blendWeight {0.0f};
	};
	std::vector<Slot> slots;
	/// The face's expression and a gesture such as a nod, played on top of the body
	creature_layers::FaceLayer face {};
	creature_layers::GestureLayer gesture {};
	/// The upper and lower body swaying from things thrown at it and the leash dragging it, drawn leaning on top
	creature_sway::Sway sway {};
	/// Where the head turns to look, if anywhere, and how far it is turned right to left and down to up
	std::optional<glm::vec3> lookAt;
	creature_layers::LookAxis yaw {};
	creature_layers::LookAxis pitch {};

	/// How fast the body plays its animations and breathes, 1 as it should and 0 frozen still
	float playbackScale {1.0f};
	/// A script set real time: the body plays its animations at the usual speed, not at the rate of its size, and each
	/// static action and cast pose starts on the right side
	bool realTime {false};
	/// How far through a breath the creature is, 0 to 1, and the seconds a breath takes now
	float breathPhase {0.0f};
	float breathPeriod {0.0f};
	/// The seconds a breath moves towards each frame. Each game turn sets it and the period to the resting period. A walk
	/// that starts sets a shorter one, and a stop sets the resting period again.
	float breathTarget {0.0f};

	/// The CreatureMorph revision the animations below were built for
	std::optional<uint32_t> builtRevision;
	/// The rest pose, blended as the body is, and the animations blended so far, by their index in the creature spec
	skeletal_animation::Skeleton skeleton;
	std::unordered_map<size_t, skeletal_animation::Animation> animations;
	/// The pair a turn or step plays, blended from the animations above, kept while the same pair plays
	struct PairBlend
	{
		size_t from;
		size_t to;
		float weight;
		skeletal_animation::Animation animation;
	};
	std::optional<PairBlend> pair;
	/// Each bone's mirror bone, for playing actions left to right
	std::vector<uint32_t> mirror;

	/// The bones' matrices in the mesh's space as drawn this frame. A creature in the world is drawn between the poses of
	/// its last two game turns.
	std::vector<glm::mat4> boneMatrices;
	/// The bones' matrices in the world as posed at the end of each of the last two game turns, the older pose first
	std::vector<glm::mat4> olderTurnPose;
	std::vector<glm::mat4> newerTurnPose;
	/// The body has its pose for this game turn already
	bool posedThisTurn {false};
	/// Where each bone was in the world at the end of the last game turn. The alignment motes of a turn start at the
	/// bones of the pose of the turn before.
	std::vector<glm::vec3> lastTurnBones;
	/// Where the frame draws a walking body between its last two game turns: its place, its turn and the animations of
	/// its walk at that part of the turn. Only the draw reads it. The game turns go by the Transform and the slots above.
	struct DrawnPlace
	{
		glm::vec3 position;
		glm::mat3 rotation;
		std::vector<Slot> slots;
	};
	/// Empty: the body is drawn where its Transform puts it, with the slots above
	std::optional<DrawnPlace> drawnPlace;
};

/// Where the frame draws a creature's body: where its walk is drawn between the last two game turns, or where its
/// Transform puts it
[[nodiscard]] inline Transform DrawnTransform(const Transform& transform, const CreatureAnimation* animation)
{
	if (animation == nullptr || !animation->drawnPlace.has_value())
	{
		return transform;
	}
	return {.position = animation->drawnPlace->position, .rotation = animation->drawnPlace->rotation, .scale = transform.scale};
}

/// Whether two lists of slots play the same animations with the same weights, mirrors and pairs. The times can differ.
[[nodiscard]] inline bool PlaySameAnimations(std::span<const CreatureAnimation::Slot> left,
                                             std::span<const CreatureAnimation::Slot> right)
{
	return std::ranges::equal(left, right, [](const auto& a, const auto& b) {
		return a.animation == b.animation && a.weight == b.weight && a.mirrored == b.mirrored &&
		       a.blendedWith == b.blendedWith && a.blendWeight == b.blendWeight;
	});
}

/// The animations that the frame draws a creature's body with: those of its walk at the frame's part of the turn, or
/// those of the turn. The frame uses the animations of the walk only when the turn plays them. An action with a thing,
/// a blow or a spell plays other animations in the turn. The frame keeps these animations, so that their sounds play.
[[nodiscard]] inline const std::vector<CreatureAnimation::Slot>& DrawnSlots(const CreatureAnimation& animation)
{
	if (animation.drawnPlace.has_value() && PlaySameAnimations(animation.drawnPlace->slots, animation.slots))
	{
		return animation.drawnPlace->slots;
	}
	return animation.slots;
}

/// A creature's eyes: where they look and blink, and where each eyeball and eyelid is drawn this frame
struct CreatureEyes
{
	/// The eyeball and eyelid every creature's eyes are drawn with, Data/Eyeball.l3d and Data/Eyelid.l3d
	static constexpr entt::id_type k_EyeballMeshId = entt::hashed_string("creature/eyeball");
	static constexpr entt::id_type k_EyelidMeshId = entt::hashed_string("creature/eyelid");

	creature_eyes::Mode mode {creature_eyes::Mode::Calm};
	/// How open the eyes are, -1 to about 0.75: sleepy eyes turn slowly and droop
	float openness {0.0f};
	creature_eyes::Blink blink {};
	/// The part of a millisecond that the last drawn frame did not turn the eyes for. Each drawn frame turns the eyes by
	/// the time since the last draw, so the eyes turn at the same speed at each frame rate (deviation 330).
	float lookCarryMs {0.0f};
	/// The offsets of a stoned creature's darting look, one set for each eye. The eyes keep them until they pick new
	/// offsets, 60 times a second of the time that they turn (deviation 330).
	std::array<std::array<int32_t, 3>, 2> darts {};
	/// The time since the last pick of the dart offsets that did not make a full step
	float dartCarryMs {0.0f};
	/// Where the creature looks, when it looks at something rather than ahead
	std::optional<glm::vec3> lookAt;
	/// Which way the back of each eye faces as it eases round to where it looks
	std::array<Zoomer3, 2> look;
	std::array<bool, 2> lookStarted {};

	struct Eye
	{
		std::optional<glm::mat4> eyeball;
		std::optional<glm::mat4> eyelid;
	};
	std::array<Eye, 2> drawn {};
	/// The skin's colour under the eyelids, which they are drawn in
	glm::vec3 lidColour {1.0f};
};

} // namespace openblack::ecs::components
