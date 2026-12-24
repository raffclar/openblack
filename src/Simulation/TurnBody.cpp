/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TurnBody.h"

#include <cassert>
#include <cstdint>

#include <algorithm>
#include <chrono>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <spdlog/spdlog.h>

#include "3D/MapCoords.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/DualCameraModel.h"
#include "Camera/ScriptCameraModel.h"
#include "Common/GameRandom.h"
#include "ECS/GamePlayers.h"
#include "Sound/SoundRequestInterface.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Common/DrawTrace.h"
#endif
#include "Common/MachineClock.h"
#include "Common/MainThreadQueue.h"
#include "ECS/Archetypes/VillageLightArchetype.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingListPlace.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Villager.h"
#include "ECS/CreatureCarried.h"
#include "ECS/Dice.h"
#include "ECS/Map.h"
#include "ECS/OwnTemple.h"
#include "ECS/RealWeatherLand.h"
#include "ECS/Registry.h"
#include "ECS/ScriptSpotVisuals.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/ChimneySmokeSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindLogSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/CreaturePenSystemInterface.h"
#include "ECS/Systems/CreaturePhysiologySystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/CreatureWebPageSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/DolphinSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/FieldSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/FireflySystemInterface.h"
#include "ECS/Systems/FishFarmSystemInterface.h"
#include "ECS/Systems/FootpathSystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/GameEndSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/HandDemoSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HeartbeatSystemInterface.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/IntroSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/MistSystemInterface.h"
#include "ECS/Systems/MusicMoodSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PathfindingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PlaygroundTripSystemInterface.h"
#include "ECS/Systems/PuzzleGameSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/RealWeatherSystemInterface.h"
#include "ECS/Systems/RewardSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptControlSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "ECS/Systems/SharkSystemInterface.h"
#include "ECS/Systems/SimulationSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/SyncChecksumSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TempleDestructionSystemInterface.h"
#include "ECS/Systems/TempleExteriorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TipBubbleSystemInterface.h"
#include "ECS/Systems/TornadoSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/Systems/WalkPathSystemInterface.h"
#include "ECS/Systems/WaterCannonSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/Systems/WonderSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/VillagerAfterDeath.h"
#include "EngineConfig.h"
#include "LivingTurnOrder.h"
#include "Locator.h"
#include "MindFrameBudget.h"
#include "PlayerTurnOrder.h"
#include "Profiler.h"
#include "TurnStepTimes.h"

namespace openblack::simulation
{
namespace
{

/// The things made so far go into their map cells, as the game puts each thing in its cells as it makes it. The turn does this
/// after each step and each living thing's turn, so that a thing made there is in the cells before anything else looks.
void FileNewInMap()
{
	if (Locator::entitiesMap::has_value())
	{
		Locator::entitiesMap::value().FileNew();
	}
}

/// The temples of the player grow toward twice the share of the influence that the player had as its turn started. The
/// share has the power of the players before it in this turn, and the power of the others in the last turn. Then the
/// player notes its influence power, its running average and a sample of its history.
void NotePlayerInfluence(PlayerNames player)
{
	if (!Locator::influenceSystem::has_value() ||
	    (Locator::playerSystem::has_value() && !Locator::playerSystem::value().FindPlayer(player).has_value()))
	{
		return;
	}
	auto& influence = Locator::influenceSystem::value();
	if (Locator::templeExteriorSystem::has_value())
	{
		Locator::templeExteriorSystem::value().NoteSizeTarget(player, influence.RelativeInfluencePower(player));
	}
	influence.NoteInfluencePower(player);
}

/// The players from the player at the index first take their turns. With a budget, the turns stop before the next
/// player when the computer minds used the budget of the frame, and give the index of that player.
std::optional<size_t> PlayPlayerTurns(size_t first, MindFrameBudget* budget)
{
	// Each player takes its whole turn in the order of the players, the neutral player last, before the next player starts.
	// First its temple: one whose heart lost all its life moves on through its destruction, and a hurt heart beams. Then
	// each of its towns, in the order the player got them, takes its turn. Then its stones, its alignment, its computer
	// mind, the power of its tribes and its influence power. So the game's random numbers come in the same order as the
	// game draws them.
	if (first == 0 && Locator::templeDestructionSystem::has_value())
	{
		Locator::templeDestructionSystem::value().StartTurn();
	}
	auto& towns = Locator::townSystem::value();
	// The budget of the frame counts the time of each whole player turn, with its computer mind
	auto mark = budget != nullptr ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
	const auto players = ecs::game_players::All();
	const auto count = static_cast<size_t>(std::ranges::distance(players));
	// The players that ended their turns until now, in this turn
	auto played = first;
	return player_turn::PlayFrom(
	    players, first,
	    [&towns](PlayerNames player, player_turn::Part part) {
		    switch (part)
		    {
		    case player_turn::Part::Conditions:
			    // In a network game, the winning conditions that the world measures take their values before the player's turn
			    if (Locator::gameEndSystem::has_value())
			    {
				    Locator::gameEndSystem::value().MeasureConditions(player);
			    }
			    break;
		    case player_turn::Part::Temple:
			    if (Locator::templeDestructionSystem::has_value())
			    {
				    Locator::templeDestructionSystem::value().ProcessPlayerTurn(player);
			    }
			    break;
		    case player_turn::Part::Towns:
			    towns.ProcessPlayerTowns(player);
			    break;
		    case player_turn::Part::Stones:
			    // After its towns, the player's stones drop the travellers that changed to a different thing
			    if (Locator::teleportSystem::has_value())
			    {
				    Locator::teleportSystem::value().PlayerTurn(player);
			    }
			    break;
		    case player_turn::Part::Alignment:
			    // The waiting change of the player moves its alignment before its computer mind looks at the players
			    Locator::alignmentSystem::value().PlayerTurn(player);
			    break;
		    case player_turn::Part::Mind:
			    // The computer mind of the player, when a land script switched it on
			    if (Locator::computerPlayerSystem::has_value())
			    {
				    Locator::computerPlayerSystem::value().PlayerTurn(player);
			    }
			    break;
		    case player_turn::Part::Powers:
			    // The player's tribes give the player the most power that they gave it, at least 1
			    if (Locator::wonderSystem::has_value())
			    {
				    Locator::wonderSystem::value().PlayerTurn(player);
			    }
			    break;
		    case player_turn::Part::Influence:
			    NotePlayerInfluence(player);
			    // Then the advisors of this computer can see the hand of the player near the point under the cursor
			    if (Locator::guidanceSystem::has_value())
			    {
				    Locator::guidanceSystem::value().WatchPlayer(player);
			    }
			    break;
		    }
	    },
	    [budget, &mark, &played, count] {
		    if (budget == nullptr)
		    {
			    return false;
		    }
		    const auto now = std::chrono::steady_clock::now();
		    budget->AddMindTime(std::chrono::duration<float, std::milli>(now - std::exchange(mark, now)).count());
		    ++played;
		    return budget->StopsBefore(count - std::min(played, count));
	    });
}

/// The footpaths go round what came onto the map since the last time, and stop going round what left it. The game does
/// this as each thing comes onto the map or leaves it, so no walker after it sees the paths as they were.
void FootpathsCatchUp()
{
	if (Locator::footpathSystem::has_value())
	{
		Locator::footpathSystem::value().ProcessObstacleChanges();
	}
}

using LivingList = std::vector<living_turn::Living<entt::entity>>;

/// Add an entry for each kind of living thing that the entity is now. A creature that is not in the list (as the body
/// that the tattoo menu shows) is not part of the walk.
void AddLiving(const ecs::Registry& registry, entt::entity entity, LivingList& out)
{
	using namespace ecs::components;
	using living_turn::Kind;
	const auto& world = registry.Underlying();
	const auto* place = world.try_get<const LivingListPlace>(entity);
	const uint64_t made = place != nullptr ? place->made : 0;
	if (world.all_of<Villager>(entity))
	{
		out.push_back({.id = entity, .made = made, .kind = Kind::Villager});
	}
	if (world.all_of<Animal>(entity))
	{
		out.push_back({.id = entity, .made = made, .kind = Kind::Animal});
	}
	if (place != nullptr && world.all_of<Creature>(entity))
	{
		out.push_back({.id = entity, .made = made, .kind = Kind::Creature});
	}
}

/// The list of all the living things from a walk of the world, in the order of their turn
LivingList AllLivingInOrder(const ecs::Registry& registry)
{
	using namespace ecs::components;
	using living_turn::Kind;
	LivingList list;
	const auto add = [&registry, &list](entt::entity entity, Kind kind) {
		const auto* place = registry.TryGet<const LivingListPlace>(entity);
		list.push_back({.id = entity, .made = place != nullptr ? place->made : 0, .kind = kind});
	};
	registry.Each<const Villager>([&add](entt::entity entity, const Villager&) { add(entity, Kind::Villager); });
	registry.Each<const Animal>([&add](entt::entity entity, const Animal&) { add(entity, Kind::Animal); });
	// A creature that is not in the list (as the body that the tattoo menu shows) is not part of the walk
	registry.Each<const Creature, const LivingListPlace>(
	    [&add](entt::entity entity, const Creature&, const LivingListPlace&) { add(entity, Kind::Creature); });
	living_turn::NewestFirst(list);
	return list;
}

#ifndef NDEBUG
/// The debug builds make sure each turn that the kept list is the same as a walk of the world gives
bool SameLiving(const LivingList& kept, const LivingList& walked)
{
	return std::ranges::equal(
	    kept, walked, [](const auto& a, const auto& b) { return a.id == b.id && a.made == b.made && a.kind == b.kind; });
}
#endif

void PlayLivingTurn()
{
	using namespace ecs::components;
	using living_turn::Kind;

	auto& registry = Locator::entitiesRegistry::value();
	auto& profiler = Locator::profiler::value();
	// The list as the turn starts. A living thing made in the turn goes to the front of the list, which the walk has
	// passed, so its first turn is the next one. The list stays from turn to turn, and only the living things that
	// came, went or changed their place since the last turn move in it.
	auto& kept = registry.KeptLivingList();
	if (kept.resets != registry.GetResets() || kept.rebuild)
	{
		kept.list = AllLivingInOrder(registry);
		kept.resets = registry.GetResets();
		kept.rebuild = false;
	}
	else
	{
		living_turn::Refresh(kept.list, kept.changed,
		                     [&registry](entt::entity entity, LivingList& out) { AddLiving(registry, entity, out); });
	}
	kept.changed.clear();
	assert(SameLiving(kept.list, AllLivingInOrder(registry)));
	const auto& list = kept.list;

	// A creature that the turn made takes its first pose in its own turn. The blends of that pose are made first, on
	// the shared threads.
	Locator::creatureAnimationSystem::value().PrepareFirstPoses();
	auto& villagers = Locator::livingActionSystem::value();
	auto& animals = Locator::animalSystem::value();
	bool animalsTurn = false;
	{
		auto animalsBegin = profiler.BeginScoped(Profiler::Stage::AnimalsUpdate);
		animalsTurn = animals.BeginTurn();
	}
	{
		auto actions = profiler.BeginScoped(Profiler::Stage::LivingActionUpdate);
		auto& reactions = Locator::reactionSystem::value();
		living_turn::Walk(
		    std::span<const living_turn::Living<entt::entity>>(list),
		    [&list, &villagers, &animals, &reactions, animalsTurn](const living_turn::Living<entt::entity>& living) {
			    // At the start of its turn, it lets go of a reaction that is over
			    reactions.EndReactionIfOver(living.id);
			    if (living.kind == Kind::Creature)
			    {
				    // A creature does each step of its own turn, in the game's order
				    [[maybe_unused]] const auto place = &living - list.data();
				    [[maybe_unused]] const auto drawsBefore =
				        Locator::gameRandom::has_value() ? Locator::gameRandom::value().GetSyncedDraws() : 0;
				    // The leash step can end all of the turn of the creature, as for a tyke that goes to a teleport stone in
				    // Creature Isle
				    game_turn::PlayCreaturesTurn(
				        [&living](game_turn::Step step) {
					        PlayCreatureTurnStep(step, living.id);
					        FileNewInMap();
				        },
				        [&living](game_turn::Step step) {
					        const bool ended = step == game_turn::Step::Leashes && Locator::leashSystem::has_value() &&
					                           Locator::leashSystem::value().EndedTurnOf(living.id);
					        if (ended)
					        {
						        SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} does no more of its turn after its leash",
						                           entt::to_integral(living.id));
					        }
					        return ended;
				        });
				    SPDLOG_LOGGER_DEBUG(
				        spdlog::get("game"),
				        "Creature {} took its turn at place {} of {} in the list of the living: synced draws {} to {}",
				        entt::to_integral(living.id), place, list.size(), drawsBefore,
				        Locator::gameRandom::has_value() ? Locator::gameRandom::value().GetSyncedDraws() : 0);
			    }
			    else if (living.kind == Kind::Villager)
			    {
				    villagers.VillagerTurn(living.id);
			    }
			    else if (animalsTurn)
			    {
				    // The flocks fly and the wolves run and hunt
				    animals.AnimalTurn(living.id);
			    }
			    FileNewInMap();
			    // What it put down or took away changes the paths before the next one takes its turn
			    FootpathsCatchUp();
		    });
	}
	if (animalsTurn)
	{
		auto animalsEnd = profiler.BeginScoped(Profiler::Stage::AnimalsUpdate);
		animals.EndTurn();
	}
	// The souls of the dead that the frames have drawn to their ends go
	ecs::villager_after_death::AgeSouls();
}

} // namespace

void PlayCreatureTurnStep(game_turn::Step step, entt::entity creature)
{
	using game_turn::Step;
	auto& profiler = Locator::profiler::value();
	// A creature that left the game in an earlier step of its turn, as one that fizzed out, does no more of its turn
	if (!Locator::entitiesRegistry::value().Valid(creature))
	{
		return;
	}
	switch (step)
	{
	case Step::CreaturePens:
		// Its home is its temple's pen, and its body shows its size now, smaller in the pen so that it fits
		Locator::creaturePenSystem::value().CreatureTurn(creature);
		break;
	case Step::CreatureBreath:
		Locator::creatureAnimationSystem::value().BreathTurn(creature);
		break;
	case Step::Leashes:
	{
		// A taut leash pulls the creature to the hand before its body lives the turn and its mind thinks
		auto creatureLeash = profiler.BeginScoped(Profiler::Stage::CreatureLeashUpdate);
		Locator::leashSystem::value().CreatureTurn(creature);
		break;
	}
	case Step::CreatureMapMove:
	{
		// What it carries takes its place in the world, but not the place of its hand. The thing gets the map position
		// that the creature kept from its last turn.
		auto& registry = Locator::entitiesRegistry::value();
		ecs::creature_carried::FollowCarrier(registry, creature);
		// Then its map position and its map cell move to where its body stands, after its last turn and the pull of its
		// leash. Not when a hand holds it, when another creature carries it, or when its body is off the map. Other
		// things see it at this map position until its next turn.
		if (!registry.AllOf<ecs::components::InHand>(creature) &&
		    ecs::thing_map_place::TakeFromBody(registry, creature, registry.AllOf<ecs::components::HeldByCreature>(creature)) &&
		    Locator::entitiesMap::has_value())
		{
			Locator::entitiesMap::value().Moved(creature);
		}
		break;
	}
	case Step::CreatureMindStart:
	{
		// It forgets the things that went, and the move of its map position makes it look at the land
		auto creatureMind = profiler.BeginScoped(Profiler::Stage::CreatureMindUpdate);
		Locator::creatureMindSystem::value().MindTurnStart(creature);
		break;
	}
	case Step::CreaturePhysiology:
	{
		// It ages, grows, gets hungry, tired and thirsty, and heals while it sleeps
		auto creaturePhysiology = profiler.BeginScoped(Profiler::Stage::CreaturePhysiologyUpdate);
		Locator::creaturePhysiologySystem::value().CreatureTurn(creature);
		break;
	}
	case Step::CreatureMinds:
	{
		auto creatureMind = profiler.BeginScoped(Profiler::Stage::CreatureMindUpdate);
		Locator::creatureMindSystem::value().MindTurn(creature);
		break;
	}
	case Step::CreatureHelp:
		// The advisor tells of the player's creature: the messages that wait, and what the help watches of it
		if (Locator::creatureHelpSystem::has_value())
		{
			Locator::creatureHelpSystem::value().CreatureTurn(creature);
		}
		break;
	case Step::CreatureDesires:
	{
		auto creatureMind = profiler.BeginScoped(Profiler::Stage::CreatureMindUpdate);
		Locator::creatureMindSystem::value().DesiresTurn(creature);
		break;
	}
	case Step::CreaturePlans:
	{
		// It weighs its desires against what it could do about them, and changes what it does for a pressing plan
		auto creaturePlanner = profiler.BeginScoped(Profiler::Stage::CreaturePlannerUpdate);
		Locator::creatureMindSystem::value().PlanCreatureTurn(creature);
		break;
	}
	case Step::CreatureAgendas:
	{
		auto creatureMind = profiler.BeginScoped(Profiler::Stage::CreatureMindUpdate);
		Locator::creatureMindSystem::value().AgendaTurn(creature);
		break;
	}
	case Step::CreatureLearning:
	{
		// It learns from what the leash shows it, and from what it found of other creatures
		auto creatureLearning = profiler.BeginScoped(Profiler::Stage::CreatureLearningUpdate);
		Locator::creatureMindSystem::value().LearnCreatureTurn(creature);
		break;
	}
	case Step::CreatureLocomotion:
	{
		// It plans its route and walks, runs and turns
		auto creatureLocomotion = profiler.BeginScoped(Profiler::Stage::CreatureLocomotionUpdate);
		Locator::creatureLocomotionSystem::value().CreatureTurn(creature);
		break;
	}
	case Step::CreatureObjectActions:
	{
		// It walks up to the thing it acts on, and what it carries makes it stronger
		auto creatureObjectActions = profiler.BeginScoped(Profiler::Stage::CreatureObjectActionUpdate);
		Locator::creatureObjectActionSystem::value().CreatureTurn(creature);
		break;
	}
	case Step::CreatureFights:
	{
		// A fight starts, moves to its next stage or ends, and a creature that is knocked out comes round
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFightSystem::value().FightTurn(creature);
		break;
	}
	case Step::CreatureBodies:
		// Its body follows its fatness
		Locator::creatureAnimationSystem::value().BodyTurn(creature);
		break;
	case Step::CreatureFizz:
	{
		// It fizzes on out of sight or back in, after it acted
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFizzSystem::value().CreatureTurn(creature);
		break;
	}
	case Step::CreatureSkin:
		// Its marks heal
		Locator::creatureSkinSystem::value().CreatureTurn(creature);
		break;
	case Step::CreatureMorph:
		// The shape that its body is drawn with follows its alignment, fatness and strength
		Locator::creatureAnimationSystem::value().MorphTurn(creature);
		break;
	case Step::CreatureMotes:
		Locator::creatureAnimationSystem::value().MotesTurn(creature);
		break;
	case Step::CreatureBlood:
	{
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFightSystem::value().BloodTurn(creature);
		break;
	}
	case Step::CreatureSway:
		Locator::creatureAnimationSystem::value().SwayTurn(creature);
		break;
	case Step::CreatureBodyActions:
	{
		// What it does with things plays on its body by the time of the turn
		auto creatureObjectActions = profiler.BeginScoped(Profiler::Stage::CreatureObjectActionUpdate);
		Locator::creatureObjectActionSystem::value().ActionTurn(creature);
		break;
	}
	case Step::CreatureFightMoves:
	{
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFightSystem::value().MovesTurn(creature);
		break;
	}
	case Step::CreaturePoses:
	{
		// At the end of its body's turn it takes its pose, and each frame draws its body between the last two
		auto turnPose = profiler.BeginScoped(Profiler::Stage::CreatureTurnPose);
		Locator::creatureAnimationSystem::value().EndPoseTurn(creature);
		break;
	}
	case Step::CreatureHandMoments:
	{
		// Its body knocks about what it hits, and its hands take hold of and let go of things where the pose put them
		auto creatureObjectActions = profiler.BeginScoped(Profiler::Stage::CreatureObjectActionUpdate);
		Locator::creatureObjectActionSystem::value().AfterPoseTurn(creature);
		break;
	}
	case Step::CreatureCarryOver:
		// It is written to its files as it lives, and a creature from what a last land kept sparkles into sight
		Locator::creatureCarryOverSystem::value().CreatureTurn(creature);
		break;
	case Step::CreatureWebPage:
		// The game can take a picture of the player's creature for its web page
		if (Locator::creatureWebPageSystem::has_value())
		{
			Locator::creatureWebPageSystem::value().CreatureTurn(creature);
		}
		break;
	case Step::CreatureFightStamina:
	{
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFightSystem::value().StaminaTurn(creature);
		break;
	}
	case Step::CreatureAlignment:
		// Its plan moves its alignment
		Locator::alignmentSystem::value().CreatureTurn(creature);
		break;
	default:
		// Not a step of a creature's own turn
		break;
	}
}

namespace
{
/// Tests: the temple of the player starts its destruction, as when its heart loses the last of its life
void StartTempleLoss(PlayerNames player)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto own = ecs::own_temple::Of(registry, player);
	const auto temple = own != entt::null ? std::optional(own) : std::nullopt;
	if (temple.has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Test: the temple of player {} starts its destruction at turn {}",
		                   static_cast<int>(player), Locator::time::value().GetTurn());
		Locator::templeDestructionSystem::value().Start(*temple);
	}
}

/// The players' step of the turn, from the player at the index first. It gives the index of the next player when the
/// budget stops the step between two players.
std::optional<size_t> PlayPlayersStep(size_t first, MindFrameBudget* budget)
{
	// Tests: the temple of a player starts its destruction at a turn, on every computer with the same switch
	const auto turn = Locator::time::value().GetTurn();
	if (const auto& loss = Locator::simulation::value().GetSettings().templeLoss;
	    first == 0 && loss.has_value() && loss->turn == turn && Locator::templeDestructionSystem::has_value())
	{
		// The neutral player has no temple. A loss with no range has the player as its last player.
		const auto lastPlayer = std::max(loss->player, loss->lastPlayer);
		for (auto player = loss->player; player <= lastPlayer; ++player)
		{
			if (static_cast<PlayerNames>(player) != PlayerNames::NEUTRAL)
			{
				StartTempleLoss(static_cast<PlayerNames>(player));
			}
		}
	}
	return PlayPlayerTurns(first, budget);
}
} // namespace

void PlayTurnStep(game_turn::Step step, TurnViewInterface& view)
{
	using game_turn::Step;
	auto& clock = Locator::time::value();
	// A script can move the camera in its turn, so the steps after the scripts hear and measure from where it is now
	const auto cameraPosition = Locator::camera::value().GetOrigin();
	auto& profiler = Locator::profiler::value();
	const auto turn = clock.GetTurn();

	// The full turn, from the players' commands on, measures the influence from where the hands were at the turn, not
	// from where this computer shows its hand now
	if (step == game_turn::k_TurnHandsInfluenceStart || step == game_turn::k_TurnHandsInfluenceEnd)
	{
		Locator::influenceSystem::value().SetInGameTurn(game_turn::MeasuresInfluenceFromTurnHands(step));
	}

	switch (step)
	{
	case Step::DrawnPlaces:
		Locator::animalSystem::value().ShowTurnEnd();
		// The creatures that walk go back to where their last turn took them, with the clips of that turn's end, and what
		// they hold goes back into their hands as their last turn posed them
		Locator::creatureLocomotionSystem::value().ShowTurnEnds();
		// A creature that came into the world since the last turn gets its skeleton and its first pose before the turn
		Locator::creatureAnimationSystem::value().ShapeBodies();
		Locator::creatureObjectActionSystem::value().ShowHeldAtTurnEnd();
		// What the god's hand holds goes to where the last report put the hand
		if (Locator::handGrabSystem::has_value())
		{
			Locator::handGrabSystem::value().PlaceHeldForTurn();
		}
		// A miracle's pile has no height of its own, so the turn sees it on the land as the land is now
		if (Locator::miracleFxSystem::has_value())
		{
			Locator::miracleFxSystem::value().PlacePilesOnLand();
		}
		break;
	case Step::PlayerCommands:
		// The world does the commands that the players sent
		Locator::playerCommandSystem::value().RunSent(turn);
		// The instant saves that the scripts asked for come with the commands of this computer
		if (Locator::saveGameSystem::has_value())
		{
			Locator::saveGameSystem::value().DoSentSlotSaves();
		}
		break;
	case Step::CreatureFirstBlends:
		// The threads make the blends of the first poses while the next steps play
		Locator::creatureAnimationSystem::value().StartFirstBlends();
		break;
	case Step::HandStillness:
		// The player's input comes first in the turn: the game counts the turns that the hand stays in one place
		Locator::handSystem::value().ProcessTurn();
		break;
	case Step::VirtualInfluence:
		// Each god in the order of the players. The god's hand keeps a share of the god's influence past the border, from
		// where the hand was at the turn. Then the scoop of the hand continues with that share, or stops.
		for (const auto god : ecs::game_players::Gods())
		{
			Locator::influenceSystem::value().ProcessVirtualInfluence(god, turn);
			if (Locator::handGrabSystem::has_value())
			{
				Locator::handGrabSystem::value().LockTurn(god);
			}
		}
		break;
	case Step::HandInterface:
		// The hand's own work of the turn, as of each frame. The commands that it sends go to a later turn.
		if (Locator::handGrabSystem::has_value())
		{
			Locator::handGrabSystem::value().InterfaceTurn(machine_clock::Ticks(), turn);
		}
		// Then the gestures of this computer's hand take the places of the pointer that came, and look at the path
		view.PlayViewStep(step, cameraPosition);
		// A miracle locked on in the hand sends its cast again while the button stays down
		if (Locator::magicSystem::has_value())
		{
			Locator::magicSystem::value().InterfaceTurn();
		}
		// The held creature looks at the hand that its player reported
		if (Locator::creatureHandSystem::has_value() && Locator::handSystem::has_value())
		{
			Locator::creatureHandSystem::value().LookAtReportedHand();
		}
		break;
	case Step::TurnCheering:
		// The view does this step
		view.PlayViewStep(step, cameraPosition);
		break;
	case Step::Clock:
		clock.StartTurn();
		break;
	case Step::ReactionClock:
		Locator::reactionSystem::value().StartTurn();
		break;
	case Step::TurnStartPlaces:
		// The villagers are drawn gliding through the turn from where they stand as it begins
		Locator::livingActionSystem::value().StartTurnPlaces();
		break;
	case Step::InfluenceTurnStart:
		// The turn fixes the reach of each citadel that has no reach yet, on every computer in the same order
		Locator::influenceSystem::value().FixCitadelReaches();
		break;
	case Step::Sharks:
		// Each shark's turn starts where it is
		Locator::sharkSystem::value().ProcessTurn();
		break;
	case Step::Moon:
		// The moon stands where the clock of the turn's start puts it, until the next turn
		Locator::skyClockSystem::value().PlaceMoon();
		break;
	case Step::Storms:
		if (Locator::weatherSystem::has_value())
		{
			Locator::weatherSystem::value().ProcessStorms(turn);
		}
		break;
	case Step::Snow:
		// The storms that took their step and snow lay it on the land, and it melts
		if (Locator::weatherSystem::has_value())
		{
			Locator::snowSystem::value().ProcessTurn(Locator::weatherSystem::value().GetSteppedStorms());
		}
		break;
	case Step::InfluenceRings:
		// The rings of influence on things move to their things, before the players ask about influence
		Locator::influenceSystem::value().ProcessRings();
		break;
	case Step::Players:
		// The players take their turns, each its temple and then its towns
		std::ignore = PlayPlayersStep(0, nullptr);
		break;
	case Step::ComputerPlayers:
		// The minds took their turns in the turns of their players. Here the computer minds give the report of their times.
		if (Locator::computerPlayerSystem::has_value())
		{
			Locator::computerPlayerSystem::value().ProcessTurn();
		}
		break;
	case Step::Influence:
		// How far the players' influence reaches, and its border
		Locator::influenceSystem::value().ProcessTurn(turn);
		break;
	case Step::PlayerStatistics:
		// The players' statistics take in their towns, influence and creature as the turn goes
		player_statistics::ProcessTurn(turn);
		break;
	case Step::Heartbeats:
		// The players' hearts beat on, quicker the more their people are in danger
		if (Locator::heartbeatSystem::has_value())
		{
			Locator::heartbeatSystem::value().ProcessTurn(turn);
		}
		break;
	case Step::TempleLooks:
		// The temples' outsides follow their players' alignments
		Locator::templeExteriorSystem::value().UpdateTurn();
		break;
	case Step::WorshipSiteLooks:
		// And their worship sites wear their looks
		if (Locator::worshipSiteSystem::has_value())
		{
			Locator::worshipSiteSystem::value().UpdateTurn();
		}
		break;
	case Step::GameConditions:
		// At the first turn of a network game, each god gets the winning conditions of the game
		if (Locator::gameEndSystem::has_value())
		{
			Locator::gameEndSystem::value().GiveConditions();
		}
		break;
	case Step::GameEnd:
		// A god with no temple is out of a skirmish or a network game, and the game is decided when one god is left
		if (Locator::gameEndSystem::has_value())
		{
			Locator::gameEndSystem::value().ProcessTurn(turn);
		}
		break;
	case Step::PlayerAlignment:
		// The players moved their alignments in their own turns. Here the camera takes the alignment of the player of most
		// influence where the player of this computer last reported its camera.
		Locator::alignmentSystem::value().UpdatePlayersTurn();
		break;
	case Step::VillageTotems:
		// A town totem goes with its town centre, and a totem that arrives at its share rings the village bell. The totems
		// ease by the clock of this computer, as the game does. The ease and the bell are only for the look and the sound.
		Locator::villageTotemSystem::value().ProcessTurn(static_cast<uint32_t>(clock.GetElapsedTime().count()));
		break;
	case Step::TownFlags:
		Locator::townDesireSystem::value().ProcessFlags();
		break;
	case Step::ChimneySmoke:
		Locator::chimneySmokeSystem::value().ProcessTurn();
		break;
	case Step::Dances:
		Locator::danceSystem::value().ProcessTurn();
		break;
	case Step::Fields:
		// The crops in the fields grow
		Locator::fieldSystem::value().ProcessTurn(turn);
		break;
	case Step::FishFarms:
		// The fish come back to the fish farms
		Locator::fishFarmSystem::value().ProcessTurn(turn);
		break;
	case Step::WalkPaths:
		// The things that the scripts walk along tracks move on
		Locator::walkPathSystem::value().ProcessTurn();
		break;
	case Step::WaterCannons:
		Locator::waterCannonSystem::value().ProcessTurn();
		break;
	case Step::Dolphins:
		Locator::dolphinSystem::value().ProcessTurn();
		break;
	case Step::Mists:
		// The mists that a script fades take a step of their size and their alpha
		if (Locator::mistSystem::has_value())
		{
			Locator::mistSystem::value().ProcessTurn();
		}
		break;
	case Step::PuzzleGames:
		// Each puzzle game that the player has not solved puts back its pieces that moved and tests for a solution
		if (Locator::puzzleGameSystem::has_value())
		{
			Locator::puzzleGameSystem::value().ProcessTurn();
		}
		break;
	case Step::Dice:
		// The base game has no dice, so nothing occurs there
		if (Locator::dynamicsSystem::has_value())
		{
			ecs::dice::ProcessTurn(Locator::entitiesRegistry::value(), Locator::dynamicsSystem::value());
		}
		break;
	case Step::Footpaths:
		// The footpaths that the game finds between things take a few more steps, and it lays those that it found
		if (Locator::footpathSystem::has_value())
		{
			Locator::footpathSystem::value().ProcessTurn();
		}
		break;
	case Step::ForestGrowth:
		// The forests' growing trees grow, faster in the rain, and the forests spread
		Locator::forestSystem::value().GrowForests();
		break;
	case Step::CreaturesTurnStart:
		// The parts of the creatures' turns that are not for one creature: the turns that the bodies live, the share of
		// the route search steps, the posts of the leashes, the feedback that reaches the minds, and what creatures that
		// are gone held
		Locator::creaturePhysiologySystem::value().BeginTurn();
		Locator::creatureLocomotionSystem::value().ShareSearchSteps();
		Locator::leashSystem::value().BeginTurn();
		Locator::creatureMindSystem::value().BeginTurn();
		Locator::creatureObjectActionSystem::value().BeginTurn();
		break;
	case Step::CreatureMapMove:
	case Step::CreatureMindStart:
	case Step::CreaturePhysiology:
	case Step::CreaturePens:
	case Step::CreatureBreath:
	case Step::CreatureBodies:
	case Step::CreatureSkin:
	case Step::Leashes:
	case Step::CreatureMinds:
	case Step::CreatureDesires:
	case Step::CreaturePlans:
	case Step::CreatureAgendas:
	case Step::CreatureLearning:
	case Step::CreatureLocomotion:
	case Step::CreatureObjectActions:
	case Step::CreatureFights:
	case Step::CreatureFizz:
	case Step::CreatureHelp:
	case Step::CreatureMorph:
	case Step::CreatureMotes:
	case Step::CreatureBlood:
	case Step::CreatureSway:
	case Step::CreatureBodyActions:
	case Step::CreatureFightMoves:
	case Step::CreatureFightStamina:
	case Step::CreaturePoses:
	case Step::CreatureHandMoments:
	case Step::CreatureWebPage:
	case Step::CreatureCarryOver:
	case Step::CreatureAlignment:
		// Each creature does these steps in its own turn (see PlayCreatureTurnStep)
		break;
	case Step::Living:
		PlayLivingTurn();
		break;
	case Step::Fires:
		// The game burns its fires here, after the living and before the miracles and the scripts. A fire that a later
		// step lights in this turn waits for the next turn before it burns.
		if (Locator::fireSystem::has_value())
		{
			auto fire = profiler.BeginScoped(Profiler::Stage::FireUpdate);
			Locator::fireSystem::value().MarkBurnPoint();
			// What is hot burns, cools and spreads, and the villagers near it react
			Locator::fireSystem::value().ProcessTurn();
		}
		break;
	case Step::Reactions:
	{
		// What the miracles and other events made the living react to: belief for the villagers' towns, and the
		// creatures that the events impressed
		auto reactions = profiler.BeginScoped(Profiler::Stage::ReactionsUpdate);
		Locator::reactionSystem::value().ProcessTurn();
		break;
	}
	case Step::Teleports:
	{
		// The teleport stones: the passers-by turn aside into them and jump between them
		auto teleport = profiler.BeginScoped(Profiler::Stage::TeleportUpdate);
		Locator::teleportSystem::value().ProcessTurn();
		break;
	}
	case Step::WorshipChants:
		// The worship sites charge their icons and keep what their dancers chant, before the miracles pay their upkeep
		if (Locator::worshipSiteSystem::has_value())
		{
			Locator::worshipSiteSystem::value().ProcessChants();
		}
		break;
	case Step::Miracles:
	{
		// The dispensers, then each miracle's upkeep, its own particle effect and what that effect tells it
		auto magic = profiler.BeginScoped(Profiler::Stage::MagicUpdate);
		Locator::magicSystem::value().ProcessTurn();
		break;
	}
	case Step::Shields:
	{
		// The shields' objects: the spiritual shields' marks, the physical shields' domes, and the people who shelter
		auto shields = profiler.BeginScoped(Profiler::Stage::MagicShieldsUpdate);
		Locator::magicShieldSystem::value().ProcessTurn();
		break;
	}
	case Step::MiracleForests:
	{
		// The forest miracles' forests grow or wither
		auto forests = profiler.BeginScoped(Profiler::Stage::ForestsUpdate);
		Locator::forestSystem::value().ProcessTurn();
		break;
	}
	case Step::Particles:
	{
		// The particle effects that no miracle owns take a step, and the spot visuals count down
		auto particles = profiler.BeginScoped(Profiler::Stage::ParticlesUpdate);
		Locator::particleRuleSystem::value().ProcessTurn();
		// A visual that a script holds as a thing takes its thing with it when it ends. The record of the simulation
		// tells which visuals still run.
		if (Locator::effectRequestSystem::has_value() && Locator::entitiesRegistry::has_value())
		{
			const auto& effects = Locator::effectRequestSystem::value();
			ecs::script_spot_visuals::RemoveEnded(Locator::entitiesRegistry::value(),
			                                      [&effects](uint32_t effect) { return effects.IsRunning(effect); });
		}
		break;
	}
	case Step::Tornadoes:
	{
		// A tornado lets go of what it carried and threw once its particle has gone
		auto tornado = profiler.BeginScoped(Profiler::Stage::TornadoUpdate);
		Locator::tornadoSystem::value().ProcessTurn();
		break;
	}
	case Step::Fireflies:
		// The fireflies come out at nightfall and go home at dawn, by the time of day at the start of the turn
		if (Locator::fireflySystem::has_value())
		{
			Locator::fireflySystem::value().ProcessTurn();
		}
		break;
	case Step::Physics:
		// Then the physics, after the living, the fires, the reactions, the miracles and the particles. A body that any
		// of them sets in motion in this turn flies in this turn: it flies, collides and comes to rest.
		if (Locator::dynamicsSystem::has_value())
		{
			auto physics = profiler.BeginScoped(Profiler::Stage::PhysicsUpdate);
			Locator::dynamicsSystem::value().ProcessTurn();
		}
		break;
	case Step::Vortices:
		// The vortices between the lands open, close and make the ground level under them
		if (Locator::vortexSystem::has_value())
		{
			Locator::vortexSystem::value().ProcessTurn();
		}
		break;
	case Step::HandDemo:
		if (Locator::handDemoSystem::has_value())
		{
			Locator::handDemoSystem::value().ProcessTurn();
		}
		break;
	case Step::IntroLift:
		if (Locator::introSystem::has_value())
		{
			Locator::introSystem::value().ProcessTurn(
			    static_cast<uint32_t>(ecs::systems::TimeSystemInterface::k_TurnDuration.count()));
		}
		break;
	case Step::ScriptVoices:
		// The scripts' clock moves on by the turn's time, and the clicks of the frames since the last turn reach the
		// dialogue
		if (Locator::helpTextSystem::has_value())
		{
			Locator::helpTextSystem::value().ProcessTurn(
			    static_cast<uint32_t>(ecs::systems::TimeSystemInterface::k_TurnDuration.count()));
		}
		break;
	case Step::ScriptCountdown:
		// The scripts' countdown timer counts down, also in a turn where the scripts do not run
		Locator::scriptControlSystem::value().ProcessTurn();
		break;
	case Step::Scripts:
		// The scripts see the world after its turn
		Locator::vm::value().LookIn(lhvm::ScriptType::All);
		break;
	case Step::ScriptObjects:
		// Every object that the scripts do not hold in a variable now lets go of its place in their table
		Locator::scriptObjects::value().ReleaseUnreferenced();
		break;
	case Step::ScriptFade:
		// The scripts' fade moves on with their turn
		Locator::cinematicDirectorSystem::value().ProcessTurn();
		break;
	case Step::Advisors:
		// The advisors follow what they point at and look at
		Locator::advisorSystem::value().ProcessTurn();
		break;
	case Step::HandToolTips:
		// The view does this step
		view.PlayViewStep(step, cameraPosition);
		break;
	case Step::Banter:
		// The advisors banter when the player has had no help for a while
		if (Locator::helpMessageSystem::has_value())
		{
			Locator::helpMessageSystem::value().ProcessTurn();
		}
		break;
	case Step::HelpProfile:
		// The help's count of what the players did moves on a turn. It reads the view of the camera from the last report,
		// which is a command, so a game server does it too.
		if (Locator::helpProfileSystem::has_value())
		{
			Locator::helpProfileSystem::value().ProcessTurn();
		}
		break;
	case Step::TipBubble:
		// The help's tip bubble stays while its sign shows
		if (Locator::tipBubbleSystem::has_value())
		{
			Locator::tipBubbleSystem::value().ProcessTurn();
		}
		break;
	case Step::TimeOfDay:
		// The time of day moves on
		Locator::skyClockSystem::value().ProcessTurn();
		break;
	case Step::WeatherThings:
		// The weather things follow their storms, which the wind blows along if it can
		if (Locator::weatherSystem::has_value())
		{
			Locator::weatherSystem::value().ProcessWeatherThings();
		}
		break;
	case Step::CameraBookmarks:
		// The camera's bookmarks on things move with their things, and the camera flies again to the bookmark that it follows
		Locator::cameraBookmarkSystem::value().ProcessTurn();
		break;
	case Step::ScriptHighlights:
		// The scrolls and signs of the scripts pulse and find what they stand on. The signs whose tips the player read
		// start.
		if (Locator::scriptHighlightSystem::has_value())
		{
			Locator::scriptHighlightSystem::value().ProcessTurn();
		}
		break;
	case Step::Climates:
		if (Locator::weatherSystem::has_value())
		{
			Locator::weatherSystem::value().ProcessClimates(turn);
		}
		break;
	case Step::BeliefGained:
		// The towns add the belief that they gained in each player. The view shows the sum to the player at this computer.
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().TownGainsTurn(turn);
		}
		// The same step checks the belief in each player over all the towns for its highest and lowest
		player_statistics::CheckBelief(turn);
		view.PlayViewStep(step, cameraPosition);
		break;
	case Step::LosingBelief:
		if (Locator::guidanceSystem::has_value())
		{
			Locator::guidanceSystem::value().LosingBeliefTurn();
		}
		break;
	case Step::HeldThing:
		// What the hand holds stays where the hand is for the game, and the hand lets go of it once it is gone
		if (Locator::handGrabSystem::has_value())
		{
			Locator::handGrabSystem::value().ProcessTurn();
		}
		break;
	case Step::PlayerSparkles:
		// The view does this step
		view.PlayViewStep(step, cameraPosition);
		break;
	case Step::Rewards:
		// A reward chest that fell to the ground goes into the map's cells, and the chests from the sky fall
		if (Locator::rewardSystem::has_value())
		{
			Locator::rewardSystem::value().ProcessTurn();
		}
		break;
	case Step::Guidance:
		// The advisors' guidance: a new land's first stamps, and a look at the moon at night
		if (Locator::guidanceSystem::has_value())
		{
			Locator::guidanceSystem::value().ProcessTurn();
		}
		// What the player sent in the chat since the last turn makes the advisors of this computer speak
		if (Locator::chatSystem::has_value())
		{
			Locator::chatSystem::value().ProcessTurn();
		}
		break;
	case Step::CameraChecks:
		// A script's two-thing camera lets go of a thing that has gone
		if (auto* scriptCamera = Locator::scriptControlSystem::value().GetScriptCamera(Locator::camera::value());
		    scriptCamera != nullptr)
		{
			scriptCamera->LetGoOfGoneThings();
		}
		// A two-thing camera with no script camera under it does the same. With none left, the camera below continues.
		dual_camera::LetGoOfGoneThings(Locator::camera::value());
		// The camera of a dance that ended, or whose dance went, gives the camera back
		if (Locator::danceSystem::has_value())
		{
			Locator::danceSystem::value().CheckCamera();
		}
		// The camera path of a miracle whose animation came to its end, or whose atom went, gives the camera back
		if (Locator::cameraPathSystem::has_value())
		{
			Locator::cameraPathSystem::value().CheckPlaced();
		}
		break;
	case Step::BuildingPieces:
		// The pieces broken off buildings count down their time, and go when it runs out
		if (Locator::buildingDamageSystem::has_value())
		{
			Locator::buildingDamageSystem::value().ProcessTurn();
		}
		break;
	case Step::MusicMoods:
		// The music moods look at the custom music that plays
		if (Locator::musicMoodSystem::has_value())
		{
			Locator::musicMoodSystem::value().UpdateOnGameTurn(false);
		}
		break;
	case Step::PlaygroundLesson:
		if (Locator::playgroundTripSystem::has_value())
		{
			Locator::playgroundTripSystem::value().EndTurn();
		}
		break;
	case Step::SoundTags:
		// The objects' looping sounds start again where they stopped, within reach of where the game hears them from
		// A computer with no audio does only the synced part, and it has no place that hears the sounds
		Locator::soundTagSystem::value().ProcessTurn(
		    Locator::sounds::has_value() ? Locator::sounds::value().GetListener().origin : glm::vec3(0.0f));
		break;
	case Step::Ambience:
		// The view does this step
		view.PlayViewStep(step, cameraPosition);
		break;
	case Step::ScriptMusic:
		// The scripts' music plays for the time of the turn, on every computer and on the server
		if (Locator::scriptMusicSystem::has_value())
		{
			Locator::scriptMusicSystem::value().ProcessTurn();
		}
		break;
	case Step::Music:
		// The view does this step
		view.PlayViewStep(step, cameraPosition);
		break;
	case Step::Autosave:
		// At the end of the turn the game autosaves when an autosave is due
		if (Locator::saveGameSystem::has_value())
		{
			Locator::saveGameSystem::value().EndTurn();
		}
		break;
	case Step::GameOver:
		// Once the whole turn is over, the local player whose temple the enemy destroys has lost
		if (Locator::templeDestructionSystem::has_value())
		{
			Locator::templeDestructionSystem::value().EndTurn();
		}
		break;
	case Step::GlobalStatistics:
		// The input of the turn can stop the clock, and then the figures change on a shorter period
		player_statistics::ProcessGlobalTurn(turn, clock.IsPaused() || clock.IsHeld(), view.FrameRate());
		break;
	case Step::RealWeather:
		// After the turn of the game, the real-world weather that came changes the weather of the land
		if (Locator::realWeatherSystem::has_value())
		{
			ecs::RealWeatherLand land;
			Locator::realWeatherSystem::value().ProcessTurn(land);
		}
		break;
	case Step::WalkerLookahead:
		// Then one walker that came up against water, the land's edge or a fence tries its walk both ways round
		Locator::pathfindingSystem::value().ProcessLookahead();
		break;
	case Step::CreatureShapes:
		// A creature that has no skeleton or no pose yet gets them, so that the frames have a body to draw
		Locator::creatureAnimationSystem::value().ShapeBodies();
		break;
	case Step::LanternLights:
		// The light of a street lantern goes in the turn that removed the lantern, on each computer at the same turn
		ecs::archetypes::VillageLightArchetype::DestroyOwnerless();
		break;
	case Step::MapCellsAtTurnEnd:
		// The things that the turn made go into the map's cells, so that the frames find them there and file nothing
		Locator::entitiesMap::value().FileNew();
		break;
	case Step::InfluenceTurnEnd:
		// The end of the turn fixes the reach of a citadel that the turn made
		Locator::influenceSystem::value().FixCitadelReaches();
		break;
	case Step::SyncChecksum:
	{
		// When a network game asks for it, the checksum of the synced world as this turn left it
		auto checksum = profiler.BeginScoped(Profiler::Stage::SyncChecksum);
		Locator::syncChecksumSystem::value().ProcessTurn();
		break;
	}
	case Step::RunRecord:
		// A tool that records the run reads the world as the turn left it. The turn count moved on at the start of the
		// turn, so the number is the turn after this one.
		Locator::simulation::value().TurnEnded(clock.GetTurn());
		// The developer view of the creature minds reads the minds that it watches. It changes nothing in the world.
		if (Locator::creatureMindLog::has_value())
		{
			Locator::creatureMindLog::value().TurnEnded(Locator::entitiesRegistry::value(), clock.GetTurn());
		}
		break;
	case Step::_Count:
		break;
	}
}

namespace
{
/// Does the steps of a turn from the place where it is. With a budget, the turn can stop between two players of its
/// players' step. Then it gives the turn that waits to continue.
std::optional<SplitTurn> PlayTurnPart(TurnViewInterface& view, SplitTurn turn, MindFrameBudget* budget)
{
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	// The draw trace and the recent draws give each synced draw of the turn the number of the turn, also in each part of
	// a split turn
	auto* generator = Locator::gameRandom::has_value() ? &Locator::gameRandom::value() : nullptr;
	const draw_trace::TurnScope traceTurn(generator != nullptr ? generator->GetDrawTrace() : nullptr, turn.number,
	                                      generator != nullptr ? generator->GetRecentDraws() : nullptr);
#endif
	// The queue of the main thread knows the step, so that the check of the turn's calls can name it
	auto* queue = Locator::mainThreadQueue::has_value() ? &Locator::mainThreadQueue::value() : nullptr;
	// A developer switch logs the time of each step of a turn that takes a long time
	const auto stepTimesFrom = Locator::config::has_value() ? Locator::config::value().turnStepTimesMs : std::nullopt;
	auto& stepTimes = turn.stepTimes;
	// A turn that continues measures the influence as it did when it stopped
	if (turn.place.index != 0)
	{
		Locator::influenceSystem::value().SetInGameTurn(
		    game_turn::MeasuresInfluenceFromTurnHands(game_turn::k_Turn[turn.place.index].step));
	}
	// The budget keeps room for the steps after the players only in the first frames of a turn
	if (budget != nullptr)
	{
		budget->SetFrameOfTurn(turn.frames);
	}
	// The time when the players of the turn ended their turns, for the budget of the next turns
	std::optional<std::chrono::steady_clock::time_point> playersEnd;
	const auto stopped = game_turn::PlayTurnFrom(
	    turn.place,
	    [&view, queue, &stepTimesFrom, &stepTimes, budget, &playersEnd](game_turn::Step step,
	                                                                    size_t firstPlayer) -> std::optional<size_t> {
		    if (queue != nullptr)
		    {
			    queue->SetTurnStep(static_cast<uint32_t>(step));
		    }
		    const auto start =
		        stepTimesFrom.has_value() ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
		    std::optional<size_t> nextPlayer;
		    if (step == game_turn::Step::Players)
		    {
			    nextPlayer = PlayPlayersStep(firstPlayer, budget);
		    }
		    else
		    {
			    PlayTurnStep(step, view);
		    }
		    // The rest of the step comes after its last player, also when the step continues in a later frame
		    if (!nextPlayer.has_value())
		    {
			    FileNewInMap();
			    // What the step put down or took away changes the paths before the next step
			    FootpathsCatchUp();
		    }
		    if (stepTimesFrom.has_value())
		    {
			    stepTimes.Add(step, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count());
		    }
		    if (budget != nullptr && step == game_turn::Step::Players && !nextPlayer.has_value())
		    {
			    playersEnd = std::chrono::steady_clock::now();
		    }
		    return nextPlayer;
	    },
	    // The input of a game alone can stop the clock, for example with a tap on the entrance of the temple. Then the
	    // world does not do the rest of this turn.
	    [] {
		    const auto& clock = Locator::time::value();
		    return clock.IsPaused() || clock.IsHeld();
	    });
	if (queue != nullptr)
	{
		queue->SetTurnStep(std::nullopt);
	}
	if (stopped.has_value())
	{
		// Until the turn continues, the frames measure the influence from where this computer shows its hand
		Locator::influenceSystem::value().SetInGameTurn(false);
		turn.place = *stopped;
		++turn.frames;
		return turn;
	}
	if (budget != nullptr && playersEnd.has_value())
	{
		budget->NoteStepsAfterPlayers(
		    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - *playersEnd).count());
	}
	if (turn.frames > 1)
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Turn {} played in {} frames", turn.number, turn.frames);
	}
	if (stepTimesFrom.has_value() && stepTimes.Total() >= *stepTimesFrom)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"),
		                   "Turn {} took {:.2f} ms. Steps (number in game_turn::Step) of 0.1 ms or more: {}",
		                   Locator::time::value().GetTurn(), stepTimes.Total(), stepTimes.Report(0.1f));
	}
	return std::nullopt;
}
} // namespace

std::optional<SplitTurn> StartTurn(TurnViewInterface& view, MindFrameBudget* budget)
{
	// The checksum of a turn before this one in the same frame takes the world of that turn, before this turn changes it
	Locator::syncChecksumSystem::value().FinishHash();
	// After the game is decided, the world does not change: the turn does only the input and the steps after the turn.
	// When the input stops the clock, the turn does only the input and the end of the turn.
	const bool decided = Locator::gameEndSystem::has_value() && Locator::gameEndSystem::value().IsDecided();
	// The turn count moves on at the start of the turn, so the number is the same as the number of the turn's checksum
	// and record
	return PlayTurnPart(view,
	                    SplitTurn {
	                        .place = game_turn::TurnPlace {.decided = decided},
	                        .number = Locator::time::value().GetTurn() + 1,
	                        .stepTimes = {},
	                    },
	                    budget);
}

std::optional<SplitTurn> ContinueTurn(TurnViewInterface& view, SplitTurn turn, MindFrameBudget* budget)
{
	return PlayTurnPart(view, turn, budget);
}

void PlayTurn(TurnViewInterface& view)
{
	std::ignore = StartTurn(view, nullptr);
}

uint32_t WholeTurns()
{
	const uint32_t turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	const bool split = Locator::landSystem::has_value() && Locator::landSystem::value().IsTurnSplit();
	return split && turn > 0 ? turn - 1 : turn;
}

} // namespace openblack::simulation
