/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "HelpTextSystem.h"

#include <utility>

#include "3D/TempleInteriorInterface.h"
#include "Common/GameLanguage.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/AdvisorVoiceSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/HelpSpeechSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "EngineConfig.h"
#include "Gui/TextDatabase.h"
#include "Help/Spirits.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/SoundDecoder.h"
#include "Sound/SoundRequestInterface.h"
#include "Temple/HeldDialogue.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{
constexpr int k_GoodAdvisor = AdvisorVoiceSystemInterface::k_GoodAdvisor;
constexpr int k_EvilAdvisor = AdvisorVoiceSystemInterface::k_EvilAdvisor;

/// The advisors' voices that this computer plays. A computer that shows nothing has none.
AdvisorVoiceSystemInterface* Voices()
{
	return Locator::advisorVoiceSystem::has_value() ? &Locator::advisorVoiceSystem::value() : nullptr;
}
} // namespace

help::DialogueText::Queries HelpTextSystem::DialogueQueries()
{
	help::DialogueText::Queries queries;
	queries.text = [this](uint32_t number) {
		const auto& text = _texts->GetHelpText(number);
		return help::DialogueText::Text {.narrator = text.narrator, .important = text.important, .text = text.text};
	};
	queries.voice = [](uint32_t number) -> std::optional<help::DialogueVoice> {
		const auto sample = Locator::helpSpeechSystem::value().GetTable().Find(number);
		const bool known = sample && Locator::resources::value().GetSounds().Contains(sample->sound);
		const bool deviceWorks = Locator::sounds::has_value() && Locator::sounds::value().IsInstalled();
		return help::VoiceFor(known, known && audio::IsAdvisorsBank(sample->bank), deviceWorks);
	};
	queries.turn = []() { return Locator::time::value().GetTurn(); };
	// The texts are timed in milliseconds by the scripts' clock, which only the turns move on, in the world and in the
	// temple, and which runs on through every change of land
	queries.nowMs = []() { return static_cast<int32_t>(Locator::helpSpeechSystem::value().GetClockMs()); };
	// The turn reads whether the player is in the temple when it needs it. A computer with no temple has none.
	queries.inTemple = []() { return Locator::temple::has_value() && Locator::temple::value().Active(); };
	// The scripts find the advisors talking by the scripts' clock, not by the sound that the advisors play
	queries.advisorsTalking = [this]() {
		return _scriptAdvisorLine.has_value() &&
		       audio::TalkingForScripts(*_scriptAdvisorLine, Locator::helpSpeechSystem::value().GetClockMs(),
		                                help::AdvisorVoices::k_JustStoppedMs);
	};
	// In Creature Isle, while the newest line on the owner number of the advisors plays, the text waits for that line and
	// not for the narration. When that line stops, the narration counts again.
	queries.narrationSounding = [](uint32_t number) {
		auto& speech = Locator::helpSpeechSystem::value();
		if (const auto newest = speech.GetNewestOwnerLine())
		{
			const bool sounding =
			    newest->speaker == audio::OwnerLineSpeaker::Creature
			        ? speech.IsSaying(newest->number, audio::SpeechVoice::Creature)
			        : Locator::advisorVoiceSystem::has_value() && Locator::advisorVoiceSystem::value().GetVoices().AnyTalking();
			if (sounding)
			{
				return true;
			}
			speech.SetNewestOwnerLine(std::nullopt);
		}
		return speech.IsSaying(number, audio::SpeechVoice::First);
	};
	queries.scriptWideScreen = []() {
		const auto& director = Locator::cinematicDirectorSystem::value();
		return director.IsWideScreenOn() && director.GetWideScreenOwner() != 0;
	};
	return queries;
}

help::DialogueText::Hooks HelpTextSystem::DialogueHooks()
{
	help::DialogueText::Hooks hooks;
	hooks.advisorSays = [this](int32_t narrator, uint32_t text) { AdvisorSays(narrator, text); };
	// The narration is the first of the scripts' two voices, heard everywhere
	hooks.narrate = [](uint32_t text) {
		Locator::helpSpeechSystem::value().Say(text, audio::SpeechVoice::First, std::nullopt);
	};
	hooks.interruptAdvisors = [this]() { InterruptAdvisors(); };
	hooks.stopNarration = []() {
		Locator::helpSpeechSystem::value().Stop(audio::SpeechVoice::First, audio::SpeechBank::Villagers);
	};
	hooks.creatureSays = [this](uint32_t text, glm::vec3 place) {
		// Both advisors stop, then the last line of a creature stops, and the creature says the new line from its place
		StopVoices();
		Locator::helpSpeechSystem::value().SayByCreature(text, _speaker, place);
	};
	return hooks;
}

void HelpTextSystem::Start(const gui::TextDatabase& texts, int screenHeight)
{
	_texts = &texts;
	// The reading time of a text comes from the info table: so many game turns a word, and so many more
	help::DialogueText::Settings settings {.textCount = _textCount, .narrationGapMs = _narrationGapMs};
	if (Locator::infoConstants::has_value())
	{
		const auto& help = Locator::infoConstants::value().helpSystem;
		settings.turnsPerWord = help.readDefaultWordGTTime;
		settings.extraTurns = help.readDefaultAdjustGTTime;
	}
	// Some languages use bigger lines of text
	const bool biggerText = Locator::config::has_value() && game_language::NeedsBiggerText(Locator::config::value().language);
	_dialogue = std::make_unique<help::DialogueText>(screenHeight, biggerText, settings, DialogueQueries(), DialogueHooks());
	SetTextChoices(_textChoices);
}

void HelpTextSystem::SetTextChoices(const TextChoices& choices)
{
	_textChoices = choices;
	if (_dialogue)
	{
		_dialogue->SetPlayerChoices(choices.textDraw, choices.topToBottom, choices.readSpeed);
	}
}

namespace
{
/// The screen height of a box that only takes the bytes of a saved dialogue
constexpr int k_DroppedScreenHeight = 480;
} // namespace

void HelpTextSystem::SaveState(reflection::BinaryWriter& out) const
{
	// The help texts are of this computer only: in a network game each computer's own help scripts say them. Thus the
	// whole section is a presentation part.
	out.BeginPresentation();
	// The voices that speak the texts are sounds, which a save does not keep. The scripts' clock goes first.
	const auto now =
	    Locator::helpSpeechSystem::has_value() ? static_cast<int32_t>(Locator::helpSpeechSystem::value().GetClockMs()) : 0;
	reflection::Save(out, now);
	reflection::Save(out, _dialogue != nullptr);
	if (_dialogue != nullptr)
	{
		// The times of the text are on the scripts' clock, which the save keeps before them. Thus the load puts them back
		// on the same clock. A load empties the box and shows the kept texts again, and the newest text reads from the load.
		// The save keeps the text as the load makes it, so that a save at once after a load has the same bytes.
		auto saved = *_dialogue;
		saved.EmptyBox();
		// The temple's kept dialogue goes back to its owner at a load. The owner takes the dialogue, which clears the
		// texts, and the kept texts come back.
		if (Locator::temple::has_value())
		{
			if (const auto back = Locator::temple::value().GetDialogueBackAtLoad(); back.has_value())
			{
				saved.ClearAllText();
				saved.Restore(back->text);
			}
		}
		saved.ShowAgain();
		reflection::Save(out, saved);
	}
	reflection::Save(out, _storyHistory);
	reflection::Save(out, _selectPress);
	out.EndPresentation();
}

bool HelpTextSystem::LoadState(reflection::BinaryReader& in)
{
	int32_t savedNow = 0;
	bool hasDialogue = false;
	reflection::Load(in, savedNow);
	reflection::Load(in, hasDialogue);
	// The scripts' clock continues from where the save left it
	if (Locator::helpSpeechSystem::has_value())
	{
		Locator::helpSpeechSystem::value().SetClockMs(static_cast<uint32_t>(savedNow));
	}
	if (hasDialogue)
	{
		// A dialogue that has not started yet reads into a box of its own, which is then dropped
		help::DialogueText dropped(k_DroppedScreenHeight, false, {}, {}, {});
		auto& dialogue = _dialogue != nullptr ? *_dialogue : dropped;
		reflection::Load(in, dialogue);
		// The box does not come back as it was: it is made again from the kept texts once every system has loaded
		dialogue.EmptyBox();
	}
	reflection::Load(in, _storyHistory);
	reflection::Load(in, _selectPress);
	return !in.Failed();
}

void HelpTextSystem::Reset()
{
	// The story history starts again when the scripts start again, and the help keeps no select press
	_storyHistory.Clear();
	_selectPress = false;
	if (_dialogue)
	{
		_dialogue->ClearAllText();
	}
	StopVoices();
}

void HelpTextSystem::StopVoices()
{
	if (auto* voices = Voices(); voices != nullptr)
	{
		voices->Stop(k_GoodAdvisor);
		voices->Stop(k_EvilAdvisor);
	}
	_scriptAdvisorLine.reset();
	// The line of a creature has the owner number of the advisors' lines, so it stops with them
	if (Locator::helpSpeechSystem::has_value() && Locator::sounds::has_value())
	{
		auto& speech = Locator::helpSpeechSystem::value();
		for (const auto bank : {audio::SpeechBank::Villagers, audio::SpeechBank::HelpSprites, audio::SpeechBank::Guidance,
		                        audio::SpeechBank::IsleVillagers, audio::SpeechBank::IsleHelpSprites})
		{
			speech.Stop(audio::SpeechVoice::Creature, bank);
		}
	}
}

void HelpTextSystem::AdvisorSays(int32_t narrator, uint32_t text)
{
	const auto sample = Locator::helpSpeechSystem::value().GetTable().Find(text);
	if (!sample)
	{
		return;
	}
	// The evil advisor stops first, then the good one
	auto* voices = Voices();
	if (voices != nullptr)
	{
		voices->Stop(k_EvilAdvisor);
		voices->Stop(k_GoodAdvisor);
	}
	const int advisor = narrator == help::k_NarratorGoodAdvisor ? k_GoodAdvisor : k_EvilAdvisor;
	float hoverX = 0.0f;
	if (Locator::advisorSystem::has_value() && Locator::advisorSystem::value().IsLoaded())
	{
		hoverX = Locator::advisorSystem::value().GetController().Dude(advisor).HoverX().GetValue();
	}
	// The line keeps the bank of its sample. In Creature Isle, the new lines are in the bank of the advisors of the isle.
	const help::AdvisorLine line {.bank = sample->bank, .sample = sample->sample};
	if (voices != nullptr)
	{
		voices->Say(advisor, line, hoverX);
	}
	// The scripts time the line on their clock: after the same delay, for the length of its sample. A line with no sound
	// is not said.
	_scriptAdvisorLine.reset();
	const auto sound = Locator::helpSpeechSystem::value().GetTable().FindSound(line.bank, line.sample);
	const auto& sounds = Locator::resources::value().GetSounds();
	if (sound && sounds.Contains(*sound))
	{
		_scriptAdvisorSample = line;
		_scriptAdvisorLine = audio::SilentPlayback {
		    .startMs = Locator::helpSpeechSystem::value().GetClockMs() + help::AdvisorVoices::SayDelayMs(hoverX),
		    .lengthMs = audio::MeasureLoadedSound(*sounds.Handle(*sound)) * 1000.0f,
		};
	}
}

void HelpTextSystem::InterruptAdvisors()
{
	if (auto* voices = Voices(); voices != nullptr)
	{
		voices->Interrupt(k_GoodAdvisor, help::AdvisorVoices::InterruptedBy::Text);
		voices->Interrupt(k_EvilAdvisor, help::AdvisorVoices::InterruptedBy::Text);
	}
	_scriptAdvisorLine.reset();
}

void HelpTextSystem::InterruptAdvisorsByEscape()
{
	if (auto* voices = Voices(); voices != nullptr)
	{
		voices->Interrupt(k_GoodAdvisor, help::AdvisorVoices::InterruptedBy::Escape);
		voices->Interrupt(k_EvilAdvisor, help::AdvisorVoices::InterruptedBy::Escape);
	}
	_scriptAdvisorLine.reset();
}

void HelpTextSystem::StopAdvisorSpeech(uint32_t text)
{
	// The stop looks in the bank of the text's line, and the advisors speak only from the banks of the advisors
	const auto sample = Locator::helpSpeechSystem::value().GetTable().Find(text);
	if (!sample || !audio::IsAdvisorsBank(sample->bank))
	{
		return;
	}
	const help::AdvisorLine line {.bank = sample->bank, .sample = sample->sample};
	if (auto* voices = Voices(); voices != nullptr)
	{
		voices->StopLineSound(line);
	}
	// The scripts time the line on their clock: a line of this sample that plays ends now
	if (_scriptAdvisorLine.has_value() && _scriptAdvisorSample == line)
	{
		static_cast<void>(audio::CutShort(*_scriptAdvisorLine, Locator::helpSpeechSystem::value().GetClockMs()));
	}
}

int32_t HelpTextSystem::GetNarrator(uint32_t text) const
{
	return _texts != nullptr ? _texts->GetHelpText(text).narrator : 0;
}

std::u16string HelpTextSystem::GetWords(uint32_t text) const
{
	return _texts != nullptr ? _texts->GetHelpText(text).text : std::u16string {};
}

void HelpTextSystem::Update(const Frame& frame)
{
	if (!_dialogue)
	{
		return;
	}
	_dialogue->Update(static_cast<float>(help::SlideInMilliseconds({
	    .gameMs = frame.gameMs,
	    .realMs = frame.realMs,
	    .inTemple = frame.inTemple,
	    .videoPlaying = frame.videoPlaying,
	})));
	_dialogue->AdvanceClickCue(static_cast<float>(frame.realMs) * 0.001f);
	_dialogue->AdvanceControlIcons(static_cast<float>(frame.realMs) * 0.001f);
}

void HelpTextSystem::TakeClick(bool click, bool skipKey)
{
	if (!_dialogue)
	{
		return;
	}
	// The next turn of the dialogue takes the click and the key, so that the scripts see them at the same turn at any
	// frame rate
	_pendingClick = _pendingClick || click;
	_pendingSkipKey = _pendingSkipKey || skipKey;
}

bool HelpTextSystem::ClickCutsShort(bool click, bool skipKey) const
{
	return _dialogue && _dialogue->CutsShort(click, skipKey);
}

bool HelpTextSystem::TakeKeptSelectPress(bool click, bool skipKey)
{
	// The flag stays until a click or a key comes to a text that takes it
	if (!_selectPress || !_dialogue || !_dialogue->TakesInput(click, skipKey))
	{
		return false;
	}
	_selectPress = false;
	return true;
}

void HelpTextSystem::ProcessTurn(uint32_t milliseconds)
{
	Locator::helpSpeechSystem::value().AdvanceClock(milliseconds);
	const bool click = std::exchange(_pendingClick, false);
	const bool skipKey = std::exchange(_pendingSkipKey, false);
	if (_dialogue)
	{
		_dialogue->ProcessClick(click, skipKey);
	}
}

void HelpTextSystem::RecordStoryLine(uint32_t text, int32_t withInteraction, float number)
{
	const auto valid = text < _textCount ? text : 0u;
	_storyHistory.Add({.text = valid, .interaction = withInteraction, .number = number, .narrator = GetNarrator(valid)});
}

bool HelpTextSystem::RunText(bool singleLine, uint32_t text, int32_t withInteraction)
{
	// The story history keeps every text that a script shows, also before the dialogue starts
	RecordStoryLine(text, withInteraction, 0.0f);
	return _dialogue ? _dialogue->RunText(singleLine, text, withInteraction) : false;
}

bool HelpTextSystem::RunTextSaidByCreature(bool singleLine, uint32_t text, int32_t withInteraction, entt::entity creature,
                                           glm::vec3 place)
{
	// The line of the text goes to this creature
	_speaker = creature;
	const bool valid = _dialogue ? _dialogue->RunTextSaidByCreature(singleLine, text, withInteraction, place) : false;
	_speaker = entt::null;
	return valid;
}

bool HelpTextSystem::RunTextWithNumber(bool singleLine, uint32_t text, float number, int32_t withInteraction)
{
	RecordStoryLine(text, withInteraction, number);
	// NOLINTNEXTLINE(readability-suspicious-call-argument): the argument order is correct
	return _dialogue ? _dialogue->RunText(singleLine, text, withInteraction, number) : false;
}

void HelpTextSystem::TempText(bool singleLine, std::string_view words, int32_t withInteraction)
{
	if (_dialogue)
	{
		_dialogue->TempText(singleLine, words, withInteraction);
	}
}

void HelpTextSystem::TempTextWithNumber(bool singleLine, std::string_view words, float number, int32_t withInteraction)
{
	if (_dialogue)
	{
		_dialogue->TempText(singleLine, words, withInteraction, number);
	}
}

bool HelpTextSystem::IsTextRead() const
{
	// Without the help texts there is nothing to wait for
	return _dialogue ? _dialogue->IsTextRead() : true;
}

void HelpTextSystem::ClearAllText()
{
	if (_dialogue)
	{
		_dialogue->ClearAllText();
	}
}

void HelpTextSystem::CloseDialogue()
{
	if (_dialogue)
	{
		_dialogue->CloseDialogue();
	}
}

help::DialogueText::Held HelpTextSystem::HoldText() const
{
	return _dialogue ? _dialogue->Hold() : help::DialogueText::Held {};
}

void HelpTextSystem::ClearTextDisplayed()
{
	if (_dialogue)
	{
		_dialogue->ClearTextDisplayed();
	}
}

void HelpTextSystem::CloseTextBox()
{
	if (_dialogue)
	{
		_dialogue->CloseBox();
	}
}

void HelpTextSystem::RestoreText(const help::DialogueText::Held& held)
{
	if (_dialogue)
	{
		_dialogue->Restore(held);
	}
}

void HelpTextSystem::ShowTextAgain()
{
	if (_dialogue)
	{
		_dialogue->ShowAgain();
	}
}

const help::TextFrame* HelpTextSystem::Layout(glm::ivec2 screen, int barPixels, const help::WidthFn& widthFn) const
{
	return _dialogue ? &_dialogue->Layout(screen.x, screen.y, barPixels, widthFn) : nullptr;
}
