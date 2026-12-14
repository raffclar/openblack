/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>

#include <functional>

#include <entt/core/fwd.hpp>

namespace openblack::graphics
{

/// The key of one list of instances that the frame draws together: the mesh of the instances, and whether they take the
/// shape of the land under them. Things of one mesh can go in two lists. For example, a house stays rigid, but the
/// phantom of a house on a building site takes the shape of the land.
struct InstanceListKey
{
	entt::id_type mesh {0};
	/// Each vertex of the instances moves up or down with the land under it
	bool followsLand {false};

	[[nodiscard]] constexpr auto operator<=>(const InstanceListKey&) const = default;
};

/// The key of the list of the rigid instances of `mesh`
[[nodiscard]] constexpr InstanceListKey RigidList(entt::id_type mesh)
{
	return InstanceListKey {.mesh = mesh, .followsLand = false};
}

/// Hashes a key for the unordered maps of the lists
struct InstanceListKeyHash
{
	[[nodiscard]] std::size_t operator()(const InstanceListKey& key) const noexcept
	{
		return std::hash<uint64_t> {}((static_cast<uint64_t>(key.mesh) << 1U) | (key.followsLand ? 1U : 0U));
	}
};

} // namespace openblack::graphics
