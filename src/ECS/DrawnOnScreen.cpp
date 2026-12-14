/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DrawnOnScreen.h"

#include <cmath>

#include "3D/L3DMesh.h"
#include "3D/Mists.h"
#include "Camera/Camera.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "Graphics/MeshDetail.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Scenery/ObjectDrawList.h"

namespace openblack::ecs
{

bool DrawnOnScreen(const Registry& registry, entt::entity entity)
{
	using components::Mesh;
	using components::Transform;
	if (!Locator::objectDrawListSystem::has_value())
	{
		return true;
	}
	const auto& drawList = Locator::objectDrawListSystem::value();
	if (!drawList.Drawn(registry, entity))
	{
		return false;
	}
	const auto& view = drawList.GetView();
	const auto* transform = registry.TryGet<const Transform>(entity);
	const auto* mesh = registry.TryGet<const Mesh>(entity);
	if (!view.has_value() || transform == nullptr || mesh == nullptr || !Locator::resources::has_value())
	{
		return true;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(mesh->id))
	{
		return true;
	}
	// The sphere round the box of the thing's model, where the frame draws the thing
	const auto box = meshes.Handle(mesh->id)->GetBoundingBox();
	const auto centre = transform->position + (transform->rotation * (transform->scale * box.Center()));
	const float radius = std::abs(transform->scale.x) * graphics::mesh_detail::HalfDiagonal(box.Size());
	return object_draw_list::SphereOnScreen(*view, transform->position, centre, radius);
}

bool DrawnInList(const Registry& registry, entt::entity entity)
{
	return !Locator::objectDrawListSystem::has_value() || Locator::objectDrawListSystem::value().Drawn(registry, entity);
}

bool MistOnScreen(const std::optional<object_draw_list::View>& view, const glm::vec3& position, float size)
{
	if (!view.has_value() || !Locator::resources::has_value())
	{
		return true;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(components::Mist::k_MeshId))
	{
		return true;
	}
	const auto box = meshes.Handle(components::Mist::k_MeshId)->GetBoundingBox();
	const float radius = mists::ScreenTestRadius(graphics::mesh_detail::HalfDiagonal(box.Size()), size);
	return object_draw_list::SphereOnScreen(*view, position, position, radius);
}

std::optional<object_draw_list::View> CameraView()
{
	if (!Locator::camera::has_value())
	{
		return std::nullopt;
	}
	const auto& camera = Locator::camera::value();
	const auto& projection = camera.GetProjectionMatrix();
	return object_draw_list::View {.viewProjection = camera.GetViewProjectionMatrix(),
	                               .nearPlane = camera.GetNearClip(),
	                               .focalHeight = projection[1][1],
	                               .aspect = projection[0][0] != 0.0f ? projection[1][1] / projection[0][0] : 1.0f,
	                               .eye = camera.GetOrigin()};
}

} // namespace openblack::ecs
