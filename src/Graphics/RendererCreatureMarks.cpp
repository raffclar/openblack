/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The renderer is one of the locator's implementations
#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <utility>

#include <bgfx/bgfx.h>
#include <entt/core/hashed_string.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "3D/L3DMesh.h"
#include "Camera/Camera.h"
#include "Creature/CreatureArt.h"
#include "Creature/CreatureMarkLooks.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/SpecialTattoos.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Graphics/Mesh.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/ShaderProgram.h"
#include "Graphics/Texture2D.h"
#include "Graphics/VertexBuffer.h"
#include "Graphics/ZSort.h"
#include "Locator.h"
#include "Particles/ParticleMaths.h"
#include "Particles/ParticleSprites.h"
#include "Renderer.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::graphics;
namespace looks = openblack::creature_mark_looks;

namespace
{
/// The lights add to what is behind them, and write no depth
constexpr uint64_t k_LightState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_GREATER |
                                  BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE);
/// The picture of the light is at the bottom edge of the sheet. A sheet that repeats mixes the top row of the sheet into
/// that edge, and a thin line shows there. The original Creature Isle does not repeat the sheet for the lights.
constexpr uint32_t k_SheetAddressing = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
} // namespace

void Renderer::StepCreatureMarkLooks(const DrawSceneDesc& drawDesc) const
{
	using namespace ecs::components;
	const auto& entities = drawDesc.entities;
	// The lights of the creatures that are gone, or that lost their marks, go
	std::erase_if(_creatureHandLights, [&entities](const auto& entry) {
		return !entities.Valid(entry.first) || !entities.AllOf<SpecialTattoos>(entry.first);
	});
	if (_warmingUp || !Locator::time::has_value())
	{
		return;
	}
	const looks::Random random = [this](float low, float high) {
		return std::uniform_real_distribution<float>(low, high)(_handLightRandom);
	};
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	for (auto& drawn : _drawnCreatures)
	{
		// Only a script of Creature Isle marks a creature. A copy of a creature shows no marks.
		if (drawn.posedBy != entt::null || !entities.Valid(drawn.entity))
		{
			continue;
		}
		const auto* tattoos = entities.TryGet<const SpecialTattoos>(drawn.entity);
		const auto* creature = entities.TryGet<const Creature>(drawn.entity);
		const auto* animation = entities.TryGet<const CreatureAnimation>(drawn.entity);
		const auto* transform = entities.TryGet<const Transform>(drawn.entity);
		if (tattoos == nullptr || creature == nullptr || animation == nullptr || transform == nullptr)
		{
			continue;
		}
		const auto* spells = entities.TryGet<const CreatureSpells>(drawn.entity);
		const bool duel =
		    Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsDuelling(drawn.entity);
		const auto shown = looks::ShownMarks(tattoos->marks, duel,
		                                     spells != nullptr && spells->spells.IsActive(creature_spells::Spell::Invisible),
		                                     spells != nullptr ? spells->fizz : 0.0f);
		const auto rigId = creature::GetRigId(creature->species);
		if ((!shown.band && !shown.handLights) || !rigs.Contains(rigId) || !rigs.Handle(rigId)->actionPoints.has_value())
		{
			continue;
		}
		const auto& points = *rigs.Handle(rigId)->actionPoints;
		const std::span<const glm::mat4> bones = animation->boneMatrices;
		const auto mirrorOf = [&](uint32_t bone) {
			return bone < animation->mirror.size() ? animation->mirror[bone] : std::numeric_limits<uint32_t>::max();
		};
		// The marks follow the body where the frame draws it
		const auto place = DrawnTransform(*transform, animation);
		const auto placement = creature::PlacementMatrix(place.position, place.rotation, place.scale);
		// The marks follow the size that the creature shows, not the scale that fits its model to that size
		const float size = ShownSize(*creature);

		if (shown.handLights)
		{
			const auto left = mirrorOf(points.rightHand);
			if (left < bones.size() && points.rightHand < bones.size())
			{
				const std::array<glm::vec3, looks::HandLights::k_Hands> hands {
				    glm::vec3(creature::PosedBone(left, bones, placement)[3]),
				    glm::vec3(creature::PosedBone(points.rightHand, bones, placement)[3]),
				};
				auto& lights = _creatureHandLights.try_emplace(drawn.entity, random).first->second;
				drawn.handLights =
				    lights.Step(static_cast<int32_t>(Locator::time::value().GetFrameGameTime().count()), hands, size, random);
			}
		}
		if (shown.band)
		{
			const auto band = looks::BandOf(creature->species);
			const auto end = band.limb == looks::Limb::RightHand  ? points.rightHand
			                 : band.limb == looks::Limb::LeftHand ? mirrorOf(points.rightHand)
			                                                      : mirrorOf(points.rightFoot);
			if (end < bones.size() && end >= 1 && end >= band.otherBonesBack)
			{
				const auto limb = creature::PosedBone(end - 1, bones, placement);
				const auto other = glm::vec3(creature::PosedBone(end - band.otherBonesBack, bones, placement)[3]);
				drawn.band = looks::BandMatrix(band, limb, other, size);
			}
		}
	}
}

void Renderer::DrawCreatureBand(const glm::mat4& band, const L3DMeshSubmitDesc& bodyDesc) const
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(looks::k_BandMeshId))
	{
		return;
	}
	// The band takes the light of the creature, as the eyes do. It is a solid model also while the body fizzes.
	L3DMeshSubmitDesc submitDesc = {};
	submitDesc.viewId = bodyDesc.viewId;
	submitDesc.program = _shaderManager->GetShader("Object");
	submitDesc.state = bodyDesc.state;
	submitDesc.modelMatrices = &band;
	submitDesc.matrixCount = 1;
	submitDesc.lightMultiply = bodyDesc.lightMultiply;
	submitDesc.lightAdd = bodyDesc.lightAdd;
	submitDesc.landLightScale = bodyDesc.landLightScale;
	submitDesc.groundShadows = false;
	submitDesc.modelLight = bodyDesc.modelLight;
	submitDesc.tint = glm::vec4(glm::vec3(bodyDesc.tint), 0.0f);
	DrawMesh(*meshes.Handle(looks::k_BandMeshId), submitDesc, std::numeric_limits<uint8_t>::max());
}

void Renderer::DrawCreatureHandLights(const DrawSceneDesc& desc, std::span<const looks::Light> lights) const
{
	// The lights are cells of the misc sheet, its alpha beside it
	static constexpr auto k_Sheet = entt::hashed_string("raw/misc0");
	static constexpr auto k_SheetAlpha = entt::hashed_string("raw/misc0a");
	const auto& textures = Locator::resources::value().GetTextures();
	if (!textures.Contains(k_Sheet.value()) || !textures.Contains(k_SheetAlpha.value()))
	{
		return;
	}
	using particles::sprites::SpriteInstance;
	constexpr auto k_Stride = static_cast<uint16_t>(sizeof(SpriteInstance));
	const auto count = static_cast<uint32_t>(lights.size());
	if (bgfx::getAvailInstanceDataBuffer(count, k_Stride) < count)
	{
		return;
	}
	bgfx::InstanceDataBuffer instances {};
	bgfx::allocInstanceDataBuffer(&instances, count, k_Stride);
	const auto cell = particles::maths::SpriteCellUv(looks::k_LightCell, looks::k_LightCellsPerRow);
	std::ranges::transform(lights, reinterpret_cast<SpriteInstance*>(instances.data), [&cell](const looks::Light& light) {
		return SpriteInstance {
		    .positionHalfWidth = {light.position, light.halfWidth},
		    .shape = {light.halfWidth, light.roll, 0.0f, 0.0f},
		    .uv = {cell.corner, cell.size},
		    .colour = {1.0f, 1.0f, 1.0f, static_cast<float>(light.alpha) / 255.0f},
		    .flags = glm::vec4(0.0f),
		};
	});
	const auto* program = _shaderManager->GetShader("ParticleInstanced");
	const auto diffuse = program->FindUniform("s_diffuse");
	const auto alpha = program->FindUniform("s_alpha");
	if (diffuse.has_value() && alpha.has_value())
	{
		program->SetTextureSampler(*diffuse, 0, *textures.Handle(k_Sheet), k_SheetAddressing);
		program->SetTextureSampler(*alpha, 1, *textures.Handle(k_SheetAlpha), k_SheetAddressing);
	}
	program->SetTextureSampler("s_landLuminosity", 6, GetLandLuminosity());
	program->SetTextureSampler("s_landLight", 7, GetLandLightTexture());
	bgfx::setState(k_LightState);
	_plane->GetVertexBuffer().Bind();
	bgfx::setInstanceDataBuffer(&instances, 0, count);
	// The lights add to each other, so their order has no effect. They take the place of the first hand among what blends.
	program->Submit(static_cast<bgfx::ViewId>(TranslucentView(desc.viewId)),
	                zsort::Depth(lights.front().position, desc.camera->GetOrigin()));
}
