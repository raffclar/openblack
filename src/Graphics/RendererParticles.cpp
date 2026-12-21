/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The particle effects as the renderer draws them: gathered once a frame, ordered for each pass's camera, and drawn among
// the other things that blend. The sprites go to the GPU as one buffer of instances a pass, a draw for each run that
// shares a sheet; the ribbons as one buffer of corners the vertex shader moves to face the camera; the models and mists
// through the passes the rest of the world's use. Their light maps light the land's colours.

#define LOCATOR_IMPLEMENTATIONS 1

#include <cmath>
#include <cstring>

#include <algorithm>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <StackedBitmap.h>
#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/transform.hpp>
#include <spdlog/spdlog.h>

#include "3D/AllMeshes.h"
#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandLightTable.h"
#include "3D/Mists.h"
#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Creature/CreatureHandGlow.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/CreatureHandGlows.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mist.h"
#include "ECS/Registry.h"
#include "ECS/ScriptHighlightRules.h"
#include "ECS/Systems/BoatLaunchSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/IntroSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/ParticleSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/RewardSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "EngineConfig.h"
#include "Graphics/DrawnFrame.h"
#include "Graphics/FilmGlows.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/IndexBuffer.h"
#include "Graphics/InterfaceCreatures.h"
#include "Graphics/Mesh.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/ModelLight.h"
#include "Graphics/ObjectDrawWay.h"
#include "Graphics/QuadIndices.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/ShaderProgram.h"
#include "Graphics/Texture2D.h"
#include "Graphics/VertexBuffer.h"
#include "Graphics/ViewFrustum.h"
#include "Graphics/ZSort.h"
#include "Locator.h"
#include "Particles/ParticleBlast.h"
#include "Particles/ParticleCreators.h"
#include "Particles/ParticleMaths.h"
#include "Particles/SurfaceOfRevolution.h"
#include "Particles/VolumeGlow.h"
#include "Profiler.h"
#include "Renderer.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Video/FilmEffects.h"

using namespace openblack;
using namespace openblack::graphics;
using particles::draw::ItemKind;

namespace
{
/// The corners of each segment of a ribbon, as two triangles
constexpr QuadPattern k_SegmentIndices {0, 1, 2, 1, 3, 2};
constexpr uint32_t k_CornersPerSegment = 4;

/// What blends in the world: tested against depth but drawn on both sides, added to what is behind or blended over it,
/// writing depth when asked
uint64_t BlendState(render_modes::Mode mode)
{
	const auto& desc = render_modes::Desc(mode);
	uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_GREATER;
	state |= desc.blend == render_modes::Blend::Additive
	             ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE)
	             : BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	if (desc.zWrite)
	{
		state |= BGFX_STATE_WRITE_Z;
	}
	return state;
}

bgfx::VertexLayout ChainLayout()
{
	bgfx::VertexLayout layout;
	layout.begin()
	    .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
	    .add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true)
	    .end();
	return layout;
}

/// The points of the particle surfaces: a position, a texture point, a colour and a light
bgfx::VertexLayout SurfaceLayout()
{
	bgfx::VertexLayout layout;
	layout.begin()
	    .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
	    .add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true)
	    .end();
	return layout;
}

/// The corners of the pieces of a broken model: a position, a texture point, a shade and a colour
bgfx::VertexLayout FragmentLayout()
{
	bgfx::VertexLayout layout;
	layout.begin()
	    .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::TexCoord3, 2, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
	    .end();
	return layout;
}

/// The state of a fragment: blended over what is behind, and writing its depth
constexpr uint64_t k_FragmentState =
    BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_MSAA;

/// Where the hand is drawn this frame, which the miracle in it is drawn just after
std::optional<glm::vec3> HandPoint(const DrawnFrame& frame)
{
	if (frame.models == nullptr)
	{
		return std::nullopt;
	}
	const auto& context = *frame.models;
	const auto hand = context.instancedDrawDescs.find(RigidList(ecs::components::Hand::k_MeshId));
	if (hand == context.instancedDrawDescs.end() || hand->second.count == 0 ||
	    hand->second.offset >= context.instanceUniforms.size())
	{
		return std::nullopt;
	}
	return glm::vec3(context.instanceUniforms.at(hand->second.offset).model[3]);
}

/// A model turned about its own vertical to face the camera across the ground, its height stretched
glm::mat3 FacingCamera(glm::mat3 axes, const glm::vec3& position, const glm::vec3& eye, float heightStretch)
{
	glm::vec3 forward = axes[2];
	if (forward != glm::vec3(0.0f))
	{
		forward = glm::normalize(forward);
	}
	glm::vec2 toModel(position.x - eye.x, position.z - eye.z);
	if (toModel != glm::vec2(0.0f))
	{
		toModel = glm::normalize(toModel);
	}
	const float turn = std::atan2(toModel.y, toModel.x) - std::atan2(forward.z, forward.x);
	const float c = std::cos(turn);
	const float s = std::sin(turn);
	const glm::vec3 across = axes[0];
	axes[0] = (c * across) + (s * axes[2]);
	axes[2] = (c * axes[2]) - (s * across);
	axes[1] *= heightStretch;
	return axes;
}
} // namespace

void Renderer::CollectParticles(DrawnEffects& effects) const
{
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::ParticlesGather);
	effects.townBeliefCount = 0;
	auto& particleFrame = effects.particles;
	if (!Locator::particleSystem::has_value() || !Locator::time::has_value())
	{
		particleFrame.Clear();
		return;
	}
	// In the temple only its rooms' effects and the pool of drops, dust, smoke and motes are drawn
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	Locator::particleSystem::value().CollectDrawFrame(Locator::time::value().GetTurnFraction(), particleFrame, inTemple);
	if (inTemple)
	{
		if (Locator::liquidParticleSystem::has_value())
		{
			Locator::liquidParticleSystem::value().CollectDrawFrame(particleFrame);
		}
		return;
	}
	// What burns, among the other things that blend. The objects of the land's draw list draw their fires.
	if (Locator::fireSystem::has_value())
	{
		Locator::fireSystem::value().CollectDrawFrame(Locator::time::value().GetTurnFraction(), particleFrame);
	}
	// The puffs of smoke and dust. The land draws them after the reward chests and the piles of roots.
	if (Locator::explosionSystem::has_value())
	{
		const auto firstPuff = particleFrame.groups.size();
		Locator::explosionSystem::value().CollectDrawFrame(particleFrame);
		particles::draw::SetDrawer(particleFrame, firstPuff, {.drawer = particles::draw::Drawer::LandStep}, 0);
		particles::draw::SetStage(particleFrame, firstPuff, particles::draw::DrawStage::DustPuffs);
	}
	// The dust of a reward chest that fell, which the chest draws at its place in the land's draw list
	if (Locator::rewardSystem::has_value())
	{
		Locator::rewardSystem::value().CollectDrawFrame(particleFrame);
	}
	// The drops, the dust, the smoke and the motes. The game draws them after the hand and before the particle effects,
	// so they come first after the hand.
	if (Locator::liquidParticleSystem::has_value())
	{
		const auto firstLiquid = particleFrame.groups.size();
		Locator::liquidParticleSystem::value().CollectDrawFrame(particleFrame);
		particles::draw::SetDrawer(particleFrame, firstLiquid, {.drawer = particles::draw::Drawer::Liquids}, 0);
	}
	// The explorers' boat's wake. The land draws the boat after the light of the opening.
	if (Locator::boatLaunchSystem::has_value())
	{
		const auto firstWake = particleFrame.groups.size();
		Locator::boatLaunchSystem::value().CollectDrawFrame(particleFrame);
		particles::draw::SetDrawer(particleFrame, firstWake, {.drawer = particles::draw::Drawer::LandStep}, 0);
		particles::draw::SetStage(particleFrame, firstWake, particles::draw::DrawStage::Boat);
	}
	// Each effect takes its turn among the effects at an equal distance in the order of the things that draw it in the
	// game's frame. The objects of the land's draw list draw in the order of the list.
	if (Locator::objectDrawListSystem::has_value())
	{
		particles::draw::PlaceListedObjects(particleFrame, Locator::objectDrawListSystem::value().GetList());
	}
	particles::draw::OrderByDrawer(particleFrame);
	CollectTownBeliefParticles(effects);
}

void Renderer::CollectTownBeliefParticles(DrawnEffects& effects) const
{
	if (!Locator::townSystem::has_value() || !Locator::entitiesRegistry::has_value())
	{
		return;
	}
	const auto& towns = Locator::townSystem::value();
	const auto& particles = Locator::particleSystem::value();
	const float turnFraction = Locator::time::value().GetTurnFraction();
	// Each village centre's symbols of belief go in a frame of their own. The frames keep their room from frame to frame.
	// The effects that draw only symbols go into one layout for all the centres.
	effects.townBeliefSymbols.Clear();
	// The centres with an effect first, in the order of the registry. Then the worker threads share the walks of the
	// effects, and the centres take them in the same order.
	auto& centres = effects.townBeliefCentres;
	auto& ids = effects.townBeliefEffects;
	centres.clear();
	ids.clear();
	Locator::entitiesRegistry::value().Each<const ecs::components::Abode>(
	    [&](entt::entity entity, const ecs::components::Abode& abode) {
		    if (abode.type != AbodeNumber::TownCentre)
		    {
			    return;
		    }
		    if (const auto effect = towns.BeliefSymbolsOf(entity); effect.has_value())
		    {
			    centres.push_back(entity);
			    ids.push_back(*effect);
		    }
	    });
	particles.WalkAhead(ids, turnFraction);
	for (size_t i = 0; i < centres.size(); ++i)
	{
		const auto entity = centres[i];
		if (effects.townBeliefCount == effects.townBeliefs.size())
		{
			effects.townBeliefs.emplace_back();
		}
		auto& entry = effects.townBeliefs[effects.townBeliefCount];
		entry.symbolRun = particles.CollectEffectSymbols(ids[i], turnFraction, effects.townBeliefSymbols, entry.frame);
		if (entry.symbolRun.has_value())
		{
			if (!effects.townBeliefSymbols.Draws(*entry.symbolRun))
			{
				continue;
			}
			entry.centre = entity;
			entry.spriteBox = effects.townBeliefSymbols.Run(*entry.symbolRun).spriteBox;
			++effects.townBeliefCount;
			continue;
		}
		if (entry.frame.Empty())
		{
			continue;
		}
		entry.centre = entity;
		entry.spriteBox = particles::draw::SpriteBox(entry.frame);
		++effects.townBeliefCount;
		// The light maps and shadows of the symbols stamp the land with those of the other effects
		effects.particles.lightStamps.insert(effects.particles.lightStamps.end(), entry.frame.lightStamps.begin(),
		                                     entry.frame.lightStamps.end());
	}
	// The sprites of each laid centre, also of a centre that no view sees. Thus the draw only reads the layout.
	for (const auto& entry : effects.TownBeliefs())
	{
		if (entry.symbolRun.has_value())
		{
			effects.townBeliefSymbols.MakeSprites(*entry.symbolRun);
		}
	}
}

const Texture2D* Renderer::ParticleLightMap(entt::id_type bitmap, int frame) const
{
	const uint64_t key = (static_cast<uint64_t>(bitmap) << 8u) | static_cast<uint64_t>(frame & 0xFF);
	if (const auto found = _particleLightMaps.find(key); found != _particleLightMaps.end())
	{
		return found->second.get();
	}
	const auto texels = ParticleLightMapTexels(bitmap, frame);
	if (texels.empty())
	{
		return nullptr;
	}
	const auto& stacked = *Locator::resources::value().GetParticleBitmaps().Handle(bitmap);
	// A shadow map's one byte a texel is spread over red, green and blue
	std::vector<uint8_t> rgb;
	if (stacked.channels == 1)
	{
		rgb.reserve(texels.size() * 3);
		for (const auto texel : texels)
		{
			rgb.insert(rgb.end(), {texel, texel, texel});
		}
	}
	const std::span<const uint8_t> image = stacked.channels == 1 ? std::span<const uint8_t>(rgb) : texels;
	auto texture = std::make_unique<Texture2D>("ParticleLightMap");
	const auto side = static_cast<uint16_t>(stacked.pitch);
	texture->CreateWithinFrame(side, side, 1, TextureFormat::RGB8, Wrapping::ClampEdge, Filter::Nearest,
	                           bgfx::copy(image.data(), static_cast<uint32_t>(image.size())));
	// The map is small: the texture keeps its texels and gives them again after a restore of the graphics device
	texture->SetTexelSource([kept = std::vector<uint8_t>(image.begin(), image.end())](const auto&) { return kept; });
	return _particleLightMaps.emplace(key, std::move(texture)).first->second.get();
}

std::span<const uint8_t> Renderer::ParticleLightMapTexels(entt::id_type bitmap, int frame) const
{
	auto& bitmaps = Locator::resources::value().GetParticleBitmaps();
	if (!bitmaps.Contains(bitmap))
	{
		return {};
	}
	const auto& stacked = *bitmaps.Handle(bitmap);
	if (stacked.channels != 3 && stacked.channels != 1)
	{
		return {};
	}
	return stacked.Frame(frame);
}

void Renderer::DrawParticleMist(const DrawSceneDesc& desc, const particles::draw::MistDraw& mist, uint32_t depth) const
{
	using ecs::components::Mist;
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& textures = Locator::resources::value().GetTextures();
	if (!meshes.Contains(Mist::k_MeshId) || !textures.Contains(Mist::k_TextureId) ||
	    !textures.Contains(Mist::k_AlphaTextureId) || desc.frame->land.island == nullptr)
	{
		return;
	}
	// The atom's colour in the land's light at full luminosity
	uint32_t colour = mist.argb;
	if (_landLightTable)
	{
		const auto texel = _landLightTable->GetTexels().back();
		const std::array<uint32_t, 3> light {texel & 0xFFu, (texel >> 8u) & 0xFFu, (texel >> 16u) & 0xFFu};
		const auto channel = [&colour](uint32_t shift, uint32_t by) {
			return ((((colour >> shift) & 0xFFu) * by) >> 8u) << shift;
		};
		colour = channel(24, 0xFF) | channel(16, light[0]) | channel(8, light[1]) | channel(0, light[2]);
	}
	const auto alpha = static_cast<float>(colour >> 24u);
	if (alpha <= 0.0f)
	{
		return;
	}
	const auto mesh = meshes.Handle(Mist::k_MeshId);
	const auto* program = _shaderManager->GetShader("Mist");
	const auto& camera = *desc.camera;
	const auto origin = camera.GetOrigin();
	// It faces the camera and shrinks edge on, lit from straight above as the clouds are
	const glm::mat3 facing {camera.GetRight(), -camera.GetForward(), camera.GetUp()};
	glm::vec3 scale {mist.size};
	scale.y = scale.z = mists::EdgeOnSize(mist.size, mist.shape, mist.position - origin);
	const auto model = glm::translate(mist.position) * glm::mat4(facing) * glm::scale(scale);
	// z: the light added after the texture, as one whole number red x 65536 + green x 256 + blue
	const glm::vec4 u_mist {mists::FrameOffset(mists::Frame(mist.counter), true), static_cast<float>(mist.specularRgb), 0.0f};
	const glm::vec4 u_mistColour {static_cast<float>((colour >> 16u) & 0xFFu) / 255.0f,
	                              static_cast<float>((colour >> 8u) & 0xFFu) / 255.0f,
	                              static_cast<float>(colour & 0xFFu) / 255.0f, alpha / 255.0f};
	const glm::vec4 skyLight {0.0f, 500000.0f, 0.0f, 210.0f};
	const glm::vec4 u_landLight {0.0f, 1.0f, 0.0f, 0.0f};
	const glm::vec4 noHaze {0.0f};
	const auto texture = textures.Handle(Mist::k_TextureId);
	const auto alphaTexture = textures.Handle(Mist::k_AlphaTextureId);
	const auto viewId = static_cast<bgfx::ViewId>(TranslucentView(desc.viewId));
	const bool reflection = IsMirrorScene(desc.viewId);
	for (const auto& subMesh : mesh->GetSubMeshes())
	{
		for (const auto& primitive : subMesh->GetPrimitives())
		{
			bgfx::setTransform(glm::value_ptr(model));
			program->SetTextureSampler("s_diffuse", 0, *texture);
			program->SetTextureSampler("s_alpha", 1, *alphaTexture);
			program->SetTextureSampler("s_landLuminosity", 6, GetLandLuminosity());
			program->SetTextureSampler("s_landLight", 7, GetLandLightTexture());
			program->SetTextureSampler("s_landColour", 8, GetLandColour());
			program->SetUniformValue("u_landLight", &u_landLight);
			program->SetUniformValue("u_haze", &noHaze);
			program->SetUniformValue("u_hazeColour", &_haze[1]);
			program->SetUniformValue("u_modelLight", &skyLight);
			program->SetUniformValue("u_mist", &u_mist);
			program->SetUniformValue("u_mistColour", &u_mistColour);
			if (subMesh->GetMesh().IsIndexed())
			{
				subMesh->GetMesh().GetIndexBuffer().Bind(primitive.indicesCount, primitive.indicesOffset);
			}
			subMesh->GetMesh().GetVertexBuffer().Bind();
			// The material of the mesh tells if the back faces show: the dome shows only its outside. L3D meshes face
			// clockwise; the mirrored reflection sees them from the other side.
			const uint64_t cull = primitive.twoSided ? 0 : (reflection ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_MSAA |
			               cull);
			program->Submit(viewId, depth);
		}
	}
}

void Renderer::DrawParticleMesh(const DrawSceneDesc& desc, const particles::draw::MeshDraw& draw, uint32_t depth,
                                const view_frustum::Frustum* seenBy) const
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(draw.mesh))
	{
		return;
	}
	const auto& creator = static_cast<const particles::MeshCreator&>(*draw.creator);
	// The game draws a model that the plane does not cut through the draw at once, whose far cull stops the draw of a
	// model further than 300 of its radii from the camera. A model that never clips has no far cull. The warm-up draws
	// every model. The player's "maximum detail" option removes the far cull.
	const auto& box = meshes.Handle(draw.mesh)->GetBoundingBox();
	if (!_warmingUp && !creator.neverClip && !draw.cutBelow.has_value() &&
	    object_draw::FarCulled(mesh_detail::HalfDiagonal(box.Size()), draw.scale, draw.position, desc.camera->GetOrigin(),
	                           Locator::config::value().maximumDetail))
	{
		return;
	}
	const bool reflection = IsMirrorScene(desc.viewId);
	const auto axes = creator.faceCamera
	                      ? FacingCamera(draw.axes, draw.position, desc.camera->GetOrigin(), creator.heightStretch)
	                      : draw.axes;
	glm::mat4 model(axes);
	model[3] = glm::vec4(draw.position, 1.0f);
	// A model out of the view of the pass puts no pixel on the screen, so the pass does not draw it. The bones of a
	// model can move its parts out of its box, thus the pass draws a model with bones.
	const auto mesh = meshes.Handle(draw.mesh);
	if (seenBy != nullptr && !_warmingUp && !mesh->IsBoned() && !view_frustum::SeesBox(*seenBy, model, box.minima, box.maxima))
	{
		return;
	}
	// A model of several bones has each placed by its own rest matrix, in the particle's frame
	std::vector<glm::mat4> bones;
	if (mesh->IsBoned() && !mesh->GetBoneMatrices().empty())
	{
		bones.reserve(mesh->GetBoneMatrices().size());
		std::ranges::transform(mesh->GetBoneMatrices(), std::back_inserter(bones),
		                       [&model](const glm::mat4& bone) { return model * bone; });
	}

	L3DMeshSubmitDesc submitDesc = {};
	submitDesc.viewId = TranslucentView(desc.viewId);
	submitDesc.program = _shaderManager->GetShader("Object");
	submitDesc.modelMatrices = bones.empty() ? &model : bones.data();
	submitDesc.matrixCount = bones.empty() ? 1 : static_cast<uint8_t>(std::min<size_t>(bones.size(), UINT8_MAX));
	submitDesc.sortDepth = depth;
	submitDesc.uvOffset = draw.uvOffset;
	submitDesc.mirrored = reflection;
	submitDesc.cutBelow = draw.cutBelow;
	if (creator.changeMaterial)
	{
		// The creator's materials in place of the model's own
		const auto mode = creator.additiveMaterial
		                      ? (creator.writeDepthMaterial ? render_modes::Mode::AlphaTexturedAlphaAdditive
		                                                    : render_modes::Mode::AlphaTexturedAlphaAdditiveNz)
		                      : (creator.writeDepthMaterial ? render_modes::Mode::AlphaTexturedAlpha
		                                                    : render_modes::Mode::AlphaTexturedAlphaNz);
		submitDesc.state = BlendState(mode) | BGFX_STATE_WRITE_A | BGFX_STATE_MSAA;
		if (!creator.doubleSided)
		{
			// L3D meshes face clockwise; the mirrored reflection sees them from the other side
			submitDesc.state |= reflection ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW;
		}
	}
	else
	{
		submitDesc.state =
		    BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_MSAA;
		submitDesc.useMaterialBlending = true;
		submitDesc.useMaterialCulling = true;
	}
	// A model that faces the camera can beat with the scrolls' highlights
	auto alpha = draw.colour.a;
	// The land's light of a model in the land's colour multiplies its alpha in whole steps, before the beat
	if (creator.landscapeColour)
	{
		const auto byte = static_cast<uint8_t>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
		alpha = static_cast<float>(creator.LandLitAlpha(byte)) / 255.0f;
	}
	if (const auto& share = desc.frame->effects.highlightPulseShare;
	    creator.faceCamera && creator.scriptHighlightPulse && share.has_value())
	{
		const auto byte = static_cast<uint8_t>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
		alpha = static_cast<float>(creator.PulsedAlpha(byte, *share)) / 255.0f;
	}
	// Those drawn in their atom's alpha, added to what is behind or kept out of the lights take their atom's colour
	// unlit; the others are lit
	submitDesc.tint =
	    glm::vec4(glm::vec3(draw.colour), creator.DrawnUnlit() ? std::max(creator.UnlitAlpha(alpha), 1.0f / 255.0f) : 0.0f);
	// Only a model in the land's colour takes the land's light, the land's colour and the haze where it is. Its atom's
	// colour then multiplies the land's light in whole steps, and an unlit one is not shaded by the sun (a w below 0).
	submitDesc.landLightAndHaze = creator.landscapeColour;
	if (creator.landscapeColour)
	{
		submitDesc.unlit = creator.DrawnUnlit();
		submitDesc.tint.w = creator.DrawnUnlit() ? -submitDesc.tint.w : -1.0f;
	}
	// The atom's specular colour is added after the texture
	submitDesc.lightAdd = draw.specular;
	DrawMesh(*mesh, submitDesc, std::numeric_limits<uint8_t>::max());
}

void Renderer::DrawParticleFragment(const DrawSceneDesc& desc, const particles::draw::FragmentDraw& fragment,
                                    uint32_t depth) const
{
	const auto& shape = *fragment.shape;
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& textures = Locator::resources::value().GetTextures();
	if (!meshes.Contains(shape.mesh) || shape.positions.empty())
	{
		return;
	}
	const auto mesh = meshes.Handle(shape.mesh);
	struct Vertex
	{
		glm::vec3 position;
		glm::vec2 uv;
		/// x: the model light's factor at the corner, of 256
		glm::vec2 shade;
		uint32_t colour;
	};
	const auto layout = FragmentLayout();
	const auto alpha = static_cast<uint32_t>(std::clamp(fragment.alpha, 0.0f, 1.0f) * 255.0f);
	const uint32_t colour = (alpha << 24u) | (static_cast<uint32_t>(fragment.rgb[2]) << 16u) |
	                        (static_cast<uint32_t>(fragment.rgb[1]) << 8u) | fragment.rgb[0];
	// The model light shades each corner by its normal, as the model has it, against the light's way in the piece's
	// own frame: from the piece's middle, as the game takes it
	const auto light = desc.frame->modelLight;
	const auto localLight =
	    model_light::LocalDirection(glm::vec3(light), fragment.axes[0], fragment.axes[1], fragment.axes[2], fragment.position);
	const auto* program = _shaderManager->GetShader("Fragment");
	const glm::vec4 origin {fragment.position, 0.0f};
	const auto viewId = static_cast<bgfx::ViewId>(TranslucentView(desc.viewId));
	// A draw for each of its skins, its triangles placed by its atom
	const size_t triangles = shape.skins.size();
	std::vector<bool> drawn(triangles, false);
	for (size_t first = 0; first < triangles; ++first)
	{
		if (drawn[first])
		{
			continue;
		}
		const auto skin = shape.skins[first];
		std::vector<Vertex> vertices;
		for (size_t t = first; t < triangles; ++t)
		{
			if (drawn[t] || shape.skins[t] != skin)
			{
				continue;
			}
			drawn[t] = true;
			for (size_t c = 0; c < 3; ++c)
			{
				const size_t corner = t * 3 + c;
				const auto normal = corner < shape.normals.size() ? shape.normals[corner] : glm::vec3(0.0f);
				vertices.push_back({.position = fragment.position + fragment.axes * shape.positions[corner],
				                    .uv = shape.uvs[corner],
				                    .shade = {model_light::Factor(normal, localLight, light.w), 0.0f},
				                    .colour = colour});
			}
		}
		const Texture2D* texture = nullptr;
		if (const auto found = mesh->GetSkins().find(skin); found != mesh->GetSkins().end())
		{
			texture = found->second.get();
		}
		else if (const auto* shared = textures.Find(skin))
		{
			texture = shared;
		}
		const auto count = static_cast<uint32_t>(vertices.size());
		if (texture == nullptr || count == 0 || bgfx::getAvailTransientVertexBuffer(count, layout) < count)
		{
			continue;
		}
		bgfx::TransientVertexBuffer buffer;
		bgfx::allocTransientVertexBuffer(&buffer, count, layout);
		std::memcpy(buffer.data, vertices.data(), count * sizeof(Vertex));
		program->SetTextureSampler("s_diffuse", 0, *texture);
		program->SetTextureSampler("s_landLuminosity", 6, GetLandLuminosity());
		program->SetTextureSampler("s_landLight", 7, GetLandLightTexture());
		program->SetTextureSampler("s_landColour", 8, GetLandColour());
		program->SetUniformValue("u_fragmentOrigin", &origin);
		bgfx::setVertexBuffer(0, &buffer);
		// Drawn from both sides, as a broken piece shows its inside
		bgfx::setState(k_FragmentState);
		program->Submit(viewId, depth);
	}
}

const VolumeGlowShell* Renderer::GlowShellOf(entt::id_type meshId, uint32_t subMeshIndex) const
{
	const uint64_t key = (static_cast<uint64_t>(meshId) << 8u) | static_cast<uint64_t>(subMeshIndex & 0xFFu);
	if (const auto found = _glowShells.find(key); found != _glowShells.end())
	{
		return found->second.get();
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	std::unique_ptr<VolumeGlowShell> shell;
	if (meshes.Contains(meshId))
	{
		const auto mesh = meshes.Handle(meshId);
		const auto& subMeshes = mesh->GetSubMeshes();
		if (subMeshIndex < subMeshes.size())
		{
			// A part moved by bones keeps no corners of its own, and has no shell
			const auto& surface = subMeshes[subMeshIndex]->GetSurface();
			const auto triangles = particles::volume_glow::ShellTriangles(surface.indices);
			if (!triangles.empty() && !surface.positions.empty())
			{
				const auto vertices = VolumeGlowShell::Vertices(surface.positions, surface.normals);
				shell = std::make_unique<VolumeGlowShell>(vertices, triangles);
			}
		}
	}
	return _glowShells.emplace(key, std::move(shell)).first->second.get();
}

void Renderer::NameShellMeshes(particles::draw::Frame& frame, const ecs::Registry& registry)
{
	for (auto& shell : frame.shells)
	{
		const auto* mesh = registry.TryGet<const ecs::components::Mesh>(shell.object);
		shell.mesh = mesh != nullptr ? std::optional(mesh->id) : std::nullopt;
		shell.meshCopied = true;
	}
}

void Renderer::CollectShellMeshes(DrawnEffects& effects, const ecs::Registry& registry)
{
	NameShellMeshes(effects.particles, registry);
	for (auto& belief : std::span(effects.townBeliefs).first(effects.townBeliefCount))
	{
		NameShellMeshes(belief.frame, registry);
	}
	for (auto& [magic, frame] : effects.hintEffects)
	{
		NameShellMeshes(frame, registry);
	}
}

void Renderer::DrawParticleShell(const DrawSceneDesc& desc, const particles::draw::ShellDraw& shell, uint32_t depth) const
{
	if (desc.frame == nullptr || desc.frame->models == nullptr)
	{
		return;
	}
	// The fill copied the mesh of the object of each shell of its frames. The draw makes no frame of its own.
	const auto meshId = shell.meshCopied ? shell.mesh : std::nullopt;
	if (!shell.meshCopied)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "The draw has a glow shell with no copy of its mesh");
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& textures = Locator::resources::value().GetTextures();
	if (!meshId.has_value() || !meshes.Contains(*meshId) || !textures.Contains(shell.texture))
	{
		return;
	}
	// The object as it is drawn this frame: none while it isn't
	const auto& drawn = desc.frame->models->drawnObjects;
	const auto placed = std::ranges::find_if(
	    drawn, [&shell](const auto& thing) { return thing.entity == shell.object && !thing.mesh.has_value(); });
	if (placed == drawn.end())
	{
		return;
	}
	SubmitGlowShell(static_cast<bgfx::ViewId>(TranslucentView(desc.viewId)), *meshId, placed->model, shell,
	                desc.camera->GetProjectionMatrix(), IsMirrorScene(desc.viewId), depth);
}

void Renderer::SubmitGlowShell(uint16_t viewId, entt::id_type meshId, const glm::mat4& model,
                               const particles::draw::ShellDraw& shell, const glm::mat4& projection, bool reflection,
                               uint32_t depth) const
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& textures = Locator::resources::value().GetTextures();
	if (!meshes.Contains(meshId) || !textures.Contains(shell.texture))
	{
		return;
	}
	const auto mesh = meshes.Handle(meshId);
	// The band reaches out by the model's half diagonal, scaled
	const float reach = glm::length(mesh->GetBoundingBox().Size()) * 0.5f * shell.zoom;
	const auto texture = textures.Handle(shell.texture);
	const auto alpha = textures.Contains(shell.alphaTexture) ? textures.Handle(shell.alphaTexture) : texture;
	const glm::vec4 colour {static_cast<float>((shell.argb >> 16u) & 0xFFu), static_cast<float>((shell.argb >> 8u) & 0xFFu),
	                        static_cast<float>(shell.argb & 0xFFu), static_cast<float>(shell.argb >> 24u)};
	const glm::vec4 look {shell.uvOffset, shell.textureFraction};
	const glm::vec4 specular {static_cast<float>((shell.specularRgb >> 16u) & 0xFFu),
	                          static_cast<float>((shell.specularRgb >> 8u) & 0xFFu),
	                          static_cast<float>(shell.specularRgb & 0xFFu), 0.0f};
	const auto* program = _shaderManager->GetShader("VolumeGlow");
	// How much the projection widens the camera's frame across and up, which weighs how side on the shell is seen
	const auto& subMeshes = mesh->GetSubMeshes();
	for (uint32_t i = 0; i < subMeshes.size(); ++i)
	{
		// Only the nearest detail's parts in their first state glow
		const auto flags = subMeshes[i]->GetFlags();
		if ((flags.lodMask & 1u) == 0 || flags.status != 0)
		{
			continue;
		}
		const auto* band = GlowShellOf(meshId, i);
		if (band == nullptr || band->indexCount == 0)
		{
			continue;
		}
		const glm::vec4 shape {reach, flags.hasBones != 0 ? 1.0f : 0.0f, projection[0][0], projection[1][1]};
		program->SetUniformValue("u_glowShape", &shape);
		program->SetUniformValue("u_glowColour", &colour);
		program->SetUniformValue("u_glowTexture", &look);
		program->SetUniformValue("u_glowSpecular", &specular);
		program->SetTextureSampler("s_diffuse", 0, *texture);
		program->SetTextureSampler("s_alpha", 1, *alpha);
		bgfx::setTransform(glm::value_ptr(model));
		band->vertices->Bind();
		band->triangles->Bind(band->indexCount);
		// Added to what is behind without writing depth; each band is seen from its front only, as the model is
		bgfx::setState(BlendState(render_modes::Mode::AlphaTexturedAlphaAdditiveNz) | BGFX_STATE_MSAA |
		               (reflection ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW));
		program->Submit(viewId, depth);
	}
}

float Renderer::GlowShellHalfDiagonal() const
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto meshId = resources::HashIdentifier(MeshId::Creed);
	if (!meshes.Contains(meshId))
	{
		return 0.0f;
	}
	return mesh_detail::HalfDiagonal(meshes.Handle(meshId)->GetBoundingBox().Size());
}

void Renderer::DrawCreatureHandGlows(uint16_t viewId, const ecs::components::CreatureHandGlows& glows,
                                     const glm::mat4& projection, bool reflection, const glm::vec3& cameraOrigin) const
{
	const float halfDiagonal = GlowShellHalfDiagonal();
	const bool maximumDetail = Locator::config::value().maximumDetail;
	// The game puts each glow into the sort at the place of its own matrix, in the order of the places
	for (const auto& placed : glows.placed)
	{
		if (!placed.has_value())
		{
			continue;
		}
		const auto depth =
		    object_draw::GlowShellDepth(halfDiagonal, placed->size, glm::vec3(placed->model[3]), cameraOrigin, maximumDetail);
		if (!depth.has_value())
		{
			continue;
		}
		SubmitGlowShell(viewId, resources::HashIdentifier(MeshId::Creed), placed->model, film_glows::ShellOf(*placed),
		                projection, reflection, *depth);
	}
}

void Renderer::DrawCreedGlows(uint16_t viewId, const ecs::systems::RenderContext& context, const glm::mat4& projection,
                              bool reflection, const glm::vec3& cameraOrigin) const
{
	// Each glow is the shell over the creed model, in white, with its texture, as the glow of a creature's creed power
	const auto name = std::string("raw/") + std::string(particles::volume_glow::k_Textures.at(creature_hand_glow::k_Texture));
	const auto texture = entt::hashed_string(name.c_str()).value();
	const auto alpha = entt::hashed_string((name + "a").c_str()).value();
	const float halfDiagonal = GlowShellHalfDiagonal();
	const bool maximumDetail = Locator::config::value().maximumDetail;
	for (const auto& glow : context.creedGlowDraws)
	{
		// The far cull cuts a glow that is further than 300 of its radii from the camera
		const auto depth = object_draw::GlowShellDepth(halfDiagonal, glow.size, glow.position, cameraOrigin, maximumDetail);
		if (!depth.has_value())
		{
			continue;
		}
		const particles::draw::ShellDraw shell {
		    .object = entt::null,
		    .zoom = glow.zoom,
		    .argb = creature_hand_glow::k_Argb,
		    .texture = texture,
		    .alphaTexture = alpha,
		    .uvOffset = glow.slide,
		    .textureFraction = creature_hand_glow::k_TextureFraction,
		};
		SubmitGlowShell(viewId, resources::HashIdentifier(MeshId::Creed), glow.model, shell, projection, reflection, *depth);
	}
}

void Renderer::DrawFilmEffects(const interface_creatures::FilmCreature& film) const
{
	const auto viewId = static_cast<bgfx::ViewId>(RenderPass::FilmCreature);
	const auto toWorld = glm::inverse(film.view);
	const glm::vec2 projectionScale {film.projection[0][0], film.projection[1][1]};
	const auto worldAt = [&](glm::ivec2 pixel, float depth) {
		return glm::vec3(toWorld * glm::vec4(film_effects::CameraPoint(pixel, depth, projectionScale), 1.0f));
	};
	const auto& textures = Locator::resources::value().GetTextures();

	// The motes and the other puffs and the glows of the copy, which the fill collected, and the stars, sorted by how far
	// they are from the film's camera
	auto& frame = _filmParticleFrame;
	if (!film.stars.empty())
	{
		static constexpr auto k_Smoke = entt::hashed_string("raw/smoke");
		static constexpr auto k_SmokeAlpha = entt::hashed_string("raw/smokea");
		// Blended over what is behind, writing no depth
		const auto material = frame.MaterialIndex({.texture = k_Smoke.value(),
		                                           .alphaTexture = k_SmokeAlpha.value(),
		                                           .mode = render_modes::Mode::AlphaTexturedAlphaNz});
		for (const auto& star : film.stars)
		{
			const auto position = worldAt(star.pixel, star.depth);
			const auto firstItem = static_cast<uint32_t>(frame.items.size());
			frame.items.push_back(
			    {.kind = ItemKind::Sprite, .index = static_cast<uint32_t>(frame.sprites.size()), .sortPoint = position});
			const glm::vec4 colour {static_cast<float>((star.argb >> 16u) & 0xFFu),
			                        static_cast<float>((star.argb >> 8u) & 0xFFu), static_cast<float>(star.argb & 0xFFu),
			                        static_cast<float>(star.argb >> 24u)};
			frame.AddSprite({.positionHalfWidth = glm::vec4(position, star.halfSize),
			                 .shape = glm::vec4(star.halfSize, star.roll, 0.0f, 0.0f),
			                 .uv = film_effects::SheetCell(star.frame),
			                 .colour = colour / 255.0f,
			                 .flags = glm::vec4(0.0f)},
			                material);
			frame.groups.push_back(
			    {.path = particles::draw::DrawPath::Sorted, .origin = position, .firstItem = firstItem, .itemCount = 1});
		}
	}
	if (!frame.items.empty())
	{
		particles::draw::Order(frame, glm::vec3(toWorld[3]), std::nullopt, _filmParticleCommands, _filmSpriteOrder);
		constexpr auto k_Stride = static_cast<uint16_t>(sizeof(particles::sprites::SpriteInstance));
		const auto count = static_cast<uint32_t>(_filmSpriteOrder.size());
		if (count > 0 && bgfx::getAvailInstanceDataBuffer(count, k_Stride) >= count)
		{
			bgfx::InstanceDataBuffer instances {};
			bgfx::allocInstanceDataBuffer(&instances, count, k_Stride);
			auto* out = reinterpret_cast<particles::sprites::SpriteInstance*>(instances.data);
			for (const auto index : _filmSpriteOrder)
			{
				*out++ = frame.sprites[index];
			}
			const auto* program = _shaderManager->GetShader("ParticleInstanced");
			for (const auto& command : _filmParticleCommands)
			{
				// A glow of the copy takes its place in the sort
				if (command.kind == ItemKind::Shell)
				{
					if (command.first < _filmGlowModels.size() && _filmGlowModels[command.first].has_value())
					{
						SubmitGlowShell(viewId, resources::HashIdentifier(MeshId::Creed), *_filmGlowModels[command.first],
						                frame.shells[command.first], film.projection, false, 0);
					}
					continue;
				}
				const auto& material = frame.materials[command.material];
				if (command.kind != ItemKind::Sprite || !textures.Contains(material.texture))
				{
					continue;
				}
				const auto texture = textures.Handle(material.texture);
				const auto alpha = textures.Contains(material.alphaTexture) ? textures.Handle(material.alphaTexture) : texture;
				program->SetTextureSampler("s_diffuse", 0, *texture);
				program->SetTextureSampler("s_alpha", 1, *alpha);
				program->SetTextureSampler("s_landLuminosity", 6, GetLandLuminosity());
				program->SetTextureSampler("s_landLight", 7, GetLandLightTexture());
				bgfx::setState(BlendState(material.mode));
				_plane->GetVertexBuffer().Bind();
				bgfx::setInstanceDataBuffer(&instances, command.first, command.count);
				program->Submit(viewId, 0);
			}
		}
	}

	// The fans of the burst of light, added over everything, in the atmosphere texture
	static constexpr auto k_Atmos = entt::hashed_string("raw/ATMOS");
	static constexpr auto k_AtmosAlpha = entt::hashed_string("raw/ATMOSA");
	if (film.fans.empty() || !textures.Contains(k_Atmos.value()) || !textures.Contains(k_AtmosAlpha.value()))
	{
		return;
	}
	struct Vertex
	{
		glm::vec3 position;
		glm::vec2 uv;
		uint32_t abgr;
	};
	static const auto k_Layout = [] {
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		    .end();
		return layout;
	}();
	const auto triangles = film_effects::FanTriangles();
	constexpr auto k_Corners = static_cast<uint32_t>(film_effects::k_FanCorners);
	constexpr auto k_Indices = static_cast<uint32_t>(film_effects::k_FanIndices);
	const auto* program = _shaderManager->GetShader("WorldTextured");
	for (const auto& fan : film.fans)
	{
		if (bgfx::getAvailTransientVertexBuffer(k_Corners, k_Layout) < k_Corners ||
		    bgfx::getAvailTransientIndexBuffer(k_Indices) < k_Indices)
		{
			return;
		}
		bgfx::TransientVertexBuffer vertexBuffer;
		bgfx::TransientIndexBuffer indexBuffer;
		bgfx::allocTransientVertexBuffer(&vertexBuffer, k_Corners, k_Layout);
		bgfx::allocTransientIndexBuffer(&indexBuffer, k_Indices);
		const auto vertices = std::span(reinterpret_cast<Vertex*>(vertexBuffer.data), k_Corners);
		for (size_t i = 0; i < fan.size(); ++i)
		{
			const auto& corner = fan.at(i);
			const auto argb = corner.argb;
			const auto abgr = (argb & 0xFF00FF00u) | ((argb & 0xFFu) << 16u) | ((argb >> 16u) & 0xFFu);
			vertices[i] = {worldAt(corner.pixel, film.fanDepth), corner.uv, abgr};
		}
		std::memcpy(indexBuffer.data, triangles.data(), sizeof(triangles));
		program->SetTextureSampler("s_diffuse", 0, *textures.Handle(k_Atmos.value()));
		program->SetTextureSampler("s_alpha", 1, *textures.Handle(k_AtmosAlpha.value()));
		bgfx::setVertexBuffer(0, &vertexBuffer);
		bgfx::setIndexBuffer(&indexBuffer);
		// Added to what is behind, tested against the depth but not writing it, seen from both sides
		bgfx::setState(BlendState(render_modes::Mode::AlphaTexturedAlphaAdditiveNz) | BGFX_STATE_MSAA);
		program->Submit(viewId, 0);
	}
}

void Renderer::DrawParticles(const DrawSceneDesc& desc, particles::draw::DrawStage stage) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Particles);
	const bool reflection = IsMirrorScene(desc.viewId);
	if (desc.viewId != RenderPass::Main && !reflection)
	{
		return;
	}
	const bool afterHand = stage == particles::draw::DrawStage::AfterHand;
	if (_warmingUp && afterHand)
	{
		WarmUpParticles(desc);
	}
	const auto& particleFrame = desc.frame->effects.particles;
	if (particleFrame.items.empty())
	{
		return;
	}
	auto section = Locator::profiler::value().BeginScoped(reflection ? Profiler::Stage::ReflectionDrawParticles
	                                                                 : Profiler::Stage::MainPassDrawParticles);
	const auto origin = desc.camera->GetOrigin();
	particles::draw::Order(particleFrame, origin, reflection ? std::nullopt : HandPoint(*desc.frame), _particleCommands,
	                       _particleSpriteOrder, _particleOrderLists, stage);
	// A vortex's swirl is drawn before the land, after the sea in the sky's pass, which keeps its order. Its sprites
	// follow the others' in the one buffer of instances.
	_particleBeforeLandCommands.clear();
	if (!reflection && afterHand)
	{
		particles::draw::OrderBeforeLand(particleFrame, _particleBeforeLandCommands, _particleBeforeLandSprites);
		const auto offset = static_cast<uint32_t>(_particleSpriteOrder.size());
		for (auto& command : _particleBeforeLandCommands)
		{
			if (command.kind == particles::draw::ItemKind::Sprite)
			{
				command.first += offset;
			}
		}
		_particleSpriteOrder.insert(_particleSpriteOrder.end(), _particleBeforeLandSprites.begin(),
		                            _particleBeforeLandSprites.end());
	}
	if (_particleCommands.empty() && _particleBeforeLandCommands.empty())
	{
		return;
	}
	// The effects of the objects of the land's draw list come in the turns of their objects, among the other draws of the
	// objects
	if (stage != particles::draw::DrawStage::ListedObjects)
	{
		SubmitParticleFrame(desc, particleFrame, _particleCommands, _particleSpriteOrder, _particleBeforeLandCommands, origin);
		return;
	}
	_particleTurns.clear();
	std::ranges::transform(_particleCommands, std::back_inserter(_particleTurns),
	                       [this](const particles::draw::Command& command) {
		                       return _listedTurns.TurnOf(listed_draw_order::Source::ParticleGroup, command.group);
	                       });
	const ListedTurnsEnd end(*this);
	SubmitParticleFrame(desc, particleFrame, _particleCommands, _particleSpriteOrder, _particleBeforeLandCommands, origin,
	                    _particleTurns);
}

void Renderer::DrawLearningBulbs(const DrawSceneDesc& desc) const
{
	const auto& particleFrame = desc.frame->effects.particles;
	if ((desc.viewId != RenderPass::Main && !IsMirrorScene(desc.viewId)) || particleFrame.meshes.empty())
	{
		return;
	}
	particles::draw::MeshesWithLearningWords(particleFrame, _learningBulbMeshes);
	// The bulbs come in the order of their marks. The words of a mark go just before its bulb, so the words of a later
	// mark show over the bulb of an earlier mark.
	const bool withWords = desc.viewId == RenderPass::Main && desc.submitLearningWords;
	for (size_t mark = 0; mark < _learningBulbMeshes.size(); ++mark)
	{
		if (withWords)
		{
			desc.submitLearningWords(static_cast<uint32_t>(mark));
		}
		DrawParticleMesh(desc, particleFrame.meshes[_learningBulbMeshes[mark]], graphics::zsort::k_AfterSolidBeforeSorted);
	}
}

void Renderer::DrawTownBeliefParticles(const DrawSceneDesc& desc, entt::entity centre,
                                       const view_frustum::Frustum* seenBy) const
{
	const bool reflection = IsMirrorScene(desc.viewId);
	if (desc.viewId != RenderPass::Main && !reflection)
	{
		return;
	}
	const auto& effects = desc.frame->effects;
	const auto frames = effects.TownBeliefs();
	const auto found = std::ranges::find(frames, centre, &DrawnEffects::TownBelief::centre);
	if (found == frames.end() || found->frame.items.empty())
	{
		return;
	}
	// Symbols that are all out of the view put no pixel on the screen
	if (seenBy != nullptr && found->spriteBox.has_value() &&
	    !view_frustum::SeesWorldBox(*seenBy, found->spriteBox->first, found->spriteBox->second))
	{
		return;
	}
	const auto origin = desc.camera->GetOrigin();
	particles::draw::Order(found->frame, origin, reflection ? std::nullopt : HandPoint(*desc.frame), _townBeliefCommands,
	                       _townBeliefSpriteOrder, _townBeliefOrderLists);
	SubmitParticleFrame(desc, found->frame, _townBeliefCommands, _townBeliefSpriteOrder, {}, origin);
}

void Renderer::DrawTownBeliefCentres(const DrawSceneDesc& desc, std::span<const entt::entity> centres,
                                     const view_frustum::Frustum* seenBy, const std::function<void(size_t)>& drawColumn) const
{
	const bool reflection = IsMirrorScene(desc.viewId);
	const auto& effects = desc.frame->effects;
	// In Creature Isle, a script can hide the symbols of belief
	const bool drawsSymbols = (desc.viewId == RenderPass::Main || reflection) && effects.influenceDisplaysShown;
	const auto frames = effects.TownBeliefs();
	const auto origin = desc.camera->GetOrigin();
	const auto hand = drawsSymbols && !reflection ? HandPoint(*desc.frame) : std::nullopt;

	// The draws of each centre whose symbols are in the layout, in turn. Symbols that are all out of the view put no
	// pixel on the screen. Only the symbols that the pass draws get their sprites.
	auto& draws = _townBeliefSymbolDraws;
	auto& commands = _townBeliefSymbolCommands;
	auto& places = _townBeliefSymbolSprites;
	draws.clear();
	commands.clear();
	places.clear();
	for (const auto centre : centres)
	{
		TownBeliefSymbolDraw draw {};
		const auto found = drawsSymbols ? std::ranges::find(frames, centre, &DrawnEffects::TownBelief::centre) : frames.end();
		if (found != frames.end() && found->symbolRun.has_value())
		{
			draw.laid = true;
			draw.run = *found->symbolRun;
			draw.firstCommand = static_cast<uint32_t>(commands.size());
			draw.firstSprite = static_cast<uint32_t>(places.size());
			const auto& box = found->spriteBox;
			if (seenBy == nullptr || !box.has_value() || view_frustum::SeesWorldBox(*seenBy, box->first, box->second))
			{
				particles::draw::OrderSymbols(effects.townBeliefSymbols, draw.run, origin, hand, commands, places,
				                              _townBeliefSymbolLists);
			}
			draw.commandCount = static_cast<uint32_t>(commands.size()) - draw.firstCommand;
			draw.spriteCount = static_cast<uint32_t>(places.size()) - draw.firstSprite;
		}
		draws.push_back(draw);
	}

	// All the sprites of the pass in one buffer of instances, in the order drawn. When the buffer has no room for all of
	// them, each centre asks for its own sprites, as a frame of its own does. The symbols' sprites go to the GPU in fewer
	// bytes, with a shader that puts the same pixels on the screen. If one sprite does not have the shape of a symbol's
	// sprite, all the sprites of the pass go in the full size.
	using particles::sprites::SpriteInstance;
	using particles::sprites::SymbolSpriteInstance;
	const auto* fullProgram = _shaderManager->GetShader("ParticleInstanced");
	const auto* symbolProgram = _shaderManager->GetShader("ParticleSymbol");
	const bool asSymbols = symbolProgram != nullptr && std::ranges::all_of(places, [&effects](uint32_t place) {
		                       return effects.townBeliefSymbols.SymbolShaped(place);
	                       });
	const auto* program = asSymbols ? symbolProgram : fullProgram;
	const auto stride = static_cast<uint16_t>(asSymbols ? sizeof(SymbolSpriteInstance) : sizeof(SpriteInstance));
	const auto fill = [&effects, &places, asSymbols, stride](bgfx::InstanceDataBuffer& instances, uint32_t first,
	                                                         uint32_t count) {
		bgfx::allocInstanceDataBuffer(&instances, count, stride);
		const auto sprites = std::span(places).subspan(first, count);
		if (asSymbols)
		{
			auto* out = reinterpret_cast<SymbolSpriteInstance*>(instances.data);
			for (const auto place : sprites)
			{
				*out++ = effects.townBeliefSymbols.SymbolSprite(place);
			}
			return;
		}
		auto* out = reinterpret_cast<SpriteInstance*>(instances.data);
		for (const auto place : sprites)
		{
			*out++ = effects.townBeliefSymbols.Sprite(place);
		}
	};
	const auto total = static_cast<uint32_t>(places.size());
	bgfx::InstanceDataBuffer passInstances {};
	const bool onePass = total > 0 && bgfx::getAvailInstanceDataBuffer(total, stride) >= total;
	if (onePass)
	{
		fill(passInstances, 0, total);
	}

	const auto& textures = Locator::resources::value().GetTextures();
	// The uniforms of the program, found by name one time for all the centres of the pass. The symbols' shader reads no
	// light of the land.
	std::optional<ProgramUniform> diffuse;
	std::optional<ProgramUniform> alpha;
	std::optional<ProgramUniform> landLuminosity;
	std::optional<ProgramUniform> landLight;
	if (program != nullptr)
	{
		diffuse.emplace(*program, "s_diffuse");
		alpha.emplace(*program, "s_alpha");
		if (!asSymbols)
		{
			landLuminosity.emplace(*program, "s_landLuminosity");
			landLight.emplace(*program, "s_landLight");
		}
	}
	const auto viewId = static_cast<bgfx::ViewId>(TranslucentView(desc.viewId));
	// Each run of sprites makes the same calls as in the draw of a frame of its own
	const auto submit = [&](const TownBeliefSymbolDraw& draw) {
		if (draw.spriteCount == 0 || program == nullptr)
		{
			return;
		}
		bgfx::InstanceDataBuffer ownInstances {};
		uint32_t base = 0;
		if (!onePass)
		{
			if (bgfx::getAvailInstanceDataBuffer(draw.spriteCount, stride) < draw.spriteCount)
			{
				return;
			}
			fill(ownInstances, draw.firstSprite, draw.spriteCount);
			base = draw.firstSprite;
		}
		const auto& instances = onePass ? passInstances : ownInstances;
		const auto& run = effects.townBeliefSymbols.Run(draw.run);
		for (const auto& command : std::span(commands).subspan(draw.firstCommand, draw.commandCount))
		{
			const auto& material = *run.materials.at(command.material);
			if (!textures.Contains(material.texture))
			{
				continue;
			}
			const auto texture = textures.Handle(material.texture);
			// A sheet without an alpha of its own takes its alpha from its red
			const auto alphaTexture =
			    textures.Contains(material.alphaTexture) ? textures.Handle(material.alphaTexture) : texture;
			diffuse->Set(0, *texture);
			alpha->Set(1, *alphaTexture);
			bgfx::setState(BlendState(material.mode));
			// The sprites tinted by the land read its light
			if (!asSymbols)
			{
				landLuminosity->Set(6, GetLandLuminosity());
				landLight->Set(7, GetLandLightTexture());
			}
			_plane->GetVertexBuffer().Bind();
			bgfx::setInstanceDataBuffer(&instances, command.first - base, command.count);
			program->Submit(viewId, command.depth);
		}
	};

	for (size_t place = 0; place < centres.size(); ++place)
	{
		drawColumn(place);
		const auto& draw = draws[place];
		if (draw.laid)
		{
			submit(draw);
		}
		else
		{
			DrawTownBeliefParticles(desc, centres[place], seenBy);
		}
	}
}

void Renderer::SubmitParticleFrame(const DrawSceneDesc& desc, const particles::draw::Frame& frame,
                                   std::span<const particles::draw::Command> commands, std::span<const uint32_t> spriteOrder,
                                   std::span<const particles::draw::Command> beforeLand, const glm::vec3& origin,
                                   std::span<const uint32_t> turns) const
{
	const bool reflection = IsMirrorScene(desc.viewId);
	const auto& textures = Locator::resources::value().GetTextures();
	// Only the kinds that the commands draw go to the GPU
	const auto draws = [&commands, &beforeLand](ItemKind kind) {
		const auto ofKind = [kind](const particles::draw::Command& command) { return command.kind == kind; };
		return std::ranges::any_of(commands, ofKind) || std::ranges::any_of(beforeLand, ofKind);
	};

	// Every sprite of the pass in one of two buffers of instances, in the order drawn. The sprites of a command that all
	// have the shape of a symbol's sprite go to the GPU in fewer bytes, with a shader that puts the same pixels on the
	// screen. The sprites of the other commands go in the full size. The frame keeps the shape of each sprite when it
	// adds the sprite. A frame with no marks gets the shape from the sprite.
	using particles::sprites::HasSymbolShape;
	using particles::sprites::SpriteInstance;
	using particles::sprites::SymbolSpriteInstance;
	using particles::sprites::ToSymbolSprite;
	const bool shapesMarked = frame.SpriteShapesMarked();
	const auto symbolShaped = [&frame, shapesMarked](uint32_t index) {
		return shapesMarked ? frame.spriteSymbolShapes[index] != 0 : HasSymbolShape(frame.sprites[index]);
	};
	const auto* symbolProgram = _shaderManager->GetShader("ParticleSymbol");
	auto& spritePlaces = _particleSpritePlaces;
	spritePlaces.assign(commands.size() + beforeLand.size(), ParticleSpritePlace {});
	uint32_t fullCount = 0;
	uint32_t symbolCount = 0;
	const auto spritesOf = [&spriteOrder](const particles::draw::Command& command) {
		return spriteOrder.subspan(command.first, command.count);
	};
	const auto placeCommands = [&](std::span<const particles::draw::Command> list, size_t firstPlace) {
		for (size_t i = 0; i < list.size(); ++i)
		{
			const auto& command = list[i];
			if (command.kind != ItemKind::Sprite)
			{
				continue;
			}
			auto& place = spritePlaces[firstPlace + i];
			place.symbol = symbolProgram != nullptr && std::ranges::all_of(spritesOf(command), symbolShaped);
			auto& count = place.symbol ? symbolCount : fullCount;
			place.first = count;
			count += command.count;
		}
	};
	placeCommands(commands, 0);
	placeCommands(beforeLand, commands.size());
	bgfx::InstanceDataBuffer fullInstances {};
	bgfx::InstanceDataBuffer symbolInstances {};
	constexpr auto k_FullStride = static_cast<uint16_t>(sizeof(SpriteInstance));
	constexpr auto k_SymbolStride = static_cast<uint16_t>(sizeof(SymbolSpriteInstance));
	const bool haveFullSprites = fullCount > 0 && bgfx::getAvailInstanceDataBuffer(fullCount, k_FullStride) >= fullCount;
	if (haveFullSprites)
	{
		bgfx::allocInstanceDataBuffer(&fullInstances, fullCount, k_FullStride);
	}
	const bool haveSymbolSprites =
	    symbolCount > 0 && bgfx::getAvailInstanceDataBuffer(symbolCount, k_SymbolStride) >= symbolCount;
	if (haveSymbolSprites)
	{
		bgfx::allocInstanceDataBuffer(&symbolInstances, symbolCount, k_SymbolStride);
	}
	const auto fillCommands = [&](std::span<const particles::draw::Command> list, size_t firstPlace) {
		for (size_t i = 0; i < list.size(); ++i)
		{
			const auto& command = list[i];
			const auto& place = spritePlaces[firstPlace + i];
			if (command.kind != ItemKind::Sprite || (place.symbol ? !haveSymbolSprites : !haveFullSprites))
			{
				continue;
			}
			if (place.symbol)
			{
				auto* out = reinterpret_cast<SymbolSpriteInstance*>(symbolInstances.data) + place.first;
				for (const auto index : spritesOf(command))
				{
					*out++ = ToSymbolSprite(frame.sprites[index]);
				}
			}
			else
			{
				auto* out = reinterpret_cast<SpriteInstance*>(fullInstances.data) + place.first;
				for (const auto index : spritesOf(command))
				{
					*out++ = frame.sprites[index];
				}
			}
		}
	};
	fillCommands(commands, 0);
	fillCommands(beforeLand, commands.size());

	// Every ribbon's corners in one buffer. The shared static indices make two triangles of each segment.
	bgfx::TransientVertexBuffer chainVertices {};
	bool haveChains = false;
	if (!frame.chains.empty() && draws(ItemKind::Chain))
	{
		const auto layout = ChainLayout();
		const auto vertexCount = static_cast<uint32_t>(frame.chainVertices.size());
		haveChains = bgfx::getAvailTransientVertexBuffer(vertexCount, layout) >= vertexCount;
		if (haveChains)
		{
			bgfx::allocTransientVertexBuffer(&chainVertices, vertexCount, layout);
			std::memcpy(chainVertices.data, frame.chainVertices.data(), vertexCount * sizeof(particles::draw::ChainVertex));
			// Each ribbon's corners as this pass's camera sees them
			const auto corners = std::span(reinterpret_cast<particles::draw::ChainVertex*>(chainVertices.data), vertexCount);
			for (const auto& chain : frame.chains)
			{
				particles::draw::PlaceChainCorners(
				    corners.subspan(chain.firstVertex, static_cast<size_t>(chain.segments) * k_CornersPerSegment),
				    std::span(frame.chainJoints).subspan(chain.firstJoint, chain.segments + 1), origin);
			}
			if (!_ribbonQuads)
			{
				_ribbonQuads = std::make_unique<QuadIndices>(k_SegmentIndices);
			}
		}
	}

	// Every surface's points in one buffer and their triangles in another. The lit ones are lit as the game lights its
	// models: each point by its normal against the light, seen from the surface's own frame.
	bgfx::TransientVertexBuffer surfaceVertices {};
	bgfx::TransientIndexBuffer surfaceIndices {};
	bool haveSurfaces = false;
	if (!frame.surfaces.empty() && draws(ItemKind::Surface))
	{
		const auto layout = SurfaceLayout();
		const auto vertexCount = static_cast<uint32_t>(frame.surfaceVertices.size());
		const auto indexCount = static_cast<uint32_t>(frame.surfaceIndices.size());
		haveSurfaces = bgfx::getAvailTransientVertexBuffer(vertexCount, layout) >= vertexCount &&
		               bgfx::getAvailTransientIndexBuffer(indexCount, true) >= indexCount;
		if (haveSurfaces)
		{
			bgfx::allocTransientVertexBuffer(&surfaceVertices, vertexCount, layout);
			auto* out = reinterpret_cast<particles::draw::SurfaceVertex*>(surfaceVertices.data);
			std::memcpy(out, frame.surfaceVertices.data(), vertexCount * sizeof(particles::draw::SurfaceVertex));
			const glm::vec3 light(_modelLight);
			const auto ambient = static_cast<uint32_t>(_modelLight.w);
			for (const auto& surface : frame.surfaces)
			{
				if (!surface.lit)
				{
					continue;
				}
				const auto towardsLight = particles::surface::TowardsLight(surface.worldToAtom, light);
				for (uint32_t i = surface.firstVertex; i < surface.firstVertex + surface.vertexCount; ++i)
				{
					const auto level = particles::surface::LightLevel(frame.surfaceNormals[i], towardsLight, ambient);
					auto& abgr = out[i].abgr;
					const auto channel = [&](uint32_t shift) { return ((((abgr >> shift) & 0xFFu) * level) >> 8u) & 0xFFu; };
					abgr = (abgr & 0xFF000000u) | (channel(16) << 16u) | (channel(8) << 8u) | channel(0);
				}
			}
			bgfx::allocTransientIndexBuffer(&surfaceIndices, indexCount, true);
			std::memcpy(surfaceIndices.data, frame.surfaceIndices.data(), indexCount * sizeof(uint32_t));
		}
	}

	const auto* spriteProgram = _shaderManager->GetShader("ParticleInstanced");
	const auto* chainProgram = _shaderManager->GetShader("ParticleChain");
	const auto* surfaceProgram = _shaderManager->GetShader("ParticleSurface");
	// The uniforms of each program, found by name one time for all the draws of the pass
	struct MaterialUniforms
	{
		ProgramUniform diffuse;
		ProgramUniform alpha;
	};
	const auto materialUniformsOf = [](const ShaderProgram* program) {
		std::optional<MaterialUniforms> uniforms;
		if (program != nullptr)
		{
			uniforms.emplace(MaterialUniforms {.diffuse = ProgramUniform {*program, "s_diffuse"},
			                                   .alpha = ProgramUniform {*program, "s_alpha"}});
		}
		return uniforms;
	};
	const auto spriteMaterial = materialUniformsOf(spriteProgram);
	const auto symbolMaterial = materialUniformsOf(symbolProgram);
	const auto chainMaterial = materialUniformsOf(chainProgram);
	const auto surfaceMaterial = materialUniformsOf(surfaceProgram);
	std::optional<ProgramUniform> spriteLandLuminosity;
	std::optional<ProgramUniform> spriteLandLight;
	if (spriteProgram != nullptr)
	{
		spriteLandLuminosity.emplace(*spriteProgram, "s_landLuminosity");
		spriteLandLight.emplace(*spriteProgram, "s_landLight");
	}
	const auto bindMaterial = [&](const std::optional<MaterialUniforms>& uniforms, uint32_t index) {
		const auto& material = frame.materials[index];
		if (!textures.Contains(material.texture))
		{
			return false;
		}
		const auto texture = textures.Handle(material.texture);
		// A sheet without an alpha of its own takes its alpha from its red
		const auto alpha = textures.Contains(material.alphaTexture) ? textures.Handle(material.alphaTexture) : texture;
		uniforms->diffuse.Set(0, *texture);
		uniforms->alpha.Set(1, *alpha);
		bgfx::setState(BlendState(material.mode));
		return true;
	};
	// The view of this pass, for the test of each model
	const auto seenBy = SceneFrustum(desc);
	const auto submit = [&](const particles::draw::Command& command, const ParticleSpritePlace& place, bgfx::ViewId viewId) {
		switch (command.kind)
		{
		case ItemKind::Sprite:
			if (place.symbol)
			{
				// The symbols' shader reads no light of the land
				if (haveSymbolSprites && bindMaterial(symbolMaterial, command.material))
				{
					_plane->GetVertexBuffer().Bind();
					bgfx::setInstanceDataBuffer(&symbolInstances, place.first, command.count);
					symbolProgram->Submit(viewId, command.depth);
				}
			}
			else if (haveFullSprites && bindMaterial(spriteMaterial, command.material))
			{
				// The sprites tinted by the land read its light
				spriteLandLuminosity->Set(6, GetLandLuminosity());
				spriteLandLight->Set(7, GetLandLightTexture());
				_plane->GetVertexBuffer().Bind();
				bgfx::setInstanceDataBuffer(&fullInstances, place.first, command.count);
				spriteProgram->Submit(viewId, command.depth);
			}
			break;
		case ItemKind::Chain:
		{
			const auto& chain = frame.chains[command.first];
			if (haveChains && bindMaterial(chainMaterial, command.material))
			{
				// The indices of the ribbon's segments, from its first corner in the buffer
				if (!_ribbonQuads->Bind(chain.firstVertex / k_CornersPerSegment, chain.segments))
				{
					bgfx::discard();
					break;
				}
				bgfx::setVertexBuffer(0, &chainVertices);
				chainProgram->Submit(viewId, command.depth);
			}
			break;
		}
		case ItemKind::Mesh:
			DrawParticleMesh(desc, frame.meshes[command.first], command.depth, &seenBy);
			break;
		case ItemKind::Mist:
			DrawParticleMist(desc, frame.mists[command.first], command.depth);
			break;
		case ItemKind::Surface:
		{
			const auto& surface = frame.surfaces[command.first];
			if (haveSurfaces && bindMaterial(surfaceMaterial, command.material))
			{
				// Its points are in the world; the game's surfaces face clockwise, which the mirrored reflection turns
				bgfx::setTransform(glm::value_ptr(glm::mat4(1.0f)));
				if (!surface.doubleSided)
				{
					bgfx::setState(BlendState(frame.materials[command.material].mode) |
					               (reflection ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW));
				}
				bgfx::setVertexBuffer(0, &surfaceVertices, surface.firstVertex, surface.vertexCount);
				bgfx::setIndexBuffer(&surfaceIndices, surface.firstIndex, surface.indexCount);
				surfaceProgram->Submit(viewId, command.depth);
			}
			break;
		}
		case ItemKind::Fragment:
			DrawParticleFragment(desc, frame.fragments[command.first], command.depth);
			break;
		case ItemKind::Shell:
			DrawParticleShell(desc, frame.shells[command.first], command.depth);
			break;
		}
	};
	const auto translucentViewId = static_cast<bgfx::ViewId>(TranslucentView(desc.viewId));
	for (size_t i = 0; i < commands.size(); ++i)
	{
		if (i < turns.size())
		{
			TakeTurn(turns[i]);
		}
		submit(commands[i], spritePlaces[i], translucentViewId);
	}
	// Only the surfaces, sprites and ribbons of what is drawn before the land go in the sky's pass: a vortex's swirl is
	// surfaces of revolution
	const auto skyViewId = static_cast<bgfx::ViewId>(SkyPassOf(desc.viewId));
	for (size_t i = 0; i < beforeLand.size(); ++i)
	{
		const auto& command = beforeLand[i];
		const bool inSkyPass =
		    command.kind == ItemKind::Sprite || command.kind == ItemKind::Chain || command.kind == ItemKind::Surface;
		submit(command, spritePlaces[commands.size() + i], inSkyPass ? skyViewId : translucentViewId);
	}
}

void Renderer::WarmUpParticles(const DrawSceneDesc& desc) const
{
	// Each way that the particles blend
	std::vector<uint64_t> states;
	for (uint32_t mode = 0; mode < render_modes::k_ModeCount; ++mode)
	{
		const auto state = BlendState(static_cast<render_modes::Mode>(mode));
		if (std::ranges::find(states, state) == states.end())
		{
			states.push_back(state);
		}
	}
	const bool reflection = IsMirrorScene(desc.viewId);
	const auto translucent = static_cast<bgfx::ViewId>(TranslucentView(desc.viewId));
	// The sprites, the ribbons and the surfaces of what is drawn before the land go in the sky's pass of the main view
	std::vector<bgfx::ViewId> views {translucent};
	if (!reflection)
	{
		views.push_back(static_cast<bgfx::ViewId>(SkyPassOf(desc.viewId)));
	}
	const auto count = static_cast<uint32_t>(states.size());

	// A sprite of no size and no colour for each way that sprites blend
	constexpr auto k_Stride = static_cast<uint16_t>(sizeof(particles::sprites::SpriteInstance));
	const auto sprites = count * static_cast<uint32_t>(views.size());
	if (bgfx::getAvailInstanceDataBuffer(sprites, k_Stride) >= sprites)
	{
		bgfx::InstanceDataBuffer instances {};
		bgfx::allocInstanceDataBuffer(&instances, sprites, k_Stride);
		std::fill_n(reinterpret_cast<particles::sprites::SpriteInstance*>(instances.data), sprites,
		            particles::sprites::SpriteInstance {});
		const auto* program = _shaderManager->GetShader("ParticleInstanced");
		uint32_t instance = 0;
		for (const auto view : views)
		{
			for (const auto state : states)
			{
				bgfx::setState(state);
				_plane->GetVertexBuffer().Bind();
				bgfx::setInstanceDataBuffer(&instances, instance++, 1);
				program->Submit(view);
			}
		}
	}
	// A sprite in the shape of a symbol's sprite, of no size, for each way that sprites blend. The symbols of belief and
	// the particle sprites of that shape use this shader.
	constexpr auto k_SymbolStride = static_cast<uint16_t>(sizeof(particles::sprites::SymbolSpriteInstance));
	const auto* symbolProgram = _shaderManager->GetShader("ParticleSymbol");
	if (symbolProgram != nullptr && bgfx::getAvailInstanceDataBuffer(sprites, k_SymbolStride) >= sprites)
	{
		bgfx::InstanceDataBuffer instances {};
		bgfx::allocInstanceDataBuffer(&instances, sprites, k_SymbolStride);
		std::fill_n(reinterpret_cast<particles::sprites::SymbolSpriteInstance*>(instances.data), sprites,
		            particles::sprites::SymbolSpriteInstance {});
		uint32_t instance = 0;
		for (const auto view : views)
		{
			for (const auto state : states)
			{
				bgfx::setState(state);
				_plane->GetVertexBuffer().Bind();
				bgfx::setInstanceDataBuffer(&instances, instance++, 1);
				symbolProgram->Submit(view);
			}
		}
	}

	// A triangle of no size, with each layout that the ribbons, the surfaces and the fragments use
	constexpr uint32_t k_Corners = 3;
	const auto submitTriangle = [](const ShaderProgram& program, const bgfx::VertexLayout& layout, uint64_t state,
	                               bgfx::ViewId view) {
		if (bgfx::getAvailTransientVertexBuffer(k_Corners, layout) < k_Corners ||
		    bgfx::getAvailTransientIndexBuffer(k_Corners, true) < k_Corners)
		{
			return;
		}
		bgfx::TransientVertexBuffer vertices {};
		bgfx::TransientIndexBuffer indices {};
		bgfx::allocTransientVertexBuffer(&vertices, k_Corners, layout);
		std::fill_n(vertices.data, vertices.size, uint8_t {0});
		bgfx::allocTransientIndexBuffer(&indices, k_Corners, true);
		std::fill_n(indices.data, indices.size, uint8_t {0});
		bgfx::setTransform(glm::value_ptr(glm::mat4(1.0f)));
		bgfx::setVertexBuffer(0, &vertices);
		bgfx::setIndexBuffer(&indices);
		bgfx::setState(state);
		program.Submit(view);
	};
	const auto* chainProgram = _shaderManager->GetShader("ParticleChain");
	const auto* surfaceProgram = _shaderManager->GetShader("ParticleSurface");
	const auto chainLayout = ChainLayout();
	const auto surfaceLayout = SurfaceLayout();
	// A surface with one side is culled as the pass mirrors it
	const uint64_t oneSide = reflection ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW;
	for (const auto view : views)
	{
		for (const auto state : states)
		{
			submitTriangle(*chainProgram, chainLayout, state, view);
			submitTriangle(*surfaceProgram, surfaceLayout, state, view);
			submitTriangle(*surfaceProgram, surfaceLayout, state | oneSide, view);
		}
	}
	submitTriangle(*_shaderManager->GetShader("Fragment"), FragmentLayout(), k_FragmentState, translucent);
}

void Renderer::DrawIntroLight(const DrawSceneDesc& desc) const
{
	if (desc.viewId != RenderPass::Main || !desc.frame->effects.introLight.has_value())
	{
		return;
	}
	const auto* frame = &*desc.frame->effects.introLight;
	if (frame->drawn.empty())
	{
		return;
	}
	// Its sprites are cells of the misc sheet, its alpha beside it
	static constexpr auto k_Sheet = entt::hashed_string("raw/misc0");
	static constexpr auto k_SheetAlpha = entt::hashed_string("raw/misc0a");
	constexpr int k_CellsPerRow = 8;
	const auto& textures = Locator::resources::value().GetTextures();
	if (!textures.Contains(k_Sheet.value()) || !textures.Contains(k_SheetAlpha.value()))
	{
		return;
	}
	constexpr auto k_Stride = static_cast<uint16_t>(sizeof(particles::sprites::SpriteInstance));
	const auto count = static_cast<uint32_t>(frame->drawn.size());
	if (bgfx::getAvailInstanceDataBuffer(count, k_Stride) < count)
	{
		return;
	}
	bgfx::InstanceDataBuffer instances {};
	bgfx::allocInstanceDataBuffer(&instances, count, k_Stride);
	auto* out = reinterpret_cast<particles::sprites::SpriteInstance*>(instances.data);
	for (const auto& sprite : frame->drawn)
	{
		const auto cell = particles::maths::SpriteCellUv(sprite.cell, k_CellsPerRow);
		const auto channel = [&sprite](uint32_t shift) { return static_cast<float>((sprite.argb >> shift) & 0xFFu) / 255.0f; };
		*out++ = {
		    .positionHalfWidth = {sprite.position, sprite.halfWidth},
		    .shape = {sprite.halfWidth * sprite.heightFactor, sprite.angle, 0.0f, 0.0f},
		    .uv = {cell.corner, cell.size},
		    .colour = {channel(16), channel(8), channel(0), channel(24)},
		    .flags = glm::vec4(0.0f),
		};
	}
	const auto* program = _shaderManager->GetShader("ParticleInstanced");
	program->SetTextureSampler("s_diffuse", 0, *textures.Handle(k_Sheet));
	program->SetTextureSampler("s_alpha", 1, *textures.Handle(k_SheetAlpha));
	program->SetTextureSampler("s_landLuminosity", 6, GetLandLuminosity());
	program->SetTextureSampler("s_landLight", 7, GetLandLightTexture());
	// Added to what is behind, writing no depth; near its end and once landed it shows through the land and the sea
	auto state = BlendState(render_modes::Mode::AlphaTexturedAlphaAdditiveNz);
	if (frame->throughEverything)
	{
		state = (state & ~BGFX_STATE_DEPTH_TEST_MASK) | BGFX_STATE_DEPTH_TEST_ALWAYS;
	}
	bgfx::setState(state);
	_plane->GetVertexBuffer().Bind();
	bgfx::setInstanceDataBuffer(&instances, 0, count);
	// Among what blends, by how far its head is from the camera
	program->Submit(static_cast<bgfx::ViewId>(TranslucentView(desc.viewId)),
	                zsort::Depth(desc.frame->effects.introLightSortPoint, desc.camera->GetOrigin()));
}
