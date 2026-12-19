/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// help::AdvisorVoices (src/Help/AdvisorVoices.h): which advisor speaks, the delay before its line, talking and just
// stopped, and being cut short, with the sound and the clock faked by the test.

#include <cmath>
#include <cstdint>

#include <numbers>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "Help/AdvisorVoices.h"

using namespace openblack::help;

namespace
{
constexpr int k_Good = 0;
constexpr int k_Evil = 1;

/// A line of the advisors' bank
AdvisorLine Line(uint32_t sample)
{
	return {.sample = sample};
}

struct Fixture
{
	uint32_t lines {100};
	/// The lines of the bank of the advisors of the isle
	uint32_t isleLines {0};
	/// The bank of each line that started
	std::vector<openblack::audio::SpeechBank> startedBanks;
	uint32_t now {1000};
	std::set<uint32_t> playing;
	float done {0.5f};
	std::vector<uint32_t> started;
	std::vector<uint32_t> stopped;
	std::vector<int32_t> rands;
	uint32_t randResult = 0;
	int64_t positionMs {-1};
	std::optional<AdvisorVoices::Recording> recording;
	/// The advisor and the tags each line started with
	std::vector<std::pair<int, std::vector<openblack::help::spirits::AudioTag>>> tagSets;
	/// The advisor and the time limit of each line stopping
	std::vector<std::pair<int, float>> tagStops;
	AdvisorVoices voices;

	Fixture()
	    : voices(MakeAudio(), MakeHooks())
	{
	}

	AdvisorVoices::Hooks MakeHooks()
	{
		AdvisorVoices::Hooks hooks;
		hooks.setTags = [this](int advisor, std::vector<openblack::help::spirits::AudioTag> tags) {
			tagSets.emplace_back(advisor, std::move(tags));
		};
		hooks.stopTags = [this](int advisor, float before) { tagStops.emplace_back(advisor, before); };
		return hooks;
	}

	AdvisorVoices::Audio MakeAudio()
	{
		AdvisorVoices::Audio audio;
		audio.lineCount = [this](openblack::audio::SpeechBank bank) {
			return bank == openblack::audio::SpeechBank::IsleHelpSprites ? isleLines : lines;
		};
		audio.start = [this](AdvisorLine line) {
			started.push_back(line.sample);
			startedBanks.push_back(line.bank);
			playing.insert(line.sample);
			return true;
		};
		audio.isPlaying = [this](AdvisorLine line) { return playing.contains(line.sample); };
		audio.percentageDone = [this](AdvisorLine) { return done; };
		audio.stop = [this](AdvisorLine line) {
			stopped.push_back(line.sample);
			playing.erase(line.sample);
		};
		audio.tickMs = [this]() { return now; };
		audio.localRand = [this](int32_t n) {
			rands.push_back(n);
			return randResult;
		};
		audio.recording = [this](AdvisorLine) { return recording; };
		audio.playPositionMs = [this](AdvisorLine) { return positionMs; };
		return audio;
	}
};

/// Two seconds of a 550 Hz tone at 22050 Hz, labelled with two gestures
AdvisorVoices::Recording ToneRecording()
{
	AdvisorVoices::Recording recording;
	recording.sampleRate = 22050;
	recording.samples.resize(2 * 22050);
	for (size_t i = 0; i < recording.samples.size(); ++i)
	{
		const double phase = 2.0 * std::numbers::pi * 550.0 * static_cast<double>(i) / 22050.0;
		recording.samples[i] = static_cast<int16_t>(std::lround(std::sin(phase) * 16000.0));
	}
	recording.labels = std::vector<openblack::help::spirits::TagLabel> {{"[TE sad]", 0.5f}, {"[TA pray]", 1.0f}};
	return recording;
}
} // namespace

TEST(AdvisorVoices, DelayNearTheEdges)
{
	EXPECT_EQ(AdvisorVoices::SayDelayMs(0.0f), 0u);
	EXPECT_EQ(AdvisorVoices::SayDelayMs(0.9f), 0u);
	EXPECT_EQ(AdvisorVoices::SayDelayMs(-0.9f), 0u);
	EXPECT_EQ(AdvisorVoices::SayDelayMs(0.95f), 250u);
	EXPECT_EQ(AdvisorVoices::SayDelayMs(-1.0f), 262u);
	EXPECT_EQ(AdvisorVoices::SayDelayMs(1.95f), 500u);
	EXPECT_EQ(AdvisorVoices::SayDelayMs(5.0f), 500u);
}

TEST(AdvisorVoices, ALineStartsAtOnceInTheMiddle)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	EXPECT_EQ(f.started, (std::vector<uint32_t> {7}));
	EXPECT_EQ(f.voices.GetSpeaker(), k_Good);
	EXPECT_EQ(f.voices.GetSentence().sample, 7u);
	EXPECT_TRUE(f.voices.IsActive(k_Good));
	EXPECT_TRUE(f.voices.IsTalking(k_Good));
	EXPECT_FALSE(f.voices.IsTalking(k_Evil));
	EXPECT_FLOAT_EQ(f.voices.PercentageDone(k_Good), 0.5f);
	EXPECT_FLOAT_EQ(f.voices.PercentageDone(k_Evil), 1.0f);
}

TEST(AdvisorVoices, ALineAtTheEdgeWaitsItsDelay)
{
	Fixture f;
	f.voices.Say(k_Evil, Line(9), false, 1.0f);
	EXPECT_TRUE(f.started.empty());
	// Waiting counts as talking, and nothing of it is done
	EXPECT_TRUE(f.voices.IsTalking(k_Evil));
	EXPECT_FLOAT_EQ(f.voices.PercentageDone(k_Evil), 0.0f);
	f.now += 261;
	f.voices.Update();
	EXPECT_TRUE(f.started.empty());
	f.now += 1;
	f.voices.Update();
	EXPECT_EQ(f.started, (std::vector<uint32_t> {9}));
}

TEST(AdvisorVoices, LinesTheBankLacksAreNotSaid)
{
	Fixture f;
	f.lines = 5;
	f.voices.Say(k_Good, Line(6), false, 0.0f);
	f.voices.Say(k_Good, Line(0), false, 0.0f);
	EXPECT_TRUE(f.started.empty());
	EXPECT_EQ(f.voices.GetSentence().sample, 0u);
	// It still became the speaker
	EXPECT_EQ(f.voices.GetSpeaker(), k_Good);
}

TEST(AdvisorVoices, TheNewSpeakerStopsTheOther)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.voices.Say(k_Evil, Line(8), false, 0.0f);
	EXPECT_EQ(f.stopped, (std::vector<uint32_t> {7}));
	EXPECT_EQ(f.started, (std::vector<uint32_t> {7, 8}));
	EXPECT_EQ(f.voices.GetSentence().sample, 8u);
	// Stopping the other's line leaves no speaker, as in the original, so neither counts as talking
	EXPECT_EQ(f.voices.GetSpeaker(), -1);
	EXPECT_FALSE(f.voices.IsTalking(k_Good));
	EXPECT_FALSE(f.voices.IsTalking(k_Evil));
}

TEST(AdvisorVoices, OnlyIfSilentWaitsForItsOwnLine)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.voices.Say(k_Good, Line(8), true, 0.0f);
	EXPECT_EQ(f.started, (std::vector<uint32_t> {7}));
	EXPECT_EQ(f.voices.GetSentence().sample, 7u);
	// Once its line is over the next one is said
	f.playing.clear();
	f.voices.Say(k_Good, Line(8), true, 0.0f);
	EXPECT_EQ(f.started, (std::vector<uint32_t> {7, 8}));
}

TEST(AdvisorVoices, AFinishedLineIsStoppedAndJustStoppedLasts200Ms)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	EXPECT_TRUE(f.voices.TalkingOrJustStopped(k_Good));
	EXPECT_TRUE(f.voices.AnyTalking());
	f.playing.clear();
	f.now += 199;
	EXPECT_FALSE(f.voices.IsTalking(k_Good));
	EXPECT_EQ(f.stopped, (std::vector<uint32_t> {7}));
	EXPECT_EQ(f.voices.GetSpeaker(), -1);
	EXPECT_TRUE(f.voices.TalkingOrJustStopped(k_Good));
	EXPECT_TRUE(f.voices.AnyTalking());
	f.now += 1;
	EXPECT_FALSE(f.voices.TalkingOrJustStopped(k_Good));
	EXPECT_FALSE(f.voices.AnyTalking());
}

TEST(AdvisorVoices, StoppedAdvisorsDoNotCountAsTalking)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.voices.Stop(k_Good);
	EXPECT_FALSE(f.voices.IsActive(k_Good));
	EXPECT_FALSE(f.voices.AnyTalking());
	EXPECT_EQ(f.stopped, (std::vector<uint32_t> {7}));
}

TEST(AdvisorVoices, StoppingBeforeTheStartCallsItOff)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 1.0f);
	f.voices.StopSentence(k_Good);
	f.now += 1000;
	f.voices.Update();
	EXPECT_TRUE(f.started.empty());
}

TEST(AdvisorVoices, InterruptDrawsOneLineAndStops)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.voices.Interrupt(k_Evil);
	EXPECT_TRUE(f.rands.empty());
	f.voices.Interrupt(k_Good);
	EXPECT_EQ(f.rands, (std::vector<int32_t> {5}));
	EXPECT_EQ(f.stopped, (std::vector<uint32_t> {7}));
	EXPECT_FALSE(f.voices.IsActive(k_Good));
	// The interruption line is never heard
	EXPECT_EQ(f.started, (std::vector<uint32_t> {7}));
	// A silent advisor is not interrupted
	f.voices.Interrupt(k_Good);
	EXPECT_EQ(f.rands.size(), 1u);
}

TEST(AdvisorVoices, EscapePicksAmongEightOtherLinesHalfTheTime)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.voices.Interrupt(k_Good, openblack::help::AdvisorVoices::InterruptedBy::Escape);
	EXPECT_EQ(f.rands, (std::vector<int32_t> {2, 8}));
	EXPECT_FALSE(f.voices.IsActive(k_Good));
	EXPECT_EQ(f.started, (std::vector<uint32_t> {7}));
}

TEST(AdvisorVoices, EscapeOtherwisePicksAmongTheFiveLines)
{
	Fixture f;
	f.randResult = 1;
	f.voices.Say(k_Evil, Line(9), false, 0.0f);
	f.voices.Interrupt(k_Evil, openblack::help::AdvisorVoices::InterruptedBy::Escape);
	EXPECT_EQ(f.rands, (std::vector<int32_t> {2, 5}));
	EXPECT_FALSE(f.voices.IsActive(k_Evil));
}

TEST(AdvisorVoices, NoLipSyncUnlessSayingALine)
{
	Fixture f;
	EXPECT_FALSE(f.voices.ApplyLipSync(k_Good, 0.016f).has_value());
	// Waiting for its delay, the advisor talks but has no line yet
	f.voices.Say(k_Good, Line(7), false, 1.0f);
	EXPECT_TRUE(f.voices.IsTalking(k_Good));
	EXPECT_FALSE(f.voices.ApplyLipSync(k_Good, 0.016f).has_value());
	f.now += 300;
	f.voices.Update();
	EXPECT_TRUE(f.voices.ApplyLipSync(k_Good, 0.016f).has_value());
	// Only the speaker
	EXPECT_FALSE(f.voices.ApplyLipSync(k_Evil, 0.016f).has_value());
}

TEST(AdvisorVoices, TheLinesTimeIsTheClockUntilThePlayPosition)
{
	Fixture f;
	f.recording = ToneRecording();
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.now += 250;
	auto frame = f.voices.ApplyLipSync(k_Good, 0.016f);
	ASSERT_TRUE(frame.has_value());
	EXPECT_FLOAT_EQ(frame->time, 0.25f);
	EXPECT_FALSE(frame->playing);
	EXPECT_EQ(frame->weights[1], 0.0f);
	f.positionMs = 1200;
	frame = f.voices.ApplyLipSync(k_Good, 0.016f);
	ASSERT_TRUE(frame.has_value());
	EXPECT_FLOAT_EQ(frame->time, 1.2f);
	EXPECT_TRUE(frame->playing);
	// The tone moves the middle mouth shape first
	EXPECT_GT(frame->weights[1], 0.0f);
	EXPECT_EQ(frame->weights, f.voices.GetLipSyncKey(k_Good).weights);
}

TEST(AdvisorVoices, ALineThatNeverPlaysIsStoppedAfterHalfASecond)
{
	Fixture f;
	f.recording = ToneRecording();
	f.voices.Say(k_Evil, Line(7), false, 0.0f);
	f.now += 500;
	ASSERT_TRUE(f.voices.ApplyLipSync(k_Evil, 0.016f).has_value());
	EXPECT_TRUE(f.stopped.empty());
	f.now += 1;
	const auto frame = f.voices.ApplyLipSync(k_Evil, 0.016f);
	// The frame still carries the time, but the line stopped and its tags were let go
	ASSERT_TRUE(frame.has_value());
	EXPECT_EQ(f.stopped, (std::vector<uint32_t> {7}));
	ASSERT_EQ(f.tagStops.size(), 1u);
	EXPECT_EQ(f.tagStops[0].first, k_Evil);
	EXPECT_FLOAT_EQ(f.tagStops[0].second, 2.0f + 100.0f);
	EXPECT_FALSE(f.voices.ApplyLipSync(k_Evil, 0.016f).has_value());
}

TEST(AdvisorVoices, ALineStartsWithTheTagsOfItsLabels)
{
	Fixture f;
	f.recording = ToneRecording();
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	ASSERT_EQ(f.tagSets.size(), 1u);
	EXPECT_EQ(f.tagSets[0].first, k_Good);
	ASSERT_EQ(f.tagSets[0].second.size(), 2u);
	EXPECT_FLOAT_EQ(f.tagSets[0].second[0].time, 0.5f);
	EXPECT_EQ(f.tagSets[0].second[1].action, 1);
	// A label with a mistake leaves the whole line without tags, as does a recording without tag data
	f.recording->labels = std::vector<openblack::help::spirits::TagLabel> {{"[TE sad]", 0.5f}, {"[TA pray", 1.0f}};
	f.voices.Say(k_Good, Line(8), false, 0.0f);
	ASSERT_EQ(f.tagSets.size(), 2u);
	EXPECT_TRUE(f.tagSets[1].second.empty());
	f.recording->labels.reset();
	f.voices.Say(k_Good, Line(9), false, 0.0f);
	ASSERT_EQ(f.tagSets.size(), 3u);
	EXPECT_TRUE(f.tagSets[2].second.empty());
	// Each new line stopped the one before, letting its tags go
	EXPECT_EQ(f.tagStops.size(), 2u);
}

TEST(AdvisorVoices, OnlyTheSpeakersStopLetsTagsGo)
{
	Fixture f;
	f.voices.Say(k_Good, Line(7), false, 0.0f);
	f.voices.StopSentence(k_Evil);
	EXPECT_TRUE(f.tagStops.empty());
	f.voices.StopSentence(k_Good);
	ASSERT_EQ(f.tagStops.size(), 1u);
	// Without a recording the line has no length
	EXPECT_FLOAT_EQ(f.tagStops[0].second, 100.0f);
}

TEST(AdvisorVoices, ALineOfTheIsleIsCountedAndPlayedFromItsBank)
{
	using openblack::audio::SpeechBank;
	Fixture f;
	f.lines = 5;
	f.isleLines = 300;
	// Sample 268 is beyond the advisors' bank, but in the bank of the advisors of the isle
	f.voices.Say(k_Good, {.bank = SpeechBank::IsleHelpSprites, .sample = 268}, false, 0.0f);
	EXPECT_EQ(f.started, (std::vector<uint32_t> {268}));
	EXPECT_EQ(f.startedBanks, (std::vector<SpeechBank> {SpeechBank::IsleHelpSprites}));
	EXPECT_EQ(f.voices.GetSentence(), (AdvisorLine {.bank = SpeechBank::IsleHelpSprites, .sample = 268}));
	// The same number in the advisors' bank is beyond its count, so it is not said
	f.voices.Say(k_Good, Line(268), false, 0.0f);
	EXPECT_EQ(f.started, (std::vector<uint32_t> {268}));
	EXPECT_EQ(f.stopped, (std::vector<uint32_t> {268}));
}
