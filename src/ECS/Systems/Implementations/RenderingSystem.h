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
#include <limits>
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
#include "Common/WorkerPool.h"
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

namespace openblack::ecs::components
{
struct CreedObject;
struct Mesh;
struct Transform;
} // namespace openblack::ecs::components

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
	/// What one thing of the walk over the things with a model shows. A worker thread finds it, then the main thread
	/// places it in the order of the walk. Thus the instances and the lists are the same as with one thread.
	struct ThingDraw
	{
		/// What the main thread does with the thing after its notes
		enum class Step : uint8_t
		{
			/// The thing shows nothing and is in no segment
			Hidden,
			/// A village totem with no life shows nothing, but it stays drawn while the camera does not move
			LifelessTotem,
			/// The land's draw list leaves out a thing of several meshes or a creature
			Skipped,
			/// A creed object draws only its glow
			Creed,
			/// The thing shows nothing more
			Done,
			/// The thing is too far off to be drawn and keeps a place at the back of its list
			Gone,
			/// A building drawn only as far up as it stands keeps its place, but it is not drawn there
			PartlyBuilt,
			/// The thing takes the next place of its list
			Placed,
		};
		entt::entity entity {entt::null};
		Step step {Step::Hidden};
		/// A worker could not find what the thing shows without a change of the game's state, for example a load. The
		/// main thread then does the whole visit.
		bool onMainThread {false};
		uint32_t segment {0};
		float scale {1.0f};
		/// The land's draw list gets a note on whether the thing stays drawn (see NoteKept)
		bool noted {false};
		bool notedFadedOut {false};
		entt::id_type notedBox {0};
		/// The thing is too far off to be drawn: the walk keeps it with the gone things
		bool gone {false};
		/// The kept walk keeps the thing as gone
		bool foundGone {false};
		/// The creed object shows its glow
		bool creedShown {false};
		const components::CreedObject* creed {nullptr};
		/// How opaque the thing is while it fades out
		std::optional<uint8_t> fadingAlpha;
		/// A villager too far off shows as a smudge
		bool farVillager {false};
		/// A part of a building that goes up shows, thus the cursor can find it
		bool partlyShown {false};
		/// The thing goes in the fading lists
		bool fading {false};
		graphics::InstanceListKey list {};
		ListSlots::value_type* slots {nullptr};
		/// The model where the thing stands, before the changes of its look
		glm::mat4 placedModel {1.0f};
		/// The model that the instance draws
		glm::mat4 model {1.0f};
		/// The looks of the first and the second draw (only a felled tree has a second draw)
		glm::vec4 firstLook {0.0f};
		glm::vec4 secondLook {0.0f};
		bool drawnTwice {false};
		uint8_t levelBit {0};
		/// An animal keeps its place among the instances of its model in the matrix
		bool animalPose {false};
		bool placed {false};
		bool mapPlaceLit {false};
		bool drawnObject {false};
		bool animal {false};
		bool highDetail {false};
		bool inHand {false};
		std::optional<glm::vec2> lightOffset;
		std::optional<uint8_t> seeThroughRef;
		std::optional<uint32_t> atOncePlace;
		std::optional<RenderContext::SortPoint> sortPoint;
		std::span<const glm::mat4> bones;
		std::optional<HeldThing> held;
		glm::mat4 castModel {1.0f};
		entt::id_type drawnMesh {0};
		entt::id_type ownDrawnMesh {0};
	};
	/// A thing that the kept walk visits, with the model and the place that the visit uses
	struct ThingVisit
	{
		entt::entity entity;
		const components::Mesh* mesh;
		const components::Transform* transform;
	};
	/// The visits of the kept walk in this frame and what each shows, kept to use the memory again
	std::vector<ThingVisit> _thingVisits;
	std::vector<ThingDraw> _thingDraws;
	/// The visit of each entry of the kept walk, k_NoVisit for an entry that the walk does not visit
	std::vector<uint32_t> _entryVisits;
	static constexpr uint32_t k_NoVisit = std::numeric_limits<uint32_t>::max();
	/// The threads that find what the things of the walk show
	std::unique_ptr<WorkerPool> _walkWorkers;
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
	/// Visit each thing with a model, by the walk that the config asks for (see InstanceWalkMode). `found` is what the
	/// visit found for the thing. `visits` has the steps of a visit (see ThingVisits).
	template <typename Visits>
	void WalkThings(const Visits& visits, WalkFind& found, const Registry& registry, uint32_t& segmentPlaced,
	                uint32_t& lastSegment, const ObjectDrawListSystemInterface* drawList, bool drawBoundingBox, bool& fits);
	/// Visit each thing of the walk, as EachBySegment does, but only the things that the kept walk does not know to show
	/// nothing. Copy the slots of the kept things too far off. `parts` are the things that the draw of another thing
	/// draws, sorted. The worker threads find what the things show first, then this thread places them in order.
	template <typename Visits>
	void EachKept(const Visits& visits, WalkFind& found, const Registry& registry, uint32_t& placed, const uint32_t& last,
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
