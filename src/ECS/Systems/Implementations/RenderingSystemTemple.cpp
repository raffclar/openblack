/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "RenderingSystemTemple.h"

#include <map>
#include <span>
#include <unordered_map>
#include <unordered_set>

#include <glm/gtx/transform.hpp>

#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/TempleInteriorInterface.h"
#include "3D/TempleSubMeshTexture.h"
#include "Camera/Camera.h"
#include "Creature/CaveCreature.h"
#include "ECS/Components/CreatureCopy.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Stream.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "EngineConfig.h"
#include "Graphics/BonePalette.h"
#include "Graphics/DebugLines.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/ShaderManager.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Temple/TempleFloorReflection.h"
#include "Temple/TemplePeople.h"
#include "Visual/DetailLevel.h"

using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// The temple's walking worshippers are drawn a light grey, and darker in the reflection
constexpr glm::vec2 k_PeopleGrey {224.0f / 255.0f, 96.0f / 255.0f};
/// The creature in its room is drawn the same light grey, in the temple's light; the room reflects nothing
constexpr glm::vec2 k_CaveCreatureGrey {224.0f / 255.0f, 224.0f / 255.0f};

/// The mesh of the creature a copy looks like, while the creature is there
std::optional<entt::id_type> CopiedMesh(const openblack::ecs::Registry& registry, const CreatureCopy& copy)
{
	if (!registry.Valid(copy.creature))
	{
		return std::nullopt;
	}
	const auto* mesh = registry.TryGet<const Mesh>(copy.creature);
	return mesh != nullptr ? std::optional(mesh->id) : std::nullopt;
}

/// The hand of the player, whose hand alone is in the temple. The other hand waits at the world's origin, where the
/// temple's rooms are.
entt::entity PlayerHand()
{
	if (!openblack::Locator::handSystem::has_value())
	{
		return entt::null;
	}
	return openblack::Locator::handSystem::value().GetOwnHands()[static_cast<size_t>(HandSystemInterface::Side::Left)];
}
} // namespace

RenderingSystemTemple::~RenderingSystemTemple() = default;

void RenderingSystemTemple::PrepareDrawDescs(bool drawBoundingBox)
{
	const auto& registry = Locator::entitiesRegistry::value();
	// The rooms' meshes are things of the temple's rooms
	const auto& rooms = Locator::temple::value().GetRooms();

	// Count number of instances
	uint32_t instanceCount = 0;
	std::unordered_map<entt::id_type, std::pair<uint32_t, bool>> meshIds;
	// The game draws the room the player is in and the room the camera is on its way into. From the other rooms the
	// main room, which they lead off, is drawn whole only while one of its doors is open, and otherwise just its doors.
	const auto& temple = Locator::temple::value();
	_loadedRooms.clear();
	for (const auto room : {TempleRoom::Main, TempleRoom::CreatureCave, TempleRoom::Challenge, TempleRoom::Credits,
	                        TempleRoom::Multi, TempleRoom::Options, TempleRoom::SaveGame})
	{
		if (temple.IsRoomDrawn(room))
		{
			_loadedRooms.insert(room);
		}
	}
	const bool mainRoomDoorsOnly = !_loadedRooms.contains(TempleRoom::Main);
	if (mainRoomDoorsOnly)
	{
		_loadedRooms.insert(TempleRoom::Main);
	}

	auto prep = [&meshIds, &instanceCount](const Mesh& mesh, bool morphWithTerrain) {
		auto count = meshIds.insert(std::make_pair(mesh.id, std::make_pair(mesh.submeshId, morphWithTerrain)));
		count.first->second.first++;
		instanceCount++;
	};

	// The game mirrors the main room and each picture room, without the floor, the pool or the domes, through the plane
	// of the room's origin. Then it draws the floor over the reflection, blended by the floor's alpha.
	std::unordered_set<entt::id_type> mirroredMeshIds;
	std::unordered_map<entt::id_type, uint8_t> reflectiveMeshIds;
	std::unordered_set<entt::id_type> doorMeshIds;
	std::unordered_set<entt::id_type> otherRoomMeshIds;
	std::unordered_set<entt::id_type> waterMeshIds;
	std::unordered_set<entt::id_type> sideRoomMeshIds;
	std::unordered_map<entt::id_type, TempleRoom> roomMeshIds;
	const auto currentRoom = temple.GetCurrentRoom();
	const bool templeReflected = graphics::detail_level::TempleReflected(Locator::config::value().detail);
	rooms.Each<const Mesh, const Transform, const TempleInteriorPart>(
	    [this, &prep, &mirroredMeshIds, &reflectiveMeshIds, &doorMeshIds, &otherRoomMeshIds, &waterMeshIds, &sideRoomMeshIds,
	     &roomMeshIds, mainRoomDoorsOnly, currentRoom,
	     templeReflected](const Mesh& mesh, const Transform& /* unused */, const TempleInteriorPart& templePart) {
		    if (!_loadedRooms.contains(templePart.room))
		    {
			    return;
		    }
		    if (templePart.room != currentRoom)
		    {
			    otherRoomMeshIds.insert(mesh.id);
		    }
		    if (templePart.mesh == TempleInteriorMesh::Water)
		    {
			    waterMeshIds.insert(mesh.id);
		    }
		    // The renderer draws the main room's pool itself, twice (Renderer::DrawTemplePool)
		    if (templePart.mesh == TempleInteriorMesh::Pool)
		    {
			    return;
		    }
		    if (templePart.room != TempleRoom::Main)
		    {
			    sideRoomMeshIds.insert(mesh.id);
		    }
		    if (templePart.mesh == TempleInteriorMesh::Room)
		    {
			    roomMeshIds.emplace(mesh.id, templePart.room);
		    }
		    if (templePart.room == TempleRoom::Main && mainRoomDoorsOnly)
		    {
			    // The game draws just the room's mesh, and of that just the doors
			    if (templePart.mesh == TempleInteriorMesh::Room)
			    {
				    prep(mesh, false);
				    doorMeshIds.insert(mesh.id);
			    }
			    return;
		    }
		    {
			    prep(mesh, false);
			    // Below Maximum detail the floors reflect nothing
			    if (!templeReflected || !openblack::temple::floor_reflection::Reflects(templePart.room))
			    {
				    return;
			    }
			    if (templePart.mesh == TempleInteriorMesh::Room)
			    {
				    mirroredMeshIds.insert(mesh.id);
			    }
			    else if (templePart.mesh == TempleInteriorMesh::Floor)
			    {
				    reflectiveMeshIds.emplace(mesh.id, openblack::temple::floor_reflection::FloorAlpha(templePart.room));
			    }
		    }
	    });
	// The game draws the player's hand in the temple too, while the hand is in its temple state
	const auto playerHand = PlayerHand();
	registry.Each<const Mesh, const Transform, const Hand>(
	    [&prep, playerHand](const entt::entity entity, const Mesh& mesh, const Transform& /*unused*/, const Hand& /*unused*/) {
		    if (entity == playerHand)
		    {
			    prep(mesh, false);
		    }
	    });

	// The player's worshippers walking about the temple, those of a model drawn together, each posed by its own bones
	std::map<entt::id_type, uint32_t> peopleCounts;
	for (const auto& person : temple.GetPeople())
	{
		++peopleCounts[person.mesh];
		++instanceCount;
	}
	// The player's creature in its room, drawn one by one as the creatures are
	std::map<entt::id_type, uint32_t> creatureCounts;
	if (_loadedRooms.contains(TempleRoom::CreatureCave))
	{
		rooms.Each<const CreatureCopy, const CaveCreature, const Transform>(
		    [&registry, &creatureCounts, &instanceCount](const CreatureCopy& copy, const CaveCreature& /*unused*/,
		                                                 const Transform& /*unused*/) {
			    if (const auto mesh = CopiedMesh(registry, copy); mesh.has_value())
			    {
				    ++creatureCounts[*mesh];
				    ++instanceCount;
			    }
		    });
	}

	if (drawBoundingBox)
	{
		instanceCount *= 2;
	}

	// Recreate instancing uniform buffer if it is too small
	if (_renderContext.instanceUniforms.size() < instanceCount)
	{
		if (bgfx::isValid(toBgfx(_renderContext.instanceUniformBuffer)))
		{
			bgfx::destroy(toBgfx(_renderContext.instanceUniformBuffer));
		}
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_renderContext.instanceUniformBuffer = graphics::fromBgfx(bgfx::createDynamicVertexBuffer(instanceCount, layout));
		bgfx::setDeviceRestoreByApplication(toBgfx(_renderContext.instanceUniformBuffer));
		_renderContext.instanceUniforms.resize(instanceCount);
		_renderContext.instanceLevels.resize(instanceCount);
	}

	// Determine uniform buffer offsets and instance count for draw
	uint32_t offset = 0;
	_renderContext.instancedDrawDescs.clear();
	for (const auto& [meshId, desc] : meshIds)
	{
		auto [drawDesc, _] = _renderContext.instancedDrawDescs.emplace(std::piecewise_construct,
		                                                               std::forward_as_tuple(graphics::RigidList(meshId)),
		                                                               std::forward_as_tuple(offset, desc.first, desc.second));
		// Every room part is drawn whole, however far off
		drawDesc->second.filled = desc.first;
		drawDesc->second.hiddenFromReflection = !mirroredMeshIds.contains(meshId);
		if (const auto reflective = reflectiveMeshIds.find(meshId); reflective != reflectiveMeshIds.end())
		{
			drawDesc->second.showsReflection = true;
			drawDesc->second.reflectionCoverAlpha = reflective->second;
		}
		drawDesc->second.onlyJoints = doorMeshIds.contains(meshId);
		// Each side room has its own copy of its door to the main room (the creature's room's "door arch03", joint 3),
		// which is lit by the room's lightmap and pokes up above the arch of the doorway. Drawn shut, in place, it shows
		// as a grey slab above the rotunda with a red edge, where the game shows nothing.
		// The game never shows it because it keeps the doors' joint matrices in the same table that skinned meshes
		// write their bones into: preparing the hand for drawing writes the hand's bones there, and the options room
		// sets the door matrices again after drawing the hand to put the doors back. The side room's door is presumably
		// drawn with a bone in its slot instead, which throws it out of its doorway.
		// TODO(temple): which bone it is turned by, and where that puts it, needs the game run under a debugger. Until then the
		// side rooms' doors are drawn only while they swing.
		drawDesc->second.hideShutJoints = sideRoomMeshIds.contains(meshId);
		// The game draws each primitive of the temple's meshes by its material, blended or not, in their order. The
		// meshes of nothing but blended primitives, as the rooms' domes and floors are, go over the rest.
		if (meshId != Hand::k_MeshId)
		{
			drawDesc->second.materialBlending = true;
			drawDesc->second.materialCulling = true;
			const auto mesh = Locator::resources::value().GetMeshes().Handle(meshId);
			bool allBlended = true;
			for (const auto& subMesh : mesh->GetSubMeshes())
			{
				for (const auto& primitive : subMesh->GetPrimitives())
				{
					allBlended = allBlended && primitive.blend != decltype(primitive.blend)::Disabled;
				}
			}
			drawDesc->second.translucent = allBlended;
		}
		drawDesc->second.behindCurrentRoom = otherRoomMeshIds.contains(meshId);
		// The game draws each scroll with its own material, the texture its room wrote
		if (const auto room = roomMeshIds.find(meshId); room != roomMeshIds.end())
		{
			for (const auto& scroll : temple.GetScrollTextures(room->second))
			{
				drawDesc->second.subMeshTextures.emplace_back(scroll.subMesh, scroll.texture);
				if (scroll.picture)
				{
					drawDesc->second.pictureSubMeshes.push_back(scroll.subMesh);
				}
			}
			for (const auto& glow : temple.GetControlGlows(room->second))
			{
				drawDesc->second.subMeshGlows.emplace_back(glow.subMesh, glow.colour);
			}
			for (const auto& moved : temple.GetControlOffsets(room->second))
			{
				drawDesc->second.subMeshOffsets.emplace_back(moved.subMesh, moved.offset);
			}
			drawDesc->second.hiddenSubMeshes = temple.GetHiddenSubMeshes(room->second);
			const auto controls = temple.GetControlSubMeshes(room->second);
			drawDesc->second.controlSubMeshes.assign(controls.begin(), controls.end());
		}
		// The creature's room draws its water by the materials' alpha, sliding its texture down it
		if (waterMeshIds.contains(meshId))
		{
			drawDesc->second.translucent = true;
			drawDesc->second.uvOffset = temple.GetWaterfallSlide();
		}
		if (drawDesc->second.onlyJoints)
		{
			drawDesc->second.hiddenFromReflection = true;
		}
		offset += desc.first;
	}
	for (const auto& [meshId, count] : peopleCounts)
	{
		auto [drawDesc, _] = _renderContext.instancedDrawDescs.emplace(std::piecewise_construct,
		                                                               std::forward_as_tuple(graphics::RigidList(meshId)),
		                                                               std::forward_as_tuple(offset, count, false));
		drawDesc->second.perEntity = true;
		drawDesc->second.bonePalette = true;
		drawDesc->second.filled = count;
		drawDesc->second.templeGrey = k_PeopleGrey;
		offset += count;
	}
	for (const auto& [meshId, count] : creatureCounts)
	{
		auto [drawDesc, _] = _renderContext.instancedDrawDescs.emplace(std::piecewise_construct,
		                                                               std::forward_as_tuple(graphics::RigidList(meshId)),
		                                                               std::forward_as_tuple(offset, count, false));
		drawDesc->second.perEntity = true;
		drawDesc->second.hiddenFromReflection = true;
		drawDesc->second.templeGrey = k_CaveCreatureGrey;
		offset += count;
	}
}

void RenderingSystemTemple::PrepareDrawUploadUniforms(bool drawBoundingBox)
{
	const auto& registry = Locator::entitiesRegistry::value();
	// The rooms' meshes are things of the temple's rooms
	const auto& rooms = Locator::temple::value().GetRooms();

	// Store offsets of uniforms for descs
	std::map<entt::id_type, uint32_t> uniformOffsets;

	// Set transforms for instanced draw at offsets
	rooms.Each<const Mesh, const Transform, const TempleInteriorPart>(
	    [this, &uniformOffsets, drawBoundingBox](const Mesh& mesh, const Transform& transform,
	                                             const TempleInteriorPart& templePart) {
		    auto l3dMesh = entt::locator<resources::ResourcesInterface>::value().GetMeshes().Handle(mesh.id);

		    // The parts PrepareDrawDescs left out, as the main room's but its doors from the other rooms, have no draw
		    auto desc = _renderContext.instancedDrawDescs.find(graphics::RigidList(mesh.id));
		    if (_loadedRooms.contains(templePart.room) && desc != _renderContext.instancedDrawDescs.end())
		    {
			    auto offset = uniformOffsets.insert(std::make_pair(mesh.id, 0));

			    auto modelMatrix = glm::mat4(transform.rotation);
			    modelMatrix = glm::translate(modelMatrix, transform.position * transform.rotation);
			    modelMatrix = glm::scale(modelMatrix, transform.scale);

			    const uint32_t idx = desc->second.offset + offset.first->second;
			    _renderContext.instanceUniforms[idx] = {.model = modelMatrix};
			    if (drawBoundingBox)
			    {
				    auto box = l3dMesh->GetBoundingBox();
				    auto boxMatrix = modelMatrix * glm::translate(box.Center()) * glm::scale(box.Size());
				    _renderContext.instanceUniforms[idx + _renderContext.instanceUniforms.size() / 2] = {.model = boxMatrix};
			    }
			    offset.first->second++;
		    }
	    });
	registry.Each<const Mesh, const Transform, const Hand>(
	    [this, &uniformOffsets, playerHand = PlayerHand()](const entt::entity entity, const Mesh& mesh,
	                                                       const Transform& transform, const Hand& /*unused*/) {
		    if (entity != playerHand)
		    {
			    return;
		    }
		    auto offset = uniformOffsets.insert(std::make_pair(mesh.id, 0));
		    const auto desc = _renderContext.instancedDrawDescs.find(graphics::RigidList(mesh.id));
		    auto modelMatrix = glm::mat4(transform.rotation);
		    modelMatrix = glm::translate(modelMatrix, transform.position * transform.rotation);
		    modelMatrix = glm::scale(modelMatrix, transform.scale);
		    _renderContext.instanceUniforms[desc->second.offset + offset.first->second] = {.model = modelMatrix};
		    offset.first->second++;
	    });

	// The worshippers' bones go into the palette, and each one's instance says where they start
	_renderContext.bonePalette.clear();
	const auto& meshes = Locator::resources::value().GetMeshes();
	for (const auto& person : Locator::temple::value().GetPeople())
	{
		const auto desc = _renderContext.instancedDrawDescs.find(graphics::RigidList(person.mesh));
		if (desc == _renderContext.instancedDrawDescs.end() || !desc->second.bonePalette)
		{
			continue;
		}
		auto offset = uniformOffsets.insert(std::make_pair(person.mesh, 0));
		const uint32_t idx = desc->second.offset + offset.first->second;
		auto model = person.model;
		const auto& rest = meshes.Handle(person.mesh)->GetBoneMatrices();
		const auto bones =
		    person.bones.size() == rest.size() ? std::span<const glm::mat4>(person.bones) : std::span<const glm::mat4>(rest);
		graphics::bone_palette::SetFirstBone(model, graphics::bone_palette::Append(_renderContext.bonePalette, bones));
		_renderContext.instanceUniforms[idx] = {.model = model};
		offset.first->second++;
	}
	UploadBonePalette();

	// The player's creature in its room, where it stands there, lit from the room's fire
	_renderContext.creatureCopyDraws.clear();
	if (_loadedRooms.contains(TempleRoom::CreatureCave))
	{
		rooms.Each<const CreatureCopy, const CaveCreature, const Transform>(
		    [this, &registry, &uniformOffsets](const entt::entity entity, const CreatureCopy& copy, const CaveCreature& cave,
		                                       const Transform& transform) {
			    const auto mesh = CopiedMesh(registry, copy);
			    const auto desc = mesh.has_value() ? _renderContext.instancedDrawDescs.find(graphics::RigidList(*mesh))
			                                       : _renderContext.instancedDrawDescs.end();
			    if (desc == _renderContext.instancedDrawDescs.end())
			    {
				    return;
			    }
			    auto offset = uniformOffsets.insert(std::make_pair(*mesh, 0));
			    const uint32_t idx = desc->second.offset + offset.first->second;
			    _renderContext.instanceUniforms[idx] = {
			        .model = cave_creature::Placement(transform.position, transform.rotation, transform.scale)};
			    _renderContext.creatureCopyDraws.push_back(
			        {.creature = copy.creature, .copy = entity, .instance = idx, .light = cave.light});
			    offset.first->second++;
		    });
	}

	if (!_renderContext.instanceUniforms.empty())
	{
		const auto size = static_cast<uint32_t>(_renderContext.instanceUniforms.size() * sizeof(RenderContext::ObjectInstance));
		// Copied, never referenced: bgfx's render thread reads the update while the next frame refills these instances
		bgfx::update(toBgfx(_renderContext.instanceUniformBuffer), 0, bgfx::copy(_renderContext.instanceUniforms.data(), size));
	}
}
