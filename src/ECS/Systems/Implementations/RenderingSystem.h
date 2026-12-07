/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <entt/entity/sparse_set.hpp>
#include <glm/mat4x4.hpp>

#include "3D/AllMeshes.h"
#include "3D/AxisAlignedBoundingBox.h"
#include "ECS/BoatLaunchRules.h"
#include "Graphics/InstanceListKey.h"
#include "Graphics/InstanceUpload.h"
#include "Graphics/InstanceWalk.h"
#include "Graphics/ListPlaces.h"
#include "RenderingSystemCommon.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::systems
{

class ObjectDrawListSystemInterface;

class RenderingSystem final: public RenderingSystemCommon
{
public:
	~RenderingSystem();
	[[nodiscard]] std::optional<uint8_t> DetailNow(entt::entity thing) override;

private:
	/// The detail of a tree that the draw of the trees draws, as DetailNow
	[[nodiscard]] std::optional<uint8_t> TreeDetailNow(entt::entity tree);
	void PrepareDrawDescs(bool drawBoundingBox) override;
	void PrepareDrawUploadUniforms(bool drawBoundingBox) override;
	bool UploadUniformsKeepingDescs(bool drawBoundingBox) override;
	void ForgetUploads() override;
	void PrepareTreeDrawDescs(bool drawBoundingBox);
	/// Each returns false when an instance had no room left in its mesh's draw list, which must then be made again
	bool UploadInstances(bool drawBoundingBox);
	/// The runs of the instance buffer that a draw of this frame can read, from the first to the last
	[[nodiscard]] std::span<const graphics::instance_upload::Run> DrawnInstanceRuns(bool drawBoundingBox);
	/// Places the instances of the things of the drawn registry. `fits` goes false when the draw lists have no room.
	/// `picks` gets the gate stones that the cursor finds, each as its plinth.
	/// The things of the drawn registry. lastFilmBoats: the detail and the place that the explorers' boat had in the frame
	/// before.
	void UploadDrawnThings(bool drawBoundingBox, bool& fits, std::vector<RenderContext::DrawnObject>& picks,
	                       const std::unordered_map<entt::entity, ecs::boat_launch::MirrorBefore>& lastFilmBoats);
	/// The broken and unfinished buildings drawn as far up as they stand
	void UploadPartialBuilds();
	/// What the villagers drawn this frame hold, a draw for each model, from the held things gathered with the instances
	void UploadHeldObjects();
	/// The souls of the dead rising, each with its own bones
	void UploadSouls();
	bool UploadTreeInstances(bool drawBoundingBox);

	/// Where the next instance of a mesh goes in the instance buffer
	struct InstanceSlots
	{
		uint32_t offset;
		uint32_t count;
		uint32_t filled;
		bool perEntity;
		/// The height of the mesh's bounding box, for the trees
		float height;
		/// The instances are villagers whose bones go into the bone palette
		bool bonePalette {false};
		/// How many, from the last back, are of things too far off to be drawn this frame
		uint32_t gone {0};
		/// The trees: how many are drawn in each detail this frame, then where the next of each goes. The groups of the
		/// later segments of the land's draw list follow the first five.
		std::vector<uint32_t> treeGroups;
		/// Where the instances of each segment after the first start (see graphics::fizz_draw_order::NoteSegment)
		std::vector<uint32_t> segmentStarts;
	};
	/// The slots of each list of instances: a mesh has one list for its rigid instances and one for its instances that
	/// take the shape of the land
	using ListSlots = std::unordered_map<graphics::InstanceListKey, InstanceSlots, graphics::InstanceListKeyHash>;
	ListSlots _instanceSlots;
	std::unordered_map<entt::id_type, InstanceSlots> _treeSlots;
	/// The things fading out in the distance, by the list of the mesh they are drawn as
	ListSlots _fadingSlots;
	/// The first villager ever seen too far away to be drawn sets the size of every far villager's smudge
	std::optional<float> _farSmudgeScale;
	/// A thing a villager drawn this frame holds, gathered with the instances and drawn with the others of its model
	struct HeldThing
	{
		entt::id_type meshId;
		bool fading;
		bool reflected;
		RenderContext::ObjectInstance instance;
	};
	std::vector<HeldThing> _heldThings;
	/// A tree as it is drawn this frame, before the trees are laid out by mesh and detail
	struct PlacedTree
	{
		/// From the most detail down, then fading out, then too far off to be drawn
		enum class Group : uint8_t
		{
			High,
			Standard,
			Low,
			Fading,
			Gone,
		};
		entt::id_type mesh;
		InstanceSlots* slots;
		Group group;
		/// The segment of the land's draw list that it is drawn in
		uint32_t segment {0};
		/// Its place in the land's draw list, which orders it among the blended things while it fades
		uint32_t listPlace {graphics::zsort::k_Unlisted};
		RenderContext::TreeInstanceData data;
		glm::mat4 box;
		/// The tree, and whether it is in a hand
		entt::entity entity {entt::null};
		bool held {false};
		/// The share of its width that its matrix keeps: less than 1 while a fire narrows it at the last
		float widthShare {1.0f};
	};
	std::vector<PlacedTree> _placedTrees;
	/// The trees that the draw of this frame looks at, when the land's draw list decides for most of them
	std::vector<entt::entity> _treesToWalk;
	/// What the instance buffers of the things and of the trees hold, so that only their changes are uploaded
	graphics::instance_upload::Mirror<RenderContext::ObjectInstance> _uploadedInstances;
	graphics::instance_upload::Mirror<RenderContext::TreeInstanceData> _uploadedTreeInstances;
	/// The runs of the instance buffer that a draw can read in this frame, kept to use the memory again
	std::vector<graphics::instance_upload::Run> _drawnInstanceRuns;
	/// The bounding box of each mesh the distance bands have looked at, kept while the draw lists are
	std::unordered_map<entt::id_type, std::optional<AxisAlignedBoundingBox>> _meshBoxes;
	/// The bounding box of a mesh, none when it isn't loaded
	[[nodiscard]] const std::optional<AxisAlignedBoundingBox>& MeshBox(entt::id_type mesh);
	/// The creature fizzes and the land's draw list draws it, so it divides the list (see graphics::fizz_draw_order)
	[[nodiscard]] static bool FizzesInList(const Registry& registry, const ObjectDrawListSystemInterface& drawList,
	                                       entt::entity entity);
	/// Tell the land's draw list whether a listed thing stays drawn while the camera stands still. The thing's sphere
	/// is the box of `boxMesh` with the model's place, turn and scale. `fadedOut` is true when the thing is too far
	/// off to show.
	void NoteKept(ObjectDrawListSystemInterface& drawList, const Registry& registry, entt::entity entity,
	              const glm::mat4& model, float scale, entt::id_type boxMesh, bool fadedOut);
	/// The things drawn by the distance bands that are fading out this frame, by how opaque, and those too far off to be
	/// drawn at all: their other draws (a building's part built, a graveyard's graves) follow them
	std::unordered_map<entt::entity, uint8_t> _fadingThings;
	/// The place of each thing in the land's draw list as it was last made, the nearest blocks first
	graphics::list_places::Places _listPlaces;
	/// The place of a thing in the land's draw list, zsort::k_Unlisted for a thing not in it
	[[nodiscard]] uint32_t ListPlace(entt::entity entity) const;
	entt::sparse_set _goneThings;
	/// The detail the explorers' boat was last drawn at (kept while it is too far off to be drawn) and its place, which the
	/// sea mirrors it with on the frame after
	std::unordered_map<entt::entity, ecs::boat_launch::MirrorBefore> _filmReflectionBoats;
	/// The colour, 0xRRGGBB, that the heart of each temple glows in its destruction, as the last frame set it
	std::unordered_map<entt::entity, uint32_t> _heartGlows;

	/// What the walk over the things with a model found for each thing, kept for the next frames
	graphics::instance_walk::Walk _keptWalk;
	/// What a visit of the walk found for the thing, which the kept walk keeps
	struct WalkFind
	{
		graphics::instance_walk::Kind kind {graphics::instance_walk::Kind::Live};
		graphics::InstanceListKey list;
		glm::mat4 model {1.0f};
	};
	/// The counts of the kept walk, which the check of the walk logs
	struct KeptWalkCounts
	{
		uint64_t frames {0};
		uint64_t fullFrames {0};
		uint64_t liveVisits {0};
		uint64_t starts {0};
		uint64_t placeMarked {0};
		uint64_t kindMarked {0};
		uint64_t goneMarked {0};
		uint64_t allMarked {0};
		uint64_t listStarts {0};
		uint64_t orderStarts {0};
		uint64_t classified {0};
		uint64_t checked {0};
		uint64_t different {0};
	};
	KeptWalkCounts _keptWalkCounts;
	/// The frames that drew all of the land's draw list
	uint64_t _drawAllFrames {0};
	/// Whether this frame can use the kept walk. When the draw list, the parts or the order of the walk changed, it takes
	/// the new order and keeps what it found for the things that stay. It marks the things that changed as not known.
	[[nodiscard]] bool UseKeptWalk(const Registry& registry, const ObjectDrawListSystemInterface* drawList,
	                               std::span<const entt::entity> parts);
	/// Call `place` for each thing with a model, by the walk that the config asks for (see InstanceWalkMode). `found` is
	/// what `place` found for the thing that it visited.
	template <typename Place>
	void WalkThings(const Place& place, WalkFind& found, const Registry& registry, uint32_t& segmentPlaced,
	                uint32_t& lastSegment, const ObjectDrawListSystemInterface* drawList, bool drawBoundingBox, bool& fits);
	/// Call `place` for each thing of the walk, as EachBySegment does, but only for the things that the kept walk does not
	/// know to show nothing. Copy the slots of the kept things too far off. `parts` are the things that the draw of
	/// another thing draws, sorted.
	template <typename Place>
	void EachKept(const Place& place, WalkFind& found, const Registry& registry, uint32_t& placed, const uint32_t& last,
	              const ObjectDrawListSystemInterface& drawList, std::span<const entt::entity> parts, bool drawBoundingBox,
	              bool& fits);
	/// A thing too far off to be drawn keeps a place at the back of the instances of its list. `fits` goes false when
	/// the draw lists have no room.
	void PlaceGone(graphics::InstanceListKey list, const glm::mat4& model, bool drawBoundingBox, bool& fits);
	/// What the walk filled in this frame, in parts, for the check of the kept walk
	static constexpr size_t k_WalkDigestParts = 21;
	[[nodiscard]] std::array<uint64_t, k_WalkDigestParts> WalkDigest(bool fits) const;
	/// What the walk changes, kept before the walk so that the check can do the walk again
	struct WalkState;
	[[nodiscard]] std::unique_ptr<WalkState> SaveWalkState() const;
	void RestoreWalkState(const WalkState& state);
};
} // namespace openblack::ecs::systems
