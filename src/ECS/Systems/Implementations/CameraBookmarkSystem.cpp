/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CameraBookmarkSystem.h"

#include <optional>
#include <vector>

#include <glm/gtx/vec_swizzle.hpp>

#include "3D/LandIslandInterface.h"
#include "3D/PhysicsDrawMatrix.h"
#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Camera/CreatureCameraModel.h"
#include "Camera/DanceCameraModel.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/DoubleClickFlight.h"
#include "Camera/FightCameraModel.h"
#include "Camera/SavedCamera.h"
#include "ECS/Archetypes/CameraBookmarkArchetype.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/CameraBookmark.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/TempleConstruction.h"
#include "ECS/ThingMapPlace.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{

/// The point under the cursor of this computer's player, from the last report of its hand that a turn did. This is the
/// point on the land, the sea or a thing, not the place of the hand. With no hands, the point that the camera looks at.
glm::vec3 PointUnderCursor(const Camera& camera)
{
	if (Locator::handSystem::has_value())
	{
		const auto& hands = Locator::handSystem::value();
		if (const auto point = hands.GetReportedPointUnderCursor(hands.GetOwnPlayer()); point.has_value())
		{
			return *point;
		}
	}
	return camera.GetFocus();
}

/// The keys measure the camera from the eye that the last frame drew
glm::vec3 DrawnEye(const Camera& camera)
{
	return camera.GetOrigin(Camera::Interpolation::Drawn);
}

/// The place that the Tab key flies to in a town: its working storage pit, else its village centre, on the land
std::optional<glm::vec3> TownPlace(entt::entity town)
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::optional<glm::vec3> place;
	if (const auto pit = ecs::construction::StoragePitOf(town); pit.has_value() && ecs::construction::IsBuilt(*pit))
	{
		place = registry.Get<const Transform>(*pit).position;
	}
	else
	{
		const auto id = registry.Get<const Town>(town).id;
		registry.Each<const Abode, const Transform>([&](entt::entity, const Abode& abode, const Transform& transform) {
			if (!place.has_value() && abode.type == AbodeNumber::TownCentre && abode.townId == id)
			{
				place = transform.position;
			}
		});
	}
	if (place.has_value() && Locator::terrainSystem::has_value())
	{
		place->y = Locator::terrainSystem::value().GetHeightAt(glm::xz(*place));
	}
	return place;
}

/// The view, or no view when it has a point that is not made of numbers
[[nodiscard]] std::optional<CameraBookmarkView> UsableView(const std::optional<CameraBookmarkView>& view)
{
	const bool usable = view.has_value() && camera_saved::IsUsable(view->point) && camera_saved::IsUsable(view->cameraOffset);
	return usable ? view : std::nullopt;
}

/// The bookmark, or an empty bookmark of the same slot when it has a point that is not made of numbers
[[nodiscard]] CameraBookmark UsableBookmark(const CameraBookmark& bookmark)
{
	const bool usable = camera_saved::IsUsable(bookmark.point) && camera_saved::IsUsable(bookmark.cameraOffset);
	return usable ? bookmark : CameraBookmark {.number = bookmark.number};
}

} // namespace

bool CameraBookmarkSystem::Initialize()
{
	_bookmarks = archetypes::CameraBookmarkArchetype::CreateAll();
	ForgetLand();
	return true;
}

void CameraBookmarkSystem::ForgetLand()
{
	// Each land clears all the bookmarks, the go-back view and the place of the town key. The current slot goes back to
	// the first, no bookmark is followed and the Tab key starts from no town. The throb of the markers does not start
	// again: its clock runs on from land to land.
	ResetSlots();
	_back.reset();
	_townKey.reset();
	_lastTown.reset();
	_current = 0;
	_followed.reset();
}

void CameraBookmarkSystem::ResetSlots()
{
	for (size_t slot = 0; slot < _slots.size(); ++slot)
	{
		_slots.at(slot) = CameraBookmark {.number = static_cast<uint8_t>(slot)};
	}
}

void CameraBookmarkSystem::FindAfterLoad()
{
	// The load removed the markers with the other things that only the frames make. Thus the slots get new markers.
	ResetSlots();
	_bookmarks = archetypes::CameraBookmarkArchetype::CreateAll();
	// A world that an older version of the game saved keeps the bookmarks in the registry of the land. The slots take
	// them, and the old entities go. The saved state of the system can then replace the slots.
	auto& world = Locator::entitiesRegistry::value();
	std::vector<entt::entity> old;
	world.Each<const CameraBookmark>([this, &old](entt::entity entity, const CameraBookmark& bookmark) {
		old.push_back(entity);
		if (bookmark.number < _slots.size())
		{
			_slots.at(bookmark.number) = bookmark;
		}
	});
	world.Destroy(old.begin(), old.end());
	for (size_t slot = 0; slot < _slots.size(); ++slot)
	{
		ShowMarker(slot);
	}
	_back.reset();
	_lastTown.reset();
	_followed.reset();
}

void CameraBookmarkSystem::ShowMarker(size_t slot)
{
	if (!Locator::drawnRegistry::has_value() || slot >= _slots.size())
	{
		return;
	}
	auto& registry = Locator::drawnRegistry::value();
	const auto entity = _bookmarks.at(slot);
	if (!registry.Valid(entity) || !registry.AllOf<CameraBookmark>(entity))
	{
		return;
	}
	const auto& bookmark = _slots.at(slot);
	registry.Get<CameraBookmark>(entity) = bookmark;
	// The marker shows only while its bookmark is set
	if (bookmark.set)
	{
		registry.AssignOrReplace<Transform>(entity, camera_bookmarks::MarkerPlace(bookmark.point), glm::mat3(1.0f),
		                                    glm::vec3(GetMarkerHalfSize(), 1.0f));
	}
	else if (registry.AllOf<Transform>(entity))
	{
		registry.Remove<Transform>(entity);
	}
}

void CameraBookmarkSystem::SaveState(reflection::BinaryWriter& out) const
{
	const auto back = UsableView(_back);
	const auto townKey = UsableView(_townKey);
	const auto backPoint = back.has_value() ? std::optional(back->point) : std::nullopt;
	const auto backOffset = back.has_value() ? std::optional(back->cameraOffset) : std::nullopt;
	reflection::Save(out, backPoint);
	reflection::Save(out, backOffset);
	reflection::Save(out, _current);
	reflection::Save(out, _followed);
	reflection::Save(out, _enabled);
	const auto townPoint = townKey.has_value() ? std::optional(townKey->point) : std::nullopt;
	const auto townOffset = townKey.has_value() ? std::optional(townKey->cameraOffset) : std::nullopt;
	reflection::Save(out, townPoint);
	reflection::Save(out, townOffset);
	// The saved game keeps the bookmark of each number key, as the game keeps it with the camera
	for (const auto& slot : _slots)
	{
		const auto bookmark = UsableBookmark(slot);
		reflection::Save(out, bookmark.set);
		reflection::Save(out, bookmark.point);
		reflection::Save(out, bookmark.thing);
		reflection::Save(out, bookmark.cameraOffset);
	}
}

bool CameraBookmarkSystem::LoadState(reflection::BinaryReader& in)
{
	std::optional<glm::vec3> backPoint;
	std::optional<glm::vec3> backOffset;
	size_t current = 0;
	std::optional<size_t> followed;
	bool enabled = true;
	reflection::Load(in, backPoint);
	reflection::Load(in, backOffset);
	reflection::Load(in, current);
	reflection::Load(in, followed);
	reflection::Load(in, enabled);
	// A save made before the town key was kept has no town key
	std::optional<glm::vec3> townPoint;
	std::optional<glm::vec3> townOffset;
	if (in.Remaining() > 0)
	{
		reflection::Load(in, townPoint);
		reflection::Load(in, townOffset);
	}
	// A save made while the land kept the bookmarks has no slots here. The slots that the load found in the land stay.
	auto slots = _slots;
	if (in.Remaining() > 0)
	{
		for (size_t slot = 0; slot < slots.size(); ++slot)
		{
			auto& bookmark = slots.at(slot);
			bookmark = CameraBookmark {.number = static_cast<uint8_t>(slot)};
			reflection::Load(in, bookmark.set);
			reflection::Load(in, bookmark.point);
			reflection::Load(in, bookmark.thing);
			reflection::Load(in, bookmark.cameraOffset);
			bookmark = UsableBookmark(bookmark);
		}
	}
	if (in.Failed())
	{
		return false;
	}
	_back = backPoint.has_value() && backOffset.has_value()
	            ? UsableView(View {.point = *backPoint, .cameraOffset = *backOffset})
	            : std::nullopt;
	_townKey = townPoint.has_value() && townOffset.has_value()
	               ? UsableView(View {.point = *townPoint, .cameraOffset = *townOffset})
	               : std::nullopt;
	_current = current;
	_followed = followed;
	_enabled = enabled;
	_slots = slots;
	for (size_t slot = 0; slot < _slots.size(); ++slot)
	{
		ShowMarker(slot);
	}
	return true;
}

PlayerCameraBookmarks CameraBookmarkSystem::GetPlayerBookmarks() const
{
	return {
	    .slots = _slots, .back = _back, .townKey = _townKey, .lastTown = _lastTown, .current = _current, .followed = _followed};
}

void CameraBookmarkSystem::KeepPlayerBookmarks(const PlayerCameraBookmarks& bookmarks)
{
	_slots = bookmarks.slots;
	_back = bookmarks.back;
	_townKey = bookmarks.townKey;
	_lastTown = bookmarks.lastTown;
	_current = bookmarks.current;
	_followed = bookmarks.followed;
	for (size_t slot = 0; slot < _slots.size(); ++slot)
	{
		ShowMarker(slot);
	}
}

void CameraBookmarkSystem::Update(std::chrono::milliseconds frameGameTime, bool landDrawn)
{
	// The throb moves on only on a frame that draws the land
	if (landDrawn)
	{
		_pulseClockMs = camera_bookmarks::StepPulseClock(_pulseClockMs, static_cast<int32_t>(frameGameTime.count()));
	}
	if (!Locator::drawnRegistry::has_value())
	{
		return;
	}
	const auto size = glm::vec3(GetMarkerHalfSize(), 1.0f);
	const auto& world = Locator::entitiesRegistry::value();
	auto& markers = Locator::drawnRegistry::value();
	for (size_t slot = 0; slot < _slots.size(); ++slot)
	{
		const auto& bookmark = _slots.at(slot);
		const auto entity = _bookmarks.at(slot);
		if (!bookmark.set || !markers.Valid(entity) || !markers.AllOf<CameraBookmark>(entity))
		{
			continue;
		}
		auto* transform = markers.TryGet<Transform>(entity);
		if (transform == nullptr)
		{
			continue;
		}
		// The marker keeps the bookmark as the turns last moved it
		markers.Get<CameraBookmark>(entity) = bookmark;
		// A marker on a thing goes where the frame draws the thing
		auto point = bookmark.point;
		if (bookmark.thing != entt::null && world.Valid(bookmark.thing))
		{
			if (const auto* at = world.TryGet<const Transform>(bookmark.thing); at != nullptr)
			{
				point = physics_draw::Position(at->position, world.TryGet<const PhysicsDrawPose>(bookmark.thing));
			}
		}
		transform->position = camera_bookmarks::MarkerPlace(point);
		transform->scale = size;
	}
}

void CameraBookmarkSystem::ProcessTurn()
{
	const auto& registry = Locator::entitiesRegistry::value();
	for (auto& bookmark : _slots)
	{
		if (!bookmark.set || bookmark.thing == entt::null)
		{
			continue;
		}
		// A bookmark forgets a thing that has gone, and stays at its last place
		const auto* at = registry.Valid(bookmark.thing) ? registry.TryGet<const Transform>(bookmark.thing) : nullptr;
		if (at == nullptr)
		{
			bookmark.thing = entt::null;
			continue;
		}
		// The bookmark goes to the map position of the thing, at the height of the thing above the land there
		bookmark.point = ecs::thing_map_place::PointOf(registry, bookmark.thing);
	}

	// The world camera flies to the bookmark that it follows, each turn. The fight view is a part of the world camera.
	// Another camera stops the follow, also the path of a miracle. A move of the camera by the player also stops it.
	if (!Locator::camera::has_value())
	{
		return;
	}
	const auto& model = Locator::camera::value().GetModel();
	const auto* world = dynamic_cast<const DefaultWorldCameraModel*>(&model);
	const auto* fight = dynamic_cast<const FightCameraModel*>(&model);
	const bool pathHolds = Locator::cameraPathSystem::has_value() && Locator::cameraPathSystem::value().HoldsCamera();
	const bool moved = (world != nullptr && world->MovedByPlayer()) || (fight != nullptr && fight->MovedByPlayer());
	const auto turn =
	    camera_bookmarks::Follow(_followed.has_value(), (world != nullptr || fight != nullptr) && !pathHolds, moved);
	if (turn.jump)
	{
		JumpTo(*_followed);
	}
	if (turn.stop)
	{
		_followed.reset();
	}
}

void CameraBookmarkSystem::SetBookmark(size_t slot, glm::vec3 point, std::optional<entt::entity> thing, glm::vec3 cameraOrigin)
{
	if (slot >= _slots.size())
	{
		return;
	}
	_followed.reset();
	_current = slot;
	const auto& registry = Locator::entitiesRegistry::value();
	auto& bookmark = _slots.at(slot);
	bookmark.set = true;
	bookmark.thing = entt::null;
	bookmark.point = point;
	// A bookmark on a thing starts at the map position of the thing, at the height of the thing above the land there
	if (thing.has_value() && registry.Valid(*thing) && registry.AllOf<Transform>(*thing))
	{
		bookmark.thing = *thing;
		bookmark.point = ecs::thing_map_place::PointOf(registry, *thing);
	}
	bookmark.cameraOffset = cameraOrigin - bookmark.point;
	ShowMarker(slot);
}

void CameraBookmarkSystem::ClearBookmark(size_t slot)
{
	if (slot >= _slots.size())
	{
		return;
	}
	auto& bookmark = _slots.at(slot);
	bookmark.set = false;
	bookmark.thing = entt::null;
	ShowMarker(slot);
}

bool CameraBookmarkSystem::IsSet(size_t slot) const
{
	return slot < _slots.size() && _slots.at(slot).set;
}

std::optional<CameraBookmarkSystem::View> CameraBookmarkSystem::ViewOf(size_t slot) const
{
	if (slot == camera_bookmarks::k_BackSlot)
	{
		return _back;
	}
	if (!IsSet(slot))
	{
		return std::nullopt;
	}
	const auto& bookmark = _slots.at(slot);
	return View {.point = bookmark.point, .cameraOffset = bookmark.cameraOffset};
}

void CameraBookmarkSystem::JumpTo(size_t slot)
{
	const auto view = ViewOf(slot);
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	if (!view.has_value() || inTemple || !Locator::camera::has_value())
	{
		return;
	}
	_current = slot;
	if (_followed != slot)
	{
		_followed.reset();
	}
	auto& camera = Locator::camera::value();
	// The path of a miracle gives the camera back to the camera of the player at once. The jump then flies that camera.
	if (Locator::cameraPathSystem::has_value() && Locator::cameraPathSystem::value().HoldsCamera())
	{
		Locator::cameraPathSystem::value().Stop();
	}
	// The jump flies the world camera. From the creature's camera the game first changes to the world camera, but not
	// from a camera that cannot be left: that of the hand on a creature or of a script. The fight view is a part of the
	// world camera.
	const auto isWorld = [&camera]() {
		const auto& model = camera.GetModel();
		return dynamic_cast<const DefaultWorldCameraModel*>(&model) != nullptr ||
		       dynamic_cast<const FightCameraModel*>(&model) != nullptr;
	};
	if (!isWorld())
	{
		if (!camera.GetModel().CanBeLeft())
		{
			return;
		}
		if (Locator::creatureModeSystem::has_value() && dynamic_cast<const CreatureCameraModel*>(&camera.GetModel()) != nullptr)
		{
			Locator::creatureModeSystem::value().Leave();
		}
		// From the camera of a dance, a new world camera starts from where the camera is, over the camera of the dance
		else if (dynamic_cast<const DanceCameraModel*>(&camera.GetModel()) != nullptr)
		{
			camera.SetModel(std::make_unique<DefaultWorldCameraModel>(camera.GetOrigin(), camera.GetFocus()));
		}
		if (!isWorld())
		{
			return;
		}
	}
	camera.GetModel().SetFlight(view->point + view->cameraOffset, view->point, camera_fly::k_BookmarkRise);
	// The go-back key keeps the view from before the jump: the point under the cursor, and the drawn eye from it
	const auto point = PointUnderCursor(camera);
	_back = View {.point = point, .cameraOffset = DrawnEye(camera) - point};
}

void CameraBookmarkSystem::JumpBack()
{
	JumpTo(camera_bookmarks::k_BackSlot);
}

std::array<bool, camera_bookmarks::k_SteppedSlots> CameraBookmarkSystem::SteppedSet() const
{
	std::array<bool, camera_bookmarks::k_SteppedSlots> set {};
	for (size_t slot = 0; slot < set.size(); ++slot)
	{
		set.at(slot) = IsSet(slot);
	}
	return set;
}

void CameraBookmarkSystem::JumpToNext()
{
	if (const auto slot = camera_bookmarks::NextSet(_current, SteppedSet()); slot.has_value())
	{
		JumpTo(*slot);
	}
}

void CameraBookmarkSystem::JumpToPrevious()
{
	if (const auto slot = camera_bookmarks::PreviousSet(_current, SteppedSet()); slot.has_value())
	{
		JumpTo(*slot);
	}
}

void CameraBookmarkSystem::FlyToNextTown(std::optional<entt::entity> thingUnderHand)
{
	if (!Locator::playerSystem::has_value() || !Locator::camera::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto towns = player_towns::InOrder(
	    registry, (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE));
	std::vector<camera_bookmarks::TownStop> stops;
	std::vector<std::optional<glm::vec3>> places;
	stops.reserve(towns.size());
	places.reserve(towns.size());
	for (const auto town : towns)
	{
		places.push_back(TownPlace(town));
		stops.push_back({.id = registry.Get<const Town>(town).id, .hasPlace = places.back().has_value()});
	}
	const auto next = camera_bookmarks::NextTown(stops, _lastTown);
	if (!next.has_value())
	{
		return;
	}
	const auto place = *places.at(*next);
	auto& camera = Locator::camera::value();
	// The town key keeps the place as a number key does: on the thing under the hand, if there is one
	_followed.reset();
	_current = camera_bookmarks::k_TownSlot;
	auto point = place;
	if (thingUnderHand.has_value() && registry.Valid(*thingUnderHand) && registry.AllOf<Transform>(*thingUnderHand))
	{
		point = ecs::thing_map_place::PointOf(registry, *thingUnderHand);
	}
	_townKey = View {.point = point, .cameraOffset = DrawnEye(camera) - point};
	_lastTown = stops.at(*next).id;
	// Only the world camera flies
	const auto& model = camera.GetModel();
	if (dynamic_cast<const DefaultWorldCameraModel*>(&model) != nullptr ||
	    dynamic_cast<const FightCameraModel*>(&model) != nullptr)
	{
		camera.GetModel().SetFlight(camera_bookmarks::TownViewFrom(place), place, camera_fly::k_BookmarkRise);
	}
}

void CameraBookmarkSystem::ToggleFollow(size_t slot)
{
	if (slot >= _slots.size())
	{
		return;
	}
	// A bookmark that is not set has no thing. Thus the key does a jump that does nothing, and the follow stops.
	const auto& bookmark = _slots.at(slot);
	switch (camera_bookmarks::ShiftKey(bookmark.thing != entt::null, _followed, slot))
	{
	case camera_bookmarks::FollowKey::Jump:
		JumpTo(slot);
		_followed.reset();
		break;
	case camera_bookmarks::FollowKey::Follow:
		_followed = slot;
		break;
	case camera_bookmarks::FollowKey::Stop:
		_followed.reset();
		break;
	}
}
