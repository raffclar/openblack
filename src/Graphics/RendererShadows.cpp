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
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <bgfx/bgfx.h>
#include <glm/gtx/transform.hpp>

#include "3D/AllMeshes.h"
#include "3D/ChimneySmoke.h"
#include "3D/InfluenceCircle.h"
#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/LandBlock.h"
#include "3D/LandIslandInterface.h"
#include "3D/Mists.h"
#include "3D/StormClouds.h"
#include "3D/TempleDoors.h"
#include "3D/TempleInteriorInterface.h"
#include "3D/TempleMap.h"
#include "3D/WaterRings.h"
#include "Camera/Camera.h"
#include "Common/WorkerPool.h"
#include "Creature/CreatureHairLight.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreatureSpells.h"
#include "Creature/LeashOrders.h"
#include "ECS/BoatLaunchRules.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/DrawnPlace.h"
#include "ECS/MovingShadowCasters.h"
#include "ECS/Registry.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/UnderwaterBoundary.h"
#include "EngineConfig.h"
#include "Game.h"
#include "Graphics/BoneBudget.h"
#include "Graphics/DrawnFrame.h"
#include "Graphics/FrameBuffer.h"
#include "Graphics/HandLight.h"
#include "Graphics/LandFootprints.h"
#include "Graphics/LandShadowBake.h"
#include "Graphics/Mesh.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/ModelLight.h"
#include "Graphics/ObjectShadows.h"
#include "Graphics/RendererDetail.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/ShadowTexture.h"
#include "Graphics/ThrowLeadShadow.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Profiler.h"
#include "Renderer.h"
#include "Resources/Rereads.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Scenery/ObjectDrawList.h"
#include "Visual/DetailLevel.h"
#include "entt/locator/locator.hpp"

using namespace openblack;
using namespace openblack::graphics;
using namespace openblack::graphics::detail;
using namespace openblack::ecs::systems;

void Renderer::DrawObjectShadowPass(const DrawSceneDesc& drawDesc) const
{
	const auto viewId = static_cast<bgfx::ViewId>(RenderPass::ObjectShadow);
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::ObjectShadowPass);
	if (!drawDesc.drawIsland)
	{
		return;
	}

	// A texel for each texel of the blocks' textures, over the whole island
	const auto& island = *drawDesc.frame->land.island;
	const auto indexExtent = island.GetIndexExtent();
	const auto blocks = indexExtent.maximum - indexExtent.minimum + glm::u16vec2(1, 1);
	const auto width = static_cast<uint16_t>(blocks.x * lnd::LNDMaterial::k_Width);
	const auto height = static_cast<uint16_t>(blocks.y * lnd::LNDMaterial::k_Height);
	uint16_t shadowWidth = 0;
	uint16_t shadowHeight = 0;
	if (_objectShadowFrameBuffer)
	{
		_objectShadowFrameBuffer->GetSize(shadowWidth, shadowHeight);
	}
	if (shadowWidth != width || shadowHeight != height)
	{
		_objectShadowFrameBuffer = std::make_unique<FrameBuffer>("Object Shadows", width, height, TextureFormat::R8,
		                                                         std::nullopt, static_cast<uint8_t>(1), Wrapping::ClampEdge);
	}

	_objectShadowFrameBuffer->Bind(RenderPass::ObjectShadow);
	bgfx::setViewRect(viewId, 0, 0, width, height);
	bgfx::setViewClear(viewId, BGFX_CLEAR_COLOR, 0x00000000);
	bgfx::touch(viewId);
	_movingTreeShadows = false;
	_landShadowsBaked = false;
	if (!drawDesc.drawEntities)
	{
		return;
	}

	// The fill baked the shadows of the things into the land
	_landShadowsBaked = _landShadowBake && _landShadowBake->GetTexture() != nullptr;
	const bool movingTrees = drawDesc.drawVegetation && Locator::config::value().dynamicTreeShadows;
	if (!movingTrees)
	{
		return;
	}

	// The trees' shadows drawn as they are this frame, swaying with them and bent away from the hand
	const auto view = island.GetOrthoView();
	const auto proj = island.GetOrthoProj();
	bgfx::setViewTransform(viewId, &view, &proj);

	// Meshes without bones cast with the shader that declares only their model matrix
	const auto* shader = _shaderManager->GetShader("ObjectShadowInstanced");
	const auto* staticShader = _shaderManager->GetShader("ObjectShadowStaticInstanced");
	const auto sun = glm::vec4(ObjectShadows::k_Sun, 0.0f);
	shader->SetUniformValue("u_shadowSun", &sun);
	staticShader->SetUniformValue("u_shadowSun", &sun);

	const auto& meshManager = Locator::resources::value().GetMeshes();
	const auto& renderCtx = *drawDesc.frame->models;
	L3DMeshSubmitDesc submitDesc = {};
	submitDesc.viewId = RenderPass::ObjectShadow;
	// Overlapping shadows cover the same texels, both sides of every triangle cast
	submitDesc.state = BGFX_STATE_WRITE_R;
	for (const auto& [meshId, placers] : renderCtx.treeInstancedDrawDescs)
	{
		if (placers.count == 0 || !meshManager.Contains(meshId))
		{
			continue;
		}
		const auto mesh = meshManager.Handle(meshId);
		submitDesc.instanceDesc =
		    std::make_unique<graphics::InstanceDesc>(renderCtx.treeInstanceUniformBuffer, placers.offset, placers.count);
		const static auto k_Identity = glm::mat4(1.0f);
		submitDesc.modelMatrices = &k_Identity;
		submitDesc.matrixCount = 1;
		if (mesh->IsBoned() && !mesh->GetBoneMatrices().empty())
		{
			submitDesc.modelMatrices = mesh->GetBoneMatrices().data();
			submitDesc.matrixCount = static_cast<uint8_t>(mesh->GetBoneMatrices().size());
		}
		submitDesc.program = bone_budget::For(submitDesc.matrixCount) == bone_budget::Budget::Single ? staticShader : shader;
		DrawMesh(*mesh, submitDesc, std::numeric_limits<uint8_t>::max());
	}
	_movingTreeShadows = true;
}

void Renderer::SetObjectShadowUniforms(const ShaderProgram& program) const
{
	const auto& island = *_drawnFrame->land.island;
	auto u_objectShadows = glm::vec4(0.0f);
	if (_objectShadowFrameBuffer)
	{
		uint16_t width = 0;
		uint16_t height = 0;
		_objectShadowFrameBuffer->GetSize(width, height);
		u_objectShadows = glm::vec4(_movingTreeShadows ? ObjectShadows::k_MaxDarkness : 0.0f,
		                            1.0f / static_cast<float>(std::max<uint16_t>(width, 1)),
		                            1.0f / static_cast<float>(std::max<uint16_t>(height, 1)), 0.0f);
	}
	program.SetTextureSampler("s5_objectShadows", 5,
	                          _objectShadowFrameBuffer ? _objectShadowFrameBuffer->GetColorAttachment()
	                                                   : island.GetHeightMap());
	const auto* baked = _landShadowsBaked && _landShadowBake ? _landShadowBake->GetTexture() : nullptr;
	if (baked != nullptr)
	{
		u_objectShadows.w = 1.0f;
		program.SetTextureSampler("s14_landShadows", 14, *baked);
	}
	else
	{
		// Not read without the baked shadows
		program.SetTextureSampler("s14_landShadows", 14, island.GetHeightMap());
	}
	program.SetUniformValue("u_objectShadows", &u_objectShadows);
}

namespace
{
/// A creature frozen or fizzed this far casts no shadow
constexpr float k_NoShadowSpellLook = 0.2f;

/// Writes the data of a shadow as the land and the objects read it (see ground_shadow.sh): where it lies, then the levels
/// of its texture, four in each texel
void WriteGroundShadowData(const glm::vec3& standsAt, const GroundShadow::Cast& cast, const GroundShadow::Footprint& footprint,
                           const std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels>& levels,
                           std::span<glm::vec4, GroundShadow::k_DataTexels> data)
{
	data[0] = GroundShadow::Receiver(footprint, cast);
	data[1] = glm::vec4(GroundShadow::LightWay(standsAt, cast.light), footprint.nearest, 0.0f);
	data[2] = glm::vec4(footprint.low, footprint.high);
	data[3] = glm::vec4(0.0f);
	for (size_t texel = 0; texel < levels.size(); texel += 4)
	{
		data[4 + (texel / 4)] = glm::vec4(levels[texel], levels[texel + 1], levels[texel + 2], levels[texel + 3]);
	}
}
} // namespace

void Renderer::AddGroundShadowBody(const GroundShadowBody& body, GroundShadowScratch& scratch)
{
	// Each bone's matrix in the world, once
	auto& bones = scratch.bones;
	bones.resize(body.pose.size());
	std::ranges::transform(body.pose, bones.begin(), [&body](const glm::mat4& bone) { return body.model * bone; });
	const auto& subMeshes = body.mesh->GetSubMeshes();
	for (size_t index = 0; index < subMeshes.size(); ++index)
	{
		const auto& subMesh = *subMeshes[index];
		// Only the parts drawn in the most detail
		if ((subMesh.GetFlags().lodMask & 1U) == 0)
		{
			continue;
		}
		const auto& geometry = subMesh.GetBodyGeometry();
		// The matching parts of the meshes the body is blended towards, and how far
		std::array<const std::vector<glm::vec3>*, 3> targets {};
		std::array<float, 3> weights {};
		size_t targetCount = 0;
		if (body.morph != nullptr)
		{
			for (size_t axis = 0; axis < targets.size(); ++axis)
			{
				const auto* target = body.morph->meshes.at(axis);
				const auto weight = body.morph->weights[static_cast<glm::length_t>(axis)];
				if (target == nullptr || weight == 0.0f || index >= target->GetSubMeshes().size())
				{
					continue;
				}
				const auto& positions = target->GetSubMeshes()[index]->GetBodyGeometry().positions;
				if (positions.size() == geometry.positions.size())
				{
					// The targets keep the order of the axes, thus the sum below adds them in the same order
					targets.at(targetCount) = &positions;
					weights.at(targetCount) = weight;
					++targetCount;
				}
			}
		}
		// A part moved by bones may dip below the level; one moved with the body whole is kept above it
		const bool boned = subMesh.GetFlags().hasBones != 0U;
		scratch.parts.push_back({.subMesh = &subMesh,
		                         .first = static_cast<uint32_t>(scratch.points.size()),
		                         .secondRowsOnly = body.secondRowsOnly});
		for (size_t i = 0; i < geometry.positions.size(); ++i)
		{
			auto local = geometry.positions[i];
			for (size_t target = 0; target < targetCount; ++target)
			{
				local += weights[target] * ((*targets[target])[i] - geometry.positions[i]);
			}
			// Every vertex moved by its own bone alone
			const auto bone = i < geometry.bones.size() ? geometry.bones[i] : L3DSubMesh::k_NoBone;
			const auto world = (bone < bones.size() ? bones[bone] : body.model) * glm::vec4(local, 1.0f);
			scratch.points.push_back({.position = glm::vec3(world), .keptAboveLevel = !boned});
		}
	}
}

std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels>
Renderer::GroundShadowLevels(const GroundShadow::Footprint& footprint, uint8_t alpha, GroundShadowScratch& scratch)
{
	auto& samples = scratch.samples;
	samples.resize(scratch.flattened.size());
	GroundShadow::Samples(scratch.flattened, footprint, samples);
	scratch.coverage = {};
	for (const auto& part : scratch.parts)
	{
		const auto& geometry = part.subMesh->GetBodyGeometry();
		for (const auto& primitive : part.subMesh->GetPrimitives())
		{
			const auto end = std::min<size_t>(primitive.indicesOffset + primitive.indicesCount, geometry.indices.size());
			if (primitive.indicesOffset < end)
			{
				const auto indices =
				    std::span(geometry.indices).subspan(primitive.indicesOffset, end - primitive.indicesOffset);
				GroundShadow::CoverTriangles(scratch.coverage, samples, indices, part.first, primitive.twoSided,
				                             part.secondRowsOnly);
			}
		}
	}
	return GroundShadow::Levels(scratch.coverage, alpha);
}

std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels>
Renderer::ShadowTextureLevels(std::span<const GroundShadowBody> bodies, const GroundShadow::Footprint& footprint,
                              const GroundShadow::Cast& cast, uint8_t alpha) const
{
	// Each triangle of the nearest detail, without the parts that bones move, through the alpha of its texture: the
	// model's own skin, or a texture of the pack that its models share. A triangle without a mask casts nothing.
	const auto& textures = Locator::resources::value().GetTextures();
	shadow_texture::Canvas canvas;
	for (const auto& body : bodies)
	{
		if (!body.throughAlpha)
		{
			continue;
		}
		for (const auto& subMesh : body.mesh->GetSubMeshes())
		{
			const auto flags = subMesh->GetFlags();
			if ((flags.lodMask & 1U) == 0 || flags.hasBones != 0U)
			{
				continue;
			}
			const auto& geometry = subMesh->GetBodyGeometry();
			for (const auto& primitive : subMesh->GetPrimitives())
			{
				const auto* mask = body.mesh->GetSkinAlpha(primitive.skinID);
				if (mask == nullptr)
				{
					if (const auto* shared = textures.Find(primitive.skinID); shared != nullptr)
					{
						mask = shared->GetAlphaMask();
					}
				}
				if (mask == nullptr)
				{
					continue;
				}
				const auto end = std::min<size_t>(primitive.indicesOffset + primitive.indicesCount, geometry.indices.size());
				for (size_t i = primitive.indicesOffset; i + 2 < end; i += 3)
				{
					std::array<shadow_texture::Corner, 3> corners {};
					bool valid = true;
					for (size_t k = 0; k < corners.size(); ++k)
					{
						const auto vertex = geometry.indices[i + k];
						if (vertex >= geometry.positions.size() || vertex >= geometry.uvs.size())
						{
							valid = false;
							break;
						}
						corners.at(k) = shadow_texture::CornerOf(geometry.positions[vertex], geometry.uvs[vertex], body.model,
						                                         footprint, cast);
					}
					if (valid)
					{
						shadow_texture::Fill(canvas, *mask, corners);
					}
				}
			}
		}
	}
	return shadow_texture::Levels(canvas, alpha);
}

void Renderer::StartGroundShadows(const DrawSceneDesc& drawDesc) const
{
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::GroundShadowPass);
	_groundShadowsStarted = true;
	const auto& renderCtx = Locator::rendereringSystem::value().GetContext();
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool casts = Locator::config::value().drawCreatureShadows && drawDesc.drawEntities && drawDesc.drawIsland &&
	                   !inTemple && Locator::terrainSystem::has_value();

	const auto& meshManager = Locator::resources::value().GetMeshes();
	const auto camera = drawDesc.camera->GetOrigin();
	const auto scaleOf = [](const glm::mat4& model) {
		return std::max({glm::length(glm::vec3(model[0])), glm::length(glm::vec3(model[1])), glm::length(glm::vec3(model[2]))});
	};
	using Caster = GroundShadowCaster;
	auto& casters = _groundShadowCasters;
	casters.clear();
	// The things under the sea, whose shadows stay as they were when they went under
	auto& underSea = _groundShadowUnderSea;
	underSea.clear();
	// Kept for the bodies that are blended, in place: made room for first, thus the casters can point to them
	auto& morphs = _groundShadowMorphs;
	morphs.clear();
	morphs.reserve(renderCtx.entityDraws.size() + 1);
	// The copies of the poses of the things of the world. The workers make the shadows while the draw continues, and
	// the world can change then, thus a caster points only to these copies or to the poses of the models. Each copy
	// keeps its memory from frame to frame. A copy keeps its place in memory when the list grows.
	auto& poses = _groundShadowPoses;
	size_t posesUsed = 0;
	const auto own = [&poses, &posesUsed](std::span<const glm::mat4> pose) {
		if (posesUsed == poses.size())
		{
			poses.emplace_back();
		}
		auto& kept = poses[posesUsed++];
		kept.assign(pose.begin(), pose.end());
		return std::span<const glm::mat4>(kept);
	};

	if (casts)
	{
		const auto& land = Locator::terrainSystem::value();
		// The land blocks as the box test of this frame sees them, which every moving shadow needs before it shows
		static_assert(GroundShadow::k_BlockRange == object_draw_list::k_Range);
		auto& sights = _groundShadowSights;
		sights.fill({});
		{
			const auto viewProjection = drawDesc.camera->GetViewProjectionMatrix();
			const auto nearPlane = drawDesc.camera->GetNearClip();
			const bool reflected = Locator::config::value().detail.landReflection;
			for (const auto& block : land.GetBlocks())
			{
				const auto at = block.GetBlockPosition();
				if (block.GetLndBlock() == nullptr || at.x < 0 || at.x >= GroundShadow::k_BlocksPerSide || at.y < 0 ||
				    at.y >= GroundShadow::k_BlocksPerSide)
				{
					continue;
				}
				const object_draw_list::Block box {
				    .corner = block.GetMapPosition(), .highestAltitude = block.GetHighestAltitude(), .reflected = reflected};
				sights.at((static_cast<size_t>(at.x) * GroundShadow::k_BlocksPerSide) + static_cast<size_t>(at.y)) = {
				    .present = true,
				    .inView = Locator::objectDrawListSystem::has_value()
				                  ? Locator::objectDrawListSystem::value().BlockInView(viewProjection, nearPlane, box)
				                  : object_draw_list::BlockInView(viewProjection, nearPlane, box),
				    .distance = object_draw_list::BlockDistance(camera, box),
				};
			}
		}
		// The fade of a moving shadow, none when no land block near the place lets it show
		const auto fadeAt = [&sights, &camera](const glm::vec3& place, float ground, float radius) {
			return GroundShadow::NearBlockShows(place, sights)
			           ? GroundShadow::Fade(glm::distance(camera, glm::vec3(place.x, ground, place.z)), radius)
			           : 0.0f;
		};
		// The fade of a creature's or the hand's shadow. With the player's "maximum detail" option, it has no range of
		// the blocks and no fade with the distance.
		const bool maximumDetail = Locator::config::value().maximumDetail;
		const auto creatureFadeAt = [&sights, &camera, maximumDetail](const glm::vec3& place, float ground, float radius) {
			return GroundShadow::NearBlockShows(place, sights, GroundShadow::CreatureBlockRange(maximumDetail))
			           ? GroundShadow::CreatureFade(glm::distance(camera, glm::vec3(place.x, ground, place.z)), radius,
			                                        maximumDetail)
			           : 0.0f;
		};
		// A globe in a hand has no model of its own in the draws of the things in the hands. Its shadow uses the
		// globe's dome where the hand holds it, as the shadow of any other thing does.
		using HeldDraws = std::vector<ecs::systems::RenderContext::HighDetailDraw>;
		HeldDraws heldGlobes;
		{
			const auto& registry = Locator::entitiesRegistry::value();
			registry
			    .Each<const ecs::components::InHand, const ecs::components::OneOffSpellSeed, const ecs::components::Transform>(
			        [&heldGlobes, &registry](entt::entity entity, const ecs::components::InHand& /*unused*/,
			                                 const ecs::components::OneOffSpellSeed& /*unused*/,
			                                 const ecs::components::Transform& transform) {
				        const auto placed = ecs::drawn_place::DrawnTransformOf(registry, entity, transform);
				        const auto model =
				            glm::translate(placed.position) * glm::mat4(placed.rotation) * glm::scale(placed.scale);
				        heldGlobes.push_back({.entity = entity,
				                              .mesh = ecs::components::OneOffSpellSeed::k_MeshId.value(),
				                              .model = model,
				                              .castModel = model});
			        },
			        entt::exclude<ecs::components::Mesh>);
		}
		const std::array<const HeldDraws*, 3> heldDrawLists {&renderCtx.inHandDraws, &renderCtx.heldTreeDraws, &heldGlobes};

		// The hand's, cast from the sun and laid on the ground beneath it, with what it holds
		if (drawDesc.drawHand && Locator::handSystem::has_value() && Locator::skyClockSystem::has_value())
		{
			const auto handEntity =
			    Locator::handSystem::value().GetOwnHands()[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Left)];
			const auto& registry = Locator::entitiesRegistry::value();
			const auto [hand, mesh, transform] =
			    registry.TryGet<ecs::components::Hand, ecs::components::Mesh, ecs::components::Transform>(handEntity);
			if (hand != nullptr && mesh != nullptr && transform != nullptr && meshManager.Contains(mesh->id))
			{
				const auto* handMesh = &*meshManager.Handle(mesh->id);
				const auto model =
				    glm::translate(transform->position) * glm::mat4(transform->rotation) * glm::scale(transform->scale);
				// EXPERIMENT (not for merge): while the experiment's view is on, the shadow falls on the sea bed
				const auto handPoint = glm::vec2(transform->position.x, transform->position.z);
				const auto ground = underwater_boundary::FloorAt(handPoint, land.GetHeightAt(handPoint));
				const auto radius =
				    openblack::graphics::mesh_detail::HalfDiagonal(handMesh->GetBoundingBox().Size()) * scaleOf(model);
				const auto& sky = Locator::skyClockSystem::value();
				const auto fade = creatureFadeAt(transform->position, ground, radius) *
				                  HandShadow::Daylight(sky.GetTime(), sky.GetDayNightTimes());
				const auto alpha = GroundShadow::ScaledAlpha(fade);
				// What the hand holds. The trees have a draw of their own, thus a held tree is in a list of its own.
				const auto heldByThisHand = [&registry, handEntity](const auto& draw) {
					const auto* inHand = registry.TryGet<const ecs::components::InHand>(draw.entity);
					return inHand != nullptr && inHand->hand == handEntity;
				};
				const ecs::systems::RenderContext::HighDetailDraw* held = nullptr;
				for (const auto* draws : heldDrawLists)
				{
					if (const auto found = std::ranges::find_if(*draws, heldByThisHand);
					    held == nullptr && found != draws->end())
					{
						held = &*found;
					}
				}
				// On the lead of a throw, the hand's shadow takes the thing where the frame before drew it
				std::optional<glm::mat4> heldModel;
				if (held != nullptr)
				{
					const auto* inHand = registry.TryGet<const ecs::components::InHand>(held->entity);
					const bool onLead = inHand->drawn.has_value() && inHand->drawn->onThrowLead;
					std::optional<glm::mat4> before;
					if (_handHeldDrawnBefore.has_value() && _handHeldDrawnBefore->first == held->entity)
					{
						before = _handHeldDrawnBefore->second;
					}
					heldModel = throw_lead_shadow::HandShadowModel(held->model, onLead, before);
					_handHeldDrawnBefore = std::pair {held->entity, held->model};
				}
				else
				{
					_handHeldDrawnBefore.reset();
				}
				if (alpha > 0)
				{
					const L3DMeshSubmitDesc::MorphTargets* handMorph = nullptr;
					if (const auto targets = HandMorphTargets())
					{
						handMorph = &morphs.emplace_back(*targets);
					}
					Caster caster {
					    .bodies = {},
					    .bodyCount = 1,
					    .standsAt = transform->position,
					    .cast = {.light =
					                 HandShadow::LightPoint(glm::vec3(transform->position.x, ground, transform->position.z),
					                                        sky.GetTime(), sky.GetDayNightTimes()),
					             .level = ground,
					             .ground = ground},
					    .alpha = alpha,
					    .onObjects = true,
					};
					caster.bodies.at(0) = {
					    .mesh = handMesh,
					    .model = model,
					    .pose = hand->boneMatrices.empty() ? std::span<const glm::mat4>(handMesh->GetBoneMatrices())
					                                       : own(hand->boneMatrices),
					    .morph = handMorph,
					    .secondRowsOnly = true,
					};
					// What the hand holds counts every sample. A tree, a pot or a crop fills the shadow through its
					// textures' alpha instead, as its moving shadow does.
					if (held != nullptr && meshManager.Contains(held->mesh))
					{
						const auto* heldMesh = &*meshManager.Handle(held->mesh);
						std::span<const glm::mat4> pose = heldMesh->GetBoneMatrices();
						if (const auto* villagerPose = registry.TryGet<const ecs::components::VillagerPose>(held->entity);
						    villagerPose != nullptr && villagerPose->bones.size() == pose.size())
						{
							pose = own(villagerPose->bones);
						}
						caster.bodies.at(1) = {.mesh = heldMesh,
						                       .model = *heldModel,
						                       .pose = pose,
						                       .morph = nullptr,
						                       .secondRowsOnly = false,
						                       .throughAlpha =
						                           ecs::MovingShadowOf(registry, held->entity) == ecs::MovingShadow::Texture};
						caster.bodyCount = 2;
					}
					casters.push_back(caster);
				}
			}
		}

		// The creatures', cast from the scene's light brought round above each, and laid straight down
		const auto light = glm::vec3(GetModelLight());
		for (const auto& [entity, instance] : renderCtx.entityDraws)
		{
			const auto* mesh = drawDesc.entities.TryGet<const ecs::components::Mesh>(entity);
			if (mesh == nullptr || !drawDesc.entities.AnyOf<ecs::components::Creature>(entity) ||
			    !meshManager.Contains(mesh->id) || instance >= renderCtx.instanceUniforms.size())
			{
				continue;
			}
			// A creature frozen or fizzed a fifth of the way or more casts no shadow
			if (const auto* spells = drawDesc.entities.TryGet<const ecs::components::CreatureSpells>(entity);
			    spells != nullptr && (spells->freeze >= k_NoShadowSpellLook || spells->fizz >= k_NoShadowSpellLook))
			{
				continue;
			}
			const auto* body = &*meshManager.Handle(mesh->id);
			const auto& model = renderCtx.instanceUniforms[instance].model;
			const auto standsAt = glm::vec3(model[3]);
			const auto radius = openblack::graphics::mesh_detail::HalfDiagonal(body->GetBoundingBox().Size()) * scaleOf(model);
			const auto ground = land.GetHeightAt(glm::vec2(standsAt.x, standsAt.z));
			const auto alpha = GroundShadow::ScaledAlpha(creatureFadeAt(standsAt, ground, radius));
			if (alpha == 0)
			{
				continue;
			}
			const auto* animation = drawDesc.entities.TryGet<const ecs::components::CreatureAnimation>(entity);
			const auto pose = animation != nullptr && animation->boneMatrices.size() == body->GetBoneMatrices().size()
			                      ? own(animation->boneMatrices)
			                      : std::span<const glm::mat4>(body->GetBoneMatrices());
			const auto* creature = drawDesc.entities.TryGet<const ecs::components::Creature>(entity);
			const auto* morph = drawDesc.entities.TryGet<const ecs::components::CreatureMorph>(entity);
			const L3DMeshSubmitDesc::MorphTargets* bodyMorph = nullptr;
			if (creature != nullptr && morph != nullptr)
			{
				const auto ids = creature_morph::MeshesOf(
				    creature->species, morph->vertices, [&meshManager](entt::id_type id) { return meshManager.Contains(id); });
				bodyMorph = &morphs.emplace_back(L3DMeshSubmitDesc::MorphTargets {
				    .meshes = {&*meshManager.Handle(ids.evilGood), &*meshManager.Handle(ids.thinFat),
				               &*meshManager.Handle(ids.weakStrong)},
				    .weights =
				        glm::abs(glm::vec3(morph->vertices.evilGood, morph->vertices.thinFat, morph->vertices.weakStrong)),
				    .skins = {},
				    .blendSeams = false,
				});
			}
			Caster caster {
			    .bodies = {},
			    .bodyCount = 1,
			    .standsAt = standsAt,
			    .cast = {.light = GroundShadow::CreatureLight(light, standsAt, radius),
			             .level = standsAt.y,
			             .ground = standsAt.y},
			    .alpha = alpha,
			    .onObjects = true,
			};
			caster.bodies.at(0) = {.mesh = body, .model = model, .pose = pose, .morph = bodyMorph, .secondRowsOnly = false};
			casters.push_back(caster);
		}

		// The high-detail villagers', cast from the fixed far sun onto the ground beneath them, on the land only; and the
		// explorers' boat's as it is pushed down the beach, cast the same way onto the land and the things on it
		const auto castFromSun = [&](const ecs::systems::RenderContext::HighDetailDraw& draw, bool onObjects) {
			if (!meshManager.Contains(draw.mesh))
			{
				return;
			}
			const auto* mesh = &*meshManager.Handle(draw.mesh);
			const auto& model = draw.castModel;
			const auto standsAt = glm::vec3(model[3]);
			const auto ground = land.GetHeightAt(glm::vec2(standsAt.x, standsAt.z));
			const auto radius = openblack::graphics::mesh_detail::HalfDiagonal(mesh->GetBoundingBox().Size()) * scaleOf(model);
			const auto alpha = static_cast<uint8_t>(fadeAt(standsAt, ground, radius));
			if (alpha == 0)
			{
				return;
			}
			// The body in the pose of the clip it plays. A thing with no entity of the land, as the boat of the film, rests.
			const auto& rest = mesh->GetBoneMatrices();
			std::span<const glm::mat4> pose = rest;
			if (const auto* villagerPose = draw.entity != entt::null
			                                   ? drawDesc.entities.TryGet<const ecs::components::VillagerPose>(draw.entity)
			                                   : nullptr)
			{
				if (!rest.empty() && villagerPose->clipBones.size() == rest.size())
				{
					pose = own(villagerPose->clipBones);
				}
				else if (villagerPose->bones.size() == rest.size())
				{
					pose = own(villagerPose->bones);
				}
			}
			Caster caster {
			    .bodies = {},
			    .bodyCount = 1,
			    .standsAt = standsAt,
			    .cast = {.light = GroundShadow::k_Sun, .level = standsAt.y, .ground = ground},
			    .alpha = alpha,
			    .onObjects = onObjects,
			};
			caster.bodies.at(0) = {.mesh = mesh, .model = model, .pose = pose, .morph = nullptr, .secondRowsOnly = false};
			casters.push_back(caster);
		};
		for (const auto& draw : renderCtx.highDetailDraws)
		{
			castFromSun(draw, false);
		}
		for (const auto& draw : renderCtx.filmShadowDraws)
		{
			castFromSun(draw, true);
		}

		// The thing that this computer threw, while it goes along the lead of the throw. Every thing casts this shadow,
		// whatever its kind, a globe too: from a light straight above where it is drawn, onto the land only.
		const auto& registry = Locator::entitiesRegistry::value();
		const auto onThrowLead = [&registry](const auto& draw) {
			const auto* inHand = registry.TryGet<const ecs::components::InHand>(draw.entity);
			return inHand != nullptr && inHand->drawn.has_value() && inHand->drawn->onThrowLead;
		};
		const ecs::systems::RenderContext::HighDetailDraw* lead = nullptr;
		for (const auto* draws : heldDrawLists)
		{
			if (const auto found = std::ranges::find_if(*draws, onThrowLead); lead == nullptr && found != draws->end())
			{
				lead = &*found;
			}
		}
		// A thing with no model makes no shadow
		if (lead != nullptr && !meshManager.Contains(lead->mesh))
		{
			lead = nullptr;
		}
		std::optional<Caster> leadCaster;
		uint8_t leadAlpha = 0;
		if (lead != nullptr)
		{
			const auto* body = &*meshManager.Handle(lead->mesh);
			const auto& model = lead->model;
			const auto origin = glm::vec3(model[3]);
			const auto ground = land.GetHeightAt(glm::vec2(origin.x, origin.z));
			const auto radius = openblack::graphics::mesh_detail::HalfDiagonal(body->GetBoundingBox().Size()) * scaleOf(model);
			leadAlpha = static_cast<uint8_t>(fadeAt(origin, ground, radius));
			// An animated thing casts in the pose of its clip
			const auto& rest = body->GetBoneMatrices();
			std::span<const glm::mat4> pose = rest;
			if (const auto* villagerPose = registry.TryGet<const ecs::components::VillagerPose>(lead->entity))
			{
				if (!rest.empty() && villagerPose->clipBones.size() == rest.size())
				{
					pose = own(villagerPose->clipBones);
				}
				else if (villagerPose->bones.size() == rest.size())
				{
					pose = own(villagerPose->bones);
				}
			}
			else if (const auto* animalPose = registry.TryGet<const ecs::components::AnimalPose>(lead->entity);
			         animalPose != nullptr && animalPose->bones.size() == rest.size())
			{
				pose = own(animalPose->bones);
			}
			leadCaster = Caster {
			    .bodies = {},
			    .bodyCount = 1,
			    .standsAt = origin,
			    .cast = throw_lead_shadow::LeadCast(origin, ground),
			    .alpha = leadAlpha,
			    .onObjects = false,
			};
			leadCaster->bodies.at(0) = {.mesh = body,
			                            .model = model,
			                            .pose = pose,
			                            .morph = nullptr,
			                            .secondRowsOnly = false,
			                            .throughAlpha =
			                                ecs::MovingShadowOf(registry, lead->entity) == ecs::MovingShadow::Texture};
		}
		// The shadow shows only on the frames of the lead. The game keeps the shadow on the land after the lead.
		// openblack removes it (deviations, signed off by the user).
		if (throw_lead_shadow::StepOf(lead != nullptr, leadAlpha) == throw_lead_shadow::Step::Lead)
		{
			casters.push_back(*leadCaster);
		}

		// The things that the physics moves, cast from a light straight above where each is drawn, onto the land only
		drawDesc.entities.Each<const ecs::components::Mesh, const ecs::components::PhysicsDrawPose>(
		    [&](entt::entity entity, const ecs::components::Mesh& mesh, const ecs::components::PhysicsDrawPose& drawn) {
			    const auto kind = ecs::MovingShadowOf(drawDesc.entities, entity);
			    if (kind == ecs::MovingShadow::None || !meshManager.Contains(mesh.id))
			    {
				    return;
			    }
			    if (drawn.underSea)
			    {
				    underSea.push_back(entity);
				    return;
			    }
			    const auto* body = &*meshManager.Handle(mesh.id);
			    // An animated thing casts in the pose of its clip, and casts nothing while it has no clip
			    const auto& rest = body->GetBoneMatrices();
			    std::span<const glm::mat4> pose = rest;
			    if (const auto* villagerPose = drawDesc.entities.TryGet<const ecs::components::VillagerPose>(entity))
			    {
				    if (villagerPose->clip == AnimId::Invalid)
				    {
					    return;
				    }
				    if (!rest.empty() && villagerPose->clipBones.size() == rest.size())
				    {
					    pose = own(villagerPose->clipBones);
				    }
				    else if (villagerPose->bones.size() == rest.size())
				    {
					    pose = own(villagerPose->bones);
				    }
			    }
			    else if (const auto* animalPose = drawDesc.entities.TryGet<const ecs::components::AnimalPose>(entity))
			    {
				    if (animalPose->bones.empty())
				    {
					    return;
				    }
				    if (animalPose->bones.size() == rest.size())
				    {
					    pose = own(animalPose->bones);
				    }
			    }
			    const auto model = glm::translate(glm::mat4(1.0f), drawn.origin) * glm::mat4(drawn.axes);
			    const auto ground = land.GetHeightAt(glm::vec2(drawn.origin.x, drawn.origin.z));
			    const auto radius =
			        openblack::graphics::mesh_detail::HalfDiagonal(body->GetBoundingBox().Size()) * scaleOf(model);
			    const auto alpha = static_cast<uint8_t>(fadeAt(drawn.origin, ground, radius));
			    if (alpha == 0)
			    {
				    return;
			    }
			    Caster caster {
			        .bodies = {},
			        .bodyCount = 1,
			        .standsAt = drawn.origin,
			        .cast = {.light = shadow_texture::LightAbove(drawn.origin), .level = drawn.origin.y, .ground = ground},
			        .alpha = alpha,
			        .onObjects = false,
			        .kept = entity,
			    };
			    caster.bodies.at(0) = {.mesh = body,
			                           .model = model,
			                           .pose = pose,
			                           .morph = nullptr,
			                           .secondRowsOnly = false,
			                           .throughAlpha = kind == ecs::MovingShadow::Texture};
			    casters.push_back(caster);
		    });
	}

	// Each shadow's texture counted from its bodies' triangles, as the game counts them, and handed over with where it
	// lies; what is laid on objects goes first
	std::ranges::stable_partition(casters, &Caster::onObjects);
	// Each shadow uses only its caster, thus the workers make the shadows at the same time, each into its own place.
	// The draw continues while the workers make them. Then DrawGroundShadowPass hands them over in the order of the
	// casters. A shadow that the textures' alpha fills reads the texture cache, thus the main thread makes it there.
	_groundShadowMade.resize(casters.size());
	const auto make = [this, &casters = std::as_const(casters)](size_t index, size_t lane) {
		const auto& caster = casters[index];
		auto& scratch = _groundShadowScratch[lane];
		auto& made = _groundShadowMade[index];
		scratch.points.clear();
		scratch.parts.clear();
		// Every body counts for where the shadow lies. The samples count only the bodies that do not fill through
		// their textures' alpha: the main thread fills those later.
		const auto bodies = std::span(caster.bodies).first(caster.bodyCount);
		for (const auto& body : bodies)
		{
			const auto counted = scratch.parts.size();
			AddGroundShadowBody(body, scratch);
			if (body.throughAlpha)
			{
				scratch.parts.resize(counted);
			}
		}
		scratch.flattened.resize(scratch.points.size());
		made.footprint = GroundShadow::Measure(scratch.points, caster.standsAt, caster.cast, scratch.flattened);
		made.dataMade = false;
		// A shadow with a part that fills through the alpha joins its two parts at full opacity first
		const bool filled = std::ranges::any_of(bodies, &GroundShadowBody::throughAlpha);
		if (made.footprint && !std::ranges::all_of(bodies, &GroundShadowBody::throughAlpha))
		{
			made.levels = GroundShadowLevels(*made.footprint, filled ? GroundShadow::k_Opaque : caster.alpha, scratch);
			// The data of a shadow without a part that fills through the alpha is complete now
			if (!filled)
			{
				WriteGroundShadowData(caster.standsAt, caster.cast, *made.footprint, made.levels, made.data);
				made.dataMade = true;
			}
		}
	};
	_workers->Start(casters.size(), make);
}

void Renderer::DrawGroundShadowPass(const DrawSceneDesc& drawDesc) const
{
	// Without a start in the draw of this scene, make the shadows here
	if (!_groundShadowsStarted)
	{
		StartGroundShadows(drawDesc);
	}
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::GroundShadowPass);
	_workers->Finish();
	_groundShadowsStarted = false;
	_groundShadowCount = 0;
	_groundShadowsOnObjects = 0;
	_groundShadowTexels.clear();
	std::ranges::fill(_groundShadowBlocks, glm::vec2(0.0f));
	const auto& casters = _groundShadowCasters;
	const auto& underSea = _groundShadowUnderSea;
	std::vector<GroundShadow::Footprint> footprints;
	footprints.reserve(casters.size());
	_groundShadowTexels.reserve((casters.size() + underSea.size()) * GroundShadow::k_DataTexels);
	decltype(_keptGroundShadows) kept;
	for (size_t index = 0; index < casters.size(); ++index)
	{
		const auto& caster = casters[index];
		auto& made = _groundShadowMade[index];
		const auto& footprint = made.footprint;
		if (!footprint)
		{
			continue;
		}
		// The workers made the data of each shadow without a part that fills through its textures' alpha
		if (!made.dataMade)
		{
			const auto bodies = std::span(caster.bodies).first(caster.bodyCount);
			auto levels = made.levels;
			if (std::ranges::all_of(bodies, &GroundShadowBody::throughAlpha))
			{
				levels = ShadowTextureLevels(bodies, *footprint, caster.cast, caster.alpha);
			}
			else
			{
				levels = GroundShadow::Joined(
				    levels, ShadowTextureLevels(bodies, *footprint, caster.cast, GroundShadow::k_Opaque), caster.alpha);
			}
			WriteGroundShadowData(caster.standsAt, caster.cast, *footprint, levels, made.data);
		}
		const auto first = _groundShadowTexels.size();
		_groundShadowTexels.insert(_groundShadowTexels.end(), made.data.begin(), made.data.end());
		footprints.push_back(*footprint);
		++_groundShadowCount;
		if (caster.onObjects)
		{
			++_groundShadowsOnObjects;
		}
		if (caster.kept != entt::null)
		{
			kept[caster.kept] = {.texels =
			                         std::vector<glm::vec4>(_groundShadowTexels.begin() + static_cast<std::ptrdiff_t>(first),
			                                                _groundShadowTexels.end()),
			                     .footprint = *footprint};
		}
	}
	// A thing under the sea keeps the shadow that it had when it went under, as long as it stays in the physics
	for (const auto entity : underSea)
	{
		const auto found = _keptGroundShadows.find(entity);
		if (found == _keptGroundShadows.end())
		{
			continue;
		}
		_groundShadowTexels.insert(_groundShadowTexels.end(), found->second.texels.begin(), found->second.texels.end());
		footprints.push_back(found->second.footprint);
		++_groundShadowCount;
		kept.insert(*found);
	}
	_keptGroundShadows = std::move(kept);

	// Each land block's list of the shadows reaching it, after the shadows themselves
	if (drawDesc.frame->land.island != nullptr)
	{
		const auto& blocks = drawDesc.frame->land.island->GetBlocks();
		_groundShadowBlocks.assign(blocks.size(), glm::vec2(0.0f));
		if (_groundShadowCount > 0)
		{
			auto& places = _groundShadowBlockPlaces;
			places.resize(blocks.size());
			std::ranges::transform(blocks, places.begin(), [](const auto& block) { return block.GetMapPosition(); });
			GroundShadow::ShadowsOfBlocks(footprints, places, _groundShadowBlockFirsts, _groundShadowBlockShadows);
			for (size_t block = 0; block < blocks.size(); ++block)
			{
				const auto first = static_cast<float>(_groundShadowTexels.size());
				for (auto entry = _groundShadowBlockFirsts[block]; entry < _groundShadowBlockFirsts[block + 1]; ++entry)
				{
					_groundShadowTexels.emplace_back(static_cast<float>(_groundShadowBlockShadows[entry]), 0.0f, 0.0f, 0.0f);
				}
				_groundShadowBlocks[block] = {first, static_cast<float>(_groundShadowTexels.size()) - first};
			}
		}
	}

	// Handed over in a texture of whole rows, grown as needed
	const auto rows = std::max<uint32_t>(
	    1, static_cast<uint32_t>((_groundShadowTexels.size() + k_GroundShadowDataWidth - 1) / k_GroundShadowDataWidth));
	if (!_groundShadowData || _groundShadowData->GetResolution().y < rows)
	{
		auto capacity = std::max<uint32_t>(_groundShadowData ? _groundShadowData->GetResolution().y : 1U, 1U);
		while (capacity < rows)
		{
			capacity *= 2;
		}
		_groundShadowData = std::make_unique<Texture2D>("Ground Shadow Data");
		_groundShadowData->Create(k_GroundShadowDataWidth, static_cast<uint16_t>(capacity), 1, TextureFormat::RGBA32F,
		                          Wrapping::ClampEdge, Filter::Nearest, nullptr);
		_groundShadowData->SetTexelsGivenAgain();
	}
	// Only the rows that hold data go to the texture. The land and the objects read only the data of this frame.
	_groundShadowTexels.resize(static_cast<size_t>(rows) * k_GroundShadowDataWidth, glm::vec4(0.0f));
	_groundShadowData->UpdateLayerRegion(
	    0, glm::u16vec2(0, 0), glm::u16vec2(k_GroundShadowDataWidth, static_cast<uint16_t>(rows)), _groundShadowTexels.data(),
	    static_cast<uint32_t>(_groundShadowTexels.size() * sizeof(glm::vec4)));
}

void Renderer::SetGroundShadowUniforms(const ShaderProgram& program, bool receives) const
{
	const auto count = receives ? _groundShadowCount : 0U;
	const glm::vec4 info {static_cast<float>(receives ? _groundShadowsOnObjects : 0U), static_cast<float>(count), 0.0f, 0.0f};
	program.SetUniformValue("u_groundShadowInfo", &info);
	program.SetTextureSampler("s4_groundShadowData", 4, *_groundShadowData);
}

void Renderer::SetObjectGroundShadowUniforms(DrawEncoder& to, const ShaderProgram& program, bool receives) const
{
	const glm::vec4 info {static_cast<float>(receives ? _groundShadowsOnObjects : 0U), 0.0f, 0.0f, 0.0f};
	// By the handles the program's draws of meshes keep, as this is set for every primitive of them
	const auto& uniforms = MeshUniformsOf(program);
	const auto handle = [&uniforms](MeshUniform uniform) { return uniforms[static_cast<size_t>(uniform)]; };
	if (const auto uniform = handle(MeshUniform::GroundShadowInfo))
	{
		program.SetUniformValue(to, *uniform, &info);
	}
	if (const auto uniform = handle(MeshUniform::GroundShadowData))
	{
		program.SetTextureSampler(to, *uniform, 14, *_groundShadowData);
	}
}
