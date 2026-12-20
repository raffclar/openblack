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
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <entt/entity/entity.hpp>

#include "SilentPlayback.h"

namespace openblack::audio
{

/// The sound banks the game's spoken lines are in
enum class SpeechBank : uint8_t
{
	/// The people of the story: the family of the opening, the trainer, Khazar, Lethys...
	Villagers,
	/// The advisors
	HelpSprites,
	/// The villagers' voices of guidance, awe and the like
	Guidance,
	/// The people of Creature Isle, for example Jango the ape and the lion of the Dojo. Only the data of Creature Isle
	/// has this bank, so the base game has no sample in it.
	IsleVillagers,
	/// The new lines of the advisors in Creature Isle. Only the data of Creature Isle has this bank.
	IsleHelpSprites,
};

/// The bank files, by SpeechBank, whatever the case
constexpr std::array<std::string_view, 5> k_SpeechBankFiles {"villagers.sad", "HelpSprites.sad", "Guidance.sad",
                                                             "CI_Villagers.sad", "CI_HelpSprites.sad"};

/// Whether the advisors say the lines of a bank. The advisors say the lines of their own bank, and in Creature Isle also
/// the lines of the bank of the advisors of the isle. The base data has no such bank.
[[nodiscard]] constexpr bool IsAdvisorsBank(SpeechBank bank)
{
	switch (bank)
	{
	case SpeechBank::HelpSprites:
	case SpeechBank::IsleHelpSprites:
		return true;
	case SpeechBank::Villagers:
	case SpeechBank::Guidance:
	case SpeechBank::IsleVillagers:
		return false;
	}
	return false;
}

/// A spoken line: a sample of one of the speech banks
struct SpeechSample
{
	SpeechBank bank;
	/// The sample's number in its bank, as the bank's header numbers it
	uint32_t sample;
	/// The sound it is loaded as
	entt::id_type sound;

	bool operator==(const SpeechSample&) const = default;
};

/// A sample of a bank, as its header has it: its number and the file it was made from
struct SpeechBankSample
{
	uint32_t sample;
	std::string_view file;
	/// The sound it is loaded as
	entt::id_type sound;
};

/// Which sample says each of the game's help texts. The texts are numbered in the order of the game's help text script
/// and each is spoken by the sample named after it (the text "HELP_TEXT_X_01" by the sample made from
/// "...\HELP_TEXT_X_01.wav", whatever the case), if any of the speech banks has one. The villagers' bank is looked in
/// first, then the advisors' and the guidance's: one text has a sample in both of the first two, and the game speaks it
/// with the villagers' one. The banks of Creature Isle are looked in last: the bank of its people, then the bank of
/// its advisors. Their sample names are not in the other banks.
class HelpSpeechTable
{
public:
	HelpSpeechTable() = default;
	/// `textNames` in the texts' order, `banks` by SpeechBank
	HelpSpeechTable(std::span<const std::string> textNames,
	                std::span<const std::vector<SpeechBankSample>, k_SpeechBankFiles.size()> banks);

	/// The sample that says a text. A number beyond the texts is taken as the first text, which says nothing.
	[[nodiscard]] std::optional<SpeechSample> Find(uint32_t text) const;
	[[nodiscard]] size_t GetCount() const noexcept { return _samples.size(); }
	/// How many of the texts have a sample saying them
	[[nodiscard]] size_t GetSpokenCount() const noexcept;
	/// How many samples a bank has
	[[nodiscard]] size_t GetBankCount(SpeechBank bank) const { return _bankSounds.at(static_cast<size_t>(bank)).size(); }
	/// The sound of a bank's sample by its number, nothing when the bank has no such sample
	[[nodiscard]] std::optional<entt::id_type> FindSound(SpeechBank bank, uint32_t sample) const;

	/// The name of the sample made from a file: its file name without folders or extension
	[[nodiscard]] static std::string_view SampleName(std::string_view file);

private:
	std::vector<std::optional<SpeechSample>> _samples;
	/// Each bank's sounds by sample number
	std::array<std::unordered_map<uint32_t, entt::id_type>, k_SpeechBankFiles.size()> _bankSounds;
};

/// Who a script's spoken line is said by. The game keeps two, so that two people can speak at once and a script can
/// wait for either to finish.
enum class SpeechVoice : uint8_t
{
	First,
	Second,
	/// In Creature Isle, a creature that a script makes the speaker of a text says the line of the text from its place
	Creature,
};

/// The owner number that the voice rules know the advisors' lines by. In Creature Isle, the line of a creature has the
/// same owner number.
constexpr uint32_t k_AdvisorOwnerNumber = 9996;

/// The speaker of a line on the owner number of the advisors
enum class OwnerLineSpeaker : uint8_t
{
	Advisor,
	Creature,
};

/// In Creature Isle, the newest line on the owner number of the advisors. While it plays, a text waits for it and not for
/// the narration.
struct OwnerLine
{
	OwnerLineSpeaker speaker {OwnerLineSpeaker::Advisor};
	/// The line of the advisor, or the text that the creature says
	uint32_t number {0};
};

/// In Creature Isle, the sound of the line that a creature says, so that the mouth of the creature moves with it
struct CreatureLineSound
{
	/// The creature that says the line
	entt::entity creature {entt::null};
	/// The sound of the line, and the emitter that plays it or no emitter
	entt::id_type sound {0};
	entt::entity emitter {entt::null};
	/// When the line started, in real milliseconds, and the length of its sample
	SilentPlayback playback;
};

/// The owner number that the voice rules know a voice's lines by. A line that plays once does not start again while
/// the same line of the same voice plays.
[[nodiscard]] constexpr uint32_t OwnerNumberOf(SpeechVoice voice)
{
	switch (voice)
	{
	case SpeechVoice::First:
		return 9999;
	case SpeechVoice::Second:
		return 9997;
	case SpeechVoice::Creature:
		return k_AdvisorOwnerNumber;
	}
	return 9999;
}

/// The voices that the script stop of a help text stops. The stop finds the line of the text in the bank of its sample,
/// and only on some owner numbers.
struct TextStopVoices
{
	/// The advisors' voice, on the owner number of the advisors
	bool advisors {false};
	/// In Creature Isle, the line of a creature, which has the same owner number as the advisors
	bool creature {false};
	/// The second voice of the scripts
	bool second {false};
};

/// The voices that the script stop of a help text stops, by whether the good advisor says the text. A text of the good
/// advisor stops all lines on the owner number of the advisors. Thus in Creature Isle it also stops the line of a
/// creature. Any other text stops only the second voice, so the first voice and the lines on the owner number of the
/// advisors continue.
[[nodiscard]] constexpr TextStopVoices TextStopVoicesOf(bool goodAdvisorText)
{
	if (goodAdvisorText)
	{
		return {.advisors = true, .creature = true, .second = false};
	}
	return {.advisors = false, .creature = false, .second = true};
}

/// Whether the stop of a sample ends the line of a creature, so that the mouth of the creature stops with it. The stop
/// finds the line by its bank and its sample, and each sample of a bank has its own sound.
[[nodiscard]] constexpr bool StopEndsCreatureLine(const CreatureLineSound& line, entt::id_type stoppedSound)
{
	return line.sound == stoppedSound;
}

/// The lines the scripts have had said and the sounds saying them, to tell when a voice has finished a line
class SpeechVoices
{
public:
	/// A line started on a voice, playing as `emitter` with the time of its sample. A line with no sound is kept only
	/// when the machine lost the sound device: the game then continues as if the line plays.
	void Add(SpeechVoice voice, SpeechSample sample, entt::entity emitter, SilentPlayback playback, bool deviceLost);
	/// Whether the voice is still saying the sample, by `isPlaying` of each line's sound and time. Lines that have
	/// finished are forgotten.
	[[nodiscard]] bool IsSaying(SpeechVoice voice, SpeechSample sample,
	                            const std::function<bool(entt::entity, const SilentPlayback&)>& isPlaying);
	/// Stops what the voice is saying from a bank, by `stop` of each of its sounds
	void Stop(SpeechVoice voice, SpeechBank bank, const std::function<void(entt::entity)>& stop);
	/// Forgets the lines of the voice that say the sample: the scripts no longer find the voice saying it. The caller
	/// stops the sound.
	void Forget(SpeechVoice voice, SpeechSample sample);
	void Clear() { _lines.clear(); }
	[[nodiscard]] size_t GetCount() const noexcept { return _lines.size(); }

private:
	struct Line
	{
		SpeechVoice voice;
		SpeechSample sample;
		entt::entity emitter;
		SilentPlayback playback;
	};
	std::vector<Line> _lines;
};

} // namespace openblack::audio
