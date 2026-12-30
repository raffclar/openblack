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

#include <chrono>
#include <functional>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/signal/sigh.hpp>

#include "Common/FramePace.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureActivity.h"
#include "Creature/CreatureBuildHelp.h"
#include "Creature/CreatureCastMoves.h"
#include "Creature/CreatureFriendship.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureMindModel.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureObjectBeliefs.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/CreaturePlannedBuild.h"
#include "Creature/CreaturePlanner.h"
#include "Creature/CreatureSelfFast.h"
#include "Creature/CreatureSpellCasting.h"
#include "Creature/CreatureTurnOrder.h"
#include "Creature/CreatureWatching.h"
#include "Creature/TykeLearning.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCasting.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::systems
{
namespace mind_detail
{
struct ThingWalk;
}

class CreatureMindSystem final: public CreatureMindSystemInterface
{
public:
	/// The edition gives the rule of the help to build a house
	explicit CreatureMindSystem(creature_build_help::Rule buildHelp = {}, creature_planned_build::Rule plannedBuild = {},
	                            creature_tyke::SightingRule sightings = {}, creature_friendship::FriendRule friends = {},
	                            bool foodFeedsCreatures = false, uint32_t handfulExtraFood = 0,
	                            creature_self_fast::Rule selfFast = {},
	                            creature_spell_casting::FightGestureRule fightGestures = {},
	                            creature_mind::StartFireAgenda startFire = creature_mind::StartFireAgenda::None,
	                            bool sleepWalksToClearPlace = true, bool scriptedWalkIgnoresNoRoute = false,
	                            bool heldFoodFailsEatFromPile = false, bool scriptedWalkIgnoresFailedStart = false,
	                            bool heldActSetsFaintMark = false,
	                            std::optional<creature_mind::FightSizeLimits> fightSizeLimits = std::nullopt,
	                            bool strokeMealForced = false, bool castSkipsFighters = false,
	                            creature_turn_order::HoldAndFaintRule holdAndFaint = {}, bool staysToCastOnItself = false,
	                            bool fizzlesBeforeItPays = false, bool stillBodyEndsWalkToFixedThing = true,
	                            bool tellsCreaturesToGoAway = false,
	                            creature_activity::CompassionTowns compassionTowns = creature_activity::CompassionTowns::Each)
	    : _buildHelp(buildHelp)
	    , _plannedBuild(plannedBuild)
	    , _sightings(sightings)
	    , _friends(friends)
	    , _foodFeedsCreatures(foodFeedsCreatures)
	    , _handfulExtraFood(handfulExtraFood)
	    , _selfFast(selfFast)
	    , _fightGestures(fightGestures)
	    , _startFire(startFire)
	    , _sleepWalksToClearPlace(sleepWalksToClearPlace)
	    , _scriptedWalkIgnoresNoRoute(scriptedWalkIgnoresNoRoute)
	    , _heldFoodFailsEatFromPile(heldFoodFailsEatFromPile)
	    , _scriptedWalkIgnoresFailedStart(scriptedWalkIgnoresFailedStart)
	    , _heldActSetsFaintMark(heldActSetsFaintMark)
	    , _fightSizeLimits(fightSizeLimits)
	    , _strokeMealForced(strokeMealForced)
	    , _castSkipsFighters(castSkipsFighters)
	    , _holdAndFaint(holdAndFaint)
	    , _staysToCastOnItself(staysToCastOnItself)
	    , _fizzlesBeforeItPays(fizzlesBeforeItPays)
	    , _stillBodyEndsWalkToFixedThing(stillBodyEndsWalkToFixedThing)
	    , _tellsCreaturesToGoAway(tellsCreaturesToGoAway)
	    , _compassionTowns(compassionTowns)
	{
	}
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	void ProcessTurn() override;
	void PlanTurn() override;
	void LearnTurn() override;
	void BeginTurn() override;
	void MindTurnStart(entt::entity entity) override;
	void MindTurn(entt::entity entity) override;
	void DesiresTurn(entt::entity entity) override;
	void PlanCreatureTurn(entt::entity creature) override;
	void AgendaTurn(entt::entity entity) override;
	void LearnCreatureTurn(entt::entity creature) override;

	void LoadMind(entt::entity creature, std::shared_ptr<const creaturemind::MindFileData> mind) override;
	[[nodiscard]] std::optional<creaturemind::MindFileData> SaveMind(entt::entity creature) const override;
	void RestoreMind(entt::entity creature, std::shared_ptr<const creaturemind::MindFileData> mind,
	                 const std::optional<RestoredPlan>& plan) override;
	void StartMind(entt::entity creature) override;
	void SetUpNewMind(entt::entity creature) override;
	void ShowLightbulb(entt::entity creature, float share) override;
	void DrawNewMind(CreatureType species, game_random::SeedCopy& seed) override;
	void TakeUpPendingFile(entt::entity creature) override;
	void ClearLearning(entt::entity creature) override;
	void SeeSkill(const glm::vec3& point, size_t skill) override;
	void SeeMiracle(const glm::vec3& point, size_t miracle) override;
	void PlayerDid(size_t deed, const glm::vec3& point, std::optional<entt::entity> object,
	               std::optional<PlayerNames> player) override;
	void PlayerCastDeed(size_t deed, const glm::vec3& point, std::optional<entt::entity> object,
	                    std::optional<PlayerNames> player, MagicType magic) override;
	[[nodiscard]] const creature_mind_tables::Tables* GetTables() override;
	[[nodiscard]] bool HasValidPlan(entt::entity creature) override;
	[[nodiscard]] std::optional<creature_tree::Belief> BeliefAbout(entt::entity creature, entt::entity thing) const override;
	[[nodiscard]] std::optional<creature_tree::Belief> ActedOnBeliefAbout(entt::entity creature,
	                                                                      entt::entity thing) const override;
	[[nodiscard]] bool IsCellClearFor(entt::entity creature, int32_t x, int32_t z, bool livingBlocks) const override;
	[[nodiscard]] std::optional<glm::vec2> FindClearAreaFor(entt::entity creature, glm::vec2 point, float width,
	                                                        bool livingBlocks) const override;

	bool PlayAction(entt::entity creature, size_t animation) override;
	bool PlayGesture(entt::entity creature, size_t animation) override;
	bool DrawGesture(entt::entity creature, uint32_t gesture) override;
	void UpdateDrawnGestureChains(const ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameRealTime,
	                              std::chrono::milliseconds frameGameTime, bool landDrawn,
	                              local_draw_walk::Walk& walk) override;
	void PullFace(entt::entity creature, size_t animation) override;
	std::optional<creature_face::Request> ShowFeeling(entt::entity creature, creature_face::Cue cue) override;
	bool SitDown(entt::entity creature) override;
	void StandUp(entt::entity creature) override;
	void ReceiveFeedback(entt::entity creature, float feedback) override;
	void SendReleaseFeedback(entt::entity creature, float feedback) override;
	void HandTookHold(entt::entity creature) override;
	void UpdateAttitudeFromFeedback(entt::entity creature, float feedback) override;
	[[nodiscard]] float GetAverageFeedback() const override { return _averageFeedback; }
	void ClearAverageFeedback() override { _averageFeedback = 0.0f; }
	void ReactToMusic(entt::entity creature, float mood) override;
	void NoteLeashOrder(entt::entity creature) override;
	void ChangeDesireSource(entt::entity creature, uint32_t type, float amount) override;
	void TakeWrittenSources(entt::entity creature) override;
	[[nodiscard]] bool CanForceAction(entt::entity creature, size_t animation, bool mirrored,
	                                  double interruptsAfter) const override;
	bool ForceAction(entt::entity creature, size_t animation, bool mirrored, double interruptsAfter) override;
	bool Sleep(entt::entity creature) override;
	bool Eat(entt::entity creature, std::optional<entt::entity> food) override;
	bool Drink(entt::entity creature) override;
	bool Poo(entt::entity creature) override;
	bool Puke(entt::entity creature) override;
	bool Faint(entt::entity creature) override;
	void Wake(entt::entity creature) override;
	void FoughtFight(entt::entity creature, bool won) override;
	void FightStarted(entt::entity creature, entt::entity opponent, bool planned) override;
	void FightOrdered(entt::entity creature, entt::entity asker) override;
	void ObeyEnded(entt::entity creature, entt::entity asker) override;
	void AbandonAction(entt::entity creature) override;
	void GiveUpAction(entt::entity creature) override;
	void StopAndGiveUpAction(entt::entity creature) override;
	void FailAction(entt::entity creature) override;
	bool ForceDesireOn(entt::entity creature, creature_desires::Desire desire, entt::entity thing) override;
	[[nodiscard]] bool FaintMarkStopsReactions(entt::entity creature) const override;
	void ForceCatch(entt::entity creature, entt::entity object) override;
	bool TakeFromHand(entt::entity creature, entt::entity object, bool leftHand, PlayerNames giver) override;
	[[nodiscard]] bool IsTakingFromHand(entt::entity creature) const override;
	[[nodiscard]] bool TakeStopsFaint(entt::entity creature) override;
	[[nodiscard]] bool IsActing(entt::entity creature) const override;
	[[nodiscard]] bool IsLyingDead(entt::entity creature) override;
	creature_mind::HandsCheck CheckHandsBeforeAction(entt::entity creature) override;
	[[nodiscard]] bool SeemsFriendly(entt::entity creature, entt::entity other) override;
	[[nodiscard]] bool CastSkipsFighters() const override { return _castSkipsFighters; }
	bool ForceActivity(entt::entity creature, const ForcedActivity& forced) override;
	void ReactToFire(entt::entity creature, entt::entity burning) override;
	void ReactToNastyMagic(entt::entity creature, const glm::vec3& point, std::optional<size_t> learn) override;
	void CastOnLeashAfterReaction(entt::entity creature, size_t miracle) override;
	void ReactToNiceMagic(entt::entity creature, const glm::vec3& point, std::optional<size_t> learn) override;
	void StartReacting(entt::entity creature) override;
	void TakeUpReaction(entt::entity creature, entt::entity thing, const creature_reaction::Setup& setup) override;
	[[nodiscard]] bool NoticeCreatureToInspect(entt::entity creature, entt::entity other, uint32_t turn,
	                                           uint32_t waitTurns) override;
	bool TryMiracle(entt::entity creature, MagicType type, entt::entity target) override;
	void KnowMiracle(entt::entity creature, size_t miracle) override;
	void SetKnowsAction(entt::entity creature, CreatureActionLearningType type, uint32_t action, bool knows) override;
	void SetKnowsActionWithShare(entt::entity creature, CreatureActionLearningType type, uint32_t action, bool knows,
	                             float share) override;
	void LearnAction(entt::entity creature, CreatureActionLearningType type, uint32_t action) override;
	void LearnEverything(entt::entity creature) override;
	void LearnEverythingExcluding(entt::entity creature, uint32_t excluded) override;
	void LearnDistinction(entt::entity creature, uint32_t desire, uint32_t attribute, uint32_t value) override;
	[[nodiscard]] std::optional<float> BodyShare(entt::entity creature) const override;
	[[nodiscard]] bool KnowsAction(entt::entity creature, CreatureActionLearningType type, uint32_t action) const override;
	bool TellCast(entt::entity creature, MagicType type, entt::entity target) override;
	bool ForcePlan(entt::entity creature, const ForcedPlan& plan) override;
	void AteMagicMushroom(entt::entity creature) override;
	bool SwapMinds(entt::entity from, entt::entity to) override;
	void TakeUpMindFile(entt::entity creature, std::shared_ptr<const creaturemind::MindFileData> file) override;
	std::optional<creature_desires::Desire> ForcePlanOn(entt::entity creature, entt::entity object, bool stopsWalk) override;
	bool CarryOutForScript(entt::entity creature, std::vector<creature_mind::Step> agenda) override;
	void SetScriptFocus(entt::entity creature, std::optional<creature_mind::Gaze> focus) override;
	bool ScriptDoAction(entt::entity creature, uint32_t action, entt::entity target, std::optional<entt::entity> with) override;
	bool ScriptDoActionAtPlace(entt::entity creature, uint32_t action, entt::entity target, glm::vec2 place) override;
	bool ObeyGodOrder(entt::entity creature, uint32_t action, entt::entity object) override;
	[[nodiscard]] bool HasPlayed(entt::entity creature) override;
	[[nodiscard]] bool HasPlayedInIsle(entt::entity creature) override;
	void PlanDeath(entt::entity creature) override;
	void ClearAfterPlayed(entt::entity creature) override;
	[[nodiscard]] float GetInteractionMagnitude(entt::entity creature) const override;
	void ClearInteractionMagnitude(entt::entity creature) override;
	[[nodiscard]] uint32_t GetActionCount(entt::entity creature, uint32_t action) const override;
	void SetOnlyDesire(entt::entity creature, creature_desires::Desire desire, float seconds) override;
	void ClearOnlyDesire(entt::entity creature) override;
	void LearnFromMaster(entt::entity tyke, entt::entity master) override;
	void MakeDesireDominant(entt::entity creature, creature_desires::Desire desire, float seconds, bool needsToo) override;
	void SuppressDesire(entt::entity creature, creature_desires::Desire desire, float seconds) override;
	void SetDesireActivated(entt::entity creature, creature_desires::Desire desire, bool activated) override;
	void EndDominantDesire(entt::entity creature) override;
	[[nodiscard]] std::optional<creature_desires::Desire> DominantDesire(entt::entity creature) const override;
	void ChangeDesires(entt::entity creature, const std::function<void(creature_desires::Desires&)>& change) override;
	void SetAgendaPriority(entt::entity creature, float priority) override;
	void MoveToStage(entt::entity creature, uint32_t stage) override;
	void LearnEveryLeash(entt::entity creature) override;
	void ForceFinish(entt::entity creature) override;
	bool PointOutHighlight(entt::entity creature) override;

	/// What a thing belongs to, as a creature sees it: a building's, villager's or field's town, a tree's forest (or else
	/// the nearest forest with trees), an animal's flock, a creature itself; nothing for anything else
	[[nodiscard]] static std::optional<entt::entity> BelongsTo(entt::entity thing);

	/// Whether the creature can steal the thing (see creature_steal::IsStealable)
	[[nodiscard]] static bool CanSteal(entt::entity creature, entt::entity thing);

private:
	/// Whether a forced action can stop the body action. The body action is an action on an object, or else the action
	/// of the body layer. A body that plays no action takes the forced action.
	[[nodiscard]] static bool MayInterrupt(entt::entity creature, const components::CreatureAnimation& body,
	                                       double interruptsAfter);
	/// Fails the fight step of a creature that started a fight, while the fight plays, when the two creatures are too
	/// different in size (see creature_mind::FightSizeLimitsOf). Gives true when the step failed.
	bool FailUnequalFightStep(entt::entity creature);
	/// Gives a creature its desires and what it has learnt, if it has none yet: as it is made (StartMind), else the first
	/// time that its mind thinks, or sooner when it gets an order before then
	void SetUpMind(entt::entity creature, const components::Creature& body, components::CreatureMindState& mind);
	/// Sets up what a creature has learnt the first time its mind thinks, from its mind file when it has one
	void SetUpLearning(entt::entity creature, components::CreatureMindState& mind);
	/// The mind that a mind file loads over. The game reads a file over the mind that the creature has: the mind that a
	/// new creature got as the game made it, or the mind that a swap of minds keeps. A load of a saved game uses a fresh
	/// mind of the species with its starting lesson.
	enum class FileBase : uint8_t
	{
		Fresh,
		Own,
	};
	/// Gives a creature with a fresh mind the plan of a saved game with its saved agenda
	void ContinueSavedPlan(entt::entity creature, const RestoredPlan& plan, const RestoredAgenda& agenda);
	/// Takes up a mind file waiting to be loaded
	void TakeUpFile(entt::entity creature, components::CreatureMindState& mind, FileBase base = FileBase::Own);
	/// Gives the creature the mind that a file loaded
	void ApplyLoaded(entt::entity creature, components::CreatureMindState& mind, creature_mind_model::LoadedMind loaded,
	                 const creaturemind::MindFileData& file);
	/// How a creature's swap of minds stands this turn: whether the spells on both creatures have gone and whether its
	/// body has taken on its new shape
	[[nodiscard]] static creature_mind::Senses::SwapView SwapViewOf(entt::entity creature);
	/// What the idle mind told a creature carrying out a swap to do this turn
	void StepSwap(entt::entity creature, const creature_mind::Commands& commands);
	/// Remembers what the idle mind has started, for feedback to be credited to, and finishes plans that are done
	void FollowAgenda(entt::entity creature, components::CreatureMindState& mind);
	/// Carries out a plan in place of what the creature was doing; returns whether it could. When fightBodyEndsAgain is
	/// true, the stop for the plan ends the fight of the body again after a fight that is over (see
	/// CreatureFightSystemInterface::CallOffForPlan). The best plan that the creature chooses and a copied deed do this.
	bool Adopt(entt::entity creature, components::CreatureMindState& mind, const creature_planner::Plan& plan,
	           const creature_plan_actions::Situation& situation, bool fightBodyEndsAgain);
	/// Starts the best plan of the desires when it is pressing enough, unless an agenda that the creature was made to do
	/// continues
	void ChoosePlan(entt::entity creature, components::CreatureMindState& mind,
	                const creature_plan_actions::Situation& situation);
	/// Gives up the plan carried out, if any. A valid plan makes the other actions of its list older.
	void Abandon(entt::entity creature, components::CreatureMindState& mind);
	/// Whether a plan passes the game's test of a valid plan, by the desire and action tables
	[[nodiscard]] bool IsPlanValid(const creature_planner::Plan& plan);
	/// The list of actions of a plan as the creature stops it. Compassion for a town finds its list again from the town.
	/// Compassion for any other thing has no list.
	[[nodiscard]] std::vector<uint32_t> ListOfStoppedPlan(entt::entity creature, components::CreatureMindState& mind,
	                                                      const creature_planner::Plan& plan);
	/// A joint action: the asker asks another creature to be its partner, and the two become partners when it agrees;
	/// the partner takes an order of the asker, which it does and then waits; the asker makes the partner's mind stand
	/// still or go free. The joint action stops for both when either takes up another agenda or comes to the end of its
	/// agenda (see components::CreaturePartner).
	bool RequestPartner(entt::entity asker, entt::entity asked, creature_friendship::RequestKind kind);
	/// An unasked order needs no joint action: the other creature takes it from a creature that is not its partner.
	void TakeOrder(entt::entity partner, entt::entity asker, const creature_mind::Step& ordered, bool unasked);
	static void SetDemobilised(entt::entity partner, bool demobilised);
	void EndJointAction(entt::entity creature);
	/// The plan with no steps that the creature keeps also fails (see creature_plan_actions::FailsWithNoSteps): the plan
	/// stops with no success, and the partner of a joint action stops
	void FailPlanWithNoSteps(entt::entity creature);
	/// With the rule of the game, the act on a thing in the hand sets or clears the mark that the creature fainted
	void MarkHeldAct(entt::entity creature, bool marked);
	/// Whether a forced plan of the creature does nothing (see creature_mind::ForcedPlanWaits)
	[[nodiscard]] bool ForcedPlanWaits(entt::entity creature) const;
	/// The joint action of the creature stops when it or its partner stops what it does for it
	void KeepJointAction(entt::entity creature);
	/// When the game removed the partner of the creature's joint action, the mind of the creature forgets the partner.
	/// When the creature stopped what it does on this turn, the stop is a stop with the partner, so the mind of the
	/// creature goes free. Else the mind of the creature also goes free, because no partner is left to free it.
	void ForgetRemovedPartner(entt::entity creature, bool stopped);
	/// As a creature sees another creature again, the attention that the other creature gives it goes up when the other
	/// creature does something with it in mind
	void NoteAttention(entt::entity creature, components::CreatureMindState& mind, entt::entity other);
	/// The creature stops the reaction that it has, if any, because a new plan is forced on it. The creature then waits
	/// its full time before it takes a reaction of that kind again.
	static void EndReaction(entt::entity creature);
	/// The creature stops the plan with no success, then starts the agenda of the same plan again from its first step
	void StartPlanAgain(entt::entity creature, components::CreatureMindState& mind);
	/// The turn rules that come after the hand lets go and before the creature decides: the desires of its body before
	/// the first stage, the plan that starts again after a hold, and the copy timeout
	void TurnBeforeDecision(entt::entity creature, const components::Creature& body, components::CreatureMindState& mind,
	                        bool scripted);
	/// The emergencies that come after the turn rules and before the creature decides: low life, a fire on its body, and
	/// a fire in the nearest town
	void StepEmergencies(entt::entity creature, const components::Creature& body, components::CreatureMindState& mind,
	                     bool scripted);
	/// After the emergencies and before the creature decides: a step that looks at the people called to the dance
	/// draws the one to look at this turn (CreatureMindDance.cpp)
	void DrawDependentLook(entt::entity creature, components::CreatureMindState& mind);
	/// The creature heals a thing at once, as a stroke heals it
	void Heal(entt::entity creature, entt::entity thing);
	/// Copying the player, the creature does what the player did: to the player's thing, else to the nearest thing of the
	/// same kind, else to the most useful thing (CreatureMindLearning.cpp)
	void CopyPlayersDeed(entt::entity creature, components::CreatureMindState& mind);
	/// Copying the player, with no plan to carry out, the creature does the action of the copy stage again, or goes on to
	/// the next stage (CreatureMindLearning.cpp)
	void ProcessMimicry(entt::entity creature, components::CreatureMindState& mind);
	/// A script makes a creature pick a fight with another: it asks, and they fight if the other agrees; either way the
	/// script's order is carried out
	bool FightForScript(entt::entity creature, entt::entity opponent);
	/// A script takes control of the creature. The creature stops a fight, gets up when it lies knocked out, and stops
	/// what its hands do, such as a walk to a thing to pick up.
	void StopForScript(entt::entity creature);
	/// The creature does the action that a script orders: a fight, a faint or a forced plan. Whether openblack's
	/// creatures can do the action (CreatureMindScriptActions.cpp).
	bool DoForScript(entt::entity creature, std::string_view name, entt::entity target, std::optional<entt::entity> with);
	/// Learns what feedback teaches, from what the creature did lately
	void LearnFromFeedback(entt::entity creature, components::CreatureMindState& mind, float feedback);
	/// The creature has taken a thing the hand gave it: its desires choose what it does with it
	void UseGift(entt::entity creature, entt::entity object);
	/// The creature continues the plan that it kept with the thing that it took from the hand, if the thing suits
	/// the plan; returns whether it did (CreatureMindLearning.cpp)
	bool ContinueKeptPlanWith(entt::entity creature, components::CreatureMindState& mind, entt::entity gift);
	/// Held by the player's hand, it shows what it wants once its body is free
	void ShowDesireOnHold(entt::entity creature, components::CreatureMindState& mind, components::CreatureAnimation& animation);
	/// Plan the desires of one creature for this turn, a maximum of one time each turn. The planner examines the
	/// desires of the round for this turn, or only one desire. For only one desire, the creature starts the plan
	/// immediately, if there is a plan. When adopt is false, the planner only finds the plans and the creature does not
	/// start a plan.
	void PlanCreature(entt::entity creature, components::CreatureMindState& mind,
	                  std::optional<creature_desires::Desire> only = std::nullopt, bool adopt = true);
	/// The first desire that has a plan for a thing that the creature holds, found as for a thing on the leash. The
	/// search uses a copy of the mind, so that the current plan does not change (CreatureMindLearning.cpp)
	[[nodiscard]] std::optional<creature_desires::Desire>
	DesireForThingInHand(entt::entity creature, components::CreatureMindState& mind, entt::entity thing);
	/// The creature lets go of the thing that it holds because the next step needs empty hands: it puts the thing down,
	/// or it tosses the thing away. Whether the let-go started (CreatureMindLearning.cpp)
	bool LetGoOfHeld(entt::entity creature, components::CreatureMindState& mind, creature_mind::LetGo how);
	/// GameRand(range): a draw on the synced seed of the game from 0 to range - 1
	uint32_t Random(uint32_t range);
	/// The executor of an action of the tables, none when the action has no executor. The names of the actions find their
	/// executors one time, when the tables are made.
	[[nodiscard]] const creature_plan_actions::Executor* ExecutorOf(uint32_t action);
	/// What an agenda needs to know of the creature itself: the camera's position, whether it has a player, whether a
	/// script controls it, its radius, and a chance for what varies
	void Situate(entt::entity creature, creature_plan_actions::Situation& situation);
	/// What the plan actions with its player need: its attitude to the player, and the player's hand
	void SituatePlayer(entt::entity creature, creature_plan_actions::Situation& situation);
	/// What the emotes and the sleep and sit places need to know of where the creature is
	void SituateEmotes(entt::entity creature, creature_plan_actions::Situation& situation);
	/// The clear place where the creature sleeps on the spot or sits down by a thing; none for other actions, or when
	/// there is no clear place
	[[nodiscard]] std::optional<glm::vec2> EmoteClearArea(entt::entity creature,
	                                                      const creature_plan_actions::Executor& executor, glm::vec2 point,
	                                                      const creature_plan_actions::Situation& situation);
	/// The places of the creature's map of the land that the action uses: where it goes or looks, and the sea
	static void SituateExploration(entt::entity creature, const creature_plan_actions::Executor& executor,
	                               creature_plan_actions::Situation& situation);
	/// What the joint actions with a friend need to know before a friend is chosen: how strong the desires are that let
	/// them start, and whether the nearest town is to be helped or attacked
	void SituateFriends(entt::entity creature, creature_plan_actions::Situation& situation);
	/// What a joint action with a friend needs to know of the friend: where it is and how tall it is, the clear place
	/// that the two use, the coast and the sea where they drink, and the town that they help or attack
	void SituateFriend(entt::entity creature, const creature_plan_actions::Executor& executor, entt::entity friendly,
	                   creature_plan_actions::Situation& situation);
	/// The creature carried out an action to its end on this game turn
	static void NoteDone(components::CreatureMindState& mind, uint32_t action);
	/// The action of the plan is complete: its body pays for it. When the plan counts for its desire, it counts towards
	/// the urge of that desire, which can clear its sources and lessen the desire of the action. Then the rule for the
	/// desire, a heal and the temperature of a full recovery follow. This occurs when the agenda gets to its end, and
	/// also at a step that says the action counts as done there.
	void CompletePlanAction(entt::entity creature, components::CreatureMindState& mind);
	/// An agenda that no plan gave ends: its action was done just now, and the other actions of its desire get older
	void EndUnderway(components::CreatureMindState& mind);
	/// Where its home and its player's temple are, and whether another creature is near enough to frighten it
	void SituateHome(entt::entity creature, creature_plan_actions::Situation& situation,
	                 const std::optional<glm::vec3>& templePen);
	/// The agenda to go into its temple makes the creature believe in the temple's heart
	void BelieveInTempleToEnter(entt::entity creature, const creature_plan_actions::Executor& executor,
	                            const creature_plan_actions::Situation& situation);
	/// The agenda to play with a friend and a thing makes the friend believe in that thing
	void FriendBelievesInToy(const creature_plan_actions::Executor& executor, const creature_plan_actions::Situation& situation,
	                         std::optional<uint32_t> friendly);
	/// The places that the creature uses when it hangs around at home: its home and its player's temple, both on the
	/// ground, the radius of the area that holds it, and its height
	[[nodiscard]] static creature_mind::HangAroundPlaces HangAroundPlacesOf(entt::entity creature,
	                                                                        const std::optional<glm::vec3>& templePen);

	/// Plans an activity in place of what the creature was doing: it stops walking and gets up out of a pose first, while
	/// an action it is playing plays on and the new agenda waits for it. Some orders of the leash let the walk continue,
	/// or also let the pose continue.
	bool Replan(entt::entity creature, creature_mind::Activity activity, std::vector<creature_mind::Step> agenda,
	            bool stopsWalk = true, bool endsBody = true);
	/// What the creature does stops as a failure because it takes up a new plan whose agenda cannot be made. It is left
	/// with no plan and no agenda, and it decides again.
	void StopForUnbuiltPlan(entt::entity creature);
	/// The action of a forced plan makes no steps. The creature stops what it does as a failure, and it keeps the plan as
	/// its plan with no agenda. A forced order also marks the kept plan as forced (CreatureMindAgenda.cpp).
	void KeepForcedPlanWithNoSteps(entt::entity creature, const creature_planner::Plan& plan, bool forced);
	/// The stop of what the creature does before a new agenda: the walk, the hands, a pose, a held miracle and the plan
	void StopForNewAgenda(entt::entity creature, components::CreatureMindState& mind, components::CreatureAnimation& body,
	                      bool stopsWalk, bool endsBody);
	/// The creature sees a miracle it reacted to, and learns from it
	void WatchMiracle(entt::entity creature, size_t miracle);
	/// The creature counts one sighting of the miracle, and the advisor tells what the sighting showed
	void CountMiracleSighting(entt::entity entity, const components::Creature& creature, components::CreatureMindState& mind,
	                          size_t miracle);
	/// A creature grown up enough casts the one-shot globe that it was given. Whether it does.
	bool CastGivenGlobe(entt::entity creature, components::CreatureMindState& mind, entt::entity globe);
	/// The creature watches a skill being done, and learns from it
	void WatchSkill(entt::entity creature, size_t skill);
	/// The creature builds a building with all the wood at the building's site (see creature_build_help)
	void BuildWithSiteWood(entt::entity creature, entt::entity building);
	/// In Creature Isle, the creature plans a building of a town, as the step of its agenda asks (see
	/// creature_planned_build). Whether a place fitted.
	bool PlanBuilding(entt::entity creature, const creature_mind::Commands::PlanOrder& order);
	/// In Creature Isle, the town starts the building that the creature planned. Whether the town started it.
	bool StartPlannedBuilding(entt::entity creature, entt::entity town);
	/// In Creature Isle, a beam goes from the hands of the creature to the building that it planned, for a number of turns
	void StartPlanBeam(entt::entity creature, uint32_t turns);
	/// The building that the creature planned last, as the steps of its agenda see it
	[[nodiscard]] std::optional<creature_mind::Senses::PlanView> PlanViewOf(entt::entity creature) const;
	/// The creature sees again a villager it believes in: grown up enough and free to, it learns from what the villager
	/// does when that teaches a skill it does not know, and goes after the villager to watch it. A villager of another
	/// player's village, or of a village of no player, also makes it want to impress more.
	void WatchVillager(entt::entity creature, components::CreatureMindState& mind, entt::entity villager);
	/// The creature sees again a thing that it has a belief about: the desires and skills that the sight stirs
	void SeeAgain(entt::entity creature, components::CreatureMindState& mind, creature_object_beliefs::Belief& belief);
	/// Seeing a thing again that it believes in stirs some of its desire sources
	void StirSourcesOnSighting(entt::entity creature, components::CreatureMindState& mind,
	                           creature_object_beliefs::Belief& belief);
	/// The skill a villager seen again shows the creature, if it does not know it yet
	void WatchVillagerSkill(entt::entity creature, components::CreatureMindState& mind, entt::entity villager);
	/// A sighting that moves the learning meter shows it over the creature's head, at most every so many turns
	void ShowLearningMeter(entt::entity creature, components::CreatureMindState& mind, std::optional<float> share);
	/// How useful the creature has learnt a thing is for a desire, when it may act on it at all: nothing when it is kept
	/// within an area and the thing lies outside it
	[[nodiscard]] float ActivityUsefulness(entt::entity creature, const components::CreatureMindState& mind,
	                                       creature_desires::Desire desire, entt::entity object) const;
	/// How useful a thing the creature believes in is to do an action to for a desire: by what it has learnt of acting
	/// on such things, by how far it is from the creature (or from where its player's leash is tied), and for curiosity a
	/// hundredth as much for a kind it has had a good look at; nothing when it is kept within an area and the thing lies
	/// outside it, or it has no belief about the thing
	[[nodiscard]] float ObjectToActOnUsefulness(entt::entity creature, const components::CreatureMindState& mind,
	                                            creature_desires::Desire desire, entt::entity object);
	/// The whole thing that a desire about something is about, and its usefulness with its distance included
	struct ChosenActivity
	{
		entt::entity whole {entt::null};
		creature_activity::Whole kind {creature_activity::Whole::Town};
		float usefulness {0.0f};
	};
	/// Find the whole thing that a desire is about. Examine the whole things that the creature has beliefs about, the
	/// newest belief first. The desire must be able to be about the thing. Take the first thing that is worth the most.
	/// There is no result when no thing is worth more than nothing.
	[[nodiscard]] std::optional<ChosenActivity> ChooseActivity(entt::entity creature, const components::CreatureMindState& mind,
	                                                           creature_desires::Desire desire);
	/// The parts of the whole thing that the creature can act on for the desire, the newest belief first, each with its
	/// worth. The part of a creature is the creature.
	[[nodiscard]] std::vector<creature_planner::ObjectCandidate> PartsToActOn(entt::entity creature,
	                                                                          const components::CreatureMindState& mind,
	                                                                          creature_desires::Desire desire,
	                                                                          const ChosenActivity& activity);
	/// Whether a thing that the creature has a belief about suits a desire that is not about a whole thing. The thing
	/// must let a creature act on it. A hungry creature does not eat a thing of a town that it feels much compassion for.
	/// The creature comes across that town when it examines the rule.
	[[nodiscard]] bool SuitsDesire(entt::entity creature, components::CreatureMindState& mind, creature_desires::Desire desire,
	                               entt::entity thing);
	/// As SuitsDesire, for a thing that exists, of a kind that the caller found
	[[nodiscard]] bool SuitsDesireOfKind(entt::entity creature, components::CreatureMindState& mind,
	                                     creature_desires::Desire desire, entt::entity thing, creature_activity::Thing kind);
	/// The same, with the belief of the creature about the thing (null when it has none) and the facts of a walk of many
	/// things, which the caller found
	[[nodiscard]] bool SuitsDesireOfKind(entt::entity creature, components::CreatureMindState& mind,
	                                     creature_desires::Desire desire, entt::entity thing, creature_activity::Thing kind,
	                                     const creature_object_beliefs::Belief* belief, const mind_detail::ThingWalk& walk);
	/// The things that the creature has beliefs about and that an action of a desire can act on, each with its worth.
	/// The function examines the two lists of beliefs in their order: the whole things first, then the other things,
	/// each list with the newest belief first.
	[[nodiscard]] std::vector<creature_planner::ObjectCandidate>
	BelievedThingsToActOn(entt::entity creature, components::CreatureMindState& mind, creature_desires::Desire desire,
	                      const std::function<bool(entt::entity)>& suitsAction);
	/// What the planning of one desire found out about the believed things: the things that suit the desire, in the order
	/// of the lists, each with its worth once an action asked for it. The next action of the same desire uses them again
	/// while no come-across changes what the tests read, because only that changes the answers.
	struct BelievedFacts
	{
		struct Suiting
		{
			entt::entity thing {entt::null};
			std::optional<creature_planner::ObjectCandidate> worth;
		};
		std::vector<Suiting> suiting;
		/// The things of the beliefs, in the order of the lists, as the facts were found
		std::vector<entt::entity> things;
		/// The place of the belief about each of the things, as the facts were found
		std::vector<creature_object_beliefs::BeliefPlace> places;
		/// The count of the come-acrosses that changed what the tests read, when the facts were found. None before they
		/// were found.
		std::optional<uint64_t> foundAt;
		/// The things that the tests came across, in their sequence. These come-acrosses changed nothing that the tests
		/// read, but they can change other things, such as the desire sources. Each later use of the facts comes across
		/// them again in the same sequence, as the tests do.
		std::vector<entt::entity> comeAcross;
	};
	/// The same, with the facts kept from the last action of the same desire when they are still true. The things go into
	/// the list, which loses what it held before.
	void BelievedThingsToActOn(entt::entity creature, components::CreatureMindState& mind, creature_desires::Desire desire,
	                           const std::function<bool(entt::entity)>& suitsAction, BelievedFacts& kept,
	                           std::vector<creature_planner::ObjectCandidate>& found);
	/// The best thing to eat that the creature knows of: of the things that it can eat alive, the most useful for its
	/// hunger, the first of equals. None when it knows of no such thing.
	[[nodiscard]] std::optional<entt::entity> SomethingToEat(entt::entity creature);
	/// The whole thing that a thing shown to the creature is part of. The creature comes across the thing and the whole
	/// thing. A creature is part of no whole thing.
	[[nodiscard]] std::optional<entt::entity> WholeOfShownThing(entt::entity creature, components::CreatureMindState& mind,
	                                                            entt::entity thing);
	/// The whole thing that a plan that the creature must do is about: the whole thing that the plan's thing is part
	/// of. With no such whole thing, a desire about something is about the nearest town.
	[[nodiscard]] std::optional<entt::entity> WholeOfForcedPlan(entt::entity creature, components::CreatureMindState& mind,
	                                                            creature_desires::Desire desire, entt::entity thing);
	/// Gives the creature a plan for its fight with the other creature, unless a script controls the creature
	void FightWith(entt::entity creature, entt::entity other, const ForcedPlan& plan);
	/// A new plan stops the fight of the creature out of its duel. Before the duel the fight stops for both creatures, with
	/// no winner. After the duel the creature and its partner stop with no response. A fight in its duel continues. When
	/// fightBodyEndsAgain is true, the stop ends the fight of the body again after a fight that is over.
	static void EndFightForPlan(entt::entity creature, bool fightBodyEndsAgain = false);
	/// The plan stops the fight of the creature: a call-off. When fightBodyEndsAgain is true, the stop also ends the fight
	/// of the body again after a fight that is over. The fights must be in the locator.
	static void StopFightForPlan(entt::entity creature, bool fightBodyEndsAgain);
	/// The whole thing that a desire is about when the leash shows the creature a thing: the whole thing that the shown
	/// thing is part of, when the desire can be about it
	[[nodiscard]] std::optional<ChosenActivity> ShownActivity(entt::entity creature, components::CreatureMindState& mind,
	                                                          creature_desires::Desire desire, entt::entity thing);
	/// The parts that a plan can act on when the leash shows a thing: the shown thing when it suits the desire and is of
	/// use, else the parts of the whole thing that do, the newest belief first
	[[nodiscard]] std::vector<creature_planner::ObjectCandidate> ShownParts(entt::entity creature,
	                                                                        components::CreatureMindState& mind,
	                                                                        creature_desires::Desire desire, entt::entity thing,
	                                                                        const ChosenActivity& activity);
	/// The things that a plan for a desire not about a whole thing can act on when the leash shows a thing: the shown
	/// thing when it suits the desire and is of use, else the parts of its whole thing that do, the newest belief first
	[[nodiscard]] std::vector<creature_planner::ObjectCandidate> ShownThingsWithoutWhole(entt::entity creature,
	                                                                                     components::CreatureMindState& mind,
	                                                                                     creature_desires::Desire desire,
	                                                                                     entt::entity thing);
	/// The desire that a creature most wants for a thing shown on the leash, of the desires not yet tried; none when no
	/// desire is left
	[[nodiscard]] std::optional<creature_desires::Desire> DesireForShownThing(entt::entity creature,
	                                                                          components::CreatureMindState& mind,
	                                                                          entt::entity thing,
	                                                                          std::span<const creature_desires::Desire> tried);
	/// What a thing is worth to a creature as the goal of a plan for a desire, and what that worth counts for in the
	/// plan's priority. With a whole thing that the desire is about, the thing is a part of that whole thing.
	[[nodiscard]] creature_planner::ObjectCandidate GoalWorth(entt::entity creature, const components::CreatureMindState& mind,
	                                                          creature_desires::Desire desire, entt::entity thing,
	                                                          const std::optional<ChosenActivity>& activity);
	/// Find the desire that a creature most wants to do about a different creature. The function does not examine the
	/// desires in the list of excluded desires. There is no result when no desire has a value.
	[[nodiscard]] std::optional<creature_desires::Desire>
	DesireAboutCreature(entt::entity creature, const components::CreatureMindState& mind, entt::entity other,
	                    std::span<const creature_desires::Desire> leftOut);
	/// Stop the current action as a failure. Make the desire the strongest desire. Plan the desire for the thing only.
	/// Return true if the creature found a plan.
	bool ForceDesireAbout(entt::entity creature, components::CreatureMindState& mind, creature_desires::Desire desire,
	                      entt::entity thing);
	/// Find the desires of a creature and of the creature that it watches. The creature can stop the watch and act on
	/// a desire. Return true if it did.
	bool WeighWatchedCreature(entt::entity creature, components::CreatureMindState& mind, entt::entity other);
	/// A creature puts the water of five buckets on a thing (CreatureMindFire.cpp). Return true if the thing is not on
	/// fire after this. Only the plain "put out fire" action has this step. The water miracle at a fire does not have it.
	bool Douse(entt::entity creature, entt::entity object);
	/// A stomp that ends the agenda of a creature (CreatureMindStomp.cpp). When the thing has no life after it, the
	/// creature counts the kill, and the action sees to its desire.
	void StompedToDeath(entt::entity creature, components::CreatureMindState& mind, entt::entity thing);
	// Its dances with the villagers of a town (CreatureMindDance.cpp)
	/// The creature's dance as its mind sees it, while a dance step is next or under way. It notes where each dancer
	/// stands, to tell next turn which dancers move.
	[[nodiscard]] static std::optional<creature_mind::Senses::DanceView> DanceViewOf(entt::entity creature,
	                                                                                 const creature_mind::IdleMind& idle);
	/// Carries out a stage of a dance with villagers that the mind ordered
	static void CarryOutDance(entt::entity creature, creature_mind::IdleMind& idle, const creature_mind::DanceOrder& order);
	/// The creature's dance stops when the agenda that started it ends, when the creature gives it up, or when a new agenda
	/// replaces it
	static void KeepDanceWithAgenda(entt::entity creature, const creature_mind::IdleMind& idle);
	/// The clear place of a dance with a villager, about the villager; none when there is none
	[[nodiscard]] static std::optional<glm::vec2> DanceAreaFor(entt::entity creature, glm::vec2 villager);
	/// A dance with a villager is about to be planned: the creature notes the dance as one to impress, and the agenda
	/// learns the clear place about the villager and what the dance's row of the table asks for
	static void SituateDance(entt::entity creature, const creature_plan_actions::Executor& executor, glm::vec2 villager,
	                         creature_plan_actions::Situation& situation);
	/// The creature starts to make a dance that it notes: it notes the turn and the row of the dance
	static void NoteImpressiveDance(entt::entity creature, uint32_t type);
	/// Whether the creature may choose a dance of a row of the dance table now
	[[nodiscard]] static bool MayDanceAgain(entt::entity creature, uint32_t type);

	// What it believes about the things about it (CreatureMindBeliefs.cpp)
	/// It comes across a thing: its belief about it is brought up to date, or made, and a new one leads it on to what the
	/// thing belongs to. If the thing moves and is not the creature itself, it becomes the last moving thing that the
	/// creature noticed.
	void ComeAcross(entt::entity creature, components::CreatureMindState& mind, entt::entity thing);
	/// The work of a come-across, after the tests of the beliefs that run now have noted the thing
	void ComeAcrossThing(entt::entity creature, components::CreatureMindState& mind, entt::entity thing);
	/// It comes across a thing and then across the whole thing that the thing belongs to, also when its belief about the
	/// thing is not new. Another creature is its own whole thing.
	void ComeAcrossWithWhole(entt::entity creature, components::CreatureMindState& mind, entt::entity thing);
	/// Where it believes a thing is: where it last came across it; nothing when it has never come across it
	[[nodiscard]] static std::optional<map_coords::MapCoords> BelievedPlace(const components::CreatureMindState& mind,
	                                                                        entt::entity thing);
	/// It forgets what it believed about things gone from the world, and its last try that fizzled when the thing of
	/// that try goes
	void ForgetGoneThings(entt::entity creature, components::CreatureMindState& mind);
	/// Each move of its map position, it comes across the nearest town to `from` other than the last it came across, with
	/// its storage pit, and the nearest temple if that is another than the last
	void LookFarAbout(entt::entity creature, components::CreatureMindState& mind, const map_coords::MapCoords& from);
	/// Each move of its map position, the nearest mountains and water on its map from `from` may take over what it
	/// watches
	void LookAtLand(entt::entity entity, const components::Creature& creature, components::CreatureMindState& mind,
	                const map_coords::MapCoords& from);
	/// The creature looks as its map position moves: at the land, then far about. `from` is the map position before the
	/// move.
	void LookOnMapMove(entt::entity creature, const map_coords::MapCoords& from) override;
	/// As a new sweep of its eyes starts, during an action that the game's table marks so: the beliefs about the things
	/// of its plan take the places of the things now, when the last sweep missed them where it believed they were
	void TellPlanThingsWhereNow(components::CreatureMindState& mind, const creature_object_beliefs::PlanThings& things,
	                            bool bodyActs);
	/// Its eyes sweep this turn's cells about it, and it comes across everything in those it can see
	void SweepEyes(entt::entity entity, const components::Creature& creature, components::CreatureMindState& mind,
	               const components::CreatureAnimation& animation, const components::Transform& transform);
	/// The agenda for an action of the game's table on an object, and what carries it out; none when it can't be made
	[[nodiscard]] std::optional<std::pair<const creature_plan_actions::Executor*, std::vector<creature_mind::Step>>>
	PlanAgenda(entt::entity creature, uint32_t action, std::optional<uint32_t> object,
	           const creature_plan_actions::Situation& situation);

	// Casting miracles (CreatureMindCasting.cpp)
	/// The miracle an action of the game's table casts, if any
	static std::optional<uint32_t> CastMagicOf(uint32_t action);
	/// Whether the creature may try the miracle an action casts: seen often enough, able to pay for it, and for a
	/// power-up grown up enough
	bool MayCast(entt::entity creature, const components::CreatureMindState& mind, uint32_t action, bool powerUp);
	/// What the creature casts for an action, the gesture it draws first and its height
	/// The miracle that a creature casts to impress, none when it knows none. It notes the turn of the cast for every
	/// creature.
	std::optional<uint32_t> PickImpressiveMiracle(entt::entity creature);
	/// The spells on creatures that the creature knows and can pay for, in the order of their types
	std::vector<creature_mind::AmusingSpell> AmusingSpells(entt::entity creature, const components::CreatureMindState& mind);
	std::optional<creature_plan_actions::CastInfo> CastInfoFor(entt::entity creature, uint32_t action,
	                                                           std::optional<entt::entity> target);
	/// How often the creature has seen a miracle and how often it needs to have seen it to cast it
	[[nodiscard]] std::optional<std::pair<float, float>> MiracleSightings(entt::entity creature, MagicType type);
	/// A fizzled try, shown as a forced plan when the creature next decides with no plan that runs. Return true if it
	/// shows it.
	bool ShowFizzle(entt::entity creature, components::CreatureMindState& mind);
	/// The creature tries a miracle at a place, as its casting pose's loop begins. A try short of the sightings that it
	/// needs fizzles. A miracle that it cannot cast there frustrates it. Return true if it cast the miracle.
	bool TryMiracleAt(entt::entity creature, MagicType type, glm::vec3 place);
	/// The part of a try that is the same for a thing and for a place. Return true if the creature can continue.
	bool StartTry(entt::entity creature, MagicType type, std::optional<entt::entity> target);
	/// A creature in a fight pays the stamina for a miracle. Gives false when it has too little stamina, and then it pays
	/// nothing. A creature that does not fight pays nothing.
	bool PayInFight(entt::entity creature, MagicType type);
	[[nodiscard]] bool WaitsForFightMiracle(entt::entity creature, MagicType type) override;
	/// The creature could not cast the miracle: it is frustrated and wants food above all
	void FrustrateAfterCast(entt::entity creature, MagicType type);
	/// Does the thing that waited for the creature to complete its work
	void DoFollowUp(entt::entity creature, components::CreatureMindState& mind, creature_follow_up::FollowUp followUp);
	/// The first turn of the route search stopped far short of the destination. The creature clears one of the things
	/// that the search met, then it walks on to the destination. Returns whether it starts to clear the way
	/// (CreatureMindClearWay.cpp).
	bool ClearWay(entt::entity creature, components::CreatureMindState& mind, glm::vec2 destination,
	              std::span<const uint32_t> met);
	/// The creature cleared its way and walks on to the destination
	void WalkOn(entt::entity creature, const components::CreatureMindState& mind);
	/// What waited after the reaction on the leash: the creature casts the miracle at the thing it found
	void CastOnLeash(entt::entity creature, components::CreatureMindState& mind);
	/// The leash tied the creature to a need flag of a worship site: it feeds the site, forced, as an order
	void FeedWorshipSite(entt::entity creature, components::CreatureMindState& mind);
	/// The altar of the site of a need flag, or none when the flag or its site is gone. The game keeps a need flag at the
	/// place of its altar.
	[[nodiscard]] static entt::entity FeedSiteAltar(entt::entity flag);
	/// Each turn: the mark of a creature that clears its way stays while the plan that clears it runs. The movement of
	/// the creature gets the mark.
	void StepClearingWay(entt::entity creature, components::CreatureMindState& mind);
	/// The creature finds no way to where it goes: it makes a sound of refusal
	void RefuseNoRoute(entt::entity creature);
	/// A run away from a thing (none for the player's hand) stopped. Far enough from it, the run sees to the desire.
	void EndRunAway(entt::entity creature, components::CreatureMindState& mind, std::optional<uint32_t> object);
	/// A stroke, or the end of the meal of the lesson to eat what it holds: the creature must do again the action that
	/// feedback goes to now, to the most useful thing of the same kind. This can be the same thing again.
	void DoLessonAgain(entt::entity creature, components::CreatureMindState& mind);
	/// After a custom music track that it likes: it dances, alone or with villagers
	void DanceAfterMusic(entt::entity creature, components::CreatureMindState& mind);
	/// Whether the creature is the first creature of the local player
	[[nodiscard]] static bool IsLocalPrimaryCreature(entt::entity creature);
	/// A player did a deed, maybe with a miracle (0 for none), that creatures can copy (CreatureMindLearning.cpp)
	void NoticeDeed(size_t deed, const glm::vec3& point, std::optional<entt::entity> object, std::optional<PlayerNames> player,
	                uint32_t magic);
	/// The creature starts to copy the deed that it saw, and what it did stops as a failure. When it did not see the
	/// miracle of the deed often enough, the deed can count as a sighting only (CreatureMindObservation.cpp).
	void CopyDeed(entt::entity creature, size_t deed, std::optional<entt::entity> object, uint32_t magic);
	/// In Creature Isle, the creature casts Fast on itself before the first long walk of a new agenda, when it may
	/// (see creature_self_fast). Only the first walks of the agenda count. The creature then keeps the game turn of
	/// the cast (CreatureMindCasting.cpp).
	void CastFastBeforeLongWalk(entt::entity creature, std::vector<creature_mind::Step>& agenda, size_t walks);
	/// The sightings of the miracle that the creature needs, by the rule of the edition (CreatureMindTyke.cpp)
	[[nodiscard]] creature_watching::SightingsNeeded SightingsNeededOf(entt::entity creature, size_t miracle);
	/// In Creature Isle, the first tyke of the creature. None for a creature that has no tyke (CreatureMindTyke.cpp).
	[[nodiscard]] static std::optional<entt::entity> FirstTykeOf(entt::entity creature);
	[[nodiscard]] std::optional<entt::entity> FirstTyke(entt::entity master) const override { return FirstTykeOf(master); }
	/// In Creature Isle, the tykes of a creature become the tykes of the creature that its mind went to in a swap
	/// (CreatureMindTyke.cpp)
	static void MoveTykes(entt::entity from, entt::entity to);
	[[nodiscard]] float MiracleSightingsNeeded(entt::entity creature, size_t miracle) override
	{
		return SightingsNeededOf(creature, miracle).count;
	}
	/// In Creature Isle, whether the first tyke of the creature sees what the creature learns now. The tyke then goes to
	/// look at the thing that the creature reacts to (CreatureMindTyke.cpp).
	std::optional<entt::entity> TykeThatSeesToo(entt::entity creature);
	/// In Creature Isle, a creature completed an action. Each tyke that sees the creature learns from the action
	/// (CreatureMindTyke.cpp).
	void TeachTykes(entt::entity master, const creature_planner::Plan& plan);
	void TeachTyke(entt::entity tyke, entt::entity master, const creature_planner::Plan& plan);
	/// In Creature Isle, an action of a creature ended for a cause. When the first tyke of the creature looks at it with no
	/// end, the tyke stops that action as a failure (CreatureMindTyke.cpp).
	void EndLongLookOfTyke(entt::entity master);
	/// In Creature Isle, a creature completed an action. Each of its tykes that looks at something with no end stops that
	/// action as a failure, before the tykes learn from the action. No order then holds the tyke (CreatureMindTyke.cpp).
	void EndLongLooksOfTykes(entt::entity master);
	/// The creature stops its action as a failure when the action is the look with no end (CreatureMindTyke.cpp)
	void EndLongLook(entt::entity tyke);
	/// In Creature Isle, a tyke completed an action. When its master would use another sort of thing, the master shows
	/// that it is angry with the tyke, and the tyke learns from it. Whether the master did this (CreatureMindTyke.cpp).
	bool ScoldTyke(entt::entity tyke, components::CreatureMindState& mind, const creature_planner::Plan& plan);
	/// In Creature Isle, before a creature decides for itself, it sees to its tyke. Whether it did something for the tyke
	/// or praised it (CreatureMindTyke.cpp).
	bool CareForTyke(entt::entity master, components::CreatureMindState& mind);
	/// The plan that the creature would make for the desire now, which it does not do (CreatureMindTyke.cpp)
	[[nodiscard]] std::optional<creature_planner::Plan> PlanFor(entt::entity creature, creature_desires::Desire desire);
	/// When it starts to copy a deed on a thing, the creature learns that the thing and its whole thing are good for the
	/// desire that the player seemed to have, as half a stroke would teach it (CreatureMindLearning.cpp)
	void LearnFromDeedSeen(entt::entity creature, components::CreatureMindState& mind, size_t deed, entt::entity thing,
	                       uint32_t magic);
	/// The creature chose to copy the player: it copies the deed that it saw last again (CreatureMindLearning.cpp)
	void CopyObservedDeedAgain(entt::entity creature, components::CreatureMindState& mind);
	/// The creature remembers an action for feedback. An action that it forgets to make room can teach approval
	/// (CreatureMindLearning.cpp).
	void RememberAction(entt::entity creature, components::CreatureMindState& mind, creature_learning::Context context);
	/// The creature carried out its newest action to its end, which it remembers for feedback. The player sees the action
	/// when the player's camera looks at the creature now (CreatureMindLearning.cpp).
	static void MarkNewestActionDone(entt::entity creature, components::CreatureMindState& mind);
	/// A step of the agenda moved on to its next part. When the step is at or after the main step and the player's camera
	/// looks at the creature, the player sees the newest action (CreatureMindLearning.cpp).
	static void NoteStepSeen(entt::entity creature, components::CreatureMindState& mind);
	/// Whether the camera of the creature's player looks at the creature now (CreatureMindLearning.cpp)
	[[nodiscard]] static bool LookedAtByItsPlayer(entt::entity creature);
	/// It is made to be high, as after eating a magic mushroom
	void BecomeHigh(entt::entity creature);
	/// Going near, getting away from or turning to face an object begins, and each turn it goes on
	void StartSubMove(entt::entity creature, const creature_mind::Movement& movement, float seconds);
	/// "animating" tells whether the body does an action that is not only its move
	void StepSubMove(entt::entity creature, bool animating);
	/// It asks for a walk near the thing that it goes near, if the thing has a place
	std::optional<creature_cast_moves::WalkStart> GoNear(entt::entity creature, components::CreatureCasting& casting,
	                                                     bool reissue);
	creature_mind::SubMove SubMoveOf(entt::entity creature);
	/// A creature starts to draw a gesture in the air, as a step of its agenda or as a move of a dance
	/// (CreatureMindGesture.cpp). It does nothing while it draws one already.
	bool StartGesture(entt::entity creature, uint32_t gesture, bool inDance);
	/// One turn of the drawing of a gesture
	void StepGesture(entt::entity creature);
	/// A move of a dance that is not a gesture ends the arm's point
	void EndDanceGesturePoint(entt::entity creature);
	/// The chain of a creature that the game removes goes at once with the creature
	void WatchGestureChainOwners();
	void GestureChainOwnerGoes(entt::entity creature);
	/// The game's random numbers, which the minds draw on the synced seed
	GameRandomSource _random;
	/// The average of the feedback given to all creatures
	float _averageFeedback {0.0f};
	/// The creature whose plan the player orders while the plan is made, if any
	std::optional<entt::entity> _orderedPlanFor;
	/// The creature whose walk continues while the plan is made, if any. The plan that the player orders on a thing does
	/// this.
	std::optional<entt::entity> _walkContinuesFor;
	/// The rule of the edition for the help to build a house
	creature_build_help::Rule _buildHelp;
	/// The rule of the edition for the actions that plan a building
	creature_planned_build::Rule _plannedBuild;
	/// The rule of the edition for the sightings of a miracle
	creature_tyke::SightingRule _sightings;
	creature_friendship::FriendRule _friends;
	/// In Creature Isle, the food miracle that a creature casts at a creature feeds it
	bool _foodFeedsCreatures;
	/// The food that each new handful of a creature gets after the limit of the store
	uint32_t _handfulExtraFood;
	/// In Creature Isle, the creature casts Fast on itself before a long walk
	creature_self_fast::Rule _selfFast;
	/// Which fight miracles of the creature the hand waits for
	creature_spell_casting::FightGestureRule _fightGestures;
	/// The agenda of the edition for the action that starts a fire
	creature_mind::StartFireAgenda _startFire;
	/// A creature that sleeps on the spot walks to the clear place first
	bool _sleepWalksToClearPlace;
	/// A creature that a script controls ignores a search that finds no route on a walk to a point
	bool _scriptedWalkIgnoresNoRoute;
	/// An eat from a food pile with food in the hand fails, as a stop with no success
	bool _heldFoodFailsEatFromPile;
	/// A creature that a script controls ignores a walk to a point that cannot start
	bool _scriptedWalkIgnoresFailedStart;
	/// The act on a thing in the hand sets the mark that the creature fainted (see creature_mind::HeldActSetsFaintMark)
	bool _heldActSetsFaintMark;
	/// The size limits of a fight step (see creature_mind::FightSizeLimitsOf)
	std::optional<creature_mind::FightSizeLimits> _fightSizeLimits;
	/// The meal that a stroke makes the creature eat is a forced plan (see creature_learning::StrokeMealIsForced)
	bool _strokeMealForced;
	/// A creature does not cast a creature miracle at a creature in a fight (see creature_plan_actions::CastSkipsFighters)
	bool _castSkipsFighters;
	/// The rules of the edition for the plan that starts again after a hold, and for a faint
	creature_turn_order::HoldAndFaintRule _holdAndFaint;
	/// The creature does not get away before it casts on itself (see creature_mind::StaysToCastOnItself)
	bool _staysToCastOnItself;
	/// In a fight, only a try that does not fizzle costs stamina (see creature_spell_casting::FizzlesBeforeItPays)
	bool _fizzlesBeforeItPays;
	/// A walk near a fixed thing ends when the body does nothing (see creature_cast_moves::StillBodyEndsWalkToFixedThing)
	bool _stillBodyEndsWalkToFixedThing;
	/// A creature that is shut in tells another creature to go away (see creature_clear_way::TellsCreaturesToGoAway)
	bool _tellsCreaturesToGoAway;
	/// The towns that compassion can be about
	creature_activity::CompassionTowns _compassionTowns;
	/// The game's tables for the minds, taken once the game's data is loaded
	std::optional<creature_mind_tables::Tables> _tables;
	/// The executor of each action of the tables, in the order of the actions
	std::vector<const creature_plan_actions::Executor*> _executors;
	/// The creatures whose minds continue to think after the first part of their own turns, until the second part
	std::vector<entt::entity> _thinking;
	/// The creatures whose minds do the step of their agendas after the second part, until the last part
	std::vector<entt::entity> _acting;
	/// The things that the agenda of a creature that another creature sees uses, kept from sighting to sighting
	std::vector<std::optional<uint32_t>> _agendaThings;
	/// The cells of the towns that a creature looks far about at, kept from look to look so that a look gets no memory
	/// from the heap
	std::vector<creature_object_beliefs::TownCell> _farTowns;
	/// The lists that the planning of a creature fills, kept from plan to plan so that a plan gets less memory from the
	/// heap. They hold nothing from one plan to the next. A plan inside another plan finds them empty and fills its own.
	struct PlanLists
	{
		std::vector<creature_planner::ActionCandidate> candidates;
		std::vector<const creature_plan_actions::Executor*> executors;
		BelievedFacts believed;
		std::vector<creature_planner::ObjectCandidate> believedFound;
	};
	PlanLists _planLists;
	/// How many times a creature came across a thing and this changed what the tests of the beliefs read: a new belief,
	/// a new place or new attributes, a noticed mover, a first sighting in the turn, a villager or a creature seen again.
	/// Facts kept about beliefs stay true while this does not change.
	uint64_t _comeAcrossCount {0};
	/// How deep the come-acrosses go now: a new belief comes across the whole thing too
	uint32_t _comeAcrossDepth {0};
	/// While the tests of the beliefs run, the things that they come across, in their sequence
	std::vector<entt::entity>* _comeAcrossLog {nullptr};
	/// The things in the map cell that the eyes of a creature sweep now. The list keeps its memory from one cell to the
	/// next.
	std::vector<entt::entity> _sweptCell;
	/// When the chains of the gestures step in the frames that draw their creatures
	frame_pace::Pace _gestureChainPace;
	/// The registry whose removals remove the chains of the gestures
	const Registry* _gestureChainOwners {nullptr};
	entt::scoped_connection _gestureChainOwnersGo;
};

} // namespace openblack::ecs::systems
