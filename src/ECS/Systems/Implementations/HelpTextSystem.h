/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <memory>
#include <optional>

#include "ECS/Systems/HelpTextSystemInterface.h"
#include "Help/AdvisorVoices.h"
#include "Help/DialogueText.h"
#include "Help/HelpNumbers.h"
#include "Sound/SilentPlayback.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class HelpTextSystem final: public HelpTextSystemInterface
{
public:
	/// `textCount` is how many help texts the scripts of the edition can refer to by number, and `numbers` gives the
	/// numbers of the texts of the code in the text file of the edition. `narrationGapMs` is the gap of the edition (see
	/// help::NarrationGapMsOf).
	explicit HelpTextSystem(uint32_t textCount = help::k_HelpTextCount, help_numbers::Numbers numbers = {},
	                        int32_t narrationGapMs = help::NarrationGapMsOf(edition::Edition::Base))
	    : _textCount(textCount)
	    , _narrationGapMs(narrationGapMs)
	    , _numbers(numbers)
	{
	}

	[[nodiscard]] uint32_t GetTextCount() const override { return _textCount; }
	[[nodiscard]] uint32_t FromBase(uint32_t baseText) const override { return help_numbers::FromBase(baseText, _numbers); }
	void Start(const gui::TextDatabase& texts, int screenHeight) override;
	[[nodiscard]] bool IsStarted() const override { return _dialogue != nullptr; }
	void SetTextChoices(const TextChoices& choices) override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	void StopVoices() override;
	void Update(const Frame& frame) override;
	void TakeClick(bool click, bool skipKey) override;
	[[nodiscard]] bool ClickCutsShort(bool click, bool skipKey) const override;
	void KeepSelectPress(bool held) override { _selectPress = held; }
	[[nodiscard]] bool KeepsSelectPress() const override { return _selectPress; }
	[[nodiscard]] bool TakeKeptSelectPress(bool click, bool skipKey) override;
	void ProcessTurn(uint32_t milliseconds) override;
	bool RunText(bool singleLine, uint32_t text, int32_t withInteraction) override;
	bool RunTextSaidByCreature(bool singleLine, uint32_t text, int32_t withInteraction, entt::entity creature,
	                           glm::vec3 place) override;
	bool RunTextWithNumber(bool singleLine, uint32_t text, float number, int32_t withInteraction) override;
	void TempText(bool singleLine, std::string_view words, int32_t withInteraction) override;
	void TempTextWithNumber(bool singleLine, std::string_view words, float number, int32_t withInteraction) override;
	[[nodiscard]] bool IsTextRead() const override;
	void ClearAllText() override;
	void CloseDialogue() override;
	[[nodiscard]] help::DialogueText::Held HoldText() const override;
	void CloseTextBox() override;
	void ClearTextDisplayed() override;
	void RestoreText(const help::DialogueText::Held& held) override;
	void ShowTextAgain() override;
	void InterruptAdvisors() override;
	void InterruptAdvisorsByEscape() override;
	void StopAdvisorSpeech(uint32_t text) override;
	[[nodiscard]] int32_t GetNarrator(uint32_t text) const override;
	[[nodiscard]] std::u16string GetWords(uint32_t text) const override;
	[[nodiscard]] const help::TextFrame* Layout(glm::ivec2 screen, int barPixels, const help::WidthFn& widthFn) const override;
	[[nodiscard]] const help::DialogueText* GetDialogue() const override { return _dialogue.get(); }
	[[nodiscard]] const help::StoryHistory& GetStoryHistory() const override { return _storyHistory; }

private:
	/// Keeps a help text that a script showed in the story history, an invalid text as the first text
	void RecordStoryLine(uint32_t text, int32_t withInteraction, float number);

	/// What the dialogue reads and has done
	[[nodiscard]] help::DialogueText::Queries DialogueQueries();
	[[nodiscard]] help::DialogueText::Hooks DialogueHooks();
	/// An advisor of the narrator (2 good, 3 evil) says a help text's line, both having stopped first
	void AdvisorSays(int32_t narrator, uint32_t text);

	uint32_t _textCount {help::k_HelpTextCount};
	int32_t _narrationGapMs {help::NarrationGapMsOf(edition::Edition::Base)};
	const gui::TextDatabase* _texts {nullptr};
	std::unique_ptr<help::DialogueText> _dialogue;
	/// In Creature Isle, the creature that says the text that starts now
	entt::entity _speaker {entt::null};
	help::StoryHistory _storyHistory;
	TextChoices _textChoices;
	/// The advisors' line as the scripts time it on their clock: from its start delay, for the length of its sample
	std::optional<audio::SilentPlayback> _scriptAdvisorLine;
	/// The bank and the sample that say that line
	help::AdvisorLine _scriptAdvisorSample;
	/// The player's click and key that came since the last turn of the dialogue
	bool _pendingClick {false};
	bool _pendingSkipKey {false};
	/// The flag of a press of the select button at the last change of the interface, which takes the next click
	bool _selectPress {false};
	help_numbers::Numbers _numbers;
};

} // namespace openblack::ecs::systems
