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

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Scenery/ObjectDrawList.h"

namespace openblack::ecs
{
class Registry;

/// Whether this frame draws a thing: the list of things to draw has it, and the sphere round the box of its model is
/// on the screen. A game without the list or without the model's mesh counts every thing as drawn.
[[nodiscard]] bool DrawnOnScreen(const Registry& registry, entt::entity entity);

/// Whether this frame draws a thing from the list of things to draw, with no test of the screen. On a frame of a still
/// camera, the list draws only the things that it keeps. A game without the list counts every thing as drawn.
[[nodiscard]] bool DrawnInList(const Registry& registry, entt::entity entity);

/// Whether the sphere that a frame tests before it draws a mist is on the screen (see mists::ScreenTestRadius). The
/// sphere has its centre at the mist's position. With no view, or with no mesh of the mist's model, the sphere counts as
/// on the screen.
[[nodiscard]] bool MistOnScreen(const std::optional<object_draw_list::View>& view, const glm::vec3& position, float size);

/// The view of the camera that draws this frame, as the screen tests of the draw use it. None with no camera.
[[nodiscard]] std::optional<object_draw_list::View> CameraView();

} // namespace openblack::ecs
