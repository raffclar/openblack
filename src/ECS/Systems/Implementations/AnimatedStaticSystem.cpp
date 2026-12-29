/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "AnimatedStaticSystem.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include <LNDFile.h>
#include <glm/geometric.hpp>

#include "3D/L3DAnim.h"
#include "3D/L3DMesh.h"
#include "3D/LandBlock.h"
#include "3D/LandIslandInterface.h"
#include "3D/PackNumbers.h"
#include "Animals/AnimalAnimation.h"
#include "Camera/Camera.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "Graphics/MeshDetail.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// Half the height of a model, as its box over every part in its resting pose gives it
std::optional<float> HalfHeightOf(MeshId mesh)
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto id = resources::HashIdentifier(mesh);
	if (!meshes.Contains(id))
	{
		return std::nullopt;
	}
	return meshes.Handle(id)->GetBoundingBox().Size().y * 0.5f;
}

/// The model's bones posed at a place in a clip, each bone placed by its parent; none when the clip doesn't fit it
void Pose(const L3DAnim& clip, const animals::ClipTiming& timing, const graphics::L3DMesh& model, uint32_t place,
          std::vector<glm::mat4>& bones)
{
	const auto& frames = clip.GetFrames();
	const auto& parents = model.GetBoneParents();
	const auto span = animals::SpanAt(timing, place);
	if (!model.IsBoned() || frames.empty() || span.from >= frames.size() || span.to >= frames.size() ||
	    frames[span.from].bones.size() != parents.size() || frames[span.to].bones.size() != parents.size())
	{
		bones.clear();
		return;
	}
	bones.resize(parents.size());
	const auto& from = frames[span.from].bones;
	const auto& to = frames[span.to].bones;
	for (size_t i = 0; i < bones.size(); ++i)
	{
		bones[i] = from[i] + ((to[i] - from[i]) * span.t);
		if (parents[i] != std::numeric_limits<uint32_t>::max())
		{
			bones[i] = bones[parents[i]] * bones[i];
		}
	}
}

/// The edition's numbers of the packs, which the models and the clips of the ballista are read through
const pack_numbers::PackNumbers& Numbers()
{
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	return pack_numbers::PackNumbersOf(edition);
}

/// A part of a ballista in the drawn registry. Only the arm has a pose.
entt::entity MakeBallistaPart(ecs::DrawnRegistry& drawn, entt::entity ballista, BallistaPart::Role role)
{
	const bool isArm = role == BallistaPart::Role::Arm;
	const auto model = pack_numbers::GameModel(Numbers(), isArm ? animated_static::k_BallistaArmPackModel
	                                                            : animated_static::k_BallistaPivotPackModel);
	const auto part = drawn.Create();
	drawn.Assign<BallistaPart>(part, ballista, role, glm::vec3(0.0f));
	drawn.Assign<Mesh>(part, resources::HashIdentifier(static_cast<MeshId>(model)), static_cast<int8_t>(0),
	                   static_cast<int8_t>(0));
	drawn.Assign<Transform>(part, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	if (isArm)
	{
		drawn.Assign<AnimatedStaticPose>(part);
	}
	return part;
}

/// In Creature Isle, the ballista draws its tower as its own model, and its pivot and its arm as two more models up the
/// tower. Only the arm plays a clip: the shoot clip, or the pull-back clip after a script closes the ballista. The clip
/// plays on to its resting place whatever the open state. The pivot and the arm take the land's light of the pivot.
/// Gives whether a part moved.
bool UpdateBallista(ecs::DrawnRegistry& drawn, entt::entity ballista, const Transform& transform, const AimedArm& aim,
                    AnimatedStaticPose& pose, bool drawnNow, uint32_t elapsed)
{
	bool changed = false;
	// A part that went with the drawn registry is made again. An old number of the arm can be the number of the new pivot,
	// so the role must be correct too.
	const auto findOrMake = [&drawn, &changed, ballista](entt::entity& part, BallistaPart::Role role) {
		const auto* of = drawn.Valid(part) ? drawn.TryGet<const BallistaPart>(part) : nullptr;
		if (of == nullptr || of->ballista != ballista || of->role != role)
		{
			part = MakeBallistaPart(drawn, ballista, role);
			changed = true;
		}
	};
	findOrMake(pose.pivot, BallistaPart::Role::Pivot);
	findOrMake(pose.arm, BallistaPart::Role::Arm);
	const auto places = animated_static::BallistaPlacesOf(transform.position, transform.rotation);
	const auto axes = animated_static::BallistaAxesOf(transform.rotation, aim.yaw, aim.pitch);
	const auto place = [&drawn, &transform, &changed, &places](entt::entity part, const glm::vec3& at,
	                                                           const glm::mat3& rotation) {
		auto& placed = drawn.Get<Transform>(part);
		if (placed.position != at || placed.rotation != rotation || placed.scale != transform.scale)
		{
			placed = {.position = at, .rotation = rotation, .scale = transform.scale};
			changed = true;
		}
		drawn.Get<BallistaPart>(part).lightFrom = places.pivot;
	};
	place(pose.pivot, places.pivot, axes.pivot);
	place(pose.arm, places.arm, axes.arm);

	const auto clipNumber = pack_numbers::GameAnimation(
	    Numbers(), pose.armPullsBack ? animated_static::k_BallistaPullBackPackClip : animated_static::k_BallistaShootPackClip);
	const auto& animations = Locator::resources::value().GetAnimations();
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto clipId = resources::HashIdentifier(static_cast<uint32_t>(clipNumber));
	auto& armPose = drawn.Get<AnimatedStaticPose>(pose.arm);
	const auto armMesh = drawn.Get<const Mesh>(pose.arm).id;
	if (clipNumber < 0 || !animations.Contains(clipId) || !meshes.Contains(armMesh))
	{
		armPose.bones.clear();
		return changed;
	}
	const auto clip = animations.Handle(clipId);
	const auto rest = animated_static::OpenRestingPlace(clip->GetPlayTime(), clip->GetFrames().size());
	const auto clipPlace = drawnNow ? animated_static::StepBallistaClip(pose.place, elapsed, rest) : pose.place;
	const bool moved = clipPlace != pose.place || armPose.bones.empty();
	pose.place = clipPlace;
	pose.restingPlace = rest;
	armPose.place = clipPlace;
	armPose.restingPlace = rest;
	if (moved)
	{
		const animals::ClipTiming timing {.playTime = clip->GetPlayTime(),
		                                  .frameCount = clip->GetFrames().size(),
		                                  .looping = clip->IsLooping(),
		                                  .playedByTime = true,
		                                  .stride = clip->GetStride()};
		Pose(*clip, timing, *meshes.Handle(armMesh), clipPlace, armPose.bones);
		changed = true;
	}
	return changed;
}

/// The clip that a type of animated static plays. In Creature Isle, a type can be a row after the rows of the info
/// struct, for example the ballista. Nothing when the table has no such row.
std::optional<AnimId> DefaultAnimationOf(std::span<const GAnimatedStaticInfo> rows, const info::InfoExtras* extras, size_t type)
{
	if (type < rows.size())
	{
		return rows[type].defaultAnim;
	}
	if (extras == nullptr)
	{
		return std::nullopt;
	}
	const auto row = extras->ExtraRow<GAnimatedStaticInfo>(info::Table::AnimatedStatic, type - rows.size());
	return row.has_value() ? std::optional(row->defaultAnim) : std::nullopt;
}
} // namespace

bool AnimatedStaticSystem::SetOpenState(entt::entity object, int32_t openState)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* still = registry.Valid(object) ? registry.TryGet<AnimatedStatic>(object) : nullptr;
	if (still == nullptr)
	{
		return false;
	}
	// In Creature Isle, a new state of the ballista starts the clip of its arm again. Each state picks the clip.
	if (auto* pose = registry.TryGet<AnimatedStaticPose>(object);
	    pose != nullptr && animated_static::IsBallista(static_cast<size_t>(still->type)))
	{
		if (still->openState != openState)
		{
			pose->place = 0;
		}
		pose->armPullsBack = animated_static::BallistaArmPackClip(openState) == animated_static::k_BallistaPullBackPackClip;
	}
	still->openState = openState;
	return true;
}

std::optional<uint32_t> AnimatedStaticSystem::GateStoneValue(entt::entity object) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* still = registry.Valid(object) ? registry.TryGet<const AnimatedStatic>(object) : nullptr;
	if (still == nullptr)
	{
		return std::nullopt;
	}
	return animated_static::GateStoneValue(still->gateStones);
}

bool AnimatedStaticSystem::TakesGateStone(entt::entity plinth, entt::entity stone) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(plinth) || !registry.Valid(stone) || !Locator::infoConstants::has_value())
	{
		return false;
	}
	const auto* still = registry.TryGet<const AnimatedStatic>(plinth);
	const auto* mobile = registry.TryGet<const MobileStatic>(stone);
	if (still == nullptr || mobile == nullptr || still->type != AnimatedStaticInfo::GateStonePlinth)
	{
		return false;
	}
	const auto* row = GMobileStaticInfo::FindRow(mobile->type);
	return row != nullptr && animated_static::IsGateStoneKind(row->mobileType);
}

bool AnimatedStaticSystem::LayGateStone(entt::entity plinth, entt::entity stone)
{
	if (!TakesGateStone(plinth, stone))
	{
		return false;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& still = registry.Get<AnimatedStatic>(plinth);
	// TakesGateStone found the row of the stone
	const auto* row = GMobileStaticInfo::FindRow(registry.Get<const MobileStatic>(stone).type);
	// A full plinth still takes the stone, which is then lost
	[[maybe_unused]] const bool laid = animated_static::AddGateStone(still.gateStones, row->meshId);
	return true;
}

std::optional<std::vector<animated_static::RouteCircle>> AnimatedStaticSystem::RouteCircles(entt::entity gate) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(gate) || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto* still = registry.TryGet<const AnimatedStatic>(gate);
	const auto* pose = registry.TryGet<const AnimatedStaticPose>(gate);
	const auto* transform = registry.TryGet<const Transform>(gate);
	const auto* mesh = registry.TryGet<const Mesh>(gate);
	if (still == nullptr || pose == nullptr || transform == nullptr || mesh == nullptr ||
	    still->type != AnimatedStaticInfo::NorseGate)
	{
		return std::nullopt;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const float halfWidth = meshes.Contains(mesh->id) ? meshes.Handle(mesh->id)->GetBoundingBox().Size().x * 0.5f : 0.0f;
	// Its own across direction on the land, sized as it is
	const auto across = transform->rotation * glm::vec3(transform->scale.x, 0.0f, 0.0f);
	const bool openAndStill = still->openState == animated_static::k_Open &&
	                          !animated_static::IsMoving(still->openState, pose->place, pose->restingPlace);
	return animated_static::GateRouteCircles(glm::vec2(transform->position.x, transform->position.z),
	                                         glm::vec2(across.x, across.z), halfWidth, transform->scale.x, openAndStill);
}

void AnimatedStaticSystem::Update(std::chrono::milliseconds frameGameTime)
{
	if (!Locator::resources::has_value() || !Locator::infoConstants::has_value() || !Locator::drawnRegistry::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	// The stones on the plinths are things of the drawn registry: only the frames make, place and remove them
	auto& drawn = Locator::drawnRegistry::value();
	const auto elapsed = static_cast<uint32_t>(frameGameTime.count());

	const auto& animations = Locator::resources::value().GetAnimations();
	auto& meshes = Locator::resources::value().GetMeshes();
	const auto& infos = Locator::infoConstants::value().animatedStatic;
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;

	// The stones of a plinth that is gone go with it
	std::vector<entt::entity> orphans;
	drawn.Each<const PlinthStone>([&registry, &orphans](entt::entity entity, const PlinthStone& stone) {
		if (!registry.Valid(stone.plinth) || !registry.AllOf<AnimatedStaticPose>(stone.plinth))
		{
			orphans.push_back(entity);
		}
	});
	// The pivot and the arm of a ballista that is gone go with it
	drawn.Each<const BallistaPart>([&registry, &orphans](entt::entity entity, const BallistaPart& part) {
		const auto* pose = registry.Valid(part.ballista) ? registry.TryGet<const AnimatedStaticPose>(part.ballista) : nullptr;
		if (pose == nullptr || (pose->pivot != entity && pose->arm != entity))
		{
			orphans.push_back(entity);
		}
	});
	for (const auto orphan : orphans)
	{
		drawn.Destroy(orphan);
	}

	// It plays on only on the frames the land's draw list draws it
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	const auto* view = drawList != nullptr && drawList->GetView().has_value() ? &*drawList->GetView() : nullptr;
	const auto frame = view != nullptr ? drawList->GetFrame() : object_draw_list::Frame {.rebuilt = true, .drawAll = true};

	struct StoneUpdate
	{
		entt::entity plinth;
		std::vector<animated_static::StoneDraw> draws;
	};
	std::vector<StoneUpdate> plinths;
	bool changed = !orphans.empty();

	registry.Each<const AnimatedStatic, const Mesh, const Transform, AnimatedStaticPose>(
	    [&](entt::entity entity, const AnimatedStatic& still, const Mesh& mesh, const Transform& transform,
	        AnimatedStaticPose& pose) {
		    const auto type = static_cast<size_t>(still.type);
		    const auto defaultAnim = DefaultAnimationOf(infos, extras, type);
		    if (!defaultAnim.has_value())
		    {
			    return;
		    }
		    if (frame.rebuilt)
		    {
			    pose.inDrawList = view == nullptr || drawList->Listed(entity);
		    }
		    const bool drawnNow = object_draw_list::Drawn(frame, pose.inDrawList, pose.onScreen);
		    if (frame.drawAll && pose.inDrawList)
		    {
			    pose.onScreen = view == nullptr || OnScreen(*view, transform, mesh);
		    }
		    if (animated_static::IsBallista(type))
		    {
			    // A ballista with no aim kept points its pivot and its arm the way of its tower
			    const auto* aim = registry.TryGet<const AimedArm>(entity);
			    changed |=
			        UpdateBallista(drawn, entity, transform, aim != nullptr ? *aim : AimedArm {}, pose, drawnNow, elapsed);
			    return;
		    }
		    const auto clipId = resources::HashIdentifier(static_cast<uint32_t>(*defaultAnim));
		    if (static_cast<int>(*defaultAnim) < 0 || !animations.Contains(clipId))
		    {
			    pose.bones.clear();
			    return;
		    }
		    const auto clip = animations.Handle(clipId);
		    const auto rest = animated_static::OpenRestingPlace(clip->GetPlayTime(), clip->GetFrames().size());
		    const auto place = drawnNow ? animated_static::StepClip(still.openState, pose.place, elapsed, rest) : pose.place;
		    const bool moved = place != pose.place || pose.bones.empty();
		    pose.place = place;
		    pose.restingPlace = rest;
		    if (moved && meshes.Contains(mesh.id))
		    {
			    const animals::ClipTiming timing {.playTime = clip->GetPlayTime(),
			                                      .frameCount = clip->GetFrames().size(),
			                                      .looping = clip->IsLooping(),
			                                      .playedByTime = true,
			                                      .stride = clip->GetStride()};
			    Pose(*clip, timing, *meshes.Handle(mesh.id), pose.place, pose.bones);
			    changed = true;
		    }

		    if (still.type != AnimatedStaticInfo::GateStonePlinth)
		    {
			    return;
		    }
		    animated_static::PlinthLook look {.openState = still.openState,
		                                      .moving = animated_static::IsMoving(still.openState, pose.place, rest),
		                                      .place = pose.place,
		                                      .playTime = clip->GetPlayTime(),
		                                      .plinthHalfHeight = HalfHeightOf(infos[type].meshId).value_or(0.0f)};
		    for (size_t slot = 0; slot < animated_static::k_GateStoneSlots; ++slot)
		    {
			    if (still.gateStones.at(slot).has_value())
			    {
				    look.stoneHalfHeights.at(slot) = HalfHeightOf(*still.gateStones.at(slot)).value_or(0.0f);
			    }
		    }
		    plinths.push_back({.plinth = entity, .draws = animated_static::PlinthStoneDraws(look)});
	    });

	// Each plinth's stones are drawn as models of their own, made and unmade as their number changes, placed on the plinth
	// as it stands and turned and sized as it is
	for (const auto& [plinth, draws] : plinths)
	{
		auto& stones = registry.Get<AnimatedStaticPose>(plinth).stones;
		// A stone that went with the drawn registry is made again
		std::erase_if(stones, [&drawn, plinth](entt::entity stone) {
			const auto* of = drawn.Valid(stone) ? drawn.TryGet<const PlinthStone>(stone) : nullptr;
			return of == nullptr || of->plinth != plinth;
		});
		while (stones.size() > draws.size())
		{
			drawn.Destroy(stones.back());
			stones.pop_back();
			changed = true;
		}
		while (stones.size() < draws.size())
		{
			const auto stone = drawn.Create();
			drawn.Assign<PlinthStone>(stone, plinth, false);
			stones.push_back(stone);
		}
		const auto still = registry.Get<const AnimatedStatic>(plinth);
		const auto transform = registry.Get<const Transform>(plinth);
		for (size_t i = 0; i < draws.size(); ++i)
		{
			const auto& draw = draws[i];
			const auto meshId = resources::HashIdentifier(*still.gateStones.at(draw.slot));
			const auto* mesh = drawn.TryGet<const Mesh>(stones[i]);
			if (mesh == nullptr || mesh->id != meshId)
			{
				drawn.AssignOrReplace<Mesh>(stones[i], meshId, static_cast<int8_t>(0), static_cast<int8_t>(1));
			}
			const Transform placed {.position = transform.position + glm::vec3(0.0f, draw.lift, 0.0f),
			                        .rotation = transform.rotation,
			                        .scale = transform.scale};
			if (auto* current = drawn.TryGet<Transform>(stones[i]); current == nullptr)
			{
				drawn.Assign<Transform>(stones[i], placed);
			}
			else if (current->position != placed.position || current->rotation != placed.rotation ||
			         current->scale != placed.scale)
			{
				*current = placed;
				changed = true;
			}
			drawn.Get<PlinthStone>(stones[i]).pickable = draw.pickable;
		}
	}
	if (changed)
	{
		registry.SetDirty();
	}
}

bool AnimatedStaticSystem::OnScreen(const object_draw_list::View& view, const Transform& transform, const Mesh& mesh)
{
	if (!Locator::resources::has_value())
	{
		return true;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(mesh.id))
	{
		return true;
	}
	const auto box = meshes.Handle(mesh.id)->GetBoundingBox();
	const auto centre = transform.position + (transform.rotation * (transform.scale * box.Center()));
	const float radius = std::abs(transform.scale.x) * openblack::graphics::mesh_detail::HalfDiagonal(box.Size());
	return object_draw_list::SphereOnScreen(view, transform.position, centre, radius);
}
