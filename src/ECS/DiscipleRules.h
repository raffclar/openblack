/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "3D/MapCoords.h"
#include "Enums.h"

/// The rules of disciples: a villager held in the player's hand takes up the work of what it is held near, a field, a
/// tree, a fish farm, a building to build, a house to move into, another town to preach to or trade with, a villager to
/// breed with, and keeps at it once put down. Free of the game's state so they can be tested on their own.
namespace openblack::disciple
{

/// Things are looked for in this many map cells round the held villager, its own cell first
inline constexpr size_t k_CellsSearched = 9;
/// How far from a thing's edge its interest falls away to nothing, in metres
inline constexpr float k_InterestReach = 6.0f;
/// A thing of less interest than this isn't looked at at all
inline constexpr float k_LeastInterest = 0.001f;

/// How much a thing held near draws the villager: the game's distance falloff of the gap between their edges (none when
/// they overlap) out to six metres, times how much its kind draws villagers
[[nodiscard]] float Interest(float edgeGap, float kindDesire);

/// The things worth looking at, in the order they are looked at: the most interesting first, those of equal interest in
/// the order they were found. Things of too little interest are left out.
[[nodiscard]] std::vector<size_t> OrderByInterest(std::span<const float> interests);

/// What a thing near the held villager is, as the choice reads it
enum class NearKind : uint8_t
{
	/// Any building of a town other than those below, such as a creche, a graveyard, a wonder or the totem, or another
	/// thing with the fixed mark, such as the temple, an altar or a teleport stone
	Building,
	/// A house people live in
	House,
	StoragePit,
	TownCentre,
	Workshop,
	WorshipSite,
	Field,
	Tree,
	/// A wood the land is laid out with
	Forest,
	FishFarm,
	Villager,
	/// A thing that offers no work, such as an animal, a creature, a pot or a firefly
	Other,
};

/// What the choice needs to know of a thing held near
struct NearFacts
{
	NearKind kind {NearKind::Building};
	/// The player the thing belongs to, its town's; none for a thing of no town
	std::optional<PlayerNames> owner;
	/// Whether it belongs to a town, and whether that town can be lived in
	bool hasTown {false};
	bool townHabitable {true};
	/// A building or field: whether it is built up, whether it is whole, and whether it works (built and not broken)
	bool built {true};
	bool repaired {true};
	bool functional {true};
	/// A house: whether it has room for another adult, and whether it is the held villager's own home
	bool roomForAdults {false};
	bool heldVillagersHome {false};
	/// Whether it is of the held villager's town
	bool heldVillagersTown {false};
	/// A town centre: whether its town has room for another villager
	bool townHasRoom {false};
	/// A worship site: whether it is the held villager's town's
	bool heldVillagersWorshipSite {false};
	/// Another villager: whether it is about its life, of an age to make love, and a man
	bool villagerFunctional {false};
	bool villagerSexuallyActive {false};
	bool villagerMale {false};
};

/// What the choice needs to know of the held villager and the hand holding it
struct HeldFacts
{
	/// The player of the hand holding it, and its own player
	std::optional<PlayerNames> hand;
	std::optional<PlayerNames> villager;
	bool sexuallyActive {false};
	bool male {false};
	bool child {false};
	/// It takes up no work but worship (for a child), as RefusesWork tells
	bool otherwiseRefused {false};
};

/// What can stop a held villager from taking up work
struct HeldRefusal
{
	/// A script holds it
	bool scriptControlled {false};
	/// It is dead, or its death has started
	bool notAlive {false};
	/// A script made it a walking skeleton
	bool skeleton {false};
	/// It plays in a football match
	bool inFootballMatch {false};
};
/// Whether a held villager takes up no work but worship (for a child): true when one of these things is true
[[nodiscard]] bool RefusesWork(const HeldRefusal& refusal);

/// The work a thing offers the held villager, if any
[[nodiscard]] VillagerDisciple Offered(const NearFacts& near, const HeldFacts& held);

/// The work the held villager takes up, and which of the things looked at (by its index there) offered it
struct Choice
{
	VillagerDisciple type {VillagerDisciple::None};
	std::optional<size_t> from;
};

/// Each game turn in the hand the villager takes up the work of the first thing, in the order looked at, that offers it
/// some it can take. A child, or one otherwise refused, takes up only worship, and only a child that. With nothing
/// offering, it goes back to the work it had when it was picked up.
[[nodiscard]] Choice ChooseWhileHeld(std::span<const NearFacts> ordered, const HeldFacts& held, VillagerDisciple atPickUp);
/// Only a villager in the player's hand looks for work about it. In a creature's hand it keeps the work it has.
[[nodiscard]] constexpr bool LooksForWorkWhileHeld(bool inCreaturesHand)
{
	return !inCreaturesHand;
}

/// The work a villager is taken to have had as it is picked up: a missionary picked up has given up preaching. A
/// villager that follows a disciple, and did not start the work yet, has the work that it follows. If nothing offers it
/// other work in the hand, it becomes a disciple of that work.
[[nodiscard]] VillagerDisciple AtPickUp(VillagerDisciple current, VillagerDisciple following = VillagerDisciple::None);

/// Whether a villager goes for any wood that it has room for. The game reads the work of a disciple and also the work
/// of a follower that did not start the work yet. Thus a follower of a forester, a builder or a craftsman also goes
/// for the wood.
[[nodiscard]] bool GoesForAnyWood(VillagerDisciple current, VillagerDisciple following = VillagerDisciple::None);

/// Whether a villager that comes down out of the physics keeps the mark of the player's hand. It keeps the mark when it
/// had no body, or when the hand put it down on the land. A villager that flew loses the mark, so it does not set about
/// work as a disciple when it lands.
[[nodiscard]] constexpr bool KeepsHandMarkOnLanding(bool hadBody, bool putDownOnLand)
{
	return !hadBody || putDownOnLand;
}

/// Whether a villager that lands ends its villager-in-hand reaction in this turn. A disciple that the hand put down ends
/// it only when its landing clip has played. Any other villager ends it in each turn of its landing.
[[nodiscard]] bool EndsInHandReaction(bool putDownAsDisciple, bool landingPlayed);

/// What the disciples of each kind are and do once made, as the game's table of disciples has them
struct Kind
{
	/// The state it is put in as it lands by a thing, none for walking up to the thing and looking at it first
	VillagerStates landingState {VillagerStates::InvalidState};
	/// Others of its town about it take up the same work, once, when it sets about its work
	bool leadsFollowers {false};
	/// It glows, and shows its symbol in or under the hand
	bool glows {false};
	/// With no work to be had it waits by the town centre
	bool waitsWhenIdle {false};
	/// The town desire making it moves its player's alignment; none for no desire
	std::optional<TownDesireInfo> desire;
	/// Put by a thing of another town, it moves into that town
	bool movesIntoTown {false};
	/// It goes for any wood it sees lying about that it has room for
	bool goesForAnyWood {false};
};
[[nodiscard]] Kind KindOf(VillagerDisciple type);

/// When a disciple looks for its work
enum class Decision : uint8_t
{
	/// It decides what to do next, as each villager does
	WhatToDo,
	/// It waits by the town centre, and its wait comes to an end
	AfterWait,
};
/// Whether the villagers of its town near a disciple can follow it when it starts its work. Only a kind with followers
/// calls them, and only when it decides what to do. A disciple that finds work at the end of a wait calls none.
[[nodiscard]] bool CallsFollowers(VillagerDisciple type, Decision from);

/// The work a script names for a villager by its number: one of the kinds from none to coming from the vortex, nothing
/// for any other number (the villager is left as it is)
[[nodiscard]] std::optional<VillagerDisciple> FromScript(int32_t number);

/// The cell of the hand's symbol sheet showing a disciple of a kind, eight to a row; none for a kind with no symbol
[[nodiscard]] std::optional<uint32_t> SymbolCell(VillagerDisciple type);
/// How big the symbol is drawn, as a sprite facing the camera this far from it, so that it is the same size on the
/// screen wherever it is. The game made it 16 pixels wide over half the screen's width, which on bigger screens made it
/// smaller; here it takes the same share of a 4:3 screen, or of the 4:3 middle of a wider one, as it does on the game's
/// default 800 by 600 screen, where it is exactly the game's size. Never smaller than the least sprite size
[[nodiscard]] float SymbolSize(float distance, int32_t screenWidth, int32_t screenHeight);

/// The guidance bank's sample that says a disciple was made, none for a kind with nothing to say. A villager made to
/// move house is said one of two ways, at random by `chance` (0 to 1), and an evil player's way differs.
[[nodiscard]] std::optional<uint32_t> MadeSample(VillagerDisciple type, float playerAlignment, float chance);
/// Whether the sample of a kind needs the random `chance`. Only a villager made to move house needs it, so the game
/// draws no number for the other kinds.
[[nodiscard]] constexpr bool MadeSampleNeedsChance(VillagerDisciple type)
{
	return type == VillagerDisciple::ChangeHouse;
}

/// How making a disciple moves its player's alignment, before the player's alignment damps it: good when its town wants
/// what it does more than the good threshold, evil when less than the evil one, nothing between or for a kind serving no
/// desire
[[nodiscard]] float AlignmentForMaking(std::optional<float> townDesire, float evilBelow, float goodAbove, float change);
/// A change of alignment as the player's alignment damps it: a change the way the player already leans counts for less,
/// the other way for more, by half the player's alignment
[[nodiscard]] float DampedAlignment(float playerAlignment, float change);

/// Where an idle disciple waits, from the town centre: a little beyond its edge, within an eighth of a turn either side
/// of the side the disciple comes from (the angle and distance to step from the centre)
struct WaitStep
{
	float radians;
	float metres;
};
/// `towardsDisciple` is the angle from the centre to the disciple; `random(limit)` gives a number from 0 to limit, the
/// angle's taken first
[[nodiscard]] WaitStep WaitStepFromCentre(float towardsDisciple, float centreRadius, const std::function<float(float)>& random);

/// What the turn's checks of a villager know when they do not look at its needs
struct WaitFacts
{
	VillagerDisciple type {VillagerDisciple::None};
	/// The state that the villager works towards
	VillagerStates finalState {VillagerStates::InvalidState};
	/// The villager has a town, and the wants of that town changed
	bool townWantsChanged {false};
};
/// Whether a disciple that waits for work decides again at once. A disciple of a work that waits when idle does this
/// when it waits and the wants of its town change. A follower is not a disciple and does not do this.
[[nodiscard]] bool DecidesAgainAfterWait(const WaitFacts& facts);

/// Whether a load gives the glow to a villager that follows a disciple. A load gives each villager the glow of the work
/// in its disciple field. The field of a follower holds the work that it follows until it starts that work. Then the
/// field holds none.
[[nodiscard]] bool FollowerGlowsAfterLoad(VillagerDisciple follows);

/// An idle disciple looks for work again this many game turns after finding none
inline constexpr int32_t k_IdleRetryTurns = 300;

/// A villager made a disciple walks up to the thing it was put by when farther than this from its edge
inline constexpr float k_InspectReach = 5.0f;

/// The goal of the walk of a disciple that inspects a thing. The game finds the game angle from the point of the thing
/// to the disciple, and then uses the number of that angle as radians. Thus the step from the point does not go
/// towards the disciple, as in the game (see docs/vanilla-bugs.md). The step goes from the point in metres. The sum
/// changes back to a map position. The altitude is the height of the point less the ground at the goal, as in the game.
/// `groundAt` gives the height of the ground at a map position.
[[nodiscard]] map_coords::MapCoords InspectGoal(const map_coords::MapCoords& point, const map_coords::MapCoords& walker,
                                                float distance,
                                                const std::function<float(const map_coords::MapCoords&)>& groundAt);

} // namespace openblack::disciple
