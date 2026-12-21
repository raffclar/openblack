/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <bgfx/bgfx.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/matrix.hpp>

#include "3D/L3DMesh.h"
#include "Camera/Camera.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreatureRig.h"
#include "Creature/TattooMenu.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCopy.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureHandGlows.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureHairSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "EngineConfig.h"
#include "Graphics/DrawLoadBlock.h"
#include "Graphics/DrawnFrame.h"
#include "Graphics/FilmGlows.h"
#include "Graphics/FrameBuffer.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/InstanceDesc.h"
#include "Graphics/PixelCentres.h"
#include "Graphics/ShaderManager.h"
#include "Locator.h"
#include "Renderer.h"
#include "Resources/ResourcesInterface.h"

namespace openblack::graphics
{

namespace
{
/// The instances of the creatures that the interface shows, one for each player
constexpr uint16_t k_MostShown = 4;
} // namespace

void Renderer::ShowInterfaceCreatures(interface_creatures::Request request) noexcept
{
	_interfaceCreatures = std::move(request);
}

void Renderer::CollectInterfaceCreatures(DrawnCreatures& creatures, const DrawSceneDesc& desc) const
{
	if (!_interfaceCreatures.has_value())
	{
		return;
	}
	// Each request shows for one frame of the scene only
	const auto request = std::move(*_interfaceCreatures);
	_interfaceCreatures.reset();
	if (request.creatures.empty() || desc.camera == nullptr || request.viewSize.x <= 0.0f || request.viewSize.y <= 0.0f)
	{
		return;
	}

	// One camera goes round all the creatures, over the interface's space, with the depth cleared before them
	const auto view = interface_creatures::View(request.turn);
	const auto projection = interface_creatures::SpaceProjection(desc.camera->GetProjectionMatrix());
	DrawnCreatures::Interface shown {
	    .view = view,
	    .onTarget = pixel_centres::OnTarget(projection, request.viewSize),
	    .viewOrigin = request.viewOrigin,
	    .viewSize = request.viewSize,
	    .models = {},
	    .bodies = {},
	};

	const auto& meshes = Locator::resources::value().GetMeshes();
	for (const auto& wanted : request.creatures)
	{
		if (shown.models.size() == k_MostShown || !desc.entities.Valid(wanted.creature))
		{
			continue;
		}
		const auto* mesh = desc.entities.TryGet<const ecs::components::Mesh>(wanted.creature);
		const auto* creature = desc.entities.TryGet<const ecs::components::Creature>(wanted.creature);
		const auto* transform = desc.entities.TryGet<const ecs::components::Transform>(wanted.creature);
		if (mesh == nullptr || creature == nullptr || transform == nullptr || !meshes.Contains(mesh->id))
		{
			continue;
		}
		const auto body = meshes.Handle(mesh->id);
		const auto* animation = desc.entities.TryGet<const ecs::components::CreatureAnimation>(wanted.creature);
		const bool posed = animation != nullptr && animation->boneMatrices.size() == body->GetBoneMatrices().size();
		const auto bones =
		    posed ? std::span<const glm::mat4>(animation->boneMatrices) : std::span<const glm::mat4>(body->GetBoneMatrices());
		if (bones.empty())
		{
			continue;
		}
		// The creature goes to the point under its place on the screen, at its depth, its bones' middle and its feet there
		// The interface's space is the game's default screen, which the whole interface takes
		const auto depth = interface_creatures::Depth(ecs::components::ShownSize(*creature), wanted.size, 1.0f);
		const auto point =
		    interface_creatures::PointFromScreen(view, projection, interface_creatures::k_Space, wanted.anchor, depth);
		// The drawn bones go with the place where the frame draws the body
		const auto drawnPlace = ecs::components::DrawnTransform(*transform, animation);
		const auto model = creature::PlacementMatrix(drawnPlace.position, drawnPlace.rotation, drawnPlace.scale);
		const auto move =
		    glm::translate(glm::mat4(1.0f), interface_creatures::MoveToPoint(point, model, bones, drawnPlace.position.y));
		shown.models.push_back(move * model);

		// The body finds its bones in the texture of the posed bones when the world draws the same bones
		DrawnCreatures::InterfaceBody drawn {
		    .mesh = mesh->id,
		    .bones = std::vector<glm::mat4>(bones.begin(), bones.end()),
		    .firstBone = FirstBoneOf(bones),
		    .shape = std::nullopt,
		    .eyes = std::nullopt,
		};
		if (const auto* morph = desc.entities.TryGet<const ecs::components::CreatureMorph>(wanted.creature); morph != nullptr)
		{
			drawn.shape = ShapeOf(creature->species, false, morph->vertices);
			if (const auto skins = _creatureSkins.find(wanted.creature); skins != _creatureSkins.end())
			{
				drawn.shape->skins = skins->second.drawn;
			}
		}
		// Its eyes move with it
		if (const auto* eyes = desc.entities.TryGet<const ecs::components::CreatureEyes>(wanted.creature); eyes != nullptr)
		{
			drawn.eyes = *eyes;
			for (auto& eye : drawn.eyes->drawn)
			{
				if (eye.eyeball.has_value())
				{
					eye.eyeball = move * *eye.eyeball;
				}
				if (eye.eyelid.has_value())
				{
					eye.eyelid = move * *eye.eyelid;
				}
			}
		}
		shown.bodies.push_back(std::move(drawn));
	}
	creatures.interfaceCreatures = std::move(shown);
}

void Renderer::DrawInterfaceCreatures(const DrawnCreatures::Interface& shown, const InterfaceCreatureBody& drawBody) const
{
	// The draw loads no resource
	const DrawLoadBlock blockLoads(Locator::resources::value(), !_warmingUp);
	if (!_interfaceCreatureInstances.has_value())
	{
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_interfaceCreatureInstances = fromBgfx(bgfx::createDynamicVertexBuffer(k_MostShown, layout));
		// Each draw gives the instances first, thus the device keeps no copy after a restore
		bgfx::setDeviceRestoreByApplication(toBgfx(*_interfaceCreatureInstances));
	}

	// One camera goes round all the creatures, over the interface's space, with the depth cleared before them
	const auto viewId = static_cast<bgfx::ViewId>(RenderPass::InterfaceCreatures);
	bgfx::setViewClear(viewId, BGFX_CLEAR_DEPTH, 0, 0.0f, 0);
	bgfx::setViewRect(viewId, static_cast<uint16_t>(shown.viewOrigin.x), static_cast<uint16_t>(shown.viewOrigin.y),
	                  static_cast<uint16_t>(shown.viewSize.x), static_cast<uint16_t>(shown.viewSize.y));
	bgfx::setViewTransform(viewId, &shown.view, &shown.onTarget);
	bgfx::touch(viewId);
	if (shown.models.empty())
	{
		return;
	}

	std::vector<ecs::systems::RenderContext::ObjectInstance> instances;
	instances.reserve(shown.models.size());
	for (const auto& model : shown.models)
	{
		instances.push_back({.model = model});
	}
	bgfx::update(toBgfx(*_interfaceCreatureInstances), 0,
	             bgfx::copy(instances.data(), static_cast<uint32_t>(instances.size() * sizeof(instances.front()))));
	// Each body with its eyes and with no hair. The hair stays where the creature is in the world, so it is not on the
	// body in the box.
	for (size_t i = 0; i < shown.bodies.size(); ++i)
	{
		const auto& body = shown.bodies.at(i);
		std::optional<L3DMeshSubmitDesc::MorphTargets> targets;
		if (body.shape.has_value())
		{
			targets = L3DMeshSubmitDesc::MorphTargets {
			    .meshes = body.shape->meshes,
			    .weights = body.shape->weights,
			    .skins = body.shape->skins,
			    .blendSeams = body.shape->blendSeams,
			};
		}
		drawBody(body.mesh, static_cast<uint32_t>(i), body.bones, body.firstBone, targets.has_value() ? &*targets : nullptr,
		         body.eyes.has_value() ? &*body.eyes : nullptr);
	}
}

} // namespace openblack::graphics

namespace openblack::graphics
{

void Renderer::ShowMenuCreature(interface_creatures::MenuCreature creature) noexcept
{
	_menuCreature = creature;
}

void Renderer::CollectMenuCreature(DrawnCreatures& creatures) const
{
	if (!_menuCreature.has_value())
	{
		return;
	}
	// Each request shows for one frame of the scene only
	const auto shown = *_menuCreature;
	_menuCreature.reset();
	// The copy and its creature are things of the drawn registry
	if (shown.viewSize.x <= 0.0f || shown.viewSize.y <= 0.0f || !Locator::drawnRegistry::has_value() ||
	    !Locator::drawnRegistry::value().Valid(shown.copy))
	{
		return;
	}
	const auto& drawn = Locator::drawnRegistry::value();
	const auto* copy = drawn.TryGet<const ecs::components::CreatureCopy>(shown.copy);
	const auto* transform = drawn.TryGet<const ecs::components::Transform>(shown.copy);
	const auto* animation = drawn.TryGet<const ecs::components::CreatureAnimation>(shown.copy);
	if (copy == nullptr || transform == nullptr || !drawn.Valid(copy->creature))
	{
		return;
	}
	const auto* mesh = drawn.TryGet<const ecs::components::Mesh>(copy->creature);
	const auto* creature = drawn.TryGet<const ecs::components::Creature>(copy->creature);
	const auto* morph = drawn.TryGet<const ecs::components::CreatureMorph>(copy->creature);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (mesh == nullptr || creature == nullptr || !meshes.Contains(mesh->id))
	{
		return;
	}
	const auto body = meshes.Handle(mesh->id);
	const bool posed = animation != nullptr && animation->boneMatrices.size() == body->GetBoneMatrices().size();
	const auto bones =
	    posed ? std::span<const glm::mat4>(animation->boneMatrices) : std::span<const glm::mat4>(body->GetBoneMatrices());
	if (bones.empty())
	{
		return;
	}

	DrawnCreatures::Menu kept {
	    .view = shown.view,
	    .onTarget = pixel_centres::OnTarget(shown.projection, shown.viewSize),
	    .viewOrigin = shown.viewOrigin,
	    .viewSize = shown.viewSize,
	    .model = creature::PlacementMatrix(transform->position, transform->rotation, transform->scale),
	    .mesh = mesh->id,
	    .bones = std::vector<glm::mat4>(bones.begin(), bones.end()),
	    .shape = std::nullopt,
	    .eyes = std::nullopt,
	    .hair = std::nullopt,
	    .position = transform->position,
	    .layers = {},
	};
	if (morph != nullptr)
	{
		kept.shape = ShapeOf(creature->species, false, morph->vertices);
		if (const auto skins = _drawnCreatureSkins.find(copy->creature); skins != _drawnCreatureSkins.end())
		{
			kept.shape->skins = skins->second.drawn;
		}
	}
	if (const auto* eyes = drawn.TryGet<const ecs::components::CreatureEyes>(shown.copy); eyes != nullptr)
	{
		kept.eyes = *eyes;
	}
	const auto* hair = drawn.TryGet<const ecs::components::CreatureHair>(shown.copy);
	kept.layers = tattoo_menu::DrawOrder(hair != nullptr, creatures.hairShown);
	if (hair != nullptr && std::ranges::find(kept.layers, tattoo_menu::Layer::Hair) != kept.layers.end())
	{
		kept.hair = *hair;
	}
	creatures.menuCreature = std::move(kept);
}

void Renderer::DrawMenuCreature(const DrawSceneDesc& desc, const DrawnCreatures::Menu& shown,
                                const InterfaceCreatureBody& drawBody) const
{
	// The draw loads no resource
	const DrawLoadBlock blockLoads(Locator::resources::value(), !_warmingUp);
	// The editor's camera over the dialogs' space, with the depth cleared: the creature is drawn over the dialog and
	// in front of nothing else
	const auto viewId = static_cast<bgfx::ViewId>(RenderPass::MenuCreature);
	bgfx::setViewClear(viewId, BGFX_CLEAR_DEPTH, 0, 0.0f, 0);
	bgfx::setViewRect(viewId, static_cast<uint16_t>(shown.viewOrigin.x), static_cast<uint16_t>(shown.viewOrigin.y),
	                  static_cast<uint16_t>(shown.viewSize.x), static_cast<uint16_t>(shown.viewSize.y));
	bgfx::setViewTransform(viewId, &shown.view, &shown.onTarget);
	// The body, its eyes and then its hair, in the order they are given, so the hair blends over the body
	_shaderManager->SetViewOrder(RenderPass::MenuCreature, ViewOrder::Sequential);
	bgfx::touch(viewId);

	if (!_menuCreatureInstance.has_value())
	{
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_menuCreatureInstance = fromBgfx(bgfx::createDynamicVertexBuffer(1, layout));
		// Each draw gives the instances first, thus the device keeps no copy after a restore
		bgfx::setDeviceRestoreByApplication(toBgfx(*_menuCreatureInstance));
	}
	const ecs::systems::RenderContext::ObjectInstance instance {.model = shown.model};
	bgfx::update(toBgfx(*_menuCreatureInstance), 0, bgfx::copy(&instance, sizeof(instance)));

	std::optional<L3DMeshSubmitDesc::MorphTargets> targets;
	if (shown.shape.has_value())
	{
		targets = L3DMeshSubmitDesc::MorphTargets {
		    .meshes = shown.shape->meshes,
		    .weights = shown.shape->weights,
		    .skins = shown.shape->skins,
		    .blendSeams = shown.shape->blendSeams,
		};
	}
	for (const auto layer : shown.layers)
	{
		switch (layer)
		{
		case tattoo_menu::Layer::Body:
			drawBody(shown.mesh, 0, shown.bones, std::nullopt, targets.has_value() ? &*targets : nullptr,
			         shown.eyes.has_value() ? &*shown.eyes : nullptr);
			break;
		case tattoo_menu::Layer::Hair:
			// Its own hair, which hangs from its own pose, faces the editor's eye
			if (shown.hair.has_value())
			{
				DrawCreatureHair(desc, *shown.hair, shown.position, RenderPass::MenuCreature,
				                 glm::vec3(glm::inverse(shown.view)[3]));
			}
			break;
		}
	}
}

void Renderer::FillFilmCreature(DrawnFrame& frame, const interface_creatures::FilmCreature& shown) const
{
	auto& film = frame.creatures.filmCreature;
	film.reset();
	// The film's motes, which the film's effects draw with its stars
	_filmParticleFrame.Clear();
	_filmGlowModels.clear();
	if (Locator::liquidParticleSystem::has_value())
	{
		Locator::liquidParticleSystem::value().CollectDrawFrame(_filmParticleFrame);
	}
	if (Locator::entitiesRegistry::has_value())
	{
		NameShellMeshes(_filmParticleFrame, Locator::entitiesRegistry::value());
	}
	// The copy is a thing of the drawn registry, and its creature a thing of the land
	if (!shown.copyShown || !Locator::drawnRegistry::has_value() || !Locator::entitiesRegistry::has_value() ||
	    !Locator::drawnRegistry::value().Valid(shown.copy))
	{
		return;
	}
	const auto& copies = Locator::drawnRegistry::value();
	const auto& bodies = Locator::entitiesRegistry::value();
	const auto* copy = copies.TryGet<const ecs::components::CreatureCopy>(shown.copy);
	const auto* transform = copies.TryGet<const ecs::components::Transform>(shown.copy);
	const auto* animation = copies.TryGet<const ecs::components::CreatureAnimation>(shown.copy);
	if (copy == nullptr || transform == nullptr || !bodies.Valid(copy->creature))
	{
		return;
	}
	const auto* mesh = bodies.TryGet<const ecs::components::Mesh>(copy->creature);
	const auto* creature = bodies.TryGet<const ecs::components::Creature>(copy->creature);
	// The copy is drawn with its own shape
	const auto* morph = ecs::components::ShapeOfCopy(copies, shown.copy, bodies);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (mesh == nullptr || creature == nullptr || morph == nullptr || !meshes.Contains(mesh->id))
	{
		return;
	}
	const auto body = meshes.Handle(mesh->id);
	const bool posed = animation != nullptr && animation->boneMatrices.size() == body->GetBoneMatrices().size();
	const auto bones =
	    posed ? std::span<const glm::mat4>(animation->boneMatrices) : std::span<const glm::mat4>(body->GetBoneMatrices());
	if (bones.empty())
	{
		return;
	}
	DrawnCreatures::Film kept {
	    .model = creature::PlacementMatrix(transform->position, transform->rotation, transform->scale),
	    .mesh = mesh->id,
	    .bones = std::vector<glm::mat4>(bones.begin(), bones.end()),
	    .shape = ShapeOf(creature->species, false, morph->vertices),
	    .eyes = std::nullopt,
	    .hair = std::nullopt,
	    .position = transform->position,
	    .handGlows = std::nullopt,
	};
	// The copy has a skin of its own. The film hides the world, thus the fill of the scene does not send the skin of the
	// copy. This fill sends it. A copy without a skin of its own shows the skin of its creature.
	if (!_warmingUp)
	{
		UploadCreatureSkins(copies, _drawnCreatureSkins);
	}
	if (const auto own = _drawnCreatureSkins.find(shown.copy); own != _drawnCreatureSkins.end())
	{
		kept.shape.skins = own->second.drawn;
	}
	else if (const auto skins = _creatureSkins.find(copy->creature); skins != _creatureSkins.end())
	{
		kept.shape.skins = skins->second.drawn;
	}
	if (const auto* eyes = copies.TryGet<const ecs::components::CreatureEyes>(shown.copy); eyes != nullptr)
	{
		kept.eyes = *eyes;
	}
	if (const auto* hair = copies.TryGet<const ecs::components::CreatureHair>(shown.copy);
	    hair != nullptr && Locator::creatureHairSystem::has_value() && Locator::creatureHairSystem::value().IsShown())
	{
		kept.hair = *hair;
	}
	if (const auto* glows = copies.TryGet<const ecs::components::CreatureHandGlows>(shown.copy); glows != nullptr)
	{
		kept.handGlows = *glows;
		// The glows go into the sort of the film's effects, each at its own place, as the stars and the motes do
		_filmGlowModels = film_glows::Add(_filmParticleFrame, *glows, glm::vec3(glm::inverse(shown.view)[3]),
		                                  GlowShellHalfDiagonal(), Locator::config::value().maximumDetail);
	}
	film = std::move(kept);
}

void Renderer::DrawFilmCreature(const DrawSceneDesc& desc, const interface_creatures::FilmCreature& shown) const
{
	if (shown.viewSize.x <= 0.0f || shown.viewSize.y <= 0.0f)
	{
		return;
	}
	// The film hides the world, thus the frame has no fill of its effects. The film's draws read the rest of the copy.
	_drawnFrame = desc.frame;
	// The draw loads no resource
	const DrawLoadBlock blockLoads(Locator::resources::value(), !_warmingUp);
	// The film's camera over the film's picture, with the depth cleared: the renderer draws the creature over the
	// picture and in front of nothing else
	const auto viewId = static_cast<bgfx::ViewId>(RenderPass::FilmCreature);
	bgfx::setViewClear(viewId, BGFX_CLEAR_DEPTH, 0, 0.0f, 0);
	bgfx::setViewRect(viewId, static_cast<uint16_t>(shown.viewOrigin.x), static_cast<uint16_t>(shown.viewOrigin.y),
	                  static_cast<uint16_t>(shown.viewSize.x), static_cast<uint16_t>(shown.viewSize.y));
	const auto onTarget = pixel_centres::OnTarget(shown.projection, shown.viewSize);
	bgfx::setViewTransform(viewId, &shown.view, &onTarget);
	// The body, its eyes, its hair and the glows on its hands, then the effects, in the order they are given, so each
	// blends over what is before it
	_shaderManager->SetViewOrder(RenderPass::FilmCreature, ViewOrder::Sequential);
	bgfx::touch(viewId);
	if (shown.copyShown && desc.frame->creatures.filmCreature.has_value())
	{
		DrawFilmCopy(desc, shown, *desc.frame->creatures.filmCreature);
	}
	DrawFilmEffects(shown);
}

void Renderer::DrawFilmCopy(const DrawSceneDesc& desc, const interface_creatures::FilmCreature& shown,
                            const DrawnCreatures::Film& copy) const
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(copy.mesh))
	{
		return;
	}
	const auto body = meshes.Handle(copy.mesh);

	if (!_filmCreatureInstance.has_value())
	{
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_filmCreatureInstance = fromBgfx(bgfx::createDynamicVertexBuffer(1, layout));
		// Each draw gives the instances first, thus the device keeps no copy after a restore
		bgfx::setDeviceRestoreByApplication(toBgfx(*_filmCreatureInstance));
	}
	const ecs::systems::RenderContext::ObjectInstance instance {.model = copy.model};
	bgfx::update(toBgfx(*_filmCreatureInstance), 0, bgfx::copy(&instance, sizeof(instance)));

	L3DMeshSubmitDesc::MorphTargets targets {
	    .meshes = copy.shape.meshes,
	    .weights = copy.shape.weights,
	    .skins = copy.shape.skins,
	    .blendSeams = copy.shape.blendSeams,
	};

	// The film's light shades the colour of its own in place of the land's light. The renderer adds the second colour
	// after the texture. Nothing of the land or its haze reaches it.
	L3DMeshSubmitDesc submitDesc = {};
	submitDesc.viewId = RenderPass::FilmCreature;
	submitDesc.program = _shaderManager->GetShader("ObjectMorphInstanced");
	submitDesc.state = 0u | BGFX_STATE_WRITE_MASK | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_MSAA;
	submitDesc.useMaterialBlending = true;
	submitDesc.useMaterialCulling = true;
	submitDesc.useMaterialAddressing = true;
	submitDesc.alwaysLit = true;
	submitDesc.groundShadows = false;
	submitDesc.snow = false;
	submitDesc.landLightAndHaze = false;
	submitDesc.modelLight = shown.light;
	// The game lights the copy's posed body vertex by vertex, as it lights all the bodies it poses
	submitDesc.posedModelLight = true;
	submitDesc.objectLook = L3DMeshSubmitDesc::ObjectLook {.colour = shown.colour, .alpha = 1.0f};
	submitDesc.lightAdd = shown.added;
	submitDesc.instanceDesc = std::make_unique<graphics::InstanceDesc>(*_filmCreatureInstance, 0, 1);
	submitDesc.modelMatrices = copy.bones.data();
	submitDesc.matrixCount = static_cast<uint8_t>(copy.bones.size());
	submitDesc.morphTargets = &targets;
	DrawMesh(*body, submitDesc, std::numeric_limits<uint8_t>::max());
	submitDesc.morphTargets = nullptr;

	if (copy.eyes.has_value())
	{
		DrawCreatureEyes(desc, *copy.eyes, submitDesc, 0.0f, 0.0f, 0);
	}
	// Its own hair, which hangs from its own pose, faces the film's camera. The hair takes the colour of its own and the
	// added colour that the body takes.
	if (copy.hair.has_value())
	{
		const creature_hair_light::Colours colours {.light = shown.colour, .added = glm::round(shown.added * 255.0f)};
		DrawCreatureHair(desc, *copy.hair, copy.position, RenderPass::FilmCreature, glm::vec3(glm::inverse(shown.view)[3]),
		                 colours.light, colours.added);
		// The next hair with the environment map takes these colours
		_hairLightCarried = colours;
	}
}

} // namespace openblack::graphics
