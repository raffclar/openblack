/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <L3DFile.h>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "AxisAlignedBoundingBox.h"
#include "Visual/RenderModes.h"
#include "Visual/RenderPass.h"

namespace openblack::graphics
{
struct DeviceMemory;
class L3DMesh;
class Mesh;
class ShaderProgram;
class Texture2D;

class L3DSubMesh
{
	struct Primitive
	{
		enum class BlendMode : uint8_t
		{
			Disabled,
			Standard, ///< src_alpha, 1 - src_alpha
			Additive, ///< src_alpha, 1
			JustZ,    ///< only the depth is written
		};

		uint32_t skinID;
		uint32_t indicesOffset;
		uint32_t indicesCount;
		bool depthWrite;
		bool alphaTest;
		BlendMode blend;
		bool modulateAlpha;  ///< Multiply ouput alpha by a uniform
		bool thresholdAlpha; ///< Dismiss fragments below a certain threshold
		float alphaCutoutThreshold;
		/// Drawn from both sides: the game culls the back faces of the rest, as the material's cull mode says
		bool twoSided;
		/// The material's render mode, as the file numbers it
		uint32_t materialType {0};
		/// The material's flags: whether it is culled, how it takes an environment map and whether its texture slides
		/// with its model's skin (see Graphics/MaterialStages.h)
		uint8_t materialFlags {0};
		/// The bone of the primitive's second group of vertices, or none. A light that shines in a colour of its own
		/// is solid on the vertices of that group and clear on all others.
		uint16_t secondGroupBone {k_NoBone};
		/// The material's colour, 0xRRGGBB, which multiplies the light of a primitive with no texture
		/// (material_stages::ColourInLight)
		uint32_t materialColour {0xFFFFFF};
	};

public:
	/// A primitive drawn as its material is after the game changes the material's properties
	[[nodiscard]] static Primitive Changed(const Primitive& primitive, const render_modes::Properties& properties) noexcept;
	/// How a primitive drawn in a mode blends
	[[nodiscard]] static Primitive::BlendMode BlendOf(const render_modes::ModeDesc& mode) noexcept;

	explicit L3DSubMesh(graphics::L3DMesh& mesh) noexcept;
	~L3DSubMesh() noexcept;

	bool Load(const l3d::L3DFile& l3d, uint32_t meshIndex) noexcept;

	/// A corner of a submesh made while the game runs, such as a broken building's
	struct MadeVertex
	{
		glm::vec3 position;
		glm::vec2 uv;
		glm::vec3 normal;
		/// True for a corner of a broken face's back face
		bool back {false};
	};
	/// A primitive of a submesh made while the game runs, drawn with the material of a primitive of another model
	struct MadePrimitive
	{
		const L3DSubMesh* source {nullptr};
		size_t sourcePrimitive {0};
		std::vector<MadeVertex> vertices;
		/// Triangles over its own vertices
		std::vector<uint16_t> indices;
	};
	/// Makes a submesh drawn at the nearest level of detail from primitives given whole; all of them together hold no more
	/// vertices than a 16-bit index reaches
	bool LoadMade(std::span<const MadePrimitive> primitives) noexcept;
	/// A dynamic mesh's submesh takes its vertices again from a file of the same shape. The buffer of the graphics device,
	/// the bounding box and all the kept geometry get them, so the submesh is the same as one that loads the file.
	void UpdateVertices(const l3d::L3DFile& l3d) noexcept;
	/// The device mesh is made again with three corners of its own for each face, in the order of the triangles, so that
	/// each corner can keep the up part of the normal of its face (snow_faces::PackUp, in its third and fourth indices).
	/// The snow of a tree or a fence reads it. The corners keep their place, texture coordinates and normal, so the
	/// submesh draws as before. Only a submesh without bones, without lightmap coordinates and with a device mesh is
	/// changed, one time. Whether it was changed.
	bool SplitFacesForSnow();

	[[nodiscard]] openblack::l3d::L3DSubmeshHeader::Flags GetFlags() const { return _data.flags; }
	[[nodiscard]] bool IsPhysics() const { return _data.flags.isPhysics; }
	/// True for a submesh made while the game runs from the faces of a broken shape
	[[nodiscard]] bool IsMade() const { return _made; }
	/// The buffers on the graphics device. Only a submesh with a device mesh (HasDeviceMesh) has them.
	[[nodiscard]] graphics::Mesh& GetMesh() const;
	/// False for a submesh that keeps only its data (see UploadMode), and for one with no triangles
	[[nodiscard]] bool HasDeviceMesh() const { return _mesh != nullptr; }
	[[nodiscard]] const AxisAlignedBoundingBox& GetBoundingBox() const { return _data.boundingBox; }
	[[nodiscard]] const std::vector<Primitive>& GetPrimitives() const { return _data.primitives; }
	/// The lightmap skin the game multiplies the submesh by, twice over, with the vertices' second texture
	/// coordinates. Submeshes without one are drawn as they are.
	[[nodiscard]] std::optional<uint32_t> GetLightmapSkinID() const { return _data.lightmapSkinID; }
	/// The matrix of the table of joints the submesh turns by, about its pivot, when it has one
	struct Joint
	{
		uint32_t index;
		glm::vec3 pivot;
	};
	[[nodiscard]] const std::optional<Joint>& GetJoint() const { return _data.joint; }
	/// The submesh's name, which the temple's rooms find their scrolls and signs by
	[[nodiscard]] const std::string& GetName() const { return _data.name; }
	/// The frame of the submesh's name record, from the frame to the mesh, and the submesh's box in it
	struct Frame
	{
		glm::mat4 toMesh;
		glm::vec3 min;
		glm::vec3 max;
	};
	[[nodiscard]] const Frame& GetFrame() const { return _data.frame; }
	/// How far along a ray, in the mesh's space, it first meets the submesh, which the temple's rooms keep the triangles
	/// of to find
	[[nodiscard]] std::optional<float> Pick(glm::vec3 origin, glm::vec3 direction) const;
	/// The submesh's corners and triangles, kept for the world to set flames on a model and to break it apart: each
	/// primitive's indices (GetPrimitives) count into the corners. Empty for a model moved by bones.
	struct Surface
	{
		std::vector<glm::vec3> positions;
		std::vector<glm::vec2> uvs;
		std::vector<glm::vec3> normals;
		std::vector<uint16_t> indices;
	};
	[[nodiscard]] const Surface& GetSurface() const { return _data.surface; }
	/// Every submesh's vertices as the file holds them (a boned one's in the space of the bone that moves each), its
	/// triangles over them, and for a boned one the bone of each vertex: what the physics builds bodies from
	static constexpr uint16_t k_NoBone = 0xFFFF;
	struct BodyGeometry
	{
		std::vector<glm::vec3> positions;
		/// Each vertex's texture coordinates
		std::vector<glm::vec2> uvs;
		std::vector<uint16_t> indices;
		std::vector<uint16_t> bones;
		/// Goes up each time the submesh gets its vertices. The lists stay at their address when the vertices change.
		uint32_t revision {0};
	};
	[[nodiscard]] const BodyGeometry& GetBodyGeometry() const { return _data.bodyGeometry; }
	/// Whether some of the vertices are blended towards others where the body's parts meet (see vertex_blend). Each
	/// vertex then names its partner in its bone indices' second and its weight, in 32767ths, in their third.
	[[nodiscard]] bool HasBlends() const { return _hasBlends; }
	/// For a boned submesh, the data of every vertex, a texel each in three rows, for the vertex shader to place a
	/// blended vertex's partner by. The first row holds the position and the bone index. The second row holds the normal
	/// and the partner, or -1. The third row holds the weight of the blend, in 32767ths. The texels of a creature's
	/// variant mesh follow the same order.
	[[nodiscard]] const Texture2D* GetBlendSource() const { return _blendSource.get(); }
	static constexpr uint16_t k_BlendSourceRows = 3;
	/// The vertices of a submesh without bones, with their normals, for effects that crawl over its surface such as the
	/// arcs a lightning strike leaves, and the run of them each of its primitives has, in order; none for a boned one
	struct SurfacePoint
	{
		glm::vec3 position;
		glm::vec3 normal;
	};
	struct SurfacePrimitive
	{
		uint32_t first;
		uint32_t count;
	};
	[[nodiscard]] const std::vector<SurfacePoint>& GetSurfacePoints() const { return _data.surfacePoints; }
	[[nodiscard]] const std::vector<SurfacePrimitive>& GetSurfacePrimitives() const { return _data.surfacePrimitives; }

	/// All that a submesh keeps of its file, other than its objects on the graphics device
	struct Data
	{
		/// Which of its file's submeshes it is
		uint32_t meshIndex {0};
		openblack::l3d::L3DSubmeshHeader::Flags flags {};
		std::vector<Primitive> primitives;
		std::optional<uint32_t> lightmapSkinID;
		bool hasLightmapCoordinates {false};
		std::optional<Joint> joint;
		std::string name;
		Frame frame {glm::mat4(1.0f), glm::vec3(0.0f), glm::vec3(0.0f)};
		/// The corners of each triangle in turn, of the temple's rooms
		std::vector<glm::vec3> pickTriangles;
		std::vector<SurfacePoint> surfacePoints;
		std::vector<SurfacePrimitive> surfacePrimitives;
		Surface surface;
		BodyGeometry bodyGeometry;
		AxisAlignedBoundingBox boundingBox;
	};
	/// The work of a load on the processor: the data of the submesh, and its vertices packed as the graphics device draws
	/// them. The vertices are empty when the load makes nothing on the graphics device.
	struct Prepared
	{
		Data data;
		std::vector<uint8_t> vertices;
	};
	/// Does the work of a load on the processor. This function reads only the file, so any thread can call it. Nothing
	/// when the submesh has no vertices or no triangles.
	[[nodiscard]] static std::optional<Prepared> Prepare(const l3d::L3DFile& l3d, uint32_t meshIndex, bool packVertices);
	/// Keeps the prepared data and makes the objects on the graphics device, when the mesh makes them
	void Finish(Prepared prepared) noexcept;
	/// As Finish, but the prepared data stays as it is: the submesh keeps a copy of the data and reads the vertices
	void FinishShared(const Prepared& prepared) noexcept;
	/// Tells the graphics device that the submesh gives its vertices and indices again after a restore of the device.
	/// A submesh of a dynamic mesh keeps the copy of its vertices on the device.
	void SetDeviceDataGivenAgain() const;
	/// Gives the vertices and indices again after a restore of the graphics device, from a new preparation of the same
	/// file. A submesh that has new faces for the snow makes them again from its surface.
	void GiveDeviceDataAgain(const Prepared& prepared) const;
	/// Gives the vertices and indices of a made submesh again after a restore of the graphics device, from the copy that
	/// the submesh keeps. No file holds them.
	void GiveMadeDataAgain() const;

private:
	/// The work of Finish and FinishShared, after the submesh has its data
	void MakeDeviceObjects(std::span<const uint8_t> vertices) noexcept;
	/// The vertices and the indices of the faces for the snow: three corners of its own for each face
	struct SnowFaces
	{
		std::vector<uint8_t> vertices;
		std::vector<uint16_t> indices;
	};
	/// The faces for the snow, from the surface of the submesh
	[[nodiscard]] SnowFaces MakeSnowFaces() const;
	/// Keeps the first count vertices of the file for the physics, the pick and the effects. The triangles and the flags
	/// of the submesh are there already.
	static void KeepVertices(Data& data, std::span<const l3d::L3DVertex> vertices, size_t count);
	/// The bytes of the submesh's packed vertices
	/// The submesh whose vertices place the submesh (see mesh_part_vertices)
	[[nodiscard]] static uint32_t VertexSource(const l3d::L3DFile& l3d, uint32_t meshIndex);
	[[nodiscard]] static size_t PackedSize(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasLightmapCoordinates);
	/// The four indices of a packed vertex: its bone, the vertex that it moves toward or -1, how far in 32767ths, and 0
	using PackedIndex = std::array<int16_t, 4>;
	/// The indices of the count packed vertices of the submesh, from its bones and its seams
	[[nodiscard]] static std::vector<PackedIndex> PackedIndices(const l3d::L3DFile& l3d, uint32_t meshIndex, size_t count);
	/// Writes the submesh's vertices as they are drawn into the bytes, which have the size that PackedSize gives
	static void PackVertices(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasLightmapCoordinates,
	                         std::span<uint8_t> bytes);
	/// Writes the submesh's vertices into the bytes in the form that the renderer draws, with the indices that
	/// PackedIndices gives. Gives the box about the places of the vertices, in their order.
	[[nodiscard]] static AxisAlignedBoundingBox PackVertices(const l3d::L3DFile& l3d, uint32_t meshIndex,
	                                                         bool hasLightmapCoordinates, std::span<uint8_t> bytes,
	                                                         std::span<const PackedIndex> indices);
	/// The box about the submesh's vertices, as they are placed by its bones
	[[nodiscard]] static AxisAlignedBoundingBox BoundVertices(const l3d::L3DFile& l3d, uint32_t meshIndex, bool hasBones);
	/// The blend source texture of count packed vertices, where the renderer can read one in the vertex shader
	void CreateBlendSource(std::span<const uint8_t> vertices, uint32_t count);

	graphics::L3DMesh& _l3dMesh;
	Data _data;

	std::unique_ptr<graphics::Mesh> _mesh;
	bool _made {false};
	/// The vertices and the indices of a made submesh as the device got them, kept to give them again after a restore
	std::vector<uint8_t> _madeVertices;
	std::vector<uint8_t> _madeIndices;
	bool _facesSplit {false};
	bool _hasBlends {false};
	std::unique_ptr<Texture2D> _blendSource;
	uint32_t _blendSourceWidth {0};
	/// The indices of the packed vertices that UpdateVertices found first, which each later file of the same shape uses
	std::vector<PackedIndex> _packedIndices;
};
} // namespace openblack::graphics
