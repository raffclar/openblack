/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ThingOnScreen.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "3D/AllMeshes.h"
#include "3D/L3DMesh.h"
#include "Camera/CameraLens.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Registry.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/ThingModel.h"
#include "Graphics/MeshDetail.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;

screen_pick::View ecs::thing_on_screen::ViewOf(const ViewInputs& inputs)
{
	// The same perspective and view as the camera makes them
	const auto projection =
	    glm::infinitePerspective(camera_lens::VerticalFieldOfView(inputs.lens, inputs.aspect), inputs.aspect, inputs.nearClip);
	const auto view = glm::lookAt(inputs.eye, inputs.focus, glm::vec3(0.0f, 1.0f, 0.0f));
	return screen_pick::FourByThreeMiddle({
	    .worldToClip = projection * view,
	    .resolution = inputs.resolution,
	    .near = inputs.nearClip,
	    .xScale = projection[0][0],
	    .camera = glm::vec3(glm::inverse(view)[3]),
	});
}

std::optional<screen_pick::View> ecs::thing_on_screen::ScreenView(PlayerNames player)
{
	if (!Locator::handSystem::has_value())
	{
		return std::nullopt;
	}
	// The window of the player who reported the view, on every computer and on the game server. A player with no window
	// sees nothing on the screen.
	const auto reported = Locator::handSystem::value().GetReportedView(player);
	if (!reported.has_value() || reported->screen.x <= 0 || reported->screen.y <= 0)
	{
		return std::nullopt;
	}
	return ViewOf({
	    .eye = reported->eye,
	    .focus = reported->focus,
	    .lens = reported->lens,
	    .nearClip = reported->nearClip,
	    .aspect = reported->aspect,
	    .resolution = glm::vec2(reported->screen),
	});
}

std::optional<entt::id_type> ecs::thing_on_screen::ScreenModelOf(const Registry& registry, entt::entity thing)
{
	if (const auto* mesh = registry.TryGet<const Mesh>(thing); mesh != nullptr)
	{
		return mesh->id;
	}
	// The game does not draw the cylinder of a vortex, but the vortex has it as its model
	if (registry.AllOf<Vortex>(thing))
	{
		return resources::HashIdentifier(MeshId::SpellVortexCylinder);
	}
	// A one-shot globe and a fish farm have no model of their own
	if (registry.AnyOf<OneOffSpellSeed, FishFarm>(thing))
	{
		return resources::HashIdentifier(MeshId::Dummy);
	}
	if (const auto* seed = registry.TryGet<const SpellSeed>(thing); seed != nullptr)
	{
		if (!Locator::infoConstants::has_value())
		{
			return std::nullopt;
		}
		const auto& info = Locator::infoConstants::value();
		const auto row = static_cast<size_t>(seed->seedType);
		return resources::HashIdentifier(row < info.spellSeed.size() ? magic::GetSpellSeedInfo(info, seed->seedType).mesh
		                                                             : MeshId::Dummy);
	}
	return thing_model::ModelOf(registry, thing);
}

bool ecs::thing_on_screen::OnScreen(const screen_pick::View& view, entt::entity thing)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* transform = registry.TryGet<const Transform>(thing);
	if (transform == nullptr)
	{
		return false;
	}
	// A thing that is not an object in the game shows by its map position
	const auto model = ScreenModelOf(registry, thing);
	if (!model.has_value())
	{
		return PlaceOnScreen(view, thing);
	}
	// An object with no model to measure does not show
	if (!Locator::resources::has_value() || !Locator::resources::value().GetMeshes().Contains(*model))
	{
		return false;
	}
	const auto box = Locator::resources::value().GetMeshes().Handle(*model)->GetBoundingBox();
	// The sphere about the model's box: its centre placed as the thing is, its radius the half diagonal times the
	// thing's size
	const auto centre = transform->position + transform->rotation * (transform->scale * box.Center());
	const float radius = openblack::graphics::mesh_detail::HalfDiagonal(box.Size()) * transform->scale.x;
	return screen_pick::SphereOnScreen(view, centre, radius, transform->position);
}

bool ecs::thing_on_screen::PlaceOnScreen(const screen_pick::View& view, entt::entity thing)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.AllOf<Transform>(thing))
	{
		return false;
	}
	// The map position of the thing, at the height of the land there plus its altitude
	return screen_pick::PointOnScreen(view, thing_map_place::PointOf(registry, thing));
}
