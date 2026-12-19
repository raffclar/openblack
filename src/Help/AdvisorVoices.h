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
#include <vector>

#include "Help/SpiritVoice.h"
#include "Sound/HelpSpeech.h"
#include "Sound/LipSync.h"

namespace openblack::help
{

/// A line that an advisor says: the speech bank of its sample and the number of the sample in that bank. Sample 0 is no
/// line. In the base game every line is in the advisors' bank. In Creature Isle, the new lines are in the bank of the
/// advisors of the isle.
struct AdvisorLine
{
	audio::SpeechBank bank {audio::SpeechBank::HelpSprites};
	uint32_t sample {0};

	[[nodiscard]] bool operator==(const AdvisorLine&) const = default;
};

/// The voices of the two advisors, 0 the good one and 1 the evil one: which of them is saying a line, when it started
/// and when it last talked.
///
/// Only one advisor speaks at a time. A line starts after a short delay when the advisor is near the edge of the
/// screen, as if it had to come in to say it. An advisor counts as talking while its line plays, and for 200 ms after,
/// so that one advisor's line runs into the other's.
///
/// The line's recording is kept while it plays: its spectrum moves the speaker's mouth and its cue labels give the
/// advisors' gestures.
class AdvisorVoices
{
public:
	static constexpr int k_Advisors = 2;
	/// How long after its line an advisor still counts as talking
	static constexpr uint32_t k_JustStoppedMs = 200;

	/// A line's recording as the voices keep it while it plays
	struct Recording
	{
		/// 16-bit samples, the channels interleaved
		std::vector<int16_t> samples;
		int channels {1};
		int sampleRate {0};
		/// The cue labels the gesture tags are read from; none when the recording has no tag data at all, which leaves
		/// the line without tags
		std::optional<std::vector<spirits::TagLabel>> labels;
	};

	/// What the voices need from the rest of the game; unset reads as the value next to each
	struct Audio
	{
		/// The number of lines of a bank. Unset: 0, so nothing is said
		std::function<uint32_t(audio::SpeechBank bank)> lineCount;
		/// Starts an advisor's line (1 to the line count of its bank), false when it can't be played. Unset: false
		std::function<bool(AdvisorLine line)> start;
		/// Whether the line is still playing. Unset: false
		std::function<bool(AdvisorLine line)> isPlaying;
		/// How far through its line it is, 0 to 1. Unset: 1
		std::function<float(AdvisorLine line)> percentageDone;
		/// Stops the line. Unset: nothing
		std::function<void(AdvisorLine line)> stop;
		/// The computer's clock in milliseconds. Unset: 0
		std::function<uint32_t()> tickMs;
		/// A number below n from the game's local random numbers. Unset: 0
		std::function<uint32_t(int32_t n)> localRand;
		/// The recording of a line that has just started. Unset: none, so the mouth does not move and there are no tags
		std::function<std::optional<Recording>(AdvisorLine line)> recording;
		/// How far into the line the sound is playing, in milliseconds, -1 when it is not playing. Unset: -1
		std::function<int64_t(AdvisorLine line)> playPositionMs;
	};

	/// What the voices tell the advisors' bodies; unset does nothing
	struct Hooks
	{
		/// An advisor's line started with these gesture tags
		std::function<void(int advisor, std::vector<spirits::AudioTag> tags)> setTags;
		/// An advisor's line stopped: its tags before `before` seconds fire on it, then are dropped
		std::function<void(int advisor, float before)> stopTags;
	};

	explicit AdvisorVoices(Audio audio);
	AdvisorVoices(Audio audio, Hooks hooks);

	/// The delay before an advisor's line starts, from how far across the screen it hovers (-1 the left edge, 1 the
	/// right): none inside 0.95 of the way to an edge, then a quarter of a second rising to at most half a second
	[[nodiscard]] static uint32_t SayDelayMs(float hoverX);

	/// The advisor is given a line to say after the delay for where it hovers
	void Say(int advisor, AdvisorLine line, bool onlyIfSilent, float hoverX);
	/// The advisor becomes the speaker and its line starts after the delay. While another line plays, nothing happens
	/// if `onlyIfSilent` and the advisor is talking, else that line is stopped. A line the bank does not have is not said.
	void SaySentence(int advisor, AdvisorLine line, bool onlyIfSilent, uint32_t delayMs);
	/// Once a frame, the good advisor first: a line whose delay is over starts, and whether each talks is looked at
	void Update();
	/// The advisor's line starts if its delay is over; the advisors' update asks this for each advisor at its point in
	/// the frame, before Update
	void UpdateSaySentence(int index);

	/// The speaker is waiting to start or still saying its line. A line that has finished is stopped.
	[[nodiscard]] bool IsTalking(int advisor);
	/// Talking, or stopped less than 200 ms ago
	[[nodiscard]] bool TalkingOrJustStopped(int advisor);
	/// How far through its line the speaker is: 0 while waiting to start, 1 for an advisor that is not speaking
	[[nodiscard]] float PercentageDone(int advisor);
	/// The advisor's line is stopped, or its start called off
	void StopSentence(int advisor);
	/// The line stopped and the advisor no longer counts as given one
	void Stop(int advisor);
	/// The advisor was given a line, until stopped
	[[nodiscard]] bool IsActive(int advisor) const { return _advisors.at(static_cast<size_t>(advisor)).active; }
	/// Either advisor was given a line and is talking or just stopped
	[[nodiscard]] bool AnyTalking();
	/// Who cuts an advisor short
	enum class InterruptedBy : uint8_t
	{
		/// A click cutting a text, or the dialogue changing hands
		Text,
		/// The player's Escape outside a cut scene
		Escape,
	};
	/// The advisor is cut short: one that is saying a line picks an interruption line, but stopping its line leaves it
	/// no longer the speaker, so the interruption is never heard. A text picks one of five lines; Escape picks one of
	/// eight other lines half the time, else one of the five
	void Interrupt(int advisor, InterruptedBy by = InterruptedBy::Text);

	/// Once a frame for an advisor whose body is updated, before its gestures: nullopt unless it is the speaker and a
	/// line has started. The line's time is the computer's clock since it started until the sound reports a play
	/// position, then that position; a line whose sound has not reported one half a second in is stopped. While the
	/// sound plays, the mouth's weights move towards the shape of the recording at that time.
	[[nodiscard]] std::optional<spirits::LipSyncFrame> ApplyLipSync(int advisor, float dt);
	/// The weights the advisor's mouth was last given
	[[nodiscard]] const audio::lip_sync::Key& GetLipSyncKey(int advisor) const
	{
		return _advisors.at(static_cast<size_t>(advisor)).key;
	}

	/// The advisor speaking, -1 for none
	[[nodiscard]] int GetSpeaker() const { return _speaker; }
	/// The line being said, sample 0 for none
	[[nodiscard]] AdvisorLine GetSentence() const { return _sentence; }

private:
	struct Advisor
	{
		AdvisorLine line;
		/// When the line is to start, 0 when not waiting
		uint32_t startTick {0};
		uint32_t lastTalkTick {0};
		bool active {false};
		/// The mouth's weights, which carry over from line to line
		audio::lip_sync::Key key {};
	};

	/// The recording of the line that started is kept and the speaker's tags built from its labels
	void KeepRecording(int advisor, AdvisorLine line);
	[[nodiscard]] uint32_t Now() const { return _audio.tickMs ? _audio.tickMs() : 0; }

	Audio _audio;
	Hooks _hooks;
	std::array<Advisor, k_Advisors> _advisors {};
	int _speaker {-1};
	AdvisorLine _sentence;
	/// When the last line started playing
	uint32_t _sentenceStartTick {0};
	/// The last line's recording, kept until the next one starts
	std::vector<int16_t> _samples;
	int _frames {0};
	int _sampleRate {0};
	float _duration {0.0f};
	/// The tag parser's last word, which carries over from one label to the next
	std::string _tagWord;
	std::vector<float> _spectrum;
};

} // namespace openblack::help
