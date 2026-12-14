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

#include <functional>
#include <optional>
#include <span>

#include <entt/entity/fwd.hpp>
#include <glm/vec2.hpp>

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::components
{
struct SnowLevel;
enum class PieceSnow : uint8_t;
} // namespace openblack::ecs::components

/// The snow that each thing on the land shows (components::SnowLevel). When the land draws a thing, the level of the
/// thing moves a small step towards the level of the snow where it stands. A thing that the land does not draw keeps
/// its level. A new thing starts with no snow.
namespace openblack::ecs::snow_levels
{

/// How much snow a thing carries: the rate of its level for the depth of the snow, of 256, and its maximum level
struct Hold
{
	int32_t rate;
	int32_t cap;
};

/// The snow that a thing carries. A creature and a bird carry no snow. A tree that the game drew out of the land one time
/// carries less snow from then on.
[[nodiscard]] std::optional<Hold> HoldOf(const Registry& registry, entt::entity entity);

/// One step for each of `things` that the land draws: its level moves towards the snow where it stands, by at most
/// `step`. `depthAt` gives the depth of the snow at a point.
void Step(Registry& registry, std::span<const entt::entity> things, const std::function<float(glm::vec2)>& depthAt,
          int32_t step);

/// The snow that a thing shows, 0 to 255
[[nodiscard]] int32_t LevelOf(const Registry& registry, entt::entity entity);

/// The snow that the drawn model of a thing shows, 0 to 255. A broken building shows the snow of its broken model, and a
/// piece that broke off a building shows its own. Each of the two shows no snow below k_BrokenModelLevelShown. A villager
/// that a script draws in high detail shows no snow.
[[nodiscard]] int32_t ShownLevelOf(const Registry& registry, entt::entity entity);

/// The snow that the drawn model shows, as ShownLevelOf, from the snow of the thing (none when it has no snow) and
/// whether a script draws it in high detail
[[nodiscard]] int32_t ShownLevel(const components::SnowLevel* snow, bool highDetail);

/// Keeps the snow of the broken model of a building. When the building breaks, the snow of its broken model starts at
/// the level of the building. When the building is whole again, it loses the snow of its broken model. `model` counts
/// the broken models of the building. A new broken model, also of a building that breaks again after a repair, starts
/// again at the level of the building.
void FollowBreak(Registry& registry, entt::entity building, bool broken, uint32_t model = 0);

/// A piece that broke off `building` takes its snow one time, from the part of the building that `from` names:
/// - BuildingModel: the level of the whole model, which does not change while the building is broken.
/// - BrokenModel: the level of the broken model now. Before the frame notes the break, this is the level of the building.
/// - None: no snow.
/// A piece without a building takes no snow.
void TakePieceSnow(Registry& registry, entt::entity piece, entt::entity building, components::PieceSnow from);

/// Notes each tree that the game draws out of the land this frame: in a hand or in the physics, out of the cells of the
/// map, and not sunk under the sea. Each one carries less snow from then on.
void NoteTreesOutOfLand(Registry& registry);

/// One step for the phantom buildings of the scaffolds that the frame shows:
/// - A phantom that a site shows carries no snow from then on.
/// - A phantom in a hand moves its snow towards the snow under it by at most `step`, with no cap, until a site shows it.
void StepScaffoldPhantoms(Registry& registry, const std::function<float(glm::vec2)>& depthAt, int32_t step);

/// One step for each piece of `pieces` that lies at rest: its snow moves towards the snow where it lies, by at most `step`.
/// The rule for the level is the rule of the broken model of a building, not the rule of other things.
void StepRestingPieces(Registry& registry, std::span<const entt::entity> pieces, const std::function<float(glm::vec2)>& depthAt,
                       int32_t step);

/// One step for each broken building of `buildings`: the snow of its broken model moves towards the snow where it
/// stands, by at most `step`
void StepBroken(Registry& registry, std::span<const entt::entity> buildings, const std::function<float(glm::vec2)>& depthAt,
                int32_t step);

} // namespace openblack::ecs::snow_levels
