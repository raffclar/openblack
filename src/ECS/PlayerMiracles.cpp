/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "PlayerMiracles.h"

#include <cstddef>

#include <algorithm>

using namespace openblack;
using namespace openblack::ecs::components;

namespace
{
[[nodiscard]] bool Known(MagicType type)
{
	return static_cast<size_t>(type) < Player::k_MostMagicTypes;
}

/// The place of the magic type in a list of the player. The list gets the place when it has no place for it.
template <typename List>
[[nodiscard]] decltype(auto) PlaceOf(List& list, size_t index)
{
	if (index >= list.size())
	{
		list.resize(index + 1);
	}
	return list.at(index);
}
} // namespace

void player_miracles::SetMagicTypeEnabled(Player::Miracles& miracles, MagicType type, bool enable)
{
	if (!Known(type))
	{
		return;
	}
	const auto index = static_cast<size_t>(type);
	auto& count = PlaceOf(miracles.enabled, index);
	if (enable)
	{
		++count;
		PlaceOf(miracles.everEnabled, index) = true;
	}
	else if (count > 0)
	{
		--count;
	}
}

void player_miracles::MarkMagicTypeEverEnabled(Player::Miracles& miracles, MagicType type)
{
	if (Known(type))
	{
		PlaceOf(miracles.everEnabled, static_cast<size_t>(type)) = true;
	}
}

bool player_miracles::IsMagicTypeEnabled(const Player::Miracles& miracles, MagicType type)
{
	if (miracles.allEnabled)
	{
		return true;
	}
	const auto index = static_cast<size_t>(type);
	return Known(type) && index < miracles.enabled.size() && miracles.enabled.at(index) > 0;
}

Player::Miracles player_miracles::AfterLandCleared(const Player::Miracles& miracles)
{
	auto after = miracles;
	std::ranges::fill(after.enabled, 0u);
	after.tribalPower = Player::k_UsualTribalPower;
	after.maxTribalPower = Player::k_UsualTribalPower;
	return after;
}
