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
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Enums.h"
#include "FightMarks.h"
#include "Physics/Body.h"

/// Creature fights: two creatures duel inside a circular arena. Each plays a small set of fight states (starting,
/// standing in its stance, acting, blocking, casting, reeling, fainting) fed by a queue of up to twelve moves. The
/// player fills the queue by clicking the opponent's body high, in the middle or low, their own creature to block, or
/// the ground to step, holding the click to charge a blow. Left alone, the creature fights by itself, more or less
/// aggressively by what it has learnt of fighting. Each blow takes from a fight health of its own, which starts at
/// (life + 1) / 2; at nothing the creature faints, and a quarter of what it lost comes off its real life afterwards.
/// Creatures never die of it: the loser lies out cold a while, is taken home, rests and gets up again.
namespace openblack::creature_fight
{
/// The places of the fight animations in the creature spec file
namespace animations
{
constexpr size_t k_Faint = 106;
constexpr size_t k_GetUp = 107;
/// Played while a charged blow waits to be let go
constexpr size_t k_PowerUp = 108;
constexpr size_t k_StartCast = 110;
constexpr size_t k_Cast = 111;
constexpr size_t k_EndCast = 112;
constexpr size_t k_Start = 122;
constexpr size_t k_Stance = 123;
constexpr size_t k_Finish = 124;
/// The blows: high, eye, belly, pelvis, knee and special, then a second of each
constexpr size_t k_FirstAttack = 125;
constexpr size_t k_AttackCount = 12;
constexpr size_t k_AttackHigh = 125;
constexpr size_t k_AttackEye = 126;
constexpr size_t k_AttackBelly = 127;
constexpr size_t k_AttackPelvis = 128;
constexpr size_t k_AttackKnee = 129;
constexpr size_t k_AttackSpecial = 130;
constexpr size_t k_AttackSpecial2 = 136;
constexpr size_t k_StepForward = 137;
constexpr size_t k_StepBack = 138;
constexpr size_t k_StepRight = 139;
constexpr size_t k_StepLeft = 140;
constexpr size_t k_StartBlock = 142;
constexpr size_t k_Block = 143;
constexpr size_t k_EndBlock = 144;
/// Reeling from a blow high, in the middle and low, each followed by its right, left, top and bottom versions
constexpr size_t k_RecoilHigh = 179;
constexpr size_t k_RecoilMid = 184;
constexpr size_t k_RecoilLow = 189;
/// The first clip after the reels. The sway poses of the body start at this clip, and a blow does not play them.
constexpr size_t k_AfterRecoils = 194;
/// Reeling back while blocking
constexpr size_t k_RecoilBlock = 198;
/// The actions played around a fight: the taunt or the rude gesture before it, and being happy, sad or showing off after
/// it
constexpr size_t k_Taunt = 70;
constexpr size_t k_Rude = 222;
constexpr size_t k_Happy = 55;
constexpr size_t k_Sad = 56;
constexpr size_t k_Impress = 65;
} // namespace animations

[[nodiscard]] bool IsAttack(size_t animation);
[[nodiscard]] bool IsSpecialAttack(size_t animation);
[[nodiscard]] bool IsStep(size_t animation);

/// random(n) is a whole number from 0 to n - 1
using Random = std::function<uint32_t(uint32_t)>;

// The arena

/// The arena's radius is 2.6 times the bigger creature's height, 15 units for each of its size, at most 60
constexpr float k_ArenaHeightPerSize = 15.0f;
constexpr float k_ArenaRadiusPerHeight = 2.6f;
constexpr float k_MaxArenaRadius = 60.0f;
/// The two creatures take their places this many units of their size either side of its middle
constexpr float k_SpotPerSize = 15.0f;
/// Within this many units of their size of their place counts as arrived
constexpr float k_ArrivalPerSize = 1.5f * 15.0f;
/// Moves are only made, and creatures only step back or sideways, within this share of the radius
constexpr float k_RangeShare = 0.8f;

struct Arena
{
	glm::vec2 centre {0.0f};
	float radius {0.0f};
};
[[nodiscard]] float ArenaRadius(float sizeA, float sizeB);
/// Where a creature takes its place: the one that made the arena to the east of the middle, the other to the west
[[nodiscard]] glm::vec2 ArenaSpot(const Arena& arena, float size, bool madeIt);
[[nodiscard]] float ArrivalDistance(float size);
/// Whether a point is within the range moves are made in
[[nodiscard]] bool WithinRange(const Arena& arena, glm::vec2 point);
/// Where a creature that reels back in its block goes in one frame: to the new point only when that point is inside the
/// range, else it stays. Blows, steps and the reel from a blow move it with no limit.
[[nodiscard]] glm::vec2 BlockRecoilTo(const Arena& arena, glm::vec2 from, glm::vec2 to);
/// Whether a point is not inside the range. When either fighter is not inside it, the fighters stop their moves and
/// step back to the middle.
[[nodiscard]] bool OutsideRange(const Arena& arena, glm::vec2 point);
/// Whether the arena keeps the fighters from their moves: when either fighter is not inside the range
[[nodiscard]] bool KeepsInArena(const Arena& arena, glm::vec2 self, glm::vec2 opponent);
/// How far the body of a fighter reaches in front of its feet, from the points of its posed bones relative to its feet
/// and the direction that it faces. It is never less than zero.
[[nodiscard]] float ForwardExtent(std::span<const glm::vec2> bones, glm::vec2 forward);
/// How far the body of a fighter reaches in front of the place where it stands now, in the direction of its heading now.
/// The bones are the points on the land where the bones of its body were at the end of its last game turn, so a move
/// since then (its own step or a push) changes the result. It is never less than zero.
[[nodiscard]] float ForwardExtentFromLastTurn(std::span<const glm::vec2> bones, glm::vec2 at, float heading);
/// Where two fighters go when their bodies overlap. Each one moves by half the overlap, along the direction that the
/// first one faces: the first one moves back, the other one moves away. A fighter only moves to a point inside the range.
struct PullApart
{
	std::optional<glm::vec2> first;
	std::optional<glm::vec2> second;
};
/// The two fighters stand at two points. The extents are the sum of how far their two bodies reach in front of them.
[[nodiscard]] PullApart PullApartOf(const Arena& arena, glm::vec2 first, glm::vec2 second, glm::vec2 forward, float extents);
/// Where a fighter that makes a blow and its opponent go when their bodies overlap. The overlap counts all of how far
/// the striker's body reaches in front of it, but only half of how far the opponent's body reaches. Each one moves by
/// half the overlap, along the direction that the striker faces: the striker moves back, the opponent moves away. The
/// range of the arena does not stop these moves. When the bodies do not overlap, neither one moves.
[[nodiscard]] PullApart BlowPushOf(glm::vec2 striker, glm::vec2 opponent, glm::vec2 forward, float strikerExtent,
                                   float opponentExtent);

// Bands of the body

/// High, middle and low on the body, by shares of its height
enum class Band : uint8_t
{
	High,
	Mid,
	Low,
};
constexpr float k_LowBelow = 0.33f;
constexpr float k_HighAbove = 0.66f;
/// The band a height up the body falls in, as a share of the body's height
[[nodiscard]] Band BandOf(float shareOfHeight);

// Moves

enum class Step : uint8_t
{
	Forward,
	Back,
	Right,
	Left,
};
[[nodiscard]] size_t StepAnimation(Step step);
/// The step towards a point, given in the creature's frame (x to its right, y ahead). A point farther ahead or behind
/// than to the side picks the step forward or back. Each other point picks the step to the right when it is farther
/// on the negative side of the x axis than ahead or behind, else the step to the left.
[[nodiscard]] Step StepTowards(glm::vec2 local);
/// The step that a fighter in its stance takes back to the middle of the arena, when it is farther from the middle than
/// its body radius. The middle is given in the frame of the creature's model (x to the side of its model, y ahead), and
/// the distance is in three dimensions. A step forward or back needs the middle 1.5 times farther ahead than to the side.
[[nodiscard]] std::optional<Step> StepToMiddle(glm::vec2 local, float distance, float bodyRadius);
constexpr float k_StepToMiddleAheadShare = 1.5f;
/// Whether a creature at a point may take a step: forward always, back or sideways only within range
[[nodiscard]] bool CanStep(const Arena& arena, glm::vec2 position, Step step);

// The player's controls

/// The two buttons of the hand. The Move button makes its move at once, throwing away the moves queued; the Action
/// button adds its move to the end of the queue. Both charge a blow for as long as they are held.
enum class Button : uint8_t
{
	Move,
	Action,
};
/// Whether a press makes its move in place of the queue
[[nodiscard]] bool ReplacesQueue(Button button);
/// A press on the ground only directs the fight within the arena
[[nodiscard]] bool GroundPressCounts(const Arena& arena, glm::vec2 point);
/// The hand directs the fight of the player's creature only when all of these are true:
/// - the creature duels,
/// - the camera shows a fight,
/// - the hand holds no thing and no miracle.
[[nodiscard]] bool DirectsFight(bool playersCreatureDuels, bool cameraShowsFight, bool handEmpty);
/// Whether the hand is in the controls of a fight. This is true while the hand directs the fight. It is also true while
/// the player holds the button of a press on a body that the fight took. That hold continues after the fight ends,
/// until the player lets go of the button.
[[nodiscard]] bool InFightControls(bool directsFight, bool bodyPressHeld);
/// Whether the hand directs the fight for the fight music. A hold of a press on a body does not count.
[[nodiscard]] bool DirectsFightForMusic(bool directsFight, bool bodyPressHeld);
/// Whether a point on the land is in the arena. A double click on such a point makes the camera show the fight.
[[nodiscard]] bool InArena(const Arena& arena, glm::vec2 point);
/// What the hand offers over a fight: blocking over the player's own creature, attacking over its opponent, and
/// manoeuvring anywhere else
enum class Tip : uint8_t
{
	Block,
	Attack,
	Manoeuvre,
};
[[nodiscard]] Tip TipOver(bool overOwnCreature, bool overOpponent);
/// The tooltip shown for each, by its place among the game's tooltips
[[nodiscard]] uint32_t ToolTipIndex(Tip tip);

struct Move
{
	enum class Kind : uint8_t
	{
		/// Blows at a band of the opponent's body
		High,
		Mid,
		Low,
		Block,
		Special,
		/// Playing an animation, as stepping is
		Animation,
		Spell,
	};
	Kind kind {Kind::Mid};
	/// The animation played, or the spell cast
	uint32_t value {0};

	bool operator==(const Move&) const = default;

	/// Gives each field to a visitor, so that a save writes zero into the gaps between the fields
	template <typename Visitor>
	static void VisitPlainFields(const Move& self, Visitor&& visit)
	{
		visit(self.kind, self.value);
	}
};
[[nodiscard]] Move AttackMove(Band band);
[[nodiscard]] Move StepMove(Step step);
[[nodiscard]] Move BlockMove();
/// Whether the hand or a gesture of a player gives the move to the fighting creature of the player:
/// - A press on a creature gives a blow at a band of the body, or a block.
/// - A gesture gives the special move, or a fight miracle that the creature knows (knownMiracles).
/// Only the miracle has a value: the miracle that the creature casts. A step is a press on the ground, not such a move.
[[nodiscard]] bool HandGives(const Move& move, std::span<const MagicType> knownMiracles);

/// A move as scripts number them: 0, 1 and 2 blows high, in the middle and low, 3 a block, 4 the special move; with the
/// 0x8000 bit an animation played (a step), with the 0x4000 bit a miracle cast, each by the number in the low 14 bits.
/// None for any other number, which the game would try as a blow of that number.
[[nodiscard]] std::optional<Move> ScriptMove(uint32_t value);
constexpr uint32_t k_ScriptAnimationBit = 0x8000;
constexpr uint32_t k_ScriptSpellBit = 0x4000;

/// What a fighter is doing, as scripts ask it, by the animation playing
enum class FightAction : uint8_t
{
	/// Starting, in its stance, or finishing
	Stance = 0,
	Block = 1,
	Step = 2,
	Blow = 3,
	Casting = 4,
	Special = 5,
	ReelingHigh = 6,
	ReelingMiddle = 7,
	ReelingLow = 8,
	Fainted = 9,
	Other = 10,
};
[[nodiscard]] FightAction FightActionOf(size_t animation);

/// A blow is charged for as long as the click is held, up to 1.2 seconds
constexpr float k_MaxChargeMs = 1200.0f;
/// What a move starts charged at: a blow waits to be let go (none), blocks and animations need no charge, and special
/// moves and spells are fully charged
[[nodiscard]] std::optional<float> InitialCharge(Move::Kind kind);
[[nodiscard]] float ReleasedCharge(float heldMs);
/// In Creature Isle, the charge that a script gives the blow it queues: a share of the full charge, cut to whole
/// milliseconds, at most the full charge
[[nodiscard]] float ScriptChargeOfIsle(float share);
/// The speed that a blow asks for each millisecond of its charge: 1/1200 as a float
constexpr float k_SpeedPerChargeMs = 0.000833333354f;
/// The speed that a blow asks for by its charge, 0.5 to 1.5
[[nodiscard]] float BlowSpeed(float chargeMs);
/// How long a press counts as held for its charge: the time it was held, but no more than a tenth of a second for each
/// game turn since it was pressed, and one more
constexpr float k_HeldMsPerTurn = 100.0f;
[[nodiscard]] float HeldMs(float realMs, uint32_t turnsSincePress);

/// The fight's computer opponent asks for this speed for its blows
constexpr float k_AiBlowSpeed = 0.5f;
/// An action keeps the speed that it asks for plus this value. Only the damage of a blow uses the kept speed.
constexpr float k_ActionSpeedBase = 0.5f;
[[nodiscard]] float ActionSpeed(float askedSpeed);

struct QueuedMove
{
	Move move {};
	std::optional<float> chargeMs;

	/// Gives each field to a visitor, so that a save writes zero into the gaps between the fields
	template <typename Visitor>
	static void VisitPlainFields(const QueuedMove& self, Visitor&& visit)
	{
		visit(self.move, self.chargeMs);
	}
};

/// The moves a creature has been told to make, in turn, at most twelve
class MoveQueue
{
public:
	static constexpr size_t k_Capacity = 12;

	/// A move added at the back, charged as its kind starts, or in place of every other at the front. False when full.
	bool Push(const Move& move, bool replace);
	[[nodiscard]] std::optional<QueuedMove> Front() const;
	void Pop();
	void Clear();
	/// The move added last gets its charge, if it is a blow still waiting for it. False otherwise. A blow left waiting
	/// behind a later move never gets one, and stays in the queue.
	bool Release(float heldMs);
	/// Getting hit takes away the move added last when it is a blow that waits for its charge
	void CancelWaiting();
	[[nodiscard]] bool HasWaiting() const;
	[[nodiscard]] size_t Size() const { return static_cast<size_t>(_count); }
	[[nodiscard]] bool Empty() const { return _count == 0; }
	[[nodiscard]] std::span<const QueuedMove> Moves() const { return {_moves.data(), static_cast<size_t>(_count)}; }
	/// The queue made these moves (as many as it holds) with their charges as given, a blow without a charge waiting
	/// for the button to be let go if it is the last
	void Assign(std::span<const QueuedMove> moves);

private:
	std::array<QueuedMove, k_Capacity> _moves {};
	/// 64 bits on every build, so that the saved bytes of the whole value are the same on each build
	uint64_t _count {0};
	/// The move added last is a blow waiting for the button to be let go
	bool _awaitingRelease {false};

public:
	/// Gives each field to a visitor, so that a save writes zero into the gaps between the fields
	template <typename Visitor>
	static void VisitPlainFields(const MoveQueue& self, Visitor&& visit)
	{
		visit(self._moves, self._count, self._awaitingRelease);
	}
};

/// How many of the queued moves are blows at a band (not blocks, steps, miracles or the special move)
[[nodiscard]] uint32_t QueuedBlows(std::span<const QueuedMove> moves);
/// The queued moves that a script counts as the hits of a creature in a fight
enum class HitCount : uint8_t
{
	/// Only the blows at a band
	Blows,
	/// Each move except a block: also the steps, the miracles and the special move
	AllButBlocks,
};
/// The base game counts only the blows. Creature Isle counts each move except a block.
[[nodiscard]] constexpr HitCount HitCountOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return HitCount::Blows;
	case edition::Edition::CreatureIsle:
		return HitCount::AllButBlocks;
	}
	return HitCount::Blows;
}
/// The computer attacks a waiting opponent one turn in this many, by its tier
constexpr std::array<uint32_t, 3> k_AttackChances {16, 8, 1};
/// In Creature Isle, the computer attacks a waiting opponent more frequently
constexpr std::array<uint32_t, 3> k_IsleAttackChances {4, 2, 1};
/// Knocked out, a creature lies this long, and this much longer for each of its size
struct FaintLength
{
	float baseSeconds {8.0f};
	float secondsPerSize {4.0f};

	bool operator==(const FaintLength&) const = default;
};
/// In Creature Isle, each creature lies 4 seconds, and its size does not change this
constexpr FaintLength k_IsleFaintLength {.baseSeconds = 4.0f, .secondsPerSize = 0.0f};
/// The rules of a fight that are not the same in the two games
struct FightRules
{
	/// The computer attacks a fighter in its stance, or at the end of its cast, one turn in this many, by its tier
	std::array<uint32_t, 3> attackChances {k_AttackChances};
	/// Against a blow, the computer first draws one lot in four for a blow of its own. Then it draws for a block.
	bool strikesBackAtBlows {false};
	/// The fighter also tests the edge of the arena in three more conditions:
	/// - its action ends and it goes back to its stance,
	/// - a move goes into its queue,
	/// - it does a move that is not a blow.
	/// Near the edge, it then does not look at its queue and does not move apart from its opponent.
	bool keepsInArenaMore {false};
	/// An action that ends after the fight was called off goes to the finish, not to the stance
	bool calledOffActionFinishes {false};
	/// A creature that wins because its opponent has no life sets the stop of its fight. In Creature Isle, it does not set
	/// the stop: its current animation goes to its usual next state.
	bool winByLifeStops {true};
	/// How long a creature lies after a faint, in a fight and out of it
	FaintLength faintLength {};

	bool operator==(const FightRules&) const = default;
};
[[nodiscard]] constexpr FightRules FightRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.attackChances = k_IsleAttackChances,
		        .strikesBackAtBlows = true,
		        .keepsInArenaMore = true,
		        .calledOffActionFinishes = true,
		        .winByLifeStops = false,
		        .faintLength = k_IsleFaintLength};
	}
	return {};
}
/// How many of the queued moves a script counts as hits
[[nodiscard]] uint32_t QueuedHits(std::span<const QueuedMove> moves, HitCount count);
/// In Creature Isle, whether a fighter has not played what a script asked: it plays a blow, or a move that is not a
/// block waits in its queue
[[nodiscard]] bool BusyInFight(size_t animation, std::span<const QueuedMove> moves);

// Learning to fight

/// How the creature leans in fights, from -1 (defensive) to 1 (aggressive). A move nudges it as the move is made,
/// whoever asked for it: a block or a step towards defence, a blow or the special move towards attack; a miracle leaves
/// it be. See LearnsFromMove for the creatures that learn.
[[nodiscard]] float LearnTendency(float tendency, Move::Kind kind);
/// Whether a move from the queue teaches a creature to lean: a step teaches every creature, the other moves teach only
/// the human player's creature. The moves that the computer chooses do not go into the queue, thus they teach nothing.
[[nodiscard]] bool LearnsFromMove(Move::Kind kind, bool humanPlayers);
/// Whether the moves that a player sends teach the creature of the player to lean. In a game alone, only the creature of
/// the first player learns. In a network game, the creature of each human god learns on each computer, thus the worlds
/// stay the same.
[[nodiscard]] bool LearnsFromPresses(bool networkGame, bool firstPlayer, bool humanGod);
/// A creature's first fight starts it leaning against its alignment: evil creatures attack, good ones defend
[[nodiscard]] float FirstTendency(float alignment);
/// The lean a creature has learnt, as it starts a fight that it asked for. Until it completes a fight (a knock-out or a
/// fight that a script controls does not count), each fight that it starts sets the lean against its alignment again.
[[nodiscard]] float TendencyAtStart(uint32_t fightsCompleted, float learnt, float alignment);

// Health, stamina and fainting

[[nodiscard]] float FightHealthAtStart(float life);
[[nodiscard]] float StaminaAtStart(float energy, float exhaustion);
/// Stamina comes back a little every game turn, up to 1. A miracle in the fight uses it.
/// The game keeps 0.0016666 for this value. This float is not the float of 1/600.
constexpr float k_StaminaPerTurn = 0.0016666f;
[[nodiscard]] float RegainStamina(float stamina);
/// A quarter of the fight health lost comes off the real life at the end
constexpr float k_LifeLostShare = 0.25f;
/// The life of a creature after one payment for its fight. The life loses a quarter of the fight health that the
/// creature does not have. Nothing keeps the fight health or the life between 0 and 1, so after a knock out a payment
/// can take more than a quarter, and the life can go below 0.
[[nodiscard]] float LifeAfterFight(float life, float fightHealth);
/// A creature this healthy or less won't start a fight
constexpr float k_MinLifeToFight = 0.1f;
[[nodiscard]] bool HealthyEnoughToFight(float life);

/// What a creature is to the fight that it is in, for its mind
struct MindInFight
{
	/// It lies out cold, or it is in a fight
	bool knockedOut {false};
	bool fighting {false};
	/// It started the fight, by a plan of its own
	bool startedIt {false};
	bool planned {false};
	/// Its agenda waits for the fight now
	bool waitsForFight {false};
	/// It won by a knock-out, and is made to do something to the loser
	bool won {false};
	/// It is the other creature, and the first creature only asked it. It did not tell it to stand still yet.
	bool onlyAsked {false};
	/// It is the other creature, and the first creature freed its mind again after the response
	bool mindFree {false};
};
/// Whether the creature can choose a new plan. A creature that lies out cold cannot. In a fight, only the creature that
/// started the fight by a plan of its own can, while its agenda waits for the fight. A plan that it chooses ends the
/// fight. The other creature can choose until the first creature tells it to stand still, and a plan that it chooses
/// also ends the fight. Then it obeys, until the first creature frees its mind again after the response. A creature
/// that the leash, a script or a knock-out makes do something cannot choose either.
[[nodiscard]] bool LetsChoose(const MindInFight& mind);
/// Whether the creature obeys the creature that started its fight: its desires stand still from the order to stand
/// still until the fight is over, or until it wins by a knock-out
[[nodiscard]] bool ObeysInFight(const MindInFight& mind);
/// The priority of the plan of the creature that obeys in a fight, before the planner's scale. The plan is an order, but
/// it is not forced.
constexpr float k_ObeyPlanPriority = 1.0f;
/// A creature asked to fight agrees only to one between half and twice its own height, not while it lies dead, and only
/// when both or neither of them are under a script's control. The height rule is the one of every request to fight
/// (creature_friendship::NearInHeightToFight).
[[nodiscard]] bool AgreesToFight(float height, float askerHeight, bool dead, bool scripted, bool askerScripted);
/// The game counts the time that a creature lies after a faint in whole turns: the seconds times the turns in a second,
/// with the fraction dropped. Each product and sum is a float.
[[nodiscard]] uint16_t FaintWaitTurns(float size, uint32_t turnMilliseconds, const FaintLength& length = {});
/// After a faint, a creature with a player goes home. In Creature Isle, a tyke goes home too, also when it has no player.
/// Each other creature stays where it lies.
[[nodiscard]] bool GoesHomeAfterFaint(bool hasPlayer, bool tyke);
/// The whole turns that a wait counted, from the seconds that it added one turn at a time
[[nodiscard]] int32_t TurnsCounted(float seconds, float turnSeconds);
/// Taken home (fizzing out and back in, see creature_fizz), it waits this long before resting
constexpr float k_WaitAfterHomeSeconds = 3.0f;
/// After a faint, it rests to get better when its life is below this or it is more tired than this
constexpr float k_GetUpLife = 0.4f;
constexpr float k_RestedExhaustion = 0.3f;
[[nodiscard]] bool NeedsRest(float life, float exhaustion);

/// The wait of a knocked-out creature that lies where it fell
struct FaintWait
{
	float seconds {0.0f};
	/// The creature lay still in its faint at least one time. Then its wait started.
	bool started {false};
};
/// What the body of a knocked-out creature does in a turn
struct FaintBody
{
	/// The faint is on the body. Before it starts, the creature checks its hands.
	bool faintStarted {false};
	/// The body plays an action, such as the fall of the faint or a get-up
	bool acts {false};
	/// The body lies still in the loop of its faint
	bool lies {false};
};
/// Whether a turn counts in the wait of a knocked-out creature. The wait stops while the body plays an action that is
/// not the loop of the faint. A body that stands with no action, as after a script moves the creature, does not stop it.
[[nodiscard]] constexpr bool WaitTurnCounts(const FaintBody& body)
{
	return !body.acts || body.lies;
}
/// The wait after one turn of a knocked-out creature that lies where it fell. Before the creature lies still in its
/// faint for the first time, the wait has not started and its seconds are notStartedSeconds. After that, the wait counts
/// each turn that WaitTurnCounts lets it count, also when something moves the creature and its body stands.
[[nodiscard]] FaintWait LyingTurn(FaintWait wait, const FaintBody& body, float turnSeconds, float notStartedSeconds);
/// The wait of a creature that lies in a faint, as a count of whole turns. A long wait, such as a death for ever, needs
/// an exact count: a float sum of many turns does not stay exact.
struct FaintCount
{
	int32_t turns {0};
	/// The creature lay still in its faint at least one time. Then its wait started.
	bool started {false};
};
/// The same turn as LyingTurn above, but the wait counts whole turns. Before the creature lies still in its faint for the
/// first time, the count is notStartedTurns. After that, each turn that WaitTurnCounts lets it count adds one turn.
[[nodiscard]] FaintCount LyingTurn(FaintCount wait, const FaintBody& body, int32_t notStartedTurns);

// Blows

constexpr float k_HighDamage = 0.05f;
constexpr float k_LowDamage = 0.03f;
/// A blocked blow does a tenth of the damage
constexpr float k_BlockedShare = 0.1f;
/// The damage compares the strengths of the two bodies after it adds this to each
constexpr float k_StrengthShift = 3.0f;
constexpr float k_MinDamageFactor = 0.04f;
constexpr float k_MaxDamageFactor = 2.0f;

/// One blow landing
struct Blow
{
	float attackerSize {1.0f};
	float defenderSize {1.0f};
	/// The strength that the body shows, from -1 (weak) to 1 (strong): see creature_morph::StrengthLook
	float attackerStrength {0.0f};
	float defenderStrength {0.0f};
	/// How fast the blow played, by its charge
	float speed {1.0f};
	bool special {false};
	/// Where it landed, as a share of the defender's height
	float heightShare {0.5f};
	bool blocked {false};
};
/// How hard a blow lands: the attacker's strength and size against the defender's, times its speed, kept from 0.04
/// to 2, and two times that for a special move. Each strength adds 3 before the division.
[[nodiscard]] float DamageFactor(const Blow& blow);

enum class RecoilDirection : uint8_t
{
	Plain,
	Right,
	Left,
	Top,
	Bottom,
};
struct Hit
{
	Band band;
	float damage;
	/// The reeling animation played by a body that isn't blocking, and its plain version for a species without the
	/// directed one
	size_t recoil;
	size_t plainRecoil;
};
[[nodiscard]] Hit ResolveBlow(const Blow& blow, RecoilDirection direction);
/// Which way a blow throws the body, by the swing of the attacker's striking bone as the blow lands, in the attacker's
/// mesh space (ahead is -z). A swing that goes more ahead than across and up or down throws the body straight back. A
/// swing that goes more across than up or down reels it: to -x gives the right reel, to +x the left reel. Else a swing
/// down gives the top reel and a swing up the bottom reel.
[[nodiscard]] RecoilDirection RecoilDirectionOf(const glm::vec3& swing);
/// Which step an animation is, if it is one
[[nodiscard]] std::optional<Step> StepOf(size_t animation);
/// The kind of wound a blow leaves: half the time the first kind, else by the blow's own wound type. Type 0 gives kind
/// 1, type 1 one of kinds 3, 4 and 5, and type 2 kind 2. Any other type gives the first kind.
[[nodiscard]] uint8_t WoundKind(int32_t blowWoundType, const Random& random);
/// The wound type of each of the twelve blows, in the order of the blow animations, as the species' file gives them
using BlowWoundTypes = std::array<int32_t, animations::k_AttackCount>;
/// The wound type a blow leaves, from its species' wound types; -1 for an animation that isn't a blow
[[nodiscard]] int32_t BlowWoundType(size_t animation, const BlowWoundTypes& types);
/// Wounds of these kinds also bleed
[[nodiscard]] bool Bleeds(uint8_t woundKind);

// Playing the fight

/// The fight animations play at 0.9 of this speed for steps and at 0.6 of it for all other animations. The speed of
/// an action does not change how fast its animation plays.
constexpr float k_FightSpeed = 1.1f;
constexpr float k_StepSpeedShare = 0.9f;
constexpr float k_OtherSpeedShare = 0.6f;
[[nodiscard]] float PlaybackSpeed(size_t animation);
/// The whole milliseconds that a fight animation moves on in one game turn: the turn's milliseconds at the speed, with
/// the fraction removed
[[nodiscard]] int32_t TurnAdvance(float speed, int32_t turnMs);
/// How far an action's animation moves the creature across the land in one game turn. The root's travel in the
/// animation (x and the z of the mesh, ahead being -z) moves by the share of the animation that the turn plays, at
/// the creature's scale, turned to the heading. Each step rounds to a float. A move does not stop at the end of the
/// animation.
[[nodiscard]] glm::vec2 TurnRootMove(glm::vec2 travel, float speed, int32_t turnMs, float scale, int32_t durationMs,
                                     float heading);

enum class State : uint8_t
{
	/// Not fighting
	Idle,
	Start,
	Stance,
	/// A blow, a step or reeling from a blow
	Action,
	Finish,
	BlockStart,
	Block,
	BlockRecoil,
	BlockEnd,
	Faint,
	GetUp,
	CastStart,
	Cast,
	CastEnd,
	/// Lying where it fainted
	Lying,
};
[[nodiscard]] std::string_view Name(State state);
/// The animation a state plays, other than an action's own
[[nodiscard]] size_t AnimationOf(State state);
/// Whether a state's animation plays round and round until something else happens, or holds its last frame
[[nodiscard]] bool Loops(State state);
/// What comes after a state's animation has played through
[[nodiscard]] State AfterAnimation(State state, bool hasOpponent);
/// The next state of a fighter whose fight was called off, if it moves on now: in its stance it finishes, blocking it
/// ends the block, casting it ends the cast; starting, starting a block, reeling in one or starting a cast (which is then
/// never cast) end the same way once their animation is done, and a blow or step finishes once done. None: it carries on.
[[nodiscard]] std::optional<State> StopTransition(State state, bool animationDone);
/// The casting pose is held only until a moment of game time has passed in it (one update), then the cast ends
constexpr float k_CastHoldMs = 2.0f;
/// Whether a state is done: its animation has played through (by the animation's own time), or, for the casting pose,
/// more than a moment of game time has passed in it
[[nodiscard]] bool StateDone(State state, float animationMs, float durationMs, float stateMs);
/// Whether an action, or a reel in a block, ends in this turn: its animation would reach its end when it moves on by the
/// turn's advance. One that ends does not move on: it makes no root move and no blow test in the turn.
[[nodiscard]] bool ActionEnds(float animationMs, int32_t advanceMs, float durationMs);
/// Whether a state tests its own end at the start of a turn, before its animation moves on: the start, the finish, the
/// start and the end of a block, and the start, the hold and the end of a cast. When such a state ends, the next state
/// makes its turn at once: its animation moves on in the same turn.
[[nodiscard]] bool EndsByOwnTest(State state);
/// Whether a fighter that is told to hurry starts to hurry in this state: in the start, the stance, an action and the
/// finish. A block, a cast, a faint and a fighter that gets up or lies keep their pace.
[[nodiscard]] bool Hurries(State state);
/// How far the animation of a state moves on in one game turn. The start moves on by the span of the turn (see
/// TestSpanMs). Every other state moves on by the turn's advance at its speed.
[[nodiscard]] int32_t StateAdvanceMs(State state, float speed, int32_t turnMs, int32_t spanMs);
/// The time that a state adds to the time of its animation when it tests its end. The start and the finish add the span
/// of the turn. The others add the advance of their animation in the turn.
[[nodiscard]] int32_t EndTestMs(State state, float speed, int32_t turnMs, int32_t spanMs);
/// Whether a state that tests its own end ends in this turn. The casting pose ends when its time, with the time of this
/// turn, is more than a moment. Each other state ends when the time of its animation and its test time reach the
/// duration, in whole milliseconds.
[[nodiscard]] bool OwnTestEnds(State state, float animationMs, int32_t testMs, float durationMs, float stateMs, int32_t turnMs);
/// Whether the creature is blocking: while blocking, once half way into starting to block, and until half way out of
/// it again. Both halves are half of the duration of the start of the block, cut down to a whole millisecond.
[[nodiscard]] bool IsBlocking(State state, float timeMs, float startBlockDurationMs);
/// Whether a creature in a state turns at once to face its opponent on each game turn. It does this in its start after
/// its first turn on the spot, in its stance, in its block and in its actions that are not blows. In all other states
/// it keeps its heading.
[[nodiscard]] bool FacesOpponentEachTurn(State state, size_t animation, bool turning);

/// Who chooses the creature's moves
enum class Control : uint8_t
{
	/// Nobody: it only makes the moves a script queues for it
	None,
	Player,
	Computer,
};
/// The computer leaves a player's creature alone for 3 seconds as a fight starts. After each move that the player gives,
/// and each time the creature looks at a queued move in range in its stance or its block, the wait is 15 seconds again.
constexpr float k_ComputerWaitsAtStartMs = 3000.0f;
constexpr float k_ComputerWaitsMs = 15000.0f;

/// A creature's side of a fight
struct Fighter
{
	State state {State::Idle};
	/// The animation playing, how far through it is and the speed of the action
	size_t animation {0};
	float timeMs {0.0f};
	/// The game time since the state began, whatever the animation's speed
	float stateMs {0.0f};
	float speed {1.0f};
	bool mirrored {false};
	/// In its start, it turns on the spot to face its opponent before its start animation plays
	bool turning {false};
	/// The last action that it started: a blow, a step, a reel, the reel in a block, a block or a cast. It stays after
	/// the action ends.
	size_t lastAction {0};
	/// A blow that is the special move
	bool special {false};
	/// The spell being cast
	std::optional<uint32_t> spell;
	/// Its fight was called off: it finishes the move under way, then finishes and stands
	bool stopping {false};
	/// It was told to hurry: the span of each turn is two times as long until the fight ends (see TestSpanMs)
	bool hurried {false};
	MoveQueue queue;
	float health {1.0f};
	float stamina {1.0f};
	Control control {Control::Computer};
	float computerWaitMs {k_ComputerWaitsAtStartMs};
	/// The lean that the computer chooses its moves by. It does not change during the fight.
	float tendency {0.0f};
};
/// Plays a state with its animation. An action keeps the speed that it asks for plus the base (ActionSpeed). The other
/// states keep the speed of the last action.
void Enter(Fighter& fighter, State state, std::optional<size_t> animation = std::nullopt, float askedSpeed = 0.0f);
/// The player (or a script) adds a move: a creature the computer was fighting with is given back to the player, and
/// the computer waits 15 seconds
bool PlayerMove(Fighter& fighter, const Move& move, bool replace);
/// One turn of the wait before the computer takes over a player's creature. The wait goes down by the creature's own
/// milliseconds in its stance, its moves, its block and its reels in the block. It ends only in the stance or the block,
/// when it is below 0. Returns true when the computer takes over in this turn.
bool CountComputerWait(Fighter& fighter, int32_t turnMs);
/// As PlayerMove, with the sparkles that mark the queued moves on the computer of the player: a move in place of the
/// queue keeps only the newest sparkle
bool PlayerMove(Fighter& fighter, marks::MarkList& marks, const Move& move, bool replace);

/// What to do with the move at the front of the queue
struct Order
{
	enum class Kind : uint8_t
	{
		EndBlock,
		Animation,
		Cast,
		Block,
		/// A blow at a band, or the special move
		Blow,
		Special,
	};
	Kind kind {Kind::Blow};
	Band band {Band::Mid};
	uint32_t value {0};
	float speed {1.0f};
};
/// The move at the front of the queue taken off it, if one can be made now: only in range of the opponent, in the
/// stance or blocking (when anything ends the block), and a blow only once its charge is known. In range, in the stance
/// or the block, a queued move makes the wait for the computer 15 seconds again, also when the move stays in the queue.
[[nodiscard]] std::optional<Order> TakeOrder(Fighter& fighter, bool inRange);
/// As TakeOrder, with the sparkles that mark the queued moves: the sparkle of each move taken off the queue goes
[[nodiscard]] std::optional<Order> TakeOrder(Fighter& fighter, marks::MarkList& marks, bool inRange);

// The computer's choices

/// What the opponent is doing, as the computer sees it
enum class Opponent : uint8_t
{
	Stance,
	EndingCast,
	BlockRecoil,
	Attacking,
	SteppingForward,
	OtherAction,
	Blocking,
	Other,
};
[[nodiscard]] Opponent OpponentOf(State state, size_t animation);
/// How aggressive the computer is, 0 to 2, by the tendency. The game meant 1 for the middle, but only ever gives 0 below
/// 0.33 and 2 from it, which is kept.
[[nodiscard]] uint32_t TierOf(float tendency);
struct Choice
{
	enum class Kind : uint8_t
	{
		None,
		Blow,
		Block,
		Step,
	};
	Kind kind {Kind::None};
	Band band {Band::Mid};
	Step step {Step::Back};
};
/// The computer's move this game turn, given its tier and what the opponent is doing
[[nodiscard]] Choice ChooseMove(uint32_t tier, Opponent opponent, const Random& random, const FightRules& rules = {});
/// While blocking, the computer stops one turn in eight
[[nodiscard]] bool ComputerEndsBlock(const Random& random);

// Choosing the blow

/// One of the creature's blows as it lands: where it lands and how high, and the swing of its striking bone, all in the
/// creature's mesh space. The size of the creature at the time of each use scales the height. A blow that the creature has but
/// does not measure lands at the origin of the mesh, with no swing. The height is the height of the point. A load gives
/// it again from the point, because a save from an older version keeps it in the scale of the world.
struct Reach
{
	size_t animation;
	glm::vec3 point {0.0f};
	float height;
	glm::vec3 swing {0.0f};
};

// How blows are measured and how they land

/// A blow is measured only when it lands at least this late in its animation. Its swing is how far the striking bone
/// moves over that time before it lands, times 20: its speed in units a second.
constexpr float k_LeastLandMs = 50.0f;
constexpr float k_SwingPerSecond = 20.0f;
/// Where a blow lands and how it swings, in the attacker's mesh space with ahead being -z
struct BlowShape
{
	/// The striking bone as the blow lands, carried ahead as far as the root travels until then and taken to the
	/// middle, neither to the left nor to the right
	glm::vec3 point;
	glm::vec3 swing;
};
/// The shape of a blow from its striking bone as it lands and the land time before that. rootTravel is how far the
/// whole animation carries the root along z.
[[nodiscard]] BlowShape ShapeOfBlow(const glm::vec3& boneAtLand, const glm::vec3& boneBefore, float landMs, float durationMs,
                                    float rootTravel);
/// How high a blow lands as a share of the victim's height: how high the blow reaches over the attacker's feet over
/// how high the victim's head is over the land under it
[[nodiscard]] float HeightShareOf(float blowHeight, float headHeight);
/// Each game turn a blow is tested at thirty times through a span of the animation from where it was at the turn
/// before. The span is the turn's time scaled down for a bigger creature, (1.6 - 0.425 size) of it, in whole
/// milliseconds. When a script set real time, the span is the turn's time.
constexpr int32_t k_BlowTests = 30;
[[nodiscard]] int32_t TestSpanMs(float turnMs, float size, bool realTime);
/// Only the tests within 0.6 of that span of the blow's land time, either way, count, in whole milliseconds
[[nodiscard]] int32_t TestWindowMs(int32_t spanMs);
/// The animation times a blow is tested at in a turn, from the time at the turn before, that fall within the window
[[nodiscard]] std::vector<int32_t> BlowTestTimes(int32_t fromMs, int32_t spanMs, int32_t landMs);
/// At each test, five lines go from the attacker's groin. The first goes to the striking bone moved along its swing
/// since the last test by the blow's reach, the others to points that far to either side of the bone and above and
/// below it, across the swing. A swing of no length moves none of them.
[[nodiscard]] std::array<glm::vec3, 5> BlowTestPoints(const glm::vec3& bone, const glm::vec3& boneBefore, float reach);
/// The blow's reach about the bone: a fifth of the attacker's height, twice that for the special move
[[nodiscard]] float BlowTestReach(float attackerSize, bool special);
/// At each test a faint white puff marks the striking bone, still, twice the attacker's size across, four times for the
/// special move. It lives as dust does.
constexpr uint32_t k_SwingPuffColour = 0x30FFFFFFu;
[[nodiscard]] float SwingPuffSize(float attackerSize, bool special);
/// Where the blow meets the victim's body, its vector is the striking bone's movement since the last test, times 150
constexpr float k_BlowVectorScale = 150.0f;
/// Where a blow lands, 40 drops of blood fly unless the victim blocks, then 8 puffs of dust whether it blocks or not.
/// Each one flies along the blow's vector, plus a spread along each axis of -25 to 25 of a step. The blood's step is a
/// hundredth of the vector's length; the dust flies at a quarter of the vector, with 0.6 of the blood's step.
constexpr int32_t k_BloodDrops = 40;
constexpr int32_t k_BlowDustPuffs = 8;
constexpr float k_BloodSpreadShare = 0.01f;
constexpr float k_DustVectorShare = 0.25f;
constexpr float k_DustSpreadShare = 0.6f;
/// The blood is one of three colours at random, a tenth of the victim's size across; the dust is pale sand, seven
/// times the attacker's size across
constexpr std::array<uint32_t, 3> k_BloodColours {0xFF960014u, 0xFF781414u, 0xFF502800u};
constexpr float k_BloodSizePerSize = 0.1f;
constexpr uint32_t k_BlowDustColour = 0x30F0C070u;
constexpr float k_BlowDustSizePerSize = 7.0f;
/// Each game turn a drip of blood moves this far down, then back onto the skin
constexpr float k_DripFallPerTurn = 0.012f;
/// The spread step of the blood from the blow's vector
[[nodiscard]] float BloodSpreadStep(const glm::vec3& blowVector);
/// How one drop or puff flies: the vector plus, along each axis, a draw of 0 to 50 less 25, times the step
[[nodiscard]] glm::vec3 SprayVelocity(const glm::vec3& vector, float step, const glm::ivec3& draws);
/// The blow to strike, or the step to take first
struct AttackChoice
{
	std::optional<size_t> animation;
	std::optional<Step> step;
};
/// Steps are tried this many each way
constexpr int k_MaxSteps = 10;
/// A blow lands well when it reaches into the opponent by less than 7.5 units of the attacker's size
constexpr float k_DepthPerSize = 7.5f;
/// A blow as the creature thinks of it before it chooses: how high it lands in the world, and how far the opponent's
/// body is ahead of where it lands. None when no line from the blow meets the body.
struct BlowDepth
{
	size_t animation;
	float height;
	std::optional<float> depth;
};
/// Before a creature chooses a blow, it finds how far the blow reaches into the opponent. Lines go from the point
/// where the blow lands, towards the opponent, in a row across. The row has eleven lines, from 2.25 opponent sizes to
/// one side (15 x 0.15) to as far to the other side, each 0.1 of that width from the last.
constexpr int k_DepthLines = 11;
constexpr float k_DepthWidthPerSize = 15.0f;
constexpr double k_DepthWidthShare = 0.15;
constexpr float k_DepthSpacingShare = 0.1f;
/// The depth before a line meets the body: the most a blow can be from the body
constexpr float k_NoDepth = 1000.0f;
/// How far ahead of the point the body starts, along the direction to the opponent (a unit vector), as the nearest of
/// the lines that meet the bones of the body. A negative value is a point inside the body. None when no line meets it.
[[nodiscard]] std::optional<float> DepthToBody(std::span<const physics::Ellipsoid> bones, const glm::vec3& point,
                                               const glm::vec3& towards, float opponentSize);
/// Whether a point where a blow line meets a bone lies ahead of the start of the line and nearer than its end
[[nodiscard]] bool WithinBlowLine(const glm::vec3& point, const glm::vec3& origin, const glm::vec3& direction);
/// How far one step forward and one step back carry the creature
struct StepLengths
{
	float forward;
	float back;
};
/// The lowest and the highest that a blow can land to be in a band, as heights over the land
[[nodiscard]] std::pair<float, float> BandLimits(Band band, float headHeight);
/// The blow to strike, or the step to take first. The special blow and blows higher than the opponent's head are not
/// used. A blow lands after a number of steps when the opponent's body starts behind where it lands, but by less than
/// 7.5 units of the attacker's size. The creature tries the steps from ten back to ten forward. For each, it tries the
/// blows in turn:
/// - a blow in the band asked for scores its number of steps, any other blow 999,
/// - a lower score wins and takes its number of steps,
/// - on the same score, the blow that goes in less wins but keeps the number of steps that it found first.
/// If the best needs steps, the creature steps once instead. When no blow lands, the creature does nothing.
[[nodiscard]] AttackChoice ChooseAttack(std::span<const BlowDepth> blows, Band band, float headHeight, StepLengths steps,
                                        float attackerSize);

// The fight's end

/// The winner of a knock out shows off, unless evil, when it has a poo on the loser
[[nodiscard]] bool WinnerPoos(float alignment);
/// Whether the living around the winner see a fight won: only when a blow knocked the loser out and the winner has a
/// player. A loser that a miracle or a loss of life knocked out gives no such sight.
[[nodiscard]] bool FightWonIsSeen(bool byBlow, bool winnerHasPlayer);
/// Whether a creature in a duel wins it because its opponent has no life left (life at zero or less). A creature that
/// a script controls does not win this way, and it continues its duel.
[[nodiscard]] bool WinsByOpponentsLife(float opponentLife, bool scriptControlled);
/// Whether the life of a creature pays for its fight when its fight stops. Its life pays only when its body is in a
/// state of the fight: it starts, stands in its stance, makes a move, blocks or casts. It does not pay when it finishes,
/// recoils in its block, faints or gets up, or when it does not fight.
[[nodiscard]] bool LifePaysAtStop(State state);
/// The priority of the winner's plan after a knock out, before the planner's scale
constexpr float k_WinPlanPriority = 1.0f;
/// Whether the winner's plan after a knock out is forced. It is not forced when a blow knocked the loser out, and it is
/// forced when a miracle or a loss of life knocked the loser out. Both are orders.
[[nodiscard]] bool WinPlanForced(bool byBlow);
/// After a fight that ended otherwise, the creature with more life is happy and the other sad. When the two have the
/// same life, both are sad.
[[nodiscard]] size_t Response(float life, float otherLife);
/// After a fight that ended otherwise, the creature that has no more life than the other is made to fear the other
[[nodiscard]] bool FearsAfterFight(float life, float otherLife);
/// Before a fight, each creature plays the taunt or the rude gesture, by a random choice
[[nodiscard]] size_t FaceOffAnimation(bool rude);
/// The steps of the face-off, in the game turns of the creature that starts the fight:
/// 1. On the first turn, it asks the other creature.
/// 2. On the second turn, it tells the other creature not to think for itself.
/// 3. On the third turn, it tells the other creature to stop and turn to face it.
/// 4. From the fourth turn, it turns to face the other creature.
constexpr uint32_t k_FaceOffRequestTurn = 1;
constexpr uint32_t k_FaceOffStillTurn = 2;
constexpr uint32_t k_FaceOffOrderTurn = 3;
constexpr uint32_t k_FaceOffOwnTurn = 4;
/// The steps of the turn to face in the arena, in the game turns of the creature that started the fight after the turn
/// on which the other creature is ready. On the first turn, it tells the other creature to turn to face it. From the
/// second turn, it turns to face the other creature.
constexpr uint32_t k_SquareOrderTurn = 1;
constexpr uint32_t k_SquareOwnTurn = 2;
/// The plan of the creature that started the fight ends this many game turns after its response with no fear: one turn
/// lets the other creature think again, and on the next turn the plan is done
constexpr uint32_t k_PlanEndTurnsAfterResponse = 2;
/// Each creature holds its turn to face the other for this long
constexpr float k_FaceOffHoldSeconds = 0.1f;
/// The creature that starts the fight points at the arena for this many game turns
constexpr uint32_t k_PointAtArenaTurns = 20;

/// The names of the values, as the fight transcript writes them. They do not change between versions of the transcript.
[[nodiscard]] std::string_view Name(Band band);
[[nodiscard]] std::string_view Name(Step step);
[[nodiscard]] std::string_view Name(Move::Kind kind);
[[nodiscard]] std::string_view Name(FightAction action);
[[nodiscard]] std::string_view Name(Control control);
[[nodiscard]] std::string_view Name(Order::Kind kind);
[[nodiscard]] std::string_view Name(Opponent opponent);
[[nodiscard]] std::string_view Name(Choice::Kind kind);
[[nodiscard]] std::string_view Name(RecoilDirection direction);

/// The event of the help record that the move at the front of the queue gives, each time the player's creature looks at
/// it from its stance with its opponent in range: a block, an attack (a blow, also while it waits to be let go, or the
/// special move), a miracle, or a step or another animation
[[nodiscard]] uint32_t HelpEventOf(Move::Kind kind);
/// The player's creature counts its moves in the help record only from its stance, with a move in its queue and its
/// opponent in range. A creature that blocks ends its block with the next move, and that counts nothing.
[[nodiscard]] bool CountsHelpEvent(State state, bool inRange, bool queued);

/// The fight music of the player's creature is heard from this distance to the middle of its arena, in metres
constexpr float k_FightMusicDistance = 100.0f;
/// Whether the fight music of the player's creature plays. It plays while the hand directs the fight, as
/// DirectsFightForMusic gives it. It also plays while the camera is less than the music distance from the middle of an
/// arena where a fight of the creature is on.
[[nodiscard]] bool FightMusicHeard(bool directsFight, std::span<const glm::vec3> arenasOfItsFights, const glm::vec3& camera);
/// The hit that a blow that lands gives its victim from the attacker, which changes how nice the victim finds it: half
/// of the hit share of a blow
constexpr float k_BlowHitShare = 0.05f;
constexpr float k_BlowHitEffect = 0.5f * k_BlowHitShare;
/// The fight health of a creature in a duel after it loses damage to its life: the same amount less, never below none
[[nodiscard]] float HealthAfterLifeLost(float health, float damage);
/// The fight health of the victim after a blow that lands: the damage of the blow less, with no lower limit. A knock out
/// can thus leave the fight health below 0.
[[nodiscard]] float HealthAfterBlow(float health, float damage);

/// How a creature stops what it does
enum class StopEnd : uint8_t
{
	/// It gives up its action as a failure: an order, a forced plan, a new plan or the hand
	Failure,
	/// It completes its action
	Success,
	/// Something else stops what it does, as an order to it does. It does not give up its action itself.
	Stopped,
};
/// The two creatures of a fight as one of them stops what it does
struct StopLinks
{
	/// Whether the creature that stops is in its duel against the partner
	bool stopperDuels {false};
	/// Whether the partner is in its duel against the creature that stops
	bool partnerDuels {false};
	/// Whether the mind of each creature has the other creature as its partner. The creature that asks for the fight and
	/// the creature that agrees both get the partner.
	bool stopperHasPartner {true};
	bool partnerHasPartner {true};
};
/// How many times each creature gets the strength gain of the fight action as one of them stops what it does
struct StrengthGains
{
	uint32_t stopper {0};
	uint32_t partner {0};
};
/// The strength gains of a stop. The rules occur in this sequence, and each rule can start the rules again:
/// 1. A creature in its duel that gives up its action as a failure gets the gain.
/// 2. A creature in its duel that stops gives the gain to its partner. The partner then leaves its duel and gives up
///    its action.
/// 3. A mind that has a partner forgets the partner as it stops, and makes the partner give up its action.
/// So a creature can get the gain two times.
[[nodiscard]] StrengthGains StrengthGainsAtStop(StopEnd end, StopLinks links);
/// The results of a stop: the strength gains, and how many times each creature leaves its duel. Each time that a
/// creature leaves its duel, its life pays for the fight again if its body is in a state of the fight. The body does not
/// change its state during the stop.
struct StopCounts
{
	StrengthGains gains {};
	uint32_t stopperLeaves {0};
	uint32_t partnerLeaves {0};
};
/// The strength gains of a stop and how many times each creature leaves its duel, by the rules of StrengthGainsAtStop
[[nodiscard]] StopCounts CountsAtStop(StopEnd end, StopLinks links);
/// One call of a stop chain, on one of the two creatures of a fight
enum class StopCall : uint8_t
{
	/// The creature gives up its action as a failure, and its body ends its fight
	Fail,
	/// The creature gives up its action as a failure, but its own body keeps what it does at the start. Each call that
	/// this call starts again ends the body of its creature.
	FailKeepingBody,
	/// Only the body of the creature ends its fight. Its partner does not change.
	EndBody,
};
/// A call of a stop chain and the creature that it is on: 0 is the creature that stops, 1 is its partner
struct StopStep
{
	size_t creature {0};
	StopCall call {StopCall::Fail};
};
/// The two creatures of a fight at a stop: 0 is the creature that stops, 1 is its partner
struct StopSides
{
	/// Whether each creature is in its duel against the other
	std::array<bool, 2> duels {};
	/// Whether the mind of each creature has the other creature as its partner
	std::array<bool, 2> partners {};
};
/// What the calls of a stop chain do to the two creatures
struct StopChainResult
{
	/// How many times each creature gets the strength gain of the fight action
	std::array<uint32_t, 2> gains {};
	/// How many times the body of each creature ends its fight. Each time, the life of the creature pays for the fight
	/// again if its body is in a state of the fight. The body does not change its state during the chain.
	std::array<uint32_t, 2> bodyEnds {};
	/// Whether each creature stopped what it did at least one time. A stop ends the lead of the creature that started
	/// the fight.
	std::array<bool, 2> stopped {};
	/// The two creatures after the chain
	StopSides after {};
};
/// The calls of a stop chain, one after the other, by the rules of StrengthGainsAtStop
[[nodiscard]] StopChainResult RunStopChain(StopSides sides, std::span<const StopStep> steps);
/// How a call-off starts. Usually the creature gives up its action. A walk back into the area of the creature first
/// ends the fight of its body, and then gives up the action with no more change to the body.
enum class CallOffStart : uint8_t
{
	Failure,
	BodyFirst,
};
/// The calls on the creature that stops, for each start of a call-off
[[nodiscard]] std::span<const StopStep> StepsOf(CallOffStart start);
/// The calls of a knock out: the winner gives up its action for the plan that the win forces on it, then the loser
/// faints and gives up its action for its faint
[[nodiscard]] std::span<const StopStep> KnockOutSteps();
/// The life of a creature after its life pays for the fight a number of times, one payment after the other. The life of
/// a protected creature (a creature that a script holds in a cutscene, or an indestructible creature) does not change at
/// a payment that would bring it to 0.01 or less.
[[nodiscard]] float LifeAfterPayments(float life, float fightHealth, uint32_t payments, bool protectedLife = false);
/// What the creature that stays in a fight does on its next turn, after the game removed its opponent. The removal itself
/// stops no creature.
enum class OpponentRemoved : uint8_t
{
	/// Its plan or the steps of its agenda use the removed creature. It gives up its action as a failure. The stop then
	/// reaches the removed creature through the partner in its mind, and the arena of the removed creature goes.
	GiveUp,
	/// It forgets its partner and continues with what it does
	Forget,
	/// It forgets its partner and continues with what it does. Its mind stood still for the partner. The mind does not
	/// stand still after this, so the creature chooses its own plans again.
	ForgetAndFreeMind,
};
/// What the creature that stays does after the game removed its opponent: it gives up when its plan or its steps use the
/// removed creature, else it forgets the partner. A mind that the first creature made stand still, before the order to
/// obey, does not stand still after this.
[[nodiscard]] OpponentRemoved WhenOpponentRemoved(bool usesOpponent, bool mindStandsStill);
/// The two creatures of a fight as the creature that stays stops, after the game removed its opponent. The removed
/// creature keeps what it was in the fight when it went.
[[nodiscard]] StopSides SidesAfterRemoval(bool stopperDuels, bool stopperHasPartner, bool removedDuels, bool removedHasPartner);
} // namespace openblack::creature_fight
