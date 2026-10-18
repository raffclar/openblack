/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "PickingSystem.h"

#include <algorithm>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandLine.h"
#include "3D/MapCoords.h"
#include "3D/Seabed.h"
#include "Camera/PlanetNavigation.h"
#include "Common/X87Vector.h"
#include "Creature/CreatureMorph.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/BoatFilm.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SeeThrough.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/UndrawnPickModel.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Components/Vortex.h"
#include "ECS/DyingVillager.h"
#include "ECS/PosedModel.h"
#include "ECS/Registry.h"
#include "ECS/RewardOpening.h"
#include "ECS/ScriptHighlightRules.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/RenderingSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "ECS/UndrawnPicks.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The cursor pick reads the rise of each corner of a model that follows the land in its own way
constexpr auto k_PickedLand = ecs::posed_model::LandFollow::AsPicked;
/// The line test of the hand feel uses the model as its matrix and bones put it. A model that follows the land does
/// not move with the land here, but it does in the draw and the cursor pick.
constexpr auto k_FeltLand = ecs::posed_model::LandFollow::Ignore;

/// EXPERIMENT (not for merge): the sea bed, while the experiment's view is on
const seabed::Seabed* SeabedWhileOn()
{
	if (!Locator::underwaterSystem::has_value())
	{
		return nullptr;
	}
	const auto& underwater = Locator::underwaterSystem::value();
	const auto& seabed = underwater.GetSeabed();
	return underwater.IsEnabled() && seabed.size.x > 1 && seabed.size.y > 1 ? &seabed : nullptr;
}

/// EXPERIMENT (not for merge): the sea bed for the camera's own feel of the land, while the experiment's view is on and
/// the camera is under the sea. Above the sea the camera feels the land as the game does.
const seabed::Seabed* SeabedToPick()
{
	return Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEyeUnder() ? SeabedWhileOn()
	                                                                                                 : nullptr;
}

/// EXPERIMENT (not for merge): the height units of a corner with the sea bed: the land's altitude above the sea, else
/// the sea bed under the water, below 0
float CornerWithSeabed(const seabed::Seabed& seabed, int32_t x, int32_t z)
{
	const int32_t cx = std::clamp(x, 0, seabed.size.x - 1);
	const int32_t cz = std::clamp(z, 0, seabed.size.y - 1);
	const auto altitude =
	    Locator::terrainSystem::value().GetCell({static_cast<uint16_t>(cx), static_cast<uint16_t>(cz)}).altitude;
	if (altitude > seabed::k_SeaLevelAltitude)
	{
		return static_cast<float>(altitude);
	}
	const auto depth = seabed.depth[(static_cast<size_t>(cz) * static_cast<size_t>(seabed.size.x)) + static_cast<size_t>(cx)];
	return -depth / land_line::k_HeightUnit;
}

/// The land's corner heights as the game reads them for its line test: the cell's own block holds its far corners.
/// EXPERIMENT (not for merge): with a sea bed, the line meets the sea bed in every cell of the map.
std::optional<land_line::CellHeights> CornersWith(const seabed::Seabed* seabed, int32_t x, int32_t z)
{
	if (!Locator::terrainSystem::has_value())
	{
		return std::nullopt;
	}
	if (seabed != nullptr)
	{
		return land_line::CellHeights {.here = CornerWithSeabed(*seabed, x, z),
		                               .acrossX = CornerWithSeabed(*seabed, x + 1, z),
		                               .acrossZ = CornerWithSeabed(*seabed, x, z + 1),
		                               .acrossBoth = CornerWithSeabed(*seabed, x + 1, z + 1)};
	}
	const auto& land = Locator::terrainSystem::value();
	const auto* cell = land.FindCell({static_cast<uint16_t>(x), static_cast<uint16_t>(z)});
	if (cell == nullptr)
	{
		return std::nullopt;
	}
	// Within a block's 17 by 17 cells, +1 is across z and +17 across x. The heights are the altitudes on a land of the
	// story.
	return land_line::CellHeights {.here = static_cast<float>(land.HeightUnitsOf(cell[0], x, z)),
	                               .acrossX = static_cast<float>(land.HeightUnitsOf(cell[17], x + 1, z)),
	                               .acrossZ = static_cast<float>(land.HeightUnitsOf(cell[1], x, z + 1)),
	                               .acrossBoth = static_cast<float>(land.HeightUnitsOf(cell[18], x + 1, z + 1))};
}

/// The height of the land at a point. EXPERIMENT (not for merge): with a sea bed, the sea bed under the water.
float HeightWith(const seabed::Seabed* seabed, glm::vec2 point)
{
	const float land = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
	return seabed != nullptr ? Locator::underwaterSystem::value().FloorAt(point, land) : land;
}

/// The camera's own feel of the land
std::optional<land_line::CellHeights> CornersOf(int32_t x, int32_t z)
{
	return CornersWith(SeabedToPick(), x, z);
}

float HeightAt(glm::vec2 point)
{
	return HeightWith(SeabedToPick(), point);
}

/// EXPERIMENT (not for merge): a line from far round the planet starts where it comes near the map, so that the line
/// tests stay short. Lines that start near the map stay as they are.
std::optional<planet_nav::Line> NearMap(glm::vec3 from, glm::vec3 to)
{
	const float middle = 0.5f * static_cast<float>(LandIslandInterface::k_MapCellsPerSide) * LandIslandInterface::k_CellSize;
	return planet_nav::LineNearMap(from, to, {middle, 0.0f, middle}, planet_nav::k_PickReach);
}

/// The land or sea under a pixel, from the camera through the pixel's point on the near plane, as land_line::UnderPixel
/// finds it with the sea, kept within the reach round the map's middle. EXPERIMENT (not for merge): while the
/// experiment's view is on, the line goes through the water to the sea bed, from above the sea or under it. A line that
/// meets no sea bed in the map's cells (past the map's edge) meets the far floor of the open sea, at the sea bed's
/// greatest depth. The point is not kept within the reach, and its height is that of the floor there.
std::optional<glm::vec3> PickUnderPixel(glm::vec3 camera, glm::vec3 nearPoint)
{
	// EXPERIMENT (not for merge): from far round the planet the line starts near the map
	const auto near = NearMap(camera, nearPoint);
	if (!near.has_value())
	{
		return std::nullopt;
	}
	camera = near->from;
	nearPoint = near->to;
	const auto* seabed = SeabedWhileOn();
	if (seabed == nullptr)
	{
		const auto under = land_line::UnderPixel(camera, nearPoint, true, CornersOf, HeightAt);
		return under.has_value() ? std::optional(land_line::KeptInReach(*under)) : std::nullopt;
	}
	const auto corners = [seabed](int32_t x, int32_t z) { return CornersWith(seabed, x, z); };
	if (const auto hit = land_line::LandAlong(camera, nearPoint, corners))
	{
		return glm::vec3(hit->x, HeightWith(seabed, *hit), hit->y);
	}
	if (const auto floor = land_line::PlaneAhead(camera, nearPoint, -seabed::k_MaxDepth))
	{
		return glm::vec3(floor->x, HeightWith(seabed, {floor->x, floor->z}), floor->z);
	}
	return std::nullopt;
}

/// The middle of the model a seed shows in its picture, as the model is made (neither turned nor scaled), nothing for a
/// seed that shows no model
glm::vec3 SeedModelMiddle(SpellSeedType seed, float ownerAlignment)
{
	if (seed == SpellSeedType::None || !Locator::infoConstants::has_value() || !Locator::resources::has_value())
	{
		return glm::vec3(0.0f);
	}
	const auto model = magic::GetSeedModel(Locator::infoConstants::value(), seed, ownerAlignment);
	auto& meshes = Locator::resources::value().GetMeshes();
	const auto id = model.has_value() ? resources::HashIdentifier(*model) : entt::id_type {0};
	if (!model.has_value() || !meshes.Contains(id))
	{
		return glm::vec3(0.0f);
	}
	return meshes.Handle(id)->GetBoundingBox().Center();
}

/// A player's alignment, nobody's being 0
float AlignmentOf(PlayerNames player)
{
	return Locator::alignmentSystem::has_value() && player != PlayerNames::NEUTRAL
	           ? Locator::alignmentSystem::value().GetPlayerAlignment(player)
	           : 0.0f;
}

/// The half extents of a mesh's box, none for a mesh that isn't there
glm::vec3 HalfExtentsOf(entt::id_type mesh)
{
	auto& meshes = Locator::resources::value().GetMeshes();
	return meshes.Contains(mesh) ? meshes.Handle(mesh)->GetBoundingBox().Size() * 0.5f : glm::vec3(0.0f);
}

} // namespace

std::optional<glm::vec3> PickingSystem::LandAlong(glm::vec3 from, glm::vec3 to) const
{
	const auto near = NearMap(from, to);
	if (!near.has_value())
	{
		return std::nullopt;
	}
	if (const auto hit = land_line::LandAlong(near->from, near->to, CornersOf))
	{
		return glm::vec3(hit->x, HeightAt(*hit), hit->y);
	}
	return std::nullopt;
}

std::optional<glm::vec3> PickingSystem::LandOrSeaAlong(glm::vec3 from, glm::vec3 to, glm::vec3 camera) const
{
	const auto near = NearMap(from, to);
	if (!near.has_value())
	{
		return std::nullopt;
	}
	if (const auto hit = land_line::LandOrSeaAlong(near->from, near->to, camera, CornersOf))
	{
		return glm::vec3(hit->x, HeightAt(*hit), hit->y);
	}
	return std::nullopt;
}

std::optional<glm::vec3> PickingSystem::LandUnderPixel(glm::vec3 camera, glm::vec3 nearPoint, Sea sea) const
{
	// The camera's own feel: the line from the camera through the pixel, carried on to the map's edge, meets the land, or
	// else the sea near the camera
	if (sea == Sea::NearCamera)
	{
		return LandOrSeaAlong(camera, nearPoint, camera);
	}
	if (sea == Sea::Anywhere)
	{
		return PickUnderPixel(camera, nearPoint);
	}
	const auto near = NearMap(camera, nearPoint);
	if (!near.has_value())
	{
		return std::nullopt;
	}
	if (const auto point = land_line::UnderPixel(near->from, near->to, false, CornersOf, HeightAt))
	{
		return land_line::KeptInReach(*point);
	}
	return std::nullopt;
}

PickingSystemInterface::Pick picking::Locked(const PickingSystemInterface::Pick& previous, std::optional<glm::vec3> land,
                                             float landDistance)
{
	auto pick = previous;
	if (land.has_value())
	{
		pick.land = land;
		pick.point = land;
		pick.distance = landDistance;
	}
	return pick;
}

void picking::CarryHover(const PickingSystemInterface::Pick& previous, PickingSystemInterface::Pick& next, float seconds)
{
	if (next.object == previous.hoverObject)
	{
		next.hoverObject = previous.hoverObject;
		next.hoverSeconds = previous.hoverSeconds + seconds;
	}
	else
	{
		next.hoverObject = next.object;
		next.hoverSeconds = 0.0f;
	}
}

void picking::WeighScreenShapes(PickingSystemInterface::Pick& pick, const PickingSystemInterface::ScreenShapes& shapes,
                                bool objectIsCreature)
{
	pick.textBubble = false;
	pick.rope = false;
	std::optional<float> bubble = shapes.textBubble;
	// The text bubble nearer than the object drops the object; no nearer, the object keeps the cursor
	if (pick.object.has_value())
	{
		if (bubble.has_value() && *bubble < pick.distance)
		{
			pick.object.reset();
		}
		else
		{
			bubble.reset();
		}
	}
	// With no object, the land nearer than the bubble drops it
	if (!pick.object.has_value() && bubble.has_value() && pick.landDistance < *bubble)
	{
		bubble.reset();
	}
	// The rope touched strictly nearer than what is left takes the cursor, but never from a creature
	if (shapes.rope.has_value())
	{
		const float rope = *shapes.rope;
		if (pick.object.has_value())
		{
			if (!objectIsCreature && rope < pick.distance)
			{
				pick.object.reset();
				pick.rope = true;
			}
		}
		else if (bubble.has_value())
		{
			if (rope < *bubble)
			{
				bubble.reset();
				pick.rope = true;
			}
		}
		else if (rope < pick.landDistance)
		{
			pick.rope = true;
		}
	}
	if (pick.object.has_value())
	{
		return;
	}
	if (bubble.has_value())
	{
		pick.textBubble = true;
		pick.point = shapes.textBubblePoint;
		pick.distance = *bubble;
		return;
	}
	pick.point = pick.land;
	pick.distance = pick.landDistance;
}

namespace
{
/// Along a line, how far (in its direction's lengths) it first meets a broken building's triangles, from either side; a
/// triangle nearly edge on to the line is passed by
std::optional<float> BrokenAlong(const physics::damage::Mesh& mesh, glm::vec3 from, glm::vec3 direction)
{
	constexpr float k_EdgeOn = 0.005f;
	std::optional<float> nearest;
	for (const auto& primitive : mesh.primitives)
	{
		for (const auto& triangle : primitive.triangles)
		{
			const auto a = triangle.corners[0].position;
			const auto b = triangle.corners[1].position;
			const auto c = triangle.corners[2].position;
			auto normal = glm::cross(b - a, c - a);
			if (normal != glm::vec3(0.0f))
			{
				normal = glm::normalize(normal);
			}
			const float facing = glm::dot(direction, normal);
			if (std::abs(facing) <= k_EdgeOn)
			{
				continue;
			}
			const float along = (glm::dot(normal, a) - glm::dot(from, normal)) / facing;
			const auto point = from + direction * along;
			// Inside when the point is on the same side of all three sides
			const auto side = [&normal, &point](glm::vec3 p, glm::vec3 q) {
				return glm::dot(glm::cross(point - p, q - p), normal) > 0.0f ? 1 : 0;
			};
			const int inside = side(a, b) + side(b, c) + side(c, a);
			if ((inside == 0 || inside == 3) && (!nearest.has_value() || along < *nearest))
			{
				nearest = along;
			}
		}
	}
	return nearest;
}
} // namespace

void PickingSystem::PickUnderCursor(const Frame& frame)
{
	const auto& view = frame.view;
	// The memos forget the models that the last two picks and hand feels did not test
	_placedMemo.EndPass();
	_feelPlacedMemo.EndPass();
	_distanceMemo.EndPass();
	_feelMemo.EndPass();

	// The land or sea under the cursor, counted a little further than it is
	float landDistance = std::numeric_limits<float>::max();
	std::optional<glm::vec3> land;
	if (const auto under = PickUnderPixel(view.camera, frame.nearPoint))
	{
		landDistance = screen_pick::Depth(view, *under) + land_line::k_LandDistanceAllowance;
		land = under;
	}

	// Gripping the land, the interface keeps what it picked and follows only the land
	_locked = frame.locked;
	_seconds = frame.seconds;
	if (frame.locked)
	{
		_pick = picking::Locked(_pick, land, landDistance);
		return;
	}

	const auto previous = _pick;
	_previous = previous;
	_pick = {};
	_pick.land = land;
	_pick.landDistance = landDistance;
	if (!Locator::rendereringSystem::has_value() || !Locator::resources::has_value())
	{
		_pick.point = _pick.land;
		_pick.distance = landDistance;
		picking::CarryHover(previous, _pick, frame.seconds);
		return;
	}

	// The objects drawn this frame, in the order they are drawn: a hand, what a hand holds, a see-through copy and a
	// building not begun are not there for the cursor
	const auto& registry = Locator::entitiesRegistry::value();
	auto& meshes = Locator::resources::value().GetMeshes();
	_candidates.clear();
	_candidateEntities.clear();
	_candidateModels.clear();
	_candidateMeshes.clear();
	// The miracle held in the hand is one of the things the hand holds
	const auto heldSeed =
	    Locator::magicSystem::has_value() ? Locator::magicSystem::value().GetHeldSeed() : std::optional<entt::entity> {};
	// Models that are never drawn but take the cursor, each tested just before the drawn thing it goes with
	const auto& drawnObjects = Locator::rendereringSystem::value().GetContext().drawnObjects;
	_drawnEntities.clear();
	std::ranges::transform(drawnObjects, std::back_inserter(_drawnEntities), &RenderContext::DrawnObject::entity);
	_undrawnShapes.clear();
	registry.Each<const UndrawnPickModel>([this](const entt::entity entity, const UndrawnPickModel& shape) {
		if (shape.takesCursor)
		{
			_undrawnShapes.push_back({.entity = entity, .drawnWith = shape.drawnWith});
		}
	});
	ecs::undrawn_picks::TestOrder(_drawnEntities, _undrawnShapes, _testOrder);
	for (const auto& turn : _testOrder)
	{
		if (turn.undrawn.has_value())
		{
			const auto entity = *turn.undrawn;
			const auto& shape = registry.Get<const UndrawnPickModel>(entity);
			const auto* transform = registry.TryGet<const Transform>(entity);
			if (transform == nullptr || !meshes.Contains(shape.mesh))
			{
				continue;
			}
			// Placed, turned, then scaled, as a drawn model is
			const auto model = glm::translate(glm::mat4(1.0f), transform->position) * glm::mat4(transform->rotation) *
			                   glm::scale(glm::mat4(1.0f), transform->scale);
			const auto box = meshes.Handle(shape.mesh)->GetBoundingBox();
			const auto halfExtents = box.Size() * 0.5f;
			_candidates.push_back({
			    .centre = glm::vec3(model * glm::vec4(box.Center(), 1.0f)),
			    .radius = x87::LengthZyx(halfExtents) * transform->scale.x,
			    .origin = transform->position,
			    .halfExtents = glm::vec2(halfExtents.x, halfExtents.z),
			});
			_candidateEntities.push_back(entity);
			_candidateModels.push_back(model);
			_candidateMeshes.push_back(shape.mesh);
			continue;
		}
		const auto& drawnObject = drawnObjects[turn.drawnIndex];
		const auto entity = drawnObject.entity;
		const auto& model = drawnObject.model;
		if (!registry.Valid(entity))
		{
			continue;
		}
		// A gate stone on a plinth is found as the plinth, by the model of the stone
		const auto* meshComponent = registry.TryGet<const Mesh>(entity);
		const auto meshId = drawnObject.mesh.has_value()
		                        ? drawnObject.mesh
		                        : (meshComponent != nullptr ? std::optional(meshComponent->id) : std::nullopt);
		if (!meshId.has_value() || !meshes.Contains(*meshId))
		{
			continue;
		}
		const auto mesh = meshes.Handle(*meshId);
		const auto* transform = registry.TryGet<const Transform>(entity);
		const float scale = transform != nullptr ? transform->scale.x : 1.0f;
		const auto box = mesh->GetBoundingBox();
		const auto halfExtents = box.Size() * 0.5f;
		const screen_pick::Candidate candidate {
		    .centre = glm::vec3(model * glm::vec4(box.Center(), 1.0f)),
		    .radius = x87::LengthZyx(halfExtents) * scale,
		    .origin = glm::vec3(model[3]),
		    .halfExtents = glm::vec2(halfExtents.x, halfExtents.z),
		};
		// The pick skips a model when the cursor is not over its sphere. Thus a thing with no ball of its own and with the
		// cursor off its sphere is not a candidate, and the tests of its components below are not necessary.
		if (!registry.AnyOf<SpellDispenser, ScriptHighlight, IconSeed, RewardSeed>(entity) &&
		    !screen_pick::CursorOverSphere(view, candidate.centre, candidate.radius, candidate.origin))
		{
			continue;
		}
		if (registry.AnyOf<Hand, SeeThrough, ScaffoldGhost>(entity) || heldSeed == entity ||
		    !ecs::pick_shapes::HeldThingTakesCursor(registry.AllOf<InHand>(entity), registry.AllOf<HeldByCreature>(entity)))
		{
			continue;
		}
		// So are the lanterns at a temple's entrance, by its creature's pen, the lanterns on the Norse gate and the
		// explorers' boat film: the cursor meets what is behind them
		if (registry.AnyOf<TempleLantern, GateLantern, BoatFilmPart>(entity))
		{
			continue;
		}
		// A building or a miracle dispenser with none of it built shows nothing, and the cursor does not pick it
		if (const auto* progress = registry.TryGet<const BuildProgress>(entity);
		    progress != nullptr && registry.AnyOf<Abode, SpellDispenser>(entity) && progress->built == 0.0f)
		{
			continue;
		}
		// The hand can do nothing with a villager on its way to die, so the cursor does not pick it
		if (ecs::IsDyingVillager(registry, entity))
		{
			continue;
		}
		// A miracle dispenser is also picked by a wide ball round the bubble it floats, which takes the dispenser itself.
		// It is tested before the building, so it wins a tie
		if (registry.AllOf<SpellDispenser>(entity) && transform != nullptr)
		{
			AddBall(entity, model, *meshId, halfExtents,
			        ecs::pick_shapes::DispenserBall(transform->position, halfExtents, scale));
		}
		_candidates.push_back(candidate);
		_candidateEntities.push_back(entity);
		_candidateModels.push_back(model);
		_candidateMeshes.push_back(*meshId);
		// A script's scroll is also picked by a ball a little larger than its model, about the model's middle
		if (const auto* highlight = registry.TryGet<const ScriptHighlight>(entity);
		    highlight != nullptr && ecs::script_highlights::PickedByBall(highlight->kind))
		{
			AddBall(entity, model, *meshId, halfExtents,
			        {.centre = highlight->centre, .radius = highlight->radius + ecs::script_highlights::k_PickBallMargin});
		}
		// A miracle icon is also picked by a ball round the miracle's picture it holds up
		if (const auto* shown = registry.TryGet<const IconSeed>(entity); shown != nullptr && shown->seed != SpellSeedType::None)
		{
			const auto owner = ecs::world_objects::IconPlayer(registry, entity);
			AddBall(entity, model, *meshId, halfExtents,
			        ecs::pick_shapes::PictureBall(shown->middle, ecs::pick_shapes::k_IconPictureSize,
			                                      SeedModelMiddle(shown->seed, AlignmentOf(owner))));
		}
		// An opened chest is also picked by a ball round its town's new miracle that spins above it
		if (const auto* shown = registry.TryGet<const RewardSeed>(entity);
		    shown != nullptr && shown->seed != SpellSeedType::None)
		{
			const auto* chest = registry.TryGet<const Reward>(entity);
			const auto owner = chest != nullptr ? chest->player.value_or(PlayerNames::NEUTRAL) : PlayerNames::NEUTRAL;
			AddBall(entity, model, *meshId, halfExtents,
			        ecs::pick_shapes::PictureBall(shown->middle, ecs::reward::k_TownSeedSize,
			                                      SeedModelMiddle(shown->seed, AlignmentOf(owner))));
		}
	}
	AddBubbles(view.camera);
	AddFireBalls();
	AddVortices();
	AddTeleportStones();
	AddLeashPosts();

	// How far along the view an object's first triangle under the cursor is
	const auto distanceOf = [&](size_t i) -> std::optional<float> {
		const auto entity = _candidateEntities[i];
		const auto& model = _candidateModels[i];
		// People are picked by their bounding sphere alone: anywhere in its circle on the screen, at the sphere's
		// distance rather than their body's
		if (registry.AllOf<Villager>(entity))
		{
			const auto* transform = registry.TryGet<const Transform>(entity);
			const float scale = transform != nullptr ? transform->scale.x : 1.0f;
			const float halfHeight = meshes.Handle(_candidateMeshes[i])->GetBoundingBox().Size().y * 0.5f;
			return screen_pick::SphereDistance(view, _candidates[i].origin, halfHeight * scale, _candidates[i].radius);
		}
		// A broken building is picked by its broken model's triangles, along the cursor's line
		if (const auto* broken = registry.TryGet<const BuildingDamage>(entity); broken != nullptr && broken->drawMesh != 0)
		{
			const auto along = BrokenAlong(broken->mesh, view.camera, frame.nearPoint - view.camera);
			return along.has_value() ? std::optional<float>(*along * view.near) : std::nullopt;
		}
		const auto mesh = meshes.Handle(_candidateMeshes[i]);
		// A tree of a forest is picked through its leaves' holes
		const auto* info = world_objects::InfoOf(entity);
		const bool throughHoles = info != nullptr && info->type == ObjectType::ForestTree;
		// The test of the triangles gives the same answer while the view, the model and its corners do not change
		auto& key = _distanceMemo.KeyScratch();
		key.clear();
		ecs::placed_memo::Append(key, view);
		ecs::placed_memo::Append(key, _candidateMeshes[i]);
		ecs::placed_memo::Append(key, throughHoles);
		const auto stampOf = [&](size_t s) {
			return ecs::posed_model::Place(_placedMemo, registry, entity, *mesh, s, model, k_PickedLand).stamp;
		};
		const auto testTriangles = [&](std::vector<std::pair<size_t, uint64_t>>& used) {
			std::optional<float> found;
			for (size_t s = 0; s < mesh->GetSubMeshes().size() && !found.has_value(); ++s)
			{
				const auto& subMesh = *mesh->GetSubMeshes()[s];
				if (!ecs::posed_model::IsDrawn(subMesh))
				{
					continue;
				}
				const auto placed = ecs::posed_model::Place(_placedMemo, registry, entity, *mesh, s, model, k_PickedLand);
				used.emplace_back(s, placed.stamp);
				const auto& geometry = subMesh.GetBodyGeometry();
				_corners.clear();
				for (size_t c = 0; c < placed.corners.size(); ++c)
				{
					_corners.push_back(screen_pick::ToClip(view, placed.corners[c],
					                                       c < geometry.uvs.size() ? geometry.uvs[c] : glm::vec2(0.0f)));
				}
				const auto& indices = geometry.indices;
				for (const auto& primitive : subMesh.GetPrimitives())
				{
					if (primitive.indicesOffset + primitive.indicesCount > indices.size())
					{
						continue;
					}
					found = screen_pick::FirstHit(
					    view,
					    {.corners = _corners,
					     .indices = std::span(indices).subspan(primitive.indicesOffset, primitive.indicesCount),
					     .twoSided = primitive.twoSided,
					     .mask = throughHoles ? mesh->GetSkinMask(primitive.skinID) : nullptr},
					    _scratch);
					if (found.has_value())
					{
						break;
					}
				}
			}
			return found;
		};
		const auto distance = _distanceMemo.Get(entity, key, stampOf, testTriangles);
		if (!distance.has_value())
		{
			return std::nullopt;
		}
		// A temple that is only partly built takes the hit only on its built part. Other buildings take it on their whole
		// model.
		if (const auto* progress = registry.TryGet<const BuildProgress>(entity); progress != nullptr)
		{
			const auto* transform = registry.TryGet<const Transform>(entity);
			const float scale = transform != nullptr ? transform->scale.x : 1.0f;
			const auto hit = view.camera + (frame.nearPoint - view.camera) * (*distance / view.near);
			const float halfHeight = mesh->GetBoundingBox().Size().y * 0.5f;
			if (!ecs::pick_shapes::HitsBuiltPart(registry.AllOf<Temple>(entity), progress->built, hit.y,
			                                     _candidates[i].origin.y, halfHeight, scale))
			{
				return std::nullopt;
			}
		}
		return distance;
	};
	auto picked = screen_pick::PickAmong(view, _candidates, distanceOf);

	// The land wins over the object when it is as near or nearer and its point is off the object's footprint
	if (picked.has_value() && _pick.land.has_value())
	{
		const auto landPoint = map_coords::ToMetres(map_coords::FromMetres({_pick.land->x, _pick.land->z}));
		const auto& candidate = _candidates[picked->index];
		if (screen_pick::LandHidesObject(landDistance, picked->distance, landPoint, {candidate.origin.x, candidate.origin.z},
		                                 candidate.halfExtents))
		{
			picked.reset();
		}
	}
	if (picked.has_value())
	{
		const auto entity = _candidateEntities[picked->index];
		_pick.object = entity;
		const auto* transform = registry.TryGet<const Transform>(entity);
		_pick.point = transform != nullptr ? transform->position : _candidates[picked->index].origin;
		_pick.distance = picked->distance;
	}
	else
	{
		_pick.point = _pick.land;
		_pick.distance = landDistance;
	}
	picking::CarryHover(previous, _pick, frame.seconds);
}

void PickingSystem::ResolveScreenShapes(const ScreenShapes& shapes)
{
	if (_locked)
	{
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const bool creature = _pick.object.has_value() && registry.Valid(*_pick.object) && registry.AllOf<Creature>(*_pick.object);
	const auto object = _pick.object;
	picking::WeighScreenShapes(_pick, shapes, creature);
	if (_pick.object != object)
	{
		picking::CarryHover(_previous, _pick, _seconds);
	}
}

void PickingSystem::FindBehindHand(glm::vec3 camera, std::optional<glm::vec3> handMiddle)
{
	_behindHand = handMiddle.has_value() ? LandOrSeaAlong(camera, *handMiddle, camera) : std::nullopt;
}

void PickingSystem::AddBall(entt::entity entity, const glm::mat4& model, entt::id_type mesh, glm::vec3 halfExtents,
                            const ecs::pick_shapes::Ball& ball)
{
	// Weighed against the land as the thing's own model is: by the model's footprint about its place
	_candidates.push_back({
	    .centre = ball.centre,
	    .radius = ball.radius,
	    .origin = glm::vec3(model[3]),
	    .halfExtents = glm::vec2(halfExtents.x, halfExtents.z),
	    .ball = true,
	});
	_candidateEntities.push_back(entity);
	_candidateModels.push_back(model);
	_candidateMeshes.push_back(mesh);
}

void PickingSystem::AddBubbles(glm::vec3 camera)
{
	// One-shot bubbles are drawn by the miracles' own pass, so they aren't among the drawn models: each is picked by its
	// model moved towards the camera by its width, and by a ball about its middle
	const auto& registry = Locator::entitiesRegistry::value();
	auto& meshes = Locator::resources::value().GetMeshes();
	const auto bubbleMesh = OneOffSpellSeed::k_MeshId.value();
	if (!meshes.Contains(bubbleMesh))
	{
		return;
	}
	const auto box = meshes.Handle(bubbleMesh)->GetBoundingBox();
	const auto halfExtents = box.Size() * 0.5f;
	// The draw of a globe picks it, so a globe that the land's draw list does not draw is not picked
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	registry.Each<const OneOffSpellSeed, const Transform>(
	    [&](entt::entity entity, const OneOffSpellSeed& globe, const Transform& transform) {
		    if (registry.AllOf<SeeThrough>(entity) || (drawList != nullptr && !drawList->Drawn(registry, entity)))
		    {
			    return;
		    }
		    const bool inGodsHand = registry.AllOf<InHand>(entity);
		    if (!ecs::pick_shapes::HeldThingTakesCursor(inGodsHand, registry.AllOf<HeldByCreature>(entity)))
		    {
			    return;
		    }
		    const float scale = transform.scale.x;
		    // The globe as the frame drew it, turned to face the camera
		    auto model = globe.drawnModel.value_or(glm::mat4(1.0f));
		    if (!globe.drawnModel.has_value())
		    {
			    model = glm::mat4(transform.rotation * glm::mat3(glm::scale(glm::mat4(1.0f), transform.scale)));
			    model[3] = glm::vec4(transform.position, 1.0f);
		    }
		    const auto middle = glm::vec3(model * glm::vec4(box.Center(), 1.0f));
		    auto pushed = model;
		    pushed[3] += glm::vec4(ecs::pick_shapes::BubblePickOffset(middle, camera, halfExtents, scale), 0.0f);
		    _candidates.push_back({
		        .centre = glm::vec3(pushed * glm::vec4(box.Center(), 1.0f)),
		        .radius = x87::LengthZyx(halfExtents) * scale,
		        .origin = glm::vec3(model[3]),
		        .halfExtents = glm::vec2(halfExtents.x, halfExtents.z),
		    });
		    _candidateEntities.push_back(entity);
		    _candidateModels.push_back(pushed);
		    _candidateMeshes.push_back(bubbleMesh);
		    // Nobody owns a globe: no alignment chooses its flock's picture
		    AddBall(entity, model, bubbleMesh, halfExtents,
		            ecs::pick_shapes::BubbleBall(middle, scale, SeedModelMiddle(globe.seedType, 0.0f)));
	    });
}

void PickingSystem::AddFireBalls()
{
	// A fireball is picked by a ball of its size where its particle was last placed, while it shows bright enough to take
	// hold of. It has no model, so the land as near as it wins.
	const auto& registry = Locator::entitiesRegistry::value();
	registry.Each<const MagicFireBall>([this](entt::entity entity, const MagicFireBall& fireBall) {
		if (!fireBall.handTarget.has_value())
		{
			return;
		}
		_candidates.push_back({
		    .centre = *fireBall.handTarget,
		    .radius = fireBall.radius,
		    .origin = *fireBall.handTarget,
		    .ball = true,
		});
		_candidateEntities.push_back(entity);
		_candidateModels.emplace_back(1.0f);
		_candidateMeshes.push_back(0);
	});
}

void PickingSystem::AddVortices()
{
	// A vortex between the lands is picked by a ball at its middle, most of its cylinder's width; it is weighed against
	// the land by the cylinder's footprint
	const auto& registry = Locator::entitiesRegistry::value();
	const auto cylinder = resources::HashIdentifier(MeshId::SpellVortexCylinder);
	const auto halfExtents = HalfExtentsOf(cylinder);
	registry.Each<const Vortex>([&](entt::entity entity, const Vortex& vortex) {
		AddBall(entity, glm::translate(glm::mat4(1.0f), vortex.centre), cylinder, halfExtents,
		        ecs::pick_shapes::VortexBall(vortex.centre, halfExtents));
	});
}

void PickingSystem::AddTeleportStones()
{
	// A teleport stone is picked by a wide ball about it while its miracle is still held in the hand; it is weighed
	// against the land by the footprint of the model its kind is made with
	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto model = resources::HashIdentifier(
	    Locator::infoConstants::value().mobileStatic.at(static_cast<size_t>(MobileStaticInfo::Teleport)).meshId);
	const auto halfExtents = HalfExtentsOf(model);
	registry.Each<const TeleportStone, const Transform>(
	    [&](entt::entity entity, const TeleportStone& stone, const Transform& transform) {
		    const auto* spell = registry.Valid(stone.spell) ? registry.TryGet<const Spell>(stone.spell) : nullptr;
		    const auto* seed =
		        spell != nullptr && registry.Valid(spell->seed) ? registry.TryGet<const SpellSeed>(spell->seed) : nullptr;
		    if (seed == nullptr || seed->spell != stone.spell)
		    {
			    return;
		    }
		    AddBall(entity, glm::translate(glm::mat4(1.0f), transform.position), model, halfExtents,
		            ecs::pick_shapes::TeleportBall(transform.position));
	    });
}

void PickingSystem::AddLeashPosts()
{
	// A leash hanging at a temple is picked by a ball where it hangs, while it is shown, even when the picked one is
	// carried in the hand; it is weighed against the land by its collar's footprint where it is drawn
	const auto& registry = Locator::entitiesRegistry::value();
	const auto collar = LeashPost::k_MeshId;
	const auto halfExtents = HalfExtentsOf(collar);
	registry.Each<const LeashPost, const Transform>(
	    [&](entt::entity entity, const LeashPost& post, const Transform& transform) {
		    if (!post.hung || transform.scale.x == 0.0f)
		    {
			    return;
		    }
		    AddBall(entity, glm::translate(glm::mat4(1.0f), transform.position), collar, halfExtents,
		            ecs::pick_shapes::LeashPostBall(post.point));
	    });
}

void PickingSystem::RetargetObject(std::optional<entt::entity> object, float distance)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* transform = object.has_value() && registry.Valid(*object) ? registry.TryGet<const Transform>(*object) : nullptr;
	if (transform == nullptr)
	{
		_pick.object.reset();
		_pick.point = _pick.land;
		_pick.distance = std::numeric_limits<float>::max();
		return;
	}
	_pick.object = object;
	_pick.point = transform->position;
	_pick.distance = distance;
}

std::optional<screen_pick::MeshHit> PickingSystem::FeelModel(entt::entity object, glm::vec3 origin, glm::vec3 direction) const
{
	if (!Locator::rendereringSystem::has_value() || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		return std::nullopt;
	}
	auto& meshes = Locator::resources::value().GetMeshes();
	// The model as it was drawn this frame; a one-shot bubble, drawn by the miracles' own pass, where it is drawn (not
	// moved towards the camera as for the pick)
	std::optional<std::pair<entt::id_type, glm::mat4>> felt;
	if (const auto* meshComponent = registry.TryGet<const Mesh>(object); meshComponent != nullptr)
	{
		const auto& drawn = Locator::rendereringSystem::value().GetContext().drawnObjects;
		// The model of the thing itself, not of a gate stone that stands for its plinth
		if (const auto found = std::ranges::find_if(
		        drawn, [object](const auto& thing) { return thing.entity == object && !thing.mesh.has_value(); });
		    found != drawn.end())
		{
			felt = std::pair {meshComponent->id, found->model};
		}
	}
	else if (const auto* transform = registry.TryGet<const Transform>(object);
	         transform != nullptr && registry.AllOf<OneOffSpellSeed>(object))
	{
		// The globe as the frame drew it, turned to face the camera
		const auto& drawnModel = registry.Get<const OneOffSpellSeed>(object).drawnModel;
		auto model = drawnModel.value_or(glm::mat4(1.0f));
		if (!drawnModel.has_value())
		{
			model = glm::mat4(transform->rotation * glm::mat3(glm::scale(glm::mat4(1.0f), transform->scale)));
			model[3] = glm::vec4(transform->position, 1.0f);
		}
		felt = std::pair {OneOffSpellSeed::k_MeshId.value(), model};
	}
	if (!felt.has_value() || !meshes.Contains(felt->first))
	{
		return std::nullopt;
	}
	const auto mesh = meshes.Handle(felt->first);
	// The line test gives the same answer while the line, the model and its corners do not change
	auto& key = _feelMemo.KeyScratch();
	key.clear();
	ecs::placed_memo::Append(key, origin);
	ecs::placed_memo::Append(key, direction);
	ecs::placed_memo::Append(key, felt->first);
	const auto stampOf = [&](size_t s) {
		return ecs::posed_model::Place(_feelPlacedMemo, registry, object, *mesh, s, felt->second, k_FeltLand).stamp;
	};
	const auto testLine = [&](std::vector<std::pair<size_t, uint64_t>>& used) {
		std::optional<screen_pick::MeshHit> nearest;
		for (size_t s = 0; s < mesh->GetSubMeshes().size(); ++s)
		{
			// The submeshes of the nearest level of detail
			if ((mesh->GetSubMeshes()[s]->GetFlags().lodMask & 1) == 0)
			{
				continue;
			}
			const auto placed = ecs::posed_model::Place(_feelPlacedMemo, registry, object, *mesh, s, felt->second, k_FeltLand);
			used.emplace_back(s, placed.stamp);
			const auto hit = screen_pick::NearestIntersection(
			    placed.corners, mesh->GetSubMeshes()[s]->GetBodyGeometry().indices, origin, direction, false);
			if (hit.has_value() && (!nearest.has_value() || hit->distance < nearest->distance))
			{
				nearest = hit;
			}
		}
		return nearest;
	};
	return _feelMemo.Get(object, key, stampOf, testLine);
}
