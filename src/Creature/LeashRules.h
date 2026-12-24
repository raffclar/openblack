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

#include <array>
#include <optional>
#include <vector>

#include <glm/vec2.hpp>

#include "Common/Edition.h"
#include "Creature/CreatureDesires.h"
#include "Creature/LeashRope.h"
#include "Enums.h"

/// How the player leads a creature on a leash. There are three leashes: the learning leash (a plain rope), which makes
/// the creature watch and copy the player more keenly, and the aggression and compassion leashes, which make it angry or
/// kind for as long as it wears them. Held in the hand, the leash is as long as the creature is big; tied to something,
/// it is as long as the creature is far from it. When the creature is further than the full length of the leash from the
/// hand, or from the thing that holds the leash, it stops what it does and walks back.
namespace openblack::creature_leash
{

/// The leashes in the order the citadel hangs them and the creature knows them
constexpr std::array<LeashType, 3> k_Types = {LeashType::Evil, LeashType::Rope, LeashType::Good};
/// A leash's place in k_Types, or none for no leash
[[nodiscard]] std::optional<size_t> IndexOf(LeashType type);
[[nodiscard]] const char* Name(LeashType type);

/// The rope's length at rest and pulled fully taut
struct Lengths
{
	float slack;
	float max;
};
/// Held in the hand, the leash is as long as the creature is big: with s fifteen times its size, slack is 0.7 s + 22
/// and full length 3 s + 32
[[nodiscard]] Lengths InHand(float creatureSize);

/// Tied to a thing that is not a tree, the full length is 1.5 times the distance from the creature to the thing at the
/// time of the tie. The full length is between 180 and 360. The slack length is half of the full length. A villager,
/// a creature and a thing that moves use this rule too.
[[nodiscard]] Lengths TiedToThing(float distance);
/// Tied to a tree, the full length is six times the height of the creature, with a maximum of 40. The slack length is
/// half of the full length. Thus a tree keeps the creature near it.
[[nodiscard]] Lengths TiedToTree(float creatureHeight);

/// The rope's look for each leash: which band of the leash texture it shows, and its width. The compassion leash is
/// thicker.
[[nodiscard]] leash_rope::Look LookFor(LeashType type);

/// The desire a leash makes dominant every turn the creature wears it, and whenever the player picks it while it is on:
/// anger on the aggression leash and compassion on the compassion leash; nothing on the learning leash, which instead
/// lets go of a desire made dominant before.
[[nodiscard]] std::optional<creature_desires::Desire> ForcedDesireFor(LeashType type);
/// Whether taking the leash off lets go of the desire made dominant: yes, unless the leash its player has chosen is the
/// learning leash. The other desires are then free again at once.
[[nodiscard]] bool TakingOffEndsDominantDesire(LeashType chosen);
/// What a leash that goes on, or a change of the worn leash, does to one of the player's leashes on the temple:
/// - The leash on the temple of the same kind becomes the picked one (true).
/// - The other two leashes on the temple are not picked (false).
/// - A kind that the temple does not hang (no leash) keeps the picked leash as it is (no value).
/// The player must have a temple with its leashes. A leash that comes off keeps the picked leash.
[[nodiscard]] std::optional<bool> PostPickedFor(LeashType post, LeashType worn);
/// Whether the player can change the leash of their creature. The player cannot do this while a nice or nasty spell
/// is on the creature. The nice and nasty spells themselves change the leash, and the player cannot change it back.
[[nodiscard]] bool PlayerCanChangeType(bool niceSpellOn, bool nastySpellOn);
/// What changes the leash of a creature
enum class TypeChangeBy : uint8_t
{
	/// The player, a script or the game for the player
	Player,
	/// A nice or nasty spell as it takes hold
	Spell,
};
/// Whether the leash can change to a type. Only a leash that the creature knows can be picked. A spell can give any
/// leash.
[[nodiscard]] bool TypeChangeAllowed(bool known, TypeChangeBy by);
/// How long the leash's desire holds the creature's other desires (but its bodily needs) down, in seconds
constexpr float k_ForcedDesireSeconds = 36000.0f;
/// How long a creature tied to a village it wants to impress holds its other desires down, in seconds
constexpr float k_ImpressTownSeconds = 120.0f;
/// Whether a tie to a town centre makes the creature want to impress above all for a while. This occurs when the leash
/// that its player chose last is not the aggression leash. The leash does not have to hold.
[[nodiscard]] bool TieToTownCentreImpresses(LeashType chosen);

/// What a creature tied to a village's centre (or its totem) knows of the village
struct TiedTown
{
	/// The leash isn't the aggression leash
	LeashType leash {LeashType::Rope};
	/// The creature's strongest desire is already to impress
	bool impressing {false};
	/// The creature belongs to a player, and the village to the creature's player
	bool creatureHasPlayer {false};
	bool ownersTown {false};
	/// The village's belief in the creature's player, and the most it believes in any other player
	float beliefInOwner {0.0f};
	float mostOtherBelief {0.0f};
};
/// Tied to a village on any leash but aggression, the creature is made to want to impress it, unless that is already
/// its strongest desire or the village is firmly its player's: theirs, and believing in them more than half as much as
/// in any other player (any village of its own when it has no player)
[[nodiscard]] bool ImpressesTown(const TiedTown& town);

/// Each sighting of a miracle counts once, three times while the creature wears the learning leash
[[nodiscard]] uint32_t MiracleSightingWeight(bool learningLeash);

/// How the leash leads the plan of the creature
enum class Lead : uint8_t
{
	/// The leash does not lead the plan
	None,
	/// The leash leads a walk back into its area, or a cast of a miracle after a reaction
	Pull,
	/// The player gave an order with the leash. The creature can refuse the order, and the leash still leads it.
	Order,
};
/// A forced plan that the leash leads does not stop the creature from taking up reactions
[[nodiscard]] bool LeadsPlan(Lead lead);
/// What the leash gives the creature when the player gives an order with the leash on the land or on a thing, or ties
/// the leash with the hand. A leash that is on and that works leads the creature by the order. This is so also when
/// the creature refuses the order. The lead stays until a turn with no plan, until the creature stops what it does, or
/// until the leash comes off. A leash that is off or that does not work sends no order and changes nothing.
[[nodiscard]] Lead LeadAfterOrder(Lead before, bool leashOn, bool leashWorks);

/// How each game does the walk back into the area that holds a creature. The game selects the rules one time, when it
/// starts.
struct WalkBackRules
{
	/// The base game measures the distance to the centre across the land. Creature Isle measures it in three dimensions,
	/// from the height of the land plus the altitude at each map position.
	bool distanceWithHeight {false};
	/// In Creature Isle, a creature whose action is the death does not walk back
	bool deathStays {false};
	/// The share of the radius that the ring of arrival starts from: all of the radius in the base game, 0.7 of it in
	/// Creature Isle
	float arrivalShare {1.0f};

	bool operator==(const WalkBackRules&) const = default;
};
/// The rules of the walk back in each game
[[nodiscard]] constexpr WalkBackRules WalkBackRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.distanceWithHeight = false, .deathStays = false, .arrivalShare = 1.0f};
	case edition::Edition::CreatureIsle:
		return {.distanceWithHeight = true, .deathStays = true, .arrivalShare = 0.7f};
	}
	return {};
}

/// The data that tells if the creature walks back into the area that holds it in this turn
struct Confinement
{
	/// The radius of the area. The area does not hold the creature when the radius is 0.
	float radius {0.0f};
	bool leashed {false};
	/// The leash works, as the scripts set it
	bool leashWorks {true};
	/// The creature does an order that the player gave with the leash
	bool orderInForce {false};
	/// How the leash leads the creature
	Lead lead {Lead::None};
	/// The creature copies an action of the player
	bool mimicking {false};
	/// A script controls the creature
	bool scriptControlled {false};
	/// The creature uses a teleport stone
	bool teleporting {false};
	/// The distance from the creature to the centre of the area
	float distance {0.0f};
	/// A creature can walk on the land at the centre of the area
	bool centreOpen {true};
	/// The distance from the place that the creature walks back to, to the centre of the area. It is empty when the
	/// creature does not walk back.
	std::optional<float> returnToCentre;
	/// The creature clears a thing out of its way
	bool clearingWay {false};
	/// The rules of the game do not let a creature in the action of its death walk back, and the action of this creature
	/// is its death
	bool deathStays {false};
};
/// When the creature walks back already, it walks back again only if the centre is this far from the place that it
/// walks to: half the radius, but not less than 5
constexpr float k_ReturnShare = 0.5f;
constexpr float k_ReturnLeast = 5.0f;
/// The creature walks back when it is further than the radius from the centre, unless one of these is true:
/// - the area does not hold it, or it wears a leash that does not work
/// - it does an order of the leash, it copies the player, a script controls it, or it uses a teleport stone
/// - the leash leads it by an order, also by an order that it refused
/// - it clears a thing out of its way
/// - in Creature Isle, its action is its death
/// - a creature cannot walk on the land at the centre
/// - it walks back already, to a place near the centre
[[nodiscard]] bool WalksBack(const Confinement& confinement);
/// The creature walks back faster when it is further away. At twice the radius or more, it adds 0.8 to its walk speed.
constexpr float k_ReturnMostExtraSpeed = 0.8f;
[[nodiscard]] float ReturnExtraSpeed(float distance, float radius);
/// The ring of arrival around the centre: the radius, or the height of the creature if that is more. The creature walks
/// onto the centre. The ring only lets it stop before the centre when an obstacle near the centre is in the way.
[[nodiscard]] float ReturnArrival(float radius, float height);
/// Whether the action of the walk back continues: the mind still does the agenda that the walk back gave it, and the
/// agenda has steps that it did not do. Any end of that action ends the walk back.
[[nodiscard]] bool ReturnInForce(uint32_t walkSerial, uint32_t agendaSerial, size_t step, size_t steps);

/// What an order of the leash knows about the mind of the creature after the order
struct OrderAgenda
{
	/// The agenda that the order gave the mind, and the agenda of the mind now
	uint32_t orderSerial {0};
	uint32_t agendaSerial {0};
	size_t step {0};
	size_t steps {0};
	/// No plan runs, but the mind keeps a plan with no agenda. The creature did not stop what it does after that.
	bool planKept {false};
	/// The leash leads the creature. A turn with no plan and each stop of what the creature does remove this mark.
	bool ledByLeash {false};
};
/// The order is in force while the mind does the agenda that the order gave it. When the plan of the order has no
/// steps, the order stays in force until the leash does not lead the creature.
[[nodiscard]] bool OrderInForce(const OrderAgenda& agenda);
/// The mark of the order stays while the order is in force. When the plan of the order has no steps, the mark stays
/// until the creature stops what it does.
[[nodiscard]] bool OrderMarked(const OrderAgenda& agenda);

/// Free of its home only within 140 of it, and only if its player has a temple
constexpr float k_HomeRange = 140.0f;
[[nodiscard]] bool FreeOfHome(float distanceFromHome, bool playerHasTemple);
/// Kept at home while it starts to grow up, within 12 of it
constexpr float k_HomeConfinement = 12.0f;
/// Kept within an area: a radius is set, unless it is on a leash that doesn't work
[[nodiscard]] bool IsConfined(float radius, bool leashed, bool leashWorks);
/// Whether the area that holds the creature stops it from acting on a thing outside the area. A creature that wants to
/// hang around at home can still act on a part of a temple outside the area: a temple's heart, a worship site or an
/// altar. The rule applies to the temple of each player.
[[nodiscard]] bool AreaStopsAct(bool wantsToHangAroundAtHome, bool templePart);

/// What decides whether the area that holds the creature refuses a walk of a new agenda
struct AgendaArea
{
	float radius {0.0f};
	bool leashed {false};
	bool leashWorks {true};
	/// The centre of the area, on the ground
	glm::vec2 centre {0.0f};
	/// The creature walks back into the area
	bool walkingBack {false};
	bool scriptControlled {false};
	/// The plan takes the creature to a teleport stone
	bool toTeleport {false};
	/// In Creature Isle, the home of a tyke on the ground, and its largest distance from that home
	struct TykeHome
	{
		glm::vec2 home {0.0f};
		float largest {0.0f};
	};
	/// Only a tyke has a home for this rule
	std::optional<TykeHome> tykeHome;
};
/// A new agenda cannot walk to a point that is further than the radius from the centre of the area that holds the
/// creature. The area does not refuse a walk in these conditions:
/// - the area does not hold the creature
/// - the creature walks back into the area, a script controls it, or its plan takes it to a teleport stone
/// In Creature Isle, the area that holds a tyke also refuses a walk to a point further from the home of the tyke than its
/// largest distance from home. This part of the rule also refuses a walk to a teleport stone.
/// When the area refuses a walk, the creature gives up the plan, and its action fails. While the area holds the
/// creature, the creature does not want that action. It forgets the failure when a leash comes off it.
[[nodiscard]] bool RefusesWalk(const AgendaArea& area, glm::vec2 destination);

/// Leashed to another creature on the aggression leash, the other gets angry too within eight times the leashed
/// creature's height
constexpr float k_AngerOtherReach = 8.0f;
/// Leashed to another creature, how nice each finds the other goes down (aggression) or up (compassion) by 0.1 at the
/// first turn, then whenever more than 600 turns have passed since the other creature's feelings were last touched so
/// (by a leash or by the effect of a creature)
constexpr uint32_t k_AttitudeTurns = 600;
constexpr float k_AttitudeStep = 0.1f;
/// How much nicer each finds the other each time, none on the learning leash. A change of zero still teaches the creature.
[[nodiscard]] float AttitudeChange(LeashType type);
/// Whether the feelings are touched this turn, given the turn the other creature's were last touched by a leash or by
/// the effect of a creature
[[nodiscard]] bool AttitudeDue(std::optional<uint32_t> lastTurn, uint32_t turn);

/// A lesson the creature learns about something the player showed it on a leash: how much more the desire is what to
/// act on it with
struct Lesson
{
	creature_desires::Desire desire;
	float change;
};
/// On the aggression leash, what the player shows the creature teaches it anger (+1) over compassion (-1), or over
/// befriending when it is another creature; the compassion leash teaches the reverse; the learning leash nothing
[[nodiscard]] std::vector<Lesson> LessonsFor(LeashType type, bool objectIsCreature);

/// What the leash tells the creature's mind, for its planner and its learning to act on
struct MindHooks
{
	/// The turn that how nice this creature finds another creature last changed, for a creature leashed to this one or
	/// for the effect of a creature on this one
	std::optional<uint32_t> attitudeTurn;
	/// Wearing the learning leash in its player's hand, it copies the player's actions that need it
	bool learningInHand {false};
	/// How much each miracle seen counts towards learning it
	uint32_t miracleSightingWeight {1};
	/// Things the player showed it, by entity number, and the leash they were shown on
	struct Shown
	{
		uint32_t object;
		LeashType type;
		std::vector<Lesson> lessons;
	};
	std::vector<Shown> shown;
	/// Things it was told to act on, by entity number
	std::vector<uint32_t> actOn;
	/// How much nicer it finds other creatures, by entity number
	struct Attitude
	{
		uint32_t creature;
		float change;
	};
	std::vector<Attitude> attitudes;
};

/// Tells if the sound of a tied leash comes from the thing that holds the leash. The local player hears the leash of
/// their own creature without a place. The leash of each other creature makes its sound at the thing.
[[nodiscard]] constexpr bool TieSoundIsPlaced(PlayerNames creatureOwner, PlayerNames localPlayer)
{
	return creatureOwner != localPlayer;
}

/// The thing that ties the leash of a creature to a thing
enum class TieSource : uint8_t
{
	/// The hand of the player
	Hand,
	/// A land script
	Script,
	/// The hand of a computer god
	ComputerGod,
	/// A saved game that loads a leash that was tied
	LoadedGame,
};

/// What a tie does in addition to the tie itself
struct TieEffects
{
	/// One of the two tie sounds plays
	bool sound;
	/// The creature learns from the leash about the thing, as when the player shows it the thing
	bool lessons;
	/// What the creature does stops as a failure, its walk stops and its pose ends
	bool failsAction;
	/// The creature acts on the thing at once, as for an order on the thing
	bool actsOnThing;
	/// A tie to a town centre can make the creature want to impress above all for a while
	bool townCentreDesire;
};

/// Only the hand of the player stops what the creature does and makes it act on the thing. A script or a computer god
/// only ties the leash. A loaded game puts the tie back as it was, with no sound, no lesson and no new desire.
[[nodiscard]] constexpr TieEffects EffectsOf(TieSource source)
{
	switch (source)
	{
	case TieSource::Hand:
		return {.sound = true, .lessons = true, .failsAction = true, .actsOnThing = true, .townCentreDesire = true};
	case TieSource::Script:
	case TieSource::ComputerGod:
		return {.sound = true, .lessons = true, .failsAction = false, .actsOnThing = false, .townCentreDesire = true};
	case TieSource::LoadedGame:
		break;
	}
	return {.sound = false, .lessons = false, .failsAction = false, .actsOnThing = false, .townCentreDesire = false};
}

/// The two leash-attach sounds play in turn, and the first sound plays first. A tie and the leash put back in the hand
/// each have one of these. Each one keeps its turn for all the creatures until the game stops.
class AttachSoundTurns
{
public:
	/// Gives 0 for the first sound or 1 for the second sound, and gives the turn to the other sound
	[[nodiscard]] constexpr int Next()
	{
		const int sound = _second ? 1 : 0;
		_second = !_second;
		return sound;
	}

private:
	bool _second {false};
};

} // namespace openblack::creature_leash
