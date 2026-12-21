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

#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "3D/AllMeshes.h"
#include "Creature/CreatureAudio.h"
#include "Sound/ClipSounds.h"
#include "Sound/HearingRange.h"

namespace openblack
{
class L3DAnim;
namespace sas
{
struct ClipSounds;
}
namespace ecs
{
class Registry;
}
} // namespace openblack

/// The sounds placed on a living thing's clip, played as the clip it is drawn with plays on
namespace openblack::ecs::clip_sound_player
{

/// How a clip plays: how long it lasts, in milliseconds, and whether it plays over again
struct ClipTiming
{
	uint32_t duration {0};
	bool looping {false};
};

/// What playing a clip's sounds needs of the rest of the game: the entities, the sounds placed on the clips, the ground,
/// whether the player is inside the temple, the things' life and the sounds themselves. The game's own world works
/// through the game's resources and audio; tests give a fake.
class World
{
public:
	virtual ~World() = default;

	[[nodiscard]] virtual const Registry& Entities() const = 0;
	/// The sounds placed on a clip of the animation pack, none when it has none or there is no audio to play them
	[[nodiscard]] virtual const sas::ClipSounds* SoundsOf(AnimId clip) const = 0;
	/// What lies on the ground at a place, none where it can't be told
	[[nodiscard]] virtual std::optional<creature_audio::Ground> GroundAt(const glm::vec3& position) const = 0;
	/// Whether the player is inside the temple
	[[nodiscard]] virtual bool InsideTemple() const = 0;
	/// Whether a script holds the widescreen bars for its cut scene
	[[nodiscard]] virtual bool ScriptCutScene() const = 0;
	/// Whether the scripts let the villagers' clips make their ordinary sounds
	[[nodiscard]] virtual bool VillagerSoundsOn() const { return true; }
	/// The rules of the sounds of the clips of the game that plays
	[[nodiscard]] virtual audio::clip_sounds::SoundRules Rules() const { return audio::clip_sounds::k_BaseRules; }
	[[nodiscard]] virtual float LifeOf(entt::entity object) const = 0;
	/// A sound of a bank, as an animation's sound effect is played, belonging to an owner at a place; by the sample
	/// rules, only when the sample picked may be heard now
	virtual void PlaySound(std::string_view bank, std::span<const int32_t> keys, entt::entity owner, const glm::vec3& position,
	                       bool bySampleRules) = 0;
	/// Ends the sample of a bank's animation effect for keys that an owner plays, as an animation's sound effect does
	virtual void EndSound(std::string_view bank, std::span<const int32_t> keys, entt::entity owner, const glm::vec3& position,
	                      audio::AnimEffectEnd end) = 0;
};

/// The screen refreshes the game drew its frames at: at most 60 a second, as it waited for the display's refresh.
/// A clip played once and held at its end plays all its sounds again at each.
struct RefreshPace
{
	static constexpr float k_StepMilliseconds = 1000.0f / 60.0f;
	/// The real time since the last refresh that counts towards the next
	float sinceStep {0.0f};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.sinceStep);
	}

	/// Whether a frame of so many real milliseconds brings a refresh, by the rule of frame_pace::Due
	[[nodiscard]] bool Step(float frameMilliseconds);
};

/// Plays the sounds a living thing's clip passes as it plays on from a place by so many milliseconds, from where the
/// thing is: a person's sounds by its size and only while it is alive, the banter from the villagers' bank (the first
/// from its home), a thrown person's scream only early in its flight, anything else from the editor's bank, the ones
/// played the ordinary way only as their samples allow. A clip played once and held at its end plays all its sounds
/// again at each screen refresh, as the game's did each frame until the thing went on to another clip.
void Play(World& world, entt::entity entity, AnimId clipId, ClipTiming clip, uint32_t place, uint32_t played,
          const glm::vec3& position, bool refresh = false);

/// The game's own world. Make one for the clips of a frame: it finds the game's sound conditions one time, at the first
/// sound that the sample rules play. The clips of a frame do not change these conditions.
[[nodiscard]] std::unique_ptr<World> MakeGameWorld();

/// The same with a clip of the game's resources
void Play(World& world, entt::entity entity, AnimId clipId, const L3DAnim& clip, uint32_t place, uint32_t played,
          const glm::vec3& position, bool refresh = false);

/// The same in a new world of the game's own
void Play(entt::entity entity, AnimId clipId, const L3DAnim& clip, uint32_t place, uint32_t played, const glm::vec3& position,
          bool refresh = false);

} // namespace openblack::ecs::clip_sound_player
