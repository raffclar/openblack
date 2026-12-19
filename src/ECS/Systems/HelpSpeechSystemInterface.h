/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Sound/HelpSpeech.h"

namespace openblack::ecs::systems
{

/// The spoken lines of the game's help texts that scripts have said, such as the family's talk in the opening
class HelpSpeechSystemInterface
{
public:
	virtual ~HelpSpeechSystemInterface() = default;

	/// Which sample says each help text, once the texts and the speech banks are loaded
	virtual void SetTable(audio::HelpSpeechTable table) = 0;
	/// Says a help text's line on a voice, heard everywhere or, given a position, from there. Texts without a line say
	/// nothing.
	virtual void Say(uint32_t text, audio::SpeechVoice voice, std::optional<glm::vec3> position) = 0;
	/// In Creature Isle, a creature says a help text's line from a position. The creature becomes the speaker of the
	/// line on the owner number of the advisors.
	virtual void SayByCreature(uint32_t text, entt::entity creature, glm::vec3 position) = 0;
	/// In Creature Isle, the sound of the line that a creature said last, until the line stops or the mouth of the
	/// creature finds it ended
	[[nodiscard]] virtual std::optional<audio::CreatureLineSound> GetCreatureLineSound() const = 0;
	virtual void ForgetCreatureLineSound() = 0;
	/// Whether the voice is still saying the help text's line, by the length of its sample on the scripts' clock
	[[nodiscard]] virtual bool IsSaying(uint32_t text, audio::SpeechVoice voice) = 0;
	/// The clock of the scripts' spoken lines and texts, in milliseconds. Only the turns move it on: by the time of each
	/// game turn, and in the temple by the time of each turn of the temple's scripts. A save keeps it.
	virtual void AdvanceClock(uint32_t milliseconds) = 0;
	[[nodiscard]] virtual uint32_t GetClockMs() const = 0;
	virtual void SetClockMs(uint32_t milliseconds) = 0;
	/// How many help texts have a spoken line, 0 until the texts and the speech banks are loaded
	[[nodiscard]] virtual size_t GetSpokenTextCount() const = 0;
	/// How many lines the scripts have had said that weren't yet found finished
	[[nodiscard]] virtual size_t GetLineCount() const = 0;
	/// Stops what the voice is saying from a bank
	virtual void Stop(audio::SpeechVoice voice, audio::SpeechBank bank) = 0;
	/// In Creature Isle, the newest line on the owner number of the advisors, or no line
	virtual void SetNewestOwnerLine(std::optional<audio::OwnerLine> line) = 0;
	[[nodiscard]] virtual std::optional<audio::OwnerLine> GetNewestOwnerLine() const = 0;
	/// Stops the help text's line on a voice. The voice rules stop the first voice that keeps the line's sample for this
	/// voice, and the scripts no longer find the voice saying the line.
	virtual void StopLine(uint32_t text, audio::SpeechVoice voice) = 0;
	/// Which sample says each help text
	[[nodiscard]] virtual const audio::HelpSpeechTable& GetTable() const = 0;
};

} // namespace openblack::ecs::systems
