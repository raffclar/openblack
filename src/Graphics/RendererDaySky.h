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

#include <glm/vec3.hpp>

#include "Graphics/DaySkyFrame.h"

namespace openblack::ecs::components
{
struct Moon;
}

namespace openblack::graphics
{
class ShaderProgram;

/// EXPERIMENT (not for merge): the inputs of the day sky from the game: the date, the rain, the wind and the cover
/// of the clouds
[[nodiscard]] DaySkyInputs DaySkyInputsFor(float hour, const ecs::components::Moon* moon, glm::vec3 eye, float wetness,
                                           float cloudCover);

/// EXPERIMENT (not for merge): gives the day sky's uniforms to a program that draws the sky (day_sky.sh)
void BindDaySky(const ShaderProgram& program, const DaySkyFrame& frame);

} // namespace openblack::graphics
