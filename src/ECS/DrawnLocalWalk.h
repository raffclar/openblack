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
#include <span>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

/// The own draw of each thing that the land draws can take numbers from the local random stream: the flames of a thing
/// that burns, the idle rustle of a tree, the sound of a building and the effects that a thing steps as the land draws it.
/// The game draws the things one by one, so these numbers come in the order of the draw, and inside the draw of a thing in
/// the order of its steps. The systems give their steps to one walk, and the walk does them in that order:
/// 1. The things of the land's draw list, in the order of the list.
/// 2. The things that the scripts walk along tracks, from the head of their list. The land draws them after its list.
/// 3. The things that the list does not decide, in the order that each system gives.
namespace openblack::ecs
{
class Registry;
} // namespace openblack::ecs

namespace openblack::ecs::local_draw_walk
{

/// The part of the frame that does the own draw of a thing
enum class Part : uint8_t
{
	/// The land's draw list
	List,
	/// The things that the scripts walk along tracks, after the list
	Track,
	/// A thing that the list does not decide, such as a thing in the physics or in a hand
	Elsewhere,
};

/// The place of a step in the own draw of a thing
enum class Slot : uint8_t
{
	/// Before the model of the thing, such as the swirl of a spell dispenser
	BeforeModel,
	/// With the model of the thing: the flames of a thing that burns
	Model,
	/// After the model of the thing, such as the idle rustle of a tree or the sound of a building
	AfterModel,
};

/// The things that one step can visit, and its place in their draws
struct Group
{
	Slot slot {Slot::AfterModel};
	std::span<const entt::entity> things;
	/// The step also visits the things that the list does not decide. A step that only the land's draw does, such as the
	/// rustle of a tree, does not.
	bool elsewhere {true};
};

/// One step of the walk: the group that steps and the thing that it steps
struct Visit
{
	size_t group {0};
	entt::entity thing {entt::null};
	Part part {Part::List};

	bool operator==(const Visit&) const = default;
};

/// The order of the steps of a frame. `list` is the land's draw list, `tracks` the things on tracks (see TrackThings).
/// When `listDecides` is false (no camera or no land), each group visits all of its things, group by group, as things that
/// the list does not decide. `decides` tells whether the list decides if the frame draws a thing.
/// Inside the draw of one thing, the groups step in the order of their slots, and in the order that they come in `groups`
/// for the same slot.
[[nodiscard]] std::vector<Visit> Order(std::span<const entt::entity> list, std::span<const entt::entity> tracks,
                                       std::span<const Group> groups, bool listDecides,
                                       const std::function<bool(entt::entity)>& decides);

/// The things of a group that the walk did not visit. The frame does not draw these things, so their effects do not show.
[[nodiscard]] std::vector<entt::entity> LeftOut(std::span<const entt::entity> things, std::span<const Visit> order,
                                                size_t group);

/// The things that the scripts walk along tracks and that the land draws after its list, from the head of the list of
/// the things on tracks. A living thing walks its track in its own state, and the land's list draws it.
[[nodiscard]] std::vector<entt::entity> TrackThings(const Registry& registry);

/// The place in the list of the things on tracks for a thing that starts a walk. A thing that walks a track now keeps
/// its place. Another thing goes to the head of the list, above all the things on tracks.
[[nodiscard]] uint32_t TrackListPlace(const Registry& registry, entt::entity thing);

/// The walk of one frame. Each system adds its step and the things that it steps. Then Run does all the steps in the order
/// of the draw.
class Walk
{
public:
	/// Steps a thing in the part of the frame that draws it
	using Step = std::function<void(entt::entity, Part)>;
	/// Receives the things of the step that the walk did not visit
	using Done = std::function<void(std::span<const entt::entity>)>;

	void Add(Slot slot, std::vector<entt::entity> things, Step step, Done done = {}, bool elsewhere = true);
	/// Does the steps in the order of the draw (see Order), then gives each step the things that it did not visit
	void Run(std::span<const entt::entity> list, std::span<const entt::entity> tracks, bool listDecides,
	         const std::function<bool(entt::entity)>& decides);
	/// Removes all the steps, for the next frame
	void Clear();
	[[nodiscard]] bool Empty() const { return _steps.empty(); }

private:
	struct Added
	{
		Slot slot {Slot::AfterModel};
		std::vector<entt::entity> things;
		Step step;
		Done done;
		bool elsewhere {true};
	};
	std::vector<Added> _steps;
};

/// The key of a thing in the pass that the game sorts by depth: the square of the distance from the camera to the point.
/// The sum adds the squares of x and y, then the square of z, in single precision, as the game does.
[[nodiscard]] float SortKey(glm::vec3 point, glm::vec3 camera);

/// The pass after the land's draw that the game sorts by depth. Some draws give their effect steps to this pass, for
/// example the sparks of a gold scroll and the effect of a vortex over the land. These steps take their local random
/// numbers in the order of the pass:
/// 1. The largest key steps first, thus the thing that is farthest from the camera.
/// 2. Steps with the same key step in the order that they were added.
/// 3. Each compare with a key that is not a number fails. Thus a new step goes before the first such step that it meets.
class SortedPass
{
public:
	using Step = std::function<void()>;

	/// Adds a step with its key (see SortKey)
	void Add(float key, Step step);
	/// Does the steps in the order of the pass, then removes them
	void Run();
	[[nodiscard]] bool Empty() const { return _steps.empty(); }

private:
	struct Added
	{
		float key {0.0f};
		Step step;
	};
	std::vector<Added> _steps;
};

} // namespace openblack::ecs::local_draw_walk
