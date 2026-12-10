/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <chrono>

#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace openblack::ecs::local_draw_walk
{
class Walk;
} // namespace openblack::ecs::local_draw_walk

namespace openblack::ecs::systems
{
class VegetationInterface
{
public:
	/// Number of sways that trees and fields share
	static constexpr uint8_t k_SwayCount = 16;

	virtual ~VegetationInterface() = default;
	/// Moves the trees' sway on by the game time that has passed, which stops while the game is paused. Only a frame that
	/// draws the land moves the sways. Every two seconds the sways take new speeds from the C runtime stream.
	virtual void Update(std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Writes this frame's bend points and marks the trees round them, then finds how far each marked tree bends.
	/// A hand put away (handShown false) writes no new point.
	virtual void UpdateBendPoints(bool handShown) = 0;
	/// Adds the rustle of the trees to the walk of the frame. Each tree that the land draws, from its list or on a track,
	/// crashes about where it bends. Then it rolls for an idle rustle (TreeRustle), and a tree around the camera rustles
	/// now and then. Call it after the draw list for the frame is ready.
	virtual void Rustle(std::chrono::duration<float, std::milli> gameTime, local_draw_walk::Walk& walk) = 0;
	/// The matrix to draw a tree with: bent when a bend point bends it this frame, else swaying.
	/// model places the tree, which stands at position, scale times its mesh's size. swaySlot is which of the shared
	/// sways it follows.
	[[nodiscard]] virtual glm::mat4 GetTreeMatrix(entt::entity tree, const glm::mat4& model, const glm::vec3& position,
	                                              float scale, uint8_t swaySlot) const = 0;
	/// The matrix to draw a fully grown field with, its crop swaying further than trees do. model places
	/// the field, which is scale times its mesh's size, and swaySlot is which of the shared sways it follows.
	[[nodiscard]] virtual glm::mat4 GetFieldMatrix(const glm::mat4& model, float scale, uint8_t swaySlot) const = 0;
};
} // namespace openblack::ecs::systems
