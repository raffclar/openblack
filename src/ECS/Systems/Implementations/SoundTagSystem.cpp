/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "SoundTagSystem.h"

#include <cstdint>

#include <algorithm>
#include <iterator>
#include <optional>
#include <unordered_set>
#include <vector>

#include <glm/geometric.hpp>

#include "Camera/Camera.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/SoundTag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/SoundPoint.h"
#include "ECS/SoundTagLife.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/HearingRange.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// The milliseconds of a game turn
constexpr auto k_MillisecondsPerTurn = static_cast<uint32_t>(TimeSystemInterface::k_TurnDuration.count());

void StopSound(entt::entity& emitter)
{
	if (emitter == entt::null)
	{
		return;
	}
	if (Locator::sounds::has_value())
	{
		auto& audio = Locator::sounds::value();
		if (audio.EmitterExists(emitter))
		{
			audio.StopEmitter(emitter);
			audio.DestroyEmitter(emitter);
		}
	}
	emitter = entt::null;
}

void StopSound(SoundTag& tag)
{
	StopSound(tag.emitter);
}

bool IsPlaying(entt::entity emitter)
{
	auto& audio = Locator::sounds::value();
	return emitter != entt::null && audio.EmitterExists(emitter) && audio.GetStatus(emitter) != audio::AudioStatus::Stopped;
}

bool IsPlaying(const SoundTag& tag)
{
	return IsPlaying(tag.emitter);
}

/// Removes a tag from its object. A looping sound that plays finishes its loop, and a sound that plays one time
/// finishes. The audio removes the emitter when the sound stops. A sound can loop because the tag loops it or because
/// its sample loops by its bank data, as the crowd of a stadium does. Both kinds finish their loop.
void LetGo(SoundTag& tag)
{
	if (tag.emitter != entt::null && Locator::sounds::has_value() && IsPlaying(tag) &&
	    (tag.loops || Locator::sounds::value().IsEmitterLooping(tag.emitter)))
	{
		Locator::sounds::value().ReleaseEmitterLoop(tag.emitter);
	}
	tag.emitter = entt::null;
}

/// The point that an object's sounds come from (see ecs::SoundPointOf). An object in a hand sounds from the hand.
glm::vec3 SoundPoint(const ecs::Registry& registry, entt::entity object, const Transform& transform)
{
	return ecs::SoundPointOf(registry, object).value_or(transform.position);
}

/// Whether a point is within a sound's reach of the camera, a reach of none meaning anywhere
bool WithinReach(float reach, const glm::vec3& position, const glm::vec3& camera)
{
	const auto offset = position - camera;
	return reach <= 0.0f || glm::dot(offset, offset) <= reach * reach;
}

} // namespace

SoundTagSystem::SoundTagSystem()
    : SoundTagSystem(&audio::CurrentSoundEffectConditions)
{
}

SoundTagSystem::SoundTagSystem(ConditionsSource conditions)
    : _conditions(conditions)
{
}

bool SoundTagSystem::Heard(entt::id_type sound) const
{
	return audio::GameSoundEffectHeard(_conditions(), sound);
}

void SoundTagSystem::StartPointSound(PointSound& point, std::optional<glm::vec3> camera) const
{
	const auto& sounds = Locator::resources::value().GetSounds();
	if (!sounds.Contains(point.sound) ||
	    (camera.has_value() && !WithinReach(sounds.Handle(point.sound)->maxDistance, point.position, *camera)) ||
	    !Heard(point.sound))
	{
		return;
	}
	auto& audio = Locator::sounds::value();
	point.emitter = audio.CreateOwnSoundEmitter(point.sound, point.position, audio::PlayType::Once);
	if (point.emitter != entt::null)
	{
		// The sound stays at its point, and the audio turn stops it when the camera goes too far
		audio.SetEmitterFollows(point.emitter, audio::Follows::Place);
		audio.PlayEmitter(point.emitter);
	}
}

bool SoundTagSystem::ProcessPointSound(PointSound& point, const glm::vec3& camera) const
{
	const auto& sounds = Locator::resources::value().GetSounds();
	if (point.kept != 0)
	{
		ProcessKeptSound(point, camera);
		return false;
	}
	++point.turns;
	if (!sounds.Contains(point.sound))
	{
		StopSound(point.emitter);
		return true;
	}
	if (point.delayed)
	{
		// Not heard until the sound has travelled as far as the camera, and then only nearer than its reach
		const auto distanceSquared = audio::DistanceSquared(camera, point.position);
		if (!audio::SoundArrived(audio::SoundTravelled(point.turns, k_MillisecondsPerTurn), distanceSquared))
		{
			return false;
		}
		if (audio::ArrivedSoundStarts(distanceSquared, sounds.Handle(point.sound)->maxDistance))
		{
			StartPointSound(point, std::nullopt);
		}
		point.delayed = false;
		return false;
	}
	if (!IsPlaying(point.emitter))
	{
		StopSound(point.emitter);
		return true;
	}
	return false;
}

void SoundTagSystem::ProcessKeptSound(PointSound& point, const glm::vec3& camera) const
{
	const auto& sounds = Locator::resources::value().GetSounds();
	++point.turns;
	if (!sounds.Contains(point.sound) || IsPlaying(point.emitter) ||
	    !WithinReach(sounds.Handle(point.sound)->maxDistance, point.position, camera) || !Heard(point.sound))
	{
		return;
	}
	StopSound(point.emitter);
	// The sound owns its own voice, so the voice rules never give its voice to another sound
	auto& audio = Locator::sounds::value();
	point.emitter = audio.CreateOwnSoundEmitter(point.sound, point.position, audio::PlayType::Repeat);
	if (point.emitter != entt::null)
	{
		// The sound stays at its point, and the audio turn stops it when the camera goes too far
		audio.SetEmitterFollows(point.emitter, audio::Follows::Place);
		audio.PlayEmitter(point.emitter);
	}
}

void SoundTagSystem::ProcessObjectTag(entt::entity entity, SoundTag& tag, const glm::vec3& camera) const
{
	auto& audio = Locator::sounds::value();
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& sounds = Locator::resources::value().GetSounds();
	// An attached tag sounds from its object. The synced step of the turn removed the tags of objects that are gone.
	const auto source = tag.owner != entt::null ? tag.owner : entity;
	const auto* transform = registry.Valid(source) ? registry.TryGet<const Transform>(source) : nullptr;
	// A tag that a load silenced keeps its place in the world, but its sound does not play
	if (transform == nullptr || tag.silenced || !sounds.Contains(tag.sound))
	{
		return;
	}
	if (!tag.heardFromObject)
	{
		// Heard at the centre wherever the camera is. It starts again each turn when it does not play.
		if (!tag.active || IsPlaying(tag) || !Heard(tag.sound))
		{
			return;
		}
		StopSound(tag);
		tag.emitter =
		    audio.CreateEmitter(tag.sound, std::nullopt, tag.loops ? audio::PlayType::Repeat : audio::PlayType::Once, entity);
		if (tag.emitter != entt::null)
		{
			audio.PlayEmitter(tag.emitter);
		}
		return;
	}
	const auto position = SoundPoint(registry, source, *transform) + tag.offset;
	const auto reach = sounds.Handle(tag.sound)->maxDistance;
	// The sound of an object follows the object: each turn its emitter moves to where the object is now. The audio
	// turn after this stops the sound if the new place is out of its range.
	if (tag.active && IsPlaying(tag))
	{
		audio.SetEmitterPosition(tag.emitter, position);
		return;
	}
	if (!tag.active || !WithinReach(reach, position, camera) || !Heard(tag.sound))
	{
		return;
	}
	StopSound(tag);
	// Each tag is the owner of its own sound, so the sounds of two tags never take the voice of the other
	tag.emitter = audio.CreateEmitter(tag.sound, position, tag.loops ? audio::PlayType::Repeat : audio::PlayType::Once, entity);
	if (tag.emitter != entt::null)
	{
		// This system moves the sound with its object each turn, and the audio turn stops it when the camera goes
		// too far
		audio.SetEmitterFollows(tag.emitter, audio::Follows::Place);
		audio.PlayEmitter(tag.emitter);
	}
}

void SoundTagSystem::FindTags()
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::unordered_set<entt::entity> listed;
	std::erase_if(_tags, [&registry, &listed](const Entry& entry) {
		if (entry.point.has_value())
		{
			return false;
		}
		if (!registry.Valid(entry.tag) || !registry.AllOf<SoundTag>(entry.tag))
		{
			return true;
		}
		listed.insert(entry.tag);
		return false;
	});
	// The storage keeps the tags that it did not move in the order that they came, the oldest first. Each new one goes
	// at the start of the list, so the newest comes first.
	const auto* storage = registry.Underlying().storage<SoundTag>();
	if (storage == nullptr || storage->size() == listed.size())
	{
		return;
	}
	for (size_t at = 0; at < storage->size(); ++at)
	{
		const auto entity = storage->data()[at];
		if (!listed.contains(entity))
		{
			_tags.push_front(Entry {.tag = entity, .point = std::nullopt});
		}
	}
}

void SoundTagSystem::ProcessTurn(const glm::vec3& camera)
{
	FindTags();
	auto& registry = Locator::entitiesRegistry::value();
	// The synced step and the sounds are two parts. A computer with no audio, such as a game server, does only the
	// synced step, and its world stays the same as the world of the other computers.
	const bool audible = Locator::sounds::has_value() && Locator::resources::has_value();
	// One list, the newest tag first, as the game keeps the tags of objects and the sounds at points together
	for (auto entry = _tags.begin(); entry != _tags.end();)
	{
		bool gone = false;
		if (entry->point.has_value())
		{
			// The sounds at points are not in the world. With no audio, a sound that only plays one time goes.
			gone = audible ? ProcessPointSound(*entry->point, camera) : entry->point->kept == 0;
		}
		else
		{
			auto& tag = registry.Get<SoundTag>(entry->tag);
			++tag.turns;
			if (ecs::AttachedSoundTagLost(registry, tag))
			{
				LetGo(tag);
				registry.Destroy(entry->tag);
				gone = true;
			}
			else if (audible)
			{
				ProcessObjectTag(entry->tag, tag, camera);
			}
		}
		entry = gone ? _tags.erase(entry) : std::next(entry);
	}
}

std::vector<PointSound> SoundTagSystem::PointSounds() const
{
	std::vector<PointSound> points;
	for (const auto& entry : _tags)
	{
		if (entry.point.has_value())
		{
			points.push_back(*entry.point);
		}
	}
	return points;
}

std::vector<entt::entity> SoundTagSystem::TurnOrder() const
{
	std::vector<entt::entity> order;
	order.reserve(_tags.size());
	std::ranges::transform(_tags, std::back_inserter(order), [](const Entry& entry) { return entry.tag; });
	return order;
}

void SoundTagSystem::SetActive(entt::entity entity, bool active)
{
	auto* tag = Locator::entitiesRegistry::value().TryGet<SoundTag>(entity);
	if (tag == nullptr)
	{
		return;
	}
	tag->active = active;
	if (!active)
	{
		StopSound(*tag);
	}
}

void SoundTagSystem::CreatePointSound(entt::id_type sound, const glm::vec3& position, bool delayed)
{
	// A new tag goes at the start of the list
	auto& point = _tags
	                  .emplace_front(Entry {
	                      .tag = entt::null,
	                      .point = PointSound {.sound = sound, .position = position, .delayed = delayed},
	                  })
	                  .point.value();
	// One not delayed sounds at once, where it is made
	if (!delayed && Locator::sounds::has_value() && Locator::resources::has_value())
	{
		StartPointSound(point, Locator::sounds::value().GetListener().origin);
	}
}

uint32_t SoundTagSystem::KeepPointSound(entt::id_type sound, const glm::vec3& position)
{
	_lastKept = _lastKept == UINT32_MAX ? 1 : _lastKept + 1;
	// A new tag goes at the start of the list. Its sound starts on the next turn.
	_tags.emplace_front(Entry {
	    .tag = entt::null,
	    .point = PointSound {.sound = sound, .position = position, .kept = _lastKept},
	});
	return _lastKept;
}

void SoundTagSystem::EndPointSound(uint32_t kept)
{
	if (kept == 0)
	{
		return;
	}
	const auto entry = std::ranges::find_if(
	    _tags, [kept](const Entry& candidate) { return candidate.point.has_value() && candidate.point->kept == kept; });
	if (entry == _tags.end())
	{
		return;
	}
	// A loop that plays finishes its loop, and the audio removes the emitter when the sound stops
	auto& emitter = entry->point->emitter;
	if (emitter != entt::null && Locator::sounds::has_value() && IsPlaying(emitter))
	{
		Locator::sounds::value().ReleaseEmitterLoop(emitter);
	}
	_tags.erase(entry);
}

entt::entity SoundTagSystem::AttachObjectSound(entt::entity entity, entt::id_type sound, bool loops, bool heardFromObject)
{
	auto& registry = Locator::entitiesRegistry::value();
	const SoundTag fresh {
	    .sound = sound,
	    .offset = glm::vec3(0.0f),
	    .active = true,
	    .emitter = entt::null,
	    .point = false,
	    .delayed = false,
	    .turns = 0,
	    .owner = entity,
	    .loops = loops,
	    .silenced = false,
	    .heardFromObject = heardFromObject,
	};
	// At a load, the sound takes back the tag that it had before the load, so that the loaded world keeps its entities
	const auto unclaimed = std::ranges::find_if(_unclaimed, [&registry, entity, sound](entt::entity tag) {
		const auto& kept = registry.Get<const SoundTag>(tag);
		return kept.owner == entity && kept.sound == sound;
	});
	entt::entity tag = entt::null;
	if (unclaimed != _unclaimed.end())
	{
		tag = *unclaimed;
		_unclaimed.erase(unclaimed);
		registry.Get<SoundTag>(tag) = fresh;
	}
	else
	{
		tag = registry.Create();
		registry.Assign<SoundTag>(tag, fresh);
	}
	// A new tag goes at the start of the list
	_tags.push_front(Entry {.tag = tag, .point = std::nullopt});
	return tag;
}

void SoundTagSystem::DetachObjectSound(entt::entity entity, entt::id_type sound)
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> attached;
	registry.Each<SoundTag>([&attached, entity, sound](entt::entity tagEntity, const SoundTag& tag) {
		if (tag.owner == entity && tag.sound == sound)
		{
			attached.push_back(tagEntity);
		}
	});
	for (const auto tagEntity : attached)
	{
		LetGo(registry.Get<SoundTag>(tagEntity));
		registry.Destroy(tagEntity);
	}
	// The object's own tag of the same sound goes too
	if (auto* own = registry.TryGet<SoundTag>(entity);
	    own != nullptr && !own->point && own->owner == entt::null && own->sound == sound)
	{
		LetGo(*own);
		registry.Remove<SoundTag>(entity);
	}
}

void SoundTagSystem::ForgetSavedSounds()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	_unclaimed.clear();
	registry.Each<SoundTag>([this, &gone](entt::entity entity, SoundTag& tag) {
		if (tag.point)
		{
			gone.push_back(entity);
			return;
		}
		tag.emitter = entt::null;
		// A sound attached to an object waits until the load attaches it again or forgets it
		if (tag.owner != entt::null)
		{
			_unclaimed.push_back(entity);
		}
		// The count of the turns of an object's own tag stays, because it is a part of the synced world
	});
	for (const auto entity : gone)
	{
		registry.Destroy(entity);
	}
	_tags.clear();
}

void SoundTagSystem::ForgetUnclaimedSounds()
{
	// The tags stay, so that the loaded world keeps the entities of the save
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto entity : _unclaimed)
	{
		registry.Get<SoundTag>(entity).silenced = true;
	}
	_unclaimed.clear();
}
