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
#include <functional>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureIdleMind.h"
#include "Enums.h"

/// Directing a creature with the leash. With the leash held in the hand and not tied, a tap of the Action button gives
/// the creature an order: on the land it goes there (or drinks, looks at its reflection, works a field, or goes home to
/// sleep), on a thing it acts on that thing. A double tap ties the leash to the thing instead, and a double tap on what
/// it is tied to, or on the creature, unties it. Every order the creature takes is answered with a nod, and marked: a
/// ring of sparkles over the place everyone sees, and for its player a throbbing yellow ring holding the species'
/// footprint.
namespace openblack::creature_leash_orders
{

/// What a tap of the Action button does with the leash
enum class Tap : uint8_t
{
	/// The leash has nothing to do with it: the tap does what it would without one
	Normal,
	/// An order to act on the thing tapped, or to go to the place tapped
	OrderOnThing,
	OrderOnLand,
	/// The leash is tied to the thing tapped, or untied back to the hand
	Tie,
	Untie,
	/// The thing's own tap, at the press: a double tap on a miracle bubble
	TapThing,
	/// Nothing at all happens
	Nothing,
};

/// The player's leash as a tap finds it
struct Leash
{
	/// The player's creature wears the leash, held by this player
	bool worn {false};
	/// What it is tied to, by entity number, if it is
	std::optional<uint32_t> tiedTo;
	/// The creature, by entity number
	uint32_t creature {0};
	/// A teleport stone carries the creature now. A single tap gives no order then, on a thing or on the land.
	bool carriedByTeleport {false};
};

/// What was tapped
struct Tapped
{
	/// The thing tapped, by entity number, or none for the land
	std::optional<uint32_t> object;
	/// The interface may act on it, and the leash may be tied to it: leash posts and worship icons are neither
	bool leashTarget {true};
	/// A miracle bubble that can be taken only once
	bool miracleBubble {false};
	/// In Creature Isle, a script can stop the leash from acting on the thing. A double tap then does nothing to it.
	bool cannotBeLeashed {false};
};

/// What a single tap does. Held untied, the leash gives an order on a thing or on the land. A tap on the creature itself
/// is an order on the creature, as on any other thing. While a teleport stone carries the creature, the tap is a normal
/// tap.
[[nodiscard]] Tap OnTap(const Leash& leash, const Tapped& tapped);
/// What the second tap of a double tap does. Tied, a double tap on what the leash is tied to, or on the creature,
/// unties it, and on anything else does nothing. Untied, it ties the leash to the thing tapped; a miracle bubble that
/// can be taken only once is taken as usual instead. Untied, it does nothing to a thing that cannot be leashed.
[[nodiscard]] Tap OnDoubleTap(const Leash& leash, const Tapped& tapped);

/// The hand's tooltips for the leash, by their place among the game's tooltips. Each shows the Action button's mouse.
constexpr uint32_t k_FocusCreatureTip = 47;
constexpr uint32_t k_DetachLeashTip = 48;
constexpr uint32_t k_AttachLeashTip = 49;
/// What the hand is over, for the leash's tooltip
struct Hovered
{
	/// The thing under the hand, by entity number, if any
	std::optional<uint32_t> object;
	/// The leash may be tied to it, and it is not a miracle bubble taken only once
	bool leashTarget {false};
	bool miracleBubble {false};
	/// How far the player's creature has grown up
	uint32_t developmentPhase {0};
};
/// The tooltip the hand shows with the leash held: "Focus Creature" over nothing, "Attach Leash" over something the
/// leash could be tied to once the creature is old enough, "Detach Leash" over what it is tied to
[[nodiscard]] std::optional<uint32_t> ToolTipFor(const Leash& leash, const Hovered& hovered);
/// The leash can be tied to things once the creature has grown up past this stage
constexpr uint32_t k_TyingPhase = 3;

/// What the creature's state allows of an order
struct Body
{
	/// The leash works, as scripts set
	bool leashWorks {true};
	float life {1.0f};
	/// How exhausted it is, 0 to 1
	float exhaustion {0.0f};
	/// A freeze miracle has stopped its mind
	bool frozen {false};
	/// A script controls the creature
	bool scriptControlled {false};
	/// A hand holds the creature
	bool held {false};
};
/// Whether the creature takes orders: not when the leash doesn't work, a hand holds it, it has no life left, it is
/// wholly exhausted, or it is frozen
[[nodiscard]] bool TakesOrders(const Body& body);
/// Whether an order stops the creature copying the player. Each order does this while the mind of the creature runs,
/// also when the creature then does not take the order.
[[nodiscard]] bool StopsCopying(const Body& body);
/// Whether it takes an order to go somewhere: as any order, and not while a script controls it (an order on a thing it
/// still takes)
[[nodiscard]] bool TakesGroundOrders(const Body& body);
/// A creature this exhausted or more takes no orders
constexpr float k_TooExhausted = 1.0f;

/// The farthest from the place it is told to go that the creature stops, and how its own height counts: it stops within
/// its height, up to this
constexpr float k_MaxArrival = 8.0f;
/// Told to go somewhere again while still carrying out an order, it runs, then waits at the place for at least this
/// many seconds and up to this many more
constexpr float k_RunWaitSeconds = 2.0f;
constexpr float k_RunWaitExtraSeconds = 3.0f;
/// A tap this near its home sends it home to sleep, when it is tired enough and its player has a citadel
constexpr float k_HomeSleepReach = 12.0f;
constexpr float k_SleepExhaustion = 0.1f;
/// Going home to sleep, it stops within its height of home, up to this
constexpr float k_MaxSleepArrival = 5.0f;
/// Carrying something, it throws it at the place from within this many times its own height
constexpr float k_ThrowReachHeights = 8.0f;
/// It is told which desire it acts on when sent farther than this
constexpr float k_TellDesireDistance = 40.0f;

/// What the creature finds at the place tapped
struct Ground
{
	/// It carries something
	bool carrying {false};
	/// Where it can stand nearest the place: the place itself, the nearest point, or nowhere
	std::optional<glm::vec2> reachable;
	/// The place itself can be stood at
	bool placeReachable {true};
	/// The place is in the sea
	bool water {false};
	/// It wants water, and its body needs some
	bool thirsty {false};
	/// A field lies at the place
	bool field {false};
	/// Its player has a citadel, how tired it is, whether it is already off to sleep, and how far the place is from its
	/// home
	bool playerHasCitadel {false};
	float exhaustion {0.0f};
	bool sleeping {false};
	std::optional<float> distanceFromHome;
	LeashType leash {LeashType::Rope};
	/// An earlier order is still being carried out
	bool orderInForce {false};
	/// Its height
	float height {0.0f};
};

/// An order on the land, as the creature takes it
struct GroundOrder
{
	enum class Kind : uint8_t
	{
		/// It can't get there: it doesn't go, and the help says so
		Inaccessible,
		Drink,
		LookAtReflection,
		/// It acts on the field at the place, as if the field had been tapped
		ActOnField,
		SleepAtHome,
		MoveTo,
		/// Carrying something, it takes it there and puts it down, or throws it there
		PutDownAt,
		ThrowAt,
	};
	Kind kind {Kind::MoveTo};
	/// Where it goes: the place, or the nearest it can reach
	glm::vec2 point {0.0f};
	/// How near the point it stops
	float arrival {0.0f};
	/// It runs there and then waits a while
	bool runAndWait {false};
	/// It answers with a nod and its acknowledging sound
	bool acknowledged {true};
	/// The place is marked
	bool marked {true};
};
/// What tapping the land with the leash tells the creature to do
[[nodiscard]] GroundOrder OnGround(glm::vec2 place, const Ground& ground);

/// What the creature makes of the thing tapped
struct Thing
{
	/// A forest, or a fish farm
	bool forest {false};
	bool fishFarm {false};
	/// For a fish farm: it is hungry, knows how to fish, and isn't full
	bool hungry {false};
	bool knowsFishing {false};
	float energy {1.0f};
	/// It carries something, and it could lift the thing
	bool carrying {false};
	bool liftable {false};
	/// The thing is a creature (another creature, or the creature itself), and how far it is from the creature
	bool creature {false};
	float distance {0.0f};
	LeashType leash {LeashType::Rope};
	float height {0.0f};
	/// On a leash, the creature only throws what it carries, and this is the egg that it throws at on each leash. Only
	/// Creature Isle has this rule.
	bool onlyHurls {false};
	bool egg {false};
	/// The creature kicks the thing around. Only Creature Isle has this rule.
	bool kickable {false};
	/// The thing is a field that the creature waters or eats from. Only Creature Isle has this rule.
	bool field {false};
	/// The creature saw enough of the water miracle to water a field, and there is a town
	bool knowsWater {false};
	bool townNear {false};
};
/// What the rules of the game change in the orders of the leash
struct OrderRules
{
	/// A creature that dies takes no orders while it is very weak
	bool dyingRefuses {false};
	/// Told to act on a field, the creature waters it or eats from it. Otherwise its desires choose.
	bool actsOnFields {false};
	/// Sent to a place in another region, the creature takes the teleport stones of its player
	bool teleportsToRegion {false};
	/// Sent far, the creature tells that it obeys the player
	bool tellsThatItObeys {true};
};
/// The base game has none of the rules, and the creature tells that it obeys. Creature Isle has all of them.
[[nodiscard]] constexpr OrderRules OrderRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.dyingRefuses = true, .actsOnFields = true, .teleportsToRegion = true, .tellsThatItObeys = false};
	}
	return {};
}
/// With less life or energy than this, or more exhaustion than the other limit, a creature that dies is very weak
constexpr float k_VeryWeakShare = 0.01f;
constexpr float k_VeryWeakExhaustion = 0.99f;
/// Whether a creature refuses each order because it dies and is very weak
[[nodiscard]] bool RefusesWhileDying(const OrderRules& rules, bool dying, float life, float energy, float exhaustion);
/// A creature on the compassion leash waters a field when it saw more than this share of the casts of the water miracle
/// that it must see to learn it
constexpr float k_WaterSeenShare = 0.7f;
[[nodiscard]] bool SawEnoughWater(uint32_t seen, float needed);
/// What the creature tries, in turn, until one is done: the first it can carry out is its order
enum class Attempt : uint8_t
{
	/// A forest tapped is an order to go to it, as a tap of the land there
	GoToForest,
	FishAndEat,
	/// Its desires choose what to do to the thing. The thing that the creature carries plays no part in the choice.
	Desires,
	/// On the aggression leash, another creature near enough is fought
	Fight,
	/// With nothing else to do, it picks up what it can lift and holds it, or looks at anything else
	Hold,
	Look,
	/// It throws what it carries at the thing, from where it stands
	Hurl,
	/// It kicks the thing around
	KickBall,
	/// It waters the field for the nearest town, or eats from the field
	WaterField,
	EatFromField,
};
/// What a creature kicks around when the player tells it to act on the thing
struct KickRules
{
	/// It kicks a football
	bool footballs {false};
	/// It kicks the static things of these kinds
	std::span<const MobileStaticInfo> statics;
};
/// In Creature Isle, a creature kicks the toy ball, the bowling ball and the ball of the trial of Yax
inline constexpr std::array<MobileStaticInfo, 3> k_IsleKickedStatics {
    MobileStaticInfo::ToyBall, MobileStaticInfo::ToyBowlingBall, static_cast<MobileStaticInfo>(74)};
/// The rule of the game that the program plays. In the base game, a creature kicks nothing on an order. In Creature
/// Isle, it kicks a football and the balls above.
[[nodiscard]] constexpr KickRules KickRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.footballs = true, .statics = k_IsleKickedStatics};
	}
	return {};
}
/// Whether the creature kicks a thing around on an order: a football, or a static thing of a kind of the rules
[[nodiscard]] bool KicksOnOrder(const KickRules& rules, bool football, std::optional<MobileStaticInfo> kind);
/// The attempts an order on a thing makes, in order. None when the creature only throws what it carries, and the thing
/// is not one to throw at: it then stops what it does and does nothing to the thing.
[[nodiscard]] std::vector<Attempt> OnThing(const Thing& thing);
/// On the aggression leash, another creature within this many times the creature's height is fought
constexpr float k_FightReachHeights = 8.0f;
/// On the aggression leash, an order on the creature itself is a fight with itself, at no distance. The fight starts as
/// each fight starts: the creature asks itself to fight and agrees, it makes itself stand still in its mind, then it
/// gives itself the order to turn and face itself. An order to itself stops the agenda (see the creature's mind), so no
/// step after the order occurs.
[[nodiscard]] std::vector<creature_mind::Step> FightItself(uint32_t self);
/// In the start of a fight, the other creature turns to face the creature that asked for this long
constexpr float k_FightFaceSeconds = 0.1f;
/// Answering an order on a fish farm, the creature doesn't nod. It does not nod when it kicks a ball either.
[[nodiscard]] bool Acknowledges(const std::vector<Attempt>& attempts);

/// What an order on a thing does after the creature starts its plan
struct AfterOrder
{
	/// Told again before the plan of the last order is done, the creature runs
	bool runsWhenToldAgain {true};
	/// On the leashes that teach, the creature learns from the order which desire to act on the thing with
	bool teaches {true};

	bool operator==(const AfterOrder&) const = default;
};
/// An order to fish does not make the creature run, and it teaches nothing
[[nodiscard]] AfterOrder AfterOrderOf(Attempt attempt);

/// What an order does to what the creature does now, as it starts the plan of the order
struct Interruption
{
	/// The creature is told to hurry (see CreatureAnimationSystemInterface::Hurry)
	bool hurries {true};
	/// The walk that it makes now stops
	bool stopsWalk {true};
	/// A pose, a dance, a fight move and a point come to their end
	bool endsBody {true};
};
/// The rule that an order on the land uses for a creature that holds something
struct GroundOrderRule
{
	/// The order also reads whether a script lets the creature drop what it holds
	bool readsMayDrop {false};
};
/// The rule of the game that the program plays. In the base game, an order on the land looks only at what the creature
/// holds. In Creature Isle, a script can stop a creature from dropping what it holds, and the order reads that too.
[[nodiscard]] constexpr GroundOrderRule GroundOrderRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.readsMayDrop = false};
	case edition::Edition::CreatureIsle:
		return {.readsMayDrop = true};
	}
	return {};
}
/// Whether an order on the land counts the creature as one that carries something. When the rule reads it, a creature
/// that may not drop what it holds counts as a creature with empty hands.
[[nodiscard]] constexpr bool CarriesForGroundOrder(const GroundOrderRule& rule, bool holds, bool mayDrop)
{
	return holds && (mayDrop || !rule.readsMayDrop);
}
/// An order on the land. With empty hands, the creature hurries, stops its walk and ends what its body does. When it
/// already walks to a point in a forced plan, it does none of these. When it carries something, it stops and ends what
/// its body does, but does not hurry.
[[nodiscard]] Interruption OnGroundInterrupts(bool carrying, bool forcedWalkToPoint);
/// An order on a thing. The creature hurries and ends what its body does, and its walk continues. Told to fish or to kick
/// a ball, it does not hurry, and its walk stops. Told to throw what it carries, it hurries and its walk stops.
[[nodiscard]] Interruption OnThingInterrupts(const std::vector<Attempt>& attempts);
/// The walk back into the area that the leash holds the creature in: it hurries and ends what its body does, and its
/// walk continues
constexpr Interruption k_WalkBackInterrupts {.hurries = true, .stopsWalk = false, .endsBody = true};

/// The actions of the game's table the orders are carried out as
constexpr std::string_view k_MoveAction = "MoveToPos";
constexpr std::string_view k_DrinkAction = "DrinkFromTheSea";
constexpr std::string_view k_ReflectionAction = "LookAtReflection";
/// The order to sleep at home is the action to sleep at home, so that the plan keeps a record of it
constexpr std::string_view k_SleepAction = "SleepAtHome";
constexpr std::string_view k_HoldAction = "HoldObject";
constexpr std::string_view k_LookAction = "ExamineByLooking";
constexpr std::string_view k_FightAction = "Fight";
constexpr std::string_view k_FishAction = "FishAndEat";
constexpr std::string_view k_HurlAction = "HurlObjectInHand";
constexpr std::string_view k_WaterFieldAction = "WaterField";
/// The data of the game gives the action to eat from a field this name
constexpr std::string_view k_EatFromFieldAction = "EatFromContainer";
constexpr std::string_view k_KickBallAction = "KickBallAround";

/// The agendas of the orders, for the creature's mind to carry out.
/// Walking to a point, looking at it as it goes, stopping within a distance; running instead, and waiting there some
/// seconds after
[[nodiscard]] std::vector<creature_mind::Step> MoveTo(glm::vec2 point, float arrival, bool run, float waitSeconds);
/// How long it waits after running to the place: the least and a random part of the extra seconds, counted in whole
/// game turns
[[nodiscard]] float RunWaitSeconds(float extraSeconds, float turnsPerSecond);
/// The random part of the wait after a run, drawn from the synced float numbers below k_RunWaitExtraSeconds. A walk has
/// no wait and draws nothing.
[[nodiscard]] float RunWaitExtraSeconds(bool run, const std::function<float(float)>& floatRandom);
/// Walking home and sleeping there, then the sleep's own agenda
[[nodiscard]] std::vector<creature_mind::Step> SleepAtHome(glm::vec2 home, float height,
                                                           std::vector<creature_mind::Step> sleep);
/// Taking what it carries to a point and putting it down there at rest, or throwing it at the point from near enough
[[nodiscard]] std::vector<creature_mind::Step> PutDownAt(glm::vec2 point, float height);
[[nodiscard]] std::vector<creature_mind::Step> ThrowAt(glm::vec2 point, float height);
/// Holding something: picking it up if it doesn't hold it already, turning to face the player, playing with it once if
/// it has hardly looked such a thing over before (by a random choice of how, 0 to 3), then waiting holding it, facing the
/// player, for the seconds given
[[nodiscard]] std::vector<creature_mind::Step> Hold(uint32_t object, bool alreadyHeld, std::optional<uint32_t> playWith,
                                                    float waitSeconds);
/// Looking at its reflection: going to the water, looking down a second, a dazed look, looking down a while, over to
/// the shore, a while there, the dazed look again, back to the water and looking down a while; each walk stops within
/// twice its height. The waits are counted in whole game turns.
[[nodiscard]] std::vector<creature_mind::Step> LookAtReflection(glm::vec2 water, glm::vec2 shore, float height,
                                                                float turnsPerSecond);
/// It plays with what it holds once if it has done so fewer times than this with things of that kind
constexpr uint32_t k_HoldPlayLimit = 2;
/// How long it holds the thing, in seconds: at least this, and up to this many more
constexpr float k_HoldSeconds = 40.0f;
constexpr float k_HoldExtraSeconds = 10.0f;
/// How long it holds the thing, with a random part of the extra seconds, in whole game turns
[[nodiscard]] float HoldSeconds(float extraSeconds, float turnsPerSecond);

/// The target marker.
/// The sparkles over the target last this many game turns before fading
constexpr int k_SparkleTurns = 20;
/// The ring hangs this far above the land point, or above the top of the thing
constexpr float k_MarkerLift = 2.0f;
/// Where the ring hangs: above a thing's top, by its point on the land and its height, or above a point of the land
[[nodiscard]] glm::vec3 MarkerOverThing(glm::vec3 point, float height);
[[nodiscard]] glm::vec3 MarkerOverLand(glm::vec3 point);
/// The footprint inside the ring is this much the ring's size, turned a quarter turn
constexpr float k_FootprintShare = 0.7f;
/// The footprint turns a quarter turn to the left on the screen, so the top of its picture points to the left
constexpr float k_FootprintTurn = 0.5f * std::numbers::pi_v<float>;
/// The half width and half height of the footprint before its quarter turn, from the half size of the ring. Its width
/// comes from the height of the ring, so after the turn it stands as tall as 0.7 of the ring. Its height takes the
/// share two times, so after the turn it is only 0.49 of the width of the ring (see the vanilla bugs list).
[[nodiscard]] glm::vec2 FootprintSize(glm::vec2 ring);
/// The player sees the marker only while the land shows: not in the temple, and not while a video covers the screen or
/// the falling spell hides the world
[[nodiscard]] bool MarkerShown(bool inTemple, bool worldHidden);
/// The sheet's picture of the plain ring, and the footprint of a species, by its row in the game's creature tables
constexpr uint8_t k_RingCell = 56;
[[nodiscard]] uint8_t FootprintCell(size_t speciesRow);

} // namespace openblack::creature_leash_orders
