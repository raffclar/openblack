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
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/transform.hpp>

#include "3D/Clouds.h"
#include "3D/L3DMesh.h"
#include "3D/L3DSkinTexels.h"
#include "3D/LandBlock.h"
#include "3D/LandColourStamps.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandLakes.h"
#include "3D/LandLightTable.h"
#include "3D/OceanInterface.h"
#include "3D/SkyDome.h"
#include "3D/SnowCover.h"
#include "3D/StormClouds.h"
#include "3D/TempleDoors.h"
#include "3D/TempleInteriorInterface.h"
#include "Blast/RootsPile.h"
#include "Camera/Camera.h"
#include "Creature/CreatureEnvironmentMap.h"
#include "Creature/CreatureFizzLook.h"
#include "Creature/CreatureHair.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreatureSpells.h"
#include "Creature/LeashOrders.h"
#include "ECS/BoatLaunchRules.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/BoatFilm.h"
#include "ECS/Components/CameraBookmark.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCopy.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureHandGlows.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/FemaleCreature.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandGlow.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/HandMiracleFx.h"
#include "ECS/Components/HandMorph.h"
#include "ECS/Components/HighDetail.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Sky.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Components/Vortex.h"
#include "ECS/DrawnPlace.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/PlayerColour.h"
#include "ECS/Registry.h"
#include "ECS/ScriptHighlightRules.h"
#include "ECS/SwimmerRules.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/CreatureHairSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SkySystemInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "EngineConfig.h"
#include "Game.h"
#include "Graphics/BoneBudget.h"
#include "Graphics/CreatureReflection.h"
#include "Graphics/DrawnFrame.h"
#include "Graphics/EffectsAfterParticles.h"
#include "Graphics/FizzDrawOrder.h"
#include "Graphics/FrameBuffer.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/GroundShadow.h"
#include "Graphics/HandFaces.h"
#include "Graphics/HandLight.h"
#include "Graphics/HandReflection.h"
#include "Graphics/HandWaterGlow.h"
#include "Graphics/IndexBuffer.h"
#include "Graphics/MaterialStages.h"
#include "Graphics/Mesh.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/ModelLight.h"
#include "Graphics/Moon.h"
#include "Graphics/PosedDraws.h"
#include "Graphics/RendererDetail.h"
#include "Graphics/SeaReflection.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/SpriteTextures.h"
#include "Graphics/Sun.h"
#include "Graphics/TempleRoomOrder.h"
#include "Graphics/TreeBrightness.h"
#include "Graphics/ViewFrustum.h"
#include "Graphics/WarmUpViews.h"
#include "Graphics/ZSort.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/VortexRules.h"
#include "Profiler.h"
#include "Renderer.h"
#include "Resources/Rereads.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Scenery/ObjectDrawList.h"
#include "Temple/TempleFloorReflection.h"
#include "Visual/DetailLevel.h"
#include "Visual/LandDetail.h"
#include "entt/locator/locator.hpp"

using namespace openblack;
using namespace openblack::graphics;
using namespace openblack::graphics::detail;
using namespace openblack::ecs::systems;

namespace
{
/// How a sprite of the land's things draws: tested against depth, added by its alpha or blended over what is behind
constexpr uint64_t SpriteState(bool additive)
{
	const auto blend = additive ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE)
	                            : BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	return BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | blend |
	       BGFX_STATE_BLEND_EQUATION(BGFX_STATE_BLEND_EQUATION_ADD);
}

/// How far back, as a fraction of their depth, the temple's rooms the player isn't in are drawn: a few millimetres at the
/// doorways, past the rounding of the copies of their arches
constexpr float k_OtherTempleRoomDepthBias = 5e-5f;

/// Whether the ring of an order is of the player of this computer, who holds the leash of the creature. Only that player
/// sees the ring.
bool IsOwnLeashMarker(const ecs::Registry& registry, const ecs::components::LeashMarker& marker)
{
	const auto* leashes =
	    registry.Valid(marker.creature) ? registry.TryGet<const ecs::components::CreatureLeash>(marker.creature) : nullptr;
	const auto own = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	return leashes != nullptr && leashes->worn.has_value() && leashes->worn->holder == own;
}

/// Where a sprite goes among what blends. The game sorts the shower of a gold scroll as one thing, at the point its sparks
/// rise from, and draws its sparks in their order. Each other sprite goes by its drawn place.
glm::vec3 SpriteSortPoint(const ecs::Registry& registry,
                          const ecs::ComponentLookup<ecs::components::ScriptHighlightGlow>& highlightSprites,
                          entt::entity sprite, glm::vec3 placed)
{
	const auto* drawnFor = highlightSprites.TryGet(sprite);
	if (drawnFor == nullptr || !registry.Valid(drawnFor->highlight))
	{
		return placed;
	}
	const auto* highlight = registry.TryGet<const ecs::components::ScriptHighlight>(drawnFor->highlight);
	if (highlight == nullptr || !highlight->sparks.has_value() ||
	    std::ranges::find(highlight->sparkSprites, sprite) == highlight->sparkSprites.end())
	{
		return placed;
	}
	return ecs::script_highlights::SparkOrigin(highlight->centre, highlight->radius);
}

/// What the game knows when it decides to mirror a creature's body in the sea this frame (see creature_reflection),
/// except the height of the body over the water. The block under the creature is tested against the main camera's view.
/// Its box reaches below the water when the land is mirrored. It is empty when the game cannot mirror the body.
std::optional<creature_reflection::Situation> CreatureMirrorSituation(entt::entity entity, glm::vec3 position, float fizz)
{
	if (!Locator::playerSystem::has_value() || !Locator::terrainSystem::has_value() || !Locator::camera::has_value())
	{
		return std::nullopt;
	}
	const auto& players = Locator::playerSystem::value();
	const auto own = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	const bool mirrorEvery = Locator::config::has_value() && Locator::config::value().mirrorEveryOwnCreature;
	const auto* body = mirrorEvery && Locator::entitiesRegistry::has_value()
	                       ? Locator::entitiesRegistry::value().TryGet<const ecs::components::Creature>(entity)
	                       : nullptr;
	const auto primary = players.GetPrimaryCreature(own);
	const auto firstTyke = primary.has_value() && Locator::creatureMindSystem::has_value()
	                           ? Locator::creatureMindSystem::value().FirstTyke(*primary)
	                           : std::nullopt;
	creature_reflection::Situation situation {
	    .primaryCreature = primary == entity,
	    .firstTyke = firstTyke == entity,
	    .ownCreature = body != nullptr && body->owner == own,
	    .mirrorEveryOwnCreature = mirrorEvery,
	    .height = 0.0f,
	    .fizz = fizz,
	    .maximumDetail = Locator::config::has_value() && Locator::config::value().maximumDetail,
	};
	const auto under = creature_reflection::BlockUnder(position);
	if (creature_reflection::Chosen(situation) && under.has_value())
	{
		const auto& blocks = Locator::terrainSystem::value().GetBlocks();
		const auto block = std::ranges::find_if(blocks, [&under](const LandBlock& candidate) {
			return candidate.GetLndBlock() != nullptr && candidate.GetBlockPosition() == *under;
		});
		if (block != blocks.end())
		{
			const object_draw_list::Block box {
			    .corner = block->GetMapPosition(),
			    .highestAltitude = block->GetHighestAltitude(),
			    .reflected = Locator::config::value().detail.landReflection,
			};
			const auto& camera = Locator::camera::value();
			situation.onBlock = true;
			situation.blockInView = object_draw_list::BlockInView(camera.GetViewProjectionMatrix(), camera.GetNearClip(), box);
			situation.blockDistance = object_draw_list::BlockDistance(camera.GetOrigin(), box);
		}
	}
	return situation;
}

/// The colour a recognised gesture's flash adds to the hand's light, 0 to 1 a channel
glm::vec3 HandGlowColour(entt::entity hand)
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return glm::vec3(0.0f);
	}
	const auto* glow = Locator::entitiesRegistry::value().TryGet<ecs::components::HandGlow>(hand);
	if (glow == nullptr)
	{
		return glm::vec3(0.0f);
	}
	constexpr float k_ByteMax = 255.0f;
	return glm::vec3(static_cast<float>((glow->rgb >> 16u) & 0xFFu), static_cast<float>((glow->rgb >> 8u) & 0xFFu),
	                 static_cast<float>(glow->rgb & 0xFFu)) /
	       k_ByteMax;
}
} // namespace

void Renderer::CollectHands(DrawnFrame& frame) const
{
	auto& hands = frame.hands;
	hands.glow = HandGlowColour(hands.Drawn());
	// The miracle looks and the morph of the drawn hand
	hands.miracleFx.reset();
	hands.miraclePose.reset();
	hands.morphDrawn.reset();
	const auto* registry = Locator::entitiesRegistry::has_value() ? &Locator::entitiesRegistry::value() : nullptr;
	const bool handValid = registry != nullptr && registry->Valid(hands.Drawn());
	const auto* transform = handValid ? registry->TryGet<const ecs::components::Transform>(hands.Drawn()) : nullptr;
	if (handValid)
	{
		const auto* hand = registry->TryGet<const ecs::components::Hand>(hands.Drawn());
		const auto* fx = registry->TryGet<const ecs::components::HandMiracleFx>(hands.Drawn());
		if (hand != nullptr && fx != nullptr)
		{
			hands.miracleFx = *fx;
			if (transform != nullptr)
			{
				hands.miraclePose = DrawnFrame::Hands::Pose {.transform = *transform, .bones = hand->boneMatrices};
			}
		}
		if (const auto* morph = registry->TryGet<const ecs::components::HandMorph>(hands.Drawn()); morph != nullptr)
		{
			hands.morphDrawn = morph->state.drawn;
		}
	}
	// The glow of the hand on the water shows only where the hand is near the low land
	hands.waterGlowCentre.reset();
	hands.waterGlowLevel = land_lakes::k_SeaLevel;
	if (transform == nullptr || frame.land.island == nullptr)
	{
		return;
	}
	const glm::vec2 centre {transform->position.x, transform->position.z};
	const auto& island = *frame.land.island;
	const auto* lakes = island.GetLakeMap();
	const auto altitudeAt = [&island, lakes](int x, int z) -> std::optional<uint8_t> {
		if (x < 0 || z < 0 || x >= LandIslandInterface::k_MapCellsPerSide || z >= LandIslandInterface::k_MapCellsPerSide)
		{
			return std::nullopt;
		}
		const auto* cell = island.FindCell({static_cast<uint16_t>(x), static_cast<uint16_t>(z)});
		if (cell == nullptr)
		{
			return std::nullopt;
		}
		// By a lake above the sea, the land is low when it is near the lake's water
		if (const auto lake = lakes != nullptr ? lakes->LakeOfCorner(x, z) : std::nullopt)
		{
			return hand_water_glow::AltitudeOverLake(island.HeightUnitsOf(*cell, x, z),
			                                         lakes->GetLakes()[*lake].level / LandIslandInterface::k_HeightUnit);
		}
		return cell->altitude;
	};
	if (const auto low = hand_water_glow::FirstLowCell(centre, altitudeAt))
	{
		hands.waterGlowCentre = centre;
		// The glow lies on the water of that cell: a lake's level, or else the sea's level
		if (const auto lake = lakes != nullptr ? lakes->LakeOfCorner(low->x, low->y) : std::nullopt)
		{
			hands.waterGlowLevel = lakes->GetLakes()[*lake].level;
		}
	}
}

// A creature is drawn with its own pose, and its body blended from its meshes
struct Renderer::EntityPose
{
	std::span<const glm::mat4> bones;
	const L3DMeshSubmitDesc::MorphTargets* morphTargets;
	/// Each instance's bones are read from the bone palette, where its instance says they start
	bool bonePalette {false};
	/// The body draws with the first environment map added over every part
	bool environmentMapped {false};
	/// Where a creature's bones start in the texture of the posed bones. A body without it uploads its bones with each
	/// draw.
	std::optional<uint32_t> firstBone {};
};

// A thing that the game mirrors in the sea by itself is drawn in one flat colour with a colour added, and with no
// light, haze, snow or shadows
struct Renderer::FlatLook
{
	glm::vec3 colour;
	glm::vec3 added;
};

struct Renderer::ScenePass
{
	RenderPass skyViewId;
	RenderPass landViewId;
	bool inTemple;
	RenderPass translucentViewId;
	RenderPass mirroredViewId;
	glm::vec3 cameraOrigin;
	glm::vec4 landSkyAndBump;
};

void Renderer::DrawPass(const DrawSceneDesc& desc) const
{
	// The sky is drawn first, in its own pass into the same target, in the order the game draws it: the dome, the sun
	// and the moon. The scene's pass then draws everything else over it.
	const auto skyViewId = SkyPassOf(desc.viewId);
	// The land is drawn next, in a pass of its own, the nearest block first: after the sea and before everything that
	// stands on it or is under the sea behind it, which its depth hides
	const auto landViewId = LandPassOf(desc.viewId);
	if (desc.frameBuffer != nullptr)
	{
		desc.frameBuffer->Bind(desc.viewId);
		desc.frameBuffer->Bind(skyViewId);
		desc.frameBuffer->Bind(landViewId);
	}
	// This dummy draw call is here to make sure that view is cleared if no
	// other draw calls are submitted to view
	bgfx::touch(static_cast<bgfx::ViewId>(skyViewId));
	bgfx::touch(static_cast<bgfx::ViewId>(desc.viewId));
	_shaderManager->SetViewOrder(skyViewId, ViewOrder::Sequential);
	if (landViewId != desc.viewId)
	{
		_shaderManager->SetViewOrder(landViewId, ViewOrder::Sequential);
	}
	// bgfx sorts a view's blended draws by their programs unless told to keep them in order. The game draws the temple
	// in the order it is submitted, and its blended parts must be too: the pool's water, drawn with the lightmap
	// program, would otherwise land after the hand, whose faded wrist writes depth, and leave a hole in the water
	// where the wrist should show it through.
	const auto& frame = *desc.frame;
	const bool inTemple = frame.templeActive;
	_shaderManager->SetViewOrder(desc.viewId, inTemple ? ViewOrder::Sequential : ViewOrder::ByProgram);
	// Outside the temple, what blends in the world is drawn after the rest of the scene in a pass of its own, all of it
	// together and the farthest first, as the game sorts it
	const auto translucentViewId = TranslucentView(desc.viewId);
	if (translucentViewId != desc.viewId)
	{
		if (desc.frameBuffer != nullptr)
		{
			desc.frameBuffer->Bind(translucentViewId);
		}
		_shaderManager->SetViewOrder(translucentViewId, ViewOrder::DepthDescending);
		_shaderManager->SetCamera(translucentViewId, *desc.camera, SceneTargetOf(desc));
	}
	// Outside the temple, the hand, the thing that it holds and the creature that the game mirrors in the sea are drawn
	// over all of the mirrored world, in their order
	const auto mirroredViewId = !inTemple ? MirroredPassOf(desc.viewId) : desc.viewId;
	if (mirroredViewId != desc.viewId)
	{
		if (desc.frameBuffer != nullptr)
		{
			desc.frameBuffer->Bind(mirroredViewId);
		}
		bgfx::touch(static_cast<bgfx::ViewId>(mirroredViewId));
		_shaderManager->SetViewOrder(mirroredViewId, ViewOrder::DepthAscending);
		_shaderManager->SetCamera(mirroredViewId, *desc.camera, SceneTargetOf(desc));
	}
	const auto cameraOrigin = desc.camera->GetOrigin();

	_shaderManager->SetCamera(skyViewId, *desc.camera, SceneTargetOf(desc));
	_shaderManager->SetCamera(landViewId, *desc.camera, SceneTargetOf(desc));
	_shaderManager->SetCamera(desc.viewId, *desc.camera, SceneTargetOf(desc));
	_modelLight = frame.modelLight;
	if (frame.camera != nullptr)
	{
		const auto& camera = *frame.camera;
		_treeBrightness =
		    static_cast<float>(tree_brightness::Factor(camera.GetFocus(), camera.GetForward(), glm::vec3(_modelLight))) /
		    256.0f;
		_treeBrightnessMade = true;
	}
	const auto skyType = frame.sky.skyType;
	// The land mirrored under the sea is lit at half
	const float landLightScale = IsMirrorScene(desc.viewId) ? 0.5f : 1.0f;
	const glm::vec4 landSkyAndBump = {skyType, landLightScale, desc.smallBumpMapStrength, 0.0f};
	const ScenePass pass {
	    .skyViewId = skyViewId,
	    .landViewId = landViewId,
	    .inTemple = inTemple,
	    .translucentViewId = translucentViewId,
	    .mirroredViewId = mirroredViewId,
	    .cameraOrigin = cameraOrigin,
	    .landSkyAndBump = landSkyAndBump,
	};

	DrawPassSky(desc, pass);
	DrawPassWater(desc, pass);
	DrawPassLand(desc, pass);
	DrawPassLakes(desc);
	DrawPassModels(desc, pass);

	if (desc.viewId == RenderPass::Main && desc.drawEntities)
	{
		DrawAdvisors(desc);
		DrawGestureHintCollars(desc);
		DrawGestureHintSeeds(desc);
	}

	// The sun's glare over everything else in the view
	if (desc.viewId == RenderPass::Main && desc.drawSky)
	{
		DrawSunGlare(*desc.camera, *desc.frame);
	}
	// The game draws the words of the pause and the speed after the glare, at the end of the frame
	DrawPauseText(desc);

	// The hand's glow lies on the water, under the sea that is blended over it
	if (desc.viewId == RenderPass::Reflection && (desc.drawHand || _warmingUp))
	{
		DrawHandWaterGlow(desc);
	}
	// So do the fish farms' shoals and the shoals of the fish puzzle, swimming under it
	DrawFishShoals(desc);
	// And the parts of the floats of the fish puzzle under the sea's level
	DrawFishPuzzleFloats(desc);

	SetPassDebugMode(desc);
}

void Renderer::DrawPassSky(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Land);
	auto& profiler = Locator::profiler::value();
	const auto skyViewId = pass.skyViewId;
	// The dome of the debug menu's sky pack has more than 8 bits for each channel. Its program adds a dither before the
	// screen cuts the colour. The game's own pictures keep their program with no dither.
	const auto* skyShader = _shaderManager->GetShader(_skyDomeFromPack ? "SkyPack" : "Sky");
	auto section = profiler.BeginScoped(IsMirrorScene(desc.viewId) ? Profiler::Stage::ReflectionDrawSky
	                                                               : Profiler::Stage::MainPassDrawSky);
	if (desc.drawSky && _skyDomeFrameBuffer)
	{
		if (_skyDomeFromPack)
		{
			SetSkyDither(*skyShader, !IsMirrorScene(desc.viewId));
		}
		// The sea shows the dome as the camera sees it, not mirrored. The dome turns over in the pass of the sea, and
		// then its faces are in the same order as in the main pass.
		const bool underSea = desc.viewId == RenderPass::Reflection;
		const auto modelMatrix = underSea ? sky_dome::PlacementUnderSea(land_lakes::k_SeaLevel) : sky_dome::Placement();
		// The value of the land that the sky shows, from 0, good, to 2, evil, mixes two of the alignments' domes
		const auto& sky = desc.frame->sky;
		const auto alignments = sky_dome::AlignmentPair(sky.skyLand);
		const glm::vec4 u_skyAlignment {alignments.lower, alignments.upper, alignments.weight,
		                                static_cast<float>(_skyDomeRows)};

		skyShader->SetTextureSampler("s_diffuse", 0, _skyDomeFrameBuffer->GetColorAttachment());
		skyShader->SetUniformValue("u_skyAlignment", &u_skyAlignment);
		const glm::vec4 u_skyModulate {glm::vec3(_skyTint.modulate) / 255.0f, 1.0f};
		const glm::vec4 u_skyAdd {glm::vec3(_skyTint.add) / 255.0f, 0.0f};
		skyShader->SetUniformValue("u_skyModulate", &u_skyModulate);
		skyShader->SetUniformValue("u_skyAdd", &u_skyAdd);

		L3DMeshSubmitDesc submitDesc = {};
		submitDesc.viewId = skyViewId;
		submitDesc.program = skyShader;
		submitDesc.state = k_BgfxDefaultStateInvertedZ;
		if (!desc.cullBack || underSea)
		{
			submitDesc.state &= ~BGFX_STATE_CULL_MASK;
			submitDesc.state |= BGFX_STATE_CULL_CCW;
		}
		submitDesc.modelMatrices = &modelMatrix;
		submitDesc.matrixCount = 1;
		submitDesc.isSky = true;

		if (const auto* mesh = sky.dome.has_value() ? Locator::resources::value().GetMeshes().Find(sky.dome->meshId) : nullptr)
		{
			DrawMesh(*mesh, submitDesc, 0);
		}
		DrawSun(skyViewId, *desc.frame);
		DrawMoon(skyViewId, *desc.frame);
	}
}

void Renderer::DrawPassWater(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Land);
	auto& profiler = Locator::profiler::value();
	const auto skyViewId = pass.skyViewId;
	const auto* waterShader = _shaderManager->GetShader("Water");
	auto section = profiler.BeginScoped(IsMirrorScene(desc.viewId) ? Profiler::Stage::ReflectionDrawWater
	                                                               : Profiler::Stage::MainPassDrawWater);
	if (desc.drawWater)
	{
		const auto& sea = desc.frame->sea;
		const auto& mesh = *sea.mesh;
		mesh.GetIndexBuffer().Bind(mesh.GetIndexBuffer().GetCount(), 0);
		mesh.GetVertexBuffer().Bind();
		// The sea is a backdrop, as the game draws it: over whatever was there and leaving no depth, so the land under
		// the water, blended by its coast alpha, and a vortex's funnel down through a hole in the land show over it. It
		// is one triangle over the screen, the sea's plane worked out to the horizon for each pixel.
		constexpr auto k_SeaState =
		    k_BgfxDefaultStateInvertedZ & ~(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_MASK | BGFX_STATE_CULL_MASK);
		bgfx::setState(k_SeaState);
		auto texture = Locator::resources::value().GetTextures().Handle(sea.texture);
		waterShader->SetTextureSampler("s_diffuse", 0, *texture);
		waterShader->SetTextureSampler("s_reflection", 1, sea.reflection->GetColorAttachment());
		SetSeaUniforms(*waterShader, *desc.camera);
		// The sea is drawn in the sky's pass, which keeps its order, so that what is drawn before the land (a vortex's
		// swirl) goes over the sea and under the land, as the game draws them in turn
		waterShader->Submit(static_cast<bgfx::ViewId>(skyViewId));
	}
	if (!IsMirrorScene(desc.viewId))
	{
		DrawVortexDepthWalls(desc, skyViewId);
	}
}

void Renderer::DrawPassLand(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Land);
	auto& profiler = Locator::profiler::value();
	const auto landViewId = pass.landViewId;
	const auto cameraOrigin = pass.cameraOrigin;
	const auto landSkyAndBump = pass.landSkyAndBump;
	const auto* terrainShader = _shaderManager->GetShader("Terrain");
	auto section = profiler.BeginScoped(IsMirrorScene(desc.viewId) ? Profiler::Stage::ReflectionDrawIsland
	                                                               : Profiler::Stage::MainPassDrawIsland);
	// Below High detail the sea doesn't mirror the land
	const auto& frame = *desc.frame;
	const bool landShown = !IsMirrorScene(desc.viewId) || frame.land.reflected;
	if (desc.drawIsland && landShown)
	{
		const auto& island = *desc.frame->land.island;

		const auto& textures = Locator::resources::value().GetTextures();
		auto smallBump = textures.Handle(LandIslandInterface::k_SmallBumpTextureId);
		auto smallBumpAlpha = textures.Handle(LandIslandInterface::k_SmallBumpAlphaTextureId);
		const auto& u_skyAndBump = landSkyAndBump;
		// A lake's mirror shows only the land over the lake's level, as its floor leaves out the rest
		const bool clipped = LakeMirrorSlotOf(desc.viewId).has_value();
		const glm::vec4 u_landClip {clipped ? 1.0f : 0.0f, MirrorLevelOf(desc.viewId), 0.0f, 0.0f};

		// The small bump detail fades out about a line across the ground: where the plane square to the camera's
		// view, 50 units ahead of it, meets the ground at the camera's height, or at 110.55 if the camera is higher.
		// With the player's "maximum detail" option, the line moves past the map, thus the detail shows on all the land.
		const auto cameraForward = desc.camera->GetForward();
		const glm::vec2 forwardAlongGround {cameraForward.x, cameraForward.z};
		const float forwardLength = std::max(glm::length(forwardAlongGround), 1e-4f);
		constexpr float k_SmallBumpDistance = 50.0f;
		constexpr float k_SmallBumpHighestGround = 0.67f * 165.0f;
		const float lineDistance =
		    Locator::config::value().maximumDetail
		        ? land_detail::k_MaximumDetailDepth
		        : (k_SmallBumpDistance + cameraForward.y * std::max(0.0f, cameraOrigin.y - k_SmallBumpHighestGround)) /
		              forwardLength;
		const glm::vec4 u_smallBumpLine {cameraOrigin.x, cameraOrigin.z, forwardAlongGround / forwardLength};
		const glm::vec4 u_smallBump {lineDistance, 0.0f, 0.0f, 0.0f};

		// The hand's light is in the land's own lighting, so the reflection shows it too

		// clang-format off
		// The land and its small bump detail come premultiplied over the sea
		constexpr auto k_DefaultState = 0u
			| BGFX_STATE_WRITE_MASK
			| BGFX_STATE_DEPTH_TEST_GREATER
			| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)
			| BGFX_STATE_MSAA
		;

		constexpr auto k_Discard = 0u
			| BGFX_DISCARD_INSTANCE_DATA
			| BGFX_DISCARD_INDEX_BUFFER
			| BGFX_DISCARD_TRANSFORM
			| BGFX_DISCARD_VERTEX_STREAMS
			| BGFX_DISCARD_STATE
		;
		// clang-format on

		// The snow lying on the land, as each block's texture was last painted with it, when there is its noise to draw it
		// with
		const Texture2D* paintedSnow = nullptr;
		const auto setTerrainSnow = [&]() {
			const auto& textures = Locator::resources::value().GetTextures();
			const bool snowed = paintedSnow != nullptr && textures.Contains(snow_cover::k_NoiseTextureId.value());
			const glm::vec4 u_snow {snowed ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
			terrainShader->SetUniformValue("u_snow", &u_snow);
			if (snowed)
			{
				terrainShader->SetTextureSampler("s3_paintedSnow", 3, *paintedSnow);
				terrainShader->SetTextureSampler("s12_snowNoise", 12, *textures.Handle(snow_cover::k_NoiseTextureId.value()));
			}
		};
		// What every block shares. bgfx gives a draw the uniforms set since the draw before it was submitted, and
		// they stay for the draws after it in the order the view sorts them. The blocks come the nearest first,
		// in that order in the land's own pass and sorted by their distance in the reflection's. The nearest block
		// is submitted first with all of these, so they reach every block after it; the textures stay bound from
		// one block to the next.
		const auto landTexels = LandTexelsUniform(island.GetBlockTextureSide());
		const auto setTerrainUniforms = [&]() {
			terrainShader->SetTextureSampler("s0_blockTextures", 0, island.GetBlockTextures());
			terrainShader->SetTextureSampler("s9_landLuminosity", 9, GetLandLuminosity());
			terrainShader->SetTextureSampler("s10_landColour", 10, GetLandColour());
			terrainShader->SetTextureSampler("s1_smallBumpAlpha", 1, *smallBumpAlpha);
			terrainShader->SetTextureSampler("s2_smallBump", 2, *smallBump);
			terrainShader->SetUniformValue("u_smallBumpLine", &u_smallBumpLine);
			terrainShader->SetUniformValue("u_smallBump", &u_smallBump);
			// The corners of the blocks that morph or cross-fade, as the game works them out this frame
			terrainShader->SetTextureSampler("s8_landCorners", 8, GetLandCorners());
			// The blocks' coarse textures, as their last paints made them
			if (const auto* coarseTextures = GetCoarseTextures())
			{
				terrainShader->SetTextureSampler("s11_coarseTextures", 11, *coarseTextures);
			}
			// Without pages of its own the land binds its block textures in their place, never read
			const auto* coarsePages = island.GetCoarsePages();
			terrainShader->SetTextureSampler("s15_coarsePages", 15,
			                                 coarsePages != nullptr ? *coarsePages : island.GetBlockTextures());
			SetObjectShadowUniforms(*terrainShader);
			terrainShader->SetTextureSampler("s7_landLight", 7, GetLandLightTexture());
			terrainShader->SetUniformValue("u_haze", _haze.data());
			terrainShader->SetUniformValue("u_hazeColour", &_haze[1]);
			terrainShader->SetUniformValue("u_skyAndBump", &u_skyAndBump);
			terrainShader->SetUniformValue("u_landClip", &u_landClip);
			terrainShader->SetUniformValue("u_landTexels", &landTexels);
			// The moving shadows fall on the land, not on its reflection
			SetGroundShadowUniforms(*terrainShader, desc.viewId == RenderPass::Main);
			setTerrainSnow();
		};

		// The game draws the land's blocks the nearest first, which bgfx keeps by their distance
		const auto& blocks = island.GetBlocks();
		const auto blockDepth = [&](const auto& block) {
			const auto centre = block.GetMapPosition() + glm::vec2(80.0f);
			return zsort::Depth(glm::vec3(centre.x, 0.0f, centre.y), cameraOrigin);
		};
		const ProgramUniform blockPositionUniform {*terrainShader, "u_blockPositionAndSize"};
		const ProgramUniform blockUniform {*terrainShader, "u_block"};
		const ProgramUniform blockNeighboursUniform {*terrainShader, "u_blockNeighbours"};
		const ProgramUniform coarsePageUniform {*terrainShader, "u_coarsePage"};
		const bool coarseLand = frame.land.coarse;
		const ProgramUniform vortexGroundUniform {*terrainShader, "u_vortexGround"};
		const ProgramUniform groundShadowBlockUniform {*terrainShader, "u_groundShadowBlock"};
		const bool groundShadowed = desc.viewId == RenderPass::Main;
		// An open vortex opens a hole in the land block under its middle and lays a ring on it; the last vortex on a
		// block is the one it shows
		const std::span<const ecs::systems::VortexSystemInterface::GroundMark> groundMarks = frame.land.groundMarks;
		using GroundTextures = ecs::components::Vortex::GroundTextures;
		const auto groundTexturesLoaded = [&](const GroundTextures& ground) {
			return textures.Contains(ground.hole) && textures.Contains(ground.ring);
		};
		// Every block binds the same hole and ring textures, whether a vortex marks it or not: its u_vortexGround
		// alone says whether it shows them. bgfx draws the blocks by their distance, not in the order they were
		// submitted, so a binding left over from the block submitted before would split the blocks into two sets
		// of bindings that alternate down the sorted list, and Vulkan needs a descriptor set at every change. Only
		// a block marked by a vortex of another kind (the volcano's beside a land vortex) binds its own textures.
		const auto sharedMark = std::ranges::find_if(groundMarks, [&](const auto& mark) {
			return groundTexturesLoaded(ecs::components::Vortex::GroundTexturesOf(mark.type));
		});
		const GroundTextures* sharedGround =
		    sharedMark != groundMarks.end() ? &ecs::components::Vortex::GroundTexturesOf(sharedMark->type) : nullptr;
		const auto submitBlock = [&](size_t index) {
			const auto& block = blocks[index];
			// The block's mesh and texture this frame: y how its corners morph, z its texture
			const auto detail =
			    index < _landDetail.detail.blocks.size() ? _landDetail.detail.blocks[index] : land_detail::BlockDetail {};
			const uint8_t coarserSides =
			    index < _landDetail.detail.coarserSides.size() ? _landDetail.detail.coarserSides[index] : 0;
			// The game leaves out open sea only from blocks wholly before the first line
			const bool dropOpenSea = detail.mesh == land_detail::Mesh::Full && detail.morph == land_detail::Morph::None;
			// A block of open sea only then has no triangles, and nothing to draw
			const auto triangles = block.GetTriangles(detail.mesh, coarserSides, dropOpenSea);
			if (triangles.page == nullptr)
			{
				return;
			}
			const glm::vec4 mapPositionAndSize = glm::vec4(block.GetMapPosition(), 160.0f, 160.0f);
			blockPositionUniform.Set(&mapPositionAndSize);
			// w: 1 when the block's coarse texture comes from its last paint
			const bool coarseEdges = GetCoarseTextures() != nullptr && CoarseEdgesPainted(block.GetBlockPosition());
			const glm::vec4 u_block {static_cast<float>(index), static_cast<float>(detail.morph),
			                         static_cast<float>(detail.texture), coarseEdges ? 1.0f : 0.0f};
			blockUniform.Set(&u_block);
			const glm::vec4 u_blockNeighbours =
			    index < _landDetail.neighbours.size() ? _landDetail.neighbours[index] : glm::vec4(-1.0f);
			blockNeighboursUniform.Set(&u_blockNeighbours);
			// The coarse land draws every block from the landscape file's pages, where it has them. Other blocks show
			// their square of the page until their first paint.
			glm::vec4 u_coarsePage = island.GetCoarsePageSlot(index);
			const bool hasPage = island.GetCoarsePages() != nullptr && u_coarsePage.w > 0.5f;
			u_coarsePage.w = static_cast<float>(coarse_edges::CoarseTextureOf(coarseLand, hasPage, coarseEdges));
			coarsePageUniform.Set(&u_coarsePage);
			glm::vec4 vortexGround {0.0f, 0.0f, 0.0f, -1.0f};
			const GroundTextures* blockGround = sharedGround;
			const auto mark = std::ranges::find(groundMarks | std::views::reverse, block.GetBlockPosition(),
			                                    &ecs::systems::VortexSystemInterface::GroundMark::block);
			if (mark != (groundMarks | std::views::reverse).end())
			{
				const auto& marked = ecs::components::Vortex::GroundTexturesOf(mark->type);
				if (groundTexturesLoaded(marked))
				{
					vortexGround = {mark->centre, 1.0f / (vortex::k_GroundTextureSpan * mark->baseScale),
					                static_cast<float>(mark->holeThreshold)};
					blockGround = &marked;
				}
			}
			if (blockGround != nullptr)
			{
				terrainShader->SetTextureSampler("s6_vortexHole", 6, *textures.Handle(blockGround->hole));
				terrainShader->SetTextureSampler("s13_vortexRing", 13, *textures.Handle(blockGround->ring));
			}
			vortexGroundUniform.Set(&vortexGround);
			// The moving shadows reaching the block
			const auto shadows =
			    groundShadowed && index < _groundShadowBlocks.size() ? _groundShadowBlocks[index] : glm::vec2(0.0f);
			const glm::vec4 u_groundShadowBlock {shadows, 0.0f, 0.0f};
			groundShadowBlockUniform.Set(&u_groundShadowBlock);
			block.BindVertices();
			triangles.page->Bind(triangles.count, triangles.first);
			bgfx::setState(k_DefaultState | (desc.cullBack ? BGFX_STATE_CULL_CCW : BGFX_STATE_CULL_CW), 0);
			terrainShader->Submit(static_cast<bgfx::ViewId>(landViewId), blockDepth(block), k_Discard);
		};
		if (!blocks.empty())
		{
			// Only the blocks in view of the scene's own camera are drawn, also when they are mirrored. A lake's mirror
			// has its own blocks in view.
			const bool culled = desc.viewId == RenderPass::Main || IsMirrorScene(desc.viewId);
			const auto lakeSlot = LakeMirrorSlotOf(desc.viewId);
			const auto blockInView = [&](size_t index) {
				if (lakeSlot.has_value())
				{
					const auto& inView = _lakeBlocksInView.at(*lakeSlot);
					return index < inView.size() && inView[index] != 0;
				}
				return index >= _landDetail.inView.size() || _landDetail.inView[index];
			};
			// The land's pass keeps the order the blocks come in, so they come the nearest first. Each block's depth is
			// found one time, and only the blocks that are drawn are put in order.
			std::vector<std::pair<decltype(blockDepth(blocks.front())), size_t>> order;
			order.reserve(blocks.size());
			for (size_t index = 0; index < blocks.size(); ++index)
			{
				if (!culled || blockInView(index))
				{
					order.emplace_back(blockDepth(blocks[index]), index);
				}
			}
			std::ranges::stable_sort(order, {}, [](const auto& entry) { return entry.first; });
			// The game paints a block's texture again, with the snow as it lies now, when it draws the block with that
			// texture after a request for a paint. A block drawn with its coarse texture alone does not use it. The coarse
			// land makes no block textures, so it shows the landscape file's pages with no snow.
			const bool pagesOnly = coarseLand && island.GetCoarsePages() != nullptr;
			if (!pagesOnly)
			{
				std::vector<glm::ivec2> drawnWithTexture;
				std::vector<size_t> drawnIndices;
				drawnWithTexture.reserve(order.size());
				drawnIndices.reserve(order.size());
				for (const auto& entry : order)
				{
					const auto index = entry.second;
					const bool coarseAlone = index < _landDetail.detail.blocks.size() &&
					                         _landDetail.detail.blocks[index].texture == land_detail::Texture::Coarse;
					if (!coarseAlone)
					{
						drawnWithTexture.push_back(blocks[index].GetBlockPosition());
						drawnIndices.push_back(index);
					}
				}
				paintedSnow = PaintLandSnow(drawnWithTexture);
				// The paints of this frame also paint the blocks' coarse textures, in the order from the game's camera
				PaintCoarseEdges(frame.camera != nullptr ? frame.camera->GetOrigin() : desc.camera->GetOrigin(), drawnIndices,
				                 paintedSnow);
			}
			setTerrainUniforms();
			for (const auto& entry : order)
			{
				submitBlock(entry.second);
			}
		}
		_shaderManager->DiscardBindings();
		DrawCreatureFootprints(desc);
	}
}

void Renderer::DrawPassModels(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	auto& profiler = Locator::profiler::value();
	auto section = profiler.BeginScoped(IsMirrorScene(desc.viewId) ? Profiler::Stage::ReflectionDrawModels
	                                                               : Profiler::Stage::MainPassDrawModels);
	if (desc.drawEntities)
	{
		DrawPassEntities(desc, pass);
	}

	DrawPassVegetation(desc, pass);

	if (desc.drawEntities)
	{
		DrawLightBeams(desc);
		DrawTempleExitGlow(desc);
		DrawTempleCreedShells(desc);
		DrawMistDomes(desc);
		DrawTempleText(desc);
	}

	DrawPassSprites(desc, pass);
	// In the sea's reflection the game draws the boat of the film after the mirrored land, before the hand
	if (desc.drawEntities)
	{
		DrawFilmReflections(desc);
	}
}

void Renderer::DrawPassPlacedModels(const DrawSceneDesc& desc, auto& draws, temple_room_order::Step step) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Placed);
	const auto& meshManager = Locator::resources::value().GetMeshes();
	auto& submitDesc = draws.submitDesc;
	auto& renderCtx = draws.renderCtx;
	auto& drawPlaced = draws.drawPlaced;
	// The things placed this frame. The things too far away to draw come after them. Each model starts from the
	// submit desc of the pass, thus the threads can draw the models at the same time. The draws keep the order of
	// the models. This loop loads the models, thus the threads only read them.
	struct Placed
	{
		entt::id_type meshId;
		const L3DMesh* mesh;
		const RenderContext::InstancedDrawDesc* placers;
	};
	std::vector<Placed> placed;
	placed.reserve(renderCtx.instancedDrawDescs.size());
	for (const auto& [list, placers] : renderCtx.instancedDrawDescs)
	{
		const auto meshId = list.mesh;
		if (meshId != ecs::components::Hand::k_MeshId && !placers.translucent && !placers.perEntity &&
		    temple_room_order::StepOf(placers.behindCurrentRoom, placers.translucent) == step &&
		    !(IsMirrorScene(desc.viewId) && placers.hiddenFromReflection))
		{
			placed.push_back({.meshId = meshId, .mesh = &*meshManager.Handle(meshId), .placers = &placers});
		}
	}
	EncodeInOrder(placed.size(), [&](size_t index, DrawEncoder& to) {
		const auto& [meshId, mesh, placers] = placed[index];
		L3DMeshSubmitDesc own = {};
		own.viewId = submitDesc.viewId;
		own.encoder = &to;
		own.program = submitDesc.program;
		own.state = submitDesc.state;
		drawPlaced(own, meshId, *mesh, *placers, placers->materialBlending);
	});
}

DrawnCreatures::Shape Renderer::ShapeOf(CreatureType species, bool female, const creature_morph::Morph& morph)
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto ids =
	    creature_morph::MeshesOf(species, female, morph, [&meshes](entt::id_type id) { return meshes.Contains(id); });
	return DrawnCreatures::Shape {
	    .meshes = {&*meshes.Handle(ids.evilGood), &*meshes.Handle(ids.thinFat), &*meshes.Handle(ids.weakStrong)},
	    .weights = glm::abs(glm::vec3(morph.evilGood, morph.thinFat, morph.weakStrong)),
	    .skins = {},
	    .blendSeams = Locator::config::value().blendCreatureSeams,
	};
}

void Renderer::CollectDrawnCreatures(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const
{
	auto& kept = frame.creatures;
	kept.hairShown = Locator::creatureHairSystem::has_value() && Locator::creatureHairSystem::value().IsShown();
	kept.eyeStaticScroll = Locator::creatureFizzSystem::has_value()
	                           ? std::optional(Locator::creatureFizzSystem::value().EyeStaticScroll())
	                           : std::nullopt;
	// The interface's creatures find where their bones start in the texture from the bones of the world's creatures.
	// Thus they come before the world's creatures take their copies of the bones.
	kept.interfaceCreatures.reset();
	kept.menuCreature.reset();
	if (drawDesc.drawEntities)
	{
		CollectInterfaceCreatures(kept, drawDesc);
		CollectMenuCreature(kept);
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& renderCtx = Locator::rendereringSystem::value().GetContext();
	const auto& entities = drawDesc.entities;
	for (auto& drawn : _drawnCreatures)
	{
		// The pass reads the copy of the bones that the texture of the posed bones holds
		if (drawn.firstBone.has_value())
		{
			drawn.bones = std::span<const glm::mat4>(_posedBones).subspan(*drawn.firstBone, drawn.bones.size());
		}
		for (auto& layer : drawn.spellLayers)
		{
			layer.bones = std::span<const glm::mat4>(_posedBones).subspan(layer.firstBone, drawn.bones.size());
		}
		// A copy drawn elsewhere looks as its creature does, in a pose of its own. The copy is a thing of the temple's
		// rooms.
		const bool copy = drawn.posedBy != entt::null;
		const auto poser = copy ? drawn.posedBy : drawn.entity;
		const auto& posers = copy && Locator::temple::has_value() ? Locator::temple::value().GetRooms() : entities;
		const auto* mesh = entities.TryGet<const ecs::components::Mesh>(drawn.entity);
		if (mesh == nullptr || !meshes.Contains(mesh->id) || !posers.Valid(poser))
		{
			continue;
		}
		drawn.drawn = true;
		drawn.mesh = mesh->id;
		const auto* creature = entities.TryGet<const ecs::components::Creature>(drawn.entity);
		// A copy with a shape of its own is drawn with that shape
		const auto* morph = copy ? ecs::components::ShapeOfCopy(posers, poser, entities)
		                         : entities.TryGet<const ecs::components::CreatureMorph>(drawn.entity);
		if (creature != nullptr && morph != nullptr)
		{
			drawn.shape =
			    ShapeOf(creature->species, entities.AllOf<ecs::components::FemaleCreature>(drawn.entity), morph->vertices);
			// A copy with a skin of its own, as the Creature Cave's copy has, shows that skin
			if (const auto own = copy ? _roomCreatureSkins.find(poser) : _roomCreatureSkins.end();
			    own != _roomCreatureSkins.end())
			{
				drawn.shape->skins = own->second.drawn;
			}
			else if (const auto skins = _creatureSkins.find(drawn.entity); skins != _creatureSkins.end())
			{
				drawn.shape->skins = skins->second.drawn;
			}
		}
		// The environment map belongs to the creature's own body: a copy drawn elsewhere has its own body, without it
		drawn.environmentWord = creature != nullptr && !copy ? creature->environmentMap : 0;
		// A copy shows none of its creature's frozen or fizzing look
		if (const auto* spells = posers.TryGet<const ecs::components::CreatureSpells>(poser); spells != nullptr)
		{
			drawn.spells =
			    DrawnCreatures::Spells {.fizz = spells->fizz, .freeze = spells->freeze, .staticScroll = spells->staticScroll};
		}
		const float fizz = drawn.spells.has_value() ? drawn.spells->fizz : 0.0f;
		const float freeze = drawn.spells.has_value() ? drawn.spells->freeze : 0.0f;
		if (const auto* eyes = posers.TryGet<const ecs::components::CreatureEyes>(poser); eyes != nullptr)
		{
			drawn.eyes = *eyes;
		}
		if (const auto* transform = posers.TryGet<const ecs::components::Transform>(poser); transform != nullptr)
		{
			drawn.position = transform->position;
			// The hair hangs from the body where the frame draws it. A copy draws the hair of its own, which hangs from
			// its own pose.
			drawn.hairOrigin =
			    ecs::components::DrawnTransform(*transform, entities.TryGet<const ecs::components::CreatureAnimation>(poser))
			        .position;
			if (const auto* hair = posers.TryGet<const ecs::components::CreatureHair>(poser);
			    hair != nullptr && kept.hairShown && creature_environment_map::HairShown(fizz, freeze, drawn.environmentWord))
			{
				// The copy uses the memory of a hair copy of an earlier frame when there is one
				if (!_spareCreatureHairs.empty())
				{
					drawn.hair = std::move(_spareCreatureHairs.back());
					_spareCreatureHairs.pop_back();
					*drawn.hair = *hair;
				}
				else
				{
					drawn.hair = *hair;
				}
			}
			if (const auto* glows = posers.TryGet<const ecs::components::CreatureHandGlows>(poser); glows != nullptr)
			{
				drawn.handGlows = *glows;
			}
		}
		// The sea reflects the body of the local player's creature alone
		if (!copy)
		{
			const auto position = drawn.instance < renderCtx.instanceUniforms.size()
			                          ? glm::vec3(renderCtx.instanceUniforms.at(drawn.instance).model[3])
			                          : glm::vec3(0.0f);
			drawn.mirror = CreatureMirrorSituation(drawn.entity, position, fizz);
		}
	}
	// The drawn copy takes the list. The next fill makes the list again in the memory of the list before.
	kept.creatures.swap(_drawnCreatures);
}

void Renderer::DrawPassCreatures(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Posed);
	const auto& meshManager = Locator::resources::value().GetMeshes();
	const auto translucentViewId = pass.translucentViewId;
	const auto mirroredViewId = pass.mirroredViewId;
	const auto cameraOrigin = pass.cameraOrigin;
	auto& submitDesc = draws.submitDesc;
	auto& renderCtx = draws.renderCtx;
	auto& drawingCreatures = draws.drawingCreatures;
	auto& flatReflection = draws.flatReflection;
	auto& drawInstances = draws.drawInstances;
	auto& inSegment = draws.inSegment;
	// The creatures, each posed and shaped as it is, then its eyes
	drawingCreatures = true;
	// A creature fizzing in or out of sight blends with what is behind it, but in its place among the solid
	// models: after them in this view, before all that blends, the nearest fizzing creature first. First its depth
	// alone, where the static scrolling over its skin is strong enough, then its body blended over just that
	// depth. Frozen, the ice is then added over all of its mesh where nothing nearer hides it, and lays no depth.
	// Returns the sort depth of its last pass.
	const auto drawFizzing = [&](entt::id_type meshId, const RenderContext::InstancedDrawDesc& placers, uint32_t instance,
	                             std::optional<graphics::DynamicVertexBufferHandle> instances, const EntityPose& pose,
	                             uint8_t level, glm::vec2 scroll, uint32_t depth, float freeze) {
		const auto mainState = submitDesc.state;
		submitDesc.viewId = translucentViewId;
		submitDesc.fizz =
		    L3DMeshSubmitDesc::Fizz {.pass = L3DMeshSubmitDesc::Fizz::Pass::Depth, .level = level, .scroll = scroll};
		submitDesc.state = BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_MSAA;
		submitDesc.sortDepth = depth;
		drawInstances(meshId, placers, false, instance, 1, &pose, nullptr, instances);
		submitDesc.fizz->pass = L3DMeshSubmitDesc::Fizz::Pass::Body;
		submitDesc.state =
		    BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_EQUAL | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_MSAA;
		submitDesc.sortDepth = depth > 0 ? depth - 1 : 0;
		drawInstances(meshId, placers, false, instance, 1, &pose, nullptr, instances);
		if (creature_spells::IceAlpha(freeze) > 0)
		{
			submitDesc.fizz->pass = L3DMeshSubmitDesc::Fizz::Pass::Ice;
			submitDesc.freeze = freeze;
			submitDesc.state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_GEQUAL |
			                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE) | BGFX_STATE_MSAA;
			submitDesc.sortDepth = submitDesc.sortDepth > 0 ? submitDesc.sortDepth - 1 : 0;
			drawInstances(meshId, placers, false, instance, 1, &pose, nullptr, instances);
			submitDesc.freeze = 0.0f;
		}
		const auto bodyDepth = submitDesc.sortDepth;
		submitDesc.fizz.reset();
		submitDesc.state = mainState;
		submitDesc.sortDepth = 0;
		submitDesc.viewId = desc.viewId;
		return bodyDepth;
	};
	const auto& kept = desc.frame->creatures;
	for (const auto& drawn : kept.creatures)
	{
		if (!drawn.drawn)
		{
			continue;
		}
		const auto entity = drawn.entity;
		const auto instance = drawn.instance;
		// A copy drawn elsewhere looks as its creature does, in a pose of its own
		const bool copy = drawn.posedBy != entt::null;
		const auto placers = renderCtx.instancedDrawDescs.find(RigidList(drawn.mesh));
		if (placers == renderCtx.instancedDrawDescs.end() ||
		    (IsMirrorScene(desc.viewId) && placers->second.hiddenFromReflection))
		{
			continue;
		}
		std::optional<L3DMeshSubmitDesc::MorphTargets> targets;
		if (drawn.shape.has_value())
		{
			targets = L3DMeshSubmitDesc::MorphTargets {
			    .meshes = drawn.shape->meshes,
			    .weights = drawn.shape->weights,
			    .skins = drawn.shape->skins,
			    .blendSeams = drawn.shape->blendSeams,
			};
		}
		const uint32_t environmentWord = drawn.environmentWord;
		const EntityPose pose {
		    .bones = drawn.bones,
		    .morphTargets = targets ? &*targets : nullptr,
		    .environmentMapped = creature_environment_map::DrawnWithMap(environmentWord),
		    .firstBone = drawn.firstBone,
		};
		if (pose.bones.empty())
		{
			continue;
		}
		// A copy shows none of its creature's frozen or fizzing look, and is lit by a light of its own
		const float fizz = drawn.spells.has_value() ? drawn.spells->fizz : 0.0f;
		submitDesc.modelLight = drawn.light;
		if (IsMirrorScene(desc.viewId))
		{
			// The sea reflects the body of the local player's creature alone, without its eyes or hair, whole.
			// It does so only while the creature stands low on a near land block in view, and until it has fizzed
			// a fifth of the way out.
			const auto position = instance < renderCtx.instanceUniforms.size()
			                          ? glm::vec3(renderCtx.instanceUniforms.at(instance).model[3])
			                          : glm::vec3(0.0f);
			// It shows none of the creature's frozen look. It comes after the hand and what the hand holds.
			if (!copy && drawn.MirroredAt(position.y - MirrorLevelOf(desc.viewId)))
			{
				flatReflection = FlatLook {.colour = creature_reflection::Colour(), .added = creature_reflection::Added()};
				submitDesc.iceShown = false;
				submitDesc.viewId = mirroredViewId;
				submitDesc.sortDepth = hand_reflection::SortKey(hand_reflection::MirroredThing::Creature);
				drawInstances(drawn.mesh, placers->second, placers->second.materialBlending, instance, 1, &pose);
				submitDesc.sortDepth = 0;
				submitDesc.viewId = desc.viewId;
				submitDesc.iceShown = true;
				flatReflection.reset();
			}
			submitDesc.modelLight.reset();
			continue;
		}
		uint32_t eyesSortDepth = 0;
		// The game lights the body as it poses it, with the posed models' rule, also while the body fizzes. The
		// eyes keep the usual model light.
		submitDesc.posedModelLight = true;
		if (creature_environment_map::BodyFizzes(fizz, environmentWord) && instance < renderCtx.instanceUniforms.size())
		{
			// A creature in the land's draw list takes its place in the order of the list. Any other creature
			// takes its place by its distance, after the creatures of the list.
			const auto position = glm::vec3(renderCtx.instanceUniforms.at(instance).model[3]);
			const auto rank = copy ? std::nullopt : renderCtx.fizzOrder.RankOf(entity);
			const auto depth = rank.has_value() ? graphics::fizz_draw_order::CreatureDepth(*rank)
			                                    : zsort::BeforeSorted(position, cameraOrigin);
			eyesSortDepth =
			    drawFizzing(drawn.mesh, placers->second, instance, std::nullopt, pose, creature_fizz_look::Level(fizz),
			                drawn.spells->staticScroll, depth, drawn.spells->freeze);
		}
		else if (creature_environment_map::BodyDrawn(fizz, environmentWord))
		{
			inSegment(copy ? 0 : renderCtx.fizzOrder.SegmentOf(entity), [&] {
				drawInstances(drawn.mesh, placers->second, placers->second.materialBlending, instance, 1, &pose);
			});
		}
		submitDesc.posedModelLight = false;
		// In Creature Isle, the layers of the creature spells: the copies of Fast and the shield of the Anti-Spell. Each
		// is the body again, unlit, in its own colour, with the map of the layer added over what is behind it.
		for (const auto& layer : drawn.spellLayers)
		{
			if (layer.map == nullptr || layer.alpha == 0 || layer.bones.empty())
			{
				continue;
			}
			const EntityPose layerPose {
			    .bones = layer.bones,
			    .morphTargets = pose.morphTargets,
			    .environmentMapped = true,
			    .firstBone = layer.firstBone,
			};
			const auto mainState = submitDesc.state;
			const auto mainTint = submitDesc.tint;
			const bool mainUnlit = submitDesc.unlit;
			const bool mainLandLight = submitDesc.landLightAndHaze;
			submitDesc.spellLayer =
			    L3DMeshSubmitDesc::SpellLayer {.map = layer.map, .push = layer.push, .spread = layer.spread};
			submitDesc.tint = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
			submitDesc.environmentOnlyAlpha = static_cast<float>(layer.alpha) / 255.0f;
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = layer.colour, .alpha = 1.0f};
			submitDesc.unlit = true;
			submitDesc.landLightAndHaze = false;
			submitDesc.viewId = translucentViewId;
			submitDesc.state = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_MSAA |
			                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE);
			drawInstances(drawn.mesh, placers->second, false, instance, 1, &layerPose);
			submitDesc.spellLayer.reset();
			submitDesc.environmentOnlyAlpha = 0.0f;
			submitDesc.objectLook.reset();
			submitDesc.tint = mainTint;
			submitDesc.unlit = mainUnlit;
			submitDesc.landLightAndHaze = mainLandLight;
			submitDesc.viewId = desc.viewId;
			submitDesc.state = mainState;
		}
		const float freeze = drawn.spells.has_value() ? drawn.spells->freeze : 0.0f;
		if (drawn.eyes.has_value())
		{
			DrawCreatureEyes(desc, *drawn.eyes, submitDesc, fizz, freeze, eyesSortDepth);
		}
		// In Creature Isle, the marks that a script put on the creature
		if (drawn.band.has_value())
		{
			DrawCreatureBand(*drawn.band, submitDesc);
		}
		if (!drawn.handLights.empty())
		{
			DrawCreatureHandLights(desc, drawn.handLights);
		}
		submitDesc.modelLight.reset();
		// The hair is drawn as it is until the creature has fizzed or frozen a fifth of the way, then not at all. With
		// the environment map, the hair shows at all times. The fill keeps the hair only when it shows.
		if (drawn.hair.has_value())
		{
			// The hair of a body with the environment map takes the colours of the last usual hair before it
			if (creature_environment_map::DrawnWithMap(environmentWord))
			{
				DrawEnvironmentHair(desc, entity, *drawn.hair, drawn.hairOrigin);
			}
			else
			{
				DrawCreatureHair(desc, *drawn.hair, drawn.hairOrigin);
			}
		}
		// The glows on its body, where its pose put them, each sorted at its own place
		if (drawn.handGlows.has_value() && drawn.position.has_value())
		{
			DrawCreatureHandGlows(static_cast<uint16_t>(TranslucentView(desc.viewId)), *drawn.handGlows,
			                      desc.camera->GetProjectionMatrix(), IsMirrorScene(desc.viewId), cameraOrigin);
		}
	}
	// The glows of the creed objects, which show no model of their own
	DrawCreedGlows(static_cast<uint16_t>(TranslucentView(desc.viewId)), renderCtx, desc.camera->GetProjectionMatrix(),
	               IsMirrorScene(desc.viewId), cameraOrigin);
	// The creatures that the interface shows over itself, each moved for its draw to its place before the
	// interface's own camera, in a view of their own
	if (desc.viewId == RenderPass::Main && kept.interfaceCreatures.has_value())
	{
		DrawInterfaceCreatures(*kept.interfaceCreatures,
		                       [&](entt::id_type meshId, uint32_t instance, std::span<const glm::mat4> bones,
		                           std::optional<uint32_t> firstBone, const L3DMeshSubmitDesc::MorphTargets* targets,
		                           const ecs::components::CreatureEyes* eyes) {
			                       const auto placers = renderCtx.instancedDrawDescs.find(RigidList(meshId));
			                       if (placers == renderCtx.instancedDrawDescs.end())
			                       {
				                       return;
			                       }
			                       const EntityPose pose {.bones = bones, .morphTargets = targets, .firstBone = firstBone};
			                       submitDesc.viewId = RenderPass::InterfaceCreatures;
			                       // The body takes the posed models' light, as in the world
			                       submitDesc.posedModelLight = true;
			                       drawInstances(meshId, placers->second, placers->second.materialBlending, instance, 1, &pose,
			                                     nullptr, _interfaceCreatureInstances);
			                       submitDesc.posedModelLight = false;
			                       if (eyes != nullptr)
			                       {
				                       DrawCreatureEyes(desc, *eyes, submitDesc, 0.0f, 0.0f, 0);
			                       }
			                       submitDesc.viewId = desc.viewId;
		                       });
	}
	// The creature that the main menu's tattoo editor shows, in the editor's view of its own. Its mesh can be a
	// mesh that the scene does not have, so it has an instance of its own.
	if (desc.viewId == RenderPass::Main && kept.menuCreature.has_value())
	{
		DrawMenuCreature(desc, *kept.menuCreature,
		                 [&](entt::id_type meshId, uint32_t instance, std::span<const glm::mat4> bones,
		                     std::optional<uint32_t> /*firstBone*/, const L3DMeshSubmitDesc::MorphTargets* targets,
		                     const ecs::components::CreatureEyes* eyes) {
			                 if (!_menuCreatureInstance.has_value())
			                 {
				                 return;
			                 }
			                 const RenderContext::InstancedDrawDesc placers {0, 1, false};
			                 const EntityPose pose {.bones = bones, .morphTargets = targets};
			                 submitDesc.viewId = RenderPass::MenuCreature;
			                 // The body takes the posed models' light, as in the world
			                 submitDesc.posedModelLight = true;
			                 drawInstances(meshId, placers, false, instance, 1, &pose, nullptr, _menuCreatureInstance);
			                 submitDesc.posedModelLight = false;
			                 if (eyes != nullptr)
			                 {
				                 DrawCreatureEyes(desc, *eyes, submitDesc, 0.0f, 0.0f, 0);
			                 }
			                 submitDesc.viewId = desc.viewId;
		                 });
	}
	// A warm-up draws a body of each species that is loaded, with its eyes and hair, as the first frame of a creature
	// draws them. They are drawn at no size, and cover no pixel.
	if (_warmingUp && _warmUpInstances.has_value())
	{
		const RenderContext::InstancedDrawDesc placers {0, 1, false};
		// The web game holds back the meshes of the species that are not in the world. The warm-up does not load them.
		const auto loaded = [&meshManager](entt::id_type id) { return meshManager.IsLoaded(id); };
		for (auto type = static_cast<int32_t>(CreatureType::Cow); type < static_cast<int32_t>(CreatureType::_COUNT); ++type)
		{
			const auto ids = creature_morph::MeshesOf(static_cast<CreatureType>(type), creature_morph::Morph {}, loaded);
			if (!meshManager.IsLoaded(ids.base))
			{
				continue;
			}
			const auto body = meshManager.Handle(ids.base);
			const L3DMeshSubmitDesc::MorphTargets targets {
			    .meshes = {&*meshManager.Handle(ids.evilGood), &*meshManager.Handle(ids.thinFat),
			               &*meshManager.Handle(ids.weakStrong)},
			    .weights = glm::vec3(0.0f),
			    .skins = {},
			    .blendSeams = Locator::config::value().blendCreatureSeams,
			};
			// The bones are those that the texture has first. The body covers no pixel, thus any bones do.
			const EntityPose pose {.bones = body->GetBoneMatrices(), .morphTargets = &targets, .firstBone = 0};
			if (pose.bones.empty())
			{
				continue;
			}
			// The body takes the posed models' light, as in the world, but not in the reflection
			submitDesc.posedModelLight = !IsMirrorScene(desc.viewId);
			drawInstances(ids.base, placers, false, 0, 1, &pose, nullptr, *_warmUpInstances);
			// And fizzing, as it comes into sight
			if (!IsMirrorScene(desc.viewId))
			{
				drawFizzing(ids.base, placers, 0, *_warmUpInstances, pose, creature_fizz_look::Level(warm_up::k_CreatureFizz),
				            glm::vec2(0.0f), 0, warm_up::k_CreatureFreeze);
			}
			submitDesc.posedModelLight = false;
		}
		if (!IsMirrorScene(desc.viewId))
		{
			ecs::components::CreatureEyes eyes;
			eyes.drawn.at(0) = {.eyeball = glm::mat4(0.0f), .eyelid = glm::mat4(0.0f)};
			DrawCreatureEyes(desc, eyes, submitDesc, 0.0f, 0.0f, 0);
			DrawCreatureEyes(desc, eyes, submitDesc, warm_up::k_CreatureFizz, 0.0f, 0);
			ecs::components::CreatureHair hair;
			hair.groups.push_back({.strands = {{.positions = {glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)}, .velocities = {}}},
			                       .colour = glm::ivec3(0),
			                       .halfWidth = 0.0f,
			                       .textured = true});
			DrawCreatureHair(desc, hair, glm::vec3(0.0f));
		}
	}
	drawingCreatures = false;
}

void Renderer::DrawPassAnimals(const DrawSceneDesc& desc, auto& draws) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Posed);
	auto& submitDesc = draws.submitDesc;
	auto& renderCtx = draws.renderCtx;
	auto& drawInstances = draws.drawInstances;
	auto& inSegment = draws.inSegment;
	auto& inSegments = draws.inSegments;
	auto& mirroredWithHand = draws.mirroredWithHand;
	auto& drawAnimal = draws.drawAnimal;
	auto& drawVillager = draws.drawVillager;
	auto& drawPosedStill = draws.drawPosedStill;
	auto& drawDrawnPosedStills = draws.drawDrawnPosedStills;
	// The animals of a model drawn at once, in their light: the brightest of the land's, or white
	for (const auto& [meshId, group] : _animalBoneGroups)
	{
		const auto placers = renderCtx.instancedDrawDescs.find(RigidList(meshId));
		if (placers == renderCtx.instancedDrawDescs.end() ||
		    (IsMirrorScene(desc.viewId) && placers->second.hiddenFromReflection))
		{
			continue;
		}
		glm::vec3 colour(255.0f);
		if (group.brightestLand && _landLightTable)
		{
			const auto texel = _landLightTable->GetTexels().back();
			colour = glm::vec3(static_cast<float>(texel & 0xFFu), static_cast<float>((texel >> 8) & 0xFFu),
			                   static_cast<float>((texel >> 16) & 0xFFu));
		}
		// Lit by the land where each stands, as other things are, they take no colour of their own
		if (!group.landWhereItStands)
		{
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = colour, .alpha = 1.0f};
		}
		inSegments(placers->second, [&](uint32_t first, uint32_t count) {
			// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the lambda uses values set before the call
			drawInstances(meshId, placers->second, placers->second.materialBlending, first, count, nullptr, nullptr,
			              std::nullopt, &group);
		});
		submitDesc.objectLook.reset();
		submitDesc.boneTexture = nullptr;
	}
	drawDrawnPosedStills(false);
	const auto& looks = desc.frame->entityLooks;
	for (size_t index = 0; index < renderCtx.entityDraws.size() && index < looks.size(); ++index)
	{
		const auto& [entity, instance] = renderCtx.entityDraws[index];
		if (mirroredWithHand(instance))
		{
			continue;
		}
		const auto& look = looks[index];
		inSegment(renderCtx.fizzOrder.SegmentOf(entity), [&] {
			// NOLINTNEXTLINE(clang-analyzer-core.NullDereference): the lambda uses values set before the call
			drawAnimal(look, instance, false);
			drawVillager(look, instance);
			drawPosedStill(look, instance, false);
		});
	}
}

void Renderer::DrawPassMirroredHeld(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Posed);
	const auto mirroredViewId = pass.mirroredViewId;
	auto& submitDesc = draws.submitDesc;
	auto& renderCtx = draws.renderCtx;
	auto& heldReflection = draws.heldReflection;
	auto& drawInstances = draws.drawInstances;
	auto& drawAnimal = draws.drawAnimal;
	auto& drawVillager = draws.drawVillager;
	auto& drawPosedStill = draws.drawPosedStill;
	auto& handReflected = draws.handReflected;
	// The game mirrors what the hand holds just after the hand, flat in the light that it kept
	if (mirroredViewId != desc.viewId && handReflected)
	{
		submitDesc.viewId = mirroredViewId;
		submitDesc.sortDepth = hand_reflection::SortKey(hand_reflection::MirroredThing::Held);
		for (const auto& held : renderCtx.inHandDraws)
		{
			heldReflection = held.heldLight;
			const auto posed = std::ranges::find(renderCtx.entityDraws, held.entity, &RenderContext::EntityDraw::entity);
			if (posed != renderCtx.entityDraws.end())
			{
				const auto index = static_cast<size_t>(std::distance(renderCtx.entityDraws.begin(), posed));
				if (index < desc.frame->entityLooks.size())
				{
					const auto& look = desc.frame->entityLooks[index];
					drawAnimal(look, held.instance, false);
					drawVillager(look, held.instance);
					drawPosedStill(look, held.instance, false);
				}
				continue;
			}
			const auto placers = renderCtx.instancedDrawDescs.find(RigidList(held.mesh));
			if (placers != renderCtx.instancedDrawDescs.end() && held.instance >= placers->second.offset &&
			    held.instance < placers->second.offset + placers->second.filled)
			{
				drawInstances(held.mesh, placers->second, placers->second.translucent || placers->second.materialBlending,
				              held.instance, 1);
			}
		}
		heldReflection.reset();
		submitDesc.sortDepth = 0;
		submitDesc.viewId = desc.viewId;
	}
}

void Renderer::DrawPassPaletteVillagers(const DrawSceneDesc& desc, auto& draws) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Posed);
	auto& renderCtx = draws.renderCtx;
	auto& drawInstances = draws.drawInstances;
	auto& inSegments = draws.inSegments;
	// The villagers, a draw for each of their meshes, each instance posed by its own bones in the bone palette
	if (renderCtx.bonePaletteTexture)
	{
		const EntityPose palettePose {.bones = {}, .morphTargets = nullptr, .bonePalette = true};
		for (const auto& [list, placers] : renderCtx.instancedDrawDescs)
		{
			const auto meshId = list.mesh;
			if (placers.bonePalette && placers.filled > 0 && !(IsMirrorScene(desc.viewId) && placers.hiddenFromReflection))
			{
				inSegments(placers, [&](uint32_t first, uint32_t count) {
					// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the lambda uses values set before the call
					drawInstances(meshId, placers, placers.materialBlending, first, count, &palettePose);
				});
			}
		}
	}
}

void Renderer::DrawPassTranslucent(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Translucent);
	const auto& meshManager = Locator::resources::value().GetMeshes();
	const auto translucentViewId = pass.translucentViewId;
	const auto cameraOrigin = pass.cameraOrigin;
	auto& submitDesc = draws.submitDesc;
	auto& renderCtx = draws.renderCtx;
	auto& drawInstances = draws.drawInstances;
	auto& mirroredWithHand = draws.mirroredWithHand;
	auto& instanceSeen = draws.instanceSeen;
	auto& drawPartialBuild = draws.drawPartialBuild;
	auto& drawAnimal = draws.drawAnimal;
	auto& drawPosedStill = draws.drawPosedStill;
	auto& drawDrawnPosedStills = draws.drawDrawnPosedStills;
	auto& drawHeld = draws.drawHeld;
	auto& drawRootsPiles = draws.drawRootsPiles;
	const auto& looks = desc.frame->entityLooks;
	// The translucent meshes blend over the opaque ones, each in its own place in the sort
	submitDesc.viewId = translucentViewId;
	// A thing that the game draws at once comes at its place in the land's draw list, before every sorted thing. The
	// copy of a scaffold at its yard place comes by the key of its workshop. Any other thing comes by the key of a placed
	// model at its place.
	const auto blendDepth = [&renderCtx, cameraOrigin](uint32_t instance) {
		if (const auto atOnce = renderCtx.atOnceInstances.find(instance); atOnce != renderCtx.atOnceInstances.end())
		{
			return renderCtx.fizzOrder.AtOnceDepth(atOnce->second);
		}
		if (const auto sortPoint = renderCtx.sortPoints.find(instance); sortPoint != renderCtx.sortPoints.end())
		{
			return zsort::YardCopyDepth(sortPoint->second.point, cameraOrigin);
		}
		return zsort::ModelDepth(glm::vec3(renderCtx.instanceUniforms.at(instance).model[3]), cameraOrigin);
	};
	// The things fading out in the distance, each blended by its alpha in its own place in the sort: the
	// villagers posed from the bone palette, the things posed one by one with them
	{
		const DrawGroupScope fadingGroup(_shaderManager->GetMainEncoder(), DrawGroup::Fading);
		const EntityPose palettePose {.bones = {}, .morphTargets = nullptr, .bonePalette = true};
		const auto drawFading = [&](entt::id_type meshId, const RenderContext::InstancedDrawDesc& placers, uint32_t instance) {
			submitDesc.sortDepth = blendDepth(instance);
			if (placers.partsByLevel)
			{
				submitDesc.detailLevel = renderCtx.instanceLevels.at(instance);
			}
			// The second draw of a felled tree passes the depth test at the depth of the first, as the game's draws of
			// the same model at the same place do
			const auto state = submitDesc.state;
			if (renderCtx.drawnOverInstances.contains(instance))
			{
				submitDesc.state = (state & ~BGFX_STATE_DEPTH_TEST_MASK) | BGFX_STATE_DEPTH_TEST_GEQUAL;
			}
			drawInstances(meshId, placers, false, instance, 1, placers.bonePalette ? &palettePose : nullptr);
			submitDesc.state = state;
			submitDesc.detailLevel = 1;
		};
		// The copies at the yard places of a workshop have one depth. They come after the other fading things, in the
		// order of the scaffold list, because the view keeps the submit order of equal depths.
		std::vector<std::tuple<uint64_t, InstanceListKey, uint32_t>> yardCopies;
		for (const auto& [list, placers] : renderCtx.fadingDrawDescs)
		{
			const auto meshId = list.mesh;
			if (placers.filled == 0 || (IsMirrorScene(desc.viewId) && placers.hiddenFromReflection) ||
			    !meshManager.Contains(meshId) || (placers.bonePalette && !renderCtx.bonePaletteTexture) ||
			    (placers.perEntity && !placers.bonePalette))
			{
				continue;
			}
			for (uint32_t instance = placers.offset; instance < placers.offset + placers.filled; ++instance)
			{
				if (mirroredWithHand(instance) || !instanceSeen(*meshManager.Handle(meshId), placers, instance))
				{
					continue;
				}
				if (const auto sortPoint = renderCtx.sortPoints.find(instance); sortPoint != renderCtx.sortPoints.end())
				{
					yardCopies.emplace_back(sortPoint->second.order, list, instance);
					continue;
				}
				drawFading(meshId, placers, instance);
			}
		}
		std::ranges::sort(yardCopies);
		for (const auto& [order, list, instance] : yardCopies)
		{
			drawFading(list.mesh, renderCtx.fadingDrawDescs.at(list), instance);
		}
		for (const auto& build : renderCtx.partialBuilds)
		{
			if (build.fading && build.instance < renderCtx.partialBuildInstances.size())
			{
				submitDesc.sortDepth = renderCtx.fizzOrder.AtOnceDepth(build.listPlace);
				drawPartialBuild(build);
			}
		}
		drawDrawnPosedStills(true);
		for (size_t index = 0; index < renderCtx.entityDraws.size() && index < looks.size(); ++index)
		{
			const auto instance = renderCtx.entityDraws[index].instance;
			if (instance < renderCtx.instanceUniforms.size() && !mirroredWithHand(instance))
			{
				submitDesc.sortDepth =
				    zsort::ModelDepth(glm::vec3(renderCtx.instanceUniforms.at(instance).model[3]), cameraOrigin);
				drawPosedStill(looks[index], instance, true);
			}
		}
	}
	drawHeld(true);
	drawRootsPiles(true);
	// The souls of the dead rising or sinking, each white and see-through, posed by its own clip; the sea doesn't
	// reflect them
	if (!IsMirrorScene(desc.viewId))
	{
		for (const auto& soul : renderCtx.soulDraws)
		{
			if (!meshManager.Contains(soul.meshId) || soul.instance >= renderCtx.soulInstances.size())
			{
				continue;
			}
			const RenderContext::InstancedDrawDesc placers {soul.instance, 1, false};
			const EntityPose soulPose {.bones = soul.bones, .morphTargets = nullptr};
			// A soul is a model that moves by its bones, so its sort uses the key of a placed model
			submitDesc.sortDepth =
			    zsort::ModelDepth(glm::vec3(renderCtx.soulInstances.at(soul.instance).model[3]), cameraOrigin);
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = glm::vec3(255.0f), .alpha = soul.alpha};
			drawInstances(soul.meshId, placers, true, soul.instance, 1, &soulPose, nullptr, renderCtx.soulInstanceBuffer);
			submitDesc.objectLook.reset();
		}
	}
	// Each thing that is posed by itself (an animal, a villager or posed scenery) is drawn above, in its own pose.
	// It is not drawn here, because it would show again in the model's own pose.
	DrawPassBlendedPlaced(desc, draws, temple_room_order::Step::CurrentRoomBlended, blendDepth);
	for (size_t index = 0; index < renderCtx.entityDraws.size() && index < looks.size(); ++index)
	{
		const auto instance = renderCtx.entityDraws[index].instance;
		if (instance < renderCtx.instanceUniforms.size() && !mirroredWithHand(instance))
		{
			submitDesc.sortDepth = blendDepth(instance);
			drawAnimal(looks[index], instance, true);
		}
	}
	// A warm-up draws each model of the land once in each way that the frames draw it: solid as it is placed, blended
	// by its materials and fading by its alpha. It draws them at no size, and covers no pixel. Thus a model that
	// comes into sight or fades out later makes no pipeline then.
	if (_warmingUp && _warmUpInstances.has_value())
	{
		const EntityPose palettePose {.bones = {}, .morphTargets = nullptr, .bonePalette = true};
		const auto warmUpModel = [&](entt::id_type meshId, RenderContext::InstancedDrawDesc placers) {
			if (meshId == ecs::components::Hand::k_MeshId || !meshManager.Contains(meshId) ||
			    (IsMirrorScene(desc.viewId) && placers.hiddenFromReflection))
			{
				return;
			}
			const auto* pose = placers.bonePalette ? &palettePose : nullptr;
			placers.instanceAlpha = false;
			submitDesc.viewId = desc.viewId;
			drawInstances(meshId, placers, placers.materialBlending, 0, 1, pose, nullptr, *_warmUpInstances);
			submitDesc.viewId = translucentViewId;
			drawInstances(meshId, placers, true, 0, 1, pose, nullptr, *_warmUpInstances);
			placers.instanceAlpha = true;
			drawInstances(meshId, placers, false, 0, 1, pose, nullptr, *_warmUpInstances);
			// The second draw of a felled tree, which passes the depth test at the same depth, standing and fading. Only
			// the tree models have parts that differ by detail, and a felled tree has a tree model.
			if (placers.partsByLevel)
			{
				const auto state = submitDesc.state;
				submitDesc.state = (state & ~BGFX_STATE_DEPTH_TEST_MASK) | BGFX_STATE_DEPTH_TEST_GEQUAL;
				drawInstances(meshId, placers, false, 0, 1, pose, nullptr, *_warmUpInstances);
				placers.instanceAlpha = false;
				submitDesc.viewId = desc.viewId;
				drawInstances(meshId, placers, placers.materialBlending, 0, 1, pose, nullptr, *_warmUpInstances);
				submitDesc.state = state;
			}
		};
		for (const auto& [list, placers] : renderCtx.instancedDrawDescs)
		{
			const auto meshId = list.mesh;
			warmUpModel(meshId, placers);
		}
		for (const auto& [list, placers] : renderCtx.fadingDrawDescs)
		{
			const auto meshId = list.mesh;
			warmUpModel(meshId, placers);
		}
		// And each building part built, both standing and fading
		for (auto build : renderCtx.partialBuilds)
		{
			for (const bool fading : {false, true})
			{
				build.fading = fading;
				submitDesc.viewId = fading ? translucentViewId : desc.viewId;
				drawPartialBuild(build, *_warmUpInstances);
			}
		}
	}
	submitDesc.viewId = desc.viewId;
	submitDesc.sortDepth = 0;
}

void Renderer::DrawPassBlendedPlaced(const DrawSceneDesc& desc, auto& draws, temple_room_order::Step step,
                                     const auto& sortDepthOf) const
{
	const auto& meshManager = Locator::resources::value().GetMeshes();
	auto& submitDesc = draws.submitDesc;
	auto& drawInstances = draws.drawInstances;
	auto& mirroredWithHand = draws.mirroredWithHand;
	auto& instanceSeen = draws.instanceSeen;
	for (const auto& [list, placers] : draws.renderCtx.instancedDrawDescs)
	{
		const auto meshId = list.mesh;
		if (graphics::posed_draws::BlendedPassDrawsAllPlaced({.translucent = placers.translucent,
		                                                      .perEntity = placers.perEntity,
		                                                      .hand = meshId == ecs::components::Hand::k_MeshId}) &&
		    temple_room_order::StepOf(placers.behindCurrentRoom, placers.translucent) == step &&
		    !(IsMirrorScene(desc.viewId) && placers.hiddenFromReflection))
		{
			for (uint32_t instance = placers.offset; instance < placers.offset + placers.filled; ++instance)
			{
				if (mirroredWithHand(instance) || !instanceSeen(*meshManager.Handle(meshId), placers, instance))
				{
					continue;
				}
				submitDesc.sortDepth = sortDepthOf(instance);
				drawInstances(meshId, placers, true, instance, 1);
			}
		}
	}
}

void Renderer::DrawPassOtherTempleRooms(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Translucent);
	// The game draws the other rooms after the whole room that the player is in, and before the hand
	if (!pass.inTemple)
	{
		return;
	}
	DrawPassPlacedModels(desc, draws, temple_room_order::Step::OtherRoomsSolid);
	// The temple draws in the order of the submits, so the depth of the sort has no effect
	draws.submitDesc.viewId = pass.translucentViewId;
	DrawPassBlendedPlaced(desc, draws, temple_room_order::Step::OtherRoomsBlended, [](uint32_t) { return uint32_t {0}; });
	draws.submitDesc.viewId = desc.viewId;
	draws.submitDesc.sortDepth = 0;
}

void Renderer::DrawPassEffects(const DrawSceneDesc& desc) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Effects);
	// The main room's pool, the map over it and its markers, ahead of the hand, whose faded wrist they show
	// through
	DrawTemplePool(desc);
	DrawTempleMap(desc);
	DrawTempleMapMarkers(desc);
	DrawCaveTrophies(desc);
	DrawCaveSeeds(desc);
	DrawMapSpellSeeds(desc);
	DrawGroundBlobs(desc);
	DrawFarVillagerSmudges(desc);
	DrawVillagerEyes(desc);
	// The land draws the columns over the temples, then the rings on the water, then the ghosts of the things that went,
	// then the objects of its draw list. Each object draws its parts in turn: its models, the effects that it draws and
	// its other parts. The turns of the draws give this order to the draws at an equal key, whatever the order that they
	// are submitted in here.
	GiveListedTurns(desc);
	DrawTempleColumns(desc);
	DrawWaterRings(desc);
	DrawDestructionGhosts(desc);
	DrawParticles(desc, particles::draw::DrawStage::ListedObjects);
	DrawRewardSeeds(desc);
	DrawGlobes(desc);
	DrawIconSeeds(desc);
	DrawScrollBeams(desc);
	DrawIconPulses(desc);
	DrawKnockReadout(desc);
	DrawChimneySmoke(desc);
	// After the list the land draws the puffs of smoke and dust, the light of the opening, the wake of the boat, the
	// ripples of the influence border and the learning marks: the words of each mark at once, then its bulb at once, then
	// its glow into the sort.
	DrawParticles(desc, particles::draw::DrawStage::DustPuffs);
	DrawIntroLight(desc);
	DrawParticles(desc, particles::draw::DrawStage::Boat);
	DrawInfluenceRipples(desc);
	DrawLearningBulbs(desc);
	SubmitWorldLabels(desc, WorldLabelGroup::LearningWords);
	DrawParticles(desc, particles::draw::DrawStage::LearningMarks);
	// The mists blend over the rest, the farthest first. The game adds them to its sort as it draws the land, before
	// the hand and the particles, so a mist comes before them at an equal distance.
	DrawMists(desc);
	DrawScriptLights(desc);
	// The game adds the leashes to its sort after the land's draw
	DrawLeashes(desc);
	// In the temple the border shows on the map of the main room. The land's border comes at the end of the pass.
	if (desc.frame->templeActive)
	{
		DrawInfluenceBorder(desc);
	}
}

void Renderer::GiveListedTurns(const DrawSceneDesc& desc) const
{
	using listed_draw_order::AfterEffect;
	using listed_draw_order::BeforeEffect;
	using listed_draw_order::Key;
	using listed_draw_order::Source;
	auto& turns = _listedTurns;
	turns.Clear();
	const auto& effects = desc.frame->effects;
	const auto& groups = effects.particles.groups;
	for (uint32_t i = 0; i < groups.size(); ++i)
	{
		const auto& group = groups[i];
		if (group.stage == particles::draw::DrawStage::ListedObjects)
		{
			turns.Add(group.drawer == particles::draw::Drawer::ListedObject
			              ? listed_draw_order::EffectKey(group.place)
			              : Key(listed_draw_order::k_NotListed, listed_draw_order::Effect(0)),
			          Source::ParticleGroup, i);
		}
	}
	// A chest draws its seed, then its dust
	for (uint32_t i = 0; i < effects.rewardSeeds.size(); ++i)
	{
		turns.Add(Key(effects.rewardSeeds[i].listPlace, BeforeEffect(0)), Source::RewardSeed, i);
	}
	// A globe draws its dome, then its seed, the effect of its seed and the rings of its power-up
	for (uint32_t i = 0; i < effects.globes.size(); ++i)
	{
		const auto place = effects.globes[i].listPlace;
		turns.Add(Key(place, BeforeEffect(0, 0)), Source::GlobeDome, i);
		turns.Add(Key(place, BeforeEffect(0, 1)), Source::GlobeSeed, i);
		turns.Add(Key(place, AfterEffect(0)), Source::GlobeRings, i);
	}
	// An icon draws its seed, the effect of its seed, the rings of its power-up, its ring of light and its pulse
	for (uint32_t i = 0; i < effects.iconSeeds.size(); ++i)
	{
		const auto& icon = effects.iconSeeds[i];
		turns.Add(Key(icon.listPlace, BeforeEffect(icon.slot)), Source::IconSeed, i);
		turns.Add(Key(icon.listPlace, AfterEffect(icon.slot)), Source::IconRings, i);
	}
	for (uint32_t i = 0; i < effects.iconPulses.size() && i < effects.iconPulsePlaces.size(); ++i)
	{
		turns.Add(Key(effects.iconPulsePlaces[i], AfterEffect(effects.iconPulses[i].ringSlot)), Source::IconPulse, i);
	}
	// A scroll draws its beam, then its glints and its active effect
	for (uint32_t i = 0; i < effects.scrollBeams.size(); ++i)
	{
		turns.Add(Key(effects.scrollBeams[i].listPlace, BeforeEffect(0)), Source::ScrollBeam, i);
	}
	// A house draws its fire, then the smoke of its chimney, then its read-out. A creature draws its smoke last.
	for (uint32_t i = 0; i < effects.chimneySmokePlaces.size() && i < effects.chimneySmokeSteps.size(); ++i)
	{
		turns.Add(Key(effects.chimneySmokePlaces[i], effects.chimneySmokeSteps[i]), Source::ChimneySmoke, i);
	}
	for (uint32_t i = 0; i < effects.knockRows.size(); ++i)
	{
		turns.Add(Key(effects.knockRows[i].listPlace, AfterEffect(0, 1)), Source::KnockReadout, i);
	}
	using listed_draw_order::BeforeList;
	using listed_draw_order::TurnBeforeList;
	const auto firstTurn = _submitOrder + 1;
	_templeColumnsTurn = TurnBeforeList(firstTurn, BeforeList::TempleColumns);
	_waterRingsTurn = TurnBeforeList(firstTurn, BeforeList::WaterRings);
	_ghostsTurn = TurnBeforeList(firstTurn, BeforeList::Ghosts);
	_afterListTurn = turns.Give(firstTurn + listed_draw_order::k_TurnsBeforeList);
	_submitOrder = _afterListTurn;
	TakeTurn(_afterListTurn);
}

void Renderer::TakeTurn(uint32_t turn, bgfx::Encoder* encoder) const
{
	(encoder != nullptr ? encoder : _shaderManager->GetMainEncoder().encoder)->setSubmitOrder(turn);
}

void Renderer::TakeListedTurn(listed_draw_order::Source source, uint32_t index, bgfx::Encoder* encoder) const
{
	TakeTurn(_listedTurns.TurnOf(source, index), encoder);
}

void Renderer::EndListedTurns() const
{
	TakeTurn(++_submitOrder);
}

void Renderer::DrawPassEffectsAfterParticles(const DrawSceneDesc& desc) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Effects);
	// The game adds these to its sort after the particles. Thus at an equal distance each comes after the things before it.
	using effects_after_particles::Step;
	for (const auto step : effects_after_particles::k_Order)
	{
		if (const auto labels = effects_after_particles::LabelsOf(step); labels.has_value())
		{
			SubmitWorldLabels(desc, *labels);
			continue;
		}
		switch (step)
		{
		case Step::ShieldDomes:
			DrawShieldDomes(desc);
			break;
		case Step::TownColumns:
			DrawTownColumns(desc);
			break;
		case Step::Rain:
			DrawRain(desc);
			break;
		case Step::Snowfall:
			DrawSnowfall(desc);
			break;
		case Step::TribalPowerNames:
			DrawTribalPower(desc);
			break;
		default:
			break;
		}
	}
}

void Renderer::SubmitWorldLabels(const DrawSceneDesc& desc, WorldLabelGroup group) const
{
	// Only the main pass shows the labels
	if (desc.viewId == RenderPass::Main && desc.submitWorldLabels)
	{
		desc.submitWorldLabels(group);
	}
}

void Renderer::DrawPassHand(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const
{
	const auto& meshManager = Locator::resources::value().GetMeshes();
	const auto translucentViewId = pass.translucentViewId;
	const auto mirroredViewId = pass.mirroredViewId;
	const auto cameraOrigin = pass.cameraOrigin;
	auto& submitDesc = draws.submitDesc;
	auto& renderCtx = draws.renderCtx;
	auto& flatReflection = draws.flatReflection;
	auto& drawInstances = draws.drawInstances;
	// The game mirrors the hand in the sea while the hand shows, wherever it is: in one flat grey, with no light
	// and no glow, and only its front faces. Its texture alone gives its alpha.
	if (const auto hand = renderCtx.instancedDrawDescs.find(RigidList(ecs::components::Hand::k_MeshId));
	    mirroredViewId != desc.viewId && desc.drawHand && hand != renderCtx.instancedDrawDescs.end() &&
	    !hand->second.hiddenFromReflection &&
	    hand_reflection::Shown(hand->second.count > 0, meshManager.Contains(hand->first.mesh)))
	{
		// L3D meshes face clockwise, which the mirrored reflection pass and a mirrored hand each turn around
		const bool facesTurned = hand_faces::FacesTurned(desc.cullBack, renderCtx.handMirrored);
		const auto opaqueState = submitDesc.state;
		submitDesc.viewId = mirroredViewId;
		submitDesc.sortDepth = hand_reflection::SortKey(hand_reflection::MirroredThing::Hand);
		submitDesc.state = (opaqueState & ~BGFX_STATE_CULL_MASK) | (facesTurned ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW);
		auto mirrored = hand->second;
		mirrored.additiveShare.reset();
		mirrored.instanceAlpha = false;
		const auto handMorph = HandMorphTargets();
		flatReflection = FlatLook {.colour = hand_reflection::Colour(), .added = hand_reflection::Added()};
		drawInstances(hand->first.mesh, mirrored, true, mirrored.offset, mirrored.count, nullptr,
		              handMorph ? &*handMorph : nullptr);
		flatReflection.reset();
		submitDesc.state = opaqueState;
		submitDesc.viewId = desc.viewId;
		submitDesc.sortDepth = 0;
	}
	// The game draws the hand after the rest of the scene, blended by its translucent texture. Its material
	// shows only the front faces, so the inside of the hand never shows through it.
	// The game's reflection of the main room has no hand in it
	if (const auto hand = renderCtx.instancedDrawDescs.find(RigidList(ecs::components::Hand::k_MeshId));
	    mirroredViewId == desc.viewId && desc.drawHand && hand != renderCtx.instancedDrawDescs.end() &&
	    !(IsMirrorScene(desc.viewId) && hand->second.hiddenFromReflection))
	{
		// L3D meshes face clockwise, which the mirrored reflection pass and a mirrored hand each turn around
		const bool facesTurned = hand_faces::FacesTurned(desc.cullBack, renderCtx.handMirrored);
		// It takes its place in the sort by where it is
		submitDesc.viewId = translucentViewId;
		if (hand->second.count > 0)
		{
			const auto position = glm::vec3(renderCtx.instanceUniforms.at(hand->second.offset).model[3]);
			submitDesc.sortDepth = zsort::Depth(position, cameraOrigin);
		}
		const auto cullFront = facesTurned ? BGFX_STATE_CULL_CCW : BGFX_STATE_CULL_CW;
		const auto cullBack = facesTurned ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW;
		const auto opaqueState = submitDesc.state;
		const auto handMorph = HandMorphTargets();
		const auto* morph = handMorph ? &*handMorph : nullptr;

		// The game lights the hand as it poses it, with the posed models' rule rather than the usual model light
		submitDesc.posedModelLight = true;
		const auto outsideState = [opaqueState](uint64_t cull) { return (opaqueState & ~BGFX_STATE_CULL_MASK) | cull; };
		// The glow is added over the hand without writing depth
		const auto glowState = [opaqueState](uint64_t cull) {
			constexpr uint64_t k_Kept = ~(BGFX_STATE_CULL_MASK | BGFX_STATE_WRITE_Z | BGFX_STATE_WRITE_A |
			                              BGFX_STATE_DEPTH_TEST_MASK | BGFX_STATE_BLEND_MASK);
			return (opaqueState & k_Kept) | BGFX_STATE_DEPTH_TEST_GEQUAL |
			       BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE) | cull;
		};
		submitDesc.state = outsideState(cullBack);
		drawInstances(hand->first.mesh, hand->second, true, hand->second.offset, hand->second.count, nullptr, morph);
		// Holding a miracle, the game draws the hand once more over itself: the same hand at the same depth, in the
		// flow's sheet and its player's colour, shaded as it is posed and added over it without writing depth
		if (const auto glow = HandGlowOf(desc))
		{
			auto glowPlacers = hand->second;
			glowPlacers.uvOffset = glow->uvOffset;
			glowPlacers.additiveShare.reset();
			glowPlacers.instanceAlpha = false;
			submitDesc.state = glowState(cullBack);
			// The glow has the depth of the hand. The view keeps the draws of one depth in the order that they come, thus the
			// glow comes just after the hand, and before the particles that the game draws after the hand.
			submitDesc.skinTexture = &glow->flow->GetNativeHandle();
			submitDesc.uvScale = glow->uvScale;
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = glow->colour, .alpha = glow->alpha};
			// Nothing of it is left out by its alpha
			submitDesc.alphaThreshold = 0.0f;
			drawInstances(hand->first.mesh, glowPlacers, false, glowPlacers.offset, glowPlacers.count, nullptr, morph);
			submitDesc.alphaThreshold.reset();
			submitDesc.objectLook.reset();
			submitDesc.uvScale = 1.0f;
			submitDesc.skinTexture = nullptr;
		}
		// Then the bands and the bracelets of a miracle in the hand, at the place of the hand
		if (hand->second.count > 0)
		{
			DrawHandMiracleBands(desc, submitDesc.sortDepth);
		}
		// A warm-up draws the hand again at no size in each other way that the frames draw it: turned round, as a
		// mirrored hand is, and glowing with a miracle
		if (_warmingUp && _warmUpInstances.has_value())
		{
			auto hidden = hand->second;
			hidden.additiveShare.reset();
			hidden.instanceAlpha = false;
			for (const auto cull : {cullBack, cullFront})
			{
				submitDesc.state = outsideState(cull);
				drawInstances(hand->first.mesh, hidden, true, 0, 1, nullptr, morph, *_warmUpInstances);
				submitDesc.state = glowState(cull);
				drawInstances(hand->first.mesh, hidden, false, 0, 1, nullptr, morph, *_warmUpInstances);
			}
		}
		submitDesc.posedModelLight = false;
		submitDesc.state = opaqueState;
		submitDesc.viewId = desc.viewId;
		submitDesc.sortDepth = 0;
	}
}

void Renderer::DrawPassDebugLines(const DrawSceneDesc& desc, auto& draws) const
{
	const auto* debugShader = _shaderManager->GetShader("DebugLine");
	const auto* debugShaderInstanced = _shaderManager->GetShader("DebugLineInstanced");
	auto& renderCtx = draws.renderCtx;
	// Debug
	if (desc.viewId == graphics::RenderPass::Main)
	{
		if (renderCtx.boundingBox)
		{
			const auto boundBoxOffset = static_cast<uint32_t>(renderCtx.instanceUniforms.size() / 2);
			const auto boundBoxCount = static_cast<uint32_t>(renderCtx.instanceUniforms.size() / 2);
			renderCtx.boundingBox->GetVertexBuffer().Bind();
			bgfx::setInstanceDataBuffer(toBgfx(renderCtx.instanceUniformBuffer), boundBoxOffset, boundBoxCount);
			bgfx::setState(k_BgfxDefaultStateInvertedZ | BGFX_STATE_PT_LINES);
			debugShaderInstanced->Submit(static_cast<bgfx::ViewId>(desc.viewId));
		}
		if (renderCtx.footpaths)
		{
			renderCtx.footpaths->GetVertexBuffer().Bind();
			bgfx::setState(k_BgfxDefaultStateInvertedZ | BGFX_STATE_PT_LINES);
			debugShader->Submit(static_cast<bgfx::ViewId>(desc.viewId));
		}
		if (renderCtx.streams)
		{
			renderCtx.streams->GetVertexBuffer().Bind();
			bgfx::setState(k_BgfxDefaultStateInvertedZ | BGFX_STATE_PT_LINES);
			debugShader->Submit(static_cast<bgfx::ViewId>(desc.viewId));
		}
	}
}

void Renderer::DrawPassEntities(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	const auto& meshManager = Locator::resources::value().GetMeshes();
	const bool inTemple = pass.inTemple;
	const auto translucentViewId = pass.translucentViewId;
	const auto mirroredViewId = pass.mirroredViewId;
	const auto cameraOrigin = pass.cameraOrigin;
	const auto* objectShaderInstanced = _shaderManager->GetShader("ObjectInstanced");
	const auto* objectShaderFewBonesInstanced = _shaderManager->GetShader("ObjectFewBonesInstanced");
	const auto* objectShaderMorphInstanced = _shaderManager->GetShader("ObjectMorphInstanced");
	const auto* objectShaderMorphEnvironmentInstanced = _shaderManager->GetShader("ObjectMorphEnvironmentInstanced");
	const auto* objectShaderPosedInstanced = _shaderManager->GetShader("ObjectPosedInstanced");
	const auto* objectShaderMorphPosedInstanced = _shaderManager->GetShader("ObjectMorphPosedInstanced");
	const auto* objectShaderMorphEnvironmentPosedInstanced = _shaderManager->GetShader("ObjectMorphEnvironmentPosedInstanced");
	const auto* objectShaderStaticInstanced = _shaderManager->GetShader("ObjectStaticInstanced");
	const auto* objectShaderEnvironmentStaticInstanced = _shaderManager->GetShader("ObjectEnvironmentStaticInstanced");
	const auto* objectShaderHeightMapInstanced = _shaderManager->GetShader("ObjectHeightMapInstanced");
	const auto* objectShaderHeightMapStaticInstanced = _shaderManager->GetShader("ObjectHeightMapStaticInstanced");
	const auto* objectShaderPaletteInstanced = _shaderManager->GetShader("ObjectPaletteInstanced");
	const auto* objectShaderLightmapInstanced = _shaderManager->GetShader("ObjectLightmapInstanced");
	const auto* objectShaderReflectiveLightmapInstanced = _shaderManager->GetShader("ObjectReflectiveLightmapInstanced");
	const auto& sceneTextures = Locator::resources::value().GetTextures();
	const auto firstEnvironmentMap = entt::hashed_string("raw/envmap").value();
	const auto* environmentMap =
	    sceneTextures.Contains(firstEnvironmentMap) ? &*sceneTextures.Handle(firstEnvironmentMap) : nullptr;
	// Each mesh is drawn with the shader declaring the fewest bones that hold its skeleton
	const auto objectProgramFor = [&](uint8_t boneCount, bool morphWithTerrain) {
		const auto budget = bone_budget::For(boneCount);
		if (morphWithTerrain)
		{
			return budget == bone_budget::Budget::Single ? objectShaderHeightMapStaticInstanced
			                                             : objectShaderHeightMapInstanced;
		}
		switch (budget)
		{
		case bone_budget::Budget::Single:
			return objectShaderStaticInstanced;
		case bone_budget::Budget::Few:
			return objectShaderFewBonesInstanced;
		case bone_budget::Budget::All:
			break;
		}
		return objectShaderInstanced;
	};
	L3DMeshSubmitDesc submitDesc = {};
	submitDesc.viewId = desc.viewId;
	submitDesc.program = objectShaderInstanced;
	submitDesc.state = 0u                              //
	                   | BGFX_STATE_WRITE_MASK         //
	                   | BGFX_STATE_DEPTH_TEST_GREATER //
	                   | BGFX_STATE_MSAA               //
	    ;
	const auto& frame = *desc.frame;
	const auto& renderCtx = *frame.models;

	// Instance meshes
	// The creatures are drawn with a light of their own, at every detail level
	bool drawingCreatures = false;
	std::optional<FlatLook> flatReflection;
	// The thing that the hand holds, mirrored in the sea: flat in the land's light, the land's colour and the haze that
	// it kept the frame before, with nothing of its own added
	std::optional<hand_reflection::HeldLook> heldReflection;
	// The instance of the thing that the hand of this computer's player holds. While the hand holds it, the shadows of the
	// hand and of the creatures do not fall on it.
	const auto ownHeld = [&renderCtx]() -> std::optional<uint32_t> {
		const auto held = std::ranges::find_if(renderCtx.inHandDraws, [](const auto& draw) { return draw.inOwnHand; });
		return held != renderCtx.inHandDraws.end() ? std::optional(held->instance) : std::nullopt;
	}();
	const auto drawInstancesWith = [&](L3DMeshSubmitDesc& sd, entt::id_type meshId,
	                                   const RenderContext::InstancedDrawDesc& placers, bool useMaterialBlending,
	                                   uint32_t first, uint32_t count, const EntityPose* pose = nullptr,
	                                   const L3DMeshSubmitDesc::MorphTargets* handMorph = nullptr,
	                                   std::optional<graphics::DynamicVertexBufferHandle> instances = std::nullopt,
	                                   const AnimalBoneGroup* posedGroup = nullptr) {
		// A mesh with none of its things placed this frame, such as the temple's leashes before a creature wears
		// one, has nothing to draw
		if (count == 0)
		{
			return;
		}
		auto mesh = meshManager.Handle(meshId);

		// The materials of a creature's body set its blending and culling. Thus the edges of the lion's mane
		// strands blend, and only the strands show their back faces. The passes of a fizzing creature keep
		// their own blending and culling.
		const bool creatureMaterials = drawingCreatures && !sd.fizz.has_value();
		sd.useMaterialBlending = useMaterialBlending || creatureMaterials;
		sd.alphaTexturedAdditive = placers.alphaTexturedAdditive;
		sd.shineColour = placers.shineColour;
		sd.additiveShare = placers.additiveShare;
		sd.instanceAlpha = placers.instanceAlpha;
		sd.changedMaterials = placers.changedMaterials;
		// A thing see-through by its alpha draws in the game's second table of modes. A thing whose materials the
		// game changed keeps its own rule.
		sd.seeThrough = placers.instanceAlpha && !placers.changedMaterials.has_value();
		sd.seeThroughRef.reset();
		if (const auto ref = renderCtx.seeThroughRefs.find(first);
		    sd.seeThrough && count == 1 && !instances.has_value() && ref != renderCtx.seeThroughRefs.end())
		{
			sd.seeThroughRef = ref->second;
		}
		// The phantom building and the yard copy of a scaffold take the land's light of their place on the map
		const bool atMapPlace = count == 1 && !instances.has_value() && renderCtx.mapPlaceLitInstances.contains(first);
		sd.landLightRule = graphics::object_land_light::Of(atMapPlace);
		// The game gives the rooms the temple's light; the hand keeps its own
		const bool templeLit = desc.frame->templeActive && meshId != ecs::components::Hand::k_MeshId;
		const bool templeHand = desc.frame->templeActive && meshId == ecs::components::Hand::k_MeshId;
		const auto light = templeLit ? desc.frame->temple.light : TempleLight {};
		sd.tint = glm::vec4(light.multiply, 0.0f);
		// The temple's walking worshippers are drawn in a grey of their own, darker in the reflection
		if (placers.templeGrey.has_value())
		{
			const float grey = IsMirrorScene(desc.viewId) ? placers.templeGrey->y : placers.templeGrey->x;
			sd.tint = glm::vec4(light.Colour(glm::vec3(grey)), 0.0f);
		}
		sd.lightMultiply = light.multiply;
		// The hand glows as a recognised gesture flashes
		sd.lightAdd = light.add + (meshId == ecs::components::Hand::k_MeshId ? desc.frame->hands.glow : glm::vec3(0.0f));
		// Everything in the temple but the hand fades with its depth fog. The walls are fogged with the light's
		// colour still added; the worshippers have only the fog's added, which takes the light's place.
		sd.templeFog = templeLit;
		sd.fogFromFirstVertex = std::nullopt;
		if (templeLit && placers.templeGrey.has_value())
		{
			sd.lightAdd = glm::vec3(0.0f);
		}
		else if (templeLit)
		{
			sd.fogFromFirstVertex = desc.frame->temple.position;
		}
		// The fog scales the colour in the temple's light in whole bytes, before the model light shades it
		if (templeLit)
		{
			sd.objectLook =
			    L3DMeshSubmitDesc::ObjectLook {.colour = glm::floor(glm::vec3(sd.tint) * 255.0f + 0.5f), .alpha = 1.0f};
			sd.tint = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
		}
		// The rooms draw the hand in a grey of its own
		if (templeHand)
		{
			sd.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = glm::vec3(TempleLight::k_HandGrey), .alpha = 1.0f};
		}
		sd.landLightScale = meshId == ecs::components::Hand::k_MeshId ? model_light::k_HandLandLightScale : 1.0f;
		// Outside the temple, the game finds the land's light of the hand once, at the place of the hand, not at each
		// bone. The shade of each vertex stays its own. The hand takes no distance haze there.
		if (meshId == ecs::components::Hand::k_MeshId && !templeHand && !instances.has_value() && count > 0)
		{
			sd.shadeAt = glm::vec4(glm::vec3(renderCtx.instanceUniforms.at(first).model[3]), model_light::k_LitAtPoint);
		}
		sd.snow = !inTemple && meshId != ecs::components::Hand::k_MeshId;
		sd.snowByFace = placers.snowByFace;
		// The villagers a script draws in high detail take no moving shadows, nor does the hand with the thing in it
		const bool highDetail =
		    std::ranges::any_of(renderCtx.highDetailDraws, [meshId](const auto& draw) { return draw.mesh == meshId; });
		const bool inOwnHand = ownHeld.has_value() && !instances.has_value() && count == 1 && first == *ownHeld;
		sd.groundShadows = meshId != ecs::components::Hand::k_MeshId && !highDetail && !inOwnHand;
		sd.unlit = placers.unlit;
		// The creatures, the hand and the villagers a script draws in high detail are lit at every detail level
		sd.alwaysLit = drawingCreatures || highDetail || meshId == ecs::components::Hand::k_MeshId;
		sd.instanceDesc =
		    std::make_unique<graphics::InstanceDesc>(instances.value_or(renderCtx.instanceUniformBuffer), first, count);
		if (mesh->IsBoned())
		{
			const auto animated = renderCtx.animatedBoneMatrices.find(meshId);
			const auto& bones =
			    animated != renderCtx.animatedBoneMatrices.end() && animated->second.size() == mesh->GetBoneMatrices().size()
			        ? animated->second
			        : mesh->GetBoneMatrices();
			sd.modelMatrices = bones.data();
			sd.matrixCount = static_cast<uint8_t>(bones.size());
			// TODO(bwrsandman): Get animation frame instead of default for the other boned meshes
		}
		else
		{
			const static auto k_Identity = glm::mat4(1.0f);
			sd.modelMatrices = &k_Identity;
			sd.matrixCount = 1;
		}
		sd.isSky = false;
		sd.onlyJoints = placers.onlyJoints;
		sd.hideShutJoints = placers.hideShutJoints;
		// The models show only the front faces of their one-sided materials, as their materials say
		sd.useMaterialCulling = placers.materialCulling || creatureMaterials;
		sd.useMaterialAddressing = creatureMaterials;
		// The corners of a mirrored hand are in the opposite order, so that the hand shows its outer faces
		sd.mirrored = meshId == ecs::components::Hand::k_MeshId ? hand_faces::FacesTurned(desc.cullBack, renderCtx.handMirrored)
		                                                        : desc.cullBack;
		sd.uvOffset = placers.uvOffset;
		sd.uvOffsetByMaterial = placers.uvOffsetByMaterial;
		sd.subMeshTextures = placers.subMeshTextures;
		sd.pictureSubMeshes = placers.pictureSubMeshes;
		sd.controlSubMeshes = placers.controlSubMeshes;
		sd.subMeshGlows = placers.subMeshGlows;
		sd.subMeshOffsets = placers.subMeshOffsets;
		sd.hiddenSubMeshes = placers.hiddenSubMeshes;
		// The rooms meet at their doorways, whose arches each room has a copy of: the player's room's is seen
		sd.depthBias = placers.behindCurrentRoom ? k_OtherTempleRoomDepthBias : 0.0f;
		sd.joints = {};
		if (desc.frame->templeActive)
		{
			sd.joints = desc.frame->temple.doorJoints;
		}
		sd.morphWithTerrain = placers.morphWithTerrain;
		sd.program = objectProgramFor(sd.matrixCount, sd.morphWithTerrain);
		// Only the temple's meshes have lightmaps, and they don't stand on the land
		sd.lightmapProgram = sd.morphWithTerrain       ? nullptr
		                     : placers.showsReflection ? objectShaderReflectiveLightmapInstanced
		                                               : objectShaderLightmapInstanced;
		sd.reflectionCoverAlpha = static_cast<float>(placers.reflectionCoverAlpha) / 255.0f;
		if (placers.showsReflection)
		{
			objectShaderReflectiveLightmapInstanced->SetTextureSampler(
			    sd.encoder != nullptr ? *sd.encoder : _shaderManager->GetMainEncoder(), "s_reflection", 4,
			    desc.frame->sea.reflection->GetColorAttachment());
		}

		sd.morphTargets = nullptr;
		sd.bonePalette = nullptr;
		sd.boneTexture = nullptr;
		if (pose != nullptr)
		{
			sd.landLightScale = CreatureLandLightScale(desc.viewId);
			sd.modelMatrices = pose->bones.data();
			sd.matrixCount = static_cast<uint8_t>(pose->bones.size());
			sd.program = objectProgramFor(sd.matrixCount, sd.morphWithTerrain);
			if (pose->bonePalette)
			{
				const static auto k_Identity = glm::mat4(1.0f);
				sd.modelMatrices = &k_Identity;
				sd.matrixCount = 1;
				sd.program = objectShaderPaletteInstanced;
				sd.lightmapProgram = nullptr;
				sd.bonePalette = renderCtx.bonePaletteTexture.get();
			}
			if (pose->morphTargets != nullptr)
			{
				sd.program = objectShaderMorphInstanced;
				sd.morphTargets = pose->morphTargets;
			}
			// A creature's body reads its bones from the texture of the posed bones, where they start
			if (pose->morphTargets != nullptr && pose->firstBone.has_value() && _posedBoneTexture)
			{
				const static auto k_Identity = glm::mat4(1.0f);
				sd.modelMatrices = &k_Identity;
				sd.matrixCount = 1;
				sd.program = objectShaderMorphPosedInstanced;
				const auto size = _posedBoneTexture->GetResolution();
				sd.boneTexture = _posedBoneTexture.get();
				sd.bones = {static_cast<float>(*pose->firstBone), 0.0f, static_cast<float>(size.x), static_cast<float>(size.y)};
			}
		}
		// The hand pulled towards its evil or good mesh, keeping its own light
		if (handMorph != nullptr)
		{
			sd.program = objectShaderMorphInstanced;
			sd.morphTargets = handMorph;
		}
		// The animals of a model all at once, each posed by its own bones from the texture
		if (posedGroup != nullptr && _posedBoneTexture)
		{
			sd.landLightScale = CreatureLandLightScale(desc.viewId);
			sd.program = objectShaderPosedInstanced;
			const static auto k_Identity = glm::mat4(1.0f);
			sd.modelMatrices = &k_Identity;
			sd.matrixCount = 1;
			const auto size = _posedBoneTexture->GetResolution();
			sd.boneTexture = _posedBoneTexture.get();
			sd.bones = {static_cast<float>(posedGroup->firstMatrix), static_cast<float>(posedGroup->bones),
			            static_cast<float>(size.x), static_cast<float>(size.y)};
		}

		if (flatReflection.has_value())
		{
			sd.tint = glm::vec4(flatReflection->colour, 1.0f);
			sd.lightAdd = flatReflection->added;
			sd.landLightAndHaze = false;
			sd.snow = false;
			sd.groundShadows = false;
		}
		// The scripts' scrolls and signs take the first environment map, each primitive as its material says. The
		// sea mirrors them without it.
		const bool reflected = IsMirrorView(desc.viewId) || flatReflection.has_value();
		const bool environmentMapped =
		    placers.environmentMapped && environmentMap != nullptr && !reflected && sd.program == objectShaderStaticInstanced;
		sd.environment = environmentMapped ? environmentMap : nullptr;
		sd.environmentStageForAll.reset();
		if (environmentMapped)
		{
			sd.program = objectShaderEnvironmentStaticInstanced;
		}
		// A creature's body with the environment map takes it on every part, added over the lit texture. The sea
		// mirrors the body without it.
		if (pose != nullptr && pose->environmentMapped && environmentMap != nullptr && !reflected &&
		    (sd.program == objectShaderMorphInstanced || sd.program == objectShaderMorphPosedInstanced))
		{
			sd.program = sd.program == objectShaderMorphPosedInstanced ? objectShaderMorphEnvironmentPosedInstanced
			                                                           : objectShaderMorphEnvironmentInstanced;
			sd.environment = sd.spellLayer.has_value() ? sd.spellLayer->map : environmentMap;
			sd.environmentStageForAll = material_stages::k_CreatureBodyStage;
		}
		if (heldReflection.has_value())
		{
			sd.shadeAt = glm::vec4(heldReflection->point, hand_reflection::k_HeldShade);
			sd.heldMirror = heldReflection;
			sd.unlit = true;
			sd.landLightScale = 1.0f;
			sd.objectLook.reset();
			sd.snow = false;
			sd.groundShadows = false;
		}

		// TODO(bwrsandman): choose the correct LOD
		// A layer of a creature spell draws only with its own map
		if (!sd.spellLayer.has_value() || sd.environment == sd.spellLayer->map)
		{
			DrawMesh(*mesh, sd, std::numeric_limits<uint8_t>::max());
		}
		sd.morphTargets = nullptr;
		sd.environment = nullptr;
		sd.environmentStageForAll.reset();
		sd.landLightAndHaze = true;
		sd.shadeAt = glm::vec4(0.0f);
		sd.heldMirror.reset();
		if (templeLit || templeHand)
		{
			sd.objectLook.reset();
		}
	};
	// Most draws use the one submit desc of the pass
	const auto drawInstances = [&](auto&&... args) { drawInstancesWith(submitDesc, std::forward<decltype(args)>(args)...); };
	// The solid things after a fizzing creature in the land's draw list come after the passes of the creature.
	// They go in the sorted view, each segment of the list at the depth after the creature before it. Thus they
	// do not show where the creature wrote its depth, as in the game. Segment 0 stays in this view.
	const bool splitByFizz =
	    desc.viewId == RenderPass::Main && translucentViewId != desc.viewId && !renderCtx.fizzOrder.Empty();
	const auto inSegmentWith = [&](L3DMeshSubmitDesc& sd, uint32_t segment, const auto& draw) {
		if (!splitByFizz || segment == 0)
		{
			draw();
			return;
		}
		const auto view = sd.viewId;
		const auto depth = sd.sortDepth;
		sd.viewId = translucentViewId;
		sd.sortDepth = graphics::fizz_draw_order::SegmentDepth(segment);
		draw();
		sd.viewId = view;
		sd.sortDepth = depth;
	};
	const auto inSegment = [&](uint32_t segment, const auto& draw) { inSegmentWith(submitDesc, segment, draw); };
	// What the hand holds is mirrored with the hand, after it, so the rest of the mirrored world leaves it out
	const auto mirroredWithHand = [&](uint32_t instance) {
		return mirroredViewId != desc.viewId &&
		       std::ranges::any_of(renderCtx.inHandDraws, [instance](const auto& held) { return held.instance == instance; });
	};
	// The villagers that swim in high detail. The main pass draws each of them alone, cut at the water, and not with the
	// other villagers of its mesh.
	std::vector<uint32_t> swimmerInstances;
	if (desc.viewId == RenderPass::Main && desc.drawWater)
	{
		const auto& looks = desc.frame->entityLooks;
		for (size_t index = 0; index < renderCtx.entityDraws.size() && index < looks.size(); ++index)
		{
			const auto& villager = looks[index].villager;
			if (villager.has_value() && ecs::swimmer_rules::Swims(villager->highDetail, villager->clip))
			{
				swimmerInstances.push_back(renderCtx.entityDraws[index].instance);
			}
		}
	}
	const auto drawnAlone = [&](uint32_t instance) {
		return mirroredWithHand(instance) || std::ranges::find(swimmerInstances, instance) != swimmerInstances.end();
	};
	// Call `draw(first, count)` for each run of instances that the hand does not hold and that are not drawn alone
	const auto withoutHeld = [&](uint32_t first, uint32_t count, const auto& draw) {
		if ((mirroredViewId == desc.viewId || renderCtx.inHandDraws.empty()) && swimmerInstances.empty())
		{
			draw(first, count);
			return;
		}
		uint32_t start = first;
		for (uint32_t instance = first; instance < first + count; ++instance)
		{
			if (drawnAlone(instance))
			{
				if (instance > start)
				{
					draw(start, instance - start);
				}
				start = instance + 1;
			}
		}
		if (first + count > start)
		{
			draw(start, first + count - start);
		}
	};
	// Call `draw(first, count)` for the placed instances of each segment, each in the place of its segment
	const auto inSegmentsWith = [&](L3DMeshSubmitDesc& sd, const RenderContext::InstancedDrawDesc& placers, const auto& draw) {
		const auto starts = splitByFizz ? std::span<const uint32_t>(placers.segmentStarts) : std::span<const uint32_t>();
		graphics::fizz_draw_order::ForEachSegment(placers.offset, placers.filled, starts,
		                                          [&](uint32_t first, uint32_t count, uint32_t segment) {
			                                          inSegmentWith(sd, segment, [&] { withoutHeld(first, count, draw); });
		                                          });
	};
	const auto inSegments = [&](const RenderContext::InstancedDrawDesc& placers, const auto& draw) {
		inSegmentsWith(submitDesc, placers, draw);
	};
	// The view of this pass, as the pass sets it. An instance out of it puts no pixel on the screen, so the pass
	// does not draw it. A warm-up draws all instances, so that each draw makes its pipeline.
	const auto seenBy = SceneFrustum(desc);
	const auto instanceSeen = [&](const L3DMesh& mesh, const RenderContext::InstancedDrawDesc& placers, uint32_t instance) {
		// The bones of a model can move its parts out of its box, and so can the offsets of its submeshes
		if (_warmingUp || mesh.IsBoned() || placers.bonePalette || placers.perEntity || !placers.subMeshOffsets.empty() ||
		    instance >= renderCtx.instanceUniforms.size())
		{
			return true;
		}
		const auto& model = renderCtx.instanceUniforms[instance].model;
		const auto& box = mesh.GetBoundingBox();
		const bool boxSeen = view_frustum::SeesBox(seenBy, model, box.minima, box.maxima);
		if (!placers.morphWithTerrain || boxSeen)
		{
			return boxSeen;
		}
		// A model that goes with the land moves its points along its up, by no more than the highest land under
		// its box. The test reads the land only when the highest land that a cell can have puts the box in view.
		const auto up = view_frustum::LandRiseSweep(model, 1.0f);
		if (!up.has_value())
		{
			return true;
		}
		const auto& heights = desc.frame->land.heights;
		if (!view_frustum::SeesSweptBox(seenBy, model, box.minima, box.maxima, *up * desc.frame->land.highestHeight))
		{
			return false;
		}
		const float highestRise = view_frustum::HighestLandUnder(
		    model, box.minima, box.maxima, [&heights](glm::ivec2 corner) { return heights.CornerUnits(glm::u16vec2(corner)); });
		return view_frustum::SeesSweptBox(seenBy, model, box.minima, box.maxima, *up * highestRise);
	};
	// A model whose parts differ by detail is drawn one instance at a time, each with the parts of its own. A
	// draw of all the other models' instances starts at the first instance in view and stops after the last.
	const auto drawPlaced = [&](L3DMeshSubmitDesc& sd, entt::id_type meshId, const L3DMesh& mesh,
	                            const RenderContext::InstancedDrawDesc& placers, bool useMaterialBlending) {
		inSegmentsWith(sd, placers, [&](uint32_t first, uint32_t count) {
			const auto seen = [&](uint32_t instance) { return instanceSeen(mesh, placers, instance); };
			// An instance drawn over the instance before it is drawn by itself, after that instance
			const auto over = renderCtx.drawnOverInstances.lower_bound(first);
			const bool drawsOver = over != renderCtx.drawnOverInstances.end() && *over < first + count;
			if (!placers.partsByLevel && !drawsOver)
			{
				const auto instances = std::views::iota(first, first + count);
				const auto start = std::ranges::find_if(instances, seen);
				if (start == instances.end())
				{
					return;
				}
				const auto last = *std::ranges::find_if(instances | std::views::reverse, seen);
				// The thing in the hand takes no moving shadows, so it has a draw of its own at its place in the order
				GroundShadow::ForEachRunAround(*start, last + 1 - *start, ownHeld, [&](uint32_t from, uint32_t length) {
					drawInstancesWith(sd, meshId, placers, useMaterialBlending, from, length);
				});
				return;
			}
			for (uint32_t instance = first; instance < first + count; ++instance)
			{
				if (seen(instance))
				{
					if (placers.partsByLevel)
					{
						sd.detailLevel = renderCtx.instanceLevels.at(instance);
					}
					// The second draw of a felled tree passes the depth test at the depth of the first, as the game's
					// draws of the same model at the same place do. The two draws have the same depth of their own, so
					// the view keeps their order.
					const auto state = sd.state;
					const auto sortDepth = sd.sortDepth;
					const bool drawnOver = renderCtx.drawnOverInstances.contains(instance);
					if (drawnOver || renderCtx.drawnOverInstances.contains(instance + 1))
					{
						const auto pairFirst = drawnOver ? instance - 1 : instance;
						const auto position = glm::vec3(renderCtx.instanceUniforms.at(pairFirst).model[3]);
						sd.sortDepth = std::max(zsort::ModelDepth(position, cameraOrigin), 1u);
					}
					if (drawnOver)
					{
						sd.state = (state & ~BGFX_STATE_DEPTH_TEST_MASK) | BGFX_STATE_DEPTH_TEST_GEQUAL;
					}
					drawInstancesWith(sd, meshId, placers, useMaterialBlending, instance, 1);
					sd.state = state;
					sd.sortDepth = sortDepth;
				}
			}
			sd.detailLevel = 1;
		});
	};
	// A broken or unfinished building's whole model, as far up as it stands, from both sides and with its inner
	// walls, and its scaffold sunk into the land or cut down from the top
	// One fading out in the distance is drawn with the blended things, by its alpha
	// A warm-up draws it with an instance of its own at no size
	const auto drawPartialBuild = [&](const RenderContext::PartialBuildDraw& build,
	                                  std::optional<graphics::DynamicVertexBufferHandle> hidden = std::nullopt) {
		if (!meshManager.Contains(build.meshId))
		{
			return;
		}
		RenderContext::InstancedDrawDesc placers {0, 1, build.morphWithTerrain};
		placers.instanceAlpha = build.fading;
		placers.materialCulling = true;
		// A model that follows the land is cut and capped where its corners rise to with the land
		const auto& instances = renderCtx.partialBuildInstances;
		const auto landPlacement = build.morphWithTerrain && !hidden.has_value() && build.instance < instances.size()
		                               ? std::optional(instances.at(build.instance).model)
		                               : std::nullopt;
		// A part cut at a height is drawn from both sides; a scaffold standing whole, only sunk into the land, is
		// drawn as the building's own model is
		const auto drawPart = [&](uint32_t instance, std::optional<float> cut, std::optional<uint32_t> status,
		                          bool innerWalls) {
			submitDesc.cutAbove = cut;
			const bool landCut = build.morphWithTerrain && !landPlacement.has_value();
			submitDesc.modelCutHeight = status.has_value() || landCut ? std::nullopt : build.capHeight;
			submitDesc.landPlacement = status.has_value() ? std::nullopt : landPlacement;
			submitDesc.twoSided = cut.has_value();
			submitDesc.innerWalls = innerWalls;
			submitDesc.innerWallInset = build.innerWallInset;
			submitDesc.onlyStatus = status;
			drawInstances(build.meshId, placers, false, hidden.has_value() ? 0 : instance, 1, nullptr, nullptr,
			              hidden.value_or(renderCtx.partialBuildInstanceBuffer));
			submitDesc.cutAbove.reset();
			submitDesc.modelCutHeight.reset();
			submitDesc.landPlacement.reset();
			submitDesc.twoSided = false;
			submitDesc.innerWalls = false;
			submitDesc.innerWallInset.reset();
			submitDesc.onlyStatus.reset();
		};
		if (build.modelCut.has_value())
		{
			drawPart(build.instance, build.modelCut, std::nullopt, false);
			drawPart(build.instance, build.modelCut, std::nullopt, true);
			// Then the cap over the cut walls, joining the outer to the inner. The cap of a model that follows the
			// land already rises with the land, thus the renderer draws it as the cap of a model that does not.
			if (!build.morphWithTerrain || landPlacement.has_value())
			{
				const bool followsLand = placers.morphWithTerrain;
				placers.morphWithTerrain = false;
				submitDesc.cap = true;
				drawPart(build.instance, build.modelCut, std::nullopt, false);
				submitDesc.cap = false;
				placers.morphWithTerrain = followsLand;
			}
		}
		if (build.scaffoldStatus.has_value())
		{
			drawPart(build.scaffoldInstance, build.scaffoldCut, build.scaffoldStatus, false);
		}
		// A graveyard's graves, as many as its burials show, over its model drawn with the others
		if (build.gravesShown.has_value())
		{
			submitDesc.statusesUpTo = build.gravesShown;
			drawInstances(build.meshId, placers, false, hidden.has_value() ? 0 : build.instance, 1, nullptr, nullptr,
			              hidden.value_or(renderCtx.partialBuildInstanceBuffer));
			submitDesc.statusesUpTo.reset();
		}
	};
	// The holders of the instances, found one time for all the animals of the pass
	const InstanceHolders holders(renderCtx);
	// The animals, each posed by its own clip and in its own light, as the mesh its distance chose; one fading out,
	// by itself or in the distance, blends over the rest
	const auto drawAnimal = [&](const DrawnFrame::EntityLook& look, uint32_t instance, bool translucent) {
		const auto* pose = look.animal.has_value() ? &*look.animal : nullptr;
		const auto holder = holders.Of(instance);
		if (pose == nullptr || !holder.has_value() || pose->bones.count == 0 ||
		    (pose->alpha < 255 || holder->fading) != translucent || !meshManager.Contains(holder->mesh) ||
		    (!holder->fading && _animalBoneGroups.contains(holder->mesh)))
		{
			return;
		}
		const auto* mesh = &holder->mesh;
		// How opaque it is drawn: its own alpha, faded further in the distance
		const float distanceAlpha =
		    holder->fading ? 1.0f + std::min(renderCtx.instanceUniforms.at(instance).look.z, 0.0f) : 1.0f;
		const float alpha = (static_cast<float>(pose->alpha) / 255.0f) * distanceAlpha;
		// Blended by that alpha alone, not by its instance's as well
		auto drawn = std::make_pair(holder->mesh, *holder->placers);
		drawn.second.instanceAlpha = false;
		const auto* placers = &drawn;
		// A swimmer drawn under the sea as it is isn't mirrored in it, as the game mirrors only the land
		if (IsMirrorScene(desc.viewId) && (placers->second.hiddenFromReflection || pose->underSea.has_value()))
		{
			return;
		}
		const EntityPose entityPose {.bones = frame.BonesOf(pose->bones), .morphTargets = nullptr};
		// The part of a swimmer under the water goes beneath the surface of the sea or of its lake. The main pass then
		// blends the water over it. It has its colour under the water, and nothing of it shows above the water's level.
		const float animalWater = pose->cutBelow.value_or(0.0f);
		const auto animalUnder =
		    desc.viewId == RenderPass::Main && desc.drawWater && pose->underSea.has_value() && alpha >= 1.0f
		        ? UnderWaterPassAt(animalWater)
		        : std::nullopt;
		if (animalUnder.has_value())
		{
			const auto view = std::exchange(submitDesc.viewId, *animalUnder);
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = *pose->underSea, .alpha = 1.0f};
			submitDesc.cutAbove = animalWater;
			drawInstances(*mesh, placers->second, placers->second.materialBlending, instance, 1, &entityPose);
			submitDesc.cutAbove.reset();
			submitDesc.objectLook.reset();
			submitDesc.viewId = view;
		}
		if (!pose->aboveCutShown)
		{
			return;
		}
		glm::vec3 colour(255.0f);
		if (pose->light == ecs::components::AnimalLight::BrightestLand && _landLightTable)
		{
			const auto texel = _landLightTable->GetTexels().back();
			colour = glm::vec3(static_cast<float>(texel & 0xFFu), static_cast<float>((texel >> 8) & 0xFFu),
			                   static_cast<float>((texel >> 16) & 0xFFu));
		}
		else if (pose->light == ecs::components::AnimalLight::Own)
		{
			colour = pose->colour;
		}
		// One lit by the land where it stands takes no colour of its own, only its alpha when it fades
		if (pose->light != ecs::components::AnimalLight::Land || alpha < 1.0f)
		{
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = colour, .alpha = alpha};
		}
		// An animal cut by a plane shows nothing below it
		submitDesc.cutBelow = pose->cutBelow;
		drawInstances(*mesh, placers->second, translucent || placers->second.materialBlending, instance, 1, &entityPose);
		submitDesc.objectLook.reset();
		submitDesc.cutBelow.reset();
	};
	// The mesh, and its draw, whose instances hold this one: a villager's is the one its distance chose
	const auto drawHolding =
	    [&renderCtx](uint32_t instance) -> std::optional<std::pair<entt::id_type, const RenderContext::InstancedDrawDesc*>> {
		for (const auto* descs : {&renderCtx.instancedDrawDescs, &renderCtx.fadingDrawDescs})
		{
			for (const auto& [list, placers] : *descs)
			{
				if (instance >= placers.offset && instance < placers.offset + placers.count)
				{
					return std::make_pair(list.mesh, &placers);
				}
			}
		}
		return std::nullopt;
	};
	// The villagers, each posed by its state's clip, or in its model's own pose while its state plays none. The
	// sea reflects only those flying in the physics, and one held in the hand while the hand is reflected.
	const auto handDraw = renderCtx.instancedDrawDescs.find(RigidList(ecs::components::Hand::k_MeshId));
	const bool handReflected = desc.drawHand && handDraw != renderCtx.instancedDrawDescs.end() && handDraw->second.count > 0 &&
	                           !handDraw->second.hiddenFromReflection;
	const auto drawVillager = [&](const DrawnFrame::EntityLook& look, uint32_t instance) {
		const bool reflection = IsMirrorScene(desc.viewId);
		const auto* pose = look.villager.has_value() ? &*look.villager : nullptr;
		if (pose == nullptr ||
		    (reflection && !graphics::sea_reflection::ReflectsVillager(
		                       {.inPhysics = pose->inPhysics, .inHand = pose->inHand, .handReflected = handReflected})))
		{
			return;
		}
		const auto holding = drawHolding(instance);
		if (!holding.has_value() || !meshManager.Contains(holding->first))
		{
			return;
		}
		const auto& [meshId, placers] = *holding;
		const bool palette = placers->bonePalette && renderCtx.bonePaletteTexture;
		const auto model = meshManager.Handle(meshId);
		const bool posed = pose->poseBones == model->GetBoneMatrices().size() && pose->bones.has_value();
		const EntityPose entityPose = palette
		                                  ? EntityPose {.bones = {}, .morphTargets = nullptr, .bonePalette = true}
		                                  : EntityPose {.bones = posed ? frame.BonesOf(*pose->bones)
		                                                               : std::span<const glm::mat4>(model->GetBoneMatrices()),
		                                                .morphTargets = nullptr};
		// A villager that swims in high detail also goes under the surface of the sea or of its lake, so the water
		// blends over it. It has the dark blue of a swimmer, and nothing of it shows above the water's level.
		const bool swims =
		    desc.viewId == RenderPass::Main && desc.drawWater && ecs::swimmer_rules::Swims(pose->highDetail, pose->clip);
		const auto swimmerUnder = swims ? UnderWaterPassAt(pose->waterLevel) : std::nullopt;
		if (swimmerUnder.has_value())
		{
			const auto view = std::exchange(submitDesc.viewId, *swimmerUnder);
			submitDesc.objectLook =
			    L3DMeshSubmitDesc::ObjectLook {.colour = ecs::swimmer_rules::k_UnderSeaColour, .alpha = 1.0f};
			submitDesc.cutAbove = pose->waterLevel;
			drawInstances(meshId, *placers, placers->materialBlending, instance, 1, &entityPose);
			submitDesc.cutAbove.reset();
			submitDesc.objectLook.reset();
			submitDesc.viewId = view;
		}
		// The villagers of a mesh are drawn together from the bone palette. In the reflection one is drawn alone, still
		// with its bones from the palette, and so is a swimmer.
		if (palette && !reflection && !swims)
		{
			return;
		}
		// The game draws a swimmer in its own colours only above the water. Thus the dark blue part under the water
		// shows through the water, and the lit body does not cover it.
		if (swims)
		{
			submitDesc.cutBelow = pose->waterLevel;
		}
		drawInstances(meshId, *placers, placers->materialBlending, instance, 1, &entityPose);
		submitDesc.cutBelow.reset();
	};
	// Whether an instance is of a thing fading out in the distance (not a villager, which the palette draws)
	const auto fadingHolds = [&renderCtx](uint32_t instance) {
		return std::ranges::any_of(renderCtx.fadingDrawDescs, [instance](const auto& entry) {
			const auto& placers = entry.second;
			return !placers.bonePalette && instance >= placers.offset && instance < placers.offset + placers.count;
		});
	};
	// The gates and other scenery the scripts open and close, each posed by its own clip: those fading out in the
	// distance and those that blend by their materials (an opened reward chest) with the blended things. The look is
	// of a thing of the land or of the drawn registry.
	const auto drawPosedStill = [&](const DrawnFrame::EntityLook& look, uint32_t instance, bool blended) {
		const auto* still = look.still.has_value() ? &*look.still : nullptr;
		if (still == nullptr)
		{
			return;
		}
		const bool fading = fadingHolds(instance);
		// The sea mirrors none of the explorers' boat film this way, even one sharing its model with things it
		// mirrors
		const bool reflection = IsMirrorScene(desc.viewId);
		if (reflection && still->boatFilmPart)
		{
			return;
		}
		const auto holding = drawHolding(instance);
		if (!holding.has_value() || !meshManager.Contains(holding->first) ||
		    (reflection && holding->second->hiddenFromReflection))
		{
			return;
		}
		const auto& [meshId, placers] = *holding;
		if (graphics::posed_draws::PosedThingIsBlended(
		        fading, {.translucent = placers->translucent, .perEntity = placers->perEntity}) != blended)
		{
			return;
		}
		const auto model = meshManager.Handle(meshId);
		const bool posed = still->bones.count == model->GetBoneMatrices().size();
		const EntityPose entityPose {.bones = posed ? frame.BonesOf(still->bones)
		                                            : std::span<const glm::mat4>(model->GetBoneMatrices()),
		                             .morphTargets = nullptr};
		if (placers->partsByLevel)
		{
			submitDesc.detailLevel = renderCtx.instanceLevels.at(instance);
		}
		// A thing cut by a plane shows nothing below the plane
		const auto cutBefore = submitDesc.cutBelow;
		if (still->cutBelow.has_value())
		{
			submitDesc.cutBelow = still->cutBelow;
		}
		// A white thing takes the white in place of the land's light, and then the light of the sun shades it
		const auto lookBefore = submitDesc.objectLook;
		if (still->white)
		{
			submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = glm::vec3(255.0f), .alpha = 1.0f};
		}
		drawInstances(meshId, *placers, fading ? false : placers->materialBlending, instance, 1, &entityPose);
		submitDesc.cutBelow = cutBefore;
		submitDesc.objectLook = lookBefore;
		submitDesc.detailLevel = 1;
	};
	// The posed things that only the frames make, as the worm on the apple barrel, are in the first segment
	const auto drawDrawnPosedStills = [&](bool blended) {
		for (size_t index = 0; index < renderCtx.drawnEntityDraws.size() && index < frame.drawnEntityLooks.size(); ++index)
		{
			const auto instance = renderCtx.drawnEntityDraws[index].instance;
			if (instance >= renderCtx.instanceUniforms.size() || mirroredWithHand(instance))
			{
				continue;
			}
			if (blended)
			{
				submitDesc.sortDepth =
				    zsort::ModelDepth(glm::vec3(renderCtx.instanceUniforms.at(instance).model[3]), cameraOrigin);
			}
			drawPosedStill(frame.drawnEntityLooks[index], instance, blended);
		}
	};
	// What the villagers hold in their hands, a draw for each model: the opaque ones here, those fading out with
	// the blended things. The sea reflects only what the villagers flying in the physics hold.
	const auto drawHeld = [&](bool fading) {
		for (const auto& held : renderCtx.heldDraws)
		{
			if (held.fading != fading || (IsMirrorScene(desc.viewId) && !held.reflected) || !meshManager.Contains(held.meshId))
			{
				continue;
			}
			RenderContext::InstancedDrawDesc placers {held.first, held.count, false};
			placers.instanceAlpha = fading;
			placers.materialCulling = true;
			if (fading)
			{
				submitDesc.sortDepth = zsort::Depth(glm::vec3(renderCtx.heldInstances.at(held.first).model[3]), cameraOrigin);
			}
			drawInstances(held.meshId, placers, false, held.first, held.count, nullptr, nullptr, renderCtx.heldInstanceBuffer);
		}
	};
	// The piles of roots, which only this computer draws: the opaque piles here, the piles that fade with the
	// blended things, each in its own place in the sort
	const auto rootsPileMesh = resources::HashIdentifier(roots_pile::k_Mesh);
	// The mesh of the piles is marked to be sorted whole, so the game draws every pile among the sorted things, by the
	// key of a placed model at its place. The blended pass draws them all: the whole piles and then the fading ones.
	const auto drawRootsPiles = [&](bool blendedPass) {
		const auto end = static_cast<uint32_t>(renderCtx.rootsPileInstances.size());
		if (!blendedPass || end == 0 || !meshManager.Contains(rootsPileMesh))
		{
			return;
		}
		for (uint32_t instance = 0; instance < end; ++instance)
		{
			RenderContext::InstancedDrawDesc placers {instance, 1, true};
			placers.instanceAlpha = instance >= renderCtx.rootsPileOpaqueCount;
			placers.materialCulling = true;
			submitDesc.sortDepth =
			    zsort::ModelDepth(glm::vec3(renderCtx.rootsPileInstances.at(instance).model[3]), cameraOrigin);
			drawInstances(rootsPileMesh, placers, false, instance, 1, nullptr, nullptr, renderCtx.rootsPileInstanceBuffer);
		}
	};
	// The state and the draw helpers that the parts below share. The type names come first, so that a member name
	// does not hide the variable of the same name in its own type.
	using SubmitDescType = decltype(submitDesc);
	using RenderCtxType = decltype(renderCtx);
	using DrawingCreaturesType = decltype(drawingCreatures);
	using FlatReflectionType = decltype(flatReflection);
	using HeldReflectionType = decltype(heldReflection);
	using DrawInstancesType = decltype(drawInstances);
	using InSegmentType = decltype(inSegment);
	using InSegmentsType = decltype(inSegments);
	using MirroredWithHandType = decltype(mirroredWithHand);
	using InstanceSeenType = decltype(instanceSeen);
	using DrawPlacedType = decltype(drawPlaced);
	using DrawPartialBuildType = decltype(drawPartialBuild);
	using DrawAnimalType = decltype(drawAnimal);
	using DrawVillagerType = decltype(drawVillager);
	using DrawPosedStillType = decltype(drawPosedStill);
	using DrawDrawnPosedStillsType = decltype(drawDrawnPosedStills);
	using DrawHeldType = decltype(drawHeld);
	using DrawRootsPilesType = decltype(drawRootsPiles);
	using HandReflectedType = decltype(handReflected);
	struct EntityDraws
	{
		SubmitDescType& submitDesc;
		RenderCtxType& renderCtx;
		DrawingCreaturesType& drawingCreatures;
		FlatReflectionType& flatReflection;
		HeldReflectionType& heldReflection;
		DrawInstancesType& drawInstances;
		InSegmentType& inSegment;
		InSegmentsType& inSegments;
		MirroredWithHandType& mirroredWithHand;
		InstanceSeenType& instanceSeen;
		DrawPlacedType& drawPlaced;
		DrawPartialBuildType& drawPartialBuild;
		DrawAnimalType& drawAnimal;
		DrawVillagerType& drawVillager;
		DrawPosedStillType& drawPosedStill;
		DrawDrawnPosedStillsType& drawDrawnPosedStills;
		DrawHeldType& drawHeld;
		DrawRootsPilesType& drawRootsPiles;
		HandReflectedType& handReflected;
	};
	EntityDraws draws {
	    .submitDesc = submitDesc,
	    .renderCtx = renderCtx,
	    .drawingCreatures = drawingCreatures,
	    .flatReflection = flatReflection,
	    .heldReflection = heldReflection,
	    .drawInstances = drawInstances,
	    .inSegment = inSegment,
	    .inSegments = inSegments,
	    .mirroredWithHand = mirroredWithHand,
	    .instanceSeen = instanceSeen,
	    .drawPlaced = drawPlaced,
	    .drawPartialBuild = drawPartialBuild,
	    .drawAnimal = drawAnimal,
	    .drawVillager = drawVillager,
	    .drawPosedStill = drawPosedStill,
	    .drawDrawnPosedStills = drawDrawnPosedStills,
	    .drawHeld = drawHeld,
	    .drawRootsPiles = drawRootsPiles,
	    .handReflected = handReflected,
	};
	DrawPassPlacedModels(desc, draws, temple_room_order::Step::CurrentRoomSolid);
	for (const auto& build : renderCtx.partialBuilds)
	{
		if (!build.fading)
		{
			inSegment(build.segment, [&] { drawPartialBuild(build); });
		}
	}
	DrawPassCreatures(desc, pass, draws);
	// Each creature adds its chat bubble to the sort when the land draws it
	SubmitWorldLabels(desc, WorldLabelGroup::ChatBubbles);
	DrawPassAnimals(desc, draws);
	DrawPassMirroredHeld(desc, pass, draws);
	DrawPassPaletteVillagers(desc, draws);
	drawHeld(false);
	drawRootsPiles(false);
	DrawTempleUnderside(desc);
	DrawPassTranslucent(desc, pass, draws);
	DrawPassOtherTempleRooms(desc, pass, draws);
	DrawPassEffects(desc);

	DrawPassHand(desc, pass, draws);
	// The game adds the particles to its sort after the hand, so a particle comes after the hand at an equal distance
	DrawParticles(desc, particles::draw::DrawStage::AfterHand);
	DrawPassEffectsAfterParticles(desc);
	// The game draws the land's influence border at once after all else that it draws at once, before the sorted things
	if (!desc.frame->templeActive)
	{
		DrawInfluenceBorder(desc);
	}

	DrawPassDebugLines(desc, draws);
}

void Renderer::DrawPassVegetation(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Vegetation);
	const auto& meshManager = Locator::resources::value().GetMeshes();
	auto& profiler = Locator::profiler::value();
	const bool inTemple = pass.inTemple;
	// Trees are placed on the land already, so they are drawn where they are rather than moved onto the height map
	const auto* vegetationShaderInstanced = _shaderManager->GetShader("Vegetation");
	const auto* debugShaderInstanced = _shaderManager->GetShader("DebugLineInstanced");
	auto subSection = profiler.BeginScoped(IsMirrorScene(desc.viewId) ? Profiler::Stage::ReflectionDrawVegetation
	                                                                  : Profiler::Stage::MainPassDrawVegetation);
	const auto& renderCtx = *desc.frame->models;

	if (desc.drawVegetation)
	{
		L3DMeshSubmitDesc submitDesc = {};
		submitDesc.viewId = desc.viewId;
		submitDesc.program = vegetationShaderInstanced;
		submitDesc.state = 0u                              //
		                   | BGFX_STATE_WRITE_MASK         //
		                   | BGFX_STATE_DEPTH_TEST_GREATER //
		                   | BGFX_STATE_MSAA               //
		    ;

		// The trees of each mesh, a draw for each detail they are drawn in: each with the parts of its detail. Those
		// fading out in the distance are blended by each one's alpha with the blended things.
		const auto opaqueState = submitDesc.state;
		for (const auto& run : renderCtx.treeRuns)
		{
			if (run.gone || run.count == 0 || !meshManager.Contains(run.mesh))
			{
				continue;
			}
			auto mesh = meshManager.Handle(run.mesh);
			submitDesc.instanceDesc =
			    std::make_unique<graphics::InstanceDesc>(renderCtx.treeInstanceUniformBuffer, run.first, run.count);
			const static auto k_Identity = glm::mat4(1.0f);
			submitDesc.modelMatrices = &k_Identity;
			submitDesc.matrixCount = 1;
			submitDesc.isSky = false;
			submitDesc.morphWithTerrain = false;
			submitDesc.landLightScale = _treeBrightness;
			submitDesc.snow = !inTemple;
			submitDesc.program = vegetationShaderInstanced;
			submitDesc.detailLevel = run.level;
			submitDesc.viewId = run.fading ? TranslucentView(desc.viewId) : desc.viewId;
			submitDesc.state = run.fading ? opaqueState | BGFX_STATE_BLEND_ALPHA : opaqueState;
			// A standing tree blends the texels of its chroma material over what is behind them, and writes the depth
			submitDesc.useMaterialBlending = !run.fading;
			// A tree shows only the front faces of its one-sided materials. The mirrored reflection turns its faces round.
			submitDesc.useMaterialCulling = true;
			submitDesc.mirrored = desc.cullBack;
			submitDesc.sortDepth = 0;
			// Each tree that fades out is drawn alone, at its place in the land's draw list, before every sorted thing. A
			// tree that the sea mirrors with the hand is not drawn here.
			if (run.fading)
			{
				for (uint32_t instance = run.first; instance < run.first + run.count; ++instance)
				{
					if (IsMirrorScene(desc.viewId) &&
					    std::ranges::any_of(renderCtx.heldTreeDraws,
					                        [instance](const auto& held) { return held.instance == instance; }))
					{
						continue;
					}
					const auto atOnce = renderCtx.atOnceTrees.find(instance);
					submitDesc.sortDepth = atOnce != renderCtx.atOnceTrees.end()
					                           ? renderCtx.fizzOrder.AtOnceDepth(atOnce->second)
					                           : zsort::Depth(glm::vec3(renderCtx.treeInstanceData.at(instance).modelMatrix[3]),
					                                          desc.camera->GetOrigin());
					submitDesc.instanceDesc =
					    std::make_unique<graphics::InstanceDesc>(renderCtx.treeInstanceUniformBuffer, instance, 1);
					DrawMesh(*mesh, submitDesc, std::numeric_limits<uint8_t>::max());
				}
				continue;
			}
			// The solid trees after a fizzing creature in the land's draw list come after the passes of the
			// creature
			if (!run.fading && run.segment > 0 && desc.viewId == RenderPass::Main &&
			    TranslucentView(desc.viewId) != desc.viewId)
			{
				submitDesc.viewId = TranslucentView(desc.viewId);
				submitDesc.sortDepth = graphics::fizz_draw_order::SegmentDepth(run.segment);
			}
			// The sea mirrors a tree in a hand only with the hand, not with the land
			if (IsMirrorScene(desc.viewId) && !renderCtx.heldTreeDraws.empty())
			{
				uint32_t from = run.first;
				const uint32_t end = run.first + run.count;
				while (from < end)
				{
					uint32_t to = end;
					for (const auto& held : renderCtx.heldTreeDraws)
					{
						if (held.instance >= from && held.instance < to)
						{
							to = held.instance;
						}
					}
					if (to > from)
					{
						submitDesc.instanceDesc =
						    std::make_unique<graphics::InstanceDesc>(renderCtx.treeInstanceUniformBuffer, from, to - from);
						DrawMesh(*mesh, submitDesc, std::numeric_limits<uint8_t>::max());
					}
					from = to + 1;
				}
				continue;
			}
			DrawMesh(*mesh, submitDesc, std::numeric_limits<uint8_t>::max());
		}
		// The game mirrors a tree in the hand right after the hand, flat in the light that the tree kept: the land's
		// light at its place on the map, the haze there and the grey of a fire on it, of the frame before
		if (const auto hand = renderCtx.instancedDrawDescs.find(RigidList(ecs::components::Hand::k_MeshId));
		    IsMirrorScene(desc.viewId) && !inTemple && desc.drawHand && hand != renderCtx.instancedDrawDescs.end() &&
		    hand->second.count > 0 && !hand->second.hiddenFromReflection)
		{
			for (const auto& held : renderCtx.heldTreeDraws)
			{
				const auto run = std::ranges::find_if(renderCtx.treeRuns, [&held](const auto& each) {
					return each.mesh == held.mesh && held.instance >= each.first && held.instance < each.first + each.count;
				});
				if (!held.heldLight.has_value() || !meshManager.Contains(held.mesh) || run == renderCtx.treeRuns.end())
				{
					continue;
				}
				submitDesc.instanceDesc =
				    std::make_unique<graphics::InstanceDesc>(renderCtx.treeInstanceUniformBuffer, held.instance, 1);
				submitDesc.detailLevel = run->level;
				submitDesc.viewId = MirroredPassOf(desc.viewId);
				submitDesc.sortDepth = hand_reflection::SortKey(hand_reflection::MirroredThing::Held);
				submitDesc.state = opaqueState;
				submitDesc.useMaterialBlending = true;
				// The mirrored tree in the hand shows both faces
				submitDesc.useMaterialCulling = false;
				submitDesc.snow = false;
				submitDesc.landLightScale = _before.treeBrightness.Or(_treeBrightness);
				submitDesc.shadeAt = glm::vec4(held.heldLight->point, hand_reflection::k_HeldShade);
				submitDesc.heldMirror = held.heldLight;
				submitDesc.heldTreeWidth = hand_reflection::MirroredWidthFactor(held.widthShare);
				DrawMesh(*meshManager.Handle(held.mesh), submitDesc, std::numeric_limits<uint8_t>::max());
				submitDesc.shadeAt = glm::vec4(0.0f);
				submitDesc.heldMirror.reset();
				submitDesc.heldTreeWidth = 1.0f;
			}
		}
		submitDesc.detailLevel = 1;
		submitDesc.viewId = desc.viewId;
		submitDesc.state = opaqueState;
		submitDesc.sortDepth = 0;
		submitDesc.useMaterialBlending = false;
		submitDesc.useMaterialCulling = false;
		submitDesc.mirrored = false;

		// Draw tree bounding boxes if enabled
		if (renderCtx.boundingBox && renderCtx.treeInstanceCount > 0)
		{
			const auto boundBoxOffset = renderCtx.treeInstanceCount;
			const auto boundBoxCount = renderCtx.treeInstanceCount;
			renderCtx.boundingBox->GetVertexBuffer().Bind();
			bgfx::setInstanceDataBuffer(toBgfx(renderCtx.treeInstanceUniformBuffer), boundBoxOffset, boundBoxCount);
			bgfx::setState(k_BgfxDefaultStateInvertedZ | BGFX_STATE_PT_LINES);
			debugShaderInstanced->Submit(static_cast<bgfx::ViewId>(desc.viewId));
		}
	}
}

void Renderer::CollectSprites(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const
{
	using namespace ecs::components;
	auto& sprites = frame.sprites;
	sprites.clear();
	if (!drawDesc.drawSprites)
	{
		return;
	}
	// The camera's bookmarks are drawn unless a script put them away or holds the cinema bars
	const bool bookmarksShown =
	    (!Locator::cameraBookmarkSystem::has_value() || Locator::cameraBookmarkSystem::value().IsEnabled()) &&
	    (!Locator::cinematicDirectorSystem::has_value() || Locator::cinematicDirectorSystem::value().IsInterfaceActive());
	// The markers of leash orders show only while the land shows
	const bool leashMarkersShown =
	    creature_leash_orders::MarkerShown(Locator::temple::has_value() && Locator::temple::value().Active(),
	                                       Locator::videoSystem::has_value() && (Locator::videoSystem::value().CoversScreen() ||
	                                                                             Locator::videoSystem::value().HidesWorld()));
	const auto& detail = Locator::config::value().detail;
	// The sprites name their textures by their ids in the cache
	const auto& textures = Locator::resources::value().GetTextures();
	const auto collect = [&](const ecs::Registry& from) {
		// The walk makes no component, so the stores of the components stay the same for all of it
		const ecs::drawn_place::DrawnPlaces drawnPlaces(from);
		const ecs::ComponentLookup<CameraBookmark> bookmarks(from);
		const ecs::ComponentLookup<LeashMarker> markers(from);
		const ecs::ComponentLookup<TempleInteriorPart> templeParts(from);
		const ecs::ComponentLookup<ScriptHighlightGlow> highlightSprites(from);
		from.Each<const Sprite, const Transform>([&](entt::entity entity, const Sprite& sprite, const Transform& transform) {
			if (!bookmarksShown && bookmarks.Has(entity))
			{
				return;
			}
			if (const auto* marker = markers.TryGet(entity);
			    marker != nullptr && (!leashMarkersShown || !IsOwnLeashMarker(from, *marker)))
			{
				return;
			}
			// The temple draws the glows of the rooms it draws whole. A room that reflects draws its own glows again,
			// mirrored, in its floor.
			bool inMainView = true;
			bool inReflection = true;
			if (const auto* templePart = templeParts.TryGet(entity); templePart != nullptr)
			{
				const bool roomDrawn = Locator::temple::value().IsRoomDrawn(templePart->room);
				inMainView = roomDrawn && detail_level::TempleGlowsShown(detail, false);
				inReflection = roomDrawn && openblack::temple::floor_reflection::Reflects(templePart->room) &&
				               detail_level::TempleGlowsShown(detail, true);
				if (!inMainView && !inReflection)
				{
					return;
				}
			}
			// A sprite whose texture the cache does not have is not drawn
			const auto found =
			    sprite_textures::FindTextures(sprite, [&textures](entt::id_type id) { return textures.Find(id); });
			if (!found.has_value())
			{
				return;
			}
			// A sprite that moves between the turns is drawn at its drawn place
			const auto placed = drawnPlaces.Of(entity, transform);
			auto modelMatrix = glm::mat4(1.0f);
			modelMatrix = glm::translate(modelMatrix, placed.position);
			modelMatrix *= glm::mat4(placed.rotation);
			modelMatrix = glm::scale(modelMatrix, placed.scale);
			// The shader multiplies the tint by the texture's alpha, which for alpha blending gives colours premultiplied
			// by alpha when the tint is
			const auto tint = sprite.additive ? sprite.tint : glm::vec4(glm::vec3(sprite.tint) * sprite.tint.a, sprite.tint.a);
			sprites.push_back({
			    .texture = found->texture,
			    .alpha = found->alpha,
			    .model = modelMatrix,
			    .position = placed.position,
			    .sortPoint = SpriteSortPoint(from, highlightSprites, entity, placed.position),
			    .sampleRect = glm::vec4(sprite.uvExtent, sprite.uvMin),
			    .params = glm::vec4(sprite.facesCamera ? 1.0f : 0.0f, sprite.alpha.has_value() ? 1.0f : 0.0f,
			                        sprite.additive ? 1.0f : 0.0f, 0.0f),
			    .tint = tint,
			    .additive = sprite.additive,
			    .inMainView = inMainView,
			    .inReflection = inReflection,
			});
		});
	};
	// The temple's rooms have sprites of their own: their glows, and the flames and smoke of the creature's room
	if (Locator::temple::has_value() && Locator::temple::value().Active())
	{
		collect(Locator::temple::value().GetRooms());
	}
	collect(Locator::entitiesRegistry::value());
	// The things that only the frames make, as the marks over the disciples, have sprites too
	if (Locator::drawnRegistry::has_value())
	{
		collect(Locator::drawnRegistry::value());
	}
}

void Renderer::DrawPassSprites(const DrawSceneDesc& desc, const ScenePass& pass) const
{
	const DrawGroupScope drawGroup(_shaderManager->GetMainEncoder(), DrawGroup::Sprites);
	auto& profiler = Locator::profiler::value();
	const auto translucentViewId = pass.translucentViewId;
	const auto cameraOrigin = pass.cameraOrigin;
	const auto* spriteShader = _shaderManager->GetShader("Sprite");
	auto subSection = profiler.BeginScoped(IsMirrorScene(desc.viewId) ? Profiler::Stage::ReflectionDrawSprites
	                                                                  : Profiler::Stage::MainPassDrawSprites);

	if (desc.drawSprites)
	{
		// A warm-up draws a sprite of no size for each way that sprites blend, as the first sprites draw
		if (_warmingUp)
		{
			const auto hidden = glm::mat4(0.0f);
			for (const bool additive : {false, true})
			{
				bgfx::setTransform(glm::value_ptr(hidden));
				_plane->GetVertexBuffer().Bind();
				bgfx::setState(SpriteState(additive));
				spriteShader->Submit(static_cast<bgfx::ViewId>(translucentViewId));
			}
		}
		// The view of this pass. A sprite out of it puts no pixel on the screen, so the pass does not draw it.
		const auto seenBy = SceneFrustum(desc);
		const bool reflection = IsMirrorScene(desc.viewId);
		for (const auto& sprite : desc.frame->sprites)
		{
			if (!sprite.ShownIn(reflection))
			{
				continue;
			}
			if (!_warmingUp &&
			    !view_frustum::SeesSphere(seenBy, sprite.position,
			                              view_frustum::QuadRadius(glm::mat3(sprite.model)) + view_frustum::k_BoxMargin))
			{
				continue;
			}
			bgfx::setTransform(glm::value_ptr(sprite.model));
			spriteShader->SetUniformValue("u_sampleRect", glm::value_ptr(sprite.sampleRect));
			spriteShader->SetUniformValue("u_spriteParams", glm::value_ptr(sprite.params));
			spriteShader->SetTextureSampler("s_alpha", 1, *sprite.alpha);
			spriteShader->SetUniformValue("u_tint", glm::value_ptr(sprite.tint));
			spriteShader->SetTextureSampler("s_diffuse", 0, *sprite.texture);
			_plane->GetVertexBuffer().Bind();
			bgfx::setState(SpriteState(sprite.additive));
			spriteShader->Submit(static_cast<bgfx::ViewId>(translucentViewId), zsort::Depth(sprite.sortPoint, cameraOrigin));
		}
		DrawTempleLeashes(desc);
	}
}

void Renderer::SetPassDebugMode(const DrawSceneDesc& desc) const
{
	// Enable stats or debug text.
	auto debugMode = BGFX_DEBUG_NONE;
	if (_bgfxDebug)
	{
		debugMode |= BGFX_DEBUG_STATS;
	}
	if (desc.wireframe)
	{
		debugMode |= BGFX_DEBUG_WIREFRAME;
	}
	if (_bgfxProfile)
	{
		debugMode |= BGFX_DEBUG_PROFILER;
	}
	bgfx::setDebug(debugMode);
}
