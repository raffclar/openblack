/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <string>
#include <string_view>

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "ECS/Systems/SavedStateInterface.h"
#include "Help/DialogueText.h"
#include "Help/HelpTextDisplay.h"
#include "Help/StoryHistory.h"

namespace openblack::gui
{
class TextDatabase;
}

namespace openblack::ecs::systems
{

/// The dialogue the scripts show and have spoken: the help texts at the bottom of the screen, the advisors' and the
/// narrators' voices saying them, and the player clicking them on. The turns and the scripts use this system. The
/// advisors' voices that this computer plays are in AdvisorVoiceSystemInterface.
class HelpTextSystemInterface: public SavedStateInterface
{
public:
	/// What a frame gives the dialogue
	struct Frame
	{
		/// The frame's game time and real time, in milliseconds
		uint32_t gameMs {0};
		uint32_t realMs {0};
		/// Inside the temple the texts go by real time
		bool inTemple {false};
		/// While a video plays the newest text does not slide in
		bool videoPlaying {false};
	};

	~HelpTextSystemInterface() override = default;

	/// The player's choices for the texts, from the options
	struct TextChoices
	{
		/// 0 shows no texts, 1 only the important ones, 2 all of them
		int textDraw {1};
		/// The newest text at the top of the box rather than the bottom
		bool topToBottom {false};
		/// From 0 (slow) to 1 (fast)
		float readSpeed {0.5f};
	};

	/// Starts the dialogue with the game's help texts, for a screen of a height, which sets the size of the text
	virtual void Start(const gui::TextDatabase& texts, int screenHeight) = 0;
	[[nodiscard]] virtual bool IsStarted() const = 0;
	/// The player's choices for the texts, kept for a dialogue started later
	virtual void SetTextChoices(const TextChoices& choices) = 0;
	/// No texts and no voices, as a new land opens
	virtual void Reset() = 0;
	/// The advisors stop talking; the texts stay
	virtual void StopVoices() = 0;

	/// Once a frame: the newest text slides in
	virtual void Update(const Frame& frame) = 0;
	/// The player clicked the dialogue, or holds the key that cuts a text short (the keypad's Enter). The turn gives
	/// them from the player's command (player_commands::DialogueClick). The next turn of the dialogue takes them.
	virtual void TakeClick(bool click, bool skipKey) = 0;
	/// Whether the click or the key of this frame cuts the text short now (see help::DialogueText::CutsShort)
	[[nodiscard]] virtual bool ClickCutsShort([[maybe_unused]] bool click, [[maybe_unused]] bool skipKey) const
	{
		return false;
	}
	/// The interface goes off or comes back. The help keeps whether the interface had the flag of a press of the select
	/// button then (see input::select_press). This value replaces the value that the help kept before.
	virtual void KeepSelectPress([[maybe_unused]] bool held) {}
	/// Whether the help kept the flag of a select press (see KeepSelectPress)
	[[nodiscard]] virtual bool KeepsSelectPress() const { return false; }
	/// The click or the key of this frame on a text that takes it (see help::DialogueText::TakesInput), while the help
	/// keeps the flag of a select press. If this is true, the help clears the flag and the click or the key does nothing
	/// more: it only ends the action of the hand. Do this before the dialogue gets the click.
	[[nodiscard]] virtual bool TakeKeptSelectPress([[maybe_unused]] bool click, [[maybe_unused]] bool skipKey) { return false; }
	/// Before the scripts' turn, in the world or in the temple: the scripts' clock moves on by the turn's time, and the
	/// dialogue takes the clicks that came since the last turn
	virtual void ProcessTurn(uint32_t milliseconds) = 0;

	/// A script shows a help text and has it said; false for an invalid text, which shows the first
	virtual bool RunText(bool singleLine, uint32_t text, int32_t withInteraction) = 0;
	/// In Creature Isle, a script shows a help text that a creature at `place` says. When the text has a line, both
	/// advisors stop and the creature says the line from its place.
	virtual bool RunTextSaidByCreature(bool singleLine, uint32_t text, int32_t withInteraction, entt::entity creature,
	                                   glm::vec3 place) = 0;
	/// RunText with a number the text's $D or $P code writes into it; the voice says the text alone
	virtual bool RunTextWithNumber(bool singleLine, uint32_t text, float number, int32_t withInteraction) = 0;
	/// A script shows words of its own rather than a help text, with no voice
	virtual void TempText(bool singleLine, std::string_view words, int32_t withInteraction) = 0;
	/// TempText with a number that the $D or $P code of the words writes into them
	virtual void TempTextWithNumber(bool singleLine, std::string_view words, float number, int32_t withInteraction) = 0;
	/// The text the scripts last showed has been read
	[[nodiscard]] virtual bool IsTextRead() const = 0;
	/// Every text is taken away
	virtual void ClearAllText() = 0;
	/// The texts are taken away and their box closed
	virtual void CloseDialogue() = 0;
	/// The waits of the newest text are over: its click wait and its reading time. The texts stay.
	virtual void ClearTextDisplayed() = 0;
	/// The last texts and their click waits, which the temple keeps while the player is inside; none before Start
	[[nodiscard]] virtual help::DialogueText::Held HoldText() const = 0;
	/// The box closes and keeps its texts
	virtual void CloseTextBox() = 0;
	/// The texts and click waits that the temple kept come back. The box shows nothing until ShowTextAgain.
	virtual void RestoreText(const help::DialogueText::Held& held) = 0;
	/// The box shows the texts it keeps again, and the newest starts its reading time again
	virtual void ShowTextAgain() = 0;
	/// Both advisors are cut short in what they say
	virtual void InterruptAdvisors() = 0;
	/// Both advisors are cut short by the player's Escape, which picks among more interruption lines
	virtual void InterruptAdvisorsByEscape() = 0;
	/// The advisors' voice of a help text stops, when the text's line is in the advisors' bank: the voice rules stop the
	/// first voice that keeps the line for the advisors, and the scripts find the advisors quiet a short time after
	virtual void StopAdvisorSpeech(uint32_t text) = 0;
	/// How many help texts the scripts can refer to by number. The edition selects it when the game starts.
	[[nodiscard]] virtual uint32_t GetTextCount() const = 0;
	/// The number in the text file of the edition of a help text that the code gives by its number in the base game. The
	/// edition selects the numbers when the game starts.
	[[nodiscard]] virtual uint32_t FromBase(uint32_t baseText) const = 0;
	/// Who says a help text, a narrator of the help texts' script; a number past the last gives the first text's
	[[nodiscard]] virtual int32_t GetNarrator(uint32_t text) const = 0;
	/// The words of a help text, as the game keeps them; a number past the last gives the first text's, and there are none
	/// before the start
	[[nodiscard]] virtual std::u16string GetWords(uint32_t text) const = 0;

	/// The box and words to draw this frame for a screen with cinema bars of `barPixels`, nothing before the start
	[[nodiscard]] virtual const help::TextFrame* Layout(glm::ivec2 screen, int barPixels,
	                                                    const help::WidthFn& widthFn) const = 0;

	/// The texts shown, nothing before the start
	[[nodiscard]] virtual const help::DialogueText* GetDialogue() const = 0;
	/// The help texts that the scripts showed, newest last, which the library's last scroll shows
	[[nodiscard]] virtual const help::StoryHistory& GetStoryHistory() const = 0;
};

} // namespace openblack::ecs::systems
