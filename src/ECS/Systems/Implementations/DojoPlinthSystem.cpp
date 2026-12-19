/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "DojoPlinthSystem.h"

#include <cmath>

#include <map>
#include <utility>
#include <vector>

#include <glm/gtx/vec_swizzle.hpp>

#include "3D/AllMeshes.h"
#include "3D/LandIslandInterface.h"
#include "3D/PackNumbers.h"
#include "Common/X87Angle.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/DojoPlinths.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/DojoPlinthRules.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// The model of a model number of the pack of the edition
entt::id_type ModelOf(uint32_t packModel)
{
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	const auto model = pack_numbers::GameModel(pack_numbers::PackNumbersOf(edition), packModel);
	return resources::HashIdentifier(static_cast<MeshId>(model));
}
} // namespace

void DojoPlinthSystem::Raise(entt::entity building, int32_t plinth)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(building) || !registry.AllOf<CreatureIslesBuilding>(building))
	{
		return;
	}
	auto& plinths =
	    registry.AllOf<DojoPlinths>(building) ? registry.Get<DojoPlinths>(building) : registry.Assign<DojoPlinths>(building);
	plinths.raised |= 1U << dojo_plinths::PlinthOf(plinth);
}

void DojoPlinthSystem::Update(uint32_t frameGameMs)
{
	if (!Locator::drawnRegistry::has_value() || !Locator::terrainSystem::has_value() ||
	    !Locator::terrainSystem::value().IsLoaded())
	{
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	auto& drawn = Locator::drawnRegistry::value();

	// The heads that the frames show now, by their building and their plinth. A head whose building has gone goes too.
	std::map<std::pair<entt::entity, uint32_t>, entt::entity> heads;
	std::vector<entt::entity> gone;
	drawn.Each<const DojoPlinthHead>([&](entt::entity entity, const DojoPlinthHead& head) {
		if (!registry.Valid(head.dojo) || !registry.AllOf<DojoPlinths, Transform>(head.dojo))
		{
			gone.push_back(entity);
			return;
		}
		heads.emplace(std::pair {head.dojo, head.plinth}, entity);
	});
	for (const auto entity : gone)
	{
		drawn.Destroy(entity);
	}

	const auto dojoModel = ModelOf(dojo_plinths::k_DojoPackModel);
	const auto& terrain = Locator::terrainSystem::value();
	bool changed = !gone.empty();
	registry.Each<const DojoPlinths, const Transform, const Mesh>(
	    [&](entt::entity dojo, const DojoPlinths& plinths, const Transform& transform, const Mesh& mesh) {
		    // Only the Dojo shows its plinths
		    if (mesh.id != dojoModel)
		    {
			    return;
		    }
		    const float dojoAngle = ecs::placed_turn::AnglesOf(registry, dojo).y;
		    for (uint32_t plinth = 0; plinth < dojo_plinths::k_PlinthCount; ++plinth)
		    {
			    if ((plinths.raised & (1U << plinth)) == 0)
			    {
				    continue;
			    }
			    auto found = heads.find({dojo, plinth});
			    if (found == heads.end())
			    {
				    const auto made = drawn.Create();
				    drawn.Assign<Transform>(made, transform.position, glm::mat3(1.0f), glm::vec3(1.0f));
				    drawn.Assign<Mesh>(made, ModelOf(dojo_plinths::k_PackModels.at(plinth)), static_cast<int8_t>(0),
				                       static_cast<int8_t>(0));
				    drawn.Assign<DojoPlinthHead>(made, dojo, plinth, _headsAtTop ? 1.0f : dojo_plinths::k_StartRise);
				    found = heads.emplace(std::pair {dojo, plinth}, made).first;
			    }
			    auto& head = drawn.Get<DojoPlinthHead>(found->second);
			    head.rise = dojo_plinths::Rise(head.rise, frameGameMs);
			    // The plinth stands on its circle in the Dojo's own axes, and comes up from below the land
			    const float angle = dojo_plinths::AngleOf(plinth);
			    const auto across = (transform.rotation[0] * (std::cos(angle) * dojo_plinths::k_Radius)) +
			                        (transform.rotation[2] * (std::sin(angle) * dojo_plinths::k_Radius));
			    auto place = transform.position + across;
			    place.y = terrain.GetHeightAt(glm::xz(place)) + dojo_plinths::HeightOf(head.rise, transform.scale.y);
			    auto& headTransform = drawn.Get<Transform>(found->second);
			    headTransform.position = place;
			    headTransform.rotation = x87::GameTurnMatrix(0.0f, dojo_plinths::HeadingOf(dojoAngle, plinth), 0.0f);
			    changed = true;
		    }
	    });
	_headsAtTop = false;
	if (changed)
	{
		drawn.SetDirty();
	}
}

void DojoPlinthSystem::Reset()
{
	// The drawn registry goes with the land
	_headsAtTop = false;
}

void DojoPlinthSystem::FindAfterLoad()
{
	_headsAtTop = true;
}
