/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include <array>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace openblack::morph
{
struct Animation;
} // namespace openblack::morph

/// The keyframe animations of the boned meshes the hand and the creatures are posed with, and the maths Black & White
/// poses them by: keyframes of YXZ Euler angles and translations per bone, blended between keyframes on the rotation
/// matrices' elements.
namespace openblack::skeletal_animation
{
/// The game's 3 by 3 matrix, row-major and used with row vectors
using Matrix = std::array<std::array<float, 3>, 3>;

constexpr Matrix k_Identity {{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
constexpr uint32_t k_NoParent = 0xFFFFFFFF;

/// The mark that ContentMarks gives to the contents of an animation. Zero is no mark. A copy, a move or an assignment
/// gives no mark, because the code can change the new contents.
struct ContentMark
{
	uint64_t value {0};

	ContentMark() = default;
	ContentMark(const ContentMark& /*other*/) {}
	ContentMark(ContentMark&& /*other*/) noexcept {}
	ContentMark& operator=(const ContentMark& /*other*/)
	{
		value = 0;
		return *this;
	}
	ContentMark& operator=(ContentMark&& /*other*/) noexcept
	{
		value = 0;
		return *this;
	}
	~ContentMark() = default;
};

/// The place where a store of keyframe turns keeps the turns of an animation. The store finds the turns at this place
/// without a search. A new animation, a copy and a move get no place. An assignment keeps the place of the animation that
/// takes the new contents, and the store then compares the angles as for any changed contents.
struct TurnsPlace
{
	static constexpr uint32_t k_None = 0xFFFFFFFF;
	/// The store changes the place when it reads the animation, thus a constant animation can get a place
	mutable uint32_t index {k_None};

	TurnsPlace() = default;
	TurnsPlace(const TurnsPlace& /*other*/) {}
	TurnsPlace(TurnsPlace&& /*other*/) noexcept {}
	TurnsPlace& operator=(const TurnsPlace& /*other*/) { return *this; }
	TurnsPlace& operator=(TurnsPlace&& /*other*/) noexcept { return *this; }
	~TurnsPlace() = default;
};

/// A keyframe animation: per bone YXZ Euler angles and translations of the bones it moves
struct Animation
{
	uint32_t duration;
	bool looping;
	std::vector<uint32_t> rotatedJoints;
	std::vector<uint32_t> translatedJoints;
	struct Frame
	{
		std::vector<glm::vec3> eulerAngles;
		std::vector<glm::vec3> translations;
	};
	std::vector<Frame> frames;
	/// Where the root ends up after one cycle, in the mesh's units, ahead being -z: a walk's or run's stride, a step's
	/// move
	glm::vec3 displacement {0.0f};
	/// How far the root moves over one cycle, as the file gives it: the length of the displacement
	float strideLength {0.0f};
	/// The mark of the contents, from ContentMarks. Do not change the contents after they get a mark.
	ContentMark mark;
	/// The place of the turns of the animation in the store of keyframe turns
	TurnsPlace turnsPlace;
};

/// Gives each marked contents of an animation a mark that no other contents get. Use one ContentMarks for all the
/// animations that go to one store of keyframe turns.
class ContentMarks
{
public:
	ContentMarks() = default;
	/// A copy would give the same marks again
	ContentMarks(const ContentMarks&) = delete;
	ContentMarks& operator=(const ContentMarks&) = delete;
	ContentMarks(ContentMarks&&) = delete;
	ContentMarks& operator=(ContentMarks&&) = delete;
	~ContentMarks() = default;

	/// Gives a new mark to the contents of the animation. Do not change the contents after this call.
	void Mark(Animation& animation) { animation.mark.value = ++_last; }

private:
	uint64_t _last {0};
};

/// A bone's pose relative to its parent: a row-major rotation and a translation, used with row vectors
struct Pose
{
	Matrix rotation;
	glm::vec3 translation;
};

/// The rest pose the keyframes are relative to: each bone's parent, and its rest rotation in the mesh's space and the
/// inverse of it
struct Skeleton
{
	std::vector<uint32_t> parents;
	std::vector<Matrix> restRotations;
	std::vector<Matrix> inverseRestRotations;

	/// From the rest pose's matrices in the mesh's space, in the form L3DMesh::GetBoneMatrices gives them
	[[nodiscard]] static Skeleton FromRestMatrices(std::span<const uint32_t> parents, std::span<const glm::mat4> rest);
	[[nodiscard]] bool Empty() const { return parents.empty(); }
};

/// A rotation matrix from y, x and z angles, combined in that order as the game does. Keyframe angles are stored x, y, z.
[[nodiscard]] Matrix RotationYXZ(const glm::vec3& euler);
/// The x, y and z angles of a rotation matrix made by RotationYXZ
[[nodiscard]] glm::vec3 EulerYXZ(const Matrix& m);
// The small matrix operations below are always inline, because the pose of each creature uses them many times
#if defined(_MSC_VER)
#define OPENBLACK_SKELETAL_INLINE __forceinline
#else
#define OPENBLACK_SKELETAL_INLINE inline __attribute__((always_inline))
#endif
#if defined(_M_X64) || defined(__SSE2__)
#define OPENBLACK_SKELETAL_SSE
#endif

/// Row vector product a * b
[[nodiscard]] OPENBLACK_SKELETAL_INLINE Matrix Multiply(const Matrix& a, const Matrix& b)
{
	Matrix result {};
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			result[r][c] = (a[r][0] * b[0][c]) + (a[r][1] * b[1][c]) + (a[r][2] * b[2][c]);
		}
	}
	return result;
}
[[nodiscard]] OPENBLACK_SKELETAL_INLINE Matrix Transpose(const Matrix& m)
{
	Matrix result {};
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			result[r][c] = m[c][r];
		}
	}
	return result;
}
[[nodiscard]] Matrix Inverse(const Matrix& m);
/// a moved towards b by t, element by element
[[nodiscard]] OPENBLACK_SKELETAL_INLINE Matrix Lerp(const Matrix& a, const Matrix& b, float t)
{
	Matrix result {};
	for (size_t r = 0; r < 3; ++r)
	{
		for (size_t c = 0; c < 3; ++c)
		{
			result[r][c] = ((b[r][c] - a[r][c]) * t) + a[r][c];
		}
	}
	return result;
}
/// Each row made unit length again, as keyframe rotations are after being blended
[[nodiscard]] OPENBLACK_SKELETAL_INLINE Matrix NormaliseRows(Matrix m)
{
	for (auto& row : m)
	{
		const auto length = std::sqrt((row[0] * row[0]) + (row[1] * row[1]) + (row[2] * row[2]));
		if (length > 0.0f)
		{
			for (auto& value : row)
			{
				value /= length;
			}
		}
	}
	return m;
}
/// The product a * b of two column matrices with the same bits as the glm product. Each element of the product adds
/// the four products in the glm order: first a[0], then a[1], a[2] and a[3].
/// On x86, four lanes do the four rows of a column together. Each lane rounds each product and each sum to a float, the
/// same as the code for one number.
[[nodiscard]] OPENBLACK_SKELETAL_INLINE glm::mat4 MultiplyColumns(const glm::mat4& a, const glm::mat4& b)
{
	glm::mat4 result(0.0f);
#if defined(OPENBLACK_SKELETAL_SSE)
	const auto a0 = _mm_loadu_ps(&a[0][0]);
	const auto a1 = _mm_loadu_ps(&a[1][0]);
	const auto a2 = _mm_loadu_ps(&a[2][0]);
	const auto a3 = _mm_loadu_ps(&a[3][0]);
	for (glm::length_t c = 0; c < 4; ++c)
	{
		const auto& column = b[c];
		auto sum = _mm_mul_ps(a0, _mm_set1_ps(column.x));
		sum = _mm_add_ps(sum, _mm_mul_ps(a1, _mm_set1_ps(column.y)));
		sum = _mm_add_ps(sum, _mm_mul_ps(a2, _mm_set1_ps(column.z)));
		sum = _mm_add_ps(sum, _mm_mul_ps(a3, _mm_set1_ps(column.w)));
		_mm_storeu_ps(&result[c][0], sum);
	}
#else
	for (glm::length_t c = 0; c < 4; ++c)
	{
		const auto& column = b[c];
		for (glm::length_t r = 0; r < 4; ++r)
		{
			auto sum = a[0][r] * column.x;
			sum += a[1][r] * column.y;
			sum += a[2][r] * column.z;
			sum += a[3][r] * column.w;
			result[c][r] = sum;
		}
	}
#endif
	return result;
}

/// A 3 by 3 matrix that the pose of a bone keeps while it combines turns. Its operations give the same bits as
/// Multiply, Transpose, Lerp and NormaliseRows. On x86, each row is in four lanes and the fourth lane is not used. Each
/// lane does the same products and sums in the same order as the code for one number. Thus each lane rounds as that code.
/// A load reads only the nine numbers of the matrix and a store writes only these nine numbers.
class TurnRows
{
public:
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE static TurnRows Load(const Matrix& m)
	{
		TurnRows rows;
#if defined(OPENBLACK_SKELETAL_SSE)
		for (size_t r = 0; r < 3; ++r)
		{
			rows._rows[r].lanes = LoadRow(m[r]);
		}
#else
		rows._rows = m;
#endif
		return rows;
	}

	[[nodiscard]] OPENBLACK_SKELETAL_INLINE Matrix ToMatrix() const
	{
#if defined(OPENBLACK_SKELETAL_SSE)
		Matrix m;
		for (size_t r = 0; r < 3; ++r)
		{
			StoreRow(m[r], _rows[r].lanes);
		}
		return m;
#else
		return _rows;
#endif
	}

	/// Row vector product a * b, as Multiply
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE friend TurnRows Multiply(const TurnRows& a, const TurnRows& b)
	{
#if defined(OPENBLACK_SKELETAL_SSE)
		TurnRows result;
		for (size_t r = 0; r < 3; ++r)
		{
			const auto row = a._rows[r].lanes;
			auto sum = _mm_mul_ps(_mm_shuffle_ps(row, row, _MM_SHUFFLE(0, 0, 0, 0)), b._rows[0].lanes);
			sum = _mm_add_ps(sum, _mm_mul_ps(_mm_shuffle_ps(row, row, _MM_SHUFFLE(1, 1, 1, 1)), b._rows[1].lanes));
			sum = _mm_add_ps(sum, _mm_mul_ps(_mm_shuffle_ps(row, row, _MM_SHUFFLE(2, 2, 2, 2)), b._rows[2].lanes));
			result._rows[r].lanes = sum;
		}
		return result;
#else
		return FromMatrix(skeletal_animation::Multiply(a._rows, b._rows));
#endif
	}

	/// The rows become the columns, as Transpose
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE friend TurnRows Transpose(const TurnRows& m)
	{
#if defined(OPENBLACK_SKELETAL_SSE)
		// The rows (a0 a1 a2), (b0 b1 b2) and (c0 c1 c2) become (a0 b0 c0), (a1 b1 c1) and (a2 b2 c2)
		const auto ab01 = _mm_unpacklo_ps(m._rows[0].lanes, m._rows[1].lanes);
		const auto ab23 = _mm_unpackhi_ps(m._rows[0].lanes, m._rows[1].lanes);
		const auto c = m._rows[2].lanes;
		TurnRows result;
		result._rows[0].lanes = _mm_shuffle_ps(ab01, c, _MM_SHUFFLE(3, 0, 1, 0));
		result._rows[1].lanes = _mm_shuffle_ps(ab01, c, _MM_SHUFFLE(3, 1, 3, 2));
		result._rows[2].lanes = _mm_shuffle_ps(ab23, c, _MM_SHUFFLE(3, 2, 1, 0));
		return result;
#else
		return FromMatrix(skeletal_animation::Transpose(m._rows));
#endif
	}

	/// a moved towards b by t, element by element, as Lerp
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE friend TurnRows Lerp(const TurnRows& a, const TurnRows& b, float t)
	{
#if defined(OPENBLACK_SKELETAL_SSE)
		const auto by = _mm_set1_ps(t);
		TurnRows result;
		for (size_t r = 0; r < 3; ++r)
		{
			result._rows[r].lanes =
			    _mm_add_ps(_mm_mul_ps(_mm_sub_ps(b._rows[r].lanes, a._rows[r].lanes), by), a._rows[r].lanes);
		}
		return result;
#else
		return FromMatrix(skeletal_animation::Lerp(a._rows, b._rows, t));
#endif
	}

	/// Each row made unit length again, as NormaliseRows
	[[nodiscard]] OPENBLACK_SKELETAL_INLINE friend TurnRows NormaliseRows(const TurnRows& m)
	{
#if defined(OPENBLACK_SKELETAL_SSE)
		TurnRows result;
		for (size_t r = 0; r < 3; ++r)
		{
			const auto row = m._rows[r].lanes;
			// The squares add from x to z, as in the code for one number
			const auto squares = _mm_mul_ps(row, row);
			auto sum = _mm_add_ss(squares, _mm_shuffle_ps(squares, squares, _MM_SHUFFLE(1, 1, 1, 1)));
			sum = _mm_add_ss(sum, _mm_shuffle_ps(squares, squares, _MM_SHUFFLE(2, 2, 2, 2)));
			const auto length = _mm_sqrt_ss(sum);
			result._rows[r].lanes = _mm_comigt_ss(length, _mm_setzero_ps()) != 0
			                            ? _mm_div_ps(row, _mm_shuffle_ps(length, length, _MM_SHUFFLE(0, 0, 0, 0)))
			                            : row;
		}
		return result;
#else
		return FromMatrix(skeletal_animation::NormaliseRows(m._rows));
#endif
	}

private:
#if defined(OPENBLACK_SKELETAL_SSE)
	/// The three numbers of a row in the first three lanes, and zero in the fourth lane
	OPENBLACK_SKELETAL_INLINE static __m128 LoadRow(const std::array<float, 3>& row)
	{
		const auto xy = _mm_loadl_pi(_mm_setzero_ps(), reinterpret_cast<const __m64*>(row.data()));
		return _mm_movelh_ps(xy, _mm_load_ss(&row[2]));
	}
	OPENBLACK_SKELETAL_INLINE static void StoreRow(std::array<float, 3>& row, __m128 value)
	{
		_mm_storel_pi(reinterpret_cast<__m64*>(row.data()), value);
		_mm_store_ss(&row[2], _mm_movehl_ps(value, value));
	}
	/// One row in four lanes. GCC ignores the attributes of __m128 in a template argument, thus the array keeps rows in
	/// this struct and not __m128. The struct has the size and the alignment of __m128.
	struct Row
	{
		__m128 lanes;
	};
	static_assert(sizeof(Row) == sizeof(__m128) && alignof(Row) == alignof(__m128));
	std::array<Row, 3> _rows {};
#else
	OPENBLACK_SKELETAL_INLINE static TurnRows FromMatrix(const Matrix& m)
	{
		TurnRows rows;
		rows._rows = m;
		return rows;
	}
	Matrix _rows {};
#endif
};

/// The keyframe turns of animations, each turn made one time. A turn comes only from its three angles, thus a kept turn
/// has the same bits as a new one. The store keeps the turns of a frame while the angles of the frame stay the same. It
/// compares the bits of the angles each time, so an animation that changes or that takes the memory of another animation
/// gets new turns. The contents of an animation with a mark do not change, so the store does not compare the angles of a
/// frame again while the mark stays the same.
class KeyframeTurns
{
public:
	/// The turns of the turned bones of one frame of an animation, in the order of its turned bones. With mirrored, the
	/// turns of the angles that play left to right. The span stays valid until the next call for the same animation
	/// with another count of frames, or until Trim removes the store.
	[[nodiscard]] std::span<const Matrix> Of(const Animation& animation, size_t frame, bool mirrored);
	/// Counts the calls. At the end of each window of k_TrimsAWindow calls, it removes the turns of the animations that
	/// no call of Of used in that window. Thus the turns of a blend or a copy that the game deleted do not stay in the
	/// store. Call it only when no span from Of is in use.
	void Trim();
	[[nodiscard]] size_t Size() const { return _animations.size(); }

	/// The value of a joint table for a bone that the list of bones does not have
	static constexpr uint32_t k_NoJoint = 0xFFFFFFFF;
	/// The tables of where each bone of a skeleton is in the lists of the bones that an animation turns and moves
	struct JointTables
	{
		std::span<const uint32_t> rotated;
		std::span<const uint32_t> translated;
	};
	/// The joint tables of an animation for a skeleton of a count of bones. Each entry is the last place of the bone in
	/// the list, or k_NoJoint. The store keeps the tables only for an animation with a mark, because the contents of a
	/// marked animation do not change. None for an animation with no mark. The spans stay valid until the next call for
	/// the same animation with another count of bones, or until Trim removes the store.
	[[nodiscard]] std::optional<JointTables> JointsOf(const Animation& animation, size_t count);

	/// The calls of Trim in one window
	static constexpr uint32_t k_TrimsAWindow = 4096;

private:
	struct FrameTurns
	{
		/// The angles of the frame when the store made its turns
		std::vector<glm::vec3> angles;
		/// The mark of the animation when the store last found these angles in it, zero for no mark
		uint64_t mark {0};
		std::vector<Matrix> turns;
		std::vector<Matrix> mirroredTurns;
	};
	/// The turns of one animation, at the place that the animation keeps
	struct AnimationTurns
	{
		/// The address of the animation that has this place
		const Animation* animation {nullptr};
		std::vector<FrameTurns> frames;
		/// The window in which a call of Of last used these turns
		uint32_t used {0};
		/// The joint tables, the mark of the animation when the store made them, and their count of bones
		std::vector<uint32_t> rotatedJoints;
		std::vector<uint32_t> translatedJoints;
		uint64_t jointsMark {0};
		size_t jointsCount {0};
	};
	/// The turns of an animation at the place that the animation keeps, which the store marks as used in this window
	[[nodiscard]] AnimationTurns& PlaceOf(const Animation& animation);
	std::vector<AnimationTurns> _animations;
	/// The number of the window now, and the calls of Trim in it
	uint32_t _window {0};
	uint32_t _trims {0};
	/// The place of each address. The store looks here only for an animation that does not know its place.
	std::unordered_map<const Animation*, uint32_t> _placeOf;
};

/// The two keyframes around a time and how far between them it is. Cycles wrap from their last frame to the first,
/// pose ranges end on their last frame.
struct FrameSpan
{
	size_t from;
	size_t to;
	float t;
};
[[nodiscard]] FrameSpan FindFrames(const Animation& animation, uint32_t timeMs);

/// The bones' poses at a time of a cycle: the bones it moves follow its keyframes, all others take the first frame of
/// the stand animation. Keyframe rotations are in the rest pose's space; each bone's own is relative to its parent's
/// rest rotation.
///
/// Given a mirror (see MirrorJoints), the animation plays left to right: the pose is reflected across the body, as
/// MirrorPoses does.
///
/// Given a store of keyframe turns, the turns come from the store. The pose has the same bits with and without it.
[[nodiscard]] std::vector<Pose> SampleCycle(const Animation& animation, const Animation& stand, uint32_t timeMs,
                                            const Skeleton& skeleton, std::span<const uint32_t> mirror = {},
                                            KeyframeTurns* turns = nullptr);

/// The memory that the pose functions use for their steps. Give the same buffers to each call, so that a call after the
/// first gets no memory from the heap.
struct PoseBuffers
{
	std::vector<Matrix> world;
	std::vector<glm::vec3> place;
	std::vector<Matrix> mirroredWorld;
	std::vector<glm::vec3> mirroredPlace;
	std::vector<glm::mat4> placed;
	std::vector<glm::mat4> sum;
};

/// The same pose as SampleCycle gives, written into poses. The buffers keep the memory of the steps.
void SampleCycle(std::vector<Pose>& poses, const Animation& animation, const Animation& stand, uint32_t timeMs,
                 const Skeleton& skeleton, std::span<const uint32_t> mirror, KeyframeTurns* turns, PoseBuffers& buffers);

/// The places in the mesh's space of some bones at a time of a cycle, with the same bits as SampleCycle and
/// ComposeBoneMatrices give them with no mirror. It finds only the poses of these bones and the bones that they hang
/// from. None for a bone that is not in the skeleton.
[[nodiscard]] std::vector<std::optional<glm::vec3>> BonePlacesInCycle(const Animation& animation, const Animation& stand,
                                                                      uint32_t timeMs, const Skeleton& skeleton,
                                                                      std::span<const uint32_t> bones,
                                                                      KeyframeTurns* turns = nullptr);

/// Poses reflected across the body's x = 0 plane: each bone bends away from its rest pose as its mirror bone did,
/// reflected, and stands where its mirror bone stood, reflected. Whatever frames the bones' own rest poses are in, the
/// body as drawn is the exact mirror image of the unmirrored one, for a skeleton whose rest pose is symmetric.
[[nodiscard]] std::vector<Pose> MirrorPoses(std::span<const Pose> poses, const Skeleton& skeleton,
                                            std::span<const uint32_t> mirror);
/// The same reflection as MirrorPoses, done on the poses in place. The buffers keep the memory of the steps.
void MirrorPoses(std::span<Pose> poses, const Skeleton& skeleton, std::span<const uint32_t> mirror, PoseBuffers& buffers);

/// Poses summed by weight, rotation matrices and translations element by element, as animations playing together
/// (walking into running, say) are. The weights are expected to add up to 1.
[[nodiscard]] std::vector<Pose> WeightedSum(std::span<const std::vector<Pose>> poses, std::span<const float> weights);

/// Poses summed by weight in the mesh's space, as the game blends the animations a creature plays together (walking
/// into running, reaching, catching): each animation's bones are placed in the mesh's space, their matrices summed
/// element by element by weight, and the sum made relative to the parents again. The weights are expected to add up
/// to 1.
[[nodiscard]] std::vector<Pose> WeightedSumInMeshSpace(std::span<const std::vector<Pose>> poses, std::span<const float> weights,
                                                       std::span<const uint32_t> parents);
/// The same sum as WeightedSumInMeshSpace, written into sum. The buffers keep the memory of the steps.
void WeightedSumInMeshSpace(std::vector<Pose>& sum, std::span<const std::vector<Pose>> poses, std::span<const float> weights,
                            std::span<const uint32_t> parents, PoseBuffers& buffers);

/// Plays an animation on top of poses: each bone it moves is turned and moved by how far its keyframes at the time are
/// from a reference keyframe of the same animation. Turning the head to look about, the face's expressions and
/// gestures such as nodding are layered this way. A mirror flips the layer as SampleCycle does.
void AddLayer(std::vector<Pose>& poses, const Animation& layer, uint32_t timeMs, size_t referenceFrame,
              const Skeleton& skeleton, std::span<const uint32_t> mirror = {}, KeyframeTurns* turns = nullptr);
/// The same as AddLayer, at one keyframe of the layer with no blend between keyframes. A frame past the last keyframe
/// gives the last keyframe.
void AddLayerAtFrame(std::vector<Pose>& poses, const Animation& layer, size_t frame, size_t referenceFrame,
                     const Skeleton& skeleton, KeyframeTurns* turns = nullptr);

/// Sets the bones an animation moves to its pose at a time, in place. The bones it doesn't move keep their poses, or,
/// given a fill animation, take its first frame where it moves them: the advisors' stand pose under the rest of their
/// clips. Given a mirror (see MirrorJoints), the animation plays left to right: each bone that it turns gives its turn to
/// its mirror bone, reflected across the body. Then only turns are set, and no fill is used.
void SetLayer(std::vector<Pose>& poses, const Animation& animation, uint32_t timeMs, const Skeleton& skeleton,
              const Animation* fill = nullptr, std::span<const uint32_t> mirror = {}, KeyframeTurns* turns = nullptr);

/// Two animations set over the same poses, each without a fill, and blended by t in the mesh's space, every element of
/// each bone's matrix moved from the first towards the second, then made relative to the parents again
void BlendLayers(std::vector<Pose>& poses, const Animation& first, uint32_t firstTimeMs, const Animation& second,
                 uint32_t secondTimeMs, float t, const Skeleton& skeleton);

/// Poses relative to their parents again from bone matrices in the mesh's space, as ComposeBoneMatrices gives them
[[nodiscard]] std::vector<Pose> PosesFromBoneMatrices(std::span<const glm::mat4> matrices, std::span<const uint32_t> parents);
/// The same, written into poses that the caller keeps
void PosesFromBoneMatrices(std::span<const glm::mat4> matrices, std::span<const uint32_t> parents, std::vector<Pose>& poses);

/// Each bone's mirror bone across the body's x = 0 plane in the rest pose: a left leg's right leg, a bone along the
/// middle itself. Bones are paired when each is where the other would be reflected; any without a clear partner keep
/// their own place.
[[nodiscard]] std::vector<uint32_t> MirrorJoints(std::span<const glm::mat4> rest);

/// The matrices in the mesh's space of the bones posed, in the form L3DMesh::GetBoneMatrices gives the rest pose
[[nodiscard]] std::vector<glm::mat4> ComposeBoneMatrices(std::span<const Pose> poses, std::span<const uint32_t> parents);
/// The same, written into matrices that the caller keeps. The caller can then use their memory again.
void ComposeBoneMatrices(std::span<const Pose> poses, std::span<const uint32_t> parents, std::vector<glm::mat4>& matrices);

/// An animation of a .cbn or .hbn file
[[nodiscard]] Animation FromMorph(const morph::Animation& source);
} // namespace openblack::skeletal_animation
