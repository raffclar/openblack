/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <atomic>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

#include <entt/entity/entity.hpp>
#include <entt/fwd.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Graphics/FizzDrawOrder.h"
#include "Graphics/GraphicsHandle.h"
#include "Graphics/HandReflection.h"
#include "Graphics/InstanceListKey.h"
#include "Graphics/Mesh.h"
#include "Graphics/ZSort.h"
#include "Visual/RenderModes.h"

namespace openblack::graphics
{
class Texture2D;
}

namespace openblack::ecs::systems
{
struct RenderContext
{
	RenderContext();
	/// A copy shares the meshes and the textures, and does not destroy the instance buffers when it goes (see ownsBuffers)
	RenderContext(const RenderContext& other);
	RenderContext& operator=(const RenderContext& other);
	~RenderContext();
	/// Whether the context destroys its instance buffers when it goes. A copy, such as the copy that a draw on another
	/// thread reads, does not destroy them.
	struct BufferOwner
	{
		bool owns {true};
		BufferOwner() = default;
		BufferOwner(const BufferOwner& /*other*/) noexcept
		    : owns(false)
		{
		}
		BufferOwner& operator=(const BufferOwner& /*other*/) noexcept
		{
			owns = false;
			return *this;
		}
		~BufferOwner() = default;
	};
	BufferOwner ownsBuffers;
	/// The meshes are shared, so that the copy of a draw on another thread keeps the meshes that it draws
	std::shared_ptr<graphics::Mesh> boundingBox;
	std::shared_ptr<graphics::Mesh> streams;
	std::shared_ptr<graphics::Mesh> footpaths;
	std::shared_ptr<graphics::Mesh> footprints;

	struct InstancedDrawDesc
	{
		InstancedDrawDesc(uint32_t offset, uint32_t count, bool morphWithTerrain)
		    : offset(offset)
		    , count(count)
		    , morphWithTerrain(morphWithTerrain)
		{
		}
		uint32_t offset;
		uint32_t count;
		bool morphWithTerrain;
		/// The instances aren't shaded by the sun (see components::Unlit)
		bool unlit {false};
		/// The instances aren't seen in the reflection pass
		bool hiddenFromReflection {false};
		/// The instances show the reflection pass through them, as the temple's floor does
		bool showsReflection {false};
		/// The alpha that the floor that shows the reflection covers it by, times the alpha of its texture
		uint8_t reflectionCoverAlpha {0xFF};
		/// Only the submeshes with joints are drawn, as the game draws the main room's doors
		bool onlyJoints {false};
		/// The submeshes with joints are drawn only while their joints turn: the side rooms' copies of their doors
		bool hideShutJoints {false};
		/// The instances are of a temple room the player isn't in, which gives way where it overlaps the room they are in
		bool behindCurrentRoom {false};
		/// The instances are drawn as each primitive's material says: blended and writing depth or not
		bool materialBlending {false};
		/// The instances do not show the back faces of their one-sided materials
		bool materialCulling {false};
		/// The instances are all blended by their materials, so they are drawn after the opaque ones
		bool translucent {false};
		/// The instances' alpha-textured parts are added over what is behind them by their texture's alpha, without
		/// writing depth, whatever their materials say
		bool alphaTexturedAdditive {false};
		/// The colour, 0 to 255, that those added parts shine in, in place of the land's light (see
		/// graphics::light_shine); none for the land's light
		std::optional<glm::vec3> shineColour;
		/// The instances are added over what is behind them by this share, whatever their materials say
		std::optional<float> additiveShare;
		/// The instances are blended over what is behind them by their own alpha, as one minus the share in their look's
		/// z, whatever their materials say: a blast's rubble in its last second
		bool instanceAlpha {false};
		/// The instances are drawn one by one, each posed and shaped as its entity is: the creatures
		bool perEntity {false};
		/// The instances are all villagers, drawn together in one draw with each one's bones read from the bone palette
		bool bonePalette {false};
		/// How many of the instances are placed this frame, from the first
		uint32_t filled {0};
		/// How many of the instances, from the last back, are of things too far off to be drawn this frame: they are
		/// placed only for what they leave on the land (their footprints)
		uint32_t gone {0};
		/// The model's parts differ by the detail its instances are drawn in (see graphics::mesh_detail::PartDrawn): each
		/// instance is drawn by itself, with the parts of its own detail (see RenderContext::instanceLevels)
		bool partsByLevel {false};
		/// The grey the instances are drawn in, in the temple's light: in the main pass, then in the reflection. The
		/// temple's walking worshippers.
		std::optional<glm::vec2> templeGrey;
		/// How far the instances' textures have slid across them
		glm::vec2 uvOffset {0.0f};
		/// The textures slide only on the primitives whose materials let them slide, as the game slides a model's skin
		bool uvOffsetByMaterial {false};
		/// The instances are drawn with the first environment map, which each primitive takes as its material says: the
		/// scripts' scrolls and signs
		bool environmentMapped {false};
		/// The instances read the snow by each face, as the fences do (see snow_faces)
		bool snowByFace {false};
		/// The properties that the game changed the materials of the instances' model to, which each primitive is
		/// drawn by: the heart of a temple in its destruction
		std::optional<graphics::render_modes::Properties> changedMaterials;
		/// Textures some of the submeshes are drawn with in place of their skins, by submesh: the temple's scrolls
		std::vector<std::pair<uint32_t, graphics::TextureHandle>> subMeshTextures;
		/// The submeshes of subMeshTextures that are pictures, which are drawn in one colour with no lightmap and no light
		std::vector<uint32_t> pictureSubMeshes;
		/// The submeshes that are the temple's controls, drawn with the white colour of their control
		std::vector<uint32_t> controlSubMeshes;
		/// Colours added to some of the submeshes, by submesh: the temple's controls glowing under the cursor
		std::vector<std::pair<uint32_t, glm::vec3>> subMeshGlows;
		/// Movements of some of the submeshes in the mesh, by submesh: the temple's held buttons
		std::vector<std::pair<uint32_t, glm::vec3>> subMeshOffsets;
		/// Submeshes left undrawn: the temple's buttons draw one of each of their pairs
		std::vector<uint32_t> hiddenSubMeshes;
		/// Where the placed instances of each segment after the first start, from the first instance (see
		/// graphics::fizz_draw_order). Empty when all of them are in the first segment.
		std::vector<uint32_t> segmentStarts;
	};

	/// A list of cpu-side uniforms which is refilled at every \ref PrepareDraw.
	/// This vector will resize to the number of instances it manages
	/// but in practice, it should only grow its reserved memory.
	/// If debug bounding boxes are enabled, it will double in size to fit all
	/// bounding boxes in the second half of the list.
	/// An object's instance: its model matrix, and its windows
	struct ObjectInstance
	{
		glm::mat4 model {1.0f};
		/// x: 1 while someone is home, which lights its windows at night. y: a colour, 0xRRGGBB, the land's light on it
		/// is multiplied by, or 0 for none. z: 1 while it isn't drawn at all, or minus the share of it fizzed out of sight. w:
		/// the snow that it shows, 0 to 255, or for a frozen creature minus the share of the freeze.
		/// A villager drawn from the bone palette carries where its bones start in it in the w of the model matrix's first
		/// column (see graphics::bone_palette).
		glm::vec4 look {0.0f};
	};
	std::vector<ObjectInstance> instanceUniforms;
	/// By instance, the alpha reference that a see-through instance uses in place of the references of its materials:
	/// the phantom building over a building site uses 10
	std::map<uint32_t, uint8_t> seeThroughRefs;
	/// The point whose distance from the camera sorts a blended instance in place of its own place, and the order of the
	/// instances that share the point
	struct SortPoint
	{
		/// The workshop of the copy of a scaffold at its yard place (see graphics::zsort::YardCopyDepth)
		glm::vec3 point {0.0f};
		/// The order of the copy among the copies of the same depth (see graphics::zsort::YardCopyOrder)
		uint64_t order {0};
	};
	/// By instance, the sort point of a blended instance
	std::map<uint32_t, SortPoint> sortPoints;
	/// The instances that take the land's light of their place on the map with the weights of whole cells, and no
	/// distance haze: the phantom building and the yard copy of a scaffold (see graphics::object_land_light)
	std::set<uint32_t> mapPlaceLitInstances;
	/// The instances drawn a second time over the instance before them, at the same depth: the second draw of a felled
	/// tree (see ecs::felled_tree_draw)
	std::set<uint32_t> drawnOverInstances;
	/// By instance, the place in the land's draw list of a thing that blends and that the game draws at once, not among
	/// the sorted things (see graphics::object_draw::BlendsAtOnce): zsort::k_Unlisted for a thing not in the list
	std::unordered_map<uint32_t, uint32_t> atOnceInstances;
	/// By instance, the detail it is drawn in this frame, as the bit its model's parts name it by (see
	/// graphics::mesh_detail::LevelBit): only read for models whose parts differ by it
	std::vector<uint8_t> instanceLevels;
	/// The bones of the villagers drawn this frame, refilled with the instances, and the texture the vertex shader reads
	/// them from (see graphics::bone_palette)
	std::vector<glm::vec4> bonePalette;
	std::shared_ptr<graphics::Texture2D> bonePaletteTexture;

	/// Tree instance data: the tree's matrix, swaying or bent
	struct TreeInstanceData
	{
		glm::mat4 modelMatrix;
		/// While it has a fire on it: x the grey of 256 its light is scaled by, no brighter than the trees' brightness,
		/// and y the alpha below which its foliage is cut away, of 1; 0 for none. z: while it fades out in the distance,
		/// how much of it is faded, of 1. w: the snow that it shows, 0 to 255.
		glm::vec4 burning {0.0f};
	};

	/// CPU-side buffer of tree instance data
	std::vector<TreeInstanceData> treeInstanceData;
	/// The trees of a mesh drawn in one detail this frame, one after another in the tree instances: within each mesh's
	/// instances those of the most detail first, then less, then those fading out, then those too far off to be drawn,
	/// which are there only for what the land keeps of them
	struct TreeRun
	{
		entt::id_type mesh {0};
		uint32_t first {0};
		uint32_t count {0};
		/// The detail they are drawn in, as the bit their mesh's parts name it by (see graphics::mesh_detail::LevelBit)
		uint8_t level {1};
		/// Blended by each one's alpha, with the blended things
		bool fading {false};
		/// Not drawn at all
		bool gone {false};
		/// The segment of the land's draw list that the trees are drawn in (see graphics::fizz_draw_order)
		uint32_t segment {0};
	};
	std::vector<TreeRun> treeRuns;
	/// By tree instance, the place in the land's draw list of a tree that fades out, as atOnceInstances
	std::unordered_map<uint32_t, uint32_t> atOnceTrees;
	/// The creatures that fizz in the land's draw list this frame, and the segment of each listed thing
	graphics::fizz_draw_order::Order fizzOrder;

	/// Stores information for rendering which is prepared at \ref PrepareDraw. A mesh has one list for its rigid
	/// instances and one list for its instances that take the shape of the land.
	std::map<graphics::InstanceListKey, InstancedDrawDesc> instancedDrawDescs;
	std::map<entt::id_type, InstancedDrawDesc> treeInstancedDrawDescs;
	/// The things fading out of sight in the distance, by the mesh they are drawn as (a villager's low mesh): blended by
	/// each one's alpha, after the opaque things
	std::map<graphics::InstanceListKey, InstancedDrawDesc> fadingDrawDescs;
	/// A villager too far away to be drawn as a mesh, which shows only as a dark smudge standing on a wide blob
	struct FarVillager
	{
		entt::entity entity;
		glm::vec3 position;
		float scale;
	};
	/// By entity
	std::vector<FarVillager> farVillagers;
	/// The scale of the first villager ever seen that far away, which every far villager's smudge is sized by
	float farSmudgeScale {1.0f};
	/// Bone matrices of animated meshes, refilled at every \ref PrepareDraw. Boned meshes without an entry are drawn
	/// in their rest pose.
	std::map<entt::id_type, std::vector<glm::mat4>> animatedBoneMatrices;
	/// The entities drawn one by one, and where each one's instance is (see InstancedDrawDesc::perEntity)
	struct EntityDraw
	{
		entt::entity entity;
		uint32_t instance;
	};
	std::vector<EntityDraw> entityDraws;
	/// The things of the drawn registry drawn one by one, and where each one's instance is. Their entities are of the drawn
	/// registry, not of the land's.
	std::vector<EntityDraw> drawnEntityDraws;
	/// Copies of creatures drawn where they stand in a pose of their own (see components::CreatureCopy), as the Creature
	/// Cave shows the player's creature: each looks as `creature` does, takes its pose and eyes from `copy`, is placed by
	/// its instance and lit from a light of its own. The creature is a thing of the land, and the copy is a thing of the
	/// temple's rooms.
	struct CreatureCopyDraw
	{
		entt::entity creature;
		entt::entity copy;
		uint32_t instance;
		glm::vec3 light;
	};
	std::vector<CreatureCopyDraw> creatureCopyDraws;
	/// Every object drawn this frame, in the order it is drawn, with the matrix it is drawn by: what the cursor can pick
	struct DrawnObject
	{
		entt::entity entity;
		glm::mat4 model;
		/// The model that the cursor finds, when it is not the model of `entity`: a gate stone of the drawn registry
		/// stands for its plinth
		std::optional<entt::id_type> mesh;
	};
	std::vector<DrawnObject> drawnObjects;
	/// The animals drawn this frame, with the model that each one is drawn as and its matrix: each casts blobs from its
	/// feet onto the land
	struct AnimalDraw
	{
		entt::entity entity;
		entt::id_type mesh;
		glm::mat4 model;
	};
	std::vector<AnimalDraw> animalDraws;
	/// The glows of the creed objects drawn this frame (see components::CreedObject): the matrix of the creed model, how
	/// far the shell reaches out, how far its texture has slid, and where the object stands
	struct CreedGlowDraw
	{
		glm::mat4 model;
		float zoom;
		glm::vec2 slide;
		glm::vec3 position;
		/// The size of the glow for the far cull: the scale of the creed object, times the scale of the glow
		float size;
	};
	std::vector<CreedGlowDraw> creedGlowDraws;
	/// The villagers a script draws in high detail this frame, with the model each wears and the matrix it is drawn by:
	/// each casts a shadow on the land while it is, by the matrix of the villager as it turns before its body's easing
	struct HighDetailDraw
	{
		entt::entity entity;
		entt::id_type mesh;
		glm::mat4 model;
		glm::mat4 castModel;
		/// Its place among the instances, where it has one
		uint32_t instance {std::numeric_limits<uint32_t>::max()};
		/// For a thing in a hand, whether the hand of the player of this computer holds it
		bool inOwnHand {false};
		/// For a thing in a hand, the light that the sea mirrors it in on this frame (see
		/// graphics::hand_reflection::StepHeldLight)
		std::optional<graphics::hand_reflection::HeldLook> heldLight;
		/// For a tree, the share of its width that its matrix keeps: less than 1 while a fire narrows it at the last
		float widthShare {1.0f};
	};
	std::vector<HighDetailDraw> highDetailDraws;
	/// The explorers' boat while it is pushed down the beach, which casts its shadow from the same far sun onto the land
	/// and the things on it
	std::vector<HighDetailDraw> filmShadowDraws;
	/// The explorers' boat, which the sea mirrors however far off it is (none of the rest of its film): its model, its
	/// matrix, and the detail its parts are mirrored at, the one it was drawn at the frame before
	struct FilmReflection
	{
		entt::id_type mesh;
		glm::mat4 model;
		uint8_t detailLevel;
		/// The point whose land colour of the frame before is added over the boat: its place of the frame before. None on
		/// the boat's first frame, which has no land colour added.
		std::optional<glm::vec3> landColourAt;
	};
	std::vector<FilmReflection> filmReflections;
	/// The things held in a hand this frame, with the model each is drawn with and its matrix (as castModel too): each
	/// joins the shadow of the hand holding it
	std::vector<HighDetailDraw> inHandDraws;
	/// The trees held in a hand this frame: each one's instance among the trees' instances, its model and its light
	std::vector<HighDetailDraw> heldTreeDraws;
	/// The rivers' stretches, whose beds and channels are laid into the land (see components::StreamSegment)
	std::vector<glm::mat4> streamSegments;
	/// The hand is scaled by a negative factor to mirror it, which turns its faces round
	bool handMirrored {false};
	/// The hand that the draw lists draw. When another hand becomes the drawn hand, the lists change.
	entt::entity drawnHand {entt::null};

	/// Not an actual vertex buffer, but a dynamic general purpose buffer which
	/// stores uniform data as a GPU-side copy of \ref _instanceUniforms and
	/// which is populated in \ref PrepareDraw and consumed in \ref DrawModels.
	/// This buffer will resize if the size of \ref _instanceUniforms exceeds
	/// its allocated size. It will never shrink.
	/// The values stored are a list of uniforms (model matrix) needed for both
	/// the instances of entities and their bounding boxes.
	graphics::DynamicVertexBufferHandle instanceUniformBuffer;

	/// Dynamic buffer for tree instance data (contains both matrix and sway params)
	graphics::DynamicVertexBufferHandle treeInstanceUniformBuffer;

	/// A broken or unfinished building's whole model drawn as far up as it stands, over what is left of it: the model
	/// kept below its cut, with its inner walls, and its scaffold sunk or cut down; their instances are in
	/// partialBuildInstanceBuffer
	struct PartialBuildDraw
	{
		entt::id_type meshId {0};
		bool morphWithTerrain {false};
		uint32_t instance {0};
		std::optional<float> modelCut;
		/// The model's cut in its own space, where the cap over its walls is laid
		std::optional<float> capHeight;
		/// The scaffold: its submeshes' status, its instance (sunk as it rises), and its cut
		std::optional<uint32_t> scaffoldStatus;
		uint32_t scaffoldInstance {0};
		std::optional<float> scaffoldCut;
		/// How far its inner walls stand in whatever their material, when given: a temple's
		std::optional<float> innerWallInset;
		/// A standing graveyard's graves: those of its model's parts numbered one up to this are drawn over the rest
		std::optional<uint32_t> gravesShown;
		/// The segment of the land's draw list that it is drawn in (see graphics::fizz_draw_order)
		uint32_t segment {0};
		/// It is fading out in the distance: blended by the alpha in its instances' looks, with the blended things
		bool fading {false};
		/// Its place in the land's draw list, which orders it among the blended things while it fades
		uint32_t listPlace {graphics::zsort::k_Unlisted};
	};
	std::vector<PartialBuildDraw> partialBuilds;
	std::vector<ObjectInstance> partialBuildInstances;
	graphics::DynamicVertexBufferHandle partialBuildInstanceBuffer;
	uint32_t partialBuildCapacity {0};

	/// What the villagers drawn this frame hold in their hands, a draw for each model: those fading out blend by their
	/// alpha, and only those of villagers flying in the physics are seen in the sea's reflection. Their instances are in
	/// heldInstanceBuffer.
	struct HeldDraw
	{
		entt::id_type meshId {0};
		uint32_t first {0};
		uint32_t count {0};
		bool fading {false};
		bool reflected {false};
	};
	std::vector<HeldDraw> heldDraws;
	std::vector<ObjectInstance> heldInstances;
	graphics::DynamicVertexBufferHandle heldInstanceBuffer;
	uint32_t heldCapacity {0};

	/// The souls of the dead rising this frame, each drawn alone with its own bones, white and blended by its alpha over
	/// the rest. Their instances are in soulInstanceBuffer.
	struct SoulDraw
	{
		entt::id_type meshId {0};
		uint32_t instance {0};
		std::vector<glm::mat4> bones;
		float alpha {1.0f};
	};
	std::vector<SoulDraw> soulDraws;
	std::vector<ObjectInstance> soulInstances;
	graphics::DynamicVertexBufferHandle soulInstanceBuffer;
	uint32_t soulCapacity {0};

	/// The piles of roots that this frame draws (see roots_pile), on the land and with its light. The opaque piles are
	/// first, then the piles that fade, which blend by the alpha in their looks. Their instances are in
	/// rootsPileInstanceBuffer.
	std::vector<ObjectInstance> rootsPileInstances;
	uint32_t rootsPileOpaqueCount {0};
	graphics::DynamicVertexBufferHandle rootsPileInstanceBuffer;
	uint32_t rootsPileCapacity {0};

	/// Kept for backward compatibility, will be removed once shader is updated
	std::vector<glm::mat4> treeInstanceUniforms;
	std::vector<glm::vec4> treeSwayParams;

	/// A mark that another thread can set. A copy of the context takes the value of the mark.
	struct Mark: std::atomic<bool>
	{
		using std::atomic<bool>::atomic;
		using std::atomic<bool>::operator=;
		Mark(const Mark& other) noexcept
		    : std::atomic<bool>(other.load(std::memory_order_relaxed))
		{
		}
		Mark& operator=(const Mark& other) noexcept
		{
			store(other.load(std::memory_order_relaxed), std::memory_order_relaxed);
			return *this;
		}
		~Mark() = default;
	};
	/// The instances are to be uploaded again. A turn on another thread can set it, while the draw does not read it.
	Mark dirty {true};
	/// The draw lists are to be made again, then the instances uploaded. A turn on another thread can set it too.
	Mark layoutDirty {true};
	bool hasBoundingBoxes {false};
	uint32_t treeInstanceCount {0};
};

/// What a draw is for
enum class DrawUse : uint8_t
{
	/// A frame of the game: each thing in a hand keeps the light of the draw for the next frame
	Frame,
	/// A draw that only prepares the renderer, as before the first frame of a land. It changes no thing of the world.
	WarmUp,
};

class RenderingSystemInterface
{
public:
	/// What is drawn has moved
	virtual void SetDirty() = 0;
	/// Entities came or went or changed what they are drawn as
	virtual void SetLayoutDirty() = 0;
	virtual void PrepareDraw(bool drawBoundingBox, bool drawFootpaths, bool drawStreams, DrawUse use) = 0;
	virtual const RenderContext& GetContext() = 0;
	/// How many times the steps of the frame changed the context. Only PrepareDraw changes it. A drawn frame keeps the
	/// count, so a check can find a change while the frame encodes.
	[[nodiscard]] virtual uint64_t GetContextWrites() const { return 0; }
	/// A copy of the context for a draw on another thread. The steps of the next frame change the context while that
	/// draw reads the copy. The copy keeps its memory from frame to frame. Only the main thread calls it, between two
	/// frames.
	[[nodiscard]] virtual const RenderContext& KeepContextForDraw() { return GetContext(); }
	/// The detail that a thing of the land is drawn in this frame, as the bit that its mesh's parts name it by (see
	/// graphics::mesh_detail::LevelBit). None when the frame does not draw the thing whole as a mesh by itself. Ask it
	/// before the frame is drawn, after the camera moved.
	[[nodiscard]] virtual std::optional<uint8_t> DetailNow(entt::entity /*thing*/) { return std::nullopt; }
	inline ~RenderingSystemInterface() = default;
};
} // namespace openblack::ecs::systems
