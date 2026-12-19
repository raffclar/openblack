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
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Enums.h"
#include "PlayerSlots.h"

namespace openblack::ecs::components
{

struct Player
{
	/// The magic types of the base game, None first. The lists of each player hold these from the start.
	static constexpr size_t k_MagicTypeCount = 42;
	/// The most magic types: Creature Isle adds two. A list gets a place for a magic type of Creature Isle when the
	/// magic type comes to it, so a player of the base game keeps the lists that it had.
	static constexpr size_t k_MostMagicTypes = k_MagicTypeCount + 2;
	/// The tribes, by tribe number
	static constexpr size_t k_TribeCount = static_cast<size_t>(Tribe::_COUNT);
	/// Every tribe's power at its usual, 1
	static constexpr std::array<float, k_TribeCount> k_UsualTribalPower = [] {
		std::array<float, k_TribeCount> power {};
		power.fill(1.0f);
		return power;
	}();

	/// The miracles the player may cast and the power each tribe gives them
	struct Miracles
	{
		/// How many things enable each magic type for the player, by magic type: the type is enabled while any does
		std::vector<uint32_t> enabled = std::vector<uint32_t>(k_MagicTypeCount);
		/// The magic types ever enabled for the player
		std::vector<bool> everEnabled = std::vector<bool>(k_MagicTypeCount);
		/// Every magic type is enabled, whatever enables it
		bool allEnabled {false};
		/// The power each tribe gives the player's miracles, by tribe, and the most it has been; 1 is no more than usual
		std::array<float, k_TribeCount> tribalPower {k_UsualTribalPower};
		std::array<float, k_TribeCount> maxTribalPower {k_UsualTribalPower};
	};

	PlayerNames name;
	/// Where the resource in the player's hand came from: the player of most influence where the hand last took a thing
	/// up, or the owner of the pile or fish farm it last scooped from. None before the hand took anything. A gift to a
	/// storage pit of what came from another player counts as a theft.
	std::optional<PlayerNames> handTookFrom;
	/// The harm each player's miracles did to what is this player's, by player number: their crushing and hitting, and the
	/// burning they would do. A creature's miracles aren't counted.
	std::array<float, player_slots::k_PlayerNumbers> damageFrom {};
	/// Where, what and the turn the player last cast a miracle
	struct Cast
	{
		glm::vec3 position {0.0f};
		MagicType type {MagicType::None};
		uint32_t turn {0};
	};
	std::optional<Cast> lastCast;
	/// The seed of the last miracle that went into the player's hand, none before the first one. The R gesture and the R
	/// key ask the player's icons for this miracle again.
	SpellSeedType lastSeedGained {SpellSeedType::None};
	/// A script made the things the player's hand throws fly without the air's drag
	uint32_t windResistance {0};
	Miracles miracles;
	/// The player's own temple: the temple that the player got last. When this temple goes, the player has no own temple
	/// until the player gets a new temple, also when an older temple stands. The rules of the player's temple use only
	/// this temple (see own_temple).
	entt::entity temple {entt::null};

	/// Each player's colour, 0xAARRGGBB, by player number; the neutral player's is black
	static constexpr std::array<uint32_t, 8> k_Colours = {
	    0xFFFF4646u, // red
	    0xFF47FF54u, // green
	    0xFFE347FFu, // magenta
	    0xFF47F9FFu, // cyan
	    0xFFFFFD47u, // yellow
	    0xFF4777FFu, // blue
	    0xFFFFA247u, // orange
	    0xFF000000u, // black
	};
};
} // namespace openblack::ecs::components
