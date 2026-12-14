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

#include "ECS/FixedOutlines.h"
#include "ECS/Systems/FixedOutlineSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::systems
{

class FixedOutlineSystem final: public FixedOutlineSystemInterface
{
public:
	void Insert(entt::entity entity) override;
	[[nodiscard]] bool CollidesWithFixed(const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool IsWater(const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool IsOkToCreateAt(const map_coords::MapCoords& place) const override;

	/// The turn that the game gives the model of a thing for its outline
	struct ModelTurn
	{
		/// The angles about x, y and z, in radians. A thing that does not lean has only the angle about y.
		glm::vec3 angles {0.0f};
		/// Where the model's x, y and z axes go, with the scale in each axis
		fixed_outlines::Rows rows {};
		/// The scale of the model
		float scale {1.0f};
	};

	/// The turn of the model of a thing that has an outline from its model's box, none for other things. The turn comes
	/// from the angles that the thing keeps, not from the turn that the thing has now.
	[[nodiscard]] static std::optional<ModelTurn> ModelTurnOf(const Registry& registry, entt::entity entity);

	/// The outline that the game gives a thing as it is now, none for a kind of thing with no outline or a thing with
	/// no model
	[[nodiscard]] static std::optional<fixed_outlines::Outline> OutlineOf(const Registry& registry, entt::entity entity);
};

} // namespace openblack::ecs::systems
