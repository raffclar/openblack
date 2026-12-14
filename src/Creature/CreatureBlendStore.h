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

#include <functional>
#include <future>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <glm/vec3.hpp>

#include "3D/SkeletalAnimation.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreatureRig.h"

namespace openblack
{
class WorkerPool;
}

/// The blends of the species' animations for the drawn bodies of the creatures. A blend comes only from the species, the
/// drawn body and the animation, so a blend that the shared threads made before a turn asks for it is the same blend
/// that the turn makes.
namespace openblack::creature_blends
{

/// A species' animation adjusted to the stand of a variant mesh that has no animation of its own, and the animations
/// that it comes from
struct AdjustedAnimation
{
	const skeletal_animation::Animation* base;
	const skeletal_animation::Animation* baseStand;
	const skeletal_animation::Animation* stand;
	skeletal_animation::Animation animation;
	/// The count of the shapes of the bodies when a blend last used the adjusted animation
	uint32_t shaping {0};
};

/// Which species, variant mesh and animation an adjusted animation is of
struct AdjustedKey
{
	const creature::CreatureRig* rig;
	creature::CreatureRig::Mesh mesh;
	size_t index;
	[[nodiscard]] bool operator==(const AdjustedKey&) const = default;
};

struct AdjustedKeyHash
{
	[[nodiscard]] size_t operator()(const AdjustedKey& key) const noexcept
	{
		return std::hash<const void*> {}(key.rig) ^ (std::hash<size_t> {}(key.index) * 31u) ^
		       (static_cast<size_t>(key.mesh) << 20u);
	}
};

/// Which species, drawn body and animation a blend is of. The body is the bits of its two weights of shape.
struct BlendKey
{
	const creature::CreatureRig* rig;
	uint32_t evilGood;
	uint32_t thinFat;
	size_t index;
	[[nodiscard]] bool operator==(const BlendKey&) const = default;
};

struct BlendKeyHash
{
	[[nodiscard]] size_t operator()(const BlendKey& key) const noexcept
	{
		return std::hash<const void*> {}(key.rig) ^ (std::hash<size_t> {}(key.index) * 31u) ^
		       (std::hash<uint64_t> {}((static_cast<uint64_t>(key.evilGood) << 32u) | key.thinFat) * 131u);
	}
};

/// A blend that the threads or a turn made, and the count of the shapes of the bodies when a turn last took it
struct PreparedBlend
{
	skeletal_animation::Animation animation;
	uint32_t shaping;
};

/// The frame turns of an animation that the blends use, and the angles that the turns come from
struct KeptTurns
{
	/// The angles of the turned bones of each frame, frame after frame, when the stores made the turns
	std::vector<glm::vec3> angles;
	std::vector<skeletal_animation::Matrix> turns;
	/// The count of the shapes of the bodies when a blend or an adjustment last used the turns
	uint32_t shaping {0};
};

/// The counts of shapes that the stores keep an adjusted animation or frame turns that no blend uses. The turn shapes the
/// bodies two times, so this is about 600 turns, one minute of play. The stores make them again with the same bits.
constexpr uint32_t k_UnusedShapesKept = 1200;

/// The animations that the creatures of each species share: the animations adjusted to the variants' stands, and the
/// blends that the threads or a turn made. The bodies of one shape share the kept blends.
struct Stores
{
	std::unordered_map<AdjustedKey, std::optional<AdjustedAnimation>, AdjustedKeyHash> adjusted;
	std::unordered_map<BlendKey, PreparedBlend, BlendKeyHash> prepared;
	/// The frame turns of the species' animations and of the adjusted animations. Each body of another shape blends
	/// from the same animations, thus the stores make their turns one time.
	std::unordered_map<const skeletal_animation::Animation*, KeptTurns> turns;
	/// The count of the shapes of the bodies now
	uint32_t shaping {0};
	/// The lowest count of shapes that an entry of each store can have, from the last walk of ForgetOld. A store gets
	/// entries only with the count of shapes of that walk or a higher count. Thus ForgetOld does not walk a store in which
	/// no entry can be old enough to go. None before the first walk.
	struct LowestShaping
	{
		std::optional<uint32_t> prepared;
		std::optional<uint32_t> adjusted;
		std::optional<uint32_t> turns;
	};
	LowestShaping lowest;
	/// The marks of the animations that the bodies keep, so that the store of keyframe turns trusts their angles
	skeletal_animation::ContentMarks marks;
};

/// A blend that the threads make: the species, the drawn body and the animation
struct Wanted
{
	const creature::CreatureRig* rig;
	creature_morph::Morph morph;
	size_t index;
};

/// The key of the blend of a species' animation for a drawn body
[[nodiscard]] BlendKey KeyOf(const creature::CreatureRig& rig, const creature_morph::Morph& morph, size_t index);

/// The species' animation blended as the body is drawn, or nothing when the species does not have the animation. The
/// stores keep the adjusted animations that the blend makes.
[[nodiscard]] std::optional<skeletal_animation::Animation> Blend(Stores& stores, const creature::CreatureRig& rig,
                                                                 const creature_morph::Morph& morph, size_t index);

/// The frame turns of the animation, with the same bits as creature_animation::FrameTurns gives. The stores keep the
/// turns while the angles of the animation stay the same, and make them again when the angles change. The span stays
/// valid until the next call for the same animation.
[[nodiscard]] std::span<const skeletal_animation::Matrix> TurnsOf(Stores& stores,
                                                                  const skeletal_animation::Animation& animation);

/// A copy of the blend that the stores keep for the drawn body, or nothing when they keep none. The stores keep the blend
/// for two more counts of shapes.
[[nodiscard]] std::optional<skeletal_animation::Animation> KeptBlend(Stores& stores, const creature::CreatureRig& rig,
                                                                     const creature_morph::Morph& morph, size_t index);

/// The stores keep a blend that a turn made, so that the next body of the same shape copies it
void Keep(Stores& stores, const creature::CreatureRig& rig, const creature_morph::Morph& morph, size_t index,
          const skeletal_animation::Animation& animation);

/// The threads make the wanted blends that the stores do not have, and the stores keep them with the count of shapes.
/// First the threads make the adjusted animations that the blends use, one time each. The species must have the base
/// animation of each wanted blend.
void Prepare(Stores& stores, std::span<const Wanted> wanted, WorkerPool& workers, uint32_t shaping);

/// The stores forget each blend that no turn took during two counts of shapes. They also forget each adjusted animation
/// and each frame turns that no blend used during k_UnusedShapesKept counts of shapes, so that a long game does not
/// keep the turns of each animation that a creature played one time.
void ForgetOld(Stores& stores, uint32_t shaping);

/// A Prepare that runs on its own thread while the turn does other steps. Between Start and Finish, only the job uses
/// the stores and the threads: the caller must call Finish before it reads or changes the stores. The job writes the
/// same blends in the same stores as a Prepare on the calling thread.
class BackgroundPrepare
{
public:
	BackgroundPrepare() = default;
	BackgroundPrepare(const BackgroundPrepare&) = delete;
	BackgroundPrepare& operator=(const BackgroundPrepare&) = delete;
	/// Waits for the job, so that it does not use stores or threads that go
	~BackgroundPrepare();

	/// Starts a Prepare of the wanted blends. A job that runs already finishes first.
	void Start(Stores& stores, std::vector<Wanted> wanted, WorkerPool& workers, uint32_t shaping);
	/// Waits until the job wrote its blends in the stores. It does nothing when no job runs.
	void Finish();
	/// True from Start until Finish
	[[nodiscard]] bool Running() const { return _job.valid(); }

private:
	std::future<void> _job;
};

} // namespace openblack::creature_blends
