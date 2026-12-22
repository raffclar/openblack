/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include "Common/Edition.h"
#include "Enums.h"

/// What a creature on a leash does with the thing that it carries when the player tells it to act on another thing
namespace openblack::creature_hurl
{

/// The egg in the Bao tree of Creature Isle, by its number in the table of the static things
inline constexpr auto k_IsleEgg = static_cast<MobileStaticInfo>(73);
/// A creature of Creature Isle throws this much higher than the middle of the height of the egg. The game takes the
/// middle over the ground, but the egg is in a tree.
inline constexpr float k_IsleEggRaise = 8.0f;

struct Rules
{
	/// On a leash, the creature does only one thing with what it carries: it throws it. It throws it at anything on the
	/// aggression leash, and at the egg on each leash. Without this rule, its desires choose what it does.
	bool leashedOnlyHurls {false};
	/// The kind of the egg, for a game that has one
	std::optional<MobileStaticInfo> egg;
	/// How much higher than the middle of its height a creature throws at the egg
	float eggRaise {0.0f};

	bool operator==(const Rules&) const = default;
};

[[nodiscard]] constexpr Rules RulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.leashedOnlyHurls = true, .egg = k_IsleEgg, .eggRaise = k_IsleEggRaise};
	}
	return {};
}

/// Whether a static thing of a kind is the egg
[[nodiscard]] constexpr bool IsEgg(const Rules& rules, std::optional<MobileStaticInfo> kind) noexcept
{
	return kind.has_value() && rules.egg == kind;
}

} // namespace openblack::creature_hurl
