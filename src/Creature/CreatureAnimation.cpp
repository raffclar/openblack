/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureAnimation.h"

#include <cmath>

#include <algorithm>
#include <iterator>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>

#include "Common/X87Vector.h"

using namespace openblack;
using namespace openblack::skeletal_animation;

namespace
{
/// The time constant breathing settles back to its resting period with, and the one it changes to any other with
constexpr float k_BreathRestSeconds = 10.0f;
constexpr float k_BreathChangeSeconds = 0.5f;
/// Breathing is five seconds at size 1, by the square root of the size
constexpr float k_BreathSecondsAtSizeOne = 5.0f;
/// When a walk starts, breathing is this fast at size 1, at a walk or at the run speed
constexpr float k_WalkBreathSecondsAtSizeOne = 3.0f;
constexpr float k_RunBreathSecondsAtSizeOne = 1.4f;

/// Where each bone is in a list of the bones an animation moves, or nothing for those it doesn't
std::vector<std::optional<size_t>> JointSlots(const std::vector<uint32_t>& joints)
{
	if (joints.empty())
	{
		return {};
	}
	// The list gets its full length one time: one more than the highest bone
	std::vector<std::optional<size_t>> slots(static_cast<size_t>(std::ranges::max(joints)) + 1);
	for (size_t i = 0; i < joints.size(); ++i)
	{
		slots[joints[i]] = i;
	}
	return slots;
}

std::optional<size_t> SlotOf(const std::vector<std::optional<size_t>>& slots, uint32_t joint)
{
	return joint < slots.size() ? slots[joint] : std::nullopt;
}

/// The rotation and translation a stand gives a bone in its first frame, when it moves that bone
struct StandPose
{
	std::vector<std::optional<size_t>> rotated;
	std::vector<std::optional<size_t>> translated;
	const Animation* stand;

	explicit StandPose(const Animation* animation)
	    : stand(animation)
	{
		if (stand != nullptr)
		{
			rotated = JointSlots(stand->rotatedJoints);
			translated = JointSlots(stand->translatedJoints);
		}
	}

	[[nodiscard]] std::optional<glm::vec3> Euler(uint32_t joint) const
	{
		const auto slot = SlotOf(rotated, joint);
		if (!slot || stand->frames.empty())
		{
			return std::nullopt;
		}
		return stand->frames.front().eulerAngles[*slot];
	}

	[[nodiscard]] std::optional<glm::vec3> Translation(uint32_t joint) const
	{
		const auto slot = SlotOf(translated, joint);
		if (!slot || stand->frames.empty())
		{
			return std::nullopt;
		}
		return stand->frames.front().translations[*slot];
	}
};

/// One side of a blend, ready to look its bones up
struct Side
{
	const Animation* animation;
	StandPose stand;
	float weight;
	std::vector<std::optional<size_t>> rotated;
	std::vector<std::optional<size_t>> translated;
	/// The frame turns of the animation that the side made, when the term gave none
	std::vector<Matrix> ownTurns;
	std::span<const Matrix> turns;

	explicit Side(const creature_animation::BlendTerm& term)
	    : animation(term.animation != nullptr && !term.animation->frames.empty() ? term.animation : nullptr)
	    , stand(term.stand)
	    , weight(term.weight)
	{
		if (animation != nullptr)
		{
			rotated = JointSlots(animation->rotatedJoints);
			translated = JointSlots(animation->translatedJoints);
			if (term.turns.empty())
			{
				ownTurns = creature_animation::FrameTurns(*animation);
				turns = ownTurns;
			}
			else
			{
				turns = term.turns;
			}
		}
	}
	/// The turns can point into the own matrices of the side, so a side does not move
	Side(const Side&) = delete;
	Side& operator=(const Side&) = delete;

	[[nodiscard]] size_t Frame(size_t frame) const { return std::min(frame, animation->frames.size() - 1); }

	/// The turn of a joint that this side does not animate: its stand's turn, the same in every frame, or the base's
	/// turn of the frame when the stand does not turn the joint either. Nothing when the side animates the joint.
	struct FixedTurn
	{
		std::optional<Matrix> stand;
	};
	[[nodiscard]] std::optional<FixedTurn> Fixed(uint32_t joint) const
	{
		if (animation != nullptr && SlotOf(rotated, joint).has_value())
		{
			return std::nullopt;
		}
		const auto euler = stand.Euler(joint);
		return FixedTurn {.stand = euler ? std::optional(RotationYXZ(*euler)) : std::nullopt};
	}

	/// The turn of the joint in the frame: the side's own turn when it animates the joint, else the fixed turn
	[[nodiscard]] Matrix Rotation(uint32_t joint, size_t frame, const Matrix& base, const std::optional<FixedTurn>& fixed) const
	{
		if (!fixed.has_value())
		{
			return turns[(Frame(frame) * animation->rotatedJoints.size()) + *SlotOf(rotated, joint)];
		}
		return fixed->stand.value_or(base);
	}

	[[nodiscard]] glm::vec3 Translation(uint32_t joint, size_t frame, const glm::vec3& base) const
	{
		if (const auto slot = animation != nullptr ? SlotOf(translated, joint) : std::nullopt)
		{
			return animation->frames[Frame(frame)].translations[*slot];
		}
		return stand.Translation(joint).value_or(base);
	}
};
} // namespace

std::vector<Matrix> creature_animation::FrameTurns(const Animation& animation)
{
	std::vector<Matrix> turns;
	turns.reserve(animation.frames.size() * animation.rotatedJoints.size());
	for (const auto& frame : animation.frames)
	{
		for (size_t i = 0; i < animation.rotatedJoints.size(); ++i)
		{
			turns.push_back(RotationYXZ(frame.eulerAngles[i]));
		}
	}
	return turns;
}

Animation creature_animation::AdjustFromStand(const Animation& animation, const Animation& baseStand,
                                              const Animation& variantStand)
{
	return AdjustFromStand(animation, FrameTurns(animation), baseStand, variantStand);
}

Animation creature_animation::AdjustFromStand(const Animation& animation, std::span<const Matrix> turns,
                                              const Animation& baseStand, const Animation& variantStand)
{
	const StandPose base(&baseStand);
	const StandPose variant(&variantStand);
	auto adjusted = animation;
	// The turn from the base's stand to the variant's stand is the same in every frame, so each joint finds it once
	std::vector<std::pair<Matrix, Matrix>> standTurns;
	standTurns.reserve(adjusted.rotatedJoints.size());
	for (const auto joint : adjusted.rotatedJoints)
	{
		const auto from = base.Euler(joint);
		const auto to = variant.Euler(joint);
		standTurns.emplace_back(from ? Transpose(RotationYXZ(*from)) : k_Identity, to ? RotationYXZ(*to) : k_Identity);
	}
	const auto joints = adjusted.rotatedJoints.size();
	for (size_t f = 0; f < adjusted.frames.size(); ++f)
	{
		auto& frame = adjusted.frames[f];
		for (size_t i = 0; i < joints; ++i)
		{
			const auto& [inverseFrom, toRotation] = standTurns[i];
			frame.eulerAngles[i] = EulerYXZ(Multiply(Multiply(turns[(f * joints) + i], inverseFrom), toRotation));
		}
		for (size_t i = 0; i < adjusted.translatedJoints.size(); ++i)
		{
			const auto joint = adjusted.translatedJoints[i];
			frame.translations[i] +=
			    variant.Translation(joint).value_or(glm::vec3(0.0f)) - base.Translation(joint).value_or(glm::vec3(0.0f));
		}
	}
	return adjusted;
}

Animation creature_animation::Blend(const Animation& base, const Animation& baseStand, const BlendTerm& evilGood,
                                    const BlendTerm& thinFat)
{
	if (evilGood.weight == 0.0f && thinFat.weight == 0.0f)
	{
		return base;
	}
	return Blend(base, FrameTurns(base), baseStand, evilGood, thinFat);
}

Animation creature_animation::Blend(const Animation& base, std::span<const Matrix> baseTurns, const Animation& baseStand,
                                    const BlendTerm& evilGood, const BlendTerm& thinFat)
{
	if (evilGood.weight == 0.0f && thinFat.weight == 0.0f)
	{
		return base;
	}
	const Side a(evilGood);
	const Side b(thinFat);
	const StandPose standOfBase(&baseStand);
	const auto baseRotated = JointSlots(base.rotatedJoints);
	const auto baseTranslated = JointSlots(base.translatedJoints);

	// The blend moves each bone that the base or a variant moves, in the order of the bones. For a bone that the base
	// does not move, the base side is the first frame of the base's stand.
	const auto joined = [](const std::vector<uint32_t>& own, const Side& first, const Side& second, auto joints,
	                       auto standHas) {
		std::vector<uint32_t> all = own;
		for (const auto* side : {&first, &second})
		{
			if (side->animation != nullptr)
			{
				std::ranges::copy_if(joints(*side->animation), std::back_inserter(all), standHas);
			}
		}
		std::ranges::sort(all);
		const auto [from, to] = std::ranges::unique(all);
		all.erase(from, to);
		return all;
	};
	const auto rotatedOf = [](const Animation& animation) -> const std::vector<uint32_t>& { return animation.rotatedJoints; };
	const auto translatedOf = [](const Animation& animation) -> const std::vector<uint32_t>& {
		return animation.translatedJoints;
	};

	auto blended = base;
	blended.rotatedJoints = joined(base.rotatedJoints, a, b, rotatedOf,
	                               [&standOfBase](uint32_t joint) { return standOfBase.Euler(joint).has_value(); });
	blended.translatedJoints = joined(base.translatedJoints, a, b, translatedOf,
	                                  [&standOfBase](uint32_t joint) { return standOfBase.Translation(joint).has_value(); });

	// The turns of the joints that a side does not animate, and of the base's stand, are the same in every frame, so
	// each joint finds them once
	struct JointTurns
	{
		std::optional<size_t> baseSlot;
		Matrix standOfBase;
		std::optional<Side::FixedTurn> a;
		std::optional<Side::FixedTurn> b;
	};
	std::vector<JointTurns> fixed;
	fixed.reserve(blended.rotatedJoints.size());
	for (const auto joint : blended.rotatedJoints)
	{
		const auto slot = SlotOf(baseRotated, joint);
		fixed.push_back({.baseSlot = slot,
		                 .standOfBase = slot ? k_Identity : RotationYXZ(*standOfBase.Euler(joint)),
		                 .a = a.Fixed(joint),
		                 .b = b.Fixed(joint)});
	}
	for (size_t f = 0; f < blended.frames.size(); ++f)
	{
		const auto& source = base.frames[f];
		auto& frame = blended.frames[f];
		frame.eulerAngles.resize(blended.rotatedJoints.size());
		frame.translations.resize(blended.translatedJoints.size());
		for (size_t i = 0; i < blended.rotatedJoints.size(); ++i)
		{
			const auto joint = blended.rotatedJoints[i];
			const auto& turns = fixed[i];
			const auto& rotation =
			    turns.baseSlot ? baseTurns[(f * base.rotatedJoints.size()) + *turns.baseSlot] : turns.standOfBase;
			const auto towardsA = a.Rotation(joint, f, rotation, turns.a);
			const auto towardsB = b.Rotation(joint, f, rotation, turns.b);
			Matrix result {};
			for (size_t r = 0; r < 3; ++r)
			{
				for (size_t c = 0; c < 3; ++c)
				{
					// The two pulls add first, then the base
					const auto value = rotation.at(r).at(c);
					result.at(r).at(c) =
					    (((towardsA.at(r).at(c) - value) * a.weight) + ((towardsB.at(r).at(c) - value) * b.weight)) + value;
				}
			}
			frame.eulerAngles[i] = EulerYXZ(result);
		}
		for (size_t i = 0; i < blended.translatedJoints.size(); ++i)
		{
			const auto joint = blended.translatedJoints[i];
			const auto slot = SlotOf(baseTranslated, joint);
			const auto translation = slot ? source.translations[*slot] : *standOfBase.Translation(joint);
			frame.translations[i] = (((a.Translation(joint, f, translation) - translation) * a.weight) +
			                         ((b.Translation(joint, f, translation) - translation) * b.weight)) +
			                        translation;
		}
	}
	return blended;
}

glm::vec3 creature_animation::BlendMoves(const glm::vec3& from, const glm::vec3& to, float weight)
{
	// Each length adds the squares from z to x
	const auto fromLength = x87::LengthZyx(from);
	const auto length = fromLength + ((x87::LengthZyx(to) - fromLength) * weight);
	const auto move = from + ((to - from) * weight);
	return move == glm::vec3(0.0f) ? move : move * (length / x87::LengthZyx(move));
}

Animation creature_animation::StartPairBlend(const Animation& from, const Animation& to, float weight)
{
	if (from.frames.empty() || to.frames.empty())
	{
		return from;
	}

	// The bones either moves, in order
	const auto joined = [](std::vector<uint32_t> a, const std::vector<uint32_t>& b) {
		a.insert(a.end(), b.begin(), b.end());
		std::ranges::sort(a);
		const auto [first, last] = std::ranges::unique(a);
		a.erase(first, last);
		return a;
	};

	Animation blended {
	    .duration = static_cast<uint32_t>(
	        std::nearbyint(static_cast<float>(from.duration) +
	                       ((static_cast<float>(to.duration) - static_cast<float>(from.duration)) * weight))),
	    .looping = from.looping,
	    .rotatedJoints = joined(from.rotatedJoints, to.rotatedJoints),
	    .translatedJoints = joined(from.translatedJoints, to.translatedJoints),
	    .frames = {},
	    .displacement = BlendMoves(from.displacement, to.displacement, weight),
	};
	blended.frames.resize(from.frames.size());
	return blended;
}

bool creature_animation::HasPairFrame(const Animation& blended, size_t frame)
{
	// A keyframe with values has one angle for each turned bone and one place for each moved bone. When the blend has no
	// such bones, the empty keyframe is the blended keyframe.
	const auto& values = blended.frames.at(frame);
	return values.eulerAngles.size() == blended.rotatedJoints.size() &&
	       values.translations.size() == blended.translatedJoints.size();
}

bool creature_animation::BlendPairFrames(Animation& blended, const Animation& from, const Animation& to, const Animation& stand,
                                         float weight, std::span<const size_t> frames)
{
	if (from.frames.empty() || to.frames.empty())
	{
		return false;
	}
	const auto missing = [&blended](size_t f) { return f < blended.frames.size() && !HasPairFrame(blended, f); };
	if (std::ranges::none_of(frames, missing))
	{
		return false;
	}
	const StandPose standPose(&stand);
	const auto fromRotated = JointSlots(from.rotatedJoints);
	const auto toRotated = JointSlots(to.rotatedJoints);
	const auto fromTranslated = JointSlots(from.translatedJoints);
	const auto toTranslated = JointSlots(to.translatedJoints);

	const auto rotationOf = [&standPose](const Animation& animation, const std::vector<std::optional<size_t>>& slots,
	                                     size_t frame, uint32_t joint) {
		if (const auto slot = SlotOf(slots, joint))
		{
			return RotationYXZ(animation.frames[frame].eulerAngles[*slot]);
		}
		return RotationYXZ(standPose.Euler(joint).value_or(glm::vec3(0.0f)));
	};
	const auto translationOf = [&standPose](const Animation& animation, const std::vector<std::optional<size_t>>& slots,
	                                        size_t frame, uint32_t joint) {
		if (const auto slot = SlotOf(slots, joint))
		{
			return animation.frames[frame].translations[*slot];
		}
		return standPose.Translation(joint).value_or(glm::vec3(0.0f));
	};

	for (const auto f : frames)
	{
		// The list can name a keyframe two times, as the two keyframes of a blend that has one keyframe
		if (!missing(f))
		{
			continue;
		}
		const auto g = std::min(f, to.frames.size() - 1);
		auto& frame = blended.frames[f];
		frame.eulerAngles.clear();
		frame.eulerAngles.reserve(blended.rotatedJoints.size());
		for (const auto joint : blended.rotatedJoints)
		{
			frame.eulerAngles.push_back(
			    EulerYXZ(Lerp(rotationOf(from, fromRotated, f, joint), rotationOf(to, toRotated, g, joint), weight)));
		}
		frame.translations.clear();
		frame.translations.reserve(blended.translatedJoints.size());
		for (const auto joint : blended.translatedJoints)
		{
			const auto a = translationOf(from, fromTranslated, f, joint);
			const auto b = translationOf(to, toTranslated, g, joint);
			frame.translations.push_back(((b - a) * weight) + a);
		}
	}
	return true;
}

Animation creature_animation::BlendPair(const Animation& from, const Animation& to, const Animation& stand, float weight)
{
	auto blended = StartPairBlend(from, to, weight);
	if (from.frames.empty() || to.frames.empty())
	{
		return blended;
	}
	std::vector<size_t> frames(blended.frames.size());
	std::iota(frames.begin(), frames.end(), size_t {0});
	BlendPairFrames(blended, from, to, stand, weight, frames);
	return blended;
}

std::vector<glm::mat4> creature_animation::BlendRest(std::span<const glm::mat4> base, std::span<const glm::mat4> evilGood,
                                                     float evilGoodWeight, std::span<const glm::mat4> thinFat,
                                                     float thinFatWeight)
{
	std::vector<glm::mat4> blended(base.begin(), base.end());
	for (size_t i = 0; i < blended.size(); ++i)
	{
		const auto towardsA = i < evilGood.size() ? evilGood[i] : base[i];
		const auto towardsB = i < thinFat.size() ? thinFat[i] : base[i];
		// The rotation and the translation, as the game's twelve numbers
		for (glm::length_t c = 0; c < 4; ++c)
		{
			for (glm::length_t r = 0; r < 3; ++r)
			{
				// The two pulls add first, then the base
				const auto value = base[i][c][r];
				blended[i][c][r] =
				    ((evilGoodWeight * (towardsA[c][r] - value)) + (thinFatWeight * (towardsB[c][r] - value))) + value;
			}
		}
	}
	return blended;
}

float creature_animation::BreathPeriod(float size)
{
	// The game divides by the inverse of the square root
	return k_BreathSecondsAtSizeOne / (1.0f / std::sqrt(std::max(size, 0.0f)));
}

float creature_animation::WalkBreathPeriod(float size, bool running)
{
	const auto atSizeOne = running ? k_RunBreathSecondsAtSizeOne : k_WalkBreathSecondsAtSizeOne;
	return atSizeOne / (1.0f / std::sqrt(std::max(size, 0.0f)));
}

float creature_animation::AdvanceBreath(float phase, float seconds, float period)
{
	if (period <= 0.0f)
	{
		return phase;
	}
	const auto next = phase + (seconds / period);
	return next - std::floor(next);
}

float creature_animation::EaseBreathPeriod(float current, float target, float restingPeriod, float turnSeconds)
{
	if (current <= 0.0f)
	{
		return target;
	}
	// Exactly the resting period, as the creature stopping sets it, calms slowly; anything else is taken up quickly
	const auto seconds = target == restingPeriod ? k_BreathRestSeconds : k_BreathChangeSeconds;
	// A whole number of turns, truncated
	const auto turns = turnSeconds > 0.0f ? static_cast<int32_t>(seconds / turnSeconds) : 1;
	return current + ((target - current) / static_cast<float>(std::max(turns, 1)));
}

uint32_t creature_animation::BreathTime(float phase, uint32_t duration)
{
	if (duration == 0)
	{
		return 0;
	}
	const auto time = static_cast<uint32_t>(std::max(phase, 0.0f) * static_cast<float>(duration));
	return std::min(time, duration - 1);
}

float creature_animation::StandShare(float phase, uint32_t duration)
{
	if (duration == 0)
	{
		return 0.0f;
	}
	// Two whole numbers, so the float divide gives the same share as the game
	return static_cast<float>(BreathTime(phase, duration)) / static_cast<float>(duration);
}
