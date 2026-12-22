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
#include <functional>
#include <span>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "Enums.h"

/// The looks of the marks that the scripts of Creature Isle put on a creature with SET_OBJECT_TATTOO. The mark of the
/// Brotherhood is a gold band on an arm or a leg. The mark of a fighter is a light on each hand, which leaves a trail of
/// lights behind the hand. These rules are pure: the renderer keeps the state of each creature and draws it.
namespace openblack::creature_mark_looks
{

/// The marks that a creature shows now
struct Shown
{
	bool band {false};
	bool handLights {false};

	bool operator==(const Shown&) const = default;
};
/// An invisible creature that fizzed out further than this shows no marks
inline constexpr float k_HiddenFizz = 0.25f;
/// The marks that a creature shows. The fighter mark shows only while the creature is in the duel of a fight. The mark
/// of the fighter that always shows needs no fight. `marks` has the bits of script::isle_marks.
[[nodiscard]] Shown ShownMarks(uint8_t marks, bool inDuel, bool invisible, float fizz) noexcept;

/// The model of the band, Data/Misc/fille.l3d. Only the data of Creature Isle has it.
inline constexpr entt::id_type k_BandMeshId = entt::hashed_string("creature/band");

/// The limb that the band is on
enum class Limb : uint8_t
{
	RightHand,
	LeftHand,
	LeftFoot,
};

/// Where the band is on a species. The band takes the axes of the bone before the end bone of the limb. Its point is
/// between two bones, and it can move from there along its own axes.
struct Band
{
	Limb limb {Limb::RightHand};
	/// The second bone of the point: this many bones before the end bone of the limb
	uint32_t otherBonesBack {0};
	/// How much of the point comes from the bone before the end bone, and how much from the second bone
	float limbShare {0.3f};
	float otherShare {0.7f};
	/// The size of the band, in parts of the usual size
	float size {1.0f};
	/// How far the band moves along its up axis and along its back axis, for each unit of the size of the creature
	float up {0.0f};
	float back {0.0f};
};
/// The band of a species
[[nodiscard]] Band BandOf(CreatureType species) noexcept;

/// The band is this many times the size that the creature shows
inline constexpr float k_BandScale = 4.0f;
/// The matrix of the model of the band: `limb` is the world matrix of the bone before the end bone, and `other` is the
/// point of the second bone. The back axis of the model is in mirror image.
[[nodiscard]] glm::mat4 BandMatrix(const Band& band, const glm::mat4& limb, const glm::vec3& other, float creatureSize);

/// One light of the hands, as the frame draws it
struct Light
{
	glm::vec3 position {0.0f};
	float halfWidth {0.0f};
	float roll {0.0f};
	/// The alpha of 255. The colour is white.
	uint8_t alpha {0};

	bool operator==(const Light&) const = default;
};
/// The cell of the misc sheet that the lights show, and the number of cells in each row of the sheet
inline constexpr int k_LightCell = 58;
inline constexpr int k_LightCellsPerRow = 8;

/// A number between two limits, from a source that is not synced
using Random = std::function<float(float low, float high)>;

/// The lights on the hands of a creature: one light on each hand, and the trails that the hands leave
class HandLights
{
public:
	/// The two lights of the hands, then the lights of the trails
	static constexpr size_t k_Count = 60;
	static constexpr size_t k_Hands = 2;
	/// A light of a trail shows for this time
	static constexpr int32_t k_TrailLifeMs = 1000;
	/// Each hand leaves a light when more than this time went by after the last one
	static constexpr int32_t k_TrailGapMs = 100;

	/// Each light has a turn of its own from the start
	explicit HandLights(const Random& random);

	/// Moves the lights by the time of the game of one frame, and gives the lights that the frame draws.
	/// `creatureSize` is the size that the creature shows.
	[[nodiscard]] std::vector<Light> Step(int32_t milliseconds, std::span<const glm::vec3, k_Hands> hands, float creatureSize,
	                                      const Random& random);

private:
	struct Slot
	{
		bool shown {false};
		int32_t ageMs {0};
		glm::vec3 position {0.0f};
		float startRoll {0.0f};
	};
	/// Puts a light of a trail near a hand, in the place of the first light that does not show, or else of the oldest one
	void LeaveLight(const glm::vec3& hand, const Random& random);

	std::array<Slot, k_Count> _slots {};
	/// The size that the lights got when the hands last left a light
	float _size {0.0f};
	int32_t _sinceTrailMs {0};
};

} // namespace openblack::creature_mark_looks
