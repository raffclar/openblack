/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureObjectActions.h"

#include <algorithm>

#include <glm/geometric.hpp>

using namespace openblack;
using namespace openblack::creature_object_actions;

std::string_view creature_object_actions::Name(Kind kind)
{
	switch (kind)
	{
	case Kind::PickUp:
		return "Picking up";
	case Kind::PutDown:
		return "Putting down";
	case Kind::Discard:
		return "Tossing away";
	case Kind::Eat:
		return "Eating what it holds";
	case Kind::Keep:
		return "Looking over what it holds";
	case Kind::Throw:
		return "Throwing";
	case Kind::Destroy:
		return "Knocking down";
	case Kind::Point:
		return "Pointing";
	case Kind::Catch:
		return "Catching";
	case Kind::TakeFromHand:
		return "Taking from the hand";
	case Kind::Kick:
		return "Kicking";
	}
	return "Nothing";
}

bool creature_object_actions::Hurries(Kind kind)
{
	switch (kind)
	{
	case Kind::PickUp:
	case Kind::PutDown:
	case Kind::Discard:
	case Kind::Eat:
	case Kind::Keep:
	case Kind::Destroy:
	case Kind::Point:
		return true;
	case Kind::Throw:
	case Kind::Catch:
	case Kind::TakeFromHand:
	case Kind::Kick:
		return false;
	}
	return false;
}

bool creature_object_actions::BodyStarted(Kind kind, bool playing, bool turnsForIt)
{
	// Only these actions turn on the spot as a part of the body action
	const bool turnBelongs = kind == Kind::PickUp || kind == Kind::Destroy || kind == Kind::Throw || kind == Kind::Point;
	return playing || (turnsForIt && turnBelongs);
}

creature_object_actions::PlanStop creature_object_actions::OnPlanStop(Kind kind, bool playing, bool turnsForIt)
{
	if (!BodyStarted(kind, playing, turnsForIt))
	{
		return PlanStop::Stops;
	}
	return kind == Kind::Point ? PlanStop::EndsPoint : PlanStop::PlaysOn;
}

creature_object_actions::EatStop creature_object_actions::OnEatStop(bool playing, bool bitten, bool holds)
{
	if (bitten)
	{
		return EatStop::Swallows;
	}
	return playing && holds ? EatStop::Deletes : EatStop::Keeps;
}

bool creature_object_actions::CarriesHeld(std::optional<Kind> kind, Status status, bool released)
{
	return kind != Kind::Throw || status != Status::Running || released;
}

bool creature_object_actions::ShowsHoldPose(std::optional<Kind> playing)
{
	if (!playing.has_value())
	{
		return true;
	}
	switch (*playing)
	{
	case Kind::PickUp:
	case Kind::PutDown:
	case Kind::Discard:
	case Kind::Eat:
	case Kind::Keep:
	case Kind::Throw:
	case Kind::Catch:
	case Kind::TakeFromHand:
		return false;
	case Kind::Destroy:
	case Kind::Point:
	case Kind::Kick:
		return true;
	}
	return true;
}

bool creature_object_actions::PosesBody(bool playing, Status status)
{
	return playing && (status == Status::Running || status == Status::Contact);
}

Hands creature_object_actions::HandsFor(Kind kind)
{
	switch (kind)
	{
	case Kind::PutDown:
	case Kind::Discard:
	case Kind::Eat:
	case Kind::Keep:
	case Kind::Throw:
		return Hands::Holding;
	case Kind::PickUp:
	case Kind::Destroy:
	case Kind::TakeFromHand:
		return Hands::Empty;
	case Kind::Point:
	case Kind::Catch:
	case Kind::Kick:
		return Hands::Either;
	}
	return Hands::Either;
}

bool creature_object_actions::NeedsCarried(Kind kind)
{
	return kind == Kind::Throw || kind == Kind::Eat;
}

bool creature_object_actions::SharesByStand(Kind kind)
{
	switch (kind)
	{
	case Kind::PickUp:
	case Kind::Destroy:
	case Kind::Throw:
	case Kind::Point:
	case Kind::TakeFromHand:
	case Kind::Kick:
		return true;
	case Kind::PutDown:
	case Kind::Discard:
	case Kind::Eat:
	case Kind::Keep:
	case Kind::Catch:
		return false;
	}
	return false;
}

bool creature_object_actions::LeavesThingAlone(Kind kind, Failure failure)
{
	const bool walksToThing = kind == Kind::PickUp || kind == Kind::Destroy || kind == Kind::Kick;
	return walksToThing && failure != Failure::Other;
}

creature_object_actions::ApproachStep creature_object_actions::NextApproachStep(bool seen, float flatDistance,
                                                                                float straightReach, bool inRange)
{
	if (!seen)
	{
		return ApproachStep::WalkNear;
	}
	return flatDistance < straightReach || inRange ? ApproachStep::Begin : ApproachStep::WalkInReach;
}

creature_object_actions::MovingApproachStep creature_object_actions::NextMovingApproachStep(bool turnsToReach)
{
	return turnsToReach ? MovingApproachStep::WaitForTurn : MovingApproachStep::AimAgain;
}

bool creature_object_actions::MeasureHolds(std::optional<uint32_t> measuredFor, uint32_t bodyRevision)
{
	return measuredFor == bodyRevision;
}

float creature_object_actions::NearWalkDistance(float creatureRadius, float thingRadius)
{
	const float radii = creatureRadius + thingRadius;
	return radii + radii;
}

bool creature_object_actions::TooHighToPickUp(float rise, float distance)
{
	return distance < rise && rise > k_MostPickUpRise;
}

bool creature_object_actions::RefusesAloud(Failure failure)
{
	return failure == Failure::NoRoute;
}

glm::vec3 creature_object_actions::KickDirection(glm::vec2 forward, glm::vec2 lean, float scale)
{
	// The game takes the creature's up row less its back row, from its turn, its lean and its scale. The forward way is
	// (sine, -cosine) of the turn.
	const float sine = forward.x;
	const float cosine = -forward.y;
	const float leanedUp = (-sine * lean.x) + (cosine * lean.y);
	const glm::vec3 direction {scale * sine, scale - (scale * leanedUp), -(scale * cosine)};
	const float squares = ((direction.x * direction.x) + (direction.z * direction.z)) + (direction.y * direction.y);
	auto unit = direction;
	if (direction != glm::vec3(0.0f))
	{
		unit *= 1.0f / std::sqrt(squares);
	}
	return unit;
}

glm::vec3 creature_object_actions::KickVelocity(glm::vec2 forward, glm::vec2 lean, float scale, float size)
{
	return (size * k_KickSpeedPerSize) * KickDirection(forward, lean, scale);
}

bool creature_object_actions::ThrowOver(bool animationOver, bool waitsForLanding, bool thrownFlying)
{
	return animationOver && !(waitsForLanding && thrownFlying);
}

float creature_object_actions::WithdrawStart(float timeBeforeMs, float stepMs)
{
	return std::max(timeBeforeMs - stepMs, 0.0f);
}

std::optional<float> creature_object_actions::WithdrawStep(float timeMs, float stepMs)
{
	if (stepMs > timeMs)
	{
		return std::nullopt;
	}
	return timeMs - stepMs;
}

bool creature_object_actions::BringsBackUp(bool indestructible, bool heldDuringCutscene)
{
	return indestructible || heldDuringCutscene;
}

bool creature_object_actions::IsToy(const KindFacts& kind)
{
	return kind.toy || kind.thing == Thing::Ball;
}

bool creature_object_actions::IsStatic(Thing thing)
{
	switch (thing)
	{
	case Thing::Rock:
	case Thing::Bonfire:
	case Thing::DeadTree:
	case Thing::Static:
	case Thing::Vortex:
	case Thing::TeleportStone:
	case Thing::BuildingPiece:
		return true;
	default:
		return false;
	}
}

bool creature_object_actions::MayEat(const KindFacts& kind, const EatFacts& facts)
{
	return !facts.refusedSort && !facts.computersOwnVillager && !IsToy(kind) && facts.mayPickUp;
}

bool creature_object_actions::MayEatHeld(const KindFacts& kind, bool mayPickUp)
{
	return IsStatic(kind.thing) ? !IsToy(kind) : mayPickUp;
}

bool creature_object_actions::BringsMealBackUp(float food, bool magicMushroom, bool foodPile, bool poisoned)
{
	return !magicMushroom && !foodPile && (food < k_LeastFoodKeptDown || poisoned);
}

bool creature_object_actions::CanLift(const LiftFacts& facts)
{
	return facts.thingRadius + facts.creatureRadius <= facts.reach &&
	       facts.thingWeight <= facts.creatureWeight * k_MostLiftedWeightShare;
}

bool creature_object_actions::MayBeCaught(const PickUpFacts& facts)
{
	return !facts.cannotBePickedUp && !facts.villagerAtHome;
}

bool creature_object_actions::MayPickUpWhereverItIs(const PickUpFacts& facts)
{
	if (facts.leashTiedToIt || (facts.lift.has_value() && !CanLift(*facts.lift)))
	{
		return false;
	}
	return MayBeCaught(facts);
}

bool creature_object_actions::MayPickUp(const PickUpFacts& facts)
{
	if (facts.computerCreatureNotScripted && facts.inScript)
	{
		return false;
	}
	if (facts.townArtefact || facts.worshippingForCreaturesPlayer || !facts.inMapOrHeldByCreature)
	{
		return false;
	}
	return MayPickUpWhereverItIs(facts);
}

creature_object_actions::KindRule creature_object_actions::RuleOf(Thing thing)
{
	switch (thing)
	{
	case Thing::Other:
	case Thing::Fixture:
	case Thing::Creature:
	case Thing::Lantern:
	case Thing::Shield:
	case Thing::Vortex:
	case Thing::TeleportStone:
	case Thing::BuildingPiece:
		return KindRule::Never;
	case Thing::Scaffold:
		return KindRule::Scaffold;
	case Thing::Static:
		return KindRule::Toy;
	case Thing::Ball:
	case Thing::Creed:
		return KindRule::Always;
	case Thing::Bird:
		return KindRule::Bird;
	case Thing::Pile:
		return KindRule::Pile;
	case Thing::MagicMushroom:
		return KindRule::Mushroom;
	case Thing::Villager:
	case Thing::Animal:
	case Thing::MobileObject:
	case Thing::Pot:
	case Thing::Rock:
	case Thing::Bonfire:
	case Thing::DeadTree:
	case Thing::Tree:
	case Thing::Reward:
		return KindRule::Whole;
	}
	return KindRule::Never;
}

std::optional<creature_object_actions::Toy> creature_object_actions::ToyOf(MeshId mesh)
{
	switch (mesh)
	{
	case MeshId::ObjectToyBall:
		return Toy::Ball;
	case MeshId::ObjectToyBowlingBall:
		return Toy::BowlingBall;
	case MeshId::ObjectToyCuddly:
		return Toy::Cuddly;
	case MeshId::ObjectToyDice:
		return Toy::Die;
	case MeshId::ObjectToySkittle:
		return Toy::Skittle;
	default:
		return std::nullopt;
	}
}

bool creature_object_actions::IsToyBallStatic(ToyBallRule rule, MeshId mesh, MobileStaticInfo kind)
{
	switch (rule)
	{
	case ToyBallRule::ToyBallModel:
		return ToyOf(mesh) == Toy::Ball;
	case ToyBallRule::BallKinds:
		return kind == MobileStaticInfo::ToyBall || kind == MobileStaticInfo::ToyBowlingBall || kind == k_SoftBallKind;
	}
	return false;
}

bool creature_object_actions::LowAndNearEnoughToKick(float heightAboveLand, float distance, bool toyBall, float creatureHeight)
{
	// A value that does not compare, such as NaN, does not stop the kick
	const float limit = k_KickLimitShareOfHeight * creatureHeight;
	// NOLINTNEXTLINE(readability-simplify-boolean-expr): keep the test of NaN
	return !(heightAboveLand >= limit || (toyBall && distance >= limit));
}

bool creature_object_actions::CanBePickedUp(Thing thing)
{
	switch (thing)
	{
	case Thing::Other:
	case Thing::Fixture:
	case Thing::Lantern:
	case Thing::Shield:
	case Thing::MagicMushroom:
	case Thing::Vortex:
		return false;
	default:
		return true;
	}
}

bool creature_object_actions::IsLiving(Thing thing)
{
	return thing == Thing::Villager || thing == Thing::Animal || thing == Thing::Bird || thing == Thing::Creature;
}

bool creature_object_actions::IsRock(Thing thing)
{
	return thing == Thing::Rock || thing == Thing::Bonfire || thing == Thing::BuildingPiece;
}

bool creature_object_actions::CanBeStoned(Thing thing, bool dead)
{
	switch (thing)
	{
	case Thing::Villager:
	case Thing::Animal:
	case Thing::Bird:
	case Thing::Creature:
		return !dead;
	case Thing::Rock:
	case Thing::Bonfire:
	case Thing::DeadTree:
	case Thing::Static:
	case Thing::MagicMushroom:
	case Thing::Shield:
	case Thing::Fixture:
	case Thing::BuildingPiece:
		return true;
	case Thing::Other:
	case Thing::Ball:
	case Thing::Creed:
	case Thing::MobileObject:
	case Thing::Pot:
	case Thing::Pile:
	case Thing::Tree:
	case Thing::Lantern:
	case Thing::Vortex:
	case Thing::TeleportStone:
	case Thing::Reward:
	case Thing::Scaffold:
		return false;
	}
	return false;
}

bool creature_object_actions::DoesThrowingDamage(Thing thing, bool toy)
{
	switch (thing)
	{
	case Thing::Rock:
	case Thing::Bonfire:
	case Thing::DeadTree:
	case Thing::Static:
	case Thing::Vortex:
	case Thing::TeleportStone:
	case Thing::BuildingPiece:
		return !toy;
	default:
		return false;
	}
}

bool creature_object_actions::CanBeThrownToImpress(Thing thing, float thingHeight, float creatureWeight)
{
	if (IsLiving(thing) || thing == Thing::Vortex || thing == Thing::TeleportStone)
	{
		return false;
	}
	return thingHeight < creatureWeight * k_ThrowToImpressWeightShare;
}

bool creature_object_actions::CanBeThrownInTheSea(Thing thing)
{
	switch (thing)
	{
	case Thing::Ball:
	case Thing::Creed:
	case Thing::MobileObject:
	case Thing::Pot:
	case Thing::Pile:
	case Thing::Rock:
	case Thing::Bonfire:
	case Thing::DeadTree:
	case Thing::Static:
	case Thing::TeleportStone:
	case Thing::Tree:
	case Thing::BuildingPiece:
	case Thing::Reward:
	case Thing::Scaffold:
		return true;
	default:
		return false;
	}
}

bool creature_object_actions::MayPickUpKind(const KindFacts& kind, const PickUpFacts& facts)
{
	switch (kind.rule)
	{
	case KindRule::Never:
		return false;
	case KindRule::Always:
		return true;
	case KindRule::Toy:
		return kind.toy;
	case KindRule::Bird:
		return kind.low;
	case KindRule::Mushroom:
		return !facts.cannotBePickedUp;
	case KindRule::Pile:
		return !facts.cannotBePickedUp && kind.mayFly;
	case KindRule::Whole:
		return kind.canBePickedUp && MayPickUp(facts);
	case KindRule::Scaffold:
		return kind.handCanTake && kind.canBePickedUp && MayPickUp(facts);
	case KindRule::ListedStatic:
		return kind.listed && !facts.cannotBePickedUp;
	case KindRule::ScriptedLiving:
		return kind.canBePickedUp && (MayPickUp(facts) || (facts.cannotBePickedUp && facts.creatureScripted));
	}
	return false;
}

creature_object_actions::PickUpFactsUsed creature_object_actions::PickUpFactsUsedBy(const KindFacts& kind)
{
	switch (kind.rule)
	{
	case KindRule::Mushroom:
		return PickUpFactsUsed::Refusal;
	case KindRule::Pile:
		return kind.mayFly ? PickUpFactsUsed::Refusal : PickUpFactsUsed::None;
	case KindRule::Whole:
	case KindRule::ScriptedLiving:
		return kind.canBePickedUp ? PickUpFactsUsed::All : PickUpFactsUsed::None;
	case KindRule::Scaffold:
		return kind.handCanTake && kind.canBePickedUp ? PickUpFactsUsed::All : PickUpFactsUsed::None;
	case KindRule::ListedStatic:
		return kind.listed ? PickUpFactsUsed::Refusal : PickUpFactsUsed::None;
	case KindRule::Never:
	case KindRule::Always:
	case KindRule::Toy:
	case KindRule::Bird:
		return PickUpFactsUsed::None;
	}
	return PickUpFactsUsed::All;
}

bool creature_object_actions::MayTakeKindFromHand(const KindFacts& kind, const PickUpFacts& facts)
{
	return kind.canBePickedUp && MayPickUpWhereverItIs(facts);
}

bool creature_object_actions::MayCatchKind(const KindFacts& kind, const PickUpFacts& facts)
{
	return kind.canBePickedUp && MayBeCaught(facts);
}

creature_object_actions::EatenThingEnd creature_object_actions::EatenThingEndFor(bool eatGoesOn, bool creatureExists)
{
	if (!creatureExists)
	{
		return EatenThingEnd::Fall;
	}
	return eatGoesOn ? EatenThingEnd::Wait : EatenThingEnd::Swallow;
}

creature_object_actions::HeldAtOtherMeal creature_object_actions::HeldAtOtherMealFor(bool alive)
{
	return alive ? HeldAtOtherMeal::LostFromHand : HeldAtOtherMeal::Goes;
}

bool creature_object_actions::SwallowsOtherMeal(const OtherMealFacts& facts)
{
	// A held creature is eaten as it is
	return facts.holds && !facts.holdsNamedThing && facts.namedThingExists && !facts.heldIsCreature;
}

creature_object_actions::HoldStart creature_object_actions::HoldStartFor(bool living, bool creature, bool acceptsHandState)
{
	if (!living || creature)
	{
		return HoldStart::NoChange;
	}
	return acceptsHandState ? HoldStart::IntoHandState : HoldStart::Refused;
}
