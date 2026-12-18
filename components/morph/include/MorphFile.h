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
#include <string>
#include <vector>

namespace openblack::morph
{

enum class MorphResult : uint8_t
{
	Success = 0,
	ErrCantOpen,
	ErrFileTooSmall,
	ErrSpecFileCantOpen,
	ErrSpecFileVersionMismatch,
	ErrSpecFileAnimationsBeforeCategories,
};

std::string_view ResultToStr(MorphResult result);

struct MorphHeader
{
	uint32_t unknown0x0; // TODO(#458): is 0 for hands and 21 for creatures
	uint32_t specFileVersion;
	uint32_t binaryVersion;
	std::array<char, 0x20> baseMeshName;
	std::array<std::array<char, 0x20>, 6> variantMeshNames;
};
static_assert(sizeof(MorphHeader) == 0xec);

struct AnimationHeader
{
	/// Length in milliseconds. A cycle (type C) spends it on every frame including the wrap back to the first, a
	/// pose range (type L) spans it from the first frame to the last.
	uint32_t duration;
	/// 1 for cycles (type C), 0 for pose ranges (type L)
	uint32_t looping;
	/// The stride length over the duration, in mesh units a millisecond, for information only
	float strideRate;
	/// How far the root moves over one cycle, the length of the displacement below: a walk's or run's stride
	float strideLength;
	/// Where the root ends up after one cycle, in the mesh's units and space, where ahead is -z
	std::array<float, 3> displacement;
	uint32_t frameCount;
	uint32_t meshBoneCount;
	uint32_t rotatedJointCount;
	uint32_t translatedJointCount;
};
static_assert(sizeof(AnimationHeader) == 0x2c);

struct HairHeader
{
	/// What the species is to its sound bank: the object key its voice is looked up by (the values of the game's
	/// Data/SoundObject.h, such as 3 for the ape and 5 for the tiger)
	uint32_t soundObject;
	uint32_t hairGroupCount;
};
static_assert(sizeof(HairHeader) == 0x8);

/// How a hair group looks at one end of the evil to good axis, or in the middle
struct HairGroupVariant
{
	/// The strands' colour, 0 to 255 a channel
	int32_t red;
	int32_t green;
	int32_t blue;
	/// How long a strand is, in units of the creature's hair scale
	float length;
	/// With the length, how much of its speed a strand keeps over a second: (damping * length) squared
	float damping;
	/// How hard each segment springs back in line with the one before it
	float stiffness;
	/// How wide a strand is drawn, and how far its root is sunk into the body, in units of the hair scale
	float thickness;
};
static_assert(sizeof(HairGroupVariant) == 0x1c);

struct HairGroupHeader
{
	uint32_t segmentsVersion;
	uint32_t hairCount;
	/// The points each strand is simulated and drawn with, its root first
	uint32_t segmentCount;
	/// 1 when the strands are drawn with the hair texture, otherwise in their colour alone
	uint32_t mappingIndex;
	/// Neutral, evil and good
	std::array<HairGroupVariant, 3> variants;
};
static_assert(sizeof(HairGroupHeader) == 0x64);

/// A point on a triangle of the base mesh's first submesh, which follows the mesh as it is morphed and posed
struct MeshIntersect
{
	/// The primitive of the submesh the triangle is in
	uint32_t primitive;
	/// The triangle's vertices, counted in the primitive
	std::array<uint32_t, 3> vertices;
	/// The vertex group, counted in the primitive, of each of the triangle's vertices, whose bone moves it
	std::array<uint32_t, 3> vertexGroups;
	/// How far the point is from the first vertex towards the second and towards the third
	float u;
	float v;
};
static_assert(sizeof(MeshIntersect) == 0x24);

/// One strand of a hair group, rooted on a triangle of the body
struct Hair
{
	/// Bit 0: the strand grows out turned from the surface by its angles, rather than straight out of it
	uint32_t flags;
	MeshIntersect intersection;
	/// For neutral, evil and good, the x, y and z angles in radians the strand is turned by, combined y, x then z, in
	/// the space of the bones that move its triangle
	std::array<std::array<float, 3>, 3> angles;
};
static_assert(sizeof(Hair) == 0x4c);

/// Something that happens at a moment of an animation of the base set: a sound, or a tuft of hair shown or hidden
struct ExtraData
{
	/// 0 for a sound from the species' own bank (its voice), 1 to show (mode 0) or hide a hair group, 2 for a sound from
	/// the bank all creatures share (footsteps, blows, snores)
	uint32_t type;
	/// When it happens, in milliseconds from the start of the animation
	uint32_t frame;
	/// The sound's action key (the values of the game's Data/SoundAction.h), or the hair group
	uint32_t action;
	/// 0 plays the sound, 1 stops it and 2 lets its loop run out; for a hair group, 0 shows it
	uint32_t mode;
};
static_assert(sizeof(ExtraData) == 0x10);

enum class AnimationType : char
{
	// TODO(#466): figure out types and their functions and convert, remove char underlying type
};

struct AnimationDesc
{
	std::string name;
	AnimationType type;
};

struct AnimationSetDesc
{
	std::string name;
	std::vector<AnimationDesc> animations;
};

struct AnimationSpecs
{
	std::filesystem::path path;
	uint32_t version;
	std::vector<AnimationSetDesc> animationSets;
};

struct AnimationFrame
{
	std::vector<std::array<float, 3>> eulerAngles;
	std::vector<std::array<float, 3>> translations;
};

struct Animation
{
	std::string name;    ///< Name from the spec file (e.g. "Cwiggle")
	std::string setName; ///< Animation set from the spec file (e.g. "standard")
	AnimationHeader header;
	std::vector<uint32_t> rotatedJointIndices;
	std::vector<uint32_t> translatedJointIndices;
	std::vector<AnimationFrame> keyframes;
};

struct HairGroup
{
	HairGroupHeader header;
	std::vector<Hair> hairs;
};

/// Where a creature's eyes sit on its body, from the creature block of a .cbn file
struct CreatureEyes
{
	struct Point
	{
		MeshIntersect intersect;
		bool enabled;
		/// How far the point is sunk into the body along the triangle's normal
		float depth;
	};
	/// How big the eyes are for the species
	float scale;
	/// The left and right eyes, then the points the left and right eyelids are turned towards
	std::array<Point, 4> points;
	/// The eyelids' angles, in units of pi, as [mode][k]: open, closed, and the base the lid follows the pupil from.
	/// Only k = 1 is used.
	std::array<std::array<float, 3>, 3> lidAngles;
};

/// The bones a creature acts with and the moments of its object animations, from the creature block of a .cbn file.
/// Bones are counted in the base mesh; the left side's are the mirrors of these. Times are in milliseconds from the
/// start of the animation they belong to. Fields a file's version lacks are -1.
struct CreatureActionPoints
{
	int32_t rightHand {-1};
	int32_t rightFoot {-1};
	int32_t rightArmpit {-1};
	int32_t belly {-1};
	int32_t head {-1};
	/// A bone whose use isn't known
	int32_t unknownBone {-1};
	/// The bottom, between the back legs
	int32_t groin {-1};
	/// The bone a leash is tied to, at the collar; and the right eye, the bone the game scales as the eyes (the left eye
	/// is its mirror)
	int32_t leashBone {-1};
	int32_t rightEye {-1};
	/// When the reaching hand takes hold of what it picks up
	int32_t pickUpTime {-1};
	/// When the reaching hand takes what the player's hand gives it, and when the catching hand closes
	std::array<int32_t, 2> catchTimes {-1, -1};
	/// When the pointing arm gets to its point and holds there
	int32_t pointTime {-1};
	/// When a blow of a destroying animation lands
	int32_t destroyTime {-1};
	/// When what is held leaves the hand: tossed away, eaten, thrown and put down
	int32_t discardTime {-1};
	int32_t eatTime {-1};
	int32_t throwTime {-1};
	/// In the creature files of Creature Isle (version 23), a moment that follows the throw. Its use is not known. The
	/// bowl is the only new animation, thus it is possibly the moment that the bowl lets go.
	int32_t bowlTime {-1};
	int32_t putDownTime {-1};
	/// When the foot meets what it kicks
	int32_t kickTime {-1};
	/// The moment of a kiss in the high and the low kiss animations, where the lips meet
	int32_t kissTime {-1};
};

/// A place on a creature's body a tattoo can be painted, from the creature block of a .cbn file
struct TattooSite
{
	/// Whether the species can have a tattoo there
	bool enabled;
	/// The tattoo's centre in texels of the skin, and which of the base mesh's skins, in the order the mesh lists them
	uint8_t u;
	uint8_t v;
	uint8_t skin;
	/// How wide the tattoo is, a fraction of the skin's width
	float size;
	/// Whether the design is flipped left to right, after it is turned
	bool mirror;
	/// How many quarter turns the design is turned by, 0 to 3
	uint32_t rotation;
};
/// A creature file has eight places for tattoos. From version 22, the file gives the count, and it can have twelve.
constexpr size_t k_BaseTattooSiteCount = 8;
constexpr size_t k_MostTattooSites = 12;
using TattooSites = std::array<TattooSite, k_MostTattooSites>;

/// What the creature block of a .cbn file holds for each of a creature's twelve fight blows, in the order of the blow
/// animations
struct CreatureBlow
{
	/// When the blow lands, in milliseconds from the start of its animation
	int32_t landTime {-1};
	/// The bone that strikes, counted in the creature's meshes
	int32_t strikingBone {-1};
	/// The type of wound the blow leaves, 0 to 2; -1 in files of a version that lacks it
	int32_t woundType {-1};
};
using CreatureBlows = std::array<CreatureBlow, 12>;

/// What a tattoo site holds that the parsed fields leave out, so that a file is written back as it was read
struct TattooSiteRaw
{
	/// The four bytes of the packed place: the centre's two texels, then the skin in the top two bits of the third byte
	/// with six bits that are kept as they were, then a byte that is kept as it was
	std::array<uint8_t, 4> packed {};
	/// Whether the site is there, as stored. A value that is not 0 or 1 also means that it is there.
	uint32_t enabled {0};
	/// The flip and the turn as stored, of which the parsed fields hold the low part
	uint32_t mirror {0};
	uint32_t rotation {0};
};

/**
  This class is used to read the Creature block of CBN and the Hand block of HBN files.
 */
class MorphFile
{
protected:
	/// True when a file has been loaded
	bool _isLoaded {false};

	MorphHeader _header;
	AnimationSpecs _animationSpecs;
	std::vector<Animation> _baseAnimation;
	/// For every animation of the spec file in order, its index in _baseAnimation or -1 when the file has none
	std::vector<int32_t> _baseAnimationIndices;
	std::array<std::vector<Animation>, 4> _variantAnimations; // last 2 mesh variants don't have animations
	/// For each variant, as _baseAnimationIndices for its animations
	std::array<std::vector<int32_t>, 4> _variantAnimationIndices;
	HairHeader _hairHeader;
	std::vector<HairGroup> _hairGroups;
	std::vector<std::vector<ExtraData>> _extraData; ///< related to \ref _base_animation
	/// The name of the species' sound bank in Audio/SFX/Creature, without its extension, in creature files from version
	/// 19 on
	std::string _soundBankName;
	/// The creature's eyes, in creature files from version 14 on
	std::optional<CreatureEyes> _creatureEyes;
	/// Where the creature's tattoos go, in creature files from version 15 on
	std::optional<TattooSites> _tattooSites;
	/// What it holds for each fight blow, in creature files from version 15 on
	std::optional<CreatureBlows> _creatureBlows;
	/// The bones it acts with and the moments of its object animations, as many as the file's version has
	std::optional<CreatureActionPoints> _creatureActionPoints;
	/// The point on the body that kisses, when the file has one
	std::optional<MeshIntersect> _creatureKissPoint;
	/// The point on the body that sick comes out of, in creature files from version 18 on
	std::optional<MeshIntersect> _creaturePukePoint;
	std::vector<int32_t> _creatureTail;
	uint32_t _creatureVersion {0};
	/// What the creature block holds that the fields above leave out, for writing the file back as it was read
	/// The name that older morph data puts before the block's numbers (binary version 5)
	std::vector<uint8_t> _creaturePrefix;
	/// The sound bank's name as stored, with whatever follows its end mark
	std::array<char, 0x20> _soundBankRaw {};
	/// The seven numbers of the dance moves (one for all moves in older files) between the sound bank's name and the
	/// fight blows
	std::vector<uint32_t> _creatureSizes;
	std::array<TattooSiteRaw, k_MostTattooSites> _tattooRaw {};
	/// The number of tattoo sites that the file holds. The file gives it from version 22.
	uint32_t _tattooSiteCount {k_BaseTattooSiteCount};
	/// Every number after the last field read, to the end of the file
	std::vector<int32_t> _creatureRest;

	/// Read file from the input source
	MorphResult ReadFile(std::istream& stream, const std::filesystem::path& specsDirectory) noexcept;
	MorphResult ReadSpecFile(const std::filesystem::path& specFilePath) noexcept;
	std::vector<Animation> ReadAnimations(std::istream& stream, const std::vector<uint32_t>& offsets) noexcept;
	HairGroup ReadHairGroup(std::istream& stream) noexcept;
	/// The creature block that follows the morph data in creature files, as far as the tattoo sites
	void ReadCreatureBlock(std::istream& stream) noexcept;
	/// The rest of the block after the eyes, as far as the tattoo sites
	void ReadTattooSites(std::istream& stream, uint32_t version) noexcept;
	/// The creature block as ReadCreatureBlock reads it
	void WriteCreatureBlock(std::vector<uint8_t>& out) const;

public:
	MorphFile() noexcept;
	virtual ~MorphFile() noexcept;

	/// Read morph file from the filesystem
	MorphResult Open(const std::filesystem::path& filepath, const std::filesystem::path& specsDirectory) noexcept;

	/// Read morph file from a buffer
	MorphResult Open(const std::vector<uint8_t>& buffer, const std::filesystem::path& specsDirectory) noexcept;

	/// The bytes of the file as it was read: the animations, the variants' animations, the hair, what happens at moments
	/// of the animations and, in a creature file, the creature block. Laid out one block after the next, with no gap.
	[[nodiscard]] std::vector<uint8_t> Write() const;
	/// Writes the file to a path; ErrCantOpen when it cannot be written
	[[nodiscard]] MorphResult Write(const std::filesystem::path& filepath) const;

	[[nodiscard]] const MorphHeader& GetHeader() const noexcept { return _header; }
	[[nodiscard]] const AnimationSpecs& GetAnimationSpecs() const noexcept { return _animationSpecs; }
	[[nodiscard]] const std::vector<Animation>& GetBaseAnimationSet() const noexcept { return _baseAnimation; }
	/// The base animation for an animation of the spec file, counted across all of its sets, or null when absent
	[[nodiscard]] const Animation* GetBaseAnimation(size_t specIndex) const noexcept
	{
		if (specIndex >= _baseAnimationIndices.size() || _baseAnimationIndices[specIndex] < 0)
		{
			return nullptr;
		}
		return &_baseAnimation[static_cast<size_t>(_baseAnimationIndices[specIndex])];
	}
	[[nodiscard]] const std::vector<Animation>& GetVariantAnimationSet(uint32_t index) const noexcept
	{
		return _variantAnimations.at(index);
	}
	/// A variant's animation (0 evil, 1 good, 2 thin, 3 fat) for an animation of the spec file, or null when absent
	[[nodiscard]] const Animation* GetVariantAnimation(uint32_t variant, size_t specIndex) const noexcept
	{
		const auto& indices = _variantAnimationIndices.at(variant);
		if (specIndex >= indices.size() || indices[specIndex] < 0)
		{
			return nullptr;
		}
		return &_variantAnimations.at(variant)[static_cast<size_t>(indices[specIndex])];
	}
	[[nodiscard]] const std::vector<HairGroup>& GetHairGroups() const noexcept { return _hairGroups; }
	[[nodiscard]] const HairHeader& GetHairHeader() const noexcept { return _hairHeader; }
	/// For every animation of the spec file in order, what happens at moments of it
	[[nodiscard]] const std::vector<std::vector<ExtraData>>& GetExtraData() const noexcept { return _extraData; }
	/// Empty when the file has none
	[[nodiscard]] const std::string& GetSoundBankName() const noexcept { return _soundBankName; }
	[[nodiscard]] const std::optional<CreatureEyes>& GetCreatureEyes() const noexcept { return _creatureEyes; }
	[[nodiscard]] const std::optional<TattooSites>& GetTattooSites() const noexcept { return _tattooSites; }
	/// The number of tattoo sites that the file holds, of which GetTattooSites gives the first ones
	[[nodiscard]] uint32_t GetTattooSiteCount() const noexcept { return _tattooSiteCount; }
	[[nodiscard]] const std::optional<CreatureBlows>& GetCreatureBlows() const noexcept { return _creatureBlows; }
	/// For each of the seven dance moves, how many times the length of one move of the dance its animation lasts. A file
	/// with one number gives it to all moves, and a file without the numbers gives 1 to all moves.
	[[nodiscard]] std::array<uint32_t, 7> GetDanceMoveFactors() const noexcept;
	[[nodiscard]] const std::optional<CreatureActionPoints>& GetCreatureActionPoints() const noexcept
	{
		return _creatureActionPoints;
	}
	/// The point on the body that kisses, when the file has one. Without it, the creature kisses with its head bone.
	[[nodiscard]] const std::optional<MeshIntersect>& GetCreatureKissPoint() const noexcept { return _creatureKissPoint; }
	/// The point on the body, at the lips, that sick comes out of, when the file has one. Without it, the sick comes out of
	/// the head bone.
	[[nodiscard]] const std::optional<MeshIntersect>& GetCreaturePukePoint() const noexcept { return _creaturePukePoint; }
	/// The last numbers of the creature block, which end with each bone's mirror bone (the bone on the other side of
	/// the body), as many as the mesh has bones; and the block's version
	[[nodiscard]] const std::vector<int32_t>& GetCreatureTail() const noexcept { return _creatureTail; }
	[[nodiscard]] uint32_t GetCreatureVersion() const noexcept { return _creatureVersion; }
	/// The bone a leash is tied to, when the file has it
	[[nodiscard]] std::optional<uint32_t> GetLeashBone() const noexcept
	{
		if (!_creatureActionPoints.has_value() || _creatureActionPoints->leashBone < 0)
		{
			return std::nullopt;
		}
		return static_cast<uint32_t>(_creatureActionPoints->leashBone);
	}
};

} // namespace openblack::morph
