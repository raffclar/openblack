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

#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "Camera/FightView.h"
#include "Commands/PlayerCommands.h"
#include "Common/GameRandom.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/PosedModel.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/SavedStateInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack
{
class FightCameraModel;
} // namespace openblack

namespace openblack::ecs::systems
{

class CreatureFightSystem;

/// The saved state of the switches that the scripts of Creature Isle set for their fights
class IsleFightSwitchState final: public SavedStateInterface
{
public:
	explicit IsleFightSwitchState(CreatureFightSystem& fights)
	    : _fights(&fights)
	{
	}
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	CreatureFightSystem* _fights;
};

class CreatureFightSystem final: public CreatureFightSystemInterface
{
	friend class IsleFightSwitchState;

public:
	explicit CreatureFightSystem(creature_fight::HitCount hitCount = creature_fight::HitCount::Blows,
	                             const creature_fight::FightRules& rules = {}, fight_view::EditionRules viewRules = {})
	    : _viewRules(viewRules)
	    , _hitCount(hitCount)
	    , _rules(rules)
	{
	}

	void ProcessTurn() override;
	void FightTurn(entt::entity creature) override;
	void BloodTurn(entt::entity creature) override;
	void MovesTurn(entt::entity creature) override;
	void StaminaTurn(entt::entity entity) override;
	void Reset() override;
	void PrepareLand() override;
	void Update(std::chrono::duration<float, std::milli> gameTime) override;
	void NoteLook() override;

	StartResult StartFight(entt::entity creature, entt::entity opponent) override;
	StartResult StartForcedFight(entt::entity creature, entt::entity opponent) override;
	StartResult StartPlannedFight(entt::entity creature, entt::entity opponent, bool agreed) override;
	void Withdraw(entt::entity creature) override;
	void NoticeRemovedOpponent(entt::entity creature) override;
	void AbortFight(entt::entity creature) override;
	void CallOff(entt::entity creature) override;
	void CallOffForWalkBack(entt::entity creature) override;
	void CallOffForPlan(entt::entity creature) override;
	void HandTookHold(entt::entity creature) override;
	void HandLetGo(entt::entity creature) override;
	void EndBodyFightAgain(entt::entity creature) override;
	[[nodiscard]] bool IsSettingUpFight(entt::entity creature) const override;
	[[nodiscard]] bool LeadsFight(entt::entity creature) const override;
	[[nodiscard]] bool IsFighting(entt::entity creature) const override;
	[[nodiscard]] bool IsDuelling(entt::entity creature) const override;
	void TakeForScript(entt::entity creature) override;
	void GetUpForPlan(entt::entity creature) override;
	[[nodiscard]] std::optional<entt::entity> OpponentOf(entt::entity creature) const override;

	bool QueueMove(entt::entity creature, const creature_fight::Move& move, bool replace) override;
	void ReleaseCharge(entt::entity creature, float heldMs) override;
	void SetAutoFighting(entt::entity creature, bool autoFight) override;
	[[nodiscard]] bool IsAutoFighting(entt::entity creature) const override;
	[[nodiscard]] creature_fight::FightAction CurrentFightAction(entt::entity creature) const override;
	[[nodiscard]] uint32_t QueuedBlows(entt::entity creature) const override;
	[[nodiscard]] uint32_t ScriptQueuedHits(entt::entity creature) const override;
	[[nodiscard]] bool BusyInFight(entt::entity creature) const override;
	[[nodiscard]] float GetFightHealth(entt::entity creature) const override;
	[[nodiscard]] float ForwardExtent(entt::entity creature) const override;
	void SetFightHealth(entt::entity creature, float health) override;
	[[nodiscard]] std::optional<FoundArena> FindOrMakeArena(const glm::vec3& point, entt::entity creature, entt::entity other,
	                                                        float within) override;

	[[nodiscard]] std::optional<entt::entity> PlayersFighter() const override;
	[[nodiscard]] bool DirectsFight() const override;
	void FlewTo(const glm::vec3& place) override;
	bool Press(const glm::vec3& rayOrigin, const glm::vec3& rayDirection, creature_fight::Button button, uint32_t milliseconds,
	           uint32_t turn) override;
	void Release(uint32_t milliseconds, uint32_t turn) override;
	void DoGroundPress(PlayerNames player, entt::entity creature, const glm::vec3& point, bool replace) override;
	void DoMove(PlayerNames player, entt::entity target, const creature_fight::Move& move, bool replace) override;
	void DoCharge(PlayerNames player, float heldMs) override;
	[[nodiscard]] bool IsPressed() const override { return _pressed.has_value(); }
	[[nodiscard]] bool HoldsBodyPress() const override { return _bodyPressHeld; }
	[[nodiscard]] std::optional<creature_fight::Tip> HandTip(std::optional<entt::entity> under) const override;
	void DoFightCheat(PlayerNames player) override;
	bool GestureSpecialMove() override;
	bool GestureSpell(MagicType type) override;
	void DrawMarks(float realMs, const glm::vec3& eye) override;
	std::optional<glm::vec3> TakeHandSparkle() override { return std::exchange(_handSparkle, std::nullopt); }

	[[nodiscard]] bool IsBlocking(entt::entity creature) const override;
	void Recoil(entt::entity creature) override;
	void KnockOut(entt::entity creature) override;
	void ForceFaint(entt::entity creature) override;
	void FaintForScript(entt::entity creature) override;
	void KillPermanently(entt::entity creature) override;
	void Resurrect(entt::entity creature) override;
	[[nodiscard]] bool IsKnockedOut(entt::entity creature) const override;

	[[nodiscard]] std::optional<creature_fight_hud::Values> GetPanel() const override;

	void SetCameraWatches(bool enabled) override { _cameraWatches = enabled; }
	[[nodiscard]] bool GetCameraWatches() const override { return _cameraWatches; }
	[[nodiscard]] bool IsCameraOnFight() const final { return _view.has_value(); }
	void ComeOutOfTemple(bool placePicked) final;
	[[nodiscard]] bool IsCameraOnFightInArena() const final;
	void SetFightExit(bool allowed) override { _fightExit = allowed; }
	[[nodiscard]] bool GetFightExit() const override { return _fightExit; }
	void SetFightCameraExit(bool allowed) override
	{
		_fightExit = allowed;
		_exitHeld = !allowed;
	}
	[[nodiscard]] bool IsExitHeld() const override { return _exitHeld; }
	[[nodiscard]] bool ZoomKeysAct() const override { return fight_view::ZoomKeysAct(_view.has_value(), _exitHeld); }
	[[nodiscard]] bool MapPickLeaves() const override
	{
		return fight_view::MapPickLeaves(_viewRules, _view.has_value(), _exitHeld);
	}
	void SetFightLock(int32_t value) override { _fightLock = value; }
	[[nodiscard]] bool FightLocked() const override { return _fightLock != 0; }
	void SetFightQueueOnly(int32_t value) override { _fightQueueOnly = value; }
	[[nodiscard]] SavedStateInterface* GetIsleSwitchState() override { return &_isleSwitchState; }
	[[nodiscard]] bool IsleSwitchesUsed() const override { return _exitHeld || _fightLock != 0 || _fightQueueOnly != 0; }
	void ResetIsleSwitches() override;
	void ClearQueue(entt::entity creature) override;
	[[nodiscard]] bool FightMusicHeard(const glm::vec3& camera) const override;
	void LoseFightHealth(entt::entity creature, float damage) override;

private:
	/// The checks that the start of a fight makes
	struct StartChecks
	{
		/// The other creature is asked. When false, it agreed before and is not asked again.
		bool ask {true};
		/// The first creature must be healthy enough to fight. A script order or a leash order does not make this check.
		bool health {true};
	};
	StartResult Start(entt::entity creature, entt::entity opponent, StartChecks checks);
	/// The turn's parts: the stages before and after the duel, the duel's moves, and the creatures knocked out
	void ProcessStages();
	void StageTurn(entt::entity entity);
	/// A fighter's animation, its move in the duel, its blow and its pose for the turn
	void StepMoves(entt::entity entity);
	/// A fighter's turn in the duel: it faces its opponent, keeps in the arena, moves apart from its opponent and
	/// chooses or makes its next move
	void DuelTurn(entt::entity entity);
	/// The action that moved on in a fighter's turn, and where its animation was before it moved on
	struct ActionStep
	{
		size_t animation;
		int32_t fromMs;
	};
	/// A fighter's animation moves on by one game turn. An action (or a reel in a block) whose animation reaches its end
	/// in the turn ends first: the fighter goes back to its stance (or its block), and a move that the player put in the
	/// queue starts at once. An action first
	/// moves the creature as far as its animation's root moves in the turn. Other states go to their next state when the
	/// animation ends. Returns the action that moved on, if one did.
	std::optional<ActionStep> StepAnimation(entt::entity entity);
	void ProcessKnockedOut();
	void KnockedOutTurn(entt::entity entity);
	/// Makes the move at the front of a fighter's queue, if it can
	void CheckQueue(entt::entity creature);
	/// Whether the fighter is near the edge of the arena and goes back to the middle (see KeepInArena). In Creature Isle,
	/// the script switch that makes the fighters do only their queued moves stops this. A fighter with no opponent does
	/// not go back.
	bool StepsBackIntoArena(entt::entity creature, components::CreatureFighting& fighting) const;
	/// A blow at a band: struck, or a step taken towards where it would land
	/// The spell a fighter casts as its cast's start ends: an attacking one at the opponent, a defending one on itself
	void CastFightSpell(entt::entity creature, MagicType type, entt::entity opponent);
	void AttemptBlow(entt::entity creature, creature_fight::Band band, float speed);
	/// A fighter's blow in its turn: tested along its swing in the turn, then the two bodies move apart when they overlap.
	/// Only a blow that moved on in the fighter's step of the turn is tested.
	void BlowTurn(entt::entity entity, std::optional<ActionStep> step);
	/// A blow tested from where its animation was at the last turn: it marks its swing and, where it meets the
	/// opponent's body, lands there
	void TestBlow(entt::entity creature, int32_t fromMs);
	/// A blow that met the opponent's body at a point, with its vector there
	void LandBlow(entt::entity creature, const glm::vec3& point, const glm::vec3& vector);
	/// The wound a blow leaves where the line along its vector through the point first meets the skin, and the drip of
	/// a wound that bleeds
	void WoundSkin(entt::entity victim, const glm::vec3& point, const glm::vec3& vector, uint8_t kind, uint8_t column);
	/// Each game turn the drips of blood run down the skins
	void ProcessDrips();
	void DripTurn(entt::entity creature);
	/// The sparkle of a held press charges in the creature's turn
	void ChargeMarkTurn(entt::entity creature);
	/// One creature beat the other, by a blow or otherwise: the loser faints, and the winner is made to have a poo on
	/// the loser or to show off
	void Win(entt::entity winner, entt::entity loser, bool byBlow);
	/// The calls of a stop chain on a creature of a fight and its partner. Each creature in its duel gets stronger by the
	/// strength gain of the fight action, one or more times, and the minds forget their partners. The result tells how
	/// many times the body of each creature ends its fight.
	creature_fight::StopChainResult RunStops(entt::entity stopper, std::span<const creature_fight::StopStep> steps);
	/// The life of the creature pays for its fight a number of times
	void PayLifeForFight(entt::entity creature, uint32_t payments, std::string_view why);
	/// The fight is called off by the calls of the start of the stop
	void CallOffWith(entt::entity creature, creature_fight::CallOffStart start, bool endedFightPays = false);
	/// The creature gets the strength gain of the fight action a number of times
	static void GainStrength(entt::entity creature, uint32_t times);
	/// The first creature won by the life of the other creature, which stays in its duel. Its order to respond stops the
	/// other creature, which then responds alone. The plan of the first creature fails.
	void OrderLoserToRespond(entt::entity creature, entt::entity loser);
	/// The opponent of a creature has no life left: the creature wins and leaves the duel. The loser does not faint,
	/// and nobody forces a plan on the winner.
	void WinByOpponentsLife(entt::entity winner, entt::entity loser);
	/// The fight ends for a creature: its life pays for it and it learns from it
	/// The creature's fight is over: won or lost, or called off with neither (when its mind isn't told it fought)
	/// Its life pays for the fight only when paysLife is true.
	void EndFightFor(entt::entity creature, std::optional<bool> won, uint32_t lifePayments = 1);
	/// The fight of the creature stops with no response, as when its partner tells it to stop. In the steps before the
	/// duel it leaves the fight at once. Else it finishes its move and then leaves the fight.
	void StopFight(entt::entity creature, std::optional<bool> won, std::string_view why, uint32_t bodyEnds = 1);
	/// The plan of the creature stopped, and its partner is after its duel: the partner stops with no response, and the
	/// plan of the partner fails
	void StopPartnerAfterDuel(entt::entity partner, entt::entity creature);
	void BeginDuel(entt::entity creature);
	void MeasureBlows(entt::entity creature);
	/// Whether the faint takes off the leash. Only the order of a script keeps it on.
	enum class Leash : uint8_t
	{
		TakeOff,
		Keep,
	};
	/// A faint forces a new plan on a creature in a fight. The creature gives up its action as a failure, its partner
	/// stops, and the creature leaves its fight.
	void StopFightForFaint(entt::entity creature);
	/// Faints and lies out cold, to be taken home later
	void Faint(entt::entity creature, Leash leash = Leash::TakeOff);
	/// A knocked-out creature that is not dead for good gets up where it lies. Returns whether it got up.
	bool GetUp(entt::entity creature);
	/// The faint starts on the body: its side, the faint itself, and the reaction of those near it
	void StartFaint(entt::entity creature);
	/// The camera's fight view: started by looking at an arena with a fight on, it follows the fight and lingers a little
	/// after it, unless the player zooms out of it
	void UpdateView(int32_t gameMilliseconds);
	/// How names the way into the view for the transcript: "look" or "double_click". The camera's place and focus for
	/// the test of distance are the ones given, or else the camera's now.
	void TryStartView(entt::entity first, entt::entity second, const creature_fight::Arena& arena, std::string_view how,
	                  std::optional<std::pair<glm::vec3, glm::vec3>> from = std::nullopt);
	/// Whether the player has dragged the land so far from the arena of the fight that the view ends
	[[nodiscard]] bool DraggedAway(const FightCameraModel& model) const;
	/// Why names the end of the view for the transcript
	void EndView(std::string_view why);
	/// The view ends in three seconds, if it does not end already. Only the fight view of the player's camera counts
	/// these seconds, so a view that waits under the camera of the hand does not start them.
	void EndViewSoon();
	/// Leaves the fight for good, its mind taking over again
	void Leave(entt::entity creature);
	/// Where the line from the player's fighter to its opponent meets the opponent's skin, as gestures need
	[[nodiscard]] std::optional<ecs::posed_model::SkinHit> SeesOpponent(entt::entity creature) const;
	/// A move called by a gesture, queued with its sparkle when the fighter sees its opponent
	bool GestureMove(const creature_fight::Move& move);
	/// A fight command of the player goes to the next turn. With no queue of commands (the tests), the world does it at
	/// once.
	void Send(const player_commands::Action& action);

	/// The transcript of the fights, when the inspector keeps one. A record for each state that a fighter is in at the end
	/// of a frame or a game turn, when it is new.
	void NoteActions();
	void NoteAction(entt::entity entity);
	void NoteStage(entt::entity creature, components::CreatureFighting::Stage from, components::CreatureFighting::Stage to);
	/// The fight of the creature is over, for a reason
	void NoteFightOver(entt::entity creature, std::string_view reason);

	/// For the transcript: why the next fight starts, and who adds the next moves to a queue
	std::string_view _startReason {"request"};
	std::string_view _queueSource {"script"};
	/// For the transcript: the state and the animation that each fighter was last in, and the record that causes the next
	/// change of each fighter
	struct Seen
	{
		creature_fight::State state;
		size_t animation;
	};
	std::unordered_map<entt::entity, Seen> _seen;
	std::unordered_map<entt::entity, uint64_t> _actionCause;

	bool _cameraWatches {true};
	/// The player's creature a press is charging a blow for, and when it was pressed
	struct Pressed
	{
		entt::entity creature;
		uint32_t milliseconds;
		uint32_t turn;
	};
	std::optional<Pressed> _pressed;
	/// The player holds the button of a press on a body that the fight took. This stays true after the fight ends, until
	/// the player lets go of the button.
	bool _bodyPressHeld {false};
	/// The fight the camera watches: the creature that made the arena and the other.
	/// - While the arena holds the fight, the view follows the fighters.
	/// - When the end of the view starts, the view stays for three seconds and then ends. The arena can still hold the
	///   fight at the start of these seconds.
	/// - When the arena does not hold the fight, the camera is the player's own camera until the view ends.
	struct Watched
	{
		entt::entity first;
		entt::entity second;
		bool arenaHeld {true};
		std::optional<int32_t> lingerMilliseconds;
	};
	std::optional<Watched> _view;
	/// How long the camera has looked at an arena from within it, in whole milliseconds of real time
	int32_t _lookMilliseconds {0};
	/// What the look at a fight uses, kept before the camera moves, until the next update of the view
	struct Look
	{
		glm::vec3 eye;
		glm::vec3 looking;
		bool centreShowsLand;
		/// The real time that the camera steps by in this frame: the whole milliseconds of the last draw
		int32_t milliseconds;
	};
	std::optional<Look> _look;
	/// Where the camera is now, as the screen shows it, and the land in the middle of the screen. When the middle of the
	/// screen shows no land, the land it last showed, or the point that the camera looks at before it showed any land.
	[[nodiscard]] std::pair<glm::vec3, glm::vec3> ViewNow();
	/// Whether the line from the view on the screen through the middle of the screen meets the land. The look at a fight
	/// counts only while it does.
	[[nodiscard]] static bool ScreenCentreShowsLand();
	std::optional<glm::vec3> _screenCentre;
	/// The place on the land that a double click sent the world camera to, until the next update of the view, with the
	/// camera's place and the land in the middle of the screen before the flight
	struct Flight
	{
		glm::vec2 place;
		glm::vec3 eye;
		glm::vec3 focus;
	};
	std::optional<Flight> _flightPlace;
	/// Whether the player may leave the fight view with a zoom or a drag. A script can forbid this. A new land keeps
	/// the value.
	bool _fightExit {true};
	/// In Creature Isle, a script that forbids the exit also holds the player in the fight. The base game never sets it.
	/// A new land keeps the value.
	bool _exitHeld {false};
	/// The rules of the fight view of the game that the program plays
	fight_view::EditionRules _viewRules;
	/// The rule by which a script counts the queued hits
	creature_fight::HitCount _hitCount {creature_fight::HitCount::Blows};
	/// The fight rules of the game that the program plays
	creature_fight::FightRules _rules;
	/// The switches of Creature Isle that the scripts set for their fights. The base game never sets them.
	int32_t _fightLock {0};
	int32_t _fightQueueOnly {0};
	IsleFightSwitchState _isleSwitchState {*this};
	/// A press on a body is held: the sparkle added last charges
	bool _markHeld {false};
	/// The point on the opponent's body that the hand goes to, from the last drawing
	std::optional<glm::vec3> _handSparkle;
	/// The sparkles flicker at most 60 times a second
	creature_fight::marks::Pace _marksPace;
	/// The game's random numbers: the fight draws on the synced seed, and the blood and the marks on the local seed
	GameRandomSource _random;
};

} // namespace openblack::ecs::systems
