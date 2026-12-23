/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "ECS/Systems/AnimalSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

#include <cstddef>

#include <memory>
#include <optional>
#include <vector>

#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Animals/AnimalMove.h"
#include "Animals/AnimalScriptPlay.h"
#include "Common/WorkerPool.h"
#include "ECS/ClipSoundPlayer.h"
#include "ECS/Components/Animal.h"
#include "Resources/KeptHandles.h"

namespace openblack
{
class L3DAnim;
namespace graphics
{
class L3DMesh;
}
namespace ecs::components
{
struct Transform;
}
} // namespace openblack

namespace openblack::ecs::systems
{

class AnimalSystem final: public AnimalSystemInterface
{
public:
	AnimalSystem() = default;
	/// The animals of a game, with the rule that tells a script whether an animal has played, and the rule about the
	/// needs of an animal that a script controls
	explicit AnimalSystem(animals::script_play::PlayedRule playedRule,
	                      animals::script_play::NeedsRule needsRule = animals::script_play::NeedsRule::EveryAnimal)
	    : _playedRule(playedRule)
	    , _needsRule(needsRule)
	{
	}

	void ProcessTurn() override;
	bool BeginTurn() override;
	void AnimalTurn(entt::entity entity) override;
	void EndTurn() override;
	void Update(std::chrono::milliseconds frameGameTime, float turnFraction) override;
	void ShowTurnEnd() override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	entt::entity CreateFlock(glm::vec2 centre, float domainRadius, float flockDistance) override;
	entt::entity CreateFlockAt(const map_coords::MapCoords& place, float domainRadius, float flockDistance) override;
	entt::entity CreateSpellAnimal(AnimalInfo type, glm::vec2 position, float heightAboveLand, uint16_t angle,
	                               PlayerNames owner, entt::entity flock, entt::entity spell) override;
	entt::entity CreateScriptFlock(int32_t id, glm::vec2 position, glm::vec2 home, float reach, float flockDistance) override;
	[[nodiscard]] entt::entity FindScriptFlock(int32_t id) const override;
	entt::entity CreateBird(AnimalInfo type, glm::vec2 position, uint32_t age, entt::entity flock) override;
	entt::entity CreateHunter(AnimalInfo type, glm::vec2 position, uint32_t age, entt::entity flock) override;
	entt::entity CreateScriptAnimal(AnimalInfo type, glm::vec2 position) override;
	entt::entity CreateStillAnimal(AnimalInfo type, glm::vec3 position, float heading, float scale) override;
	entt::entity CreatePuzzlePiece(AnimalInfo type, glm::ivec2 place, uint32_t age, std::optional<float> scale,
	                               entt::entity puzzle) override;
	uint16_t TurnPieceTowards(entt::entity entity, uint16_t angle) override;
	void MovePieceTo(entt::entity entity, glm::ivec2 place, float metresPerSecond) override;
	[[nodiscard]] bool PieceArrived(entt::entity entity) const override;
	void PutPiece(entt::entity entity, glm::ivec2 place) override;
	entt::entity CreateLoadedAnimal(const LoadedAnimal& loaded) override;
	entt::entity TempleFlock(entt::entity temple) override;
	void SetFlockTown(entt::entity flock, entt::entity town) override;
	entt::entity CreateGrazer(AnimalInfo type, glm::vec2 position, uint32_t age, entt::entity flock,
	                          entt::entity town) override;
	void JoinFlock(entt::entity entity, entt::entity flock) override;
	void LeaveFlock(entt::entity entity) override;
	bool SetScriptState(entt::entity entity, LivingStates state) override;
	void StartWandering(entt::entity animal) override;
	void ReleaseFromScript(entt::entity entity) override;
	void ScriptMoveTo(entt::entity entity, glm::vec2 point) override;
	bool SetScriptPlay(entt::entity entity, AnimId clip, uint32_t plays) override;
	[[nodiscard]] bool HasPlayedForScript(entt::entity entity) const override;
	[[nodiscard]] std::optional<uint8_t> FinalGameStateOf(entt::entity entity) const override;
	void SetScale(entt::entity animal, float scale) override;
	[[nodiscard]] float RadiusOf(entt::entity animal) const override;
	[[nodiscard]] glm::vec3 MovementOf(entt::entity animal) const override;
	void SetFlockCentre(entt::entity flock, glm::vec2 centre) override;
	void MoveFlockPlace(entt::entity flock, glm::ivec2 place) override;
	entt::entity SeparateIntoOwnFlock(entt::entity entity) override;
	void SendToSlaughter(entt::entity entity, glm::vec2 goal) override;
	[[nodiscard]] uint16_t SpeedOf(entt::entity entity) const override;
	void SetSpeedFromScript(entt::entity entity, float metresPerTurn) override;
	[[nodiscard]] float SpeedForScript(entt::entity entity) const override;
	void KillByEffect(entt::entity entity, glm::vec3 position) override;
	void SetDying(entt::entity entity) override;
	void StartDyingWithoutDeath(entt::entity entity) override;
	void IntoHand(entt::entity animal) override;
	void ExitFinalState(entt::entity animal) override;
	[[nodiscard]] entt::entity LeaderOf(entt::entity flock) const override;
	[[nodiscard]] std::vector<entt::entity> MembersOf(entt::entity flock) const override;
	[[nodiscard]] glm::vec2 GoalOf(entt::entity animal) const override;
	[[nodiscard]] float GoalHeightOf(entt::entity animal) const override;
	void SendBird(entt::entity bird, glm::vec2 goal, float height, bool leader) override;
	void SendWolf(entt::entity wolf, glm::vec2 start, glm::vec2 destination, float halfWidth) override;
	void StartFading(entt::entity animal) override;

	[[nodiscard]] bool IsAvailableForReaction(entt::entity entity) const override;
	bool SetupFleeFromObject(entt::entity entity, entt::entity object, Reaction reaction) override;
	bool SetupFleeFromPredator(entt::entity entity, entt::entity predator) override;
	[[nodiscard]] std::optional<uint8_t> TopGameStateOf(entt::entity entity) const override;
	bool SetupReactToFlyingObject(entt::entity entity, entt::entity object, float speed) override;
	void RememberStateBeforeReaction(entt::entity entity) override;
	void SetWanderBeforeReaction(entt::entity entity) override;
	bool SetupLookAtObject(entt::entity entity, entt::entity object) override;
	bool SetupGotoFood(entt::entity entity, entt::entity food) override;
	[[nodiscard]] uint32_t ReactToFoodPriority(entt::entity entity, entt::entity food, uint32_t tablePriority) const override;
	void StopReaction(entt::entity entity, bool resetState) override;

	[[nodiscard]] bool IsFrighteningToCreature(entt::entity animal) const override;
	[[nodiscard]] bool CanPlayerPickUp(entt::entity animal) const override;
	[[nodiscard]] std::optional<bool> BirdCanBePickedUpByCreature(entt::entity animal) const override;
	[[nodiscard]] bool CanBeStompedOnByCreature(entt::entity animal, float creatureHeight) const override;

	/// Where a hunter sees its prey: the map position of the prey. An animal has the altitude of its map position. Any
	/// other thing has the height of its body above the land under the body as the altitude.
	[[nodiscard]] static map_coords::MapCoords PreyPlaceOf(entt::entity prey);
	/// A wolf brings its prey down: the prey gets the mark, the life of a brought-down thing and the state Downed. The
	/// walk of a villager keeps its goal.
	void BringDown(entt::entity wolf, entt::entity prey);

private:
	// Moving
	/// Off to a goal at a height above the land there, in its kind's move state, into a final state once there
	void SetupMoveTo(components::Animal& animal, glm::vec2 goal, float goalHeight, components::AnimalState finalState);
	/// A goal in 16.16 map units must go to SetupMoveToFixed. Do not let it change to metres without a scale.
	// NOLINTNEXTLINE(modernize-use-equals-delete): the deleted overload stays beside the function that it guards
	void SetupMoveTo(components::Animal& animal, glm::ivec2 goal, float goalHeight,
	                 components::AnimalState finalState) = delete;
	/// The same with a goal in 16.16 map units
	void SetupMoveToFixed(components::Animal& animal, glm::ivec2 goal, float goalHeight, components::AnimalState finalState);
	/// Off to a goal on the land that it walks to round what is in its way, into a final state once there
	void SetupMoveRoundTo(entt::entity entity, components::Animal& animal, glm::vec2 goal, components::AnimalState finalState);
	/// The same with a goal in 16.16 map units. The goal keeps its height above the land, as the game keeps the whole goal
	void SetupMoveRoundToFixed(entt::entity entity, components::Animal& animal, glm::ivec2 goal,
	                           components::AnimalState finalState, float goalHeight = 0.0f);
	/// The walk round what is in its way ends: it takes the walk's place and way, and the walk's parts go
	static void EndWalkRound(entt::entity entity);
	/// A turn's move towards its goal, climbing or sinking towards its goal's height: whether it arrived
	bool MoveTo3D(components::Animal& animal);
	/// A turn's move towards its goal in the move to a place: the height above the land stays. Whether it arrived
	bool MoveToKeepingHeight(components::Animal& animal);
	/// The animal takes the move state when a move starts
	static void TakeMoveState(components::Animal& animal);
	/// It tilts into the turn it made
	static void Banked(components::Animal& animal, const animals::Turn& turn);
	/// A random map position between two distances of a centre that the animal can reach without circling, or the
	/// centre
	[[nodiscard]] glm::ivec2 RandomPos(const components::Animal& animal, glm::ivec2 centre, float inner, float outer) const;

	// The birds of a flock
	/// A land bird's leader gives its leg up once it has kept to it its kind's stay time: whether it did
	bool LeaderGivesUpLeg(entt::entity entity, components::Animal& animal);
	/// A bird's speed, which a land bird chooses its flying clip afresh for
	static void SetSpeed(components::Animal& animal, size_t speed);
	/// The temples' doves and bats, seen to every hundred turns
	void ProcessTempleBirds();
	void Bird(entt::entity entity, components::Animal& animal);
	void SpecialMoveToPos(entt::entity entity, components::Animal& animal);
	void DecideWhatToDo(entt::entity entity, components::Animal& animal);
	/// A leader's next leg, about where its flock was made
	void StartWander(entt::entity entity, components::Animal& animal);
	/// It joins a flock near it if it can, then it starts on a leg of its own in the way of its kind
	void InteractDecideWhatToDo(entt::entity entity, components::Animal& animal);
	/// A follower near its leader, then in formation
	void FollowFlock(entt::entity entity, components::Animal& animal);

	// The grazers
	void GrazerTurn(entt::entity entity, components::Animal& animal, components::Grazer& grazer);
	/// The turn of an animal of a puzzle game: it reacts to things and goes where its puzzle sends it
	void PuzzlePieceTurn(entt::entity entity, components::Animal& animal);
	/// The needs of an animal of each kind grow, and a young animal grows, in the states that see to the needs
	void NeedsTurn(entt::entity entity, components::Animal& animal);
	/// An animal lets go of its target when the target is gone or in the player's hand. Whether it let go
	bool DropTarget(entt::entity entity, components::Animal& animal);
	void GrazerDecide(entt::entity entity, components::Animal& animal, components::Grazer& grazer);
	/// Off wandering about its herd's leader, as far as its herd's reach
	void GrazerStartWander(entt::entity entity, components::Animal& animal);
	/// It keeps up with the flock that a script put it in: back into the flock's domain, or near its leader
	void GrazerMoveInFlock(entt::entity entity, components::Animal& animal);
	/// A straight step, steered afresh in each new cell; seeing to its needs first
	void GrazerWander(entt::entity entity, components::Animal& animal, components::Grazer& grazer);
	/// A straight step of a wanderer, steered afresh in each new cell
	void WanderStep(entt::entity entity, components::Animal& animal);
	/// Its needs: whether it set off to see to one
	bool ReactToGrazerNeeds(entt::entity entity, components::Animal& animal, components::Grazer& grazer);
	/// The leader takes the herd somewhere new once out of its reach or there its stay time: whether it did
	bool KeepLeaderWithinDomain(entt::entity entity, components::Animal& animal);
	/// A member too far from its leader goes back: whether it is busy with that
	bool KeepMemberWithinFlockArea(entt::entity entity, components::Animal& animal);
	/// A new straight step for a wanderer keeping within distances of a centre
	void SetNewWander(entt::entity entity, components::Animal& animal, std::optional<glm::ivec2> centre, int32_t inner,
	                  int32_t outer);
	[[nodiscard]] std::optional<glm::ivec2> LookForGrazeSpot(entt::entity entity, const components::Animal& animal) const;
	void GivesBirth(entt::entity entity, components::Animal& animal);
	/// A herd without a town merges with another of its kind nearby, the bigger keeping them all
	void MergeNearbyHerd(entt::entity entity, components::Animal& animal);
	/// A grazer's new speed, and its clip at that speed
	static void SetGrazerSpeed(components::Animal& animal, uint16_t speed);
	/// A turn's walk on the land towards its goal, straight through or round what is in its way: whether it arrived
	static bool GroundMoveTo(entt::entity entity, components::Animal& animal);
	/// Where its herd's leader is, an animal or a villager, or the herd's home with no leader
	[[nodiscard]] glm::ivec2 HerdPosOf(entt::entity flock) const;
	/// Whether a point is within the reach of an animal's herd's home: never for an animal with no herd
	[[nodiscard]] bool WithinDomain(const components::Animal& animal, glm::ivec2 point) const;
	[[nodiscard]] std::optional<animals::grazers::HerdSize> HerdSizeOf(const components::Animal& animal) const;
	[[nodiscard]] uint32_t AgeOf(const components::Animal& animal) const;
	/// Whether an animal sees to its needs before it does what its state does
	[[nodiscard]] static bool SeesToNeedsIn(components::AnimalState state);

	// Fleeing what it reacts to, for any animal on the land
	/// A turn of its flight or its watching; whether it was fleeing at all
	bool Flee(entt::entity entity, components::Animal& animal);
	/// A turn of a reaction that does not flee: it looks at a thing, or it goes to food. Whether it had such a reaction
	bool LookOrGoToFood(entt::entity entity, components::Animal& animal);
	/// It turns towards the thing of its reaction, or stops the reaction when the thing is too far
	void LookAtThing(entt::entity entity, components::Animal& animal);
	/// A step away from the hunter it fled, at its fleeing speed; it goes on fleeing the hunter as any other thing
	void FleeFromPredator(entt::entity entity, components::Animal& animal);
	/// It stops being frightened: the reaction is let go and it decides again
	void GiveUpReaction(entt::entity entity);
	/// How the thing an animal flees moves, in metres a turn: an animal or a walker by its step, a thing in the physics by
	/// its velocity
	[[nodiscard]] glm::vec3 FledThingMovement(entt::entity thing) const;
	/// The map position that an animal flees to from a thing, a step away, across the way of the thing when it moves. It
	/// takes random numbers only for a thing that moves. A position off the map gives no place
	[[nodiscard]] static std::optional<map_coords::MapCoords> FleePlace(entt::entity animal, entt::entity thing,
	                                                                    glm::vec3 movement);

	// The wild hunters
	void HunterTurn(entt::entity entity, components::Animal& animal, components::Hunter& hunter);
	/// A big cat or a wolf decides what to do, each kind by its own rules
	void HunterDecide(entt::entity entity, components::Animal& animal, components::Hunter& hunter);
	/// Its needs: whether it set off to see to one
	bool ReactToHunterNeeds(entt::entity entity, components::Animal& animal, components::Hunter& hunter);
	/// A wolf in its pack's lair: it rests, and late at night, when hungry, it goes out
	void HideInLair(entt::entity entity, components::Animal& animal, components::Hunter& hunter);
	/// Off to lie down about its flock's sleeping cell, or off wandering when it has none
	void SeekSleep(components::Animal& animal, std::optional<glm::ivec2> sleepingCell);
	/// The home of its flock moves by the rule of its kind, as when it lands or is made on its own
	void ChooseLair(entt::entity entity, components::Animal& animal);
	/// The hunt of a spell wolf or of a wild hunter, none for another animal
	[[nodiscard]] static components::HuntState* HuntOf(entt::entity hunter);
	/// The move of a hunter keeps the place of its prey as its target, which the turn near its goal measures to. An
	/// animal with no prey has no target
	static void KeepTarget(entt::entity entity, components::Animal& animal);
	/// A hunter that eats is hungry no more
	static void Fed(entt::entity hunter, components::Animal& animal);
	/// A wild hunter's speed by its place in its kind's speed group, and its clip at that speed. A spell wolf keeps its
	/// run
	static void SetHunterSpeed(entt::entity hunter, components::Animal& animal, size_t speed);

	// The wolves
	void Wolf(entt::entity entity, components::Animal& animal);
	/// Off to where it was sent, at its run
	void RunToFinalDestination(entt::entity wolf, components::Animal& animal);
	/// Running where it was sent, hunting when hungry, fading near there
	void WolfMoveToPos(entt::entity entity, components::Animal& animal);
	void WolfStartWander(entt::entity entity, components::Animal& animal);
	/// A hungry hunter chases the prey that it found, or looks for prey. Whether it set off
	bool ReactToFoodNeeds(entt::entity entity, components::Animal& animal);
	/// Whether the hunter can still chase the prey that it found. If not, it forgets the prey
	bool PreyStillValid(entt::entity entity, const components::Animal& animal);
	/// Whether a script lets the hunter take the prey: a prey under a script's control is only for a hunter that a script
	/// holds
	[[nodiscard]] bool ScriptAllowsHunt(entt::entity hunter, entt::entity prey) const;
	/// The first prey it meets searching the map cells about it, none for nothing
	[[nodiscard]] entt::entity FindPrey(entt::entity wolf, const components::Animal& animal);
	/// Whether a spell wolf leaves the thing alone: it dies, is dead or is down, or a hunter brought it down before. A wild
	/// hunter takes it
	[[nodiscard]] bool OutOfTheHunt(entt::entity prey) const;
	[[nodiscard]] bool IsHuntingTargetValid(entt::entity wolf, const components::Animal& animal, entt::entity prey) const;
	void SetupMoveToTarget(entt::entity wolf, components::Animal& animal, entt::entity prey);
	void Abandon(entt::entity wolf, components::Animal& animal);
	void Chase(entt::entity wolf, components::Animal& animal);
	void Pounce(entt::entity wolf, components::Animal& animal);
	void FinishPouncing(entt::entity wolf, components::Animal& animal, entt::entity prey);
	static void WaitForClip(components::Animal& animal, components::AnimalState next);
	void Eat(entt::entity wolf, components::Animal& animal);
	/// A turn of a state that every kind has: brought down, eaten or landed. Returns whether the animal was in one
	bool CommonStateTurn(entt::entity entity, components::Animal& animal);
	/// Brought down: it waits for its fall to end, then the hunter eats it
	static void Downed(components::Animal& animal);
	/// A turn of being eaten: when the count ends, the animal dies or gets up
	void BeingEatenTurn(entt::entity entity, components::Animal& animal);
	/// A turn of the state that plays a clip for a script: it counts one play, and waits for the end of the clip
	void ScriptPlayTurn(entt::entity entity, components::Animal& animal);
	/// Came down on the land: its flock gets a new home by its kind's rule, then it gets up
	void Landed(entt::entity entity, components::Animal& animal);
	/// It waits for the clip that it plays to end, then goes into the next state. The wait counts from the start of
	/// its state, when the clip started
	static void WaitForClipOfState(components::Animal& animal, components::AnimalState next);

	/// The miracles' animals fade out and go
	void ProcessFading();
	/// An animal goes, and leaves its flock
	void Remove(entt::entity animal);
	/// An animal that goes into the next state stops its reaction when the change ends the reaction. It keeps the new
	/// state
	void EndReactionForState(entt::entity entity, components::AnimalState next);
	/// A turn of a killed animal: falling dead, then lying dead its time before it goes
	void ProcessDeath(entt::entity entity, components::Animal& animal);
	/// The grey puff of smoke a dead body leaves as it goes
	void LeaveSmoke(entt::entity entity, const components::Animal& animal) const;
	/// A dying bird falls out of the sky through the physics
	void FallDying(entt::entity entity, const components::Animal& animal);
	/// An animal leaves its flock, which goes once empty
	void LeaveFlock(entt::entity entity, components::Animal& animal);

	/// How a script asks whether an animal has played: the rule of the game that the program plays
	animals::script_play::PlayedRule _playedRule {animals::script_play::PlayedRule::BackInScript};
	animals::script_play::NeedsRule _needsRule {animals::script_play::NeedsRule::EveryAnimal};
	/// The game's turn, and its clock at the last frame in milliseconds
	uint32_t _turn {0};
	/// How many flocks have been made, which orders them
	uint32_t _flocksMade {0};
	/// The game's screen refreshes, at which animals' clips held at their end play their sounds again
	ecs::clip_sound_player::RefreshPace _soundPace;

	/// What the threads need to pose one animal in a frame, and the clip sounds that its pose plays
	struct PoseJob
	{
		entt::entity entity {entt::null};
		components::Animal* animal {nullptr};
		const components::Transform* transform {nullptr};
		components::AnimalPose* pose {nullptr};
		/// The clip and the model, found by the main thread. The animal has no pose when they are null.
		const L3DAnim* clip {nullptr};
		const graphics::L3DMesh* model {nullptr};
		/// Whether the clip passed frames whose sounds can play, from its place before the frame
		bool sound {false};
		uint32_t soundPlace {0};
		uint32_t soundPlayed {0};
		glm::vec3 soundAt {0.0f};
	};
	/// The jobs of the last frame, kept for their memory
	std::vector<PoseJob> _poseJobs;
	/// The clips and the models that the animals of a frame use, each found in the resources one time
	resources::KeptHandles<L3DAnim> _keptClips;
	resources::KeptHandles<graphics::L3DMesh> _keptModels;
	/// The threads that pose the animals, made at the first frame
	std::unique_ptr<WorkerPool> _poseWorkers;
};

} // namespace openblack::ecs::systems
