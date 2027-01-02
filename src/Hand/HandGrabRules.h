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
#include <string_view>

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/AllMeshes.h"
#include "Common/InputSteps.h"
#include "Enums.h"

/// The rules of the god hand taking hold of things, carrying them and letting them go: what it may pick up and how long
/// it waits to, how each kind of thing hangs in it, the spring that drags the hand along with what it holds, and whether
/// a release is a throw, a put-down or a pour. Pure functions, tested on their own; the hand's system applies them.
namespace openblack::hand_grab
{

/// A press shorter than this is a tap; untuggable things and things in flight are only taken once it is held this long
inline constexpr uint32_t k_GrabWaitMs = 225;
/// A game turn, in milliseconds, as the wait counts the turns gone by
inline constexpr uint32_t k_TurnMs = 100;
/// The hand's fade into its pulling pose; a pull only starts once it is over
inline constexpr float k_PullBlendSeconds = 0.13f;
/// The shortest time from the press to the first pull, which frees all things but a tree. The game drew the fade and then
/// one more frame before it pulled: nine frames at 60 a second. A press that ends sooner is a tap at any frame rate. The
/// small part that it leaves out is for frames that are counted in whole microseconds.
inline constexpr float k_PullLeastSeconds = (9.0f * input_steps::k_StepSeconds) - 0.00001f;

/// The time of a pull before it can move the thing
struct PullWait
{
	/// How long the hand has been in its pulling pose
	float seconds {0.0f};
	/// The next frame does not pull
	bool waits {true};
};
/// A frame of the pull goes by. The time of the frame that the press came in was before the press, so it does not count.
/// Gives whether the hand pulls in this frame. While a recording holds the button, the pull counts the time of the recording
/// (recordedSeconds). That clock and the clock of the frames can differ by some milliseconds, and the recorded let go comes
/// by the clock of the recording.
[[nodiscard]] constexpr bool AdvancePullWait(PullWait& wait, float frameSeconds, bool pressFrame,
                                             std::optional<float> recordedSeconds = std::nullopt)
{
	if (recordedSeconds.has_value())
	{
		wait.seconds = *recordedSeconds;
	}
	else if (!pressFrame)
	{
		wait.seconds += frameSeconds;
	}
	// The pull starts the frame after the hand has faded into its pulling pose
	const bool pulls = !wait.waits && wait.seconds >= k_PullLeastSeconds;
	wait.waits = wait.seconds < k_PullBlendSeconds;
	return pulls;
}

/// Rocks wider than this across the ground can't be picked up
inline constexpr float k_RockMaxPickUpRadius = 3.6f;

/// The hand's spring, dragging the hand after where it should be while it is ready to throw
inline constexpr float k_SpringStiffness = 260.0f;
inline constexpr float k_SpringDamping = 40.0f;
/// The spring is stepped in steps of this many milliseconds of game time
inline constexpr uint32_t k_SpringStepMs = 10;
/// Nothing leaves the hand faster than this
inline constexpr float k_MaxThrowSpeed = 124.0f;

/// A release is a throw when its speed across the ground, squared, is more than this; slower it is a put-down
inline constexpr float k_HandThrowSpeedSquared = 4.0f;
/// The same for what a creature lets go of
inline constexpr float k_CreatureThrowSpeedSquared = 1.0f;
/// A pot let go no faster than this (its whole speed squared) is poured out where it is
inline constexpr float k_PourSpeedSquared = 5.0f;
/// A release faster than this (squared) is laid along the slope only when it is a tree
inline constexpr float k_FastReleaseSpeedSquared = 1.0f;

/// After a throw the hand's motion gives what it threw a twist: this long after letting go...
inline constexpr uint32_t k_ReleaseSpinDelayMs = 180;
/// A handful poured out of the hand pours for three quarters of a second; a scoop's stream flows for at most a minute
inline constexpr float k_PourSeconds = 0.75f;
inline constexpr float k_ScoopStreamSeconds = 60.0f;
/// ...by this much times its mass and speed, for one game turn
inline constexpr float k_ReleaseSpinFactor = 1.6f;

/// What the hand holds hangs this far below it on the palm
inline constexpr float k_AboveHang = 0.2f;
/// What it holds any other way hangs at least this far below it
inline constexpr float k_MinimumHang = 1.9f;
/// A rooted thing (a standing tree) hangs a further share of its height lower
inline constexpr float k_RootedHangShare = 0.1f;
/// The point the hand picks on the land under the cursor is raised by this share of the hang
inline constexpr float k_CursorRaiseShare = 0.6f;
/// What the hand takes hangs at least this share of the hand's own height below it
inline constexpr float k_LeastLoweringShare = 0.3f;
/// The hand's standard height
inline constexpr float k_StandardHandHeight = 3.2f;

/// Put down tilted more than this (radians, either way), a tree isn't planted again
inline constexpr float k_UprightTilt = 0.2f;
/// People, animals and fences put down on ground steeper than this (the up of the land's normal) slide off instead
inline constexpr float k_LeastLandingNormalY = 0.7f;
/// A put-down stands where it is over dry land, or where the nearest cell stands higher than this
inline constexpr uint8_t k_LowestLandingAltitude = 1;

/// The kinds of thing as the hand treats them
enum class GrabKind : uint8_t
{
	/// Nothing the hand may take
	None,
	Villager,
	Animal,
	/// A rock, a heavy static or a dead tree: refused only when a rock wider than the hand can lift
	Rock,
	/// Any other static: toys, fences, totems, stones
	MobileStatic,
	/// Loose things: pots, balls, mushrooms, logs
	MobileObject,
	/// The one loose thing held on the palm
	Poo,
	Tree,
	DeadTree,
	/// A big forest, which is never held itself: the hand takes one of its trees
	BigForest,
	/// A miracle's seed out of the hand, shown over the miracle that it cast. The hand takes it back as a seed.
	SpellSeed,
};

/// What deciding whether the hand may take a thing needs to know of it
struct Holdable
{
	GrabKind kind {GrabKind::None};
	/// It is still in the world, not being taken away
	bool available {true};
	/// A villager inside its home
	bool atHome {false};
	/// Held by a hand already
	bool inHand {false};
	/// A villager on its way to hide in a building
	bool hiding {false};
	/// An animal whose kind the player may pick up
	bool speciesAllows {false};
	/// Its radius across the ground, at its scale
	float radius {0.0f};
	/// A rock (not another heavy static): its size limits it
	bool isRock {false};
	/// A miracle's seed of the player whose hand takes it
	bool ownSeed {false};
};

/// Whether a thing of its kind says the hand may hold it
[[nodiscard]] bool ValidForPlaceInHand(const Holdable& thing);
/// Whether the hand pulls at a thing of its kind until it comes free. One it can't pull at (a big forest) is taken
/// once the button has been held a while, as a thing in flight is caught.
[[nodiscard]] bool Tuggable(GrabKind kind);

/// The checks a press goes through, in the game's order, before the hand takes a thing
struct Gate
{
	bool spaceInHand {true};
	bool alreadyInHand {false};
	bool valid {false};
	/// A script said it can't be picked up
	bool cannotBePickedUp {false};
	/// Something else carries it (a tornado)
	bool carried {false};
	/// The hand is in its player's influence (or the thing doesn't need it to be)
	bool inInfluence {true};
};
/// Whether a press on a thing takes it; otherwise the press is a tap
[[nodiscard]] bool PassesGate(const Gate& gate);
/// Whether a press on a thing that the hand does not take clicks the thing and taps it at once. This is true for a thing
/// that the hand could hold (a valid kind that a script does not stop), for a thing that takes taps, and for any thing
/// while the leash is loose in the hand. A press on another thing is a press on the land, and only the release clicks
/// the thing.
[[nodiscard]] constexpr bool PressTapsThing(const Gate& gate, bool validToTap, bool leashHeldLoose)
{
	return (gate.valid && !gate.cannotBePickedUp) || validToTap || leashHeldLoose;
}
/// Why a press on a thing doesn't take it, in a few words; empty when it does
[[nodiscard]] std::string_view GateRefusal(const Gate& gate);

/// How long a press has been held: by the clock, but no more than the game turns gone by allow
[[nodiscard]] uint32_t ElapsedMs(uint32_t nowMs, uint32_t pressMs, uint32_t turn, uint32_t pressTurn);

/// Whether the hand is ready to take an object that a script or a globe puts in it: it holds nothing (no thing, no
/// handful and no miracle), and it does not hold a creature to stroke or slap it
[[nodiscard]] constexpr bool ReadyForObject(bool holdsSomething, bool holdsCreature)
{
	return !holdsSomething && !holdsCreature;
}

/// What a press of the Action button does to a fireball under the empty hand, in the player's influence
enum class FireBallPress : uint8_t
{
	/// The press taps the player's own fireball at once. The tap cannot catch it, so the ball goes on.
	TapAtOnce,
	/// The press waits on another player's fireball. A quick release taps it, a long hold takes it.
	Wait,
};
[[nodiscard]] constexpr FireBallPress PressOnFireBall(bool ownBall)
{
	return ownBall ? FireBallPress::TapAtOnce : FireBallPress::Wait;
}
/// Whether a press that waits on a fireball takes it now. A fireball cannot be tugged, so the hand takes it when the
/// press lasts as long as a tap can.
[[nodiscard]] constexpr bool TakesFireBallAtHold(uint32_t elapsedMs)
{
	return elapsedMs >= k_GrabWaitMs;
}
/// Whether the release of a press that waits on a fireball is a tap
[[nodiscard]] constexpr bool TapsFireBallAtRelease(uint32_t elapsedMs)
{
	return elapsedMs <= k_GrabWaitMs;
}

/// How a kind of thing hangs in the hand
struct HoldFacts
{
	HoldType type {HoldType::Above};
	/// Its height times this is how far its model hangs below the hand
	float loweringMultiplier {0.0f};
	/// How far it spreads out of the hand, which opens the hand's pose
	float holdRadius {0.0f};
};
/// How a thing hangs: from its kind, its static's row and model, and its size at its scale
[[nodiscard]] HoldFacts HoldOf(GrabKind kind, MobileStaticInfo staticType, MeshId mesh, float height, float radius);

/// How far a thing hangs below the hand as the hand takes hold of it to pull it free: its own hang, but no closer than a
/// share of the hand's height
[[nodiscard]] float HoldDistance(float loweringMultiplier, float height, float handSize);
/// How far the hand rises for what it holds: a little for the palm, else its hang (its lowering times its height as the
/// hand last measured it) at the least; a standing tree a share of its height more
[[nodiscard]] float HandRise(HoldType hold, float lowering, float handSize, std::optional<float> rootedHeight);
/// How far the point the hand picks on the land is raised for what it holds
[[nodiscard]] float CursorRaise(float handRise);
/// Each axis made as long as the size: the size divided by the axis's length, times the axis. The squares of the first
/// axis are added z, x, then y, and those of the other two z, y, then x. An axis with all its parts zero stays.
[[nodiscard]] glm::mat3 AxesAtSize(const glm::mat3& axes, float size);

/// The spring that drags the hand after where it should be while it is ready to throw. It takes a fixed step for every
/// few milliseconds of game time, and what it holds leaves the hand at its speed. The game time the hand spends holding
/// things is counted all along, the spring on or not, and the spring catches up with all of it when it next steps.
/// The game stepped it at least once a frame, at the screen's 60 Hz refresh. So at each step of the player's input (a
/// sixtieth of a second, see input_steps) with no step of the spring since the last, the spring takes one anyway: the
/// game paused, or its time held back. A step of game time comes once the game time has run to its end, and goes towards
/// the place of the hand at that time, between its places at the start and the end of the frame. So the hand's speed,
/// and a throw's, is the same at any frame rate.
class HandSpring
{
public:
	/// The spring takes hold at the hand, at rest; the time counted so far is kept
	void Start(glm::vec3 position);
	/// A frame of holding goes by, some game milliseconds long, whether the spring is on or not
	void Count(uint32_t frameGameMs);
	/// The spring steps towards where the hand should be. The hand goes from one place at the start of the frame to the
	/// other at its end. The spring takes as many steps as the game time counted allows. It also takes one step at each
	/// step of the input that has no step of the spring since the last.
	void Step(glm::vec3 from, glm::vec3 to, const input_steps::Steps& refreshes);
	[[nodiscard]] glm::vec3 Position() const { return _position; }
	[[nodiscard]] glm::vec3 Velocity() const { return _velocity; }
	[[nodiscard]] uint32_t StepsTaken() const { return _steps; }
	/// The game time counted while holding, and the time the spring has stepped through
	[[nodiscard]] uint32_t CountedMs() const { return _elapsedMs; }
	[[nodiscard]] uint32_t SteppedMs() const { return _steppedMs; }

private:
	void StepOnce(glm::vec3 target);

	glm::vec3 _position {0.0f};
	glm::vec3 _velocity {0.0f};
	uint32_t _elapsedMs {0};
	uint32_t _steppedMs {0};
	/// The game time counted at the start of the frame, and whether the spring has stepped since the last step of the
	/// input
	uint32_t _frameStartMs {0};
	bool _steppedSinceRefresh {false};
	/// How many steps the last Step took
	uint32_t _steps {0};

public:
	/// Gives each field to a visitor, so that a save writes zero into the gaps between the fields
	template <typename Visitor>
	static void VisitPlainFields(const HandSpring& self, Visitor&& visit)
	{
		visit(self._position, self._velocity, self._elapsedMs, self._steppedMs, self._frameStartMs, self._steppedSinceRefresh,
		      self._steps);
	}
};

/// A countdown in game milliseconds: still to run, run out this frame, or used up without running out (it reached
/// exactly nothing, or had nothing left), which cancels what it counts down to
enum class Countdown : uint8_t
{
	Running,
	RunOut,
	Cancelled,
};
/// A frame of some game milliseconds passes on a countdown
[[nodiscard]] Countdown CountDown(int32_t& msLeft, uint32_t frameMs);

/// Pulling a rooted thing free
inline constexpr float k_TugStiffness = 1000.0f;
/// The hand's greatest pull, for each step of its strength (which is never more than nothing)
inline constexpr float k_MaxForcePerStrength = 600000.0f;
/// The pulled thing turns about its base with this much heaviness, and is damped by this much times its spin
inline constexpr float k_TugTurnInertia = 1000.0f;
inline constexpr float k_TugTurnDamping = 4000.0f;
/// It stretches towards the hand by no more than this, easing to it over this long
inline constexpr float k_TugMaxStretch = 1.3f;
inline constexpr float k_TugStretchSeconds = 0.3f;

/// The hand's greatest pull at a strength
[[nodiscard]] float MaxForce(float strength);

/// What a pulled thing is as the hand pulls at it
struct Tug
{
	/// Its axes, scaled, as it leans; and its base on the land, which it turns about
	glm::mat3 axes {1.0f};
	glm::vec3 base {0.0f};
	/// How it is turning
	glm::vec3 spin {0.0f};
	/// How fast the point at half its height moved last frame
	glm::vec3 pullVelocity {0.0f};
};

/// What the hand pulls with and against, a frame long
struct TugFrame
{
	/// Where the hand's line meets the plane of the land under the thing
	glm::vec3 hand {0.0f};
	/// How far up the thing the hand grips it
	float holdDistance {0.0f};
	float maxForce {k_MaxForcePerStrength};
	/// Its weight (its mass) and its height
	float weight {0.0f};
	float height {0.0f};
	/// Only trees are really pulled at; anything else comes free at once
	bool tree {false};
	/// Heavy things of the rock material neither lean nor stretch
	bool leans {true};
	float seconds {0.0f};
};

/// What a frame of pulling came to
struct TugResult
{
	/// The pull, capped at the hand's greatest
	glm::vec3 force {0.0f};
	/// How far it stretches towards the hand next
	float stretchTarget {1.0f};
	bool comesFree {false};
};

/// Where the hand grips the thing: up its axis from its base
[[nodiscard]] glm::vec3 TugGrip(const Tug& tug, float holdDistance);
/// A frame of the hand pulling at a rooted thing: the pull, whether it comes free, and how it leans
[[nodiscard]] TugResult PullAt(Tug& tug, const TugFrame& frame);
/// Where the hand is drawn as it pulls, on the thing as it leans and stretches
[[nodiscard]] glm::vec3 TugHandPoint(const Tug& tug, float holdDistance, float stretch);

/// Whether a release at a velocity is a throw rather than a put-down (a creature's at a lower speed)
[[nodiscard]] bool IsThrow(glm::vec3 velocity, bool byCreature);
/// Whether a release is fast enough that only a tree is laid along the slope as it leaves the hand
[[nodiscard]] bool IsFastRelease(glm::vec3 velocity);
/// The velocity a throw leaves the hand at: a hand demonstration's recorded throw while it stands, else the spring's
/// while the spring is on, else none; never faster than the most a throw can be
[[nodiscard]] glm::vec3 ThrowVelocity(std::optional<glm::vec3> recorded, bool springOn, glm::vec3 springVelocity);
/// The spin of a thing as it leaves the hand, as the bodies count the turn: the body's inertia, as rows, times the spin
/// of the hand. The game adds the parts of each row in the order x, z, y, then a zero. A hand that holds a thing has no
/// spin, thus each part is a positive zero.
[[nodiscard]] glm::vec3 SpinMomentum(const std::array<std::array<float, 3>, 3>& inertia, glm::vec3 spin);
/// Whether a pot let go at a velocity is poured out where it is
[[nodiscard]] bool PotPours(glm::vec3 velocity);
/// The twist a throw gets from how far the hand moved since letting go, for a body of a mass at a speed: a turning force
/// about the level axis across the hand's motion
[[nodiscard]] glm::vec3 ReleaseSpinTorque(float mass, float speed, glm::vec3 handMoved);

/// What deciding whether a put-down stands where it is needs
struct Landing
{
	bool thrown {false};
	/// It had to be raised over something under it
	bool raised {false};
	/// A villager let go by a computer player stands even when raised
	bool computerVillager {false};
	bool dryLand {false};
	/// The altitude of the cell nearest it, none off the map
	std::optional<uint8_t> nearestAltitude;
	/// A person, an animal or a fence, which needs ground that isn't too steep
	bool needsGentleSlope {false};
	/// The up of the land's normal under it
	float normalY {1.0f};
};
/// Whether a release stands where it is put down rather than flying
[[nodiscard]] bool LandsOnRelease(const Landing& landing);

/// What happens to a put-down that stands
enum class LandedOutcome : uint8_t
{
	/// It leaves the physics at once, its kind's landing run (people, animals, fences, trees planted again)
	LeavesPhysics,
	/// It stays in the physics, settling where it is put
	Settles,
	/// A tree held tilted or not to be planted again: it stays in the physics and falls, not counted as put down
	Falls,
};
struct LandedThing
{
	bool living {false};
	bool fence {false};
	bool tree {false};
	bool burning {false};
	bool onLand {false};
	/// Its tilt about its two level axes as the hand held it
	float tiltX {0.0f};
	float tiltZ {0.0f};
	/// The hand was made to let go, or the thing mustn't be planted again
	bool dontReplant {false};
	/// A creature let it go: its tilt and planting aren't asked
	bool byCreature {false};
};
[[nodiscard]] LandedOutcome OutcomeOfLanding(const LandedThing& thing);
/// The tilt of a thing put down, as the game measures it: the angles about x and z, taken off the drawn turn with its
/// scale in it. The result is (about x, about z).
[[nodiscard]] glm::vec2 HeldTilt(const glm::mat3& rotation, const glm::vec3& scale);

/// What a handful's table says of scooping it up
struct ScoopFacts
{
	/// The first scoop, and what each game turn scoops as the scoop ramps up from the one to the other
	uint32_t initial {0};
	uint32_t perTurn {0};
	uint32_t perTurnEnd {0};
	/// The most a handful can hold, nothing for no limit
	uint32_t maxPickedUp {0};
	/// How long the scoop takes to ramp up, in seconds
	float rampSeconds {0.0f};
};
/// How far a scoop has ramped up after some game turns, 0 to 1: the share of its ramp gone, squared
[[nodiscard]] float ScoopRamp(uint32_t turns, const ScoopFacts& facts);
/// What a game turn of scooping takes, after some turns of it
[[nodiscard]] uint32_t ScoopAmount(uint32_t turns, const ScoopFacts& facts);
/// The scooping sound's playback rate in percent, rising from 60 to 240 as the scoop ramps up
[[nodiscard]] uint32_t ScoopSoundPitch(float ramp);
/// What a scoop takes, no more than the source has nor than the handful has room for
[[nodiscard]] uint32_t ScoopTaken(uint32_t wanted, uint32_t sourceHas, uint32_t held, const ScoopFacts& facts);
/// Whether the let-go of a scoop shows the amount that the hand holds on the computer that lets go, before the end of
/// the lock goes to the turn. Only a field does this, and only when the player of the field is the player of this
/// computer. The other player's fields, and a field of no town, show nothing.
[[nodiscard]] constexpr bool FieldShowsHeldAtLetGo(bool isField, std::optional<PlayerNames> fieldPlayer, PlayerNames local)
{
	return isField && fieldPlayer == local;
}

/// What the player sees and hears when the hand grips the land or the sea
enum class GripFeedback : uint8_t
{
	/// A puff of dust and one of the land grab sounds
	Dust,
	/// A ring on the water and the next water sound
	Splash,
	/// Nothing: a grip of the land while a script has the cinema bars in, or a grip of the sea that makes no splash
	None,
};
/// The facts that decide the feedback of a grip
struct GripFacts
{
	/// The hand grips the land, not the sea
	bool onLand;
	/// A script has the cinema bars in
	bool cinemaBars;
	/// The game is paused
	bool paused;
	/// The hand of this computer takes or holds a thing, from the press on the thing until the hand lets go of it
	bool handHoldsThing;
};
/// The feedback of a grip. The cinema bars stop the dust and the sound of a grip of the land, but not the splash of a
/// grip of the sea. A grip of the land always makes its dust and its sound when the cinema bars are out.
/// A grip of the sea makes no ring and no sound in these conditions, and the next water sound stays the same:
/// - The game is paused.
/// - The hand of this computer takes or holds a thing.
[[nodiscard]] GripFeedback GripFeedbackOf(const GripFacts& facts);

} // namespace openblack::hand_grab
