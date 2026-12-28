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

#include <optional>
#include <string>
#include <string_view>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Enums.h"
#include "Magic/HeldCastRules.h"

/// The words and numbers of the tooltips the hand shows over things in the world: a village centre's belief and
/// population, a temple's health and way in, a store's food and wood, and the amount a pile gives. Each is one of the
/// game's 170 tooltips (from text 0xE73).
namespace openblack::gui::world_tooltip
{

/// What the hand shows a tooltip over
enum class Subject : uint8_t
{
	/// A temple: its health
	Temple,
	/// A village centre or its totem: the town's belief and its population
	VillageCentre,
	/// The way into a temple
	TempleEntrance,
	/// A village store: its food and wood
	Store,
	/// A pile of food or wood: its amount
	Pile,
	/// A flag of a town's store: how much the town wants its thing
	DesireFlag,
	/// The player's own creature: that the hand can take hold of it
	OwnCreature,
	/// Another player's creature: the same
	OthersCreature,
	/// The altar of a worship site: the prayer power that its site stores
	Altar,
	/// A sign that shows what a thing needs, for example the wood flag of a workshop
	NeedsSign,
	/// A built workshop: how much of its scaffold it made
	Workshop,
};

/// Whether the hand shows its tooltip over a thing only while the hand is within the player's influence. A temple's
/// health, a village centre's belief and population and the player's own creature show anywhere; everything else the
/// hand could take, tap or interact with needs the influence. Over a thing, the influence is asked at the thing's own
/// position.
[[nodiscard]] constexpr bool NeedsInfluence(Subject subject)
{
	switch (subject)
	{
	case Subject::Temple:
	case Subject::VillageCentre:
	case Subject::OwnCreature:
	case Subject::NeedsSign:
		return false;
	case Subject::TempleEntrance:
	case Subject::Store:
	case Subject::Pile:
	case Subject::DesireFlag:
	case Subject::OthersCreature:
	case Subject::Altar:
	case Subject::Workshop:
		return true;
	}
	return true;
}

/// Whether the hand shows its tooltip over a thing, by whether the hand is within the player's influence
[[nodiscard]] constexpr bool Shows(Subject subject, bool handInInfluence)
{
	return handInInfluence || !NeedsInfluence(subject);
}

/// "Enter Temple", over the way into the player's own temple, by the Apply button
constexpr uint32_t k_EnterTemple = 88;
/// Over the way into a temple, the hand offers to enter it only for the player's own temple, standing fully built, and
/// only while the hand is within the player's influence
[[nodiscard]] constexpr bool OffersEnterTemple(bool ownTemple, bool templeBuilt, bool handInInfluence)
{
	return ownTemple && templeBuilt && Shows(Subject::TempleEntrance, handInInfluence);
}
/// Over a storage pit, the hand shows what the pit stores only when all of the pit is built, and only while the hand is
/// within the player's influence. A pit that is not fully built is only a building that the hand can knock on.
[[nodiscard]] constexpr bool OffersStored(bool pitBuilt, bool handInInfluence)
{
	return pitBuilt && Shows(Subject::Store, handInInfluence);
}
/// "%3.0f Belief Left", over any village centre: the belief the town holds in the player beyond any other player's
constexpr uint32_t k_BeliefLeft = 89;
/// "%3.0f Belief Needed": the words the belief tooltip shows instead while another player is ahead in the town, with
/// how far behind the player is
constexpr uint32_t k_BeliefNeeded = 109;
/// "Got %3.0f Belief", forced each tenth turn when the towns of the player gained belief in the player
constexpr uint32_t k_GotBelief = 110;
/// "Amount: %3.0f", forced as the hand takes food from a pile, a field or a fish farm
constexpr uint32_t k_HeldAmount = 119;
/// "Scaffold Value %d", over a scaffold that the hand can take: how many scaffolds it is worth, as a whole number
constexpr uint32_t k_ScaffoldValue = 116;
/// "Temple Health: %3.0f%%"
constexpr uint32_t k_TempleHealth = 117;
/// "Prayer Energy: %3.0f", over the altar of a worship site with the hand empty
constexpr uint32_t k_PrayerEnergy = 118;
/// "Production Completed: %3.0f%%", over a built workshop with the hand in the influence
constexpr uint32_t k_ProductionCompleted = 128;
/// "Stored - Food: %3.0f Wood: %3.0f", over a village store
constexpr uint32_t k_Stored = 134;
/// "Population: %3.0f", written as "Population:  12/34": its people over the room of its homes
constexpr uint32_t k_Population = 137;
/// "Food Amount: %3.0f" and "Wood Amount: %3.0f", over a pile
constexpr uint32_t k_FoodAmount = 138;
constexpr uint32_t k_WoodAmount = 139;

/// "Build", what a scaffold held anywhere but over a planned building says dropping it does
constexpr uint32_t k_Build = 125;
/// "Graveyard", what a scaffold held over a planned graveyard says: its info's text for building it. The buildings'
/// names (Abode, Totem, Village Store, Creche, Workshop, Wonder, Graveyard, Village Centre, Football Pitch, Miracle
/// Dispenser, Field) are shown this way, and in the base game never over a standing building.
constexpr uint32_t k_Graveyard = 147;
constexpr uint32_t k_Workshop = 145;
constexpr uint32_t k_Wonder = 146;

/// The standing buildings that show their own name, by their tooltips. None for a building with no name to show.
struct BuildingNames
{
	std::optional<uint32_t> workshop;
	std::optional<uint32_t> wonder;

	/// The name that a kind of building shows in place of "Tap"
	[[nodiscard]] constexpr std::optional<uint32_t> Of(AbodeNumber type) const noexcept
	{
		if (type == AbodeNumber::Workshop)
		{
			return workshop;
		}
		return type == AbodeNumber::Wonder ? wonder : std::nullopt;
	}

	bool operator==(const BuildingNames&) const = default;
};
/// The names of a game. The base game shows none. Creature Isle names the workshops and the wonders.
[[nodiscard]] constexpr BuildingNames BuildingNamesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.workshop = k_Workshop, .wonder = k_Wonder};
	}
	return {};
}

/// The game's text of its first tooltip, and how many there are
constexpr uint32_t k_FirstToolTipText = 0xE73;
constexpr uint32_t k_ToolTipCount = 170;

/// "Pick Up", what a sign of the people that hide shows: it has no tooltip of its own
constexpr uint32_t k_PickUp = 0;
/// "Food Desire: %3.0f%%", over the sign of the hunger of a worship site
constexpr uint32_t k_FoodDesire = 91;
/// "Rest Desire: %3.0f%%", over the sign of the life of a worship site
constexpr uint32_t k_RestDesire = 140;
/// "Wood Required: %3.0f", over the wood flag of a workshop
constexpr uint32_t k_WoodRequired = 136;
/// "Interact", over a creature
constexpr uint32_t k_Interact = 18;

/// The game gives no mouse of their own to some tooltips that it shows over a thing after the tip of the leash. These
/// tooltips keep the mouse of the leash tip: the health of a temple, the belief and population of a village centre, the
/// prayer energy of an altar, the work of a workshop, the needs signs and "Interact". A village store and the flags of
/// a town show no mouse. The function gives true for the tooltips that keep the mouse of the leash tip.
[[nodiscard]] constexpr bool KeepsTheLeashTipMouse(uint32_t index)
{
	switch (index)
	{
	case k_TempleHealth:
	case k_BeliefLeft:
	case k_BeliefNeeded:
	case k_Population:
	case k_PrayerEnergy:
	case k_ProductionCompleted:
	case k_PickUp:
	case k_FoodDesire:
	case k_RestDesire:
	case k_WoodRequired:
	case k_Interact:
		return true;
	default:
		return false;
	}
}

/// The rows of the info for the signs that show what a thing needs, in the order of the info
enum class NeedsRow : uint8_t
{
	Hunger,
	Life,
	Hiding,
	WorkshopWood,
};

/// The tooltip a game text is, none for a text that is not a tooltip (the game shows nothing for it). The first tooltip
/// is the first tooltip of the text file of the edition.
[[nodiscard]] std::optional<uint32_t> ToolTipOfText(uint32_t text, uint32_t firstToolTipText = k_FirstToolTipText);

/// What a held scaffold says dropping it does: over a building its town plans, that building's text for building it
/// (its name: "Graveyard" over a planned graveyard); anywhere else "Build"
[[nodiscard]] std::optional<uint32_t> ScaffoldDrop(std::optional<uint32_t> plannedBuildText,
                                                   uint32_t firstToolTipText = k_FirstToolTipText);

/// A belief tooltip is shown in thousandths
constexpr float k_BeliefScale = 1000.0f;
/// Shares and lives show as percentages
constexpr float k_PercentScale = 100.0f;

/// A tooltip and the numbers written into its words
struct Numbered
{
	uint32_t index;
	double first;
	std::optional<double> second;
};

/// A village centre's belief tooltip, from how much more the town believes in the player than in the player it believes
/// in most besides, in thousandths. It is always the "Belief Left" tooltip, whoever is ahead; only its words change
/// when it is drawn (see Worded).
[[nodiscard]] Numbered Belief(float margin);

/// The words a tooltip is drawn with and the number written into them
struct Wording
{
	uint32_t words;
	double number;
};

/// The words and number a numbered tooltip is drawn with: the belief tooltip reads "Belief Needed" with the shortfall
/// while the player trails in the town; every other tooltip keeps its own words and number
[[nodiscard]] Wording Worded(uint32_t index, double number);

/// A temple's health is its heart's life, 0 to 1, as a percentage
[[nodiscard]] Numbered TempleHealth(float life);

/// The prayer power that a worship site stores, as its altar shows it
[[nodiscard]] Numbered PrayerEnergy(float stored);

/// The part of its scaffold that a built workshop made, as a whole percent. The turns that are left are a share of the
/// time to make a scaffold, and the percent is what is left of 100. The game cuts the result to a whole number below 100,
/// so a workshop that makes no scaffold shows 0. A workshop that has damage has no number: the hand shows the words of the
/// tooltip as they are written.
[[nodiscard]] std::optional<Numbered> ProductionCompleted(bool repaired, int32_t makingTurns, float productionTime);

/// The tooltip of a sign that shows a need. The hunger and the life show their level as a percentage. The wood flag
/// shows the wood that its workshop requires. The sign of the people that hide shows "Pick Up".
[[nodiscard]] Numbered NeedsSign(NeedsRow row, float level, uint32_t woodRequired);

/// A village centre's people, and the places in the homes of its town
[[nodiscard]] Numbered Population(uint32_t people, uint32_t places);

/// A village store's food and wood
[[nodiscard]] Numbered Stored(uint32_t food, uint32_t wood);

/// A pile's food or wood amount, by what it holds
[[nodiscard]] Numbered PileAmount(bool food, uint32_t amount);

/// The amount over a pot, by its kind of pot: a food pile shows its food, a wood pile its wood. A plain pot, which is
/// not a pile, shows no amount.
[[nodiscard]] std::optional<Numbered> PotAmount(PotType type, uint32_t food, uint32_t wood);

/// The amount shown as the hand takes from a pile
[[nodiscard]] Numbered HeldAmount(uint32_t amount);

/// A tooltip's words with its numbers written in, as the game writes them
[[nodiscard]] std::u16string Compose(uint32_t index, std::u16string_view words, double first, std::optional<double> second);

/// A tooltip's words with a charge after them, as a worship site's icon shows it: the words, a space, the charge as a
/// whole number right aligned to three places, and a percent sign
[[nodiscard]] std::u16string WithCharge(std::u16string_view words, double charge);

/// Where the hand's tooltip hangs: the whole pixel the drawn hand's origin (at its fingertips) projects to, wherever
/// the pointer is. While the hand stays put and the pointer moves on (pouring food or wood, gripping the land, holding a
/// totem) the tooltip stays with the hand. None while the hand is behind the camera; off the screen it still counts,
/// to be kept on the screen by KeptOnScreen.
[[nodiscard]] std::optional<glm::ivec2> HandOnScreen(const glm::mat4& worldToClip, float nearClip, glm::vec3 hand,
                                                     glm::ivec2 screen);

/// The tooltip's corner by the hand, kept on the screen by its size
[[nodiscard]] glm::ivec2 KeptOnScreen(glm::ivec2 hand, glm::ivec2 screen, int size);

/// A box of whole pixels on the screen
struct PixelBox
{
	glm::ivec2 min {0};
	glm::ivec2 max {0};

	bool operator==(const PixelBox&) const = default;
};

/// The side of the mouse picture that an arrow of the tooltip points to
enum class ArrowSide : uint8_t
{
	Left,
	Right,
	Up,
	Down,
};

/// The width of the tooltip's line: the words, the gap after them, the mouse or key cap, and half the line's height
/// for each arrow at the side of the mouse
[[nodiscard]] float LineWidth(float textWidth, float iconWidth, int size, bool leftArrow, bool rightArrow, float gap);

/// The whole pixel where the line starts. Right of the hand, the line starts half its height to the left of the hand.
/// Left of the hand, it ends half its height to the right of the hand, and the start is cut down to a whole pixel.
[[nodiscard]] int LineStart(int handX, int size, float lineWidth, bool onLeft);

/// The whole pixel where the mouse or key cap starts: after the words and the gap, cut down, then after the left
/// arrow
[[nodiscard]] int IconStart(int textX, float textWidth, float gap, int size, bool leftArrow);

/// The distance from the top of the line to the top of the words: half the difference of the two heights, with its
/// fraction
[[nodiscard]] float WordsOffset(int size, int textSize);

/// The glow behind the mouse or key cap
[[nodiscard]] PixelBox IconGlow(int iconX, float iconWidth, int y, int size);

/// The glow behind the words, as high as the words
[[nodiscard]] PixelBox WordsGlow(int textX, float textWidth, int y, int size, float wordsOffset);

/// The glow behind an arrow: half the line's height long and wide, at the middle of the side of the mouse
[[nodiscard]] PixelBox ArrowGlow(ArrowSide side, int iconX, float iconWidth, int y, int size);

/// The arrow's picture: its glow box made larger by a ninth of the line's height on each side, cut down to whole
/// pixels
[[nodiscard]] PixelBox ArrowPicture(ArrowSide side, int iconX, float iconWidth, int y, int size);

/// "Cast", by the action button, where the miracle held in the hand may be cast on the thing or the land under the
/// pointer
constexpr uint32_t k_Cast = 14;
/// "Cast Circle": the same over the land for the miracles cast at a circle drawn (the storms, the tornado, the shields)
constexpr uint32_t k_CastCircle = 126;

/// The tooltip of what the hand offers to do with the miracle it holds, none where it offers nothing
[[nodiscard]] std::optional<uint32_t> HeldMiracle(magic::HeldCastOffer offer);

/// Whether the hand offers the tooltips of what is under the pointer (a pile's amount, a store's contents, a temple, a
/// village centre, a flag's need, the creature's "Interact"). Only with nothing in it: with a miracle held, poured or
/// not, it offers to cast the miracle where it may, and elsewhere only what it would over nothing (the leash's tips).
/// Tooltips forced by what the hand does (the amount it takes from a pile, a totem's share) still show.
[[nodiscard]] bool OffersOverToolTips(bool miracleInHand);

} // namespace openblack::gui::world_tooltip
