/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HandGrabRules.h"

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>

#include "Common/ModelInverseSquareRoot.h"
#include "Common/X87Angle.h"
#include "Common/X87Matrix.h"
#include "Common/X87Vector.h"
#include "Physics/Body.h"

using namespace openblack;
using namespace openblack::hand_grab;

namespace
{
/// Held from the side, a gate totem and the weeping stones hang this share of their height below the hand
constexpr float k_HeavyStaticLowering = 0.7f;
/// ...and the singing stone this share
constexpr float k_SingingStoneLowering = 0.4f;
/// Loose things hang this share of their height below the hand, held from the side
constexpr float k_SideLowering = 0.7f;
/// The one loose thing held on the palm sits this share of its height above it
constexpr float k_PalmMobileLowering = -0.3f;
/// People and animals hang this share of their height below the hand
constexpr float k_LivingLowering = 0.65f;
/// Trees hang this share of their height below the hand
constexpr float k_TreeLowering = 0.1f;
/// A tree spreads out of the hand this share of its radius
constexpr float k_TreeHoldRadiusShare = 0.2f;
/// Held on the palm, a thing spreads out of the hand this share of its height
constexpr float k_PalmHoldRadiusShare = 0.75f;

bool GateTotem(MobileStaticInfo type)
{
	return type >= MobileStaticInfo::GateTotemApe && type <= MobileStaticInfo::GateTotemTiger;
}

/// Any thing's own reach out of the hand: its height on the palm, its radius otherwise
float ObjectHoldRadius(HoldType hold, float height, float radius)
{
	return hold == HoldType::Above ? height * k_PalmHoldRadiusShare : radius;
}

/// An axis of the thing made unit with the 3D engine's inverse square root. The squares of the parts add from x to z.
glm::vec3 UnitRow(const glm::vec3& axis)
{
	return axis * gutils::ModelInverseSquareRoot(x87::Dot<x87::SumOrder::Xyz>(axis, axis));
}
} // namespace

bool hand_grab::ValidForPlaceInHand(const Holdable& thing)
{
	switch (thing.kind)
	{
	case GrabKind::Villager:
		// Not one at home, in a hand already, or hiding in a building
		return thing.available && !thing.atHome && !thing.inHand && !thing.hiding;
	case GrabKind::Animal:
		return thing.speciesAllows;
	case GrabKind::Rock:
	case GrabKind::DeadTree:
		// NOLINTNEXTLINE(readability-simplify-boolean-expr): The negated test also takes a NaN value.
		return !(thing.isRock && thing.radius > k_RockMaxPickUpRadius);
	case GrabKind::MobileStatic:
	case GrabKind::MobileObject:
	case GrabKind::Poo:
	case GrabKind::Tree:
	case GrabKind::BigForest:
		return true;
	case GrabKind::SpellSeed:
		// Only the seed of the hand's own player, while it is still in the world
		return thing.available && thing.ownSeed;
	case GrabKind::None:
		break;
	}
	return false;
}

bool hand_grab::Tuggable(GrabKind kind)
{
	return kind != GrabKind::BigForest;
}

bool hand_grab::PassesGate(const Gate& gate)
{
	return gate.spaceInHand && !gate.alreadyInHand && gate.valid && !gate.cannotBePickedUp && !gate.carried && gate.inInfluence;
}

std::string_view hand_grab::GateRefusal(const Gate& gate)
{
	if (!gate.inInfluence)
	{
		return "the hand is outside its player's influence";
	}
	if (!gate.spaceInHand)
	{
		return "the hand holds something already";
	}
	if (gate.alreadyInHand)
	{
		return "it is in a hand already";
	}
	if (gate.cannotBePickedUp)
	{
		return "a script says it can't be picked up";
	}
	if (gate.carried)
	{
		return "something else carries it";
	}
	if (!gate.valid)
	{
		return "the hand can't hold that kind of thing";
	}
	return {};
}

uint32_t hand_grab::ElapsedMs(uint32_t nowMs, uint32_t pressMs, uint32_t turn, uint32_t pressTurn)
{
	const uint32_t byClock = nowMs - pressMs;
	const uint32_t byTurns = (turn + 1) * k_TurnMs - pressTurn * k_TurnMs;
	return std::min(byClock, byTurns);
}

HoldFacts hand_grab::HoldOf(GrabKind kind, MobileStaticInfo staticType, MeshId mesh, float height, float radius)
{
	HoldFacts facts;
	switch (kind)
	{
	case GrabKind::Villager:
	case GrabKind::Animal:
		facts.type = HoldType::Villager;
		facts.loweringMultiplier = k_LivingLowering;
		facts.holdRadius = ObjectHoldRadius(facts.type, height, radius);
		break;
	case GrabKind::Tree:
	case GrabKind::DeadTree:
		facts.type = HoldType::Tree;
		facts.loweringMultiplier = k_TreeLowering;
		facts.holdRadius = radius * k_TreeHoldRadiusShare;
		break;
	case GrabKind::MobileObject:
		facts.type = HoldType::Side;
		facts.loweringMultiplier = k_SideLowering;
		facts.holdRadius = ObjectHoldRadius(facts.type, height, radius);
		break;
	case GrabKind::Poo:
		facts.type = HoldType::Above;
		facts.loweringMultiplier = k_PalmMobileLowering;
		facts.holdRadius = ObjectHoldRadius(facts.type, height, radius);
		break;
	case GrabKind::Rock:
	case GrabKind::MobileStatic:
		if (GateTotem(staticType) || staticType == MobileStaticInfo::WeepingStone ||
		    staticType == MobileStaticInfo::WeepingStoneReward)
		{
			facts.type = HoldType::Side;
			facts.loweringMultiplier = k_HeavyStaticLowering;
		}
		else if (staticType == MobileStaticInfo::SingingStone_1)
		{
			facts.type = HoldType::Side;
			facts.loweringMultiplier = k_SingingStoneLowering;
		}
		// Of the toys, the hand holds the cuddly toy and the skittle from the side. It holds the other toys from above.
		else if (mesh == MeshId::ObjectToyCuddly || mesh == MeshId::ObjectToySkittle)
		{
			facts.type = HoldType::Side;
		}
		facts.holdRadius = ObjectHoldRadius(facts.type, height, radius);
		break;
	case GrabKind::None:
	case GrabKind::BigForest:
	case GrabKind::SpellSeed:
		facts.holdRadius = ObjectHoldRadius(facts.type, height, radius);
		break;
	}
	return facts;
}

float hand_grab::HoldDistance(float loweringMultiplier, float height, float handSize)
{
	return std::max(loweringMultiplier * height, k_LeastLoweringShare * k_StandardHandHeight * handSize);
}

float hand_grab::HandRise(HoldType hold, float lowering, float handSize, std::optional<float> rootedHeight)
{
	float rise = 0.0f;
	switch (hold)
	{
	case HoldType::Above:
		rise = k_AboveHang;
		break;
	case HoldType::Magic:
		rise = k_StandardHandHeight * handSize;
		break;
	case HoldType::Grain:
	case HoldType::Tree:
	case HoldType::Side:
	case HoldType::Villager:
		rise = std::max(lowering, k_MinimumHang);
		break;
	case HoldType::None:
	case HoldType::Fingers:
		break;
	}
	if (rootedHeight.has_value())
	{
		rise += k_RootedHangShare * *rootedHeight;
	}
	return rise;
}

float hand_grab::CursorRaise(float handRise)
{
	return k_CursorRaiseShare * handRise;
}

glm::mat3 hand_grab::AxesAtSize(const glm::mat3& axes, float size)
{
	// The game adds the squares of the first axis z, x, y and of the other two z, y, x. An axis with all parts zero stays.
	const auto atSize = [size](const glm::vec3& axis, bool first) {
		if (axis == glm::vec3(0.0f))
		{
			return axis;
		}
		return first ? x87::Scaled<x87::SumOrder::Zxy>(axis, size) : x87::Scaled<x87::SumOrder::Zyx>(axis, size);
	};
	return {atSize(axes[0], true), atSize(axes[1], false), atSize(axes[2], false)};
}

void HandSpring::Start(glm::vec3 position)
{
	_position = position;
	_velocity = glm::vec3(0.0f);
}

void HandSpring::Count(uint32_t frameGameMs)
{
	_frameStartMs = _elapsedMs;
	_elapsedMs += frameGameMs;
}

void HandSpring::StepOnce(glm::vec3 target)
{
	constexpr float k_Step = static_cast<float>(k_SpringStepMs) * 0.001f;
	_steppedMs += k_SpringStepMs;
	++_steps;
	_velocity += (k_SpringStiffness * (target - _position) - k_SpringDamping * _velocity) * k_Step;
	if (const float speed = glm::length(_velocity); speed > k_MaxThrowSpeed)
	{
		_velocity *= k_MaxThrowSpeed / speed;
	}
	_position += _velocity * k_Step;
}

void HandSpring::Step(glm::vec3 from, glm::vec3 to, const input_steps::Steps& refreshes)
{
	_steps = 0;
	const auto frameMs = _elapsedMs - _frameStartMs;
	uint32_t refresh = 0;
	// A step of the input with no step of the spring since the last takes one anyway, as the game's frame did
	const auto refreshUpTo = [&](float part) {
		for (; refresh < refreshes.count && refreshes.Point(refresh) < part; ++refresh)
		{
			if (!_steppedSinceRefresh)
			{
				StepOnce(input_steps::Between(from, to, refreshes.Point(refresh)));
			}
			_steppedSinceRefresh = false;
		}
	};
	// A step for each 10 ms of game time that has run to its end. Each step goes towards where the hand was at its end.
	// Game time and real time go in the same ratio through a frame, so the steps of the spring and of the input fall in
	// their order.
	while (_steppedMs + k_SpringStepMs <= _elapsedMs)
	{
		const auto end = static_cast<float>(_steppedMs + k_SpringStepMs) - static_cast<float>(_frameStartMs);
		const auto part = frameMs > 0 ? std::clamp(end / static_cast<float>(frameMs), 0.0f, 1.0f) : 1.0f;
		refreshUpTo(part);
		StepOnce(input_steps::Between(from, to, part));
		_steppedSinceRefresh = true;
	}
	refreshUpTo(2.0f);
}

Countdown hand_grab::CountDown(int32_t& msLeft, uint32_t frameMs)
{
	if (msLeft <= 0)
	{
		return Countdown::Cancelled;
	}
	msLeft -= static_cast<int32_t>(frameMs);
	if (msLeft < 0)
	{
		return Countdown::RunOut;
	}
	return msLeft == 0 ? Countdown::Cancelled : Countdown::Running;
}

float hand_grab::MaxForce(float strength)
{
	return (strength + 1.0f) * k_MaxForcePerStrength;
}

glm::vec3 hand_grab::TugGrip(const Tug& tug, float holdDistance)
{
	const auto up = UnitRow(tug.axes[1]);
	return {(holdDistance * up.x) + tug.base.x, (holdDistance * up.y) + tug.base.y, (holdDistance * up.z) + tug.base.z};
}

TugResult hand_grab::PullAt(Tug& tug, const TugFrame& frame)
{
	TugResult result;
	const auto grip = TugGrip(tug, frame.holdDistance);
	// The pull is a spring from where the hand grips it to the hand, no stronger than the hand
	// The game adds the squares of x and z first, then the square of y
	const auto stretch = frame.hand - grip;
	const float distance = x87::Length<x87::SumOrder::Xzy>(stretch);
	result.force = k_TugStiffness * distance >= frame.maxForce && distance > 0.0f ? stretch * (frame.maxForce / distance)
	                                                                              : stretch * k_TugStiffness;
	// It stretches towards the hand, by how far the hand is from its grip against how far up it is gripped
	if (frame.holdDistance > 0.0f)
	{
		result.stretchTarget = std::min((distance + frame.holdDistance) / frame.holdDistance, k_TugMaxStretch);
	}
	// A tree comes free once the hand is strong enough to lift it and pulls harder than it weighs; anything else at once
	result.comesFree = !frame.tree || (frame.weight * physics::k_Gravity <= frame.maxForce &&
	                                   frame.weight < x87::Length<x87::SumOrder::Xzy>(result.force));

	// The pull turns it about its base, against its heaviness and a damping that grows with its spin. The turn is the
	// pull across the arm from the base to the grip. The game multiplies the turn by one over the heaviness, but
	// divides the damping by the heaviness.
	constexpr float k_OverInertia = 1.0f / k_TugTurnInertia;
	const glm::vec3 torque = frame.leans ? glm::cross(result.force, grip - tug.base) * k_OverInertia : glm::vec3(0.0f);
	const float damping = x87::Length<x87::SumOrder::Xzy>(tug.spin) * k_TugTurnDamping * frame.seconds / k_TugTurnInertia;
	tug.spin += torque * frame.seconds - tug.spin * damping;
	const auto halfBefore = tug.base + tug.axes[1] * (0.5f * frame.height);
	// The axes turn by the spin over the frame. Each axis is a row times the turn, with its products added from z to x.
	const auto turn = tug.spin * frame.seconds;
	float angle = 0.0f;
	auto axis = turn;
	if (turn != glm::vec3(0.0f))
	{
		angle = x87::Length<x87::SumOrder::Xyz>(turn);
		axis = turn * (1.0f / angle);
	}
	const auto turnMatrix = x87::TurnAbout(axis, angle);
	constexpr x87::AxisOrders k_FromZ {{{2, 1, 0}, {2, 1, 0}, {2, 1, 0}}};
	for (glm::length_t row = 0; row < 3; ++row)
	{
		tug.axes[row] = x87::TurnPoint(turnMatrix, tug.axes[row], k_FromZ);
	}
	// How fast its middle moves as it leans, the speed it has when it comes free
	const auto halfAfter = tug.base + tug.axes[1] * (0.5f * frame.height);
	tug.pullVelocity =
	    frame.leans && frame.seconds > 0.0f ? (halfAfter - halfBefore) * (1.0f / frame.seconds) : glm::vec3(0.0f);
	return result;
}

glm::vec3 hand_grab::TugHandPoint(const Tug& tug, float holdDistance, float stretch)
{
	// The hand is at the grip of the drawn thing: its axes made unit, its up axis stretched, the point moved by them
	glm::mat4 drawn(1.0f);
	for (glm::length_t row = 0; row < 3; ++row)
	{
		drawn[row] = glm::vec4(UnitRow(tug.axes[row]), 0.0f);
	}
	drawn[1] = glm::vec4(glm::vec3(drawn[1]) * stretch, 0.0f);
	drawn[3] = glm::vec4(tug.base, 1.0f);
	constexpr x87::AxisOrders k_HandOrder {{{0, 2, 1}, {2, 1, 0}, {2, 1, 0}}};
	return x87::TransformPoint(drawn, {0.0f, holdDistance, 0.0f}, k_HandOrder);
}

bool hand_grab::IsThrow(glm::vec3 velocity, bool byCreature)
{
	const float across = velocity.x * velocity.x + velocity.z * velocity.z;
	return across > (byCreature ? k_CreatureThrowSpeedSquared : k_HandThrowSpeedSquared);
}

bool hand_grab::IsFastRelease(glm::vec3 velocity)
{
	// The game adds the squares from z to x
	return x87::DotZyx(velocity, velocity) > k_FastReleaseSpeedSquared;
}

glm::vec3 hand_grab::ThrowVelocity(std::optional<glm::vec3> recorded, bool springOn, glm::vec3 springVelocity)
{
	const auto velocity = recorded.value_or(springOn ? springVelocity : glm::vec3(0.0f));
	// The game compares the square of the speed, with the squares added from z to x. A velocity of none stays none.
	const float squared = x87::DotZyx(velocity, velocity);
	if (k_MaxThrowSpeed * k_MaxThrowSpeed < squared && velocity != glm::vec3(0.0f))
	{
		return velocity * (k_MaxThrowSpeed / std::sqrt(squared));
	}
	return velocity;
}

glm::vec3 hand_grab::SpinMomentum(const std::array<std::array<float, 3>, 3>& inertia, glm::vec3 spin)
{
	// Each part is the sum down one column of the inertia: the first row, then the third, then the second
	glm::vec3 momentum;
	for (glm::length_t part = 0; part < 3; ++part)
	{
		const auto column = static_cast<size_t>(part);
		const float sum = ((inertia[0][column] * spin.x) + (inertia[2][column] * spin.z)) + (inertia[1][column] * spin.y);
		momentum[part] = sum + 0.0f;
	}
	return momentum;
}

bool hand_grab::PotPours(glm::vec3 velocity)
{
	// The game adds the squares from z to x. A speed that is not a number pours, as the game's compare does.
	return !(x87::DotZyx(velocity, velocity) > k_PourSpeedSquared);
}

glm::vec3 hand_grab::ReleaseSpinTorque(float mass, float speed, glm::vec3 handMoved)
{
	// A twist about the level axis across the hand's motion since it let go. Our bodies add a turn with the opposite
	// sign to the original game, thus each sign changes. Keep the order of the products: the factor times the mass
	// times the motion, then the speed.
	const float acrossX = k_ReleaseSpinFactor * (mass * handMoved.x);
	const float acrossZ = k_ReleaseSpinFactor * (mass * handMoved.z);
	return {speed * acrossZ, 0.0f, -(acrossX * speed)};
}

bool hand_grab::LandsOnRelease(const Landing& landing)
{
	if (landing.thrown || (landing.raised && !landing.computerVillager))
	{
		return false;
	}
	const bool ground =
	    landing.dryLand || (landing.nearestAltitude.has_value() && *landing.nearestAltitude > k_LowestLandingAltitude);
	if (!ground)
	{
		return false;
	}
	return !landing.needsGentleSlope || landing.normalY >= k_LeastLandingNormalY;
}

LandedOutcome hand_grab::OutcomeOfLanding(const LandedThing& thing)
{
	if (!thing.living && !thing.fence && (!thing.tree || thing.burning || !thing.onLand))
	{
		return LandedOutcome::Settles;
	}
	// A tree a god's hand held tilted, or mustn't plant again, falls rather than being planted
	if (thing.tree && !thing.byCreature &&
	    (thing.dontReplant || std::abs(thing.tiltX) > k_UprightTilt || std::abs(thing.tiltZ) > k_UprightTilt))
	{
		return LandedOutcome::Falls;
	}
	return LandedOutcome::LeavesPhysics;
}

glm::vec2 hand_grab::HeldTilt(const glm::mat3& rotation, const glm::vec3& scale)
{
	// The game reads the rows of its drawn matrix, where each axis of the turn carries the scale
	const auto angles = x87::GameAnglesYxz(rotation[0] * scale.x, rotation[2] * scale.z);
	return {angles.x, angles.z};
}

namespace
{
/// The game turns a scoop takes to ramp up: its seconds at ten turns a second, whole
int32_t ScoopRampTurns(const ScoopFacts& facts)
{
	constexpr float k_TurnsPerSecond = 1000.0f / static_cast<float>(k_TurnMs);
	return static_cast<int32_t>(k_TurnsPerSecond * facts.rampSeconds);
}
} // namespace

float hand_grab::ScoopRamp(uint32_t turns, const ScoopFacts& facts)
{
	const auto rampTurns = ScoopRampTurns(facts);
	// A ramp of no turns is over at once, except at its very first turn, where the game's share comes out as nothing
	if (rampTurns <= 0)
	{
		return turns == 0 ? 0.0f : 1.0f;
	}
	const float share = std::clamp(static_cast<float>(turns) / static_cast<float>(rampTurns), 0.0f, 1.0f);
	return share * share;
}

uint32_t hand_grab::ScoopAmount(uint32_t turns, const ScoopFacts& facts)
{
	const float ramp = ScoopRamp(turns, facts);
	// The difference is taken as the game takes it, unsigned
	const auto rise = static_cast<double>(static_cast<uint32_t>(facts.perTurnEnd - facts.perTurn));
	return static_cast<uint32_t>(static_cast<double>(facts.perTurn) + rise * static_cast<double>(ramp));
}

uint32_t hand_grab::ScoopSoundPitch(float ramp)
{
	constexpr float k_Start = 60.0f;
	constexpr float k_Rise = 180.0f;
	return static_cast<uint32_t>(ramp * k_Rise + k_Start);
}

uint32_t hand_grab::ScoopTaken(uint32_t wanted, uint32_t sourceHas, uint32_t held, const ScoopFacts& facts)
{
	uint32_t taken = std::min(wanted, sourceHas);
	if (facts.maxPickedUp != 0)
	{
		const uint32_t room = held < facts.maxPickedUp ? facts.maxPickedUp - held : 0;
		taken = std::min(taken, room);
	}
	return taken;
}

hand_grab::GripFeedback hand_grab::GripFeedbackOf(const GripFacts& facts)
{
	if (!facts.onLand)
	{
		return facts.paused || facts.handHoldsThing ? GripFeedback::None : GripFeedback::Splash;
	}
	return facts.cinemaBars ? GripFeedback::None : GripFeedback::Dust;
}
