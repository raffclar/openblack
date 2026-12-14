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
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "ECS/Components/CreatureHandGlows.h"
#include "Particles/ParticleDrawFrame.h"

/// The glows on the copy of the creature in the falling spell's film.
///
/// The game puts each glow of the copy into the same sort as the film's stars and motes, at the place of the glow's own
/// matrix. Thus the glows and the stars blend in the order of their distance from the film's camera, the farthest first.
/// The far cull of a glow applies with the film's camera too.
namespace openblack::graphics::film_glows
{

/// The shell of light of a glow: the creed model, in white, with the texture of the glows
[[nodiscard]] particles::draw::ShellDraw ShellOf(const ecs::components::CreatureHandGlows::Placed& placed);

/// Adds each glow that the far cull keeps to the frame, as a sorted effect at the place of its matrix. `halfDiagonal` is
/// the half diagonal of the creed model. The result has the matrix of each added glow at the index of its shell in the
/// frame, and no matrix for the other shells of the frame.
[[nodiscard]] std::vector<std::optional<glm::mat4>> Add(particles::draw::Frame& frame,
                                                        const ecs::components::CreatureHandGlows& glows,
                                                        const glm::vec3& camera, float halfDiagonal, bool maximumDetail);

} // namespace openblack::graphics::film_glows
