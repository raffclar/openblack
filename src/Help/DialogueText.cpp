/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DialogueText.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <string>
#include <utility>

#include "ClickCue.h"
#include "Common/IntegerSteps.h"
#include "Common/X87.h"
#include "ControlIcons.h"
#include "TextSplitter.h"

namespace openblack::help
{

namespace
{
/// How long a text must have been shown before a click counts: longer while it waits for the click
constexpr float k_ClickWaitSeconds = 1.0f;
constexpr float k_ClickSeconds = 0.5f;
/// The display's gate for a text drawn or not
constexpr int k_DrawAlways = 2;
constexpr int k_DrawNever = 0;
} // namespace

std::u16string ScriptWordsText(std::string_view words)
{
	std::u16string text(1, u'*');
	text.reserve(words.size() + 1);
	std::ranges::transform(words, std::back_inserter(text),
	                       [](char c) { return static_cast<char16_t>(static_cast<unsigned char>(c)); });
	return text;
}

float ReadSpeedFactor(float readSpeed)
{
	// Up to a half, or not a number: from 3 down to 1
	if (!(static_cast<double>(readSpeed) > 0.5))
	{
		const float scaled = readSpeed * 4.0f;
		return 3.0f - scaled;
	}
	// Above, from 1 down to 0.2, each step rounded to a float. The game holds the constants as doubles
	float value = x87::Sub(readSpeed, 0.5);
	value = value + value;
	value = x87::Sub(1.0, value);
	value = x87::Mul(value, 0.8);
	return x87::Add(value, 0.2);
}

std::optional<DialogueVoice> VoiceFor(bool sampleKnown, bool advisorsBank, bool soundDeviceWorks)
{
	if (!sampleKnown || !soundDeviceWorks)
	{
		return std::nullopt;
	}
	return DialogueVoice {.advisorsBank = advisorsBank};
}

DialogueText::DialogueText(int screenHeight, bool biggerText, Settings settings, Queries queries, Hooks hooks)
    : _settings(settings)
    , _queries(std::move(queries))
    , _hooks(std::move(hooks))
    , _display(screenHeight, biggerText)
{
}

bool DialogueText::RunTextSaidByCreature(bool singleLine, uint32_t number, int32_t withInteraction, glm::vec3 place)
{
	const bool valid = number < _settings.textCount;
	if (!valid)
	{
		number = 0;
	}
	StartLine(singleLine);
	const auto text = _queries.text ? _queries.text(number) : Text {};
	AddText(text.text, 0.0f, text.narrator, number, withInteraction);
	// The creature says the line whatever the bank of its sample is
	if (_queries.voice && _queries.voice(number).has_value() && _hooks.creatureSays)
	{
		_hooks.creatureSays(number, place);
	}
	return valid;
}

bool DialogueText::RunText(bool singleLine, uint32_t number, int32_t withInteraction, float value)
{
	const bool valid = number < _settings.textCount;
	if (!valid)
	{
		number = 0;
	}
	StartLine(singleLine);

	const auto text = _queries.text ? _queries.text(number) : Text {};
	AddText(text.text, value, text.narrator, number, withInteraction);

	const auto voice = _queries.voice ? _queries.voice(number) : std::nullopt;
	if (!voice)
	{
		return valid;
	}
	if (voice->advisorsBank && (text.narrator == k_NarratorGoodAdvisor || text.narrator == k_NarratorEvilAdvisor))
	{
		if (_hooks.advisorSays)
		{
			_hooks.advisorSays(text.narrator, number);
		}
	}
	else if (_hooks.narrate)
	{
		_hooks.narrate(number);
	}
	return valid;
}

void DialogueText::TempText(bool singleLine, std::string_view words, int32_t withInteraction, float number)
{
	StartLine(singleLine);
	AddText(ScriptWordsText(words), number, k_NarratorScriptWords, 0, withInteraction);
}

void DialogueText::StartLine(bool singleLine)
{
	if (singleLine || _display.IsSingleLine())
	{
		ClearAllText();
	}
	_display.SetSingleLine(singleLine);
}

void DialogueText::AddText(std::u16string_view text, float value, int32_t narrator, uint32_t number, int32_t withInteraction)
{
	// The display's own important flag is not used: the gate is worked out here from the text last shown
	_display.Add(std::u16string(text), value, narrator, true);
	StartReadingTime(text);
	_waitClick = withInteraction == 1;
	_noClick = withInteraction == 2;
	_clickCueSeconds = 0.0f;
	_keyIconSeconds = 0.0f;
	_actionIconSeconds = 0.0f;
	std::shift_right(_texts.begin(), _texts.end(), 1);
	_texts[0] = number;
}

void DialogueText::StartReadingTime(std::u16string_view text)
{
	const uint32_t words = CountWords(text);
	const float factor = ReadSpeedFactor(_settings.readSpeed);
	const auto turns = static_cast<int32_t>((_settings.turnsPerWord * words) + _settings.extraTurns);
	const uint32_t turn = Turn();
	_startTurn = turn;
	// Each step rounded to a float
	float seconds = static_cast<float>(turns * static_cast<int32_t>(_settings.msPerTurn)) * 0.001f;
	seconds *= factor;
	const auto turnsPerSecond = static_cast<float>(WholeQuotient(1000, _settings.msPerTurn));
	_endTurn = turn + static_cast<uint32_t>(static_cast<int32_t>(turnsPerSecond * seconds));
	const int32_t now = NowMs();
	_startMs = now;
	_endMs = static_cast<int32_t>((seconds * 1000.0f) + static_cast<float>(now));
}

bool DialogueText::IsTextRead() const
{
	if (_waitClick)
	{
		return false;
	}
	const uint32_t number = _texts[0];
	const auto voice = number < _settings.textCount && _queries.voice ? _queries.voice(number) : std::nullopt;
	if (voice)
	{
		if (voice->advisorsBank)
		{
			return !(_queries.advisorsTalking && _queries.advisorsTalking());
		}
		if (_queries.narrationSounding && _queries.narrationSounding(number))
		{
			_endMs = NowMs() + _settings.narrationGapMs;
			return false;
		}
		return static_cast<uint32_t>(NowMs()) >= static_cast<uint32_t>(_endMs);
	}
	if (InTemple())
	{
		return static_cast<uint32_t>(_endMs) < static_cast<uint32_t>(NowMs());
	}
	return _endTurn < Turn();
}

void DialogueText::ClearTextDisplayed()
{
	_noClick = false;
	_waitClick = false;
	_clickCueSeconds = 0.0f;
	_keyIconSeconds = 0.0f;
	_endTurn = 0;
	_endMs = 0;
}

void DialogueText::ClearAllText()
{
	_display.Reset(true);
	_texts.fill(0);
	ClearTextDisplayed();
}

void DialogueText::CloseDialogue()
{
	_display.Close();
	ClearAllText();
}

void DialogueText::Restore(const Held& held)
{
	_texts = held.texts;
	_waitClick = held.waitClick;
	_noClick = held.noClick;
}

void DialogueText::ShowAgain()
{
	_display.Hide();
	// Add the oldest first, so the newest is on top again. A text that showed a number now shows 0.
	for (const auto number : _texts | std::views::reverse)
	{
		if (number == 0)
		{
			continue;
		}
		const auto text = _queries.text ? _queries.text(number) : Text {};
		_display.Add(std::u16string(text.text), 0.0f, text.narrator, true);
	}
	if (_texts[0] != 0)
	{
		const auto newest = _queries.text ? _queries.text(_texts[0]) : Text {};
		StartReadingTime(newest.text);
	}
}

bool DialogueText::ShownLongEnough() const
{
	const float limit = _waitClick ? k_ClickWaitSeconds : k_ClickSeconds;
	float shown = 0.0f;
	// The milliseconds count as never less than none, but the turns may be fewer than when the text came, the game's
	// turns starting again from nothing on the story's next land: then it has not been shown long enough until the turns
	// catch up with it
	if (InTemple())
	{
		shown = static_cast<float>(static_cast<uint32_t>(NowMs() - _startMs)) * 0.001f;
	}
	else
	{
		const auto turns = static_cast<int32_t>(Turn() - _startTurn);
		shown = static_cast<float>(turns) * static_cast<float>(_settings.msPerTurn) * 0.001f;
	}
	return !(shown < limit);
}

void DialogueText::ProcessClick(bool click, bool skipKey)
{
	if (click)
	{
		_lastClickTurn = Turn();
	}
	if (_noClick || (!click && !skipKey))
	{
		return;
	}
	if (IsTextRead())
	{
		return;
	}
	if (!ShownLongEnough() && !skipKey)
	{
		return;
	}
	// In a script's cut scene, or with the key, the text is cut short
	if (CutsShort(click, skipKey))
	{
		if (_texts[0] != 0)
		{
			if (_hooks.interruptAdvisors)
			{
				_hooks.interruptAdvisors();
			}
			if (_hooks.stopNarration)
			{
				_hooks.stopNarration();
			}
		}
		ClearTextDisplayed();
		return;
	}
	// Otherwise the click only ends the wait for it
	_waitClick = false;
	_clickCueSeconds = 0.0f;
}

bool DialogueText::TakesInput(bool click, bool skipKey) const
{
	return !_noClick && (click || skipKey) && !IsTextRead() && (ShownLongEnough() || skipKey);
}

bool DialogueText::CutsShort(bool click, bool skipKey) const
{
	if (!TakesInput(click, skipKey))
	{
		return false;
	}
	return skipKey || (_queries.scriptWideScreen && _queries.scriptWideScreen());
}

void DialogueText::AdvanceClickCue(float realSeconds)
{
	if (_waitClick)
	{
		_clickCueSeconds = std::clamp(_clickCueSeconds + realSeconds, 0.0f, click_cue::k_FadeSeconds);
	}
}

std::optional<float> DialogueText::GetClickCueShare() const
{
	if (!_waitClick)
	{
		return std::nullopt;
	}
	return _clickCueSeconds / click_cue::k_FadeSeconds;
}

void DialogueText::AdvanceControlIcons(float realSeconds)
{
	_keyIconSeconds = std::clamp(_keyIconSeconds + realSeconds, 0.0f, control_icons::k_FadeSeconds);
	// The bottom icon's place is the "Continue" cue's while the text waits for a click
	if (_waitClick)
	{
		_actionIconSeconds = 0.0f;
		return;
	}
	_actionIconSeconds = std::clamp(_actionIconSeconds + realSeconds, 0.0f, control_icons::k_FadeSeconds);
}

float DialogueText::GetKeyIconShare() const
{
	return _keyIconSeconds / control_icons::k_FadeSeconds;
}

std::optional<float> DialogueText::GetActionIconShare() const
{
	if (_waitClick)
	{
		return std::nullopt;
	}
	return _actionIconSeconds / control_icons::k_FadeSeconds;
}

bool DialogueText::IsDrawn() const
{
	if (_settings.textDraw == 0)
	{
		return false;
	}
	if (_settings.textDraw == 1 && _texts[0] != 0)
	{
		return _queries.text ? _queries.text(_texts[0]).important : false;
	}
	return true;
}

void DialogueText::Update(float frameMs)
{
	_display.Advance(frameMs, IsDrawn() ? k_DrawAlways : k_DrawNever);
}

const TextFrame& DialogueText::Layout(int width, int height, int barPixels, const WidthFn& widthFn) const
{
	return _display.CachedLayout(width, height, barPixels, IsDrawn() ? k_DrawAlways : k_DrawNever, _settings.topToBottom,
	                             widthFn);
}

void DialogueText::SetPlayerChoices(int textDraw, bool topToBottom, float readSpeed)
{
	_settings.textDraw = textDraw;
	_settings.topToBottom = topToBottom;
	_settings.readSpeed = readSpeed;
}

} // namespace openblack::help
