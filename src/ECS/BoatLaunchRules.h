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
#include <bit>
#include <optional>
#include <string_view>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/AllMeshes.h"

/// The rules of the explorers' boat, the film the Land 1 silver scroll of the explorers ends with once they have their
/// wood, grain and cows: five sailors push the boat down the beach into the sea, then the boat sails away to the south
/// west with its crew and cargo on deck. The boat follows two recorded clips of one bone each; everything else is placed
/// on or beside it.
namespace openblack::ecs::boat_launch
{

/// Where the ark's dry dock stands on the beach, from which the boat is pushed
inline constexpr glm::vec3 k_LaunchPlace {std::bit_cast<float>(0x44EB22AAu), std::bit_cast<float>(0x41021B09u),
                                          std::bit_cast<float>(0x454521C0u)};
/// Where the boat's sailing clip is played from, far out to the west
inline constexpr glm::vec3 k_SailingStart {std::bit_cast<float>(0x44B61148u), 0.0f, std::bit_cast<float>(0x454BF0F6u)};

/// In Creature Isle, the boat of the missionaries arrives at sea from this place. It sails as the boat of the explorers
/// sails away, but with no crew or cargo on its deck.
inline constexpr glm::vec3 k_ArrivalStart {-67.0f, 0.0f, 897.0f};

/// The clips the boat follows, in the misc folder: pushed down the beach, then rocking at sea
inline constexpr std::string_view k_LaunchClip = "boat1.anm";
inline constexpr std::string_view k_SailingClip = "boat2.anm";

/// The films that start with the boat on one clip. The base game has only the launch. Creature Isle adds three more,
/// which its scripts start.
enum class Film : uint8_t
{
	/// The sailors push the boat of the explorers down the beach, then it sails away
	Launch,
	/// In Creature Isle, the boat of the missionaries leaves with one sailor on its deck. It does not end by itself.
	IsleLaunch,
	/// In Creature Isle, the boat crashes, then sails away as the boat of the explorers does
	Crash,
	/// In Creature Isle, the boat crashes on a shorter clip at half speed, then sails away
	ShortCrash,
};

/// The clips of the films of Creature Isle, in the misc folder. These clips hold their last keyframe after their end.
inline constexpr std::string_view k_IsleLaunchClip = "boat3.anm";
inline constexpr std::string_view k_CrashClip = "boat4.anm";
inline constexpr std::string_view k_ShortCrashClip = "boat5.anm";

/// In Creature Isle, the boat of the missionaries leaves from this place, turned a quarter back before its clip
inline constexpr glm::vec3 k_IsleLaunchPlace {std::bit_cast<float>(0x442BF968u), 0.0f, std::bit_cast<float>(0x44883A46u)};
inline constexpr double k_IsleLaunchTurn = -1.5707963705062866;

/// The height of the plane that cuts the boat of a film. The game draws nothing of the boat below this height.
inline constexpr float k_BoatCutHeight = 0.0f;

/// Whether the boat of a film is cut by the plane. Only the boat of the missionaries is cut: the crew, the cargo, the
/// sailor on its deck and the boats of the other films are drawn whole.
[[nodiscard]] constexpr bool BoatCutByPlane(Film film) noexcept
{
	return film == Film::IsleLaunch;
}

/// Whether the parts on the deck take the land's light of the boat. The sailor on the deck of the missionaries' boat
/// does not: it keeps the white of a new model, and only the sun shades it.
[[nodiscard]] constexpr bool DeckTakesBoatLight(Film film) noexcept
{
	return film != Film::IsleLaunch;
}
/// In Creature Isle, the boat crashes at this place, turned a quarter before its clip
inline constexpr glm::vec3 k_CrashPlace {308.0f, 0.0f, 1162.0f};
inline constexpr double k_CrashTurn = 1.5707963705062866;
/// The short crash starts this many milliseconds into its clip
inline constexpr int32_t k_ShortCrashFrom = 1260;

/// The clip that a film plays for its boat, in the misc folder
[[nodiscard]] std::string_view ClipOf(Film film) noexcept;

/// The sea mirrors the boat, and nothing else of the film, in this colour of its own (0xAARRGGBB): flat, unshaded by
/// the sun and unfaded by the haze, with the land's colour added (see MirrorLookOf), however far off it is
inline constexpr uint32_t k_SeaReflectionColour = 0xFF303070u;
/// That colour's red, green and blue, 0 to 255
[[nodiscard]] constexpr glm::vec3 SeaReflectionColour() noexcept
{
	return {static_cast<float>((k_SeaReflectionColour >> 16) & 0xFFu), static_cast<float>((k_SeaReflectionColour >> 8) & 0xFFu),
	        static_cast<float>(k_SeaReflectionColour & 0xFFu)};
}

/// What a mirrored boat kept from the frame before: its detail and the origin of its matrix
struct MirrorBefore
{
	uint8_t detailLevel;
	glm::vec3 place;
};

/// How the sea mirrors a boat on a frame
struct MirrorLook
{
	uint8_t detailLevel;
	/// The point whose land colour of the frame before is added over the boat's own colour. None on the first frame
	/// that the boat shows: then no land colour is added.
	std::optional<glm::vec3> landColourAt;
};

/// The sea mirrors the boat before the boat finds the land's colour at its place on this frame. Thus the mirror adds the
/// land's colour at the place of the frame before, and nothing on the first frame of a boat (the launch boat and the
/// sailing boat are two different boats). highest: the detail of a boat that has no frame before.
[[nodiscard]] constexpr MirrorLook MirrorLookOf(const std::optional<MirrorBefore>& before, uint8_t highest) noexcept
{
	if (!before.has_value())
	{
		return {.detailLevel = highest, .landColourAt = std::nullopt};
	}
	return {.detailLevel = before->detailLevel, .landColourAt = before->place};
}

/// The milliseconds the sailors push before the boat starts to move
inline constexpr int32_t k_PushFor = 3000;
/// Once the boat is this far into its launch clip the sailors stop pushing
inline constexpr int32_t k_PushEnds = 850;
/// The launch ends this many milliseconds before its clip does, and the sailing starts
inline constexpr int32_t k_LaunchEndsEarly = 400;
/// The sailing lasts a minute
inline constexpr int32_t k_SailingLasts = 60000;
/// The boat's speed at sea, metres a millisecond
inline constexpr float k_SailingSpeed = std::bit_cast<float>(0x3BA3D70Au);

/// The spray thrown up as the boat goes into the water, a pair of puffs every so often
inline constexpr int32_t k_SprayEvery = 200;

/// The two parts of the film
enum class Stage : uint8_t
{
	/// The sailors push the boat down the beach into the sea
	Launch,
	/// The boat sails away with its crew and cargo
	Sailing,
};

/// The film's clocks, in milliseconds of game time
struct Clocks
{
	Stage stage {Stage::Launch};
	/// The film of the first stage
	Film film {Film::Launch};
	/// Since the stage began; at the launch, since the sailors stopped pushing once they have
	int32_t elapsed {0};
	/// Where the boat is in its clip, and where it was before this frame
	int32_t boatTime {0};
	int32_t previousBoatTime {0};
	/// The sailors are still pushing: until they stop, the boat waits for them before it moves
	bool pushing {true};
	/// Since the last spray
	int32_t sinceSpray {0};
	/// Each wake sprite's place in its life
	std::array<int32_t, 5> wakes {0, 1200, 2400, 3600, 4800};
};

/// What happened to the film in a frame
enum class Step : uint8_t
{
	/// It goes on in its stage
	Continues,
	/// The launch ended and the sailing began: the boat isn't drawn at its new place until the next frame
	SailingBegan,
	/// The sailing ended, and with it the film
	Ended,
};

/// The two clips' lengths, in milliseconds, and whether the sailing clip comes round
struct ClipLengths
{
	int32_t launch {0};
	int32_t sailing {0};
	bool sailingLoops {true};
};

/// The clocks of a film at its start. The crashes do not wait for a push, and the short crash starts into its clip.
[[nodiscard]] Clocks StartOf(Film film) noexcept;
/// The film moved on by a frame of game time. Each film of the first stage ends by the length of the launch clip, but
/// the launch of the missionaries does not end.
Step Advance(Clocks& clocks, int32_t milliseconds, const ClipLengths& lengths);
/// Whether a spray is due at the launch: once more than its interval has passed since the last, the wait starts again
/// whether or not the boat throws any spray then
[[nodiscard]] bool TakeSpray(Clocks& clocks);

/// The sounds of the story's sound bank the boat makes as its clip passes their times: a creak as it starts, a splash,
/// a big splash as it meets the sea. Those passed between the boat's time before this frame and now, in order.
[[nodiscard]] std::vector<int32_t> SoundsPassed(int32_t before, int32_t now);

/// A pair of puffs of spray: brown sand while the boat runs down the beach, white water as it goes into the sea
struct Spray
{
	float size;
	/// 0xRRGGBB
	uint32_t colour;
	/// From the boat's place, besides the random spread
	glm::vec3 offset;
	/// The random spread about the boat: across (x) and along (z). The game takes the random value along first.
	float spreadAcross;
	float spreadAlong;
	/// The puffs show. A crash takes its random values but shows no puff late in its clip.
	bool shown;
};
/// The clip times of the spray: brown sand after the first, white water after the second and up to the third
struct SprayTimes
{
	int32_t sandFrom {1130};
	int32_t waterFrom {3900};
	int32_t waterUntil {6500};
};
/// In Creature Isle, each frame of a film of Creature Isle changes the times of the spray. The times stay for the films
/// after it.
void MoveSprayTimes(SprayTimes& times, Film film) noexcept;
/// The spray thrown up at a time of the clip of a film, none before or after
[[nodiscard]] std::optional<Spray> SprayAt(int32_t boatTime, Film film = Film::Launch, const SprayTimes& times = {});
/// The spray is spread about the boat, across by up to two metres and along by up to twenty
inline constexpr float k_SpraySpreadX = 2.0f;
inline constexpr float k_SpraySpreadZ = 20.0f;

/// The boat's root bone between two keyframes: the two matrices mixed element by element, not turned between
[[nodiscard]] glm::mat4 RootBetween(const glm::mat4& from, const glm::mat4& to, float t);
/// The boat on the beach: its clip's matrix placed at the dry dock, turned a quarter and mirrored across its length.
/// `liftedBy` the land's height under the boat less that under the dry dock.
[[nodiscard]] glm::mat4 LaunchMatrix(const glm::mat4& root, const glm::vec3& dock, float liftedBy);
/// Where the boat's clip puts it on the beach before the land lifts it, from which the land's height is read
[[nodiscard]] glm::vec3 LaunchPlace(const glm::mat4& root, const glm::vec3& dock);
/// In Creature Isle, the boat of a film that turns it first: the clip's matrix placed at the place, turned by the angle,
/// then turned a quarter and mirrored as on the beach. `liftedBy` the land's height under the boat less that under the
/// dry dock of the base game.
[[nodiscard]] glm::mat4 TurnedLaunchMatrix(const glm::mat4& root, const glm::vec3& place, double turn, float liftedBy);
/// Where the clip of such a film puts the boat before the land lifts it
[[nodiscard]] glm::vec3 TurnedLaunchPlace(const glm::mat4& root, const glm::vec3& place, double turn);
/// The keyframes of a clip about a time, and how far between them. After its end, a clip that comes round starts
/// again from its first keyframe, and a clip that does not holds its last keyframe.
struct Keyframes
{
	size_t from;
	size_t to;
	float t;
};
[[nodiscard]] std::optional<Keyframes> KeyframesAt(size_t count, int32_t playTime, bool loops, int32_t time) noexcept;

/// The boat at sea: its clip's matrix played from the sailing start, turned an eighth to the south west and carried that
/// way at its speed for the milliseconds of sailing, then turned a quarter and mirrored as on the beach
[[nodiscard]] glm::mat4 SailingMatrix(const glm::mat4& root, const glm::vec3& start, int32_t elapsed);

/// One of the five sailors pushing the boat, then worn out or cheering beside the water
struct Sailor
{
	/// Where it stands on the beach, before the land's height there
	glm::vec2 xz;
	/// The way it faces: the game's angle, a quarter turn back
	float heading;
	AnimId clip;
	/// Its place in its clip, before it comes round
	int32_t clipTime;
};
inline constexpr size_t k_LaunchSailors = 5;
/// The sailor `index` at the launch's clocks, beside the dry dock
[[nodiscard]] Sailor LaunchSailor(size_t index, const Clocks& clocks, const glm::vec3& dock);

/// One of the things on the boat's deck at sea
struct DeckPart
{
	MeshId mesh;
	/// Its clip, none for one that doesn't move
	std::optional<AnimId> clip;
	/// From its place on the boat, in the boat's frame
	glm::mat4 local;
	/// How far ahead in its clip it plays
	int32_t clipOffset;
};
/// The two cows eating, the grain, the man and woman at the bow, the two sitting swinging their legs and the one
/// scrubbing the deck
[[nodiscard]] const std::array<DeckPart, 8>& DeckParts();
/// In Creature Isle, the sailor on the deck of the missionaries' boat as it leaves. It is worn out, and its clip plays
/// on the film's time.
[[nodiscard]] const DeckPart& IsleLaunchSailor();
/// Where a deck part is drawn: its own place carried by the boat
[[nodiscard]] glm::mat4 OnDeck(const DeckPart& part, const glm::mat4& boat);
/// The offset on the ground from a deck part to the boat. Each deck part takes the land's light of the boat's place, and
/// no colour of the land.
[[nodiscard]] glm::vec2 DeckLightOffset(const glm::mat4& boat, const glm::mat4& part);

/// One of the five sprites of the boat's wake, which run back from the bow and fade as they spread on the sea
struct Wake
{
	glm::vec3 position;
	float halfWidth;
	/// Its depth across, over its width
	float aspect;
	/// Turned about the vertical, radians
	float angle;
	/// 0..255
	uint8_t alpha;
	/// Its cell of the smoke sheet, 8 by 8
	uint8_t cell;
	bool shown;
};
/// The wake sprite `index` behind the boat, from its place in its life
[[nodiscard]] Wake WakeAt(int32_t phase, const glm::mat4& boat);
/// A wake sprite's life, after which it starts again at the bow
inline constexpr int32_t k_WakeLife = 6000;

} // namespace openblack::ecs::boat_launch
