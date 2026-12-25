/******************************************************************************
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
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// Creature mind files: what a creature has learnt, saved by the game as the player's creature and shared by players.
/// The file is a little-endian stream of 32-bit numbers, with a few bytes and 16-bit characters. Older versions leave out
/// or add a few fields; every field of a version is kept here so that a file read and written again is the same byte
/// for byte. Its sections, in order: the creature's species row, the name of the file it was saved as and the player
/// profile it belonged to (each lightly encrypted), the creature's name, a few counters, its 40 desires with their
/// sources, the examples its decision trees learnt from, its opinions of each action, what it has seen of actions and
/// miracles, how it sees the player, the actions and miracles it knows, its alignment, its stage of growing up, its body,
/// and from version 28 on its tattoo.
namespace openblack::creaturemind
{

enum class MindResult : uint8_t
{
	Success = 0,
	ErrCantOpen,
	/// The file ends before all its sections do
	ErrTruncated,
	/// Newer than the newest version known
	ErrUnsupportedVersion,
	/// A count is far beyond anything a mind holds, so the file isn't a mind file in this layout
	ErrBadCount,
	/// The species row is not one of the game's 17, as in the computer players' version 17 templates, which predate the
	/// row and which the game itself refuses to load
	ErrNotAMindFile,
	ErrCantWrite,
};

[[nodiscard]] std::string_view ResultToStr(MindResult result);

/// The newest version, which the game writes
constexpr uint32_t k_CurrentVersion = 33;
/// The game knows 17 species rows
constexpr uint32_t k_SpeciesRows = 17;
/// Creature Isle writes version 50 and knows 19 species rows: the Chicken (17) and the Crocodile (18) are new
constexpr uint32_t k_IsleVersion = 50;
constexpr uint32_t k_IsleSpeciesRows = 19;
/// In Creature Isle, a file of version 40 or later keeps the tyke mark and the place of the master. The reader of the
/// original Creature Isle sets the values of a new creature for an older file.
constexpr uint32_t k_IsleLinkVersion = 40;

/// The newest version and the species rows that a reader accepts, and the version that the game writes
struct MindLimits
{
	uint32_t newestVersion {k_CurrentVersion};
	uint32_t speciesRows {k_SpeciesRows};
	uint32_t writtenVersion {k_CurrentVersion};
	/// The base game gives the creature the fight health of the file. Creature Isle reads the value and does not use it.
	bool takesFightHealth {true};
	/// Creature Isle gives the creature the values of the fields of the later versions. The base game keeps them only in
	/// the file.
	bool takesIsleValues {false};
};
/// The base game reads files up to version 50, so that a player can bring a creature from Creature Isle, and it writes
/// version 50, so that the original Creature Isle reads its creatures (deviation 329). It refuses the two species of
/// Creature Isle. Creature Isle reads files up to version 50 with 19 species rows, and it writes version 50.
constexpr MindLimits k_BaseLimits {
    .newestVersion = k_IsleVersion, .speciesRows = k_SpeciesRows, .writtenVersion = k_IsleVersion};
constexpr MindLimits k_IsleLimits {.newestVersion = k_IsleVersion,
                                   .speciesRows = k_IsleSpeciesRows,
                                   .writtenVersion = k_IsleVersion,
                                   .takesFightHealth = false,
                                   .takesIsleValues = true};

/// The game's light encryption of the names in the header: each byte has the next number of the C library's random
/// sequence, seeded afresh for every name, added to it
void EncryptBlock(std::span<uint8_t> bytes);
void DecryptBlock(std::span<uint8_t> bytes);

/// Something one of a desire's sources measures, and the threshold past which it drives the desire
struct MindSource
{
	float value {0.0f};
	float threshold {1.0f};
	uint32_t type {0};
};

struct MindDesire
{
	/// Whether the creature's stage of growing up had brought the desire
	int32_t activated {0};
	float value {0.0f};
	float max {1.0f};
	/// The seconds the desire takes to grow by 1 with all its drive
	float increaseSeconds {1.0f};
	/// A number only versions before 7 have, and one only versions 6 to 9 have
	std::optional<float> before7;
	std::optional<float> from6To9;
	/// From version 9 on
	std::vector<MindSource> sources;
	/// A number after the sources that versions 9 to 14 have
	std::optional<int32_t> before15;
};

/// What the creature knew of something when it learnt from it: the kind of thing, where it was, and the values of its
/// attributes in the order the kind of thing lists them
struct MindBelief
{
	uint32_t type {0};
	/// Where it was, in the map's fixed point units
	int32_t x {0};
	int32_t z {0};
	std::vector<uint32_t> attributes;
};

/// One example a decision tree learns from: something the creature did a thing to or with, and the feedback for it
struct MindEpisode
{
	int32_t kind {0};
	int32_t desire {0};
	int32_t action {0};
	MindBelief belief;
	float feedback {0.0f};
};

/// The examples of one desire's decision tree: of which thing to act on (type 0) or which thing to use (type 1)
struct MindTree
{
	int32_t type {0};
	int32_t desire {0};
	/// The desire again, which the game writes twice
	int32_t desireAgain {0};
	std::vector<MindEpisode> episodes;
};

/// How often something has been seen, and when last or first, in game turns (the turn only from version 8 on)
struct MindSighting
{
	uint32_t count {0};
	std::optional<uint32_t> turn;
	/// From version 37 on, a third number of each action sighting, which only Creature Isle writes. Its meaning is not
	/// known.
	std::optional<uint32_t> third;
};

struct MindKnownAction
{
	uint32_t id {0};
	/// A number versions before 20 keep with each
	std::optional<uint32_t> before20;
};

/// The creature's body as the mind file keeps it. Names follow what each value is known to be, where it is.
struct MindPhysique
{
	/// The game turns it has lived, which its age follows
	uint32_t turns {0};
	/// Its age in game hours
	uint32_t age {0};
	float strength {0.0f};
	/// Its fatness, and the fatness its body shows, which follows it a little each turn
	float fatness {0.0f};
	float shownFatness {0.0f};
	/// Before version 14
	std::optional<float> before14;
	float energy {0.0f};
	/// From version 6 on
	std::optional<float> scratch;
	uint16_t flags {0};
	/// Six more values of the body, the second its exhaustion
	std::array<float, 6> needs {};
	/// From version 22 on: a number and the creature's size
	std::optional<int32_t> unknown3;
	std::optional<float> size;
	/// The drops of blood and the wounds on its skin, a word each
	std::vector<uint32_t> blood;
	std::vector<uint32_t> wounds;
};

/// From version 18 on, the music records of the player's creature: for each custom music track that it heard, the
/// track's number, when the track last started, how many feelings the record keeps and the feelings that are not 0,
/// numbered from 1
struct MindDatabaseEntry
{
	uint32_t id {0};
	/// Seconds since the start of 1970
	uint32_t time {0};
	int32_t count {0};
	struct Pair
	{
		int32_t number {0};
		float mood {0.0f};
		float fear {0.0f};
	};
	std::vector<Pair> pairs;
};

/// Three counts kept for each thing the creature learns, the third from version 31 on. The base game keeps 45 things,
/// and Creature Isle keeps 46.
struct MindLearningCount
{
	uint32_t a {0};
	uint32_t b {0};
	std::optional<uint32_t> c;
};

// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct MindFileData
{
	uint32_t version {k_CurrentVersion};
	uint32_t speciesRow {0};
	/// From version 40 on, a byte of the tattoo bits of the creature. Only Creature Isle writes it.
	std::optional<uint8_t> tattooBits;
	/// The file name it was saved as, decrypted, with its terminating zero
	std::vector<uint8_t> savedAs;
	/// The player profile's name, decrypted UTF-16 with its terminating zero
	std::vector<uint8_t> profile;
	std::u16string name;
	/// Counters of the creature (the last, from version 17 on, how far it is out of its mind)
	std::vector<uint32_t> counters;
	std::vector<MindDesire> desires;
	/// Five numbers versions 6 to 9 have after the desires
	std::optional<std::array<float, 5>> from6To9;
	/// Two trees per desire, which object to act on then which object to use
	int32_t treeDesireCount {0};
	std::vector<MindTree> trees;
	/// From version 12 on, the creature's opinion of each action, -1 to 1
	std::optional<std::vector<float>> opinions;
	/// Two numbers kept for each desire
	struct DesireMemory
	{
		float value {0.0f};
		uint32_t count {0};
	};
	std::vector<DesireMemory> desireMemories;
	/// The ordinary actions and the miracles it has seen
	std::vector<MindSighting> actionsSeen;
	std::vector<MindSighting> miraclesSeen;
	/// The game turns its player looked at it, which over the turns it has lived is the attention it has been paid
	uint32_t turnsLookedAt {0};
	float attitudeToPlayer {0.0f};
	/// From version 16 on, the desires it thinks the player has, and each kind of a village's desire
	std::optional<std::vector<float>> playerDesires;
	std::optional<std::vector<float>> townDesires;
	/// The ordinary actions and the miracles it knows
	std::array<std::vector<MindKnownAction>, 2> known;
	/// From version 23 on
	std::optional<uint32_t> unknown1;
	/// Before version 11 a list of numbers, after it the creature's alignment
	std::optional<std::vector<float>> before11;
	std::optional<float> alignment;
	uint32_t developmentTimer {0};
	int32_t developmentPhase {0};
	MindPhysique physique;
	std::optional<std::vector<MindDatabaseEntry>> database;
	/// From version 24 on
	std::optional<uint32_t> unknown2;
	/// From version 27 on, a word for each leash type by the number of the type: not 0 when the creature knows the
	/// leash. The first type is no leash.
	std::optional<std::array<uint32_t, 4>> leashWords;
	/// From version 28 on: eight numbers and the tattoo's bytes
	std::optional<std::array<uint32_t, 8>> tattooHeader;
	std::optional<std::vector<uint8_t>> tattoo;
	/// From version 29 on
	std::optional<std::vector<MindLearningCount>> learningCounts;
	/// From version 30 on, the fight health of the creature, which stays as its last fight left it; from version 32 on
	/// another value; from version 33 on two numbers
	std::optional<float> fightHealth;
	std::optional<float> unknown4;
	std::optional<std::array<int32_t, 2>> unknown5;
	/// The fields that only Creature Isle writes, from version 34 on. Each one has the version that brings it.
	/// - From version 35: whether a tyke follows its master, and the largest distance from its home.
	std::optional<uint32_t> follow;
	std::optional<float> homeDistance;
	/// - From version 34: whether the Anti-Spell and the Fast miracles are on the creature.
	std::optional<std::array<uint32_t, 2>> spellsOn;
	/// - From version 36: the navigation of the creature. From version 37: whether the creature can drop what it holds.
	std::optional<uint32_t> navigation;
	std::optional<uint32_t> canDrop;
	/// - From version 38: a number with a meaning that is not known.
	std::optional<uint32_t> unknown6;
	/// - From version 39: the byte of the tattoo bits again.
	std::optional<uint8_t> tattooBitsAgain;
	/// - From version 41: the creature uses only its right hand.
	std::optional<uint32_t> rightHandOnly;
	/// - From version 42: the game turn when the creature last cast the Fast miracle on itself before a long walk.
	/// - From version 43: a number with a meaning that is not known. From version 50: a float.
	std::optional<uint32_t> unknown7;
	std::optional<uint32_t> unknown8;
	std::optional<float> unknown9;
	/// Anything after the last section, kept so the file writes back the same
	std::vector<uint8_t> trailing;

	/// The saved-as name and profile as text
	[[nodiscard]] std::string SavedAsText() const;
	[[nodiscard]] std::u16string ProfileText() const;
};

/// The bytes of a file of this component, or none when the file cannot be opened. Only this component opens the
/// files: other code reads and writes them through the functions here.
[[nodiscard]] std::optional<std::vector<uint8_t>> ReadFileBytes(const std::filesystem::path& path);
/// Writes the bytes to the file at the path, in place of what it had
[[nodiscard]] bool WriteFileBytes(const std::filesystem::path& path, std::span<const uint8_t> bytes);

/// Which files have the two encrypted names (saved as, and the profile) after the species row
enum class MindNames
{
	/// Each file has the names. The game reads a file in this way when it loads a mind into a creature that it has, and
	/// when it loads a saved game.
	Always,
	/// Only a file of version 21 or later has the names. The game reads a file in this way when it makes a creature from
	/// a file: the player's creature from the profile, and the creature that a player brings into a network game.
	FromVersion21,
};

/// The most bytes that the saved-as name or the profile's name has in a file, its terminating zero included. A file
/// keeps each count in one byte.
constexpr size_t k_LongestNameBytes = 255;
/// The saved-as name (8-bit text with its terminating zero) cut so that it has k_LongestNameBytes or fewer. A longer
/// name keeps its first 254 bytes, less the start of a UTF-8 character that the cut divides, and a zero.
[[nodiscard]] std::vector<uint8_t> FitSavedAs(std::span<const uint8_t> savedAs);
/// The profile's name (UTF-16, low byte first, with its terminating zero) cut so that it has k_LongestNameBytes or
/// fewer. A longer name keeps its first 126 characters, less the first half of a character pair that the cut divides,
/// and a zero.
[[nodiscard]] std::vector<uint8_t> FitProfile(std::span<const uint8_t> profile);

/// Reads a mind file into data
[[nodiscard]] MindResult Read(std::span<const uint8_t> bytes, MindFileData& data, MindNames names = MindNames::Always,
                              MindLimits limits = k_BaseLimits);
[[nodiscard]] MindResult ReadFile(const std::filesystem::path& path, MindFileData& data, MindNames names = MindNames::Always,
                                  MindLimits limits = k_BaseLimits);
/// Writes the data as its version lays it out. The saved-as name and the profile's name go out cut by FitSavedAs and
/// FitProfile, so that each count holds the size of its name.
[[nodiscard]] std::vector<uint8_t> Write(const MindFileData& data);
[[nodiscard]] MindResult WriteFile(const std::filesystem::path& path, const MindFileData& data);

} // namespace openblack::creaturemind
