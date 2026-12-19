/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "ECS/Systems/HelpSpeechSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class HelpSpeechSystem final: public HelpSpeechSystemInterface
{
public:
	void SetTable(audio::HelpSpeechTable table) override;
	void Say(uint32_t text, audio::SpeechVoice voice, std::optional<glm::vec3> position) override;
	void SayByCreature(uint32_t text, entt::entity creature, glm::vec3 position) override;
	[[nodiscard]] std::optional<audio::CreatureLineSound> GetCreatureLineSound() const override { return _creatureLine; }
	void ForgetCreatureLineSound() override { _creatureLine.reset(); }
	[[nodiscard]] bool IsSaying(uint32_t text, audio::SpeechVoice voice) override;
	[[nodiscard]] size_t GetSpokenTextCount() const override;
	[[nodiscard]] size_t GetLineCount() const override { return _voices.GetCount(); }
	void Stop(audio::SpeechVoice voice, audio::SpeechBank bank) override;
	void StopLine(uint32_t text, audio::SpeechVoice voice) override;
	[[nodiscard]] const audio::HelpSpeechTable& GetTable() const override { return _table; }
	void AdvanceClock(uint32_t milliseconds) override { _clockMs += milliseconds; }
	[[nodiscard]] uint32_t GetClockMs() const override { return _clockMs; }
	void SetClockMs(uint32_t milliseconds) override { _clockMs = milliseconds; }

	void SetNewestOwnerLine(std::optional<audio::OwnerLine> line) override { _newestOwnerLine = line; }
	[[nodiscard]] std::optional<audio::OwnerLine> GetNewestOwnerLine() const override { return _newestOwnerLine; }

private:
	/// Says the line and gives its sound, or nothing when the text has no line
	std::optional<audio::CreatureLineSound> SayLine(uint32_t text, audio::SpeechVoice voice, std::optional<glm::vec3> position);

	audio::HelpSpeechTable _table;
	audio::SpeechVoices _voices;
	uint32_t _clockMs {0};
	std::optional<audio::OwnerLine> _newestOwnerLine;
	std::optional<audio::CreatureLineSound> _creatureLine;
};

} // namespace openblack::ecs::systems
