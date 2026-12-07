/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

// The physical shield's domes: the solid shield model on the shape of the land, lit where it stands, its alpha textured
// parts added over what is behind

#include <cstdint>

#include <limits>
#include <vector>

#include <bgfx/bgfx.h>
#include <glm/gtx/transform.hpp>

#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "Camera/Camera.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Graphics/DrawnFrame.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/ZSort.h"
#include "Locator.h"
#include "Renderer.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Visual/RenderModes.h"

using namespace openblack;
using namespace openblack::graphics;

void Renderer::DrawShieldDomes(const DrawSceneDesc& desc) const
{
	const bool reflection = IsMirrorScene(desc.viewId);
	if ((desc.viewId != RenderPass::Main && !reflection) || !desc.frame->effects.shieldsShown)
	{
		return;
	}
	auto domes = desc.frame->effects.shieldDomes;
	// A warm-up draws a dome at no size, as the first dome draws
	if (_warmingUp)
	{
		domes.assign(1, {.mesh = resources::HashIdentifier(ecs::components::ShieldDome::k_MeshId),
		                 .position = glm::vec3(0.0f),
		                 .angle = 0.0f,
		                 .scale = 0.0f});
	}
	if (domes.empty())
	{
		return;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto origin = desc.camera->GetOrigin();
	for (const auto& dome : domes)
	{
		if (!meshes.Contains(dome.mesh))
		{
			continue;
		}
		const auto mesh = meshes.Handle(dome.mesh);
		// Its solid shape isn't drawn
		std::vector<uint32_t> hidden;
		const auto& subMeshes = mesh->GetSubMeshes();
		for (uint32_t i = 0; i < subMeshes.size(); ++i)
		{
			if (subMeshes[i]->IsPhysics())
			{
				hidden.push_back(i);
			}
		}
		const glm::mat4 model = glm::translate(dome.position) * glm::rotate(dome.angle, glm::vec3(0.0f, 1.0f, 0.0f)) *
		                        glm::scale(glm::vec3(dome.scale));
		L3DMeshSubmitDesc submitDesc = {};
		submitDesc.viewId = TranslucentPassOf(desc.viewId);
		// The dome takes the shape of the land under it: each vertex goes up by the land under it, less the land under
		// the middle of the dome. The game does this again at each draw, at the size and the angle that it draws.
		submitDesc.program = _shaderManager->GetShader("ObjectHeightMapSingleBone");
		submitDesc.morphWithTerrain = true;
		submitDesc.modelMatrices = &model;
		submitDesc.matrixCount = 1;
		// The dome's model is depth sorted whole, by the key of a placed model at its place
		submitDesc.sortDepth = zsort::ModelDepth(dome.position, origin);
		submitDesc.mirrored = reflection;
		submitDesc.hiddenSubMeshes = hidden;
		// Lit by the land's light where it stands, its materials as made, the alpha textured ones added over what is
		// behind without writing depth. The game fades only its particle effect by the shield's strength, not the dome.
		submitDesc.state =
		    BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GREATER | BGFX_STATE_MSAA;
		submitDesc.useMaterialBlending = true;
		submitDesc.useMaterialCulling = true;
		submitDesc.alphaTexturedAdditive = true;
		DrawMesh(*mesh, submitDesc, std::numeric_limits<uint8_t>::max());
	}
}
