/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "L3DSubMesh.h"

#include <cassert>

#include <algorithm>
#include <limits>
#include <span>
#include <vector>

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/component_wise.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "Graphics/GraphicsDeviceInterface.h"
#include "Graphics/IndexBuffer.h"
#include "Graphics/Mesh.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/Texture2D.h"
#include "Graphics/VertexBuffer.h"
#include "L3DMesh.h"
#include "Locator.h"
#include "MeshBounds.h"
#include "MeshPartVertices.h"
#include "SnowFaces.h"
#include "VertexBlend.h"
#include "Visual/RenderModes.h"

using namespace openblack::graphics;

namespace openblack
{

struct EnhancedL3DVertex
{
	glm::vec3 pos;
	glm::vec2 uv;
	glm::vec3 norm;
	/// The bone, the vertex it is blended towards or -1, and how far in 32767ths
	glm::i16vec4 index;
};

/// A vertex of a mesh with lightmaps, with its lightmap coordinates
struct LightmappedL3DVertex
{
	EnhancedL3DVertex vertex;
	glm::vec2 lightmapUv;
};
static_assert(sizeof(LightmappedL3DVertex) == sizeof(EnhancedL3DVertex) + sizeof(glm::vec2));

L3DSubMesh::L3DSubMesh(L3DMesh& mesh) noexcept
    : _l3dMesh(mesh)
{
}

L3DSubMesh::~L3DSubMesh() noexcept = default;

L3DSubMesh::Primitive::BlendMode L3DSubMesh::BlendOf(const render_modes::ModeDesc& mode) noexcept
{
	using render_modes::Blend;
	switch (mode.blend)
	{
	case Blend::Standard:
		return Primitive::BlendMode::Standard;
	case Blend::Additive:
		return Primitive::BlendMode::Additive;
	case Blend::JustZ:
		return Primitive::BlendMode::JustZ;
	case Blend::Disabled:
		break;
	}
	return Primitive::BlendMode::Disabled;
}

L3DSubMesh::Primitive L3DSubMesh::Changed(const Primitive& primitive, const render_modes::Properties& properties) noexcept
{
	const auto mode = render_modes::Changed(
	    static_cast<render_modes::Mode>(std::min(primitive.materialType, render_modes::k_ModeCount - 1)), properties);
	const auto& desc = render_modes::Desc(mode);
	auto changed = primitive;
	changed.depthWrite = desc.zWrite;
	changed.alphaTest = desc.alphaTest;
	changed.blend = BlendOf(desc);
	changed.modulateAlpha = desc.alphaModulate;
	changed.thresholdAlpha = desc.alphaTest;
	changed.materialType = static_cast<uint32_t>(mode);
	changed.materialFlags = render_modes::ChangedCull(primitive.materialFlags, properties);
	changed.twoSided = render_modes::DrawsBothSides(changed.materialFlags);
	return changed;
}

std::optional<float> L3DSubMesh::Pick(glm::vec3 origin, glm::vec3 direction) const
{
	if (_data.pickTriangles.empty())
	{
		return std::nullopt;
	}
	// Past the submesh's box, the ray can't meet it
	const auto inverse = 1.0f / direction;
	const auto near = (_data.boundingBox.minima - origin) * inverse;
	const auto far = (_data.boundingBox.maxima - origin) * inverse;
	const float enter = glm::compMax(glm::min(near, far));
	const float leave = glm::compMin(glm::max(near, far));
	if (leave < 0.0f || enter > leave)
	{
		return std::nullopt;
	}
	std::optional<float> nearest;
	for (size_t i = 0; i + 2 < _data.pickTriangles.size(); i += 3)
	{
		// Möller and Trumbore's test, from either side, as the game picks
		const auto& a = _data.pickTriangles[i];
		const auto edge1 = _data.pickTriangles[i + 1] - a;
		const auto edge2 = _data.pickTriangles[i + 2] - a;
		const auto across = glm::cross(direction, edge2);
		const float determinant = glm::dot(edge1, across);
		if (std::abs(determinant) < 1e-12f)
		{
			continue;
		}
		const float inverseDeterminant = 1.0f / determinant;
		const auto fromCorner = origin - a;
		const float u = glm::dot(fromCorner, across) * inverseDeterminant;
		if (u < 0.0f || u > 1.0f)
		{
			continue;
		}
		const auto up = glm::cross(fromCorner, edge1);
		const float v = glm::dot(direction, up) * inverseDeterminant;
		if (v < 0.0f || u + v > 1.0f)
		{
			continue;
		}
		const float distance = glm::dot(edge2, up) * inverseDeterminant;
		if (distance > 0.0f && (!nearest.has_value() || distance < *nearest))
		{
			nearest = distance;
		}
	}
	return nearest;
}

bool L3DSubMesh::Load(const l3d::L3DFile& l3d, uint32_t meshIndex) noexcept
{
	auto prepared = Prepare(l3d, meshIndex, _l3dMesh.GetUploadMode() == UploadMode::Device);
	if (!prepared.has_value())
	{
		return false;
	}
	Finish(std::move(*prepared));
	return true;
}

std::optional<L3DSubMesh::Prepared> L3DSubMesh::Prepare(const l3d::L3DFile& l3d, uint32_t meshIndex, bool packVertices)
{
	const auto& header = l3d.GetSubmeshHeaders()[meshIndex];
	const auto primitiveSpan = l3d.GetPrimitiveSpan(meshIndex);
	const auto source = VertexSource(l3d, meshIndex);
	const auto& verticesSpan = l3d.GetVertexSpan(source);
	const auto& indexSpan = l3d.GetIndexSpan(meshIndex);

	Prepared prepared;
	auto& data = prepared.data;
	data.flags = header.flags;
	// A part on the vertices of a part with bones moves with them
	if (source != meshIndex)
	{
		data.flags.hasBones = 1;
	}
	// The file's second flag of the pair after the status marks the part's levels of detail as set
	constexpr uint32_t k_LevelsMarked = 0b10;
	const bool levelsMarked = (data.flags.unknown2 & k_LevelsMarked) != 0;
	if (const auto levels = mesh_detail::LoadedPartLevels(static_cast<uint8_t>(data.flags.lodMask), levelsMarked);
	    levels != data.flags.lodMask)
	{
		data.flags.lodMask = levels;
		data.flags.unknown2 |= k_LevelsMarked;
	}

	// Count vertices and indices
	uint32_t nVertices = 0;
	uint32_t nIndices = 0;
	for (const auto& primitive : primitiveSpan)
	{
		nVertices += primitive.numVertices;
		nIndices += primitive.numTriangles * 3;
	}

	data.meshIndex = meshIndex;
	data.boundingBox = BoundVertices(l3d, source, data.flags.hasBones);

	if (nVertices == 0)
	{
		return std::nullopt;
	}

	// The UV2 block's lightmap coordinates run over the vertices of every submesh in turn, and it has a lightmap for
	// each submesh, without a skin where there is none
	const auto& lightmapCoordinates = l3d.GetLightmapCoordinates();
	const auto vertexOffset = static_cast<size_t>(l3d.GetVertexSpan(meshIndex).data() - l3d.GetVertices().data());
	data.hasLightmapCoordinates = !lightmapCoordinates.empty() && vertexOffset + nVertices <= lightmapCoordinates.size();
	if (data.hasLightmapCoordinates && meshIndex < l3d.GetLightmaps().size() &&
	    l3d.GetLightmaps()[meshIndex].material.skinID != 0)
	{
		data.lightmapSkinID = l3d.GetLightmaps()[meshIndex].material.skinID;
	}

	if (meshIndex < l3d.GetSubmeshNames().size())
	{
		const auto& name = l3d.GetSubmeshNames()[meshIndex];
		data.name.assign(name.name.begin(), std::find(name.name.begin(), name.name.end(), '\0'));
		const auto point = [](const l3d::L3DPoint& p) { return glm::vec3(p.x, p.y, p.z); };
		data.frame.toMesh = glm::mat4(glm::vec4(point(name.frameAxes[0]), 0.0f), glm::vec4(point(name.frameAxes[1]), 0.0f),
		                              glm::vec4(point(name.frameAxes[2]), 0.0f), glm::vec4(point(name.frameOrigin), 1.0f));
		data.frame.min = point(name.frameMin);
		data.frame.max = point(name.frameMax);
		if (name.jointIndex >= 0 && name.jointIndex < 0x100)
		{
			data.joint = Joint {
			    .index = static_cast<uint32_t>(name.jointIndex),
			    .pivot = glm::vec3(name.jointPivot.x, name.jointPivot.y, name.jointPivot.z),
			};
		}
	}

	// A model that doesn't move keeps how its primitives share its vertices, for effects that crawl over its surface
	if (!data.flags.hasBones)
	{
		uint32_t first = 0;
		for (const auto& primitive : primitiveSpan)
		{
			data.surfacePrimitives.push_back({.first = first, .count = primitive.numVertices});
			first += primitive.numVertices;
		}
	}

	// The vertices of the graphics device
	if (packVertices)
	{
		prepared.vertices.resize(PackedSize(l3d, meshIndex, data.hasLightmapCoordinates));
		PackVertices(l3d, meshIndex, data.hasLightmapCoordinates, prepared.vertices);
	}

	if (nIndices == 0)
	{
		return std::nullopt;
	}

	// Get Indices
	std::vector<uint16_t> indices(nIndices);

	uint16_t startIndex = 0;
	uint16_t startVertex = 0;
	// The groups of vertices run on over the primitives, each primitive taking as many as it has
	std::span<const l3d::L3DVertexGroup> primitiveGroups;
	if (data.flags.hasBones)
	{
		primitiveGroups = l3d.GetVertexGroupSpan(meshIndex);
	}
	size_t firstGroup = 0;
	for (const auto& primitive : primitiveSpan)
	{
		// Fix indices for merged vertex buffer
		for (uint32_t j = 0; j < primitive.numTriangles * 3; j++)
		{
			indices[startIndex + j] = indexSpan[startIndex + j] + startVertex;
		}

		const auto& mode = graphics::render_modes::Desc(static_cast<graphics::render_modes::Mode>(primitive.material.type));
		const auto blend = BlendOf(mode);

		// TODO(bwrsandman): Interpret cull mode and render mode, then store in primitive
		data.primitives.emplace_back(Primitive {
		    primitive.material.skinID,
		    startIndex,
		    primitive.numTriangles * 3,
		    mode.zWrite,
		    mode.alphaTest,
		    blend,
		    mode.alphaModulate,
		    mode.alphaTest,
		    primitive.material.alphaCutoutThreshold / 255.0f,
		    graphics::render_modes::DrawsBothSides(primitive.material.cullMode),
		    static_cast<uint32_t>(primitive.material.type),
		    primitive.material.cullMode,
		});
		data.primitives.back().materialColour = primitive.material.color.raw & 0xFFFFFFu;
		if (primitive.numGroups >= 2 && firstGroup + 1 < primitiveGroups.size())
		{
			data.primitives.back().secondGroupBone = primitiveGroups[firstGroup + 1].boneIndex;
		}
		firstGroup += primitive.numGroups;
		startVertex += static_cast<uint16_t>(primitive.numVertices);
		startIndex += static_cast<uint16_t>(primitive.numTriangles * 3);
	}

	// Every model keeps its vertices as the file holds them for the physics, boned or not, with each vertex's bone
	{
		const auto count = std::min<size_t>(nVertices, verticesSpan.size());
		auto& body = data.bodyGeometry;
		body.indices = indices;
		if (data.flags.hasBones)
		{
			// Each primitive's vertices are moved by its groups' bones in turn, a run of vertices each
			const auto& groups = l3d.GetVertexGroupSpan(meshIndex);
			size_t group = 0;
			for (const auto& primitive : primitiveSpan)
			{
				size_t inPrimitive = 0;
				for (uint32_t g = 0; g < primitive.numGroups && group < groups.size(); ++g, ++group)
				{
					for (uint32_t v = 0; v < groups[group].vertexCount && inPrimitive < primitive.numVertices; ++v)
					{
						body.bones.push_back(groups[group].boneIndex);
						++inPrimitive;
					}
				}
				// Vertices no group names belong to no bone
				for (; inPrimitive < primitive.numVertices; ++inPrimitive)
				{
					body.bones.push_back(k_NoBone);
				}
			}
			body.bones.resize(count, k_NoBone);
		}
	}

	// A model that doesn't move by bones keeps its triangles for the flames set on it and the pieces it breaks into
	if (!data.flags.hasBones)
	{
		data.surface.indices = std::move(indices);
	}
	KeepVertices(data, verticesSpan, nVertices);

	return prepared;
}

void L3DSubMesh::KeepVertices(Data& data, std::span<const l3d::L3DVertex> vertices, size_t count)
{
	const auto positionOf = [](const l3d::L3DVertex& vertex) { return glm::make_vec3(&vertex.position.x); };
	const auto uvOf = [](const l3d::L3DVertex& vertex) { return glm::make_vec2(&vertex.texCoord.x); };
	const auto normalOf = [](const l3d::L3DVertex& vertex) { return glm::make_vec3(&vertex.normal.x); };
	const auto used = vertices.first(std::min(count, vertices.size()));
	// The lists keep their size when a file of the same shape gives the vertices again
	auto& body = data.bodyGeometry;
	body.positions.resize(used.size());
	body.uvs.resize(used.size());
	std::ranges::transform(used, body.positions.begin(), positionOf);
	std::ranges::transform(used, body.uvs.begin(), uvOf);
	++body.revision;
	if (data.flags.hasBones)
	{
		return;
	}
	auto& surface = data.surface;
	surface.positions.resize(used.size());
	surface.uvs.resize(used.size());
	surface.normals.resize(used.size());
	std::ranges::transform(used, surface.positions.begin(), positionOf);
	std::ranges::transform(used, surface.uvs.begin(), uvOf);
	std::ranges::transform(used, surface.normals.begin(), normalOf);
	data.surfacePoints.resize(vertices.size());
	std::ranges::transform(vertices, data.surfacePoints.begin(), [&](const l3d::L3DVertex& vertex) {
		return SurfacePoint {.position = positionOf(vertex), .normal = normalOf(vertex)};
	});
	// The temple's rooms, the meshes with lightmaps, keep their triangles for the hand to find where the cursor points
	// at them
	if (data.hasLightmapCoordinates)
	{
		data.pickTriangles.clear();
		for (const auto index : body.indices)
		{
			if (index < used.size())
			{
				data.pickTriangles.push_back(body.positions[index]);
			}
		}
		data.pickTriangles.resize(data.pickTriangles.size() - (data.pickTriangles.size() % 3));
	}
}

void L3DSubMesh::Finish(Prepared prepared) noexcept
{
	_data = std::move(prepared.data);
	MakeDeviceObjects(prepared.vertices);
}

void L3DSubMesh::FinishShared(const Prepared& prepared) noexcept
{
	_data = prepared.data;
	MakeDeviceObjects(prepared.vertices);
}

void L3DSubMesh::MakeDeviceObjects(std::span<const uint8_t> vertices) noexcept
{
	if (_l3dMesh.GetUploadMode() != UploadMode::Device || vertices.empty())
	{
		return;
	}
	const auto stride = _data.hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex);
	const auto vertexCount = static_cast<uint32_t>(vertices.size() / stride);
	if (_data.flags.hasBones)
	{
		CreateBlendSource(vertices, vertexCount);
	}

	VertexDecl decl;
	decl.reserve(5);
	decl.emplace_back(VertexAttrib::Attribute::Position, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::TexCoord0, static_cast<uint8_t>(2), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::Normal, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
	// The bone index, morph partner vertex and morph weight reach the vertex shader as integers (ivec4 a_indices), so the
	// attribute's format matches the shader's input on every backend
	decl.emplace_back(VertexAttrib::Attribute::Indices, static_cast<uint8_t>(4), VertexAttrib::Type::Int16,
	                  /*normalized=*/false, /*asInt=*/true);
	// The lightmap coordinates go at the second texture coordinates: Direct3D gives the fourth to eighth to an instanced
	// draw's instance data, which would replace them
	if (_data.hasLightmapCoordinates)
	{
		decl.emplace_back(VertexAttrib::Attribute::TexCoord1, static_cast<uint8_t>(2), VertexAttrib::Type::Float);
	}

	// The buffers on the graphics device take copies of the packed vertices and of the triangles
	const auto& device = Locator::graphicsDevice::value();
	const auto& indices = _data.bodyGeometry.indices;
	const auto* verticesMem = device.Copy(vertices.data(), static_cast<uint32_t>(vertices.size()));
	const auto* indicesMem = device.Copy(indices.data(), static_cast<uint32_t>(indices.size() * sizeof(indices[0])));
	// The buffers are runs of the device's buffer pages. A model that the game makes during play, such as a creature or
	// a temple, then gets no new memory from the driver for each part, and the next frame does not wait for that memory.
	// The parts of a land also take only a few of the device's buffers, of which the device has a limit.
	auto vertexBuffer = std::make_unique<VertexBuffer>(_l3dMesh.GetDebugName(), verticesMem, decl, _l3dMesh.IsDynamic(),
	                                                   VertexBuffer::Storage::Paged);
	auto indexBuffer = std::make_unique<IndexBuffer>(_l3dMesh.GetDebugName(), indicesMem, IndexBuffer::Type::Uint16,
	                                                 IndexBuffer::Storage::Paged);
	// The mesh owns its buffers from here on
	_mesh = std::make_unique<graphics::Mesh>(vertexBuffer.release(), indexBuffer.release());

	if (const auto logger = spdlog::get("game"); logger != nullptr)
	{
		SPDLOG_LOGGER_DEBUG(logger, "{} submesh {} with {} verts and {} indices", _l3dMesh.GetDebugName(), _data.meshIndex,
		                    vertexCount, indices.size());
	}
}

namespace
{
/// The texels of the blend source of a submesh, in rows of one texel for each vertex (see GetBlendSource)
struct BlendTexels
{
	std::vector<glm::vec4> texels;
	/// A vertex blends with a second bone
	bool hasBlends {false};
};

BlendTexels MakeBlendTexels(std::span<const uint8_t> vertices, uint32_t count, size_t stride)
{
	BlendTexels made {.texels = std::vector<glm::vec4>(static_cast<size_t>(count) * L3DSubMesh::k_BlendSourceRows)};
	for (uint32_t i = 0; i < count; ++i)
	{
		const auto& vertex = *reinterpret_cast<const EnhancedL3DVertex*>(vertices.data() + (stride * i));
		made.texels[i] = glm::vec4(vertex.pos, static_cast<float>(std::max<int16_t>(vertex.index.x, 0)));
		made.texels[count + i] = glm::vec4(vertex.norm, static_cast<float>(vertex.index.y));
		made.texels[(2 * static_cast<size_t>(count)) + i] = glm::vec4(static_cast<float>(vertex.index.z), 0.0f, 0.0f, 0.0f);
		made.hasBlends = made.hasBlends || vertex.index.y >= 0;
	}
	return made;
}
} // namespace

void L3DSubMesh::SetDeviceDataGivenAgain() const
{
	if (!_mesh)
	{
		return;
	}
	// A made submesh keeps a copy of its vertices and indices, thus the device keeps none
	if (_made)
	{
		if (!_madeVertices.empty() && !_madeIndices.empty())
		{
			_mesh->GetVertexBuffer().SetContentsGivenAgain();
			_mesh->GetIndexBuffer().SetContentsGivenAgain();
		}
		return;
	}
	// The vertices of a dynamic mesh change. Without a model source, the device keeps them and the blend source that
	// comes from them.
	if (_l3dMesh.GivesVerticesAgain())
	{
		_mesh->GetVertexBuffer().SetContentsGivenAgain();
		if (_blendSource)
		{
			_blendSource->SetTexelsGivenAgain();
		}
	}
	if (_mesh->IsIndexed())
	{
		_mesh->GetIndexBuffer().SetContentsGivenAgain();
	}
}

void L3DSubMesh::GiveDeviceDataAgain(const Prepared& prepared) const
{
	if (!_mesh || _made)
	{
		return;
	}
	// The new faces for the snow come again from the surface of the submesh
	if (_facesSplit)
	{
		const auto faces = MakeSnowFaces();
		_mesh->GetVertexBuffer().GiveContentsAgain(faces.vertices);
		const auto* first = reinterpret_cast<const uint8_t*>(faces.indices.data());
		_mesh->GetIndexBuffer().GiveContentsAgain(
		    std::vector<uint8_t>(first, first + (faces.indices.size() * sizeof(faces.indices[0]))));
		return;
	}
	if (prepared.vertices.empty())
	{
		return;
	}
	if (_l3dMesh.GivesVerticesAgain())
	{
		_mesh->GetVertexBuffer().GiveContentsAgain(prepared.vertices);
		const auto stride = _data.hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex);
		if (_blendSource && prepared.vertices.size() >= _blendSourceWidth * stride)
		{
			const auto blend = MakeBlendTexels(prepared.vertices, _blendSourceWidth, stride);
			_blendSource->Update(blend.texels.data(), static_cast<uint32_t>(blend.texels.size() * sizeof(blend.texels[0])));
		}
	}
	if (_mesh->IsIndexed())
	{
		const auto& indices = prepared.data.bodyGeometry.indices;
		const auto* first = reinterpret_cast<const uint8_t*>(indices.data());
		_mesh->GetIndexBuffer().GiveContentsAgain(std::vector<uint8_t>(first, first + (indices.size() * sizeof(indices[0]))));
	}
}

void L3DSubMesh::GiveMadeDataAgain() const
{
	if (!_mesh || !_made || _madeVertices.empty() || _madeIndices.empty())
	{
		return;
	}
	_mesh->GetVertexBuffer().GiveContentsAgain(_madeVertices);
	_mesh->GetIndexBuffer().GiveContentsAgain(_madeIndices);
}

bool L3DSubMesh::LoadMade(std::span<const MadePrimitive> primitives) noexcept
{
	_data.flags = {};
	_data.flags.lodMask = 1;
	_data.primitives.clear();
	_data.surface = {};
	size_t vertexCount = 0;
	size_t indexCount = 0;
	for (const auto& primitive : primitives)
	{
		vertexCount += primitive.vertices.size();
		indexCount += primitive.indices.size();
	}
	if (vertexCount == 0 || indexCount == 0 || vertexCount > std::numeric_limits<uint16_t>::max())
	{
		return false;
	}
	_made = true;
	const bool device = _l3dMesh.GetUploadMode() == UploadMode::Device;
	const graphics::DeviceMemory* verticesMem =
	    device ? Locator::graphicsDevice::value().Alloc(static_cast<uint32_t>(sizeof(EnhancedL3DVertex) * vertexCount))
	           : nullptr;
	const graphics::DeviceMemory* indicesMem =
	    device ? Locator::graphicsDevice::value().Alloc(static_cast<uint32_t>(sizeof(uint16_t) * indexCount)) : nullptr;
	auto* vertices =
	    device ? reinterpret_cast<EnhancedL3DVertex*>(Locator::graphicsDevice::value().Bytes(verticesMem).data()) : nullptr;
	auto* indices = device ? reinterpret_cast<uint16_t*>(Locator::graphicsDevice::value().Bytes(indicesMem).data()) : nullptr;
	_data.boundingBox.maxima = glm::vec3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	_data.boundingBox.minima = glm::vec3(FLT_MAX, FLT_MAX, FLT_MAX);
	uint32_t firstVertex = 0;
	uint32_t firstIndex = 0;
	for (const auto& primitive : primitives)
	{
		for (const auto& vertex : primitive.vertices)
		{
			// The third index is 1 on a corner of a back face, which the snow reads by its front corner
			if (device)
			{
				vertices[firstVertex + (&vertex - primitive.vertices.data())] = {
				    .pos = vertex.position,
				    .uv = vertex.uv,
				    .norm = vertex.normal,
				    .index = glm::i16vec4(-1, -1, vertex.back ? 1 : 0, 0)};
			}
			_data.boundingBox.maxima = glm::max(_data.boundingBox.maxima, vertex.position);
			_data.boundingBox.minima = glm::min(_data.boundingBox.minima, vertex.position);
		}
		for (size_t i = 0; device && i < primitive.indices.size(); ++i)
		{
			indices[firstIndex + i] = static_cast<uint16_t>(primitive.indices[i] + firstVertex);
		}
		// Drawn with the material of the primitive it came from
		auto drawn = primitive.source->GetPrimitives().at(primitive.sourcePrimitive);
		drawn.indicesOffset = firstIndex;
		drawn.indicesCount = static_cast<uint32_t>(primitive.indices.size());
		// Seen from both sides
		drawn.twoSided = true;
		_data.primitives.push_back(drawn);
		firstVertex += static_cast<uint32_t>(primitive.vertices.size());
		firstIndex += static_cast<uint32_t>(primitive.indices.size());
	}
	if (!device)
	{
		return true;
	}

	VertexDecl decl;
	decl.reserve(4);
	decl.emplace_back(VertexAttrib::Attribute::Position, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::TexCoord0, static_cast<uint8_t>(2), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::Normal, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::Indices, static_cast<uint8_t>(4), VertexAttrib::Type::Int16,
	                  /*normalized=*/false, /*asInt=*/true);
	// No file holds the made vertices and indices, thus the submesh keeps a copy to give them again after a restore
	const auto madeVertices = Locator::graphicsDevice::value().Bytes(verticesMem);
	const auto madeIndices = Locator::graphicsDevice::value().Bytes(indicesMem);
	_madeVertices.assign(madeVertices.begin(), madeVertices.end());
	_madeIndices.assign(madeIndices.begin(), madeIndices.end());
	// NOLINTNEXTLINE(bugprone-unhandled-exception-at-new): the mesh owns the buffer, and a failed allocation stops the game
	auto* vertexBuffer = new VertexBuffer(_l3dMesh.GetDebugName(), verticesMem, decl);
	// NOLINTNEXTLINE(bugprone-unhandled-exception-at-new): the mesh owns the buffer, and a failed allocation stops the game
	auto* indexBuffer = new IndexBuffer(_l3dMesh.GetDebugName(), indicesMem, IndexBuffer::Type::Uint16);
	_mesh = std::make_unique<graphics::Mesh>(vertexBuffer, indexBuffer);
	return true;
}

AxisAlignedBoundingBox L3DSubMesh::BoundVertices(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasBones)
{
	const auto primitiveSpan = l3d.GetPrimitiveSpan(meshIndex);
	const auto& verticesSpan = l3d.GetVertexSpan(meshIndex);
	const auto& vertexGroupSpans = l3d.GetVertexGroupSpan(meshIndex);
	const auto& boneSpans = l3d.GetBoneSpan(meshIndex);
	uint32_t nVertices = 0;
	for (const auto& primitive : primitiveSpan)
	{
		nVertices += primitive.numVertices;
	}
	AxisAlignedBoundingBox box;
	box.maxima = glm::vec3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	box.minima = glm::vec3(FLT_MAX, FLT_MAX, FLT_MAX);
	if (hasBones)
	{
		// The engine puts the bones in their rest pose. Then it moves each group of vertices of a primitive by its
		// bone. The groups of a primitive start at its first vertex. A vertex outside the groups does not change the box.
		const auto pose = mesh_bounds::RestPose(boneSpans);
		uint32_t primitiveVertex = 0;
		uint32_t groupIndex = 0;
		for (const auto& primitive : primitiveSpan)
		{
			uint32_t vertex = primitiveVertex;
			for (uint32_t g = 0; g < primitive.numGroups && groupIndex < vertexGroupSpans.size(); ++g, ++groupIndex)
			{
				const auto& group = vertexGroupSpans[groupIndex];
				const auto bone = group.boneIndex < pose.size() ? pose[group.boneIndex] : glm::mat4(1.0f);
				for (uint32_t j = 0; j < group.vertexCount && vertex < verticesSpan.size(); ++j, ++vertex)
				{
					const auto position = mesh_bounds::OnBone(bone, glm::make_vec3(&verticesSpan[vertex].position.x));
					box.maxima = glm::max(box.maxima, position);
					box.minima = glm::min(box.minima, position);
				}
			}
			primitiveVertex += primitive.numVertices;
		}
	}
	else
	{
		for (uint32_t i = 0; i < nVertices; i++)
		{
			const auto position = glm::make_vec3(&verticesSpan[i].position.x);
			box.maxima = glm::max(box.maxima, position);
			box.minima = glm::min(box.minima, position);
		}
	}
	return box;
}

uint32_t L3DSubMesh::VertexSource(const l3d::L3DFile& l3d, uint32_t meshIndex)
{
	const auto& headers = l3d.GetSubmeshHeaders();
	if (meshIndex == 0 || headers[meshIndex].flags.hasBones)
	{
		return meshIndex;
	}
	std::vector<mesh_part_vertices::Part> parts;
	parts.reserve(meshIndex + 1);
	for (uint32_t i = 0; i <= meshIndex; ++i)
	{
		parts.push_back({
		    .hasBones = headers[i].flags.hasBones != 0,
		    .hasGroups = !l3d.GetVertexGroupSpan(i).empty(),
		    .vertices = l3d.GetVertexSpan(i).size(),
		});
	}
	return static_cast<uint32_t>(mesh_part_vertices::SourceOf(parts, meshIndex));
}

size_t L3DSubMesh::PackedSize(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasLightmapCoordinates)
{
	size_t nVertices = 0;
	for (const auto& primitive : l3d.GetPrimitiveSpan(meshIndex))
	{
		nVertices += primitive.numVertices;
	}
	return (hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex)) * nVertices;
}

std::vector<L3DSubMesh::PackedIndex> L3DSubMesh::PackedIndices(const l3d::L3DFile& l3d, uint32_t meshIndex, size_t count)
{
	std::vector<PackedIndex> indices(count, PackedIndex {-1, -1, 0, 0});
	const auto source = VertexSource(l3d, meshIndex);

	// Fill bone index
	size_t vertexIndex = 0;
	for (const auto& vertexGroupSpan : l3d.GetVertexGroupSpan(source))
	{
		for (uint32_t i = 0; i < vertexGroupSpan.vertexCount && vertexIndex < count; ++i)
		{
			indices[vertexIndex][0] = static_cast<int16_t>(vertexGroupSpan.boneIndex);
			vertexIndex++;
		}
	}

	if (source != meshIndex)
	{
		return indices;
	}

	// The vertices blended towards others at the seams
	std::vector<uint32_t> primitiveVertices;
	std::vector<uint32_t> primitiveBlends;
	for (const auto& primitive : l3d.GetPrimitiveSpan(meshIndex))
	{
		primitiveVertices.push_back(primitive.numVertices);
		const bool read = primitive.vertexBlendsOffset != std::numeric_limits<uint32_t>::max();
		primitiveBlends.push_back(read ? primitive.numVertexBlends : 0);
	}
	std::vector<vertex_blend::Blend> blends;
	for (const auto& blend : l3d.GetBlendSpan(meshIndex))
	{
		blends.push_back({.vertex = blend.indices[0], .towards = blend.indices[1], .weight = blend.weight});
	}
	const auto partners = vertex_blend::Partners(primitiveVertices, primitiveBlends, blends);
	for (size_t i = 0; i < count && i < partners.size(); ++i)
	{
		const auto& partner = partners[i];
		if (partner.Blended() && partner.vertex <= std::numeric_limits<int16_t>::max())
		{
			indices[i][1] = static_cast<int16_t>(partner.vertex);
			indices[i][2] = vertex_blend::QuantiseWeight(partner.weight);
		}
	}
	return indices;
}

void L3DSubMesh::PackVertices(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasLightmapCoordinates,
                              std::span<uint8_t> bytes)
{
	const auto stride = hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex);
	static_cast<void>(
	    PackVertices(l3d, meshIndex, hasLightmapCoordinates, bytes, PackedIndices(l3d, meshIndex, bytes.size() / stride)));
}

AxisAlignedBoundingBox L3DSubMesh::PackVertices(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasLightmapCoordinates,
                                                std::span<uint8_t> bytes, std::span<const PackedIndex> indices)
{
	AxisAlignedBoundingBox box;
	box.maxima = glm::vec3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	box.minima = glm::vec3(FLT_MAX, FLT_MAX, FLT_MAX);
	const auto& verticesSpan = l3d.GetVertexSpan(VertexSource(l3d, meshIndex));
	const auto& lightmapCoordinates = l3d.GetLightmapCoordinates();
	const auto vertexOffset = static_cast<size_t>(l3d.GetVertexSpan(meshIndex).data() - l3d.GetVertices().data());
	const auto stride = hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex);
	const auto nVertices = static_cast<uint32_t>(bytes.size() / stride);
	assert(indices.size() == nVertices);
	for (uint32_t i = 0; i < nVertices; ++i)
	{
		auto& vertex = *reinterpret_cast<EnhancedL3DVertex*>(bytes.data() + (stride * i));
		const auto position = glm::make_vec3(&verticesSpan[i].position.x);
		vertex.pos = position;
		vertex.uv = glm::make_vec2(&verticesSpan[i].texCoord.x);
		// TODO(bwrsandman): build normals from mesh
		vertex.norm = glm::make_vec3(&verticesSpan[i].normal.x);
		vertex.index = glm::i16vec4(indices[i][0], indices[i][1], indices[i][2], indices[i][3]);
		box.maxima = glm::max(box.maxima, position);
		box.minima = glm::min(box.minima, position);
		if (hasLightmapCoordinates)
		{
			const auto& lightmapUv = lightmapCoordinates[vertexOffset + i];
			reinterpret_cast<LightmappedL3DVertex*>(&vertex)->lightmapUv = glm::vec2(lightmapUv.x, lightmapUv.y);
		}
	}
	return box;
}

void L3DSubMesh::CreateBlendSource(std::span<const uint8_t> vertices, uint32_t count)
{
	_hasBlends = false;
	const auto stride = _data.hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex);
	const auto& device = Locator::graphicsDevice::value();
	if (count == 0 || count > device.MaxTextureSize() ||
	    !device.HasTextureFormat(graphics::TextureFormat::RGBA32F, graphics::TextureUse::VertexTexture))
	{
		_blendSource.reset();
		return;
	}
	const auto [texels, hasBlends] = MakeBlendTexels(vertices, count, stride);
	_hasBlends = hasBlends;
	if (!_blendSource || _blendSourceWidth != count)
	{
		_blendSource = std::make_unique<Texture2D>(_l3dMesh.GetDebugName() + " blend source");
		_blendSource->CreateWithinFrame(static_cast<uint16_t>(count), k_BlendSourceRows, 1, TextureFormat::RGBA32F,
		                                Wrapping::ClampEdge, Filter::Nearest, nullptr);
		_blendSourceWidth = count;
	}
	_blendSource->Update(texels.data(), static_cast<uint32_t>(texels.size() * sizeof(texels[0])));
}

void L3DSubMesh::UpdateVertices(const l3d::L3DFile& l3d) noexcept
{
	// The physics, the pick and the effects read the kept vertices. Thus they have the same shape as a mesh that loads
	// this file, with or without buffers on the graphics device.
	const auto source = VertexSource(l3d, _data.meshIndex);
	KeepVertices(_data, l3d.GetVertexSpan(source), _data.bodyGeometry.positions.size());
	// A submesh that keeps only its data has no buffer to change
	if (!_mesh)
	{
		_data.boundingBox = BoundVertices(l3d, source, _data.flags.hasBones);
		return;
	}
	const auto& device = Locator::graphicsDevice::value();
	const auto size = PackedSize(l3d, _data.meshIndex, _data.hasLightmapCoordinates);
	const auto* vertices = device.Alloc(static_cast<uint32_t>(size));
	// A file of the same shape gives the same bones and seams, so only the first update finds them
	const auto count = size / (_data.hasLightmapCoordinates ? sizeof(LightmappedL3DVertex) : sizeof(EnhancedL3DVertex));
	if (_packedIndices.size() != count)
	{
		_packedIndices = PackedIndices(l3d, _data.meshIndex, count);
	}
	const auto box = PackVertices(l3d, _data.meshIndex, _data.hasLightmapCoordinates, device.Bytes(vertices), _packedIndices);
	// Without bones, the box about the packed vertices is the box about the submesh
	_data.boundingBox = _data.flags.hasBones ? BoundVertices(l3d, source, true) : box;
	if (_data.flags.hasBones && _blendSource)
	{
		CreateBlendSource(device.Bytes(vertices), _blendSourceWidth);
	}
	_mesh->GetVertexBuffer().Update(vertices);
}

bool L3DSubMesh::SplitFacesForSnow()
{
	const auto& corners = _data.surface.indices;
	const auto vertexCount = _data.surface.positions.size();
	if (_facesSplit || !_mesh || _data.flags.hasBones || _data.hasLightmapCoordinates || _made || _l3dMesh.IsDynamic() ||
	    corners.empty() || corners.size() % 3 != 0 || corners.size() > std::numeric_limits<uint16_t>::max() ||
	    _data.surface.uvs.size() != vertexCount || _data.surface.normals.size() != vertexCount ||
	    std::ranges::any_of(corners, [vertexCount](uint16_t corner) { return corner >= vertexCount; }))
	{
		return false;
	}
	auto& device = Locator::graphicsDevice::value();
	const auto faces = MakeSnowFaces();
	const auto* verticesMem = device.Copy(faces.vertices.data(), static_cast<uint32_t>(faces.vertices.size()));
	const auto& indices = faces.indices;
	VertexDecl decl;
	decl.reserve(4);
	decl.emplace_back(VertexAttrib::Attribute::Position, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::TexCoord0, static_cast<uint8_t>(2), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::Normal, static_cast<uint8_t>(3), VertexAttrib::Type::Float);
	decl.emplace_back(VertexAttrib::Attribute::Indices, static_cast<uint8_t>(4), VertexAttrib::Type::Int16,
	                  /*normalized=*/false, /*asInt=*/true);
	const auto* indicesMem = device.Copy(indices.data(), static_cast<uint32_t>(indices.size() * sizeof(indices[0])));
	// As the other submeshes: the buffers are runs of the device's buffer pages
	auto vertexBuffer =
	    std::make_unique<VertexBuffer>(_l3dMesh.GetDebugName(), verticesMem, decl, false, VertexBuffer::Storage::Paged);
	auto indexBuffer = std::make_unique<IndexBuffer>(_l3dMesh.GetDebugName(), indicesMem, IndexBuffer::Type::Uint16,
	                                                 IndexBuffer::Storage::Paged);
	// The mesh owns its buffers from here on
	_mesh = std::make_unique<graphics::Mesh>(vertexBuffer.release(), indexBuffer.release());
	_facesSplit = true;
	// A mesh that gives its data again after a restore of the graphics device also gives the new faces again
	if (_l3dMesh.GivesDeviceDataAgain())
	{
		SetDeviceDataGivenAgain();
	}
	return true;
}

L3DSubMesh::SnowFaces L3DSubMesh::MakeSnowFaces() const
{
	const auto& corners = _data.surface.indices;
	const auto& normals = _data.surface.normals;
	SnowFaces faces {.vertices = std::vector<uint8_t>(sizeof(EnhancedL3DVertex) * corners.size()),
	                 .indices = std::vector<uint16_t>(corners.size())};
	auto* vertices = reinterpret_cast<EnhancedL3DVertex*>(faces.vertices.data());
	for (size_t face = 0; face + 2 < corners.size(); face += 3)
	{
		const auto up = snow_faces::PackUp(
		    snow_faces::FaceUp(normals[corners[face]], normals[corners[face + 1]], normals[corners[face + 2]]));
		for (size_t i = face; i < face + 3; ++i)
		{
			const auto corner = corners[i];
			vertices[i] = {.pos = _data.surface.positions[corner],
			               .uv = _data.surface.uvs[corner],
			               .norm = normals[corner],
			               .index = glm::i16vec4(-1, -1, up[0], up[1])};
			faces.indices[i] = static_cast<uint16_t>(i);
		}
	}
	return faces;
}

Mesh& L3DSubMesh::GetMesh() const
{
	assert(_mesh != nullptr);
	return *_mesh;
}

} // namespace openblack
