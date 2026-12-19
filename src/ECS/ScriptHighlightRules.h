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

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Enums.h"
#include "Particles/RisingSparks.h"

/// The rules of the scrolls and signs scripts put up (see ScriptHighlight), free of the game so that tests can check them
namespace openblack::ecs::script_highlights
{

/// The kind of a row of the highlight table, from the kinds that the edition gives its rows. With no kinds, or for a row
/// past them, each row is the kind of its number.
[[nodiscard]] constexpr HighlightInfo KindOfRow(std::span<const HighlightInfo> kinds, HighlightInfo row)
{
	const auto index = static_cast<size_t>(row);
	return index < kinds.size() ? kinds[index] : row;
}
/// The kind of a row of the highlight table of the loaded info
[[nodiscard]] HighlightInfo KindOfLoadedRow(HighlightInfo row);
/// A new highlight of this row of the loaded info stands on the land: in Creature Isle a sign or a score board
[[nodiscard]] bool MadeOnLand(HighlightInfo row);

/// A sign gives a tip; the scrolls mark challenges
[[nodiscard]] constexpr bool IsTipSign(HighlightInfo kind)
{
	return kind == HighlightInfo::DidYouKnowSign;
}

/// A score board of Creature Isle: it keeps the number that a script gives it
[[nodiscard]] constexpr bool IsScoreboard(HighlightInfo kind)
{
	return kind == HighlightInfo::Scoreboard;
}

/// A sign and a score board keep their size and turn to the camera. A sign turns only when it has started.
[[nodiscard]] constexpr bool FacesCamera(HighlightInfo kind, bool active)
{
	return (IsTipSign(kind) && active) || IsScoreboard(kind);
}

/// The size of a highlight in the world. The world keeps a highlight upright at this size. Only the draw turns it and
/// changes its size for the camera, so the outline on the map and the creatures' paths do not change with the camera.
constexpr float k_WorldScale = 1.0f;

/// The challenges of leaving a land through its vortex, one for each of the first four lands
inline constexpr std::array<uint32_t, 4> k_LeaveThroughVortexChallenges {56, 59, 60, 61};

/// A scroll of a challenge of leaving the land through its vortex, clicked when a script asks, saves the game into the
/// previous land's slot first. A sign never does.
[[nodiscard]] constexpr bool SavesPreviousLandOnClick(HighlightInfo kind, uint32_t scriptId)
{
	return !IsTipSign(kind) &&
	       std::ranges::find(k_LeaveThroughVortexChallenges, scriptId) != k_LeaveThroughVortexChallenges.end();
}

/// The sounds of the game's own bank a highlight plays: a scroll as it starts, a sign as the player taps it
constexpr uint32_t k_ScrollStartedSound = 134;
constexpr uint32_t k_SignTappedSound = 173;
/// The help script the advisors explain the signs with, the first time the player reads one
constexpr std::string_view k_FirstTipScript = "FirstDYKExplained";

/// The beat all highlights pulse to together: it goes round once every 1.26 seconds of turns, from 0 up to 1 and back
struct Pulse
{
	float phase {0.0f};
	float level {0.0f};
	/// The level a turn before, which the frames between turns blend from
	float previous {0.0f};
};

/// A turn of the beat, of a turn's milliseconds
void StepPulse(Pulse& pulse, float millisecondsPerTurn);
/// The beat between two turns, from 0.4 to 1
[[nodiscard]] float PulseShare(const Pulse& pulse, float turnFraction);

/// A started scroll stands in a beam of light, and the scroll of the Brotherhood always does. A sign and a score board
/// never have one.
[[nodiscard]] bool BeamShown(HighlightInfo kind, bool active);
/// The colour of the beam a started scroll stands in, as 0xAARRGGBB: a faint pale blue one for silver; a yellow one for
/// the others, whose alpha is the beat times 80, so it beats from 32 to 80. The game cut the beat to a whole number
/// first, which hid the yellow beam almost always; openblack shows it as intended (see docs/deviations.md)
[[nodiscard]] uint32_t BeamColour(HighlightInfo kind, float pulseShare);

/// An angle brought to a turn, as the game brings it, by whole turns towards none
[[nodiscard]] float WrapAngle(float radians);
/// A highlight turns half a turn each second of the frames' game time
[[nodiscard]] float Spin(float yAngle, float frameMilliseconds);
/// The angle that turns a highlight standing at a point to face the camera
[[nodiscard]] float FacingAngle(glm::vec3 camera, glm::vec3 at);
/// A scroll is drawn larger the further the camera is, from a third of its size at 10 or nearer to all of it at 30 or
/// further; a sign keeps its size
[[nodiscard]] float DrawnScale(HighlightInfo kind, float scale, float cameraDistance);

/// The glow before a highlight: shown unless it is a started sign or a started score board
[[nodiscard]] constexpr bool GlowShown(HighlightInfo kind, bool active)
{
	return !((IsTipSign(kind) || IsScoreboard(kind)) && active);
}
/// Its half size, from how far the highlight's model reaches, and where it is, part way from the model's middle to the
/// camera
[[nodiscard]] float GlowHalfSize(float radius);
[[nodiscard]] glm::vec3 GlowPosition(glm::vec3 centre, glm::vec3 camera, float radius);
/// How much it adds of its colour, out of 255, by the highlight's kind
[[nodiscard]] uint8_t GlowAlpha(HighlightInfo kind);
/// The picture of the sprite sheet it is: the first of 8 by 8
constexpr uint32_t k_GlowPicture = 0;
constexpr uint32_t k_GlowSheetPictures = 8;

/// A gold scroll sends up a shower of sparks from the top of its model, whether started or not
[[nodiscard]] constexpr bool SendsSparks(HighlightInfo kind)
{
	return kind == HighlightInfo::Gold;
}
/// Where the sparks rise from: the top of the model, its reach above its middle. The game sorts the shower as one thing at
/// this point among what blends, and draws its sparks in their order.
[[nodiscard]] inline glm::vec3 SparkOrigin(glm::vec3 centre, float radius)
{
	return centre + glm::vec3(0.0f, radius, 0.0f);
}
using particles::rising_sparks::k_SparkLifeMilliseconds;
using particles::rising_sparks::k_Sparks;
using particles::rising_sparks::k_SparkSheetPictures;
using particles::rising_sparks::LookOf;
using particles::rising_sparks::MakeSparks;
using Spark = particles::rising_sparks::Spark;
using SparkLook = particles::rising_sparks::SparkLook;
using Sparks = particles::rising_sparks::Sparks;
using particles::rising_sparks::StepSparks;

/// A scroll is picked under the cursor by its model and by a ball a little larger than its model, whichever is nearer;
/// a sign by its model alone
[[nodiscard]] constexpr bool PickedByBall(HighlightInfo kind)
{
	return !IsTipSign(kind);
}
constexpr float k_PickBallMargin = 0.5f;

/// Whether the hand's tap does anything: a sign once it has its tip, a scroll once it has started and has a challenge
[[nodiscard]] constexpr bool ValidToTap(HighlightInfo kind, uint32_t scriptId, bool active)
{
	return IsTipSign(kind) ? scriptId != 0 : active && scriptId != 0;
}

/// What a tap does
struct TapOutcome
{
	/// The help system hears of the tap of the player at this computer: one event for a highlight with a challenge or tip,
	/// another for one without
	std::optional<uint32_t> helpEvent;
	/// It starts (and nothing more happens without a challenge or tip)
	bool starts {false};
	/// A sign plays its sound when the player at this computer taps it
	bool signSound {false};
	/// A sign shows its tip
	bool showsTip {false};
	/// A scroll plays its challenge's last message again
	bool replaysChallenge {false};
};
[[nodiscard]] TapOutcome Tap(HighlightInfo kind, uint32_t scriptId, bool byThisPlayer);

/// A sign checks each eighth turn, counted from its own number, whether its tip has been read, to start
[[nodiscard]] constexpr bool ChecksTipThisTurn(uint32_t ownNumber, uint32_t turn)
{
	return ((ownNumber + turn) & 7u) == 0;
}

/// The tips the player has read, in each of their five categories, at most 48 in each
class TipsRead
{
public:
	static constexpr size_t k_Categories = 5;
	static constexpr size_t k_MostInCategory = 48;

	/// Whether a tip was read. When a category holds 48 tips, the original game finds none of them, and openblack does
	/// the same.
	[[nodiscard]] bool Has(uint32_t text, uint32_t category) const;
	/// A tip read; nothing for a category past the last, a full one or one already there
	void Add(uint32_t text, uint32_t category);
	[[nodiscard]] bool Empty() const;
	void Clear();
	/// The tips of a category, in the order that the player read them; none for a category past the last
	[[nodiscard]] std::span<const uint32_t> In(uint32_t category) const;

private:
	std::array<std::vector<uint32_t>, k_Categories> _texts;
};

/// A thing in the cell a highlight stands in, as the highlight weighs whether it stands on it
struct ThingBelow
{
	/// Its place within the cell, in metres from the cell's corner
	glm::vec2 inCell {0.0f};
	/// How far it reaches across, and how high its top is above the land
	float radius {0.0f};
	float top {0.0f};
	/// A living thing, or one that moves, is never stood on
	bool livingOrMoving {false};
};
/// The height above the land a highlight stands at: on top of the highest thing of its cell whose reach overlaps its own
/// (by the sum of their squared reaches), else on the land
[[nodiscard]] float HeightOnThings(glm::vec2 inCell, float radius, std::span<const ThingBelow> things);
/// A point's place within its map cell, in metres from the cell's corner, as the map's fixed point keeps it
[[nodiscard]] glm::vec2 InCell(glm::vec2 point);

/// The digit sheet of a score board of Creature Isle has 4 by 4 pictures: the digits 0 to 9, then a slash, a cross, a
/// happy face, a sad face, a green light and a red light
constexpr uint32_t k_DigitSheetPictures = 4;

/// One picture that a score board shows: the picture of the digit sheet, and the place point of the board's model that
/// it stands on. A digit between two place points has the second point too.
struct ScoreboardDigit
{
	uint32_t picture {0};
	size_t point {0};
	std::optional<size_t> secondPoint;

	bool operator==(const ScoreboardDigit&) const = default;
};
/// The pictures that a score board shows for its score on a model with this count of place points. These rules apply:
/// - A board with one place shows one picture: the score in the range 0 to 15.
/// - Each other board writes the score in digits, and shows no more digits than it has places.
/// - The digits stand in the middle places. When the count of free places is odd, a digit stands between two places.
/// - A score below 0 shows nothing.
[[nodiscard]] std::vector<ScoreboardDigit> ScoreboardDigits(int32_t score, size_t places);

/// Where a digit of a score board shows, and its half size across and up
struct DigitPlacement
{
	glm::vec3 position {0.0f};
	glm::vec3 across {0.0f};
	glm::vec3 up {0.0f};
};
/// A digit shows on the place point of the board in the world, turned to lie flat on the board's face. It stands a
/// small distance out from the point and is a little smaller than the point.
[[nodiscard]] DigitPlacement PlaceDigit(const glm::mat4& point);

} // namespace openblack::ecs::script_highlights
