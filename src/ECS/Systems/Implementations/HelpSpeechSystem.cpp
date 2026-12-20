/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "HelpSpeechSystem.h"

#include <utility>

#include <spdlog/spdlog.h>

#include "ECS/Systems/TimeSystemInterface.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/SoundDecoder.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{
/// Whether the length of its sample times a spoken line, not the sound device
bool TimedByLength(const audio::SoundRequestInterface& audio)
{
	return audio::TimedByLength(audio.IsDeviceLost(), Locator::time::value().GetFixedFrameTime().has_value());
}
} // namespace

void HelpSpeechSystem::SetTable(audio::HelpSpeechTable table)
{
	_table = std::move(table);
	_voices.Clear();
	_newestOwnerLine.reset();
	_creatureLine.reset();
}

void HelpSpeechSystem::Say(uint32_t text, audio::SpeechVoice voice, std::optional<glm::vec3> position)
{
	static_cast<void>(SayLine(text, voice, position));
}

void HelpSpeechSystem::SayByCreature(uint32_t text, entt::entity creature, glm::vec3 position)
{
	auto line = SayLine(text, audio::SpeechVoice::Creature, position);
	if (!line.has_value())
	{
		return;
	}
	line->creature = creature;
	_creatureLine = line;
}

std::optional<audio::CreatureLineSound> HelpSpeechSystem::SayLine(uint32_t text, audio::SpeechVoice voice,
                                                                  std::optional<glm::vec3> position)
{
	const auto sample = _table.Find(text);
	if (!sample)
	{
		return std::nullopt;
	}
	if (!Locator::resources::value().GetSounds().Contains(sample->sound))
	{
		return std::nullopt;
	}
	// Placed only when the script gives a position, and it stays there. The voice rules know the line by its voice.
	auto& audio = Locator::sounds::value();
	const auto emitter = audio.StartSoundEffect(
	    sample->sound,
	    {.position = position, .voiceOwner = audio::VoiceOwner::Number, .ownerNumber = audio::OwnerNumberOf(voice)});
	// The scripts time the line by the length of its sample on their own clock, whatever the sound device does
	const audio::SilentPlayback playback {
	    .startMs = _clockMs,
	    .lengthMs =
	        openblack::audio::MeasureLoadedSound(*Locator::resources::value().GetSounds().Handle(sample->sound)) * 1000.0f,
	};
	_voices.Add(voice, *sample, emitter, playback, TimedByLength(audio));
	// In Creature Isle, the line of a creature becomes the newest line on the owner number of the advisors
	if (voice == audio::SpeechVoice::Creature)
	{
		_newestOwnerLine = audio::OwnerLine {.speaker = audio::OwnerLineSpeaker::Creature, .number = text};
		// The line of the last creature stops with the new line
		_creatureLine.reset();
	}
	// Each spoken line goes into the log, so that you can examine a run that has no sound
	SPDLOG_LOGGER_INFO(spdlog::get("audio"), "Help text {} is said at turn {}: bank {} sample {}, voice {}, {} ms", text,
	                   Locator::time::value().GetTurn(), static_cast<int>(sample->bank), sample->sample,
	                   static_cast<int>(voice), playback.lengthMs);
	// The mouth of a creature moves with the line by the real time, not by the clock of the scripts
	return audio::CreatureLineSound {
	    .sound = sample->sound,
	    .emitter = emitter,
	    .playback = {.startMs = static_cast<uint32_t>(Locator::time::value().GetElapsedTime().count()),
	                 .lengthMs = playback.lengthMs},
	};
}

bool HelpSpeechSystem::IsSaying(uint32_t text, audio::SpeechVoice voice)
{
	const auto sample = _table.Find(text);
	if (!sample)
	{
		return false;
	}
	const auto now = _clockMs;
	return _voices.IsSaying(voice, *sample, [now](entt::entity /*emitter*/, const audio::SilentPlayback& playback) {
		return playback.IsPlaying(now);
	});
}

size_t HelpSpeechSystem::GetSpokenTextCount() const
{
	return _table.GetSpokenCount();
}

void HelpSpeechSystem::Stop(audio::SpeechVoice voice, audio::SpeechBank bank)
{
	if (voice == audio::SpeechVoice::Creature)
	{
		_creatureLine.reset();
	}
	auto& audio = Locator::sounds::value();
	_voices.Stop(voice, bank, [&audio](entt::entity emitter) {
		if (audio.EmitterExists(emitter))
		{
			audio.StopEmitter(emitter);
		}
	});
}

void HelpSpeechSystem::StopLine(uint32_t text, audio::SpeechVoice voice)
{
	const auto sample = _table.Find(text);
	if (!sample)
	{
		return;
	}
	if (Locator::sounds::has_value())
	{
		Locator::sounds::value().StopNumberedSoundEffect(sample->sound, audio::OwnerNumberOf(voice));
	}
	_voices.Forget(voice, *sample);
	// The mouth of the creature stops only when the stop ends the line of the creature
	if (voice == audio::SpeechVoice::Creature && _creatureLine.has_value() &&
	    audio::StopEndsCreatureLine(*_creatureLine, sample->sound))
	{
		_creatureLine.reset();
	}
}
