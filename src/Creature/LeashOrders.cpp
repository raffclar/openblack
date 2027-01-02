/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LeashOrders.h"

#include <cmath>

#include <algorithm>
#include <memory>
#include <numbers>
#include <utility>

#include "Creature/CreatureFootprints.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureThrow.h"

using namespace openblack;
using namespace openblack::creature_leash_orders;
using creature_mind::Movement;
using creature_mind::ObjectOrder;
using creature_mind::Step;

namespace
{
/// A walk to a point. On the way, the head looks at the point, at what the creature watches, or from side to side.
Step Walk(glm::vec2 point, float arrival, bool run)
{
	Step step {.kind = Step::Kind::Move};
	step.movement = {.kind = Movement::Kind::ToPoint, .point = point, .run = run, .maxDistance = arrival};
	step.gaze = creature_mind::Gaze {.point = glm::vec3(point.x, 0.0f, point.y), .whileGoing = true};
	return step;
}

Step Wait(float seconds)
{
	return {.kind = Step::Kind::Wait, .seconds = seconds};
}

Step Hands(ObjectOrder order)
{
	Step step {.kind = Step::Kind::Object};
	step.order = order;
	return step;
}

/// Seconds cut down to whole game turns. The product rounds to a float before the cut, so that 2.1 seconds at ten turns
/// a second is 21 turns
float WholeTurns(float seconds, float turnsPerSecond)
{
	if (turnsPerSecond <= 0.0f)
	{
		return seconds;
	}
	const float turns = std::floor(seconds * turnsPerSecond);
	return turns / turnsPerSecond;
}
} // namespace

Tap creature_leash_orders::OnTap(const Leash& leash, const Tapped& tapped)
{
	if (!leash.worn || leash.tiedTo.has_value() || leash.carriedByTeleport)
	{
		return Tap::Normal;
	}
	if (!tapped.object.has_value())
	{
		return Tap::OrderOnLand;
	}
	if (!tapped.leashTarget)
	{
		return Tap::Normal;
	}
	return Tap::OrderOnThing;
}

Tap creature_leash_orders::OnDoubleTap(const Leash& leash, const Tapped& tapped)
{
	if (!leash.worn)
	{
		return Tap::Normal;
	}
	if (leash.tiedTo.has_value())
	{
		return tapped.object.has_value() && (*tapped.object == *leash.tiedTo || *tapped.object == leash.creature)
		           ? Tap::Untie
		           : Tap::Nothing;
	}
	if (!tapped.object.has_value() || *tapped.object == leash.creature || tapped.cannotBeLeashed)
	{
		return Tap::Nothing;
	}
	if (tapped.miracleBubble)
	{
		return Tap::TapThing;
	}
	return tapped.leashTarget ? Tap::Tie : Tap::Nothing;
}

std::optional<uint32_t> creature_leash_orders::ToolTipFor(const Leash& leash, const Hovered& hovered)
{
	if (!leash.worn)
	{
		return std::nullopt;
	}
	if (leash.tiedTo.has_value())
	{
		return hovered.object == leash.tiedTo ? std::optional(k_DetachLeashTip) : std::nullopt;
	}
	if (!hovered.object.has_value())
	{
		return k_FocusCreatureTip;
	}
	if (hovered.developmentPhase > k_TyingPhase && *hovered.object != leash.creature && hovered.leashTarget &&
	    !hovered.miracleBubble)
	{
		return k_AttachLeashTip;
	}
	return std::nullopt;
}

bool creature_leash_orders::TakesOrders(const Body& body)
{
	return body.leashWorks && !body.held && body.life > 0.0f && body.exhaustion < k_TooExhausted && !body.frozen;
}

bool creature_leash_orders::RefusesWhileDying(const OrderRules& rules, bool dying, float life, float energy, float exhaustion)
{
	return rules.dyingRefuses && dying &&
	       (life < k_VeryWeakShare || energy < k_VeryWeakShare || exhaustion > k_VeryWeakExhaustion);
}

bool creature_leash_orders::SawEnoughWater(uint32_t seen, float needed)
{
	return needed > 0.0f && static_cast<float>(seen) / needed > k_WaterSeenShare;
}

bool creature_leash_orders::StopsCopying(const Body& body)
{
	return !body.frozen;
}

bool creature_leash_orders::TakesGroundOrders(const Body& body)
{
	return TakesOrders(body) && !body.scriptControlled;
}

GroundOrder creature_leash_orders::OnGround(glm::vec2 place, const Ground& ground)
{
	if (ground.carrying)
	{
		// Carrying something, it takes it there to put down, or on the aggression leash, or where it can't stand,
		// throws it there from near enough
		if (ground.leash != LeashType::Evil && ground.placeReachable)
		{
			return {.kind = GroundOrder::Kind::PutDownAt, .point = place, .arrival = ground.height};
		}
		return {.kind = GroundOrder::Kind::ThrowAt, .point = place, .arrival = ground.height * k_ThrowReachHeights};
	}
	if (!ground.reachable.has_value())
	{
		return {.kind = GroundOrder::Kind::Inaccessible, .point = place, .acknowledged = false, .marked = false};
	}
	const auto point = *ground.reachable;
	if (ground.water)
	{
		return {.kind = ground.thirsty ? GroundOrder::Kind::Drink : GroundOrder::Kind::LookAtReflection, .point = point};
	}
	if (ground.field)
	{
		return {.kind = GroundOrder::Kind::ActOnField, .point = point};
	}
	if (ground.playerHasCitadel && ground.exhaustion > k_SleepExhaustion && !ground.sleeping &&
	    ground.distanceFromHome.has_value() && *ground.distanceFromHome < k_HomeSleepReach)
	{
		return {.kind = GroundOrder::Kind::SleepAtHome, .point = point};
	}
	return {.kind = GroundOrder::Kind::MoveTo,
	        .point = point,
	        .arrival = std::min(ground.height, k_MaxArrival),
	        .runAndWait = ground.orderInForce};
}

std::vector<Attempt> creature_leash_orders::OnThing(const Thing& thing)
{
	if (thing.forest)
	{
		return {Attempt::GoToForest};
	}
	if (thing.field)
	{
		const bool waters = thing.leash == LeashType::Good && thing.knowsWater && thing.townNear;
		return {waters ? Attempt::WaterField : Attempt::EatFromField};
	}
	if (thing.fishFarm && thing.hungry && thing.knowsFishing && thing.energy < 1.0f)
	{
		return {Attempt::FishAndEat};
	}
	// The creature kicks a ball around before it looks at what it carries
	if (thing.kickable)
	{
		return {Attempt::KickBall};
	}
	if (thing.carrying && thing.onlyHurls)
	{
		return thing.egg || thing.leash == LeashType::Evil ? std::vector {Attempt::Hurl} : std::vector<Attempt> {};
	}
	const bool fight = thing.leash == LeashType::Evil && thing.creature && thing.distance < thing.height * k_FightReachHeights;
	const auto fightOrDesires = fight ? Attempt::Fight : Attempt::Desires;
	const auto fallback = thing.liftable ? Attempt::Hold : Attempt::Look;
	// When the creature carries something, its desires choose first, also before a fight on the aggression leash
	if (thing.carrying)
	{
		return {Attempt::Desires, fightOrDesires, fallback};
	}
	if (!thing.liftable)
	{
		return {fightOrDesires, fallback};
	}
	return {fallback};
}

std::vector<Step> creature_leash_orders::FightItself(uint32_t self)
{
	Step face {.kind = Step::Kind::Move, .seconds = k_FightFaceSeconds};
	face.movement = {.kind = Movement::Kind::TurnToFaceObject, .object = self};
	// The steps of a fight. It looks at the creature that it asks, which is itself. It shows its anger as it asks and as
	// it gives the order. The order looks at itself too, so its head looks straight ahead.
	return {
	    {.kind = Step::Kind::RequestPartner,
	     .object = self,
	     .face = creature_face::Cue::Anger,
	     .gaze = creature_mind::Gaze {.object = self},
	     .request = creature_friendship::RequestKind::Fight},
	    {.kind = Step::Kind::Demobilise, .object = self},
	    {.kind = Step::Kind::Order,
	     .object = self,
	     .face = creature_face::Cue::Anger,
	     .gaze = creature_mind::Gaze {.object = self},
	     .ordered = std::make_shared<const Step>(std::move(face))},
	};
}

bool creature_leash_orders::Acknowledges(const std::vector<Attempt>& attempts)
{
	if (attempts.empty())
	{
		return true;
	}
	switch (attempts.front())
	{
	case Attempt::FishAndEat:
	case Attempt::KickBall:
	case Attempt::WaterField:
	case Attempt::EatFromField:
		return false;
	default:
		return true;
	}
}

creature_leash_orders::AfterOrder creature_leash_orders::AfterOrderOf(Attempt attempt)
{
	if (attempt == Attempt::FishAndEat)
	{
		return {.runsWhenToldAgain = false, .teaches = false};
	}
	return {};
}

bool creature_leash_orders::KicksOnOrder(const KickRules& rules, bool football, std::optional<MobileStaticInfo> kind)
{
	if (football)
	{
		return rules.footballs;
	}
	return kind.has_value() && std::ranges::find(rules.statics, *kind) != rules.statics.end();
}

Interruption creature_leash_orders::OnGroundInterrupts(bool carrying, bool forcedWalkToPoint)
{
	if (carrying)
	{
		return {.hurries = false, .stopsWalk = true, .endsBody = true};
	}
	if (forcedWalkToPoint)
	{
		return {.hurries = false, .stopsWalk = false, .endsBody = false};
	}
	return {.hurries = true, .stopsWalk = true, .endsBody = true};
}

Interruption creature_leash_orders::OnThingInterrupts(const std::vector<Attempt>& attempts)
{
	if (!Acknowledges(attempts))
	{
		return {.hurries = false, .stopsWalk = true, .endsBody = true};
	}
	const bool hurls = !attempts.empty() && attempts.front() == Attempt::Hurl;
	return {.hurries = true, .stopsWalk = hurls, .endsBody = true};
}

std::vector<Step> creature_leash_orders::MoveTo(glm::vec2 point, float arrival, bool run, float waitSeconds)
{
	std::vector<Step> agenda {Walk(point, arrival, run)};
	if (run)
	{
		agenda.push_back(Wait(waitSeconds));
	}
	return agenda;
}

float creature_leash_orders::RunWaitSeconds(float extraSeconds, float turnsPerSecond)
{
	return WholeTurns(k_RunWaitSeconds + std::clamp(extraSeconds, 0.0f, k_RunWaitExtraSeconds), turnsPerSecond);
}

float creature_leash_orders::RunWaitExtraSeconds(bool run, const std::function<float(float)>& floatRandom)
{
	return run ? floatRandom(k_RunWaitExtraSeconds) : 0.0f;
}

std::vector<Step> creature_leash_orders::SleepAtHome(glm::vec2 home, float height, std::vector<Step> sleep)
{
	// A yawn first, when the sleep has one, then off home, then the sleep itself
	std::vector<Step> agenda;
	auto rest = sleep.begin();
	if (rest != sleep.end() && rest->kind == Step::Kind::Action)
	{
		agenda.push_back(*rest);
		++rest;
	}
	// NOLINTNEXTLINE(readability-suspicious-call-argument): the argument order is correct
	agenda.push_back(Walk(home, std::min(height, k_MaxSleepArrival), false));
	agenda.insert(agenda.end(), rest, sleep.end());
	return agenda;
}

std::vector<Step> creature_leash_orders::PutDownAt(glm::vec2 point, float height)
{
	// It lets go with the put-down animation, so the thing stays at rest where the hand sets it
	return {Walk(point, height, false), Hands({.kind = ObjectOrder::Kind::Discard, .animation = creature_throw::k_PutDown})};
}

std::vector<Step> creature_leash_orders::ThrowAt(glm::vec2 point, float height)
{
	// It backs away, or walks up, to eight times its height from the place, and then throws
	Step move {.kind = Step::Kind::Move};
	move.movement = {.kind = Movement::Kind::ToThrowAtPoint, .point = point, .maxDistance = height * k_ThrowReachHeights};
	return {move, Hands({.kind = ObjectOrder::Kind::Throw, .point = point})};
}

std::vector<Step> creature_leash_orders::Hold(uint32_t object, bool alreadyHeld, std::optional<uint32_t> playWith,
                                              float waitSeconds)
{
	std::vector<Step> agenda;
	if (!alreadyHeld)
	{
		agenda.push_back(Hands({.kind = ObjectOrder::Kind::PickUp, .object = object}));
	}
	// It looks at the camera as it turns, with a face that shows its attitude to the player
	auto face = creature_mind::TurnToCamera();
	face.face = creature_face::Cue::AttitudeToPlayer;
	face.main = true;
	agenda.push_back(face);
	if (playWith.has_value())
	{
		agenda.push_back(Hands({.kind = ObjectOrder::Kind::Keep,
		                        .animation = creature_object_actions::k_FirstKeepAnimation +
		                                     std::min<size_t>(*playWith, creature_object_actions::k_KeepAnimationCount - 1)}));
	}
	agenda.push_back(Wait(waitSeconds));
	return agenda;
}

std::vector<Step> creature_leash_orders::LookAtReflection(glm::vec2 water, glm::vec2 shore, float height, float turnsPerSecond)
{
	constexpr float k_FirstLook = 1.0f;
	constexpr float k_LongLook = 2.1f;
	constexpr float k_ShoreLook = 1.2f;
	constexpr float k_LastLook = 1.1f;
	using creature_face::Cue;
	// Each look is at the water in front of its feet, with a puzzled, curious or amazed face. The second dazed look is the
	// main step.
	const auto look = [turnsPerSecond](float seconds, Cue face) {
		auto step = Wait(WholeTurns(seconds, turnsPerSecond));
		step.face = face;
		step.gaze = creature_mind::Gaze {.feet = true};
		return step;
	};
	const auto dazed = [](bool main) {
		return Step {.kind = Step::Kind::Action,
		             .animation = creature_layers::animations::k_Confused,
		             .face = Cue::Amazed,
		             .main = main};
	};
	const auto walk = [height](glm::vec2 point, Cue face) {
		auto step = Walk(point, 2.0f * height, false);
		step.face = face;
		return step;
	};
	return {walk(water, Cue::None),           look(k_FirstLook, Cue::Puzzled),   dazed(false), look(k_LongLook, Cue::Puzzled),
	        walk(shore, Cue::Amazed),         look(k_ShoreLook, Cue::Curiosity), dazed(true),  walk(water, Cue::Amazed),
	        look(k_LastLook, Cue::Curiosity), look(k_LongLook, Cue::Amazed)};
}

float creature_leash_orders::HoldSeconds(float extraSeconds, float turnsPerSecond)
{
	return WholeTurns(k_HoldSeconds + std::clamp(extraSeconds, 0.0f, k_HoldExtraSeconds), turnsPerSecond);
}

glm::vec3 creature_leash_orders::MarkerOverThing(glm::vec3 point, float height)
{
	return point + glm::vec3(0.0f, k_MarkerLift + height, 0.0f);
}

glm::vec3 creature_leash_orders::MarkerOverLand(glm::vec3 point)
{
	return point + glm::vec3(0.0f, k_MarkerLift, 0.0f);
}

bool creature_leash_orders::MarkerShown(bool inTemple, bool worldHidden)
{
	return !inTemple && !worldHidden;
}

glm::vec2 creature_leash_orders::FootprintSize(glm::vec2 ring)
{
	return {k_FootprintShare * ring.y, k_FootprintShare * k_FootprintShare * ring.x};
}

uint8_t creature_leash_orders::FootprintCell(size_t speciesRow)
{
	// The table ends at the chicken; anything past it shows the first picture
	constexpr size_t k_LastRow = 17;
	return speciesRow > k_LastRow ? 0 : creature_footprints::k_SpeciesPrints.at(speciesRow).cell;
}
