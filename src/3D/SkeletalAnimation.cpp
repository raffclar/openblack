/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SkeletalAnimation.h"

#include <cmath>
#include <cstring>

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>

#include <MorphFile.h>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>

#include "Common/X87Angle.h"

namespace openblack::skeletal_animation
{

Skeleton Skeleton::FromRestMatrices(std::span<const uint32_t> parents, std::span<const glm::mat4> rest)
{
	Skeleton skeleton;
	skeleton.parents.assign(parents.begin(), parents.end());
	skeleton.restRotations.resize(rest.size());
	skeleton.inverseRestRotations.resize(rest.size());
	for (size_t i = 0; i < rest.size(); ++i)
	{
		// The matrices are the transposes of the game's: column r holds row r
		Matrix rotation {};
		for (size_t r = 0; r < 3; ++r)
		{
			for (size_t c = 0; c < 3; ++c)
			{
				rotation.at(r).at(c) = rest[i][static_cast<glm::length_t>(r)][static_cast<glm::length_t>(c)];
			}
		}
		skeleton.restRotations[i] = rotation;
		skeleton.inverseRestRotations[i] = Inverse(rotation);
	}
	return skeleton;
}

Matrix RotationYXZ(const glm::vec3& euler)
{
	const auto rows = x87::GameTurnYxz(euler.y, euler.x, euler.z);
	return {{
	    {rows[0].x, rows[0].y, rows[0].z},
	    {rows[1].x, rows[1].y, rows[1].z},
	    {rows[2].x, rows[2].y, rows[2].z},
	}};
}

glm::vec3 EulerYXZ(const Matrix& m)
{
	// The angles are taken off one at a time, as the game does: y from the third row (-sin y cos x, sin x, cos y cos x),
	// then x from that row turned back by y, then z from the first row turned back by y and x. For a true rotation this
	// is exact; for one blended on its elements, which is not quite a rotation, it gives the game's angles.
	return x87::GameAnglesYxz(glm::vec3(m[0][0], m[0][1], m[0][2]), glm::vec3(m[2][0], m[2][1], m[2][2]));
}

Matrix Inverse(const Matrix& m)
{
	glm::mat3 matrix;
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			matrix[static_cast<glm::length_t>(r)][static_cast<glm::length_t>(c)] = m.at(r).at(c);
		}
	}
	const auto inverse = glm::inverse(matrix);
	Matrix result {};
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			result.at(r).at(c) = inverse[static_cast<glm::length_t>(r)][static_cast<glm::length_t>(c)];
		}
	}
	return result;
}

FrameSpan FindFrames(const Animation& animation, uint32_t timeMs)
{
	const auto count = static_cast<int32_t>(animation.frames.size());
	auto duration = static_cast<int32_t>(animation.duration);
	if (!animation.looping && count > 1)
	{
		duration = (duration * count) / (count - 1);
	}
	duration = std::max(duration, 1);
	const auto time = static_cast<int32_t>(timeMs);
	const auto frame = std::clamp((count * time) / duration, 0, std::max(count - 1, 0));
	const auto next = frame + 1 >= count ? 0 : frame + 1;
	const auto t =
	    ((static_cast<float>(count) / static_cast<float>(duration)) * static_cast<float>(time)) - static_cast<float>(frame);
	return {.from = static_cast<size_t>(frame), .to = static_cast<size_t>(next), .t = t};
}

namespace
{
/// Where each bone is in a list of the bones an animation moves, or nothing for those it doesn't. When a bone is in the
/// list more than once, its last place counts. For a skeleton of up to k_InlineBones bones, the table needs no memory
/// from the heap.
class JointSlots
{
public:
	JointSlots(std::span<const uint32_t> joints, size_t count) { Build(joints, count); }
	/// The table that a store of keyframe turns keeps for the same list and count, when it keeps one. The store makes
	/// the same table.
	JointSlots(std::span<const uint32_t> joints, size_t count, std::span<const uint32_t> kept)
	{
		if (kept.size() == count)
		{
			_table = kept.data();
			return;
		}
		Build(joints, count);
	}
	JointSlots(const JointSlots&) = delete;
	JointSlots& operator=(const JointSlots&) = delete;
	JointSlots(JointSlots&&) = delete;
	JointSlots& operator=(JointSlots&&) = delete;
	~JointSlots() = default;

	[[nodiscard]] std::optional<size_t> operator[](size_t joint) const
	{
		const auto slot = _table[joint];
		return slot != k_None ? std::optional<size_t>(slot) : std::nullopt;
	}

private:
	// A creature's skeleton can have many bones, and each pose sample makes four tables
	static constexpr size_t k_InlineBones = 512;
	void Build(std::span<const uint32_t> joints, size_t count)
	{
		uint32_t* table = nullptr;
		if (count > k_InlineBones)
		{
			_heap.assign(count, k_None);
			table = _heap.data();
		}
		else
		{
			std::fill_n(_onStack.begin(), count, k_None);
			table = _onStack.data();
		}
		for (size_t i = 0; i < joints.size(); ++i)
		{
			if (joints[i] < count)
			{
				table[joints[i]] = static_cast<uint32_t>(i);
			}
		}
		_table = table;
	}

	static constexpr uint32_t k_None = KeyframeTurns::k_NoJoint;
	std::array<uint32_t, k_InlineBones> _onStack;
	std::vector<uint32_t> _heap;
	const uint32_t* _table {nullptr};
};

/// Mirrored keyframe angles: y and z negated
glm::vec3 MirrorEuler(glm::vec3 euler)
{
	euler.y = -euler.y;
	euler.z = -euler.z;
	return euler;
}

/// A movement flipped across the body: the root moves sideways along x, every other bone along its own z
glm::vec3 MirrorMove(glm::vec3 move, uint32_t joint)
{
	if (joint == 0)
	{
		move.x = -move.x;
	}
	else
	{
		move.z = -move.z;
	}
	return move;
}

uint32_t Destination(std::span<const uint32_t> mirror, uint32_t joint)
{
	return joint < mirror.size() ? mirror[joint] : joint;
}

/// A keyframe rotation between the turns of two frames, blended on the matrices' elements and made unit again
OPENBLACK_SKELETAL_INLINE Matrix BlendTurns(const Matrix& from, const Matrix& to, float t)
{
	return NormaliseRows(Lerp(from, to, t));
}

/// A keyframe rotation between two frames, blended on the matrices' elements and made unit again
Matrix BlendKeyframes(const glm::vec3& from, const glm::vec3& to, float t, bool mirrored)
{
	return BlendTurns(RotationYXZ(mirrored ? MirrorEuler(from) : from), RotationYXZ(mirrored ? MirrorEuler(to) : to), t);
}

/// The turns of the turned bones of two frames of an animation. They come from a store when the caller gives one.
class FramePairTurns
{
public:
	FramePairTurns(KeyframeTurns* turns, const Animation& animation, size_t from, size_t to, bool mirrored)
	    : _animation(animation)
	    , _from(from)
	    , _to(to)
	    , _mirrored(mirrored)
	{
		if (turns != nullptr)
		{
			_fromTurns = turns->Of(animation, from, mirrored);
			// A pair of one frame, as the first frame of a layer, asks the store one time
			_toTurns = to == from ? _fromTurns : turns->Of(animation, to, mirrored);
		}
	}

	/// The turn of a turned bone between the two frames
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE TurnRows Blend(size_t slot, float t) const
	{
		if (slot < _fromTurns.size() && slot < _toTurns.size())
		{
			// The same operations as BlendTurns
			return NormaliseRows(Lerp(TurnRows::Load(_fromTurns[slot]), TurnRows::Load(_toTurns[slot]), t));
		}
		return TurnRows::Load(
		    BlendKeyframes(_animation.frames[_from].eulerAngles[slot], _animation.frames[_to].eulerAngles[slot], t, _mirrored));
	}

	/// The turn of a turned bone in the first of the two frames
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE Matrix First(size_t slot) const
	{
		if (slot < _fromTurns.size())
		{
			return _fromTurns[slot];
		}
		const auto& euler = _animation.frames[_from].eulerAngles[slot];
		return RotationYXZ(_mirrored ? MirrorEuler(euler) : euler);
	}

private:
	const Animation& _animation;
	size_t _from;
	size_t _to;
	bool _mirrored;
	std::span<const Matrix> _fromTurns;
	std::span<const Matrix> _toTurns;
};

} // namespace

KeyframeTurns::AnimationTurns& KeyframeTurns::PlaceOf(const Animation& animation)
{
	// The animation keeps the place of its turns. An animation with no place, or with the place of another animation,
	// gets the place of its address, so that the store keeps one place for each address. When the list grows, the frames
	// and the tables move with their memory, thus the spans stay valid.
	auto& place = animation.turnsPlace.index;
	if (place >= _animations.size() || _animations[place].animation != &animation)
	{
		const auto [found, added] = _placeOf.try_emplace(&animation, static_cast<uint32_t>(_animations.size()));
		if (added)
		{
			_animations.emplace_back().animation = &animation;
		}
		place = found->second;
	}
	_animations[place].used = _window;
	return _animations[place];
}

std::optional<KeyframeTurns::JointTables> KeyframeTurns::JointsOf(const Animation& animation, size_t count)
{
	const auto mark = animation.mark.value;
	if (mark == 0)
	{
		return std::nullopt;
	}
	auto& kept = PlaceOf(animation);
	if (kept.jointsMark != mark || kept.jointsCount != count)
	{
		// The last place of a bone in the list counts, as in the table that a pose sample makes
		const auto fill = [count](std::span<const uint32_t> joints, std::vector<uint32_t>& table) {
			table.assign(count, k_NoJoint);
			for (size_t i = 0; i < joints.size(); ++i)
			{
				if (joints[i] < count)
				{
					table[joints[i]] = static_cast<uint32_t>(i);
				}
			}
		};
		fill(animation.rotatedJoints, kept.rotatedJoints);
		fill(animation.translatedJoints, kept.translatedJoints);
		kept.jointsMark = mark;
		kept.jointsCount = count;
	}
	return JointTables {.rotated = kept.rotatedJoints, .translated = kept.translatedJoints};
}

std::span<const Matrix> KeyframeTurns::Of(const Animation& animation, size_t frame, bool mirrored)
{
	auto& frames = PlaceOf(animation).frames;
	if (frames.size() != animation.frames.size())
	{
		frames.assign(animation.frames.size(), {});
	}
	auto& kept = frames[frame];
	const auto& angles = animation.frames[frame].eulerAngles;
	// The marked contents that the store found last time have the same angles
	const auto mark = animation.mark.value;
	if (mark == 0 || kept.mark != mark)
	{
		// The bits of the angles must be the same. Thus the store does not give the turn of minus zero for plus zero.
		const bool same =
		    kept.angles.size() == angles.size() &&
		    (angles.empty() || std::memcmp(kept.angles.data(), angles.data(), angles.size() * sizeof(glm::vec3)) == 0);
		if (!same)
		{
			kept.angles = angles;
			kept.turns.clear();
			kept.mirroredTurns.clear();
		}
		kept.mark = mark;
	}
	auto& turns = mirrored ? kept.mirroredTurns : kept.turns;
	if (turns.size() != angles.size())
	{
		turns.resize(angles.size());
		std::ranges::transform(angles, turns.begin(), [mirrored](const glm::vec3& euler) {
			return RotationYXZ(mirrored ? MirrorEuler(euler) : euler);
		});
	}
	return turns;
}

void KeyframeTurns::Trim()
{
	if (++_trims < k_TrimsAWindow)
	{
		return;
	}
	_trims = 0;
	// The turns stay the same bits when the store makes them again, so a removal does not change a pose. The places of
	// the kept animations change: Of finds each animation again from its address.
	std::erase_if(_animations, [this](const AnimationTurns& turns) { return turns.used != _window; });
	_placeOf.clear();
	for (size_t place = 0; place < _animations.size(); ++place)
	{
		_placeOf.emplace(_animations[place].animation, static_cast<uint32_t>(place));
	}
	++_window;
}

namespace
{
/// A row vector times a matrix
glm::vec3 Times(const glm::vec3& v, const Matrix& m)
{
	glm::vec3 result {0.0f};
	for (size_t c = 0; c < 3; ++c)
	{
		result[static_cast<glm::length_t>(c)] = (v.x * m[0][c]) + (v.y * m[1][c]) + (v.z * m[2][c]);
	}
	return result;
}

/// A rotation reflected across the x = 0 plane
Matrix Reflected(Matrix m)
{
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			if ((r == 0) != (c == 0))
			{
				m[r][c] = -m[r][c];
			}
		}
	}
	return m;
}
} // namespace

std::vector<Pose> MirrorPoses(std::span<const Pose> poses, const Skeleton& skeleton, std::span<const uint32_t> mirror)
{
	std::vector<Pose> mirrored(poses.begin(), poses.end());
	PoseBuffers buffers;
	MirrorPoses(mirrored, skeleton, mirror, buffers);
	return mirrored;
}

void MirrorPoses(std::span<Pose> poses, const Skeleton& skeleton, std::span<const uint32_t> mirror, PoseBuffers& buffers)
{
	const auto count = std::min(poses.size(), skeleton.parents.size());
	if (mirror.empty() || count == 0)
	{
		return;
	}
	// Each bone's turn and place in the mesh's space as posed
	auto& world = buffers.world;
	auto& place = buffers.place;
	world.assign(count, Matrix {});
	place.assign(count, glm::vec3(0.0f));
	for (size_t i = 0; i < count; ++i)
	{
		const auto parent = skeleton.parents[i];
		if (parent != k_NoParent && parent < i)
		{
			world[i] = Multiply(poses[i].rotation, world[parent]);
			place[i] = Times(poses[i].translation, world[parent]) + place[parent];
		}
		else
		{
			world[i] = poses[i].rotation;
			place[i] = poses[i].translation;
		}
	}
	// Each bone takes its mirror bone's bending away from the rest pose and its place, reflected. A bone that is no
	// bone's mirror keeps zeros.
	auto& mirroredWorld = buffers.mirroredWorld;
	auto& mirroredPlace = buffers.mirroredPlace;
	mirroredWorld.assign(count, Matrix {});
	mirroredPlace.assign(count, glm::vec3(0.0f));
	for (size_t i = 0; i < count; ++i)
	{
		const auto destination = std::min(Destination(mirror, static_cast<uint32_t>(i)), static_cast<uint32_t>(count - 1));
		const auto bend = Multiply(skeleton.inverseRestRotations[i], world[i]);
		mirroredWorld[destination] = Multiply(skeleton.restRotations[destination], Reflected(bend));
		mirroredPlace[destination] = glm::vec3(-place[i].x, place[i].y, place[i].z);
	}
	// Back into poses relative to the parents. The steps above read all the poses before this step writes them.
	for (size_t i = 0; i < count; ++i)
	{
		const auto parent = skeleton.parents[i];
		if (parent != k_NoParent && parent < i)
		{
			const auto inverseParent = Inverse(mirroredWorld[parent]);
			poses[i].rotation = Multiply(mirroredWorld[i], inverseParent);
			poses[i].translation = Times(mirroredPlace[i] - mirroredPlace[parent], inverseParent);
		}
		else
		{
			poses[i].rotation = mirroredWorld[i];
			poses[i].translation = mirroredPlace[i];
		}
	}
}

namespace
{
/// The joint tables that the store keeps for an animation, or empty tables when there is no store or no kept table
KeyframeTurns::JointTables KeptJoints(KeyframeTurns* turns, const Animation& animation, size_t count)
{
	if (turns == nullptr)
	{
		return {};
	}
	return turns->JointsOf(animation, count).value_or(KeyframeTurns::JointTables {});
}

/// Gives the pose of each bone at a time of a cycle, one bone at a time. The pose of a bone does not read the poses of
/// the other bones. Thus a pose has the same bits when the caller asks only for some bones. The animation must have
/// frames.
class CycleSampler
{
public:
	CycleSampler(const Animation& animation, const Animation& stand, uint32_t timeMs, const Skeleton& skeleton,
	             KeyframeTurns* turns)
	    : _animation(animation)
	    , _skeleton(skeleton)
	    , _standFrame(stand.frames.empty() ? nullptr : &stand.frames.front())
	    , _standJoints(KeptJoints(turns, stand, skeleton.parents.size()))
	    , _joints(KeptJoints(turns, animation, skeleton.parents.size()))
	    , _standRotated(stand.rotatedJoints, skeleton.parents.size(), _standJoints.rotated)
	    , _standTranslated(stand.translatedJoints, skeleton.parents.size(), _standJoints.translated)
	    , _rotated(animation.rotatedJoints, skeleton.parents.size(), _joints.rotated)
	    , _translated(animation.translatedJoints, skeleton.parents.size(), _joints.translated)
	    , _span(FindFrames(animation, timeMs))
	    , _keyframes(turns, animation, _span.from, _span.to, false)
	    , _standTurns(turns != nullptr && _standFrame != nullptr ? turns->Of(stand, 0, false) : std::span<const Matrix> {})
	{
	}

	/// The pose of a bone. The bone must be in the skeleton.
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE Pose Sample(uint32_t joint) const
	{
		Pose pose {.rotation = k_Identity, .translation = glm::vec3(0.0f)};
		const auto parent = _skeleton.parents[joint];

		TurnRows rotation;
		if (const auto slot = _rotated[joint])
		{
			rotation = _keyframes.Blend(*slot, _span.t);
		}
		else if (_standFrame != nullptr && _standRotated[joint])
		{
			const auto standSlot = *_standRotated[joint];
			rotation = TurnRows::Load(standSlot < _standTurns.size() ? _standTurns[standSlot]
			                                                         : RotationYXZ(_standFrame->eulerAngles[standSlot]));
		}
		else
		{
			rotation = TurnRows::Load(k_Identity);
		}
		auto turned = Multiply(TurnRows::Load(_skeleton.restRotations[joint]), rotation);
		if (joint != 0 && parent != k_NoParent)
		{
			turned = Multiply(turned, TurnRows::Load(_skeleton.inverseRestRotations[parent]));
		}
		pose.rotation = turned.ToMatrix();

		if (const auto slot = _translated[joint])
		{
			const auto& a = _animation.frames[_span.from].translations[*slot];
			const auto& b = _animation.frames[_span.to].translations[*slot];
			pose.translation = (b - a) * _span.t + a;
		}
		else if (_standFrame != nullptr && _standTranslated[joint])
		{
			pose.translation = _standFrame->translations[*_standTranslated[joint]];
		}
		return pose;
	}

private:
	const Animation& _animation;
	const Skeleton& _skeleton;
	const Animation::Frame* _standFrame;
	KeyframeTurns::JointTables _standJoints;
	KeyframeTurns::JointTables _joints;
	JointSlots _standRotated;
	JointSlots _standTranslated;
	JointSlots _rotated;
	JointSlots _translated;
	FrameSpan _span;
	FramePairTurns _keyframes;
	std::span<const Matrix> _standTurns;
};

/// The matrix of a bone relative to its parent, from its pose
OPENBLACK_SKELETAL_INLINE glm::mat4 LocalMatrix(const Pose& pose)
{
	glm::mat4 local(1.0f);
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			local[static_cast<glm::length_t>(r)][static_cast<glm::length_t>(c)] = pose.rotation[r][c];
		}
	}
	local[3] = glm::vec4(pose.translation, 1.0f);
	return local;
}

/// The parent of a bone that the matrices in the mesh's space use, or none for a bone at the root
std::optional<uint32_t> ComposedParent(std::span<const uint32_t> parents, size_t bone)
{
	const auto parent = bone < parents.size() ? parents[bone] : k_NoParent;
	return parent != k_NoParent && parent < bone ? std::optional(parent) : std::nullopt;
}
} // namespace

std::vector<Pose> SampleCycle(const Animation& animation, const Animation& stand, uint32_t timeMs, const Skeleton& skeleton,
                              std::span<const uint32_t> mirror, KeyframeTurns* turns)
{
	std::vector<Pose> poses;
	PoseBuffers buffers;
	SampleCycle(poses, animation, stand, timeMs, skeleton, mirror, turns, buffers);
	return poses;
}

void SampleCycle(std::vector<Pose>& poses, const Animation& animation, const Animation& stand, uint32_t timeMs,
                 const Skeleton& skeleton, std::span<const uint32_t> mirror, KeyframeTurns* turns, PoseBuffers& buffers)
{
	const auto count = skeleton.parents.size();
	poses.assign(count, Pose {.rotation = k_Identity, .translation = glm::vec3(0.0f)});
	if (!animation.frames.empty() && count != 0)
	{
		const CycleSampler sampler(animation, stand, timeMs, skeleton, turns);
		for (uint32_t joint = 0; joint < count; ++joint)
		{
			poses[joint] = sampler.Sample(joint);
		}
	}
	// Played left to right, the pose is the animation's reflected across the body
	if (!mirror.empty())
	{
		MirrorPoses(poses, skeleton, mirror, buffers);
	}
}

std::vector<std::optional<glm::vec3>> BonePlacesInCycle(const Animation& animation, const Animation& stand, uint32_t timeMs,
                                                        const Skeleton& skeleton, std::span<const uint32_t> bones,
                                                        KeyframeTurns* turns)
{
	const auto count = skeleton.parents.size();
	// The wanted bones and each bone that they hang from. The matrix of a bone reads only these bones.
	std::vector<bool> needed(count, false);
	for (const auto bone : bones)
	{
		for (size_t joint = bone; joint < count && !needed[joint];)
		{
			needed[joint] = true;
			const auto parent = ComposedParent(skeleton.parents, joint);
			if (!parent.has_value())
			{
				break;
			}
			joint = *parent;
		}
	}
	std::optional<CycleSampler> sampler;
	if (!animation.frames.empty())
	{
		sampler.emplace(animation, stand, timeMs, skeleton, turns);
	}
	// The same steps as SampleCycle and ComposeBoneMatrices, for the needed bones only
	std::vector<glm::mat4> matrices(count);
	for (uint32_t joint = 0; joint < count; ++joint)
	{
		if (!needed[joint])
		{
			continue;
		}
		const auto pose =
		    sampler.has_value() ? sampler->Sample(joint) : Pose {.rotation = k_Identity, .translation = glm::vec3(0.0f)};
		const auto local = LocalMatrix(pose);
		const auto parent = ComposedParent(skeleton.parents, joint);
		matrices[joint] = parent.has_value() ? matrices[*parent] * local : local;
	}
	std::vector<std::optional<glm::vec3>> places;
	places.reserve(bones.size());
	std::ranges::transform(bones, std::back_inserter(places), [&](uint32_t bone) {
		return bone < count ? std::optional(glm::vec3(matrices[bone][3])) : std::nullopt;
	});
	return places;
}

namespace
{
/// Sets the turns of the bones that an animation turns, played left to right: each bone's keyframes go to its mirror bone,
/// reflected across the body. The bones that it does not turn keep their poses.
void SetMirroredLayer(std::vector<Pose>& poses, const Animation& animation, uint32_t timeMs, const Skeleton& skeleton,
                      std::span<const uint32_t> mirror, KeyframeTurns* turns)
{
	const auto count = std::min(poses.size(), skeleton.parents.size());
	if (animation.frames.empty() || count == 0)
	{
		return;
	}
	const auto [from, to, t] = FindFrames(animation, timeMs);
	const FramePairTurns keyframes(turns, animation, from, to, true);
	for (size_t slot = 0; slot < animation.rotatedJoints.size(); ++slot)
	{
		const auto destination = Destination(mirror, animation.rotatedJoints[slot]);
		if (animation.rotatedJoints[slot] >= count || destination >= count)
		{
			continue;
		}
		const auto parent = skeleton.parents[destination];
		auto rotation = Multiply(TurnRows::Load(skeleton.restRotations[destination]), keyframes.Blend(slot, t));
		if (destination != 0 && parent != k_NoParent && parent < count)
		{
			rotation = Multiply(rotation, TurnRows::Load(skeleton.inverseRestRotations[parent]));
		}
		poses[destination].rotation = rotation.ToMatrix();
	}
}
} // namespace

void SetLayer(std::vector<Pose>& poses, const Animation& animation, uint32_t timeMs, const Skeleton& skeleton,
              const Animation* fill, std::span<const uint32_t> mirror, KeyframeTurns* turns)
{
	if (!mirror.empty())
	{
		SetMirroredLayer(poses, animation, timeMs, skeleton, mirror, turns);
		return;
	}
	const auto count = std::min(poses.size(), skeleton.parents.size());
	if (animation.frames.empty() || count == 0)
	{
		return;
	}
	const auto* fillFrame = fill != nullptr && !fill->frames.empty() ? &fill->frames.front() : nullptr;
	const JointSlots fillRotated(fillFrame != nullptr ? std::span<const uint32_t>(fill->rotatedJoints)
	                                                  : std::span<const uint32_t> {},
	                             fillFrame != nullptr ? count : 0);
	const JointSlots fillTranslated(fillFrame != nullptr ? std::span<const uint32_t>(fill->translatedJoints)
	                                                     : std::span<const uint32_t> {},
	                                fillFrame != nullptr ? count : 0);
	const JointSlots rotated(animation.rotatedJoints, count);
	const JointSlots translated(animation.translatedJoints, count);
	const auto [from, to, t] = FindFrames(animation, timeMs);
	const FramePairTurns keyframes(turns, animation, from, to, false);
	std::optional<FramePairTurns> fillTurns;
	if (fillFrame != nullptr)
	{
		fillTurns.emplace(turns, *fill, 0, 0, false);
	}

	for (uint32_t joint = 0; joint < count; ++joint)
	{
		auto& pose = poses[joint];
		const auto parent = skeleton.parents[joint];
		std::optional<TurnRows> rotation;
		if (const auto slot = rotated[joint])
		{
			rotation = keyframes.Blend(*slot, t);
		}
		else if (fillFrame != nullptr && fillRotated[joint])
		{
			rotation = TurnRows::Load(fillTurns->First(*fillRotated[joint]));
		}
		if (rotation)
		{
			auto turned = Multiply(TurnRows::Load(skeleton.restRotations[joint]), *rotation);
			if (joint != 0 && parent != k_NoParent && parent < count)
			{
				turned = Multiply(turned, TurnRows::Load(skeleton.inverseRestRotations[parent]));
			}
			pose.rotation = turned.ToMatrix();
		}

		if (const auto slot = translated[joint])
		{
			const auto& a = animation.frames[from].translations[*slot];
			const auto& b = animation.frames[to].translations[*slot];
			pose.translation = (b - a) * t + a;
		}
		else if (fillFrame != nullptr && fillTranslated[joint])
		{
			pose.translation = fillFrame->translations[*fillTranslated[joint]];
		}
	}
}

void BlendLayers(std::vector<Pose>& poses, const Animation& first, uint32_t firstTimeMs, const Animation& second,
                 uint32_t secondTimeMs, float t, const Skeleton& skeleton)
{
	auto a = poses;
	auto b = poses;
	SetLayer(a, first, firstTimeMs, skeleton);
	SetLayer(b, second, secondTimeMs, skeleton);
	const auto worldA = ComposeBoneMatrices(a, skeleton.parents);
	auto blended = ComposeBoneMatrices(b, skeleton.parents);
	for (size_t bone = 0; bone < blended.size(); ++bone)
	{
		for (glm::length_t c = 0; c < 4; ++c)
		{
			blended[bone][c] = ((blended[bone][c] - worldA[bone][c]) * t) + worldA[bone][c];
		}
	}
	poses = PosesFromBoneMatrices(blended, skeleton.parents);
}

std::vector<Pose> PosesFromBoneMatrices(std::span<const glm::mat4> matrices, std::span<const uint32_t> parents)
{
	std::vector<Pose> poses;
	PosesFromBoneMatrices(matrices, parents, poses);
	return poses;
}

void PosesFromBoneMatrices(std::span<const glm::mat4> matrices, std::span<const uint32_t> parents, std::vector<Pose>& poses)
{
	poses.resize(matrices.size());
	for (size_t i = 0; i < matrices.size(); ++i)
	{
		const auto parent = i < parents.size() ? parents[i] : k_NoParent;
		const glm::mat4 local = parent != k_NoParent && parent < i ? glm::inverse(matrices[parent]) * matrices[i] : matrices[i];
		for (size_t r = 0; r < 3; ++r)
		{
			for (size_t c = 0; c < 3; ++c)
			{
				poses[i].rotation[r][c] = local[static_cast<glm::length_t>(r)][static_cast<glm::length_t>(c)];
			}
		}
		poses[i].translation = glm::vec3(local[3]);
	}
}

std::vector<Pose> WeightedSum(std::span<const std::vector<Pose>> poses, std::span<const float> weights)
{
	if (poses.empty())
	{
		return {};
	}
	std::vector<Pose> sum(poses.front().size(), Pose {.rotation = {}, .translation = glm::vec3(0.0f)});
	for (size_t i = 0; i < poses.size() && i < weights.size(); ++i)
	{
		const auto weight = weights[i];
		for (size_t joint = 0; joint < sum.size() && joint < poses[i].size(); ++joint)
		{
			for (size_t r = 0; r < 3; ++r)
			{
				for (size_t c = 0; c < 3; ++c)
				{
					sum[joint].rotation[r][c] += weight * poses[i][joint].rotation[r][c];
				}
			}
			sum[joint].translation += weight * poses[i][joint].translation;
		}
	}
	return sum;
}

std::vector<Pose> WeightedSumInMeshSpace(std::span<const std::vector<Pose>> poses, std::span<const float> weights,
                                         std::span<const uint32_t> parents)
{
	std::vector<Pose> sum;
	PoseBuffers buffers;
	WeightedSumInMeshSpace(sum, poses, weights, parents, buffers);
	return sum;
}

void WeightedSumInMeshSpace(std::vector<Pose>& sum, std::span<const std::vector<Pose>> poses, std::span<const float> weights,
                            std::span<const uint32_t> parents, PoseBuffers& buffers)
{
	if (poses.empty())
	{
		sum.clear();
		return;
	}
	// Each animation's bones placed in the mesh's space, summed there by weight, then made relative to their parents
	auto& matrices = buffers.sum;
	matrices.assign(poses.front().size(), glm::mat4(0.0f));
	for (size_t i = 0; i < poses.size() && i < weights.size(); ++i)
	{
		ComposeBoneMatrices(poses[i], parents, buffers.placed);
		for (size_t bone = 0; bone < matrices.size() && bone < buffers.placed.size(); ++bone)
		{
			matrices[bone] += weights[i] * buffers.placed[bone];
		}
	}
	PosesFromBoneMatrices(matrices, parents, sum);
}

namespace
{
/// Plays a layer on top of poses at a point between two of its keyframes
void AddLayerBetween(std::vector<Pose>& poses, const Animation& layer, FrameSpan span, size_t referenceFrame,
                     const Skeleton& skeleton, std::span<const uint32_t> mirror, KeyframeTurns* turns)
{
	const bool mirrored = !mirror.empty();
	const auto count = std::min(poses.size(), skeleton.parents.size());
	const auto referenceIndex = std::min(referenceFrame, layer.frames.size() - 1);
	const auto& reference = layer.frames[referenceIndex];
	const auto [from, to, t] = span;
	const FramePairTurns keyframes(turns, layer, from, to, mirrored);
	const FramePairTurns referenceTurns(turns, layer, referenceIndex, referenceIndex, mirrored);

	for (size_t slot = 0; slot < layer.rotatedJoints.size(); ++slot)
	{
		const auto joint = layer.rotatedJoints[slot];
		const auto destination = Destination(mirror, joint);
		if (joint >= count || destination >= count)
		{
			continue;
		}
		const auto keyframe = keyframes.Blend(slot, t);
		// A bone's keyframe rotation sits just before its parent's inverse rest rotation; the layer's turn away from its
		// reference goes in straight after the keyframe
		const auto parent = skeleton.parents[destination];
		const bool hasParent = destination != 0 && parent != k_NoParent && parent < count;
		auto rotation = TurnRows::Load(poses[destination].rotation);
		if (hasParent)
		{
			rotation = Multiply(rotation, TurnRows::Load(skeleton.restRotations[parent]));
		}
		rotation = Multiply(Multiply(rotation, Transpose(TurnRows::Load(referenceTurns.First(slot)))), keyframe);
		if (hasParent)
		{
			rotation = Multiply(rotation, TurnRows::Load(skeleton.inverseRestRotations[parent]));
		}
		poses[destination].rotation = rotation.ToMatrix();
	}

	for (size_t slot = 0; slot < layer.translatedJoints.size(); ++slot)
	{
		const auto joint = layer.translatedJoints[slot];
		const auto destination = Destination(mirror, joint);
		if (joint >= count || destination >= count)
		{
			continue;
		}
		const auto& a = layer.frames[from].translations[slot];
		const auto& b = layer.frames[to].translations[slot];
		const auto move = ((b - a) * t) + a - reference.translations[slot];
		poses[destination].translation += mirrored ? MirrorMove(move, joint) : move;
	}
}
} // namespace

void AddLayer(std::vector<Pose>& poses, const Animation& layer, uint32_t timeMs, size_t referenceFrame,
              const Skeleton& skeleton, std::span<const uint32_t> mirror, KeyframeTurns* turns)
{
	if (layer.frames.empty() || poses.empty())
	{
		return;
	}
	AddLayerBetween(poses, layer, FindFrames(layer, timeMs), referenceFrame, skeleton, mirror, turns);
}

void AddLayerAtFrame(std::vector<Pose>& poses, const Animation& layer, size_t frame, size_t referenceFrame,
                     const Skeleton& skeleton, KeyframeTurns* turns)
{
	if (layer.frames.empty() || poses.empty())
	{
		return;
	}
	const auto index = std::min(frame, layer.frames.size() - 1);
	AddLayerBetween(poses, layer, {.from = index, .to = index, .t = 0.0f}, referenceFrame, skeleton, {}, turns);
}

std::vector<uint32_t> MirrorJoints(std::span<const glm::mat4> rest)
{
	// Bones closer than this share of the skeleton's reach count as in the same place
	constexpr float k_Tolerance = 0.03f;
	const auto count = rest.size();
	std::vector<uint32_t> mirror(count);
	std::vector<glm::vec3> positions(count);
	float reach = 0.0f;
	for (size_t i = 0; i < count; ++i)
	{
		mirror[i] = static_cast<uint32_t>(i);
		positions[i] = glm::vec3(rest[i][3]);
		reach = std::max(reach, glm::length(positions[i]));
	}
	const auto tolerance = std::max(reach * k_Tolerance, 1e-6f);
	for (size_t i = 0; i < count; ++i)
	{
		if (std::abs(positions[i].x) <= tolerance)
		{
			continue;
		}
		const glm::vec3 reflected {-positions[i].x, positions[i].y, positions[i].z};
		std::optional<size_t> best;
		float bestDistance = tolerance;
		for (size_t j = 0; j < count; ++j)
		{
			const auto distance = glm::length(positions[j] - reflected);
			if (j != i && distance <= bestDistance)
			{
				best = j;
				bestDistance = distance;
			}
		}
		if (best)
		{
			mirror[i] = static_cast<uint32_t>(*best);
		}
	}
	// Only pairs that agree on each other
	for (size_t i = 0; i < count; ++i)
	{
		if (mirror[mirror[i]] != i)
		{
			mirror[i] = static_cast<uint32_t>(i);
		}
	}
	return mirror;
}

std::vector<glm::mat4> ComposeBoneMatrices(std::span<const Pose> poses, std::span<const uint32_t> parents)
{
	std::vector<glm::mat4> matrices;
	ComposeBoneMatrices(poses, parents, matrices);
	return matrices;
}

void ComposeBoneMatrices(std::span<const Pose> poses, std::span<const uint32_t> parents, std::vector<glm::mat4>& matrices)
{
	matrices.resize(poses.size());
	for (size_t i = 0; i < poses.size(); ++i)
	{
		const auto local = LocalMatrix(poses[i]);
		const auto parent = ComposedParent(parents, i);
		matrices[i] = parent.has_value() ? MultiplyColumns(matrices[*parent], local) : local;
	}
}

Animation FromMorph(const morph::Animation& source)
{
	Animation animation {
	    .duration = source.header.duration,
	    .looping = (source.header.looping & 1u) != 0,
	    .rotatedJoints = source.rotatedJointIndices,
	    .translatedJoints = source.translatedJointIndices,
	    .frames = {},
	    .displacement = {source.header.displacement[0], source.header.displacement[1], source.header.displacement[2]},
	    .strideLength = source.header.strideLength,
	    .mark = {},
	    .turnsPlace = {},
	};
	animation.frames.reserve(source.keyframes.size());
	for (const auto& keyframe : source.keyframes)
	{
		auto& frame = animation.frames.emplace_back();
		frame.eulerAngles.reserve(keyframe.eulerAngles.size());
		for (const auto& angles : keyframe.eulerAngles)
		{
			frame.eulerAngles.emplace_back(angles[0], angles[1], angles[2]);
		}
		frame.translations.reserve(keyframe.translations.size());
		for (const auto& translation : keyframe.translations)
		{
			frame.translations.emplace_back(translation[0], translation[1], translation[2]);
		}
	}
	return animation;
}

} // namespace openblack::skeletal_animation
