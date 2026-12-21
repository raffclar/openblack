/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ObjectDrawListSystem.h"

#include <algorithm>
#include <array>
#include <iterator>

#include <LNDFile.h>

#include "3D/LandBlock.h"
#include "3D/LandIslandInterface.h"
#include "Camera/Camera.h"
#include "Common/WorkerPools.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/HighDetail.h"
#include "ECS/Components/MapCellResident.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/WalkPath.h"
#include "ECS/DrawnOnScreen.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/Systems/LandDetailSystemInterface.h"
#include "EngineConfig.h"
#include "Locator.h"
#include "Visual/DetailLevel.h"
#include "Visual/LandDetail.h"

using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
namespace object_draw_list = openblack::object_draw_list;

namespace
{
/// Bit 1 of a cell's flags marks open sea, where the land is not drawn
constexpr uint8_t k_OpenSeaFlag = 0x02;
/// The fewest blocks in view whose triangle tests the worker threads share. The calling thread tests fewer alone.
constexpr size_t k_LeastBlocksOnThreads = 32;

/// Whether a script walks a thing along a track on the list of the walking things. A living thing walks its track in
/// its own state and stays on the land's list.
bool OnTheWalkList(const WalkPath* walk)
{
	return walk != nullptr && !walk->living;
}

/// Things drawn on their own, never by the list: the temple, and things the scripts draw in high detail
bool DrawnOnTheirOwn(const openblack::ecs::Registry& registry, entt::entity entity)
{
	return object_draw_list::DrawnOnItsOwn({
	    .temple = registry.AllOf<Temple>(entity),
	    .highDetail = registry.AllOf<HighDetail>(entity),
	    .walkingTrack = OnTheWalkList(registry.TryGet<const WalkPath>(entity)),
	});
}
} // namespace

ObjectDrawListSystem::ObjectDrawListSystem(object_draw_list::OffBlockRule offBlockRule)
    : _offBlockRule(offBlockRule)
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return;
	}
	_registry = &Locator::entitiesRegistry::value();
	// When the hand releases the thing that it holds, make the list again on the next two frames
	_letGo = _registry->OnDestroy<InHand>().connect<&ObjectDrawListSystem::OnLetGo>(*this);
}

ObjectDrawListSystem::~ObjectDrawListSystem()
{
	// The registry may have gone first, taking its signals with it
	if (Locator::entitiesRegistry::has_value() && &Locator::entitiesRegistry::value() == _registry)
	{
		_letGo.release();
	}
}

void ObjectDrawListSystem::OnLetGo(entt::registry& /*registry*/, entt::entity /*entity*/)
{
	RequestRebuild(2);
}

void ObjectDrawListSystem::RequestRebuild(uint32_t frames)
{
	_requests.Ask(frames);
}

void ObjectDrawListSystem::LoadBlocks()
{
	if (!_blocks.empty() || !Locator::terrainSystem::has_value())
	{
		return;
	}
	const auto& blocks = Locator::terrainSystem::value().GetBlocks();
	for (size_t i = 0; i < blocks.size(); ++i)
	{
		const auto& block = blocks[i];
		const auto& lnd = block.GetLndBlock();
		if (lnd == nullptr)
		{
			continue;
		}
		auto& listed = _blocks.emplace_back(
		    LandBlock {.block = {.corner = block.GetMapPosition(), .highestAltitude = block.GetHighestAltitude()},
		               .at = block.GetBlockPosition(),
		               .landIndex = i});
		// What its triangles need of its cells: the diagonal of each cell, and the open sea
		std::ranges::transform(lnd->cells, listed.cells.begin(), [](const lnd::LNDCell& cell) {
			return graphics::land_detail::CellFlags {.split = cell.properties.split != 0,
			                                         .openSea = (cell.flags & k_OpenSeaFlag) != 0};
		});
	}
}

void ObjectDrawListSystem::PrepareLand()
{
	LoadBlocks();
}

void ObjectDrawListSystem::FindParts()
{
	_parts.Clear();
	if (_registry == nullptr)
	{
		return;
	}
	// The draw of a totem draws its icon and its second plinth and icon. Only the test of the icon counts for the totem.
	_registry->Each<const VillageTotem>([this](entt::entity totem, const VillageTotem& parts) {
		for (const auto& [part, keeps] :
		     {std::pair {parts.icon, true}, std::pair {parts.ghost, false}, std::pair {parts.ghostIcon, false}})
		{
			if (_registry->Valid(part))
			{
				_parts.Add(part, {.owner = totem, .keepsOwner = keeps});
			}
		}
	});
}

void ObjectDrawListSystem::Update(uint32_t turn, bool landDrawn)
{
	FindParts();
	if (!Locator::camera::has_value() || !Locator::terrainSystem::has_value() || !Locator::entitiesMap::has_value() ||
	    _registry == nullptr)
	{
		// With nothing to see from, the list decides nothing
		_view.reset();
		_frame = {.rebuilt = true, .drawAll = true};
		return;
	}
	if (!landDrawn)
	{
		// Things made since the last frame go onto their blocks now, also on a frame that does not draw the land. The
		// blocks, their last showing, the clock's camera, the requests and the list stay as they are.
		static_cast<void>(Locator::entitiesMap::value().GetOffBlocks());
		_frame = object_draw_list::FrameWithoutLand();
		return;
	}
	LoadBlocks();
	const auto& camera = Locator::camera::value();
	_view = openblack::ecs::CameraView();
	// A block in view that starts or stops to show triangles makes the list again. With the land mirrored in the sea,
	// a block's box reaches as far under the water as it stands over it.
	const bool reflected = !Locator::config::has_value() || Locator::config::value().detail.landReflection;
	// The lakes above the sea mirror the blocks at their own levels, so a block's box reaches twice as high as the
	// highest lake
	float mirrorTop = 0.0f;
	if (const auto* lakes = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetLakeMap() : nullptr)
	{
		for (const auto& lake : lakes->GetLakes())
		{
			mirrorTop = std::max(mirrorTop, 2.0f * lake.level);
		}
	}
	// The blocks show the triangles that the land draws in this frame: the same classification of the blocks as the
	// land's draw
	const graphics::land_detail::FrameDetail* detail =
	    Locator::landDetailSystem::has_value() ? &Locator::landDetailSystem::value().For(camera) : nullptr;
	_inViewBlocks.clear();
	for (size_t i = 0; i < _blocks.size(); ++i)
	{
		auto& block = _blocks[i];
		block.block.reflected = reflected;
		block.block.mirrorTop = mirrorTop;
		block.inView = _blockViews.InView(_view->viewProjection, _view->nearPlane, block.block);
		if (block.inView)
		{
			_inViewBlocks.push_back(i);
		}
	}
	// The triangle test of each block reads the land and changes only the triangle sets of its own block. Thus the
	// worker threads can share the tests, and the answers are the same as when one thread does all of them.
	_inViewShows.resize(_inViewBlocks.size());
	const auto test = [this, detail](size_t index, size_t /*lane*/) {
		_inViewShows[index] =
		    Shows(_blocks[_inViewBlocks[index]], detail, _view->viewProjection, _view->nearPlane, _view->eye) ? 1 : 0;
	};
	if (_inViewBlocks.size() >= k_LeastBlocksOnThreads)
	{
		if (!_workers)
		{
			_workers = MakeWorkerPool();
		}
		_workers->ForEach(_inViewBlocks.size(), test);
	}
	else
	{
		for (size_t index = 0; index < _inViewBlocks.size(); ++index)
		{
			test(index, 0);
		}
	}
	bool changed = false;
	for (size_t index = 0; index < _inViewBlocks.size(); ++index)
	{
		changed = object_draw_list::ShowingChanged(_inViewShows[index] != 0, _blocks[_inViewBlocks[index]].shown) || changed;
	}
	// The player's "maximum detail" option removes the range and the most objects. A change of the option makes the
	// list again.
	const auto limits = object_draw_list::LimitsFor(Locator::config::has_value() && Locator::config::value().maximumDetail);
	if (limits != _limits)
	{
		_limits = limits;
		changed = true;
	}
	// Things made since the last frame go onto their blocks now, as the game puts them there when they are made
	static_cast<void>(Locator::entitiesMap::value().GetOffBlocks());
	_frame = _clock.Next(turn, _view->eye, camera.GetFocus(), changed || _requests.Pending());
	if (_frame.drawAll)
	{
		_keptParts.Clear();
	}
	if (_frame.rebuilt)
	{
		_requests.Rebuilt();
		_madeAt = turn;
		MakeList();
	}
	else if (_offBlockRule == object_draw_list::OffBlockRule::EveryFrame)
	{
		AddOffBlocks();
	}
}

std::span<const uint16_t> ObjectDrawListSystem::TrianglesOf(LandBlock& block, graphics::land_detail::Mesh mesh,
                                                            uint8_t coarserSides, bool dropOpenSea)
{
	const auto set =
	    static_cast<uint16_t>((static_cast<unsigned>(mesh) * 16 + (coarserSides & 0xFu)) * 2 + (dropOpenSea ? 1u : 0u));
	// The block makes a set the first time that it needs it. Then it finds the set by its number.
	auto& place = block.setPlaces.at(set);
	if (place == 0)
	{
		block.triangleSets.emplace_back(set,
		                                graphics::land_detail::BlockTriangles(mesh, coarserSides, dropOpenSea, block.cells));
		place = static_cast<uint8_t>(block.triangleSets.size());
	}
	return block.triangleSets[place - 1].second;
}

bool ObjectDrawListSystem::Shows(LandBlock& block, const graphics::land_detail::FrameDetail* detail,
                                 const glm::mat4& viewProjection, float nearPlane, glm::vec3 eye)
{
	namespace land_detail = graphics::land_detail;
	const auto& blocks = Locator::terrainSystem::value().GetBlocks();
	const auto* cells = block.landIndex < blocks.size() ? blocks[block.landIndex].GetCells() : nullptr;
	if (cells == nullptr)
	{
		return false;
	}
	// The mesh, the stitched sides and the morph that the land draws the block with in this frame. The land leaves out
	// the open sea only from a block with the full mesh and no morph.
	const bool classified =
	    detail != nullptr && block.landIndex < detail->blocks.size() && block.landIndex < detail->coarserSides.size();
	const auto drawn = classified ? detail->blocks[block.landIndex] : land_detail::BlockDetail {};
	const uint8_t coarserSides = classified ? detail->coarserSides[block.landIndex] : 0;
	const bool dropOpenSea = drawn.mesh == land_detail::Mesh::Full && drawn.morph == land_detail::Morph::None;
	const auto triangles = TrianglesOf(block, drawn.mesh, coarserSides, dropOpenSea);
	if (triangles.empty())
	{
		return false;
	}
	// The height in units of each corner as the land drew it last: its altitude on a land of the story. A block that
	// morphs draws its corners between their own heights and those of the coarser mesh.
	const auto& altitudes = blocks[block.landIndex].GetCornerAltitudes();
	const bool morphs = classified && drawn.morph != land_detail::Morph::None;
	// The corners stand at the heights that the land draws them at: land at sea level is flat at height 0
	const auto cornerAt = [&](uint16_t corner) {
		const size_t x = corner / land_detail::k_CornersPerSide;
		const size_t z = corner % land_detail::k_CornersPerSide;
		const uint16_t altitude =
		    morphs ? land_detail::DrawnCornerAltitude(altitudes, x, z, drawn.morph, *detail, block.block.corner)
		           : altitudes.at(corner);
		return glm::vec3(block.block.corner.x + static_cast<float>(x) * LandIslandInterface::k_CellSize,
		                 LandIslandInterface::GetDrawnAltitude(altitude),
		                 block.block.corner.y + static_cast<float>(z) * LandIslandInterface::k_CellSize);
	};
	return object_draw_list::BlockShowsWith(viewProjection, nearPlane, eye, land_detail::k_CornerCount, cornerAt, triangles);
}

void ObjectDrawListSystem::MakeList()
{
	for (const auto entity : _list)
	{
		_listedByIndex.at(static_cast<size_t>(entt::to_entity(entity))) = entt::null;
	}
	std::vector<object_draw_list::NearBlock> inView;
	for (const auto& block : _blocks)
	{
		if (block.inView)
		{
			inView.push_back({.block = block.at, .distance = object_draw_list::BlockDistance(_view->eye, block.block)});
		}
	}
	const auto nearToFar = object_draw_list::NearToFar(inView);
	const auto& map = Locator::entitiesMap::value();
	const auto offBlocks = map.GetOffBlocks();
	_blocksWalked = 0;
	_farthestWalked = 0.0f;
	for (const auto& block : nearToFar)
	{
		if (block.distance >= _limits.range)
		{
			break;
		}
		++_blocksWalked;
		_farthestWalked = block.distance;
	}
	_list = object_draw_list::MakeList(
	    nearToFar, [&map](glm::ivec2 block) { return map.GetOnBlock(block); }, offBlocks,
	    [this](entt::entity entity) { return DrawnOnTheirOwn(*_registry, entity); }, _limits, _offBlockRule);
	for (const auto entity : _list)
	{
		MarkListed(entity);
	}
}

void ObjectDrawListSystem::AddOffBlocks()
{
	for (const auto entity : Locator::entitiesMap::value().GetOffBlocks())
	{
		if (_list.size() >= _limits.most)
		{
			return;
		}
		if (!Listed(entity) && !DrawnOnTheirOwn(*_registry, entity))
		{
			_list.push_back(entity);
			MarkListed(entity);
		}
	}
}

void ObjectDrawListSystem::MarkListed(entt::entity entity)
{
	const auto index = static_cast<size_t>(entt::to_entity(entity));
	if (index >= _listedByIndex.size())
	{
		_listedByIndex.resize(index + 1, entt::null);
		_keptByIndex.resize(index + 1, false);
	}
	_listedByIndex[index] = entity;
	_keptByIndex[index] = false;
}

bool ObjectDrawListSystem::Listed(entt::entity entity) const
{
	const auto index = static_cast<size_t>(entt::to_entity(entity));
	return index < _listedByIndex.size() && _listedByIndex[index] == entity;
}

bool ObjectDrawListSystem::LandCallsOwnDraw(const Registry& registry, entt::entity entity) const
{
	if (!_view.has_value())
	{
		return false;
	}
	const bool listed = Listed(entity);
	return object_draw_list::LandCallsOwnDraw(_frame, OnTheWalkList(registry.TryGet<const WalkPath>(entity)), listed,
	                                          listed && _keptByIndex[static_cast<size_t>(entt::to_entity(entity))]);
}

bool ObjectDrawListSystem::Decides(const Registry& registry, entt::entity entity) const
{
	if (const auto part = _parts.Of(entity))
	{
		return Decides(registry, part->owner);
	}
	return DecidesWhole(registry, entity);
}

bool ObjectDrawListSystem::DecidesWhole(const Registry& registry, entt::entity entity) const
{
	const auto* resident = registry.TryGet<const MapCellResident>(entity);
	return _view.has_value() && resident != nullptr && !resident->cells.empty() && !DrawnOnTheirOwn(registry, entity);
}

bool ObjectDrawListSystem::Drawn(const Registry& registry, entt::entity entity) const
{
	// A part is drawn when its owner is drawn
	if (const auto part = _parts.Of(entity))
	{
		return Drawn(registry, part->owner);
	}
	if (!DecidesWhole(registry, entity))
	{
		return true;
	}
	if (!_frame.landDrawn || !Listed(entity))
	{
		return false;
	}
	return _frame.drawAll || _keptByIndex[static_cast<size_t>(entt::to_entity(entity))];
}

bool ObjectDrawListSystem::DrawnWith(const Registry& registry, entt::entity entity, const DrawnStores& stores) const
{
	// A part asks as its owner, by the registry
	if (_parts.Of(entity))
	{
		return Drawn(registry, entity);
	}
	const auto* resident = stores.Resident(entity);
	if (!_view.has_value() || resident == nullptr || resident->cells.empty() || stores.DrawnOnItsOwn(entity))
	{
		return true;
	}
	if (!_frame.landDrawn || !Listed(entity))
	{
		return false;
	}
	return _frame.drawAll || _keptByIndex[static_cast<size_t>(entt::to_entity(entity))];
}

DrawnStores::DrawnStores(const Registry& registry)
    : _resident(registry)
    , _temple(registry)
    , _highDetail(registry)
    , _walkPath(registry)
{
}

const MapCellResident* DrawnStores::Resident(entt::entity entity) const
{
	return _resident.TryGet(entity);
}

bool DrawnStores::DrawnOnItsOwn(entt::entity entity) const
{
	return object_draw_list::DrawnOnItsOwn({
	    .temple = _temple.Has(entity),
	    .highDetail = _highDetail.Has(entity),
	    .walkingTrack = OnTheWalkList(_walkPath.TryGet(entity)),
	});
}

bool ObjectDrawListSystem::NotesKept(entt::entity entity) const
{
	const auto part = _parts.Of(entity);
	return part.has_value() ? part->keepsOwner && Listed(part->owner) : Listed(entity);
}

void ObjectDrawListSystem::NoteFullFrame(entt::entity entity, bool staysDrawn)
{
	if (!_frame.drawAll)
	{
		return;
	}
	// A part that stays drawn keeps its owner drawn, whatever the test of the owner says
	if (const auto part = _parts.Of(entity))
	{
		if (part->keepsOwner && staysDrawn && Listed(part->owner))
		{
			_keptParts.Keep(part->owner);
			_keptByIndex[static_cast<size_t>(entt::to_entity(part->owner))] = true;
		}
		return;
	}
	if (Listed(entity))
	{
		_keptByIndex[static_cast<size_t>(entt::to_entity(entity))] = staysDrawn || _keptParts.Keeps(entity);
	}
}

ObjectDrawListSystemInterface::Summary ObjectDrawListSystem::GetSummary() const
{
	return {.active = _view.has_value(),
	        .frame = _frame,
	        .madeAt = _madeAt,
	        .blocksInView = static_cast<uint32_t>(std::ranges::count_if(_blocks, &LandBlock::inView)),
	        .blocksWalked = _blocksWalked,
	        .farthestWalked = _farthestWalked,
	        .things = static_cast<uint32_t>(_list.size()),
	        .kept = static_cast<uint32_t>(std::ranges::count_if(
	            _list, [this](entt::entity entity) { return _keptByIndex[static_cast<size_t>(entt::to_entity(entity))]; })),
	        .full = _list.size() >= _limits.most,
	        .rebuildsAsked = _requests.Left()};
}

void ObjectDrawListSystem::Reset()
{
	_clock.Reset();
	_blocks.clear();
	_view.reset();
	_frame = {.rebuilt = true, .drawAll = true};
	for (const auto entity : _list)
	{
		_listedByIndex.at(static_cast<size_t>(entt::to_entity(entity))) = entt::null;
	}
	_list.clear();
	_madeAt.reset();
	_requests.Reset();
	_parts.Clear();
	_keptParts.Clear();
}
