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

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Common/SavedPresentation.h"
#include "HelpTextDisplay.h"

namespace openblack::help
{

/// How many help texts the scripts of the base game can refer to by number
constexpr uint32_t k_HelpTextCount = 6974;
/// How many help texts the scripts of Creature Isle can refer to by number
constexpr uint32_t k_IsleHelpTextCount = 8856;

/// How many help texts the scripts of the edition can refer to by number. A number past the last is not a valid text.
[[nodiscard]] constexpr uint32_t HelpTextCountOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_HelpTextCount;
	case edition::Edition::CreatureIsle:
		return k_IsleHelpTextCount;
	}
	return k_HelpTextCount;
}
/// The time that the line of a text may fall silent before the text counts as read: 450 milliseconds in the base game,
/// 200 in Creature Isle
[[nodiscard]] constexpr int32_t NarrationGapMsOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return 450;
	case edition::Edition::CreatureIsle:
		return 200;
	}
	return 450;
}
/// The narrators the help texts name that are the advisors
constexpr int32_t k_NarratorGoodAdvisor = 2;
constexpr int32_t k_NarratorEvilAdvisor = 3;
/// The narrator words a script gives itself are drawn as: the plain white font
constexpr int32_t k_NarratorScriptWords = 1;

/// Words a script gives itself rather than a help text's number, as the dialogue shows them: an asterisk, then the
/// words, each character as it is (no line break or blank conversion)
[[nodiscard]] std::u16string ScriptWordsText(std::string_view words);

/// The factor the player's reading speed (0 to 1, 0.5 by default) puts on a text's reading time: 3 - 4r up to 0.5,
/// then falling from 1 to 0.2. Not a number counts as slow.
[[nodiscard]] float ReadSpeedFactor(float readSpeed);

/// A help text's spoken line
struct DialogueVoice
{
	/// In the advisors' sound bank. Their lines are said by the advisor the text's narrator is; any other line is heard
	/// everywhere as narration.
	bool advisorsBank {false};
};

/// A help text's voice, if it has one. A text has a voice only when the game knows its sample and the sound device works.
/// Without a working device the game loads no sound bank, so every text then waits for its reading time.
[[nodiscard]] std::optional<DialogueVoice> VoiceFor(bool sampleKnown, bool advisorsBank, bool soundDeviceWorks);

/// The dialogue the scripts show at the bottom of the screen, a line at a time: which texts are shown, how long each
/// takes to read or whether it waits for a click, the voice saying it, and the player clicking it on.
///
/// Up to six texts are kept, the newest at the bottom; a text shown alone ("single line") clears the ones before it. A
/// text is read once its voice has finished, or without a voice once its reading time has passed: 5 game turns a word
/// and 8 more, longer or shorter with the player's reading speed. A text that waits for a click is not read until the
/// player clicks. While a script holds the cinema bars, a click (or the keypad's Enter) cuts the text short and stops
/// its voice.
/// Where the player's click of the dialogue goes
struct ClickPlace
{
	bool networkGame {false};
	/// The player is in the temple
	bool inTemple {false};
	/// The player goes into the temple after this frame
	bool templeGoesIn {false};
};
/// In a game alone the world's turns stop in the temple, and the temple's own turns take the click of the dialogue.
/// Else the click goes to the world's turn as a command of the player.
[[nodiscard]] constexpr bool TempleTurnsTakeTheClick(const ClickPlace& place)
{
	return !place.networkGame && (place.inTemple || place.templeGoesIn);
}

/// What a frame gives the slide-in of the newest text
struct SlideInFrame
{
	/// The frame's game time and real time, in milliseconds
	uint32_t gameMs {0};
	uint32_t realMs {0};
	bool inTemple {false};
	bool videoPlaying {false};
};
/// The milliseconds that the newest text slides in by in a frame. The slide-in moves only while the game draws the
/// texts, so it stops while a video plays. Inside the temple it moves by the real time, else by the game's time.
[[nodiscard]] constexpr uint32_t SlideInMilliseconds(const SlideInFrame& frame)
{
	if (frame.videoPlaying)
	{
		return 0;
	}
	return frame.inTemple ? frame.realMs : frame.gameMs;
}

class DialogueText
{
public:
	/// A help text as the scripts number them
	struct Text
	{
		int32_t narrator {0};
		/// Shown even when the player has only the important texts shown
		bool important {false};
		std::u16string_view text;
	};

	/// What the dialogue reads from the rest of the game; unset reads as the value next to each
	struct Queries
	{
		/// A help text by number. Unset: an empty text
		std::function<Text(uint32_t number)> text;
		/// The text's spoken line, nothing when it has none or its sound bank is missing. Unset: none
		std::function<std::optional<DialogueVoice>(uint32_t number)> voice;
		/// The game turn. Unset: 0
		std::function<uint32_t()> turn;
		/// The real time in milliseconds, whatever the game's speed and while it is paused. Unset: 0
		std::function<int32_t()> nowMs;
		/// Inside the temple times are in milliseconds rather than turns. Unset: false
		std::function<bool()> inTemple;
		/// Either advisor is saying a line it was given, or stopped less than 200 ms ago. Unset: false
		std::function<bool()> advisorsTalking;
		/// The narration of a text is still sounding. Unset: false
		std::function<bool(uint32_t number)> narrationSounding;
		/// A script holds the cinema bars. Unset: false
		std::function<bool()> scriptWideScreen;
	};

	/// What the dialogue has the rest of the game do
	struct Hooks
	{
		/// Both advisors stop what they say, then the advisor of the narrator (2 good, 3 evil) says the text's line
		std::function<void(int32_t narrator, uint32_t number)> advisorSays;
		/// The text's line is heard as narration
		std::function<void(uint32_t number)> narrate;
		/// Both advisors are cut short
		std::function<void()> interruptAdvisors;
		/// The story's narration in the villagers' voices stops
		std::function<void()> stopNarration;
		/// In Creature Isle, both advisors stop what they say, then a creature says the text's line from its place
		std::function<void(uint32_t number, glm::vec3 place)> creatureSays;
	};

	/// The player's settings for the texts
	struct Settings
	{
		/// 0 shows no texts, 1 only the important ones, anything else all of them
		int textDraw {1};
		/// The newest text at the top of the box rather than the bottom
		bool topToBottom {false};
		/// From 0 (slow) to 1 (fast)
		float readSpeed {0.5f};
		/// The reading time: so many game turns a word, and so many more. The game takes them from the info table; the
		/// defaults are the shipped table's values.
		uint32_t turnsPerWord {5};
		uint32_t extraTurns {8};
		/// The length of a game turn
		uint32_t msPerTurn {100};
		/// How many help texts the scripts can refer to by number
		uint32_t textCount {k_HelpTextCount};
		/// See NarrationGapMsOf
		int32_t narrationGapMs {NarrationGapMsOf(edition::Edition::Base)};
	};

	DialogueText(int screenHeight, bool biggerText, Settings settings, Queries queries, Hooks hooks);

	/// A script shows a help text: with interaction 1 it waits for a click, with 2 a click does nothing. A single line
	/// clears the texts before it, and so does any text after a single line. A number past the last text shows the
	/// first, and false is returned for the script's error. `value` is the number the text's $D or $P code writes.
	bool RunText(bool singleLine, uint32_t number, int32_t withInteraction, float value = 0.0f);
	/// In Creature Isle, a script shows a help text that a creature at `place` says, as RunText shows it. When the text has
	/// a line, the creature says the line from its place and the advisors and the narration say nothing.
	bool RunTextSaidByCreature(bool singleLine, uint32_t number, int32_t withInteraction, glm::vec3 place);
	/// A script shows words of its own (ScriptWordsText) in the plain font, as RunText shows a help text but with no voice.
	/// It counts as text 0 for the reading time's end, the draw gate and whether it is read.
	void TempText(bool singleLine, std::string_view words, int32_t withInteraction, float number = 0.0f);
	/// The text the scripts last showed has been read
	[[nodiscard]] bool IsTextRead() const;
	/// Every text is taken away
	void ClearAllText();
	/// The texts are taken away and the box closed
	void CloseDialogue();
	/// Waits are over: the click wait and the reading time. The texts stay.
	void ClearTextDisplayed();

	/// The last six texts and the click waits of the newest, which the temple keeps while the player is inside
	struct Held
	{
		/// The text last shown, then the five before it; 0 for none
		std::array<uint32_t, 6> texts {};
		bool waitClick {false};
		bool noClick {false};
	};
	[[nodiscard]] Held Hold() const { return {.texts = _texts, .waitClick = _waitClick, .noClick = _noClick}; }
	/// The box closes. The texts stay, so they can come back.
	void CloseBox() { _display.Close(); }
	/// The texts and click waits that the temple kept come back. The box shows nothing until ShowAgain.
	void Restore(const Held& held);
	/// The box hides its texts. Then it adds each kept text again, the oldest first and without its number. The
	/// reading time of the newest text starts again.
	void ShowAgain();
	/// A saved game loads: the box is empty. The texts and their waits stay, for ShowAgain to show them again.
	void EmptyBox() { _display.Reset(true); }
	/// The player clicked (or holds the keypad's Enter): it may end the wait for a click or cut the text short
	void ProcessClick(bool click, bool skipKey);
	/// Whether the click or the key comes to a text that takes it. These must all be true:
	/// - the text takes clicks;
	/// - there is a click or the key is down;
	/// - the text is not read;
	/// - the text has shown for long enough, or the key is down.
	[[nodiscard]] bool TakesInput(bool click, bool skipKey) const;
	/// Whether the click or the key cuts the text short: the text takes the input (see TakesInput), and a script's cut
	/// scene has the cinema bars in or the key is down. The click then takes the hand too, and the action of the hand
	/// ends.
	[[nodiscard]] bool CutsShort(bool click, bool skipKey) const;

	/// Once a frame, with the frame's real seconds: the "Continue" cue fades in while the text waits for a click
	void AdvanceClickCue(float realSeconds);
	/// How far the "Continue" cue has faded in, from 0 to 1; none while no text waits for a click
	[[nodiscard]] std::optional<float> GetClickCueShare() const;

	/// Once a frame, with the frame's real seconds: the control icons the newest text asks for fade in
	/// (help::control_icons). Both start again with a new text; the key cap also when the text's wait ends early.
	void AdvanceControlIcons(float realSeconds);
	/// How far the key cap of the newest text's camera keys has faded in, from 0 to 1
	[[nodiscard]] float GetKeyIconShare() const;
	/// How far the newest text's bottom control icon has faded in, from 0 to 1; none while the "Continue" cue is in
	/// its place
	[[nodiscard]] std::optional<float> GetActionIconShare() const;

	/// Once a frame: the newest text slides in by the frame's game milliseconds (inside the temple its real ones)
	void Update(float frameMs);

	/// Whether the texts may be drawn: by the player's setting, and the important flag of the text last shown
	[[nodiscard]] bool IsDrawn() const;
	/// The frame's box and words for a screen with cinema bars of `barPixels`
	[[nodiscard]] const TextFrame& Layout(int width, int height, int barPixels, const WidthFn& widthFn) const;

	/// The text last shown, 0 once cleared
	[[nodiscard]] uint32_t GetCurrentText() const { return _texts[0]; }
	[[nodiscard]] bool IsWaitingForClick() const { return _waitClick; }
	[[nodiscard]] uint32_t GetEndTurn() const { return _endTurn; }
	[[nodiscard]] int32_t GetEndMs() const { return _endMs; }
	[[nodiscard]] uint32_t GetStartTurn() const { return _startTurn; }
	/// Whether a click now ends the wait for it or cuts the text short: not for a text that takes no click, nor before
	/// the text has shown for long enough
	[[nodiscard]] bool TakesClick() const { return !_noClick && ShownLongEnough(); }
	/// The turn of the last click that came to the dialogue, 0 before the first
	[[nodiscard]] uint32_t GetLastClickTurn() const { return _lastClickTurn; }
	[[nodiscard]] const HelpTextDisplay& GetDisplay() const { return _display; }
	[[nodiscard]] const Settings& GetSettings() const { return _settings; }
	/// The player's choices in the options: which texts are shown, where the newest goes and how fast they read
	void SetPlayerChoices(int textDraw, bool topToBottom, float readSpeed);

private:
	void AddText(std::u16string_view text, float value, int32_t narrator, uint32_t number, int32_t withInteraction);
	/// A single line clears the texts before it, and so does any text after a single line
	void StartLine(bool singleLine);
	void StartReadingTime(std::u16string_view text);
	[[nodiscard]] bool ShownLongEnough() const;

	[[nodiscard]] uint32_t Turn() const { return _queries.turn ? _queries.turn() : 0; }
	[[nodiscard]] int32_t NowMs() const { return _queries.nowMs ? _queries.nowMs() : 0; }
	[[nodiscard]] bool InTemple() const { return _queries.inTemple && _queries.inTemple(); }

	Settings _settings;
	Queries _queries;
	Hooks _hooks;
	HelpTextDisplay _display;
	/// The text last shown, then the five before it
	std::array<uint32_t, 6> _texts {};
	bool _waitClick {false};
	bool _noClick {false};
	/// How long the "Continue" cue has been fading in
	float _clickCueSeconds {0.0f};
	/// How long the control icons have been fading in
	float _keyIconSeconds {0.0f};
	float _actionIconSeconds {0.0f};
	uint32_t _startTurn {0};
	uint32_t _lastClickTurn {0};
	uint32_t _endTurn {0};
	int32_t _startMs {0};
	/// Moved on while the narration is still sounding
	mutable int32_t _endMs {0};

public:
	/// Gives the values that a saved game keeps to a visitor. The times in milliseconds are on the scripts' clock,
	/// which the save also keeps. Only the frames move the fade of the "Continue" cue and of the control icons, and no
	/// turn reads them: they are presentation parts.
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		auto clickCue = PresentationOf(self._clickCueSeconds);
		auto keyIcon = PresentationOf(self._keyIconSeconds);
		auto actionIcon = PresentationOf(self._actionIconSeconds);
		visit(self._display, self._texts, self._waitClick, self._noClick, clickCue, keyIcon, actionIcon, self._startTurn,
		      self._endTurn, self._startMs, self._endMs);
	}
};

} // namespace openblack::help
