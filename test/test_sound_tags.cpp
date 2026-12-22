/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <PackFile.h>
#include <gtest/gtest.h>

#include "Audio/AudioManagerInterface.h"
#include "Audio/GameSoundRequests.h"
#include "Camera/Camera.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/SoundTag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/SoundTagLife.h"
#include "Locator.h"
#include "Resources/Loaders.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/SoundTagSystem.h"
#include "Resources/Resources.h"

using namespace openblack;

namespace
{
constexpr entt::id_type k_Sound = 52;
constexpr float k_Reach = 100.0f;
/// A sound heard in the temple too, by its bank's word
constexpr entt::id_type k_TempleSound = 54;

/// The camera inside the temple, where only the sounds the bank keeps for it are heard
audio::SoundEffectConditions InsideTemple()
{
	return {.insideTemple = true};
}

/// Keeps the emitters asked for and whether each was played, and plays nothing
class FakeAudio final: public audio::AudioManagerInterface
{
public:
	struct Emitter
	{
		entt::id_type sound;
		glm::vec3 position;
		bool played {false};
		bool stopped {false};
		bool released {false};
		audio::PlayType playType {audio::PlayType::Once};
		entt::entity owner {entt::null};
		audio::Follows follows {audio::Follows::Nothing};
		/// The voice rules give it an owner that no other sound has
		bool ownSound {false};
		/// It plays from a place in the world, not at the centre
		bool placed {true};
	};
	std::map<entt::entity, Emitter> emitters;
	/// The sounds whose samples loop by their bank data, whatever the play type that the caller gives
	std::set<entt::id_type> loopingSamples;
	/// The number of times a system moved an emitter
	int moves {0};

	void Stop() override {}
	void Update() override {}
	void StopOutOfRangeEmitters() override {}
	audio::BufferId CreateBuffer(audio::ChannelLayout, const std::vector<int16_t>&, int) override { return {}; }
	void CreateBuffer(audio::Sound&) override {}
	void PlayEmitter(entt::entity emitter) override { emitters.at(emitter).played = true; }
	void PauseEmitter(entt::entity) override {}
	void StopEmitter(entt::entity emitter) override { emitters.at(emitter).stopped = true; }
	void DestroyEmitter(entt::entity emitter) override { emitters.erase(emitter); }
	entt::entity CreateEmitter(entt::id_type id, std::optional<glm::vec3> worldPosition, audio::PlayType playType,
	                           entt::entity owner) override
	{
		const auto entity = static_cast<entt::entity>(++_made);
		emitters.emplace(entity, Emitter {.sound = id,
		                                  .position = worldPosition.value_or(glm::vec3(0.0f)),
		                                  .playType = playType,
		                                  .owner = owner,
		                                  .placed = worldPosition.has_value()});
		return entity;
	}
	entt::entity CreateOwnSoundEmitter(entt::id_type id, std::optional<glm::vec3> worldPosition,
	                                   audio::PlayType playType) override
	{
		const auto entity = CreateEmitter(id, worldPosition, playType, entt::null);
		emitters.at(entity).ownSound = true;
		return entity;
	}
	bool EmitterExists(entt::entity emitter) override { return emitters.contains(emitter); }
	[[nodiscard]] float GetProgress(entt::entity) override { return 0.0f; }
	[[nodiscard]] audio::AudioStatus GetStatus(entt::entity emitter) override
	{
		const auto& played = emitters.at(emitter);
		return played.played && !played.stopped ? audio::AudioStatus::Playing : audio::AudioStatus::Stopped;
	}
	void SetGlobalVolume(float) override {}
	void SetSfxVolume(float) override {}
	void SetMusicVolume(float) override {}
	[[nodiscard]] float GetGlobalVolume() override { return 1.0f; }
	[[nodiscard]] float GetSfxVolume() override { return 1.0f; }
	[[nodiscard]] float GetMusicVolume() override { return 1.0f; }
	void PlayMusic(const std::string&, audio::PlayType) override {}
	void StopMusic() override {}
	bool MusicPlay(const std::string&, const audio::MusicPlayOptions&) override { return false; }
	void MusicStop(bool) override {}
	void MusicStopBank(const std::string&, bool) override {}
	[[nodiscard]] bool MusicIsActive() const override { return false; }
	[[nodiscard]] std::optional<audio::MusicBankInfo> GetMusicBankInfo(const std::string&) override { return std::nullopt; }
	[[nodiscard]] const audio::MusicPlayer* GetMusic() const override { return nullptr; }
	void PlaySound(entt::id_type, audio::PlayType) override {}
	void PlaySoundEffect(entt::id_type, std::optional<glm::vec3>) override {}
	void StopSoundEffect(entt::id_type) override {}
	void StopNumberedSoundEffect(entt::id_type, uint32_t) override {}
	[[nodiscard]] bool IsNumberedSoundEffectPlaying(entt::id_type, uint32_t) const override { return false; }
	[[nodiscard]] bool IsInstalled() const override { return true; }
	void StopAllSoundEffects() override {}
	entt::entity StartSoundEffect(entt::id_type, const audio::SoundEffectOptions&) override { return entt::null; }
	void SetEmitterPosition(entt::entity emitter, const glm::vec3& position) override
	{
		emitters.at(emitter).position = position;
		++moves;
	}
	void SetEmitterFollows(entt::entity emitter, audio::Follows follows) override { emitters.at(emitter).follows = follows; }
	void ReleaseEmitterLoop(entt::entity emitter) override { emitters.at(emitter).released = true; }
	[[nodiscard]] bool IsEmitterLooping(entt::entity emitter) override
	{
		const auto& played = emitters.at(emitter);
		return played.playType == audio::PlayType::Repeat || loopingSamples.contains(played.sound);
	}
	void SetEmitterVolume(entt::entity, uint32_t) override {}
	void SetEmitterPitch(entt::entity, uint32_t) override {}
	[[nodiscard]] uint32_t GetEmitterVolume(entt::entity) override { return 0; }
	void StopOwnedSounds(entt::entity) override {}
	void AddAnimEffects(const std::string&, audio::AnimEffectTable) override {}
	using audio::AudioManagerInterface::PlayAnimEffect;
	audio::AnimEffectPlay PlayAnimEffect(const std::string&, std::span<const int32_t>, entt::entity, const glm::vec3&,
	                                     const std::optional<audio::SoundEffectConditions>&, audio::AnimEffectMeasure) override
	{
		return {};
	}
	audio::AnimEffectPlay PlayThunder(const std::string&, std::span<const int32_t>, entt::entity, const glm::vec3&,
	                                  const std::optional<audio::SoundEffectConditions>&) override
	{
		return {};
	}
	void EndAnimEffect(const std::string&, std::span<const int32_t>, entt::entity, const glm::vec3&, audio::AnimEffectEnd,
	                   audio::AnimEffectMeasure) override
	{
	}
	const audio::Sound& GetSound(entt::id_type) override { return _sound; }
	void CreateSoundGroup(const std::string&) override {}
	void AddToSoundGroup(const std::string&, entt::id_type) override {}
	const audio::SoundGroup& GetSoundGroup(const std::string&) override { return _group; }
	const std::map<std::string, audio::SoundGroup>& GetSoundGroups() override { return _groups; }
	void AddMusicEntry(const std::string&) override {}
	[[nodiscard]] const std::vector<std::string>& GetMusicTracks() const override { return _tracks; }
	uint32_t AtmosRegisterBank(const std::string&, const std::vector<pack::AudioBankSampleHeader>&, uint16_t) override
	{
		return 0;
	}
	void AtmosReleaseBank(uint32_t) override {}
	void AtmosSetBankVolume(uint32_t, int32_t) override {}
	void AtmosSetGroup(uint32_t, uint32_t) override {}
	void AtmosProcess(bool) override {}
	[[nodiscard]] const audio::AtmosPlayer* GetAtmos() const override { return nullptr; }
	[[nodiscard]] audio::Listener GetListener() const override { return {}; }
	void SetListenerOverride(std::optional<audio::Listener>) override {}

private:
	uint32_t _made {0};
	audio::Sound _sound;
	audio::SoundGroup _group;
	std::map<std::string, audio::SoundGroup> _groups;
	std::vector<std::string> _tracks;
};

class SoundTags: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::audio::emplace<FakeAudio>();
		Locator::sounds::emplace<audio::GameSoundRequests>();
		Locator::resources::emplace<resources::Resources>();
		Locator::camera::emplace(glm::vec3(0.0f));
		Locator::camera::value().SetOrigin(glm::vec3(0.0f));
		pack::AudioBankSampleHeader header {};
		header.id = static_cast<int32_t>(k_Sound);
		header.maxDist = k_Reach;
		Locator::resources::value().GetSounds().Load(k_Sound, resources::SoundLoader::FromBufferTag {}, header,
		                                             std::vector<std::vector<uint8_t>> {});
		header.id = static_cast<int32_t>(k_TempleSound);
		header.userParam = static_cast<uint16_t>(audio::SoundEffectUse::HeardInTemple);
		Locator::resources::value().GetSounds().Load(k_TempleSound, resources::SoundLoader::FromBufferTag {}, header,
		                                             std::vector<std::vector<uint8_t>> {});
	}
	void TearDown() override
	{
		Locator::camera::reset();
		Locator::resources::reset();
		Locator::sounds::reset();
		Locator::audio::reset();
		Locator::entitiesRegistry::reset();
	}

	static FakeAudio& Audio() { return static_cast<FakeAudio&>(Locator::audio::value()); }

	ecs::systems::SoundTagSystem _tags;
};
} // namespace

TEST_F(SoundTags, APointSoundNotDelayedPlaysAtOnce)
{
	const auto entitiesBefore = Locator::entitiesRegistry::value().Underlying().storage<entt::entity>().size();
	_tags.CreatePointSound(k_Sound, {10.0f, 0.0f, 0.0f}, false);
	ASSERT_EQ(Audio().emitters.size(), 1u);
	const auto& [emitter, played] = *Audio().emitters.begin();
	EXPECT_TRUE(played.played);
	EXPECT_EQ(played.sound, k_Sound);
	EXPECT_EQ(played.position, glm::vec3(10.0f, 0.0f, 0.0f));
	// The sound owns itself, so the voice rules never find the voice of another sound for it
	EXPECT_TRUE(played.ownSound);
	ASSERT_EQ(_tags.PointSounds().size(), 1u);
	EXPECT_EQ(_tags.PointSounds()[0].emitter, emitter);
	// Only this computer hears it: the world gets no entity for it
	EXPECT_EQ(Locator::entitiesRegistry::value().Underlying().storage<entt::entity>().size(), entitiesBefore);
}

TEST_F(SoundTags, APointSoundGoesOnceItHasPlayed)
{
	_tags.CreatePointSound(k_Sound, {10.0f, 0.0f, 0.0f}, false);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(_tags.PointSounds().size(), 1u);

	Audio().emitters.begin()->second.stopped = true;
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(_tags.PointSounds().empty());
	EXPECT_TRUE(Audio().emitters.empty());
}

TEST_F(SoundTags, APointSoundBeyondItsReachIsNotHeard)
{
	_tags.CreatePointSound(k_Sound, {k_Reach + 1.0f, 0.0f, 0.0f}, false);
	EXPECT_TRUE(Audio().emitters.empty());
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(_tags.PointSounds().empty());
}

TEST_F(SoundTags, ADelayedPointSoundWaitsToReachTheCamera)
{
	// About 35 units a game turn: 50 away it is heard on the second turn
	_tags.CreatePointSound(k_Sound, {50.0f, 0.0f, 0.0f}, true);
	EXPECT_TRUE(Audio().emitters.empty());
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(Audio().emitters.empty());
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	EXPECT_TRUE(Audio().emitters.begin()->second.played);
}

TEST_F(SoundTags, ADelayedPointSoundAtItsReachNeverStarts)
{
	// Arrived at the camera, a delayed sound starts only nearer than its reach
	_tags.CreatePointSound(k_Sound, {k_Reach, 0.0f, 0.0f}, true);
	for (int turn = 0; turn < 20; ++turn)
	{
		_tags.ProcessTurn(glm::vec3(0.0f));
	}
	EXPECT_TRUE(Audio().emitters.empty());
	EXPECT_TRUE(_tags.PointSounds().empty());
}

TEST_F(SoundTags, InsideTheTempleOnlyTheTemplesSoundsStart)
{
	ecs::systems::SoundTagSystem tags(&InsideTemple);

	// Not heard: it doesn't start, and its point goes on the next turn
	tags.CreatePointSound(k_Sound, {10.0f, 0.0f, 0.0f}, false);
	EXPECT_TRUE(Audio().emitters.empty());
	tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(tags.PointSounds().empty());

	// A delayed one is asked about when it reaches the camera
	tags.CreatePointSound(k_Sound, {10.0f, 0.0f, 0.0f}, true);
	tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(Audio().emitters.empty());

	tags.CreatePointSound(k_TempleSound, {10.0f, 0.0f, 0.0f}, false);
	ASSERT_EQ(Audio().emitters.size(), 1u);
	EXPECT_EQ(Audio().emitters.begin()->second.sound, k_TempleSound);
}

namespace
{
entt::entity CreateObjectAt(const glm::vec3& position)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	registry.Assign<ecs::components::Transform>(entity, position, glm::mat3(1.0f), glm::vec3(1.0f));
	return entity;
}
} // namespace

namespace
{
/// The emitters that play a sound
std::vector<FakeAudio::Emitter> PlayingOf(const FakeAudio& audio, entt::id_type sound)
{
	std::vector<FakeAudio::Emitter> playing;
	for (const auto& [entity, emitter] : audio.emitters)
	{
		if (emitter.sound == sound && emitter.played && !emitter.stopped)
		{
			playing.push_back(emitter);
		}
	}
	return playing;
}
} // namespace

// The phone box's ring: a script attaches a sound to an object, heard from it while the camera is in range. Each start
// plays it one time, and the next turn starts it again when it is finished.
TEST_F(SoundTags, AScriptsSoundOnAnObjectPlaysFromIt)
{
	const auto box = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto tag = _tags.AttachObjectSound(box, k_Sound, false);
	EXPECT_EQ(Locator::entitiesRegistry::value().Get<ecs::components::SoundTag>(tag).owner, box);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	auto& played = Audio().emitters.begin()->second;
	EXPECT_TRUE(played.played);
	EXPECT_EQ(played.sound, k_Sound);
	EXPECT_EQ(played.position, glm::vec3(20.0f, 0.0f, 0.0f));
	EXPECT_EQ(played.playType, audio::PlayType::Once);
	// The tag owns its sound, not the object
	EXPECT_EQ(played.owner, tag);
	// One start is enough while it plays
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.size(), 1u);
	// When it is finished, the next turn starts it again
	played.stopped = true;
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(PlayingOf(Audio(), k_Sound).size(), 1u);
}

// A script's tag without the 3D flag is heard at the centre wherever the camera is, and only while its object stays
TEST_F(SoundTags, AScriptsSoundNotFromItsObjectIsHeardEverywhere)
{
	const auto box = CreateObjectAt({500.0f, 0.0f, 0.0f});
	const auto tag = _tags.AttachObjectSound(box, k_Sound, false, false);
	EXPECT_FALSE(Locator::entitiesRegistry::value().Get<ecs::components::SoundTag>(tag).heardFromObject);
	// Far beyond the sound's reach of the camera, it plays
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	auto& played = Audio().emitters.begin()->second;
	EXPECT_TRUE(played.played);
	EXPECT_FALSE(played.placed);
	EXPECT_EQ(played.playType, audio::PlayType::Once);
	EXPECT_EQ(played.owner, tag);
	// It does not follow its object while it plays
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.size(), 1u);
	EXPECT_EQ(Audio().moves, 0);
	// When it is finished, the next turn starts it again
	played.stopped = true;
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(PlayingOf(Audio(), k_Sound).size(), 1u);
	// The tag goes with its object
	Locator::entitiesRegistry::value().Destroy(box);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_FALSE(Locator::entitiesRegistry::value().Valid(tag));
}

// A creature with a script's sound starts its creed hum: both play, each from its own tag
TEST_F(SoundTags, AnObjectKeepsUpManySounds)
{
	const auto creature = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto script = _tags.AttachObjectSound(creature, k_Sound, false);
	const auto hum = _tags.AttachObjectSound(creature, k_TempleSound, true);
	EXPECT_NE(script, hum);
	_tags.ProcessTurn(glm::vec3(0.0f));
	const auto scriptSounds = PlayingOf(Audio(), k_Sound);
	const auto humSounds = PlayingOf(Audio(), k_TempleSound);
	ASSERT_EQ(scriptSounds.size(), 1u);
	ASSERT_EQ(humSounds.size(), 1u);
	EXPECT_EQ(scriptSounds[0].owner, script);
	EXPECT_EQ(humSounds[0].owner, hum);
	EXPECT_EQ(humSounds[0].playType, audio::PlayType::Repeat);
}

// The same sound attached two times is two tags, and taking the sound off removes both
TEST_F(SoundTags, TheSameSoundTwiceIsTwoTags)
{
	const auto box = CreateObjectAt({20.0f, 0.0f, 0.0f});
	_tags.AttachObjectSound(box, k_Sound, true);
	_tags.AttachObjectSound(box, k_Sound, true);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(PlayingOf(Audio(), k_Sound).size(), 2u);

	_tags.DetachObjectSound(box, k_Sound);
	size_t tags = 0;
	Locator::entitiesRegistry::value().Each<const ecs::components::SoundTag>(
	    [&tags](entt::entity, const ecs::components::SoundTag&) { ++tags; });
	EXPECT_EQ(tags, 0u);
	EXPECT_TRUE(std::ranges::all_of(Audio().emitters, [](const auto& entry) { return entry.second.released; }));
}

// Taken off, a looping sound finishes the loop it is in and does not start again. The other sounds stay.
TEST_F(SoundTags, ASoundTakenOffAnObjectPlaysOutItsPass)
{
	const auto creature = CreateObjectAt({20.0f, 0.0f, 0.0f});
	_tags.AttachObjectSound(creature, k_Sound, false);
	_tags.AttachObjectSound(creature, k_TempleSound, true);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 2u);

	_tags.DetachObjectSound(creature, k_TempleSound);
	ASSERT_EQ(Audio().emitters.size(), 2u);
	for (const auto& [entity, emitter] : Audio().emitters)
	{
		// The hum is released and plays on; the script's sound is not touched
		EXPECT_EQ(emitter.released, emitter.sound == k_TempleSound);
		EXPECT_FALSE(emitter.stopped);
	}

	// Its tag is gone, so it does not start again; the script's sound does
	for (auto& [entity, emitter] : Audio().emitters)
	{
		emitter.stopped = true;
	}
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(PlayingOf(Audio(), k_TempleSound).empty());
	EXPECT_EQ(PlayingOf(Audio(), k_Sound).size(), 1u);

	// A sound that plays one time is not released: it plays to its end
	_tags.DetachObjectSound(creature, k_Sound);
	const auto script = PlayingOf(Audio(), k_Sound);
	ASSERT_EQ(script.size(), 1u);
	EXPECT_FALSE(script[0].released);
}

// A script tag does not loop its sound, but a sample can loop by its bank data. Taken off, that sound also finishes
// the loop it is in and does not play for ever.
TEST_F(SoundTags, ASampleThatLoopsByItsDataFinishesItsLoopWhenTakenOff)
{
	const auto stadium = CreateObjectAt({20.0f, 0.0f, 0.0f});
	Audio().loopingSamples.insert(k_Sound);
	_tags.AttachObjectSound(stadium, k_Sound, false);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);

	_tags.DetachObjectSound(stadium, k_Sound);
	const auto crowd = PlayingOf(Audio(), k_Sound);
	ASSERT_EQ(crowd.size(), 1u);
	EXPECT_TRUE(crowd[0].released);
	EXPECT_FALSE(crowd[0].stopped);
}

// Taking a sound off an object also removes the object's own tag of that sound
TEST_F(SoundTags, AnObjectsOwnTagGoesWithItsSound)
{
	const auto lantern = CreateObjectAt({20.0f, 0.0f, 0.0f});
	Locator::entitiesRegistry::value().Assign<ecs::components::SoundTag>(lantern, k_Sound, glm::vec3(0.0f), true);
	_tags.DetachObjectSound(lantern, k_TempleSound);
	EXPECT_TRUE(Locator::entitiesRegistry::value().AllOf<ecs::components::SoundTag>(lantern));
	_tags.DetachObjectSound(lantern, k_Sound);
	EXPECT_FALSE(Locator::entitiesRegistry::value().AllOf<ecs::components::SoundTag>(lantern));
}

// When the object is gone, its attached tags go, and a looping sound finishes its loop
TEST_F(SoundTags, TheTagsOfAGoneObjectGo)
{
	const auto creature = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto hum = _tags.AttachObjectSound(creature, k_Sound, true);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);

	Locator::entitiesRegistry::value().Destroy(creature);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_FALSE(Locator::entitiesRegistry::value().Valid(hum));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	EXPECT_TRUE(Audio().emitters.begin()->second.released);
}

// The creed hum on a creature that walks: each game turn its sound moves to where the creature is now
TEST_F(SoundTags, AnObjectsSoundFollowsItEachTurn)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = CreateObjectAt({20.0f, 0.0f, 0.0f});
	_tags.AttachObjectSound(creature, k_Sound, true);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	EXPECT_EQ(Audio().moves, 0);

	registry.Get<ecs::components::Transform>(creature).position = {30.0f, 2.0f, -5.0f};
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	const auto& played = Audio().emitters.begin()->second;
	EXPECT_EQ(played.position, glm::vec3(30.0f, 2.0f, -5.0f));
	EXPECT_EQ(Audio().moves, 1);
	// It moves the sound that plays, and does not start a new one
	EXPECT_FALSE(played.stopped);
	// The audio turn does not move it again, but it stops the sound when the camera goes too far
	EXPECT_EQ(played.follows, audio::Follows::Place);
}

// A point's sound stays at its point, and the audio turn stops it when the camera goes too far
TEST_F(SoundTags, APointSoundStopsWhenTheCameraGoesTooFar)
{
	_tags.CreatePointSound(k_Sound, {10.0f, 0.0f, 0.0f}, false);
	ASSERT_EQ(Audio().emitters.size(), 1u);
	EXPECT_EQ(Audio().emitters.begin()->second.follows, audio::Follows::Place);
}

// A sound of an object in the hand comes from the hand, not from where the object hangs below it
TEST_F(SoundTags, AnObjectInTheHandSoundsFromTheHand)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto box = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto hand = CreateObjectAt({40.0f, 10.0f, 0.0f});
	_tags.AttachObjectSound(box, k_Sound, true);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);

	registry.Assign<ecs::components::InHand>(box, ecs::components::InHand {.hand = hand});
	registry.Get<ecs::components::Transform>(box).position = {40.0f, 8.0f, 0.0f};
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.begin()->second.position, glm::vec3(40.0f, 10.0f, 0.0f));

	// Let go, it sounds from its own place again
	registry.Remove<ecs::components::InHand>(box);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.begin()->second.position, glm::vec3(40.0f, 8.0f, 0.0f));
}

// A tag's offset stays above the object as the object moves
TEST_F(SoundTags, AMovedSoundKeepsItsOffset)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto box = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto tag = _tags.AttachObjectSound(box, k_Sound, true);
	registry.Get<ecs::components::SoundTag>(tag).offset = {0.0f, 3.0f, 0.0f};
	_tags.ProcessTurn(glm::vec3(0.0f));
	registry.Get<ecs::components::Transform>(box).position = {25.0f, 1.0f, 0.0f};
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.begin()->second.position, glm::vec3(25.0f, 4.0f, 0.0f));
}

// A saved game loads: the sounds of points and the sounds attached to objects do not come back, and an object's own
// sound starts again on the next turn. The tag keeps its count of the turns. The tag of an attached sound stays in the
// world, silent, so that a save after the load keeps the same entities.
TEST_F(SoundTags, AfterALoadOnlyTheObjectsOwnSoundsComeBack)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto lantern = CreateObjectAt({20.0f, 0.0f, 0.0f});
	registry.Assign<ecs::components::SoundTag>(lantern, ecs::components::SoundTag {
	                                                        .sound = k_Sound,
	                                                        .offset = glm::vec3(0.0f),
	                                                        .active = true,
	                                                    });
	const auto box = CreateObjectAt({30.0f, 0.0f, 0.0f});
	const auto attached = _tags.AttachObjectSound(box, k_Sound, false);
	_tags.CreatePointSound(k_Sound, {10.0f, 0.0f, 0.0f}, false);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_TRUE(registry.Get<ecs::components::SoundTag>(lantern).emitter != entt::null);
	const auto before = Audio().emitters.size();
	const auto turns = registry.Get<ecs::components::SoundTag>(lantern).turns;

	_tags.ForgetSavedSounds();
	_tags.ForgetUnclaimedSounds();
	ASSERT_TRUE(registry.Valid(attached));
	EXPECT_TRUE(registry.Get<const ecs::components::SoundTag>(attached).silenced);
	// The count of the turns is a part of the synced world, so the load keeps it
	EXPECT_EQ(registry.Get<ecs::components::SoundTag>(lantern).turns, turns);
	EXPECT_TRUE(_tags.PointSounds().empty());
	EXPECT_TRUE(registry.Valid(box));
	EXPECT_TRUE(registry.Get<ecs::components::SoundTag>(lantern).emitter == entt::null);

	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.size(), before + 1);
	EXPECT_TRUE(registry.Get<ecs::components::SoundTag>(lantern).emitter != entt::null);
	EXPECT_TRUE(registry.Get<const ecs::components::SoundTag>(attached).emitter == entt::null);
	// A detach removes the silent tag
	_tags.DetachObjectSound(box, k_Sound);
	EXPECT_FALSE(registry.Valid(attached));
}

// A load attaches a sound to an object again, as a creature's hum: the sound takes back the tag that it had, so that a
// save after the load keeps the same entities. A sound that the load does not attach again keeps its tag, silent.
TEST_F(SoundTags, ASoundThatALoadAttachesAgainTakesBackItsTag)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto box = CreateObjectAt({30.0f, 0.0f, 0.0f});
	const auto hum = _tags.AttachObjectSound(creature, k_Sound, true);
	const auto knock = _tags.AttachObjectSound(box, k_Sound, false);
	_tags.ProcessTurn(glm::vec3(0.0f));
	registry.Get<ecs::components::SoundTag>(hum).active = false;

	_tags.ForgetSavedSounds();
	EXPECT_EQ(_tags.AttachObjectSound(creature, k_Sound, true), hum);
	_tags.ForgetUnclaimedSounds();
	EXPECT_TRUE(registry.Valid(hum));
	ASSERT_TRUE(registry.Valid(knock));
	EXPECT_TRUE(registry.Get<const ecs::components::SoundTag>(knock).silenced);
	EXPECT_FALSE(registry.Get<const ecs::components::SoundTag>(hum).silenced);
	// The tag starts again as a new tag does
	const auto& tag = registry.Get<const ecs::components::SoundTag>(hum);
	EXPECT_TRUE(tag.active);
	EXPECT_EQ(tag.owner, creature);
	EXPECT_TRUE(tag.emitter == entt::null);
	EXPECT_EQ(_tags.TurnOrder(), (std::vector<entt::entity> {hum}));
	// Out of a load, each attach makes a new tag
	EXPECT_NE(_tags.AttachObjectSound(creature, k_Sound, true), hum);
}

// The tags of objects and the sounds at points are one list: a new tag goes first, and each turn does the newest first
TEST_F(SoundTags, ATurnDoesTheTagsAndThePointSoundsInOneListTheNewestFirst)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto first = _tags.AttachObjectSound(CreateObjectAt({20.0f, 0.0f, 0.0f}), k_Sound, true);
	_tags.CreatePointSound(k_Sound, {50.0f, 0.0f, 0.0f}, true);
	const auto second = _tags.AttachObjectSound(CreateObjectAt({30.0f, 0.0f, 0.0f}), k_Sound, true);
	EXPECT_EQ(_tags.TurnOrder(), (std::vector<entt::entity> {second, entt::null, first}));

	// An object that comes with its own tag joins the list at the start on the next turn
	const auto lantern = CreateObjectAt({40.0f, 0.0f, 0.0f});
	registry.Assign<ecs::components::SoundTag>(lantern, k_Sound, glm::vec3(0.0f), true);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(_tags.TurnOrder(), (std::vector<entt::entity> {lantern, second, entt::null, first}));

	// A tag that goes leaves the others in their order
	_tags.DetachObjectSound(registry.Get<ecs::components::SoundTag>(second).owner, k_Sound);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(_tags.TurnOrder(), (std::vector<entt::entity> {lantern, entt::null, first}));
}

TEST_F(SoundTags, AKeptPointSoundLoopsFromTheNextTurn)
{
	const auto entitiesBefore = Locator::entitiesRegistry::value().Underlying().storage<entt::entity>().size();
	const auto kept = _tags.KeepPointSound(k_Sound, {10.0f, 0.0f, 0.0f});
	EXPECT_NE(kept, 0u);
	// It starts on the next turn, as a tag of an object does
	EXPECT_TRUE(Audio().emitters.empty());
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	const auto& played = Audio().emitters.begin()->second;
	EXPECT_TRUE(played.played);
	EXPECT_EQ(played.playType, audio::PlayType::Repeat);
	EXPECT_TRUE(played.ownSound);
	EXPECT_EQ(played.follows, audio::Follows::Place);
	EXPECT_EQ(played.position, glm::vec3(10.0f, 0.0f, 0.0f));
	// While it plays, no turn starts it again
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_EQ(Audio().emitters.size(), 1u);
	// Only this computer hears it: the world gets no entity for it
	EXPECT_EQ(Locator::entitiesRegistry::value().Underlying().storage<entt::entity>().size(), entitiesBefore);
}

TEST_F(SoundTags, AKeptPointSoundStartsAgainWhenTheCameraComesBack)
{
	static_cast<void>(_tags.KeepPointSound(k_Sound, {10.0f, 0.0f, 0.0f}));
	_tags.ProcessTurn(glm::vec3(10.0f + k_Reach + 1.0f, 0.0f, 0.0f));
	EXPECT_TRUE(Audio().emitters.empty());
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);

	// The audio stopped it when the camera went too far: it stays in the list and starts again
	Audio().emitters.begin()->second.stopped = true;
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 1u);
	EXPECT_FALSE(Audio().emitters.begin()->second.stopped);
	EXPECT_EQ(_tags.PointSounds().size(), 1u);
}

TEST_F(SoundTags, AnEndedKeptPointSoundFinishesItsLoop)
{
	const auto kept = _tags.KeepPointSound(k_Sound, {10.0f, 0.0f, 0.0f});
	const auto other = _tags.KeepPointSound(k_Sound, {20.0f, 0.0f, 0.0f});
	EXPECT_NE(kept, other);
	_tags.ProcessTurn(glm::vec3(0.0f));
	ASSERT_EQ(Audio().emitters.size(), 2u);

	_tags.EndPointSound(kept);
	ASSERT_EQ(_tags.PointSounds().size(), 1u);
	EXPECT_EQ(_tags.PointSounds()[0].kept, other);
	int released = 0;
	for (const auto& [entity, emitter] : Audio().emitters)
	{
		released += emitter.released ? 1 : 0;
		EXPECT_EQ(emitter.released, emitter.position.x == 10.0f);
	}
	EXPECT_EQ(released, 1);
	// An end of a sound that is not kept changes nothing
	_tags.EndPointSound(0);
	_tags.EndPointSound(kept);
	EXPECT_EQ(_tags.PointSounds().size(), 1u);
}

// An attached tag goes when its object is gone or has no position. The tag on its own object stays.
TEST(SoundTagLife, AnAttachedTagGoesWithThePositionOfItsObject)
{
	ecs::Registry registry;
	const auto object = registry.Create();
	registry.Assign<ecs::components::Transform>(object, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	ecs::components::SoundTag tag {.sound = k_Sound, .offset = glm::vec3(0.0f), .active = true, .owner = object};
	EXPECT_FALSE(ecs::AttachedSoundTagLost(registry, tag));
	registry.Remove<ecs::components::Transform>(object);
	EXPECT_TRUE(ecs::AttachedSoundTagLost(registry, tag));
	registry.Destroy(object);
	EXPECT_TRUE(ecs::AttachedSoundTagLost(registry, tag));
	tag.owner = entt::null;
	EXPECT_FALSE(ecs::AttachedSoundTagLost(registry, tag));
}

// A game server has no audio. Its turn removes the tags of gone objects, as the turn of a computer with audio does.
TEST_F(SoundTags, AComputerWithNoAudioRemovesTheTagsOfAGoneObject)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = CreateObjectAt({20.0f, 0.0f, 0.0f});
	const auto carried = CreateObjectAt({30.0f, 0.0f, 0.0f});
	const auto own = CreateObjectAt({40.0f, 0.0f, 0.0f});
	registry.Assign<ecs::components::SoundTag>(own, k_Sound, glm::vec3(0.0f), true);
	const auto hum = _tags.AttachObjectSound(creature, k_Sound, true);
	const auto rattle = _tags.AttachObjectSound(carried, k_Sound, true);
	Locator::sounds::reset();

	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_TRUE(registry.Valid(hum));
	EXPECT_EQ(registry.Get<ecs::components::SoundTag>(hum).turns, 1);

	registry.Destroy(creature);
	registry.Remove<ecs::components::Transform>(carried);
	registry.Remove<ecs::components::Transform>(own);
	_tags.ProcessTurn(glm::vec3(0.0f));
	EXPECT_FALSE(registry.Valid(hum));
	EXPECT_FALSE(registry.Valid(rattle));
	EXPECT_TRUE(registry.AllOf<ecs::components::SoundTag>(own));
	EXPECT_EQ(registry.Get<ecs::components::SoundTag>(own).turns, 2);
	EXPECT_TRUE(Audio().emitters.empty());
}

// With no audio, a point's sound cannot play and goes. A kept sound stays until its end.
TEST_F(SoundTags, AComputerWithNoAudioKeepsOnlyTheKeptPointSounds)
{
	Locator::sounds::reset();
	_tags.CreatePointSound(k_Sound, glm::vec3(10.0f, 0.0f, 0.0f), true);
	const auto kept = _tags.KeepPointSound(k_Sound, glm::vec3(10.0f, 0.0f, 0.0f));
	_tags.ProcessTurn(glm::vec3(0.0f));
	const auto points = _tags.PointSounds();
	ASSERT_EQ(points.size(), 1u);
	EXPECT_EQ(points.front().kept, kept);
	_tags.EndPointSound(kept);
	EXPECT_TRUE(_tags.PointSounds().empty());
}
