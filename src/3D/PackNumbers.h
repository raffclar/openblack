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

#include <span>
#include <string_view>

#include "Common/Edition.h"

/// The numbers of the model pack (AllMeshes.g3d) and the animation pack (AllAnims.anm) of each edition.
///
/// The game names each model with a MeshId and each animation with an AnimId: the numbers of the packs of the base game.
/// The packs of Creature Isle hold all the base models and animations at other places, and some new ones. These lists
/// give the game number of each place in a pack. A model or an animation that only Creature Isle has gets a game number
/// after the base list. The game reads a number from a file of the edition through these lists one time, when it loads
/// the file. Then the systems use the game numbers and do not know the edition.
namespace openblack::pack_numbers
{

/// The numbers of the packs of one edition
struct PackNumbers
{
	/// The game number of each model of the pack. Empty when each model keeps its number.
	std::span<const uint16_t> models;
	/// The game number of each animation of the pack. Empty when each animation keeps its number.
	std::span<const uint16_t> animations;
	/// The names of the models after the base list, in the order of their game numbers
	std::span<const std::string_view> newModelNames;
	/// The animations after the base list
	uint32_t newAnimationCount;
};

/// The number of the models of the base game. The models that only Creature Isle has start at this number.
inline constexpr uint32_t k_BaseModelCount = 626;
/// The number of the animations of the base game. The animations that only Creature Isle has start at this number.
inline constexpr uint32_t k_BaseAnimationCount = 441;
/// The game number of a model number that the pack does not have: the dummy model
inline constexpr uint32_t k_NoModel = 0;
/// The game number of an animation number that the pack does not have
inline constexpr int32_t k_NoAnimation = -1;

/// The game number of a model of the pack. With no list, the number stays as it is. A number past the list gives
/// k_NoModel.
[[nodiscard]] uint32_t GameModel(const PackNumbers& numbers, uint32_t packNumber) noexcept;
/// The game number of an animation of the pack. With no list, the number stays as it is. A negative number is a special
/// value, and it stays as it is. A number past the list gives k_NoAnimation.
[[nodiscard]] int32_t GameAnimation(const PackNumbers& numbers, int32_t packNumber) noexcept;
/// The number of the animations in the pack of the edition
[[nodiscard]] uint32_t PackAnimationCount(const PackNumbers& numbers) noexcept;
/// The game number of an animation that a script forces by its number in the pack. With no list, the number stays as it
/// is. With a list, a number outside the pack gives the first animation of the pack, as the original game does.
[[nodiscard]] int32_t ForcedGameAnimation(const PackNumbers& numbers, int32_t packNumber) noexcept;
/// The model numbers of the game: the base list, then the models that only the edition has
[[nodiscard]] uint32_t GameModelCount(const PackNumbers& numbers) noexcept;
/// The animation numbers of the game: the base list, then the animations that only the edition has
[[nodiscard]] uint32_t GameAnimationCount(const PackNumbers& numbers) noexcept;
/// The name of a model for the logs and the tools. A number after all the lists gives an empty name.
[[nodiscard]] std::string_view ModelName(const PackNumbers& numbers, uint32_t gameModel) noexcept;

/// The numbers of the packs of the edition. The game selects them one time, when it loads the packs and the info file.
[[nodiscard]] const PackNumbers& PackNumbersOf(edition::Edition edition) noexcept;

} // namespace openblack::pack_numbers
