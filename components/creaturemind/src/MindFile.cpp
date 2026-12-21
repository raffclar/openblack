/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "MindFile.h"

#include <cstring>

#include <fstream>
#include <iterator>
#include <type_traits>

using namespace openblack::creaturemind;

namespace
{
/// The seed of the names' encryption
constexpr uint32_t k_CipherSeed = 0x913;
/// No count in a mind comes near this; beyond it the file is not laid out as a mind file
constexpr uint32_t k_MaxCount = 1u << 20;
/// The smallest tree in a file: its type, its desire two times and the count of its examples
constexpr uint64_t k_MinTreeBytes = 16;

/// The C library's random sequence the encryption adds
class CipherStream
{
public:
	[[nodiscard]] uint8_t Next()
	{
		_state = _state * 214013u + 2531011u;
		return static_cast<uint8_t>((_state >> 16) & 0x7fff);
	}

private:
	uint32_t _state {k_CipherSeed};
};

/// Walks a mind file's layout, reading values in or writing them out, so the two ways can't drift apart
class Stream
{
public:
	explicit Stream(std::span<const uint8_t> input)
	    : _input(input)
	    , _reading(true)
	{
	}
	explicit Stream(std::vector<uint8_t>& output)
	    : _output(&output)
	    , _reading(false)
	{
	}

	[[nodiscard]] bool Reading() const { return _reading; }
	[[nodiscard]] MindResult Result() const { return _result; }
	[[nodiscard]] bool Ok() const { return _result == MindResult::Success; }
	void Fail(MindResult result)
	{
		if (_result == MindResult::Success)
		{
			_result = result;
		}
	}
	[[nodiscard]] size_t Remaining() const { return _input.size() - _position; }

	template <typename T>
	    requires std::is_arithmetic_v<T>
	void Value(T& value)
	{
		if (!Ok())
		{
			return;
		}
		if (_reading)
		{
			if (Remaining() < sizeof(T))
			{
				Fail(MindResult::ErrTruncated);
				value = {};
				return;
			}
			std::memcpy(&value, _input.data() + _position, sizeof(T));
			_position += sizeof(T);
		}
		else
		{
			const auto at = _output->size();
			_output->resize(at + sizeof(T));
			std::memcpy(_output->data() + at, &value, sizeof(T));
		}
	}

	/// A count followed by that many entries: read, the vector takes the count; written, the count is its size
	template <typename Count, typename T, typename Each>
	void Counted(std::vector<T>& values, Each&& each)
	{
		auto count = static_cast<Count>(values.size());
		Value(count);
		if (!Ok())
		{
			return;
		}
		if (_reading)
		{
			if (static_cast<uint64_t>(count) > k_MaxCount)
			{
				Fail(MindResult::ErrBadCount);
				return;
			}
			// Each entry has one byte or more, so a count larger than the bytes that remain is a file that ends too
			// early. The check comes before the vector gets the memory.
			if (static_cast<uint64_t>(count) > Remaining())
			{
				Fail(MindResult::ErrTruncated);
				return;
			}
			values.assign(static_cast<size_t>(count), T {});
		}
		for (auto& value : values)
		{
			each(value);
			if (!Ok())
			{
				return;
			}
		}
	}

	/// A field only some versions have
	template <typename T, typename Each>
	void Optional(bool present, std::optional<T>& value, Each&& each)
	{
		if (!present)
		{
			if (_reading)
			{
				value.reset();
			}
			return;
		}
		if (_reading)
		{
			value.emplace();
		}
		else if (!value.has_value())
		{
			// Written at a version that has it, a missing field is written as nothing set
			T empty {};
			each(empty);
			return;
		}
		each(*value);
	}

	template <typename T>
	void Optional(bool present, std::optional<T>& value)
	{
		Optional(present, value, [this](T& v) { Value(v); });
	}

	void Rest(std::vector<uint8_t>& bytes)
	{
		if (_reading)
		{
			bytes.assign(_input.begin() + static_cast<std::ptrdiff_t>(_position), _input.end());
			_position = _input.size();
		}
		else
		{
			_output->insert(_output->end(), bytes.begin(), bytes.end());
		}
	}

private:
	std::span<const uint8_t> _input;
	std::vector<uint8_t>* _output {nullptr};
	size_t _position {0};
	bool _reading;
	MindResult _result {MindResult::Success};
};

/// A name kept as a byte count and its bytes, encrypted in the file and plain in the data
void EncryptedName(Stream& stream, std::vector<uint8_t>& plain)
{
	stream.Counted<uint8_t>(plain, [&stream](uint8_t& byte) { stream.Value(byte); });
	if (!stream.Ok())
	{
		return;
	}
	if (stream.Reading())
	{
		DecryptBlock(plain);
	}
}

void Belief(Stream& stream, MindBelief& belief)
{
	stream.Value(belief.type);
	stream.Value(belief.x);
	stream.Value(belief.z);
	stream.Counted<uint32_t>(belief.attributes, [&stream](uint32_t& value) { stream.Value(value); });
}

void Desire(Stream& stream, MindDesire& desire, uint32_t version)
{
	stream.Value(desire.activated);
	stream.Value(desire.value);
	stream.Value(desire.max);
	stream.Value(desire.increaseSeconds);
	stream.Optional(version < 7, desire.before7);
	stream.Optional(version > 5 && version < 10, desire.from6To9);
	if (version > 8)
	{
		stream.Counted<uint32_t>(desire.sources, [&stream](MindSource& source) {
			stream.Value(source.value);
			stream.Value(source.threshold);
			stream.Value(source.type);
		});
	}
	stream.Optional(version > 8 && version < 15, desire.before15);
}

/// The sightings of actions or of miracles. From version 37 on, each action sighting has a third number.
void Sightings(Stream& stream, std::vector<MindSighting>& sightings, uint32_t version, bool actions)
{
	stream.Counted<uint32_t>(sightings, [&stream, version, actions](MindSighting& sighting) {
		stream.Value(sighting.count);
		stream.Optional(version > 7, sighting.turn);
		stream.Optional(actions && version > 36, sighting.third);
	});
}

void Physique(Stream& stream, MindPhysique& body, uint32_t version)
{
	stream.Value(body.turns);
	stream.Value(body.age);
	stream.Value(body.strength);
	stream.Value(body.fatness);
	stream.Value(body.shownFatness);
	stream.Optional(version < 14, body.before14);
	stream.Value(body.energy);
	stream.Optional(version > 5, body.scratch);
	stream.Value(body.flags);
	for (auto& need : body.needs)
	{
		stream.Value(need);
	}
	stream.Optional(version > 21, body.unknown3);
	stream.Optional(version > 21, body.size);
	stream.Counted<uint32_t>(body.blood, [&stream](uint32_t& value) { stream.Value(value); });
	stream.Counted<uint32_t>(body.wounds, [&stream](uint32_t& value) { stream.Value(value); });
}

/// The music records are a list ended by an id of 0, each record's feelings a list ended by a number of 0
void Database(Stream& stream, std::vector<MindDatabaseEntry>& entries)
{
	if (stream.Reading())
	{
		entries.clear();
		while (stream.Ok())
		{
			uint32_t id = 0;
			stream.Value(id);
			if (id == 0 || !stream.Ok())
			{
				return;
			}
			auto& entry = entries.emplace_back();
			entry.id = id;
			stream.Value(entry.time);
			stream.Value(entry.count);
			while (stream.Ok())
			{
				int32_t number = 0;
				stream.Value(number);
				if (number == 0)
				{
					break;
				}
				auto& pair = entry.pairs.emplace_back();
				pair.number = number;
				stream.Value(pair.mood);
				stream.Value(pair.fear);
			}
			if (entries.size() > k_MaxCount)
			{
				stream.Fail(MindResult::ErrBadCount);
			}
		}
		return;
	}
	for (auto& entry : entries)
	{
		stream.Value(entry.id);
		stream.Value(entry.time);
		stream.Value(entry.count);
		for (auto& pair : entry.pairs)
		{
			stream.Value(pair.number);
			stream.Value(pair.mood);
			stream.Value(pair.fear);
		}
		int32_t end = 0;
		stream.Value(end);
	}
	uint32_t end = 0;
	stream.Value(end);
}

void Layout(Stream& stream, MindFileData& data, MindNames names, MindLimits limits)
{
	stream.Value(data.version);
	stream.Value(data.speciesRow);
	if (!stream.Ok())
	{
		return;
	}
	if (data.version > limits.newestVersion)
	{
		stream.Fail(MindResult::ErrUnsupportedVersion);
		return;
	}
	if (data.speciesRow >= limits.speciesRows)
	{
		stream.Fail(MindResult::ErrNotAMindFile);
		return;
	}
	const auto version = data.version;
	stream.Optional(version > 39, data.tattooBits);
	if (names == MindNames::Always || version > 20)
	{
		EncryptedName(stream, data.savedAs);
		EncryptedName(stream, data.profile);
	}
	{
		std::vector<char16_t> name(data.name.begin(), data.name.end());
		stream.Counted<uint32_t>(name, [&stream](char16_t& c) {
			auto value = static_cast<uint16_t>(c);
			stream.Value(value);
			c = static_cast<char16_t>(value);
		});
		data.name.assign(name.begin(), name.end());
	}
	// The counters aren't counted: there are six, and a seventh from version 17 on
	const size_t counters = version > 16 ? 7 : 6;
	if (stream.Reading())
	{
		data.counters.assign(counters, 0);
	}
	data.counters.resize(counters);
	for (auto& counter : data.counters)
	{
		stream.Value(counter);
	}
	stream.Counted<uint32_t>(data.desires, [&stream, version](MindDesire& desire) { Desire(stream, desire, version); });
	stream.Optional(version > 5 && version < 10, data.from6To9, [&stream](std::array<float, 5>& values) {
		for (auto& value : values)
		{
			stream.Value(value);
		}
	});

	// The trees are counted by desire, two to each
	if (stream.Reading())
	{
		stream.Value(data.treeDesireCount);
		if (data.treeDesireCount < 0 || static_cast<uint32_t>(data.treeDesireCount) > k_MaxCount)
		{
			stream.Fail(MindResult::ErrBadCount);
			return;
		}
		// Each tree has four words or more, so more trees than the bytes that remain can hold is a file that ends too
		// early. The check comes before the trees get the memory.
		if (static_cast<uint64_t>(data.treeDesireCount) * 2 * k_MinTreeBytes > stream.Remaining())
		{
			stream.Fail(MindResult::ErrTruncated);
			return;
		}
		data.trees.assign(static_cast<size_t>(data.treeDesireCount) * 2, MindTree {});
	}
	else
	{
		auto count = static_cast<int32_t>(data.trees.size() / 2);
		stream.Value(count);
	}
	for (auto& tree : data.trees)
	{
		stream.Value(tree.type);
		stream.Value(tree.desire);
		stream.Value(tree.desireAgain);
		stream.Counted<uint32_t>(tree.episodes, [&stream](MindEpisode& episode) {
			stream.Value(episode.kind);
			stream.Value(episode.desire);
			stream.Value(episode.action);
			Belief(stream, episode.belief);
			stream.Value(episode.feedback);
		});
		if (!stream.Ok())
		{
			return;
		}
	}
	stream.Optional(version > 11, data.opinions, [&stream](std::vector<float>& opinions) {
		stream.Counted<uint32_t>(opinions, [&stream](float& value) { stream.Value(value); });
	});

	// A pair of numbers for each desire, as many as there are desires
	if (stream.Reading())
	{
		data.desireMemories.assign(data.desires.size(), {});
	}
	data.desireMemories.resize(data.desires.size());
	for (auto& memory : data.desireMemories)
	{
		stream.Value(memory.value);
		stream.Value(memory.count);
	}
	Sightings(stream, data.actionsSeen, version, true);
	Sightings(stream, data.miraclesSeen, version, false);
	stream.Value(data.turnsLookedAt);
	stream.Value(data.attitudeToPlayer);
	const auto fixedFloats = [&stream](size_t count) {
		return [&stream, count](std::vector<float>& values) {
			values.resize(count);
			for (auto& value : values)
			{
				stream.Value(value);
			}
		};
	};
	stream.Optional(version > 15, data.playerDesires, fixedFloats(40));
	stream.Optional(version > 15, data.townDesires, fixedFloats(17));
	for (auto& known : data.known)
	{
		stream.Counted<uint32_t>(known, [&stream, version](MindKnownAction& action) {
			stream.Value(action.id);
			stream.Optional(version < 20, action.before20);
		});
	}
	stream.Optional(version > 22, data.unknown1);
	stream.Optional(version < 11, data.before11, [&stream](std::vector<float>& values) {
		stream.Counted<uint32_t>(values, [&stream](float& value) { stream.Value(value); });
	});
	stream.Optional(version >= 11, data.alignment);
	stream.Value(data.developmentTimer);
	stream.Value(data.developmentPhase);
	Physique(stream, data.physique, version);
	stream.Optional(version > 17, data.database,
	                [&stream](std::vector<MindDatabaseEntry>& entries) { Database(stream, entries); });
	stream.Optional(version > 23, data.unknown2);
	stream.Optional(version > 26, data.leashWords, [&stream](std::array<uint32_t, 4>& values) {
		for (auto& value : values)
		{
			stream.Value(value);
		}
	});
	stream.Optional(version > 27, data.tattooHeader, [&stream](std::array<uint32_t, 8>& values) {
		for (auto& value : values)
		{
			stream.Value(value);
		}
	});
	stream.Optional(version > 27, data.tattoo, [&stream](std::vector<uint8_t>& bytes) {
		stream.Counted<uint32_t>(bytes, [&stream](uint8_t& byte) { stream.Value(byte); });
	});
	stream.Optional(version > 28, data.learningCounts, [&stream, version](std::vector<MindLearningCount>& counts) {
		// The base game keeps 45 rows. Creature Isle, which writes the versions after 33, keeps 46.
		counts.resize(version > 33 ? 46 : 45);
		for (auto& count : counts)
		{
			stream.Value(count.a);
			stream.Value(count.b);
			stream.Optional(version > 30, count.c);
		}
	});
	stream.Optional(version > 29, data.fightHealth);
	stream.Optional(version > 31, data.unknown4);
	stream.Optional(version > 32, data.unknown5, [&stream](std::array<int32_t, 2>& values) {
		stream.Value(values[0]);
		stream.Value(values[1]);
	});
	// The fields of Creature Isle, in the order that it writes them
	stream.Optional(version > 34, data.follow);
	stream.Optional(version > 34, data.homeDistance);
	stream.Optional(version > 33, data.spellsOn, [&stream](std::array<uint32_t, 2>& values) {
		stream.Value(values[0]);
		stream.Value(values[1]);
	});
	stream.Optional(version > 35, data.navigation);
	stream.Optional(version > 36, data.canDrop);
	stream.Optional(version > 37, data.unknown6);
	stream.Optional(version > 38, data.tattooBitsAgain);
	stream.Optional(version > 40, data.rightHandOnly);
	stream.Optional(version > 41, data.unknown7);
	stream.Optional(version > 42, data.unknown8);
	stream.Optional(version > 49, data.unknown9);
	if (stream.Ok())
	{
		stream.Rest(data.trailing);
	}
}
} // namespace

std::string_view openblack::creaturemind::ResultToStr(MindResult result)
{
	switch (result)
	{
	case MindResult::Success:
		return "Success";
	case MindResult::ErrCantOpen:
		return "Can't open the file";
	case MindResult::ErrTruncated:
		return "The file ends early";
	case MindResult::ErrUnsupportedVersion:
		return "Newer version than known";
	case MindResult::ErrBadCount:
		return "A count is out of range";
	case MindResult::ErrNotAMindFile:
		return "Not a mind file the game can load";
	case MindResult::ErrCantWrite:
		return "Can't write the file";
	}
	return "Unknown";
}

void openblack::creaturemind::EncryptBlock(std::span<uint8_t> bytes)
{
	CipherStream cipher;
	for (auto& byte : bytes)
	{
		byte = static_cast<uint8_t>(byte + cipher.Next());
	}
}

void openblack::creaturemind::DecryptBlock(std::span<uint8_t> bytes)
{
	CipherStream cipher;
	for (auto& byte : bytes)
	{
		byte = static_cast<uint8_t>(byte - cipher.Next());
	}
}

std::string MindFileData::SavedAsText() const
{
	std::string text(savedAs.begin(), savedAs.end());
	text.resize(strnlen(text.c_str(), text.size()));
	return text;
}

std::u16string MindFileData::ProfileText() const
{
	std::u16string text;
	for (size_t i = 0; i + 1 < profile.size(); i += 2)
	{
		const auto c = static_cast<char16_t>(profile[i] | (profile[i + 1] << 8));
		if (c == 0)
		{
			break;
		}
		text.push_back(c);
	}
	return text;
}

MindResult openblack::creaturemind::Read(std::span<const uint8_t> bytes, MindFileData& data, MindNames names, MindLimits limits)
{
	data = {};
	Stream stream(bytes);
	Layout(stream, data, names, limits);
	return stream.Result();
}

std::optional<std::vector<uint8_t>> openblack::creaturemind::ReadFileBytes(const std::filesystem::path& path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		return std::nullopt;
	}
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	if (file.bad())
	{
		return std::nullopt;
	}
	return bytes;
}

bool openblack::creaturemind::WriteFileBytes(const std::filesystem::path& path, std::span<const uint8_t> bytes)
{
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	if (!file)
	{
		return false;
	}
	file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	return static_cast<bool>(file);
}

MindResult openblack::creaturemind::ReadFile(const std::filesystem::path& path, MindFileData& data, MindNames names,
                                             MindLimits limits)
{
	const auto bytes = ReadFileBytes(path);
	if (!bytes.has_value())
	{
		return MindResult::ErrCantOpen;
	}
	return Read(*bytes, data, names, limits);
}

std::vector<uint8_t> openblack::creaturemind::FitSavedAs(std::span<const uint8_t> savedAs)
{
	if (savedAs.size() <= k_LongestNameBytes)
	{
		return {savedAs.begin(), savedAs.end()};
	}
	auto kept = savedAs.first(k_LongestNameBytes - 1);
	// Remove the bytes of a UTF-8 character that the cut divides: the start byte and the continuation bytes before
	// the cut
	constexpr uint8_t k_TopTwoBits = 0xC0;
	constexpr uint8_t k_Continuation = 0x80;
	size_t end = kept.size();
	while (end > 0 && (kept[end - 1] & k_TopTwoBits) == k_Continuation)
	{
		--end;
	}
	if (end > 0 && (kept[end - 1] & k_TopTwoBits) == k_TopTwoBits)
	{
		const auto start = kept[end - 1];
		const size_t length = (start & 0xE0) == 0xC0 ? 2 : (start & 0xF0) == 0xE0 ? 3 : 4;
		if (kept.size() - (end - 1) < length)
		{
			kept = kept.first(end - 1);
		}
	}
	std::vector<uint8_t> fitted(kept.begin(), kept.end());
	fitted.push_back(0);
	return fitted;
}

std::vector<uint8_t> openblack::creaturemind::FitProfile(std::span<const uint8_t> profile)
{
	if (profile.size() <= k_LongestNameBytes)
	{
		return {profile.begin(), profile.end()};
	}
	// Two bytes for each character, and two for the terminating zero
	constexpr size_t k_LongestCharacters = (k_LongestNameBytes - 2) / 2;
	auto kept = profile.first(k_LongestCharacters * 2);
	// Remove the first half of a character pair that the cut divides
	constexpr uint8_t k_HighByteMask = 0xFC;
	constexpr uint8_t k_FirstHalf = 0xD8;
	if ((kept.back() & k_HighByteMask) == k_FirstHalf)
	{
		kept = kept.first(kept.size() - 2);
	}
	std::vector<uint8_t> fitted(kept.begin(), kept.end());
	fitted.insert(fitted.end(), {0, 0});
	return fitted;
}

std::vector<uint8_t> openblack::creaturemind::Write(const MindFileData& data)
{
	std::vector<uint8_t> bytes;
	auto copy = data;
	// Each name has a count of one byte, so a longer name goes out cut. No file has a count that does not agree with
	// its name.
	copy.savedAs = FitSavedAs(copy.savedAs);
	copy.profile = FitProfile(copy.profile);
	// The names go out encrypted
	EncryptBlock(copy.savedAs);
	EncryptBlock(copy.profile);
	Stream stream(bytes);
	// Each version that a game writes goes out as its layout has it
	Layout(stream, copy, MindNames::Always, k_IsleLimits);
	return bytes;
}

MindResult openblack::creaturemind::WriteFile(const std::filesystem::path& path, const MindFileData& data)
{
	return WriteFileBytes(path, Write(data)) ? MindResult::Success : MindResult::ErrCantWrite;
}
