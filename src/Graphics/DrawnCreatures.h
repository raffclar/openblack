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

#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <entt/core/fwd.hpp>
#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Creature/CreatureMarkLooks.h"
#include "Creature/TattooMenu.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureHandGlows.h"
#include "Graphics/CreatureReflection.h"

namespace openblack::graphics
{
class L3DMesh;
class Texture2D;

/// What the creatures' pass draws, as the steps of the frame left the creatures before the draw. The renderer fills it on
/// the game's thread. The pass reads only this for the creatures, not the world.
struct DrawnCreatures
{
	/// The meshes that blend a creature's body to its shape, how much of each, and the skins that it shows
	struct Shape
	{
		std::array<const L3DMesh*, 3> meshes {};
		glm::vec3 weights {0.0f};
		std::span<const std::pair<uint32_t, const Texture2D*>> skins;
		bool blendSeams {true};
	};

	/// How far a creature fizzed or froze, and where the static over its skin is
	struct Spells
	{
		float fizz {0.0f};
		float freeze {0.0f};
		glm::vec2 staticScroll {0.0f};
	};

	/// In Creature Isle, a layer of a creature spell over the body: the body again in the pose of the layer, unlit, with
	/// the map of the layer added over what is behind it
	struct SpellLayer
	{
		/// Where the bones of the layer start in the texture of the posed bones. After the fill, the bones are the copy
		/// that the texture holds.
		uint32_t firstBone {0};
		std::span<const glm::mat4> bones {};
		/// The texture that the layer shows, mapped by the normals as the environment map is
		const Texture2D* map {nullptr};
		/// The colour of the vertices, 0 to 255 for each channel
		glm::vec3 colour {255.0f};
		/// The alpha of 255
		uint8_t alpha {0};
		/// How far each vertex moves out along its normal, in the units of the world
		float push {0.0f};
		/// How far each triangle moves out along its own normal after the push, in the units of the world
		float spread {0.0f};
	};

	/// A creature that the frame draws, or a copy of a creature that the frame draws in its own pose
	struct Creature
	{
		entt::entity entity {entt::null};
		uint32_t instance {0};
		/// The thing that gives the pose, the eyes and the hair of a copy. The copy is a thing of the temple's rooms.
		entt::entity posedBy {entt::null};
		std::optional<glm::vec3> light;
		/// The bones of its pose, or those of its mesh when it has no pose of its own. After the fill, they are the copy
		/// of the bones that the texture of the posed bones holds.
		std::span<const glm::mat4> bones {};
		/// Where its bones start in the texture of the posed bones
		std::optional<uint32_t> firstBone {};

		/// The pass draws the creature. It does not when its mesh is not loaded or its poser is not valid.
		bool drawn {false};
		entt::id_type mesh {0};
		std::optional<Shape> shape;
		/// The word that tells whether the body shows the environment map. A copy has none.
		uint32_t environmentWord {0};
		std::optional<Spells> spells;
		std::optional<ecs::components::CreatureEyes> eyes;
		std::optional<ecs::components::CreatureHair> hair;
		/// Where the hair hangs from: the body where the frame draws it
		glm::vec3 hairOrigin {0.0f};
		std::optional<ecs::components::CreatureHandGlows> handGlows;
		/// Where the creature or the copy is, when it has a place
		std::optional<glm::vec3> position;
		/// In Creature Isle, the layers of the creature spells over the body, in the order of the draw
		std::vector<SpellLayer> spellLayers;
		/// In Creature Isle, the matrix of the gold band of the Brotherhood, when the creature shows it
		std::optional<glm::mat4> band;
		/// In Creature Isle, the lights of the mark of a fighter, on the hands and behind them
		std::vector<creature_mark_looks::Light> handLights;
		/// What the game knows when it decides to mirror the body in the sea, except the height over the water. It is
		/// empty when the game cannot mirror the body.
		std::optional<creature_reflection::Situation> mirror;

		/// Whether the sea mirrors the body when the body stands this high over the water
		[[nodiscard]] bool MirroredAt(float height) const
		{
			if (!mirror.has_value())
			{
				return false;
			}
			auto situation = *mirror;
			situation.height = height;
			return creature_reflection::Shown(situation);
		}
	};

	/// The body of a creature that the interface shows over itself, moved to its place before the interface's camera
	struct InterfaceBody
	{
		entt::id_type mesh {0};
		std::vector<glm::mat4> bones;
		std::optional<uint32_t> firstBone;
		std::optional<Shape> shape;
		std::optional<ecs::components::CreatureEyes> eyes;
	};

	/// The creatures that the interface shows over itself in this frame
	struct Interface
	{
		glm::mat4 view {1.0f};
		glm::mat4 onTarget {1.0f};
		glm::vec2 viewOrigin {0.0f};
		glm::vec2 viewSize {0.0f};
		/// The place of each body, in the order of the bodies
		std::vector<glm::mat4> models;
		std::vector<InterfaceBody> bodies;
	};

	/// The creature that the main menu's tattoo editor shows in this frame
	struct Menu
	{
		glm::mat4 view {1.0f};
		glm::mat4 onTarget {1.0f};
		glm::vec2 viewOrigin {0.0f};
		glm::vec2 viewSize {0.0f};
		glm::mat4 model {1.0f};
		entt::id_type mesh {0};
		std::vector<glm::mat4> bones;
		std::optional<Shape> shape;
		std::optional<ecs::components::CreatureEyes> eyes;
		std::optional<ecs::components::CreatureHair> hair;
		glm::vec3 position {0.0f};
		/// The parts of the creature in the order of the draw
		std::vector<tattoo_menu::Layer> layers;
	};

	/// The copy of the player's creature that the falling spell's film shows in this frame
	struct Film
	{
		glm::mat4 model {1.0f};
		entt::id_type mesh {0};
		std::vector<glm::mat4> bones;
		Shape shape;
		std::optional<ecs::components::CreatureEyes> eyes;
		/// Its own hair, when the game shows the hair
		std::optional<ecs::components::CreatureHair> hair;
		/// Where the copy is. Its hair hangs from there.
		glm::vec3 position {0.0f};
		std::optional<ecs::components::CreatureHandGlows> handGlows;
	};

	std::vector<Creature> creatures;
	/// The interface's creatures. They are empty when the interface does not show creatures in this frame.
	std::optional<Interface> interfaceCreatures;
	/// The tattoo editor's creature. It is empty when the editor does not show the creature in this frame.
	std::optional<Menu> menuCreature;
	/// The copy in the falling spell's film. It is empty when the film does not show the copy in this frame.
	std::optional<Film> filmCreature;
	/// The game shows the creatures' hair
	bool hairShown {false};
	/// Where the static is that all the creatures' eyes share while they fizz, when the game has it
	std::optional<glm::vec2> eyeStaticScroll;
};

} // namespace openblack::graphics
