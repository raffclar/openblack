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
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/gtc/type_precision.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

/// The sky's dome: three pictures of the sky for each alignment, by day, at dusk and at night, blended into one for the
/// time of day. The blend doesn't keep up with every change of the sky: it starts again only once the sky has moved
/// on far enough from the one it was built for, and then builds the dome a band of rows a frame, top down. The rows'
/// texels blend in whole steps of the 5-bit channels the pictures are stored in. The alignments' domes are then
/// mixed by the sky's alignment.
namespace openblack::sky_dome
{

/// The rows of a dome's picture
inline constexpr uint16_t k_Rows = 256;
/// The rows of a dome at the low resolution textures of the lowest detail levels. The dome is then every second texel of
/// the day's picture, and it does not follow the time of day.
inline constexpr uint16_t k_LowRows = 128;
/// The picture of each alignment that the low resolution dome shows: the day's, the third of the alignment's pictures
inline constexpr uint8_t k_LowTime = 2;
/// The rows built again each frame while the dome follows the sky
inline constexpr uint16_t k_RowsPerFrame = 32;
/// How far the sky moves on before the dome starts following it again
inline constexpr double k_Hysteresis = static_cast<double>(0.03f);

/// Where the dome's mesh stands: centred on the middle of the map at sea level and five times its own size, a sphere of
/// about 243000 units around the land, so that it looks the same from the ground and from as high as the camera goes
inline constexpr glm::vec3 k_Centre {2560.0f, 0.0f, 2560.0f};
inline constexpr float k_Scale = 5.0f;
/// The dome mesh's model matrix: its own units scaled up about its middle, then moved to the dome's centre
[[nodiscard]] glm::mat4 Placement();
/// The dome's model matrix in the pass that the sea shows. The game does not mirror the dome. Under the sea, it shows
/// the lower half of the dome as the camera sees it. The lower half is not the upper half turned over, because its
/// rows are at other heights. The pass turns the world over about the sea's level, so this matrix turns the dome over
/// about the same level first. The two turns cancel.
[[nodiscard]] glm::mat4 PlacementUnderSea(float seaLevel);

/// The pictures of the dome: one for each alignment, good, neutral and evil, at each time of day, night, dusk and day,
/// in that order
inline constexpr size_t k_Pictures = 9;
/// The files of the pictures in the weather folder, in the order above: "sky_<alignment>_<time>.555", with the
/// neutral ones capitalised as the game ships them ("Sky_Ntrl_Night.555")
[[nodiscard]] std::array<std::string, k_Pictures> PictureFiles();

/// What the game does to the edge texels of a picture of the dome after it loads the picture
enum class Seam : uint8_t
{
	/// The texels stay as the file gives them
	AsFile,
	/// The texels at the two sides of the seam, where the two halves of the picture meet on the dome, get their mean
	Joined,
};

/// Give the same colour to the two sides of the seam of a 16-bit picture of 5 bits a colour, as the original Creature Isle
/// does. For each row r of the top half, the first texel of r and the last texel of the row r + height / 2 get their
/// mean. The last texel of r and the first texel of the row r + height / 2 also get their mean. The mean of each colour
/// is the sum divided by 2, rounded down. The top bit of the result is clear.
void JoinSeam(std::span<uint16_t> picture, uint32_t width, uint32_t height);

/// Rows of the dome to blend again for a sky type
struct Rows
{
	float skyType;
	uint16_t first;
	uint16_t count;

	bool operator==(const Rows&) const = default;
};

/// What a frame blends again: a whole dome after a jump, then the band it is following with
struct FrameRows
{
	std::array<Rows, 2> rows {};
	uint8_t count {0};

	[[nodiscard]] std::span<const Rows> Get() const { return std::span(rows).first(count); }
};

/// The dome following the sky type, with the sky as the game counts it: from 2 at night through 1 at dusk to 0 by day
class Follow
{
public:
	/// As the sky is set up: the whole dome built for the sky type now, though it follows on as if built by day
	explicit Follow(float skyType);

	/// Once a frame, with the frame's sky type
	[[nodiscard]] FrameRows Advance(float skyType);
	/// The time jumps: the whole dome is built again for the sky type now
	void Jump(float skyType);

	[[nodiscard]] float Following() const { return _following; }
	[[nodiscard]] uint16_t RowsDone() const { return _rowsDone; }

private:
	float _following {0.0f};
	uint16_t _rowsDone {k_Rows};
	std::optional<float> _wholeDome;

public:
	/// Gives each field to a visitor, so that a save writes zero into the gaps between the fields
	template <typename Visitor>
	static void VisitPlainFields(const Follow& self, Visitor&& visit)
	{
		visit(self._following, self._rowsDone, self._wholeDome);
	}
};

/// The sky type that each row of the dome's picture has. A follow blends the rows from the top down, thus part of the
/// picture can have the new sky type and the remainder the old sky type. The renderer keeps this record beside its
/// picture. When the picture is gone, as after the renderer makes the graphics device again, the renderer blends the
/// same rows again at their own sky types.
class Picture
{
public:
	/// Records the rows that a frame blends into the picture, in their order
	void Drew(std::span<const Rows> rows);
	/// The rows that make all of the picture again, top down, one band for each sky type. A row that no frame blended
	/// is not in a band.
	[[nodiscard]] std::vector<Rows> Again() const;

private:
	std::array<std::optional<float>, k_Rows> _skyTypes {};
};

/// Two of three pictures and how much of the second there is, of 255
struct Pair
{
	uint8_t lower;
	uint8_t upper;
	uint8_t weight;

	bool operator==(const Pair&) const = default;
};

/// The pictures of the time of day a sky type blends, with the sky as the game counts it (2 at night, 0 by day): day
/// into dusk up to 1, then dusk into night
[[nodiscard]] Pair TimePair(float skyType);
/// The alignments' domes that the value of the land that the sky shows mixes: good into neutral up to 1, then neutral
/// into evil up to 2. The second is drawn over the first.
[[nodiscard]] Pair AlignmentPair(float sky);
/// A 5-bit channel of two pictures blended by a weight of 255, in whole steps: the weights only add up to 255 of 256
[[nodiscard]] uint8_t BlendChannel(uint8_t lower, uint8_t upper, uint8_t weight);
/// The weights of the full blend of the larger pictures of the debug menu's pack: the lower picture times the first and
/// the upper picture times the second. They are the weights of BlendChannel, but the blend does not cut the result to
/// whole 5-bit steps.
[[nodiscard]] glm::vec2 FullWeights(uint8_t weight);
/// A channel of two pictures of the pack, 0 to 1, blended by a weight of 255 with the full weights
[[nodiscard]] float BlendFull(float lower, float upper, uint8_t weight);

/// The colours each alignment's dome is drawn in: its picture times the first, with the second added, 0 to 255
struct Tint
{
	glm::u8vec3 modulate {255};
	glm::u8vec3 add {0};

	bool operator==(const Tint&) const = default;
};

/// What tints the dome in a frame
struct TintInputs
{
	/// The colour of the distance haze, 0 to 255, which is a third of the land's
	glm::vec3 hazeColour;
	/// The overcast at the camera, 0 for a clear sky and 1 for a full one
	float overcast;
	/// A flash of lightning, 0 to 255
	uint8_t flash;
	/// How dark a good sky is, 0 to 90
	uint8_t darkness;
	/// The fog setting: an overcast turns the dome towards the haze's colour
	bool fog;
	/// The weather setting: a good sky darkens the dome
	bool weather;
	/// The low resolution textures: the dome does not blend the times of day, thus its first colour starts from the
	/// land's colour, darker towards night, instead of from white
	bool lowResolution {false};
	/// The land's colour of the frame, 0xRRGGBB
	uint32_t landColour {0xFFFFFFu};
	/// The sky as the game counts it, from 2 at night to 0 by day
	float skyType {0.0f};
};

/// How dark the sky is for the value of the land that the sky shows, from 0, good, to 2, evil. The sky is not dark
/// until it is a little good, and at most 90 when it is fully good. The game darkens the good sky, not the evil sky.
[[nodiscard]] uint8_t Darkness(float sky);
/// The first colour at the low resolution textures: each channel of the land's colour times a part that falls towards
/// night, cut to a whole number
[[nodiscard]] glm::u8vec3 LowResolutionColour(uint32_t landColour, float skyType);
/// The dome's colours: white (or the low resolution colour) with nothing added on a clear day, towards the haze's colour as an
/// overcast comes in, a little darker under a good sky and towards white in a flash of lightning, all in whole steps
[[nodiscard]] Tint TintOf(const TintInputs& inputs);
/// How strongly the sun or the moon shows through an overcast: with the fog setting, a full overcast leaves a ninth
[[nodiscard]] float ThroughOvercast(float alpha, float overcast, bool fog);

} // namespace openblack::sky_dome
