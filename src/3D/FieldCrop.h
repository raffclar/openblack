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

#include "Common/Edition.h"

/// A field's crop: once sown, it ages and fills with food every ten turns, faster on good land and differently in the
/// rain, until it is ripe. It shows once it has grown a little, rising out of the ground as it fills, green while young,
/// turning to its own colour as it ripens, and swaying once ripe.
namespace openblack::field_crop
{

/// What a type of field's crop does as it grows
struct Type
{
	/// The age it starts to ripen at, and the age it is ripe at
	float ageGrowth;
	float ageRipe;
	/// How many times it is sown before it grows
	float timesToSow;
	/// The food in it once ripe
	float totalFood;
	/// How fast it ages, by the weather and whether it has started to ripen
	float sunWhenGrowing;
	float sunWhenRipening;
	float rainWhenGrowing;
	float rainWhenRipening;
};

struct Crop
{
	uint8_t timesSown {0};
	float age {0.0f};
	float food {0.0f};
};

/// A crop grows on one turn in every ten, each field on its own turn
inline constexpr uint32_t k_TurnsPerGrowth = 10;

[[nodiscard]] bool IsSown(const Crop& crop, const Type& type);
[[nodiscard]] bool IsRipe(const Crop& crop, const Type& type);

/// What taking food out of a field gives: what the taker gets, and whether the field was emptied
struct Harvest
{
	uint32_t given {0};
	bool emptied {false};
};
/// Food taken out of a sown field: an unripe crop loses more than is taken, by its kind's share before it is ripe. The
/// taker gets what it asked for while food is left. An emptied ripe field gives what it had and must be sown again; an
/// emptied unripe one gives only that share and stays sown.
Harvest RemoveFood(Crop& crop, const Type& type, float ratioBeforeRipe, float amount);

/// A farmer sows the field once more, if it still wants sowing; whether it did
bool PlantCrop(Crop& crop, const Type& type);

/// What a field wants of its farmers
enum class Activity : uint8_t
{
	/// It still wants sowing
	Sowing,
	/// It is sown and growing, and wants nothing yet
	Growing,
	/// It has grown, and is harvested once ripe
	Grown,
};
[[nodiscard]] Activity ActivityOf(const Crop& crop, const Type& type);

/// The land's alignment the crop grows on, from -1 for evil to 1 for good, from the sum of each player's influence there
/// times their alignment
[[nodiscard]] float ClampAlignment(float sum);

/// Whether a field grows in a game turn: once in each 10 turns, at its own turn of the 10, and not while it burns
[[nodiscard]] bool GrowsInTurn(uint32_t turn, uint32_t growthTurn, bool burning);

/// A turn of growth, if the crop is sown and not yet past ripe: it ages by 1 to 3 on evil to good land, times its type's
/// rate for the weather, and fills with food in step
void Grow(Crop& crop, const Type& type, float alignment, bool raining);

/// One pass of the game over a field in a turn. On the field's own turn of growth the crop grows, else nothing occurs.
/// The game makes two passes in each turn over a field of a town: one in the turn of the town and one over all fields.
/// It makes one pass over a field with no town.
void Pass(Crop& crop, const Type& type, uint32_t turn, uint32_t growthTurn, float alignment, bool raining);

/// Whether a pass over a field in a turn grows its crop. Only such a pass uses the alignment of the land and the weather,
/// thus the game can skip the measure of the alignment for each other pass.
[[nodiscard]] bool GrowsInPass(const Crop& crop, const Type& type, uint32_t turn, uint32_t growthTurn);

/// Which fields can grow their crop
enum class WorkRule : uint8_t
{
	/// Each field that does not burn grows its crop
	AnyField,
	/// In Creature Isle, only a field that works grows its crop. A field works when it is built and its life is more than
	/// the share at which it stops to work.
	WorkingField,
};

/// The rule of the game about the fields that can grow their crop
[[nodiscard]] WorkRule WorkRuleOf(edition::Edition edition) noexcept;

/// Whether a field must work to grow its crop
[[nodiscard]] bool MustWork(WorkRule rule) noexcept;

/// A script sets the height of a field's crop, as a part of a ripe crop: the age and the food become that part of the
/// age at which it is ripe and of the food in a ripe crop. The count of times it was sown does not change.
void SetScriptHeight(Crop& crop, const Type& type, float height);
/// The height of a field's crop to a script: its age as a part of the age at which it is ripe
[[nodiscard]] float ScriptHeight(const Crop& crop, const Type& type);

/// How the crop looks while it shows
struct Look
{
	/// The colour, 0xRRGGBB, the land's light on it is multiplied by
	uint32_t tint;
	/// How far it stands out of the ground, from -1 when empty to 0 when full
	float height;
	/// Ripe crops sway in the wind
	bool sways;
};

/// How the crop looks, or nothing while it has too little age or food to show. `leastFood` is the least food that shows,
/// a handful's worth.
[[nodiscard]] std::optional<Look> LookOf(const Crop& crop, const Type& type, uint32_t leastFood);

/// Two colours, 0xRRGGBB, blended in whole steps: `t` of 255 of the way from the first to the second
[[nodiscard]] uint32_t Blend(uint32_t from, uint32_t to, int32_t t);

/// The crop's height moving smoothly to where it should be: from where it is and how fast it is moving, it eases in to
/// stop there a second later, setting off again each frame
struct Settle
{
	float position {-1.0f};
	float speed {0.0f};
};
[[nodiscard]] Settle Advance(Settle settle, float target, float seconds);

/// A crop carries little snow. Its rate of snow and its maximum level of snow are both this value, a quarter of the usual.
inline constexpr int32_t k_SnowCap = 64;

/// How far into the ground the crop is drawn, as a fraction of its height: it never sinks more than 80% of it
[[nodiscard]] float Sink(float height);

} // namespace openblack::field_crop
