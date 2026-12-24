/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cctype>
#include <cmath>
#include <cstdint>
#include <ctime>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <LHVMTypes.h>
#include <SaveSlots.h>
#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>
#include <glm/geometric.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <glm/matrix.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/DayNightClock.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "3D/Mists.h"
#include "3D/PackNumbers.h"
#include "3D/ScreenPick.h"
#include "3D/TempleInteriorInterface.h"
#include "Animals/AnimalMove.h"
#include "Blast/CameraShake.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Sound/GameMusic.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Common/DrawTrace.h"
#endif
#include "CHLApi/NativeHelpers.h"
#include "CHLApi/Natives.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/X87.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureHandGlow.h"
#include "Creature/CreatureScriptAgendas.h"
#include "Creature/CreatureSpells.h"
#include "Creature/LeashRules.h"
#include "Creature/TemplePen.h"
#include "ECS/Archetypes/AbodeArchetype.h"
#include "ECS/Archetypes/AnimatedStaticArchetype.h"
#include "ECS/Archetypes/BallArchetype.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Archetypes/DeadTreeArchetype.h"
#include "ECS/Archetypes/FeatureArchetype.h"
#include "ECS/Archetypes/FieldArchetype.h"
#include "ECS/Archetypes/FlowersArchetype.h"
#include "ECS/Archetypes/MistArchetype.h"
#include "ECS/Archetypes/MobileObjectArchetype.h"
#include "ECS/Archetypes/MobileStaticArchetype.h"
#include "ECS/Archetypes/PuzzleTotemArchetype.h"
#include "ECS/Archetypes/ScriptDolphinArchetype.h"
#include "ECS/Archetypes/ScriptMarkerArchetype.h"
#include "ECS/Archetypes/SharkArchetype.h"
#include "ECS/Archetypes/StreetLanternArchetype.h"
#include "ECS/Archetypes/TreeArchetype.h"
#include "ECS/Archetypes/VillagerArchetype.h"
#include "ECS/Archetypes/WaterCannonArchetype.h"
#include "ECS/BuildingSites.h"
#include "ECS/ChallengeRecords.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/CannotBeLeashed.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Die.h"
#include "ECS/Components/DumbCreature.h"
#include "ECS/Components/FemaleCreature.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/GroundPrint.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/ImmuneToSpells.h"
#include "ECS/Components/Indestructible.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingListPlace.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/MapCellResident.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/NeverFades.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Shark.h"
#include "ECS/Components/SpecialField.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/StreetLantern.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownAggression.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageLight.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerDeath.h"
#include "ECS/Components/WallHug.h"
#include "ECS/CreatureFromFile.h"
#include "ECS/CreatureReactionNotice.h"
#include "ECS/CreatureRemoval.h"
#include "ECS/CreatureScriptWalkRule.h"
#include "ECS/Dances.h"
#include "ECS/DiscipleRules.h"
#include "ECS/Map.h"
#include "ECS/MobileStaticRules.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/PlacedTurn.h"
#include "ECS/PlayerMiracles.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ScriptContainerWalk.h"
#include "ECS/ScriptDelete.h"
#include "ECS/ScriptDestination.h"
#include "ECS/ScriptFind.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/ScriptWeatherRules.h"
#include "ECS/SpellCreator.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/AnimatedStaticSystemInterface.h"
#include "ECS/Systems/BoatLaunchSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/CreatureAudioSystemInterface.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/CreaturePhysiologySystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/DojoPlinthSystemInterface.h"
#include "ECS/Systems/DolphinSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/HandDemoSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/HighDetailSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerDisciples.h"
#include "ECS/Systems/Implementations/VillagerScript.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/IntroSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PuzzleGameSystemInterface.h"
#include "ECS/Systems/PuzzleTotemSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/ResourceStoreSystemInterface.h"
#include "ECS/Systems/RewardSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TempleDestructionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/TurnCheerSystemInterface.h"
#include "ECS/Systems/TutorialSkipSystemInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/Systems/WalkPathSystemInterface.h"
#include "ECS/Systems/WaterCannonSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownHomes.h"
#include "ECS/TownPlaythings.h"
#include "ECS/VillagerAge.h"
#include "ECS/VillagerScriptRules.h"
#include "ECS/VillagerSkeletons.h"
#include "ECS/WalkerPlacement.h"
#include "ECS/WorkshopRules.h"
#include "ECS/WorldObjects.h"
#include "Enums.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gui/ScriptTexts.h"
#include "Hand/HandClickRules.h"
#include "Hand/HandGrabRules.h"
#include "Hand/ScriptHandState.h"
#include "Help/HelpProfile.h"
#include "Help/Spirits.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Input/GameActionMapInterface.h"
#include "LHScriptX/FeatureScriptCommands.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/TownBelief.h"
#include "Physics/Body.h"
#include "Physics/WaterCannonRules.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/ScriptChallengeSnapshots.h"
#include "ScriptHeaders/ScriptCreateRules.h"
#include "ScriptHeaders/ScriptCreatureRules.h"
#include "ScriptHeaders/ScriptDeadLiving.h"
#include "ScriptHeaders/ScriptEnums.h"
#include "ScriptHeaders/ScriptObjectTypes.h"
#include "ScriptHeaders/ScriptPropertyRules.h"
#include "ScriptHeaders/ScriptRandom.h"
#include "ScriptHeaders/ScriptStart.h"
#include "Temple/TempleEntrancePoint.h"

namespace openblack::chlapi
{

using namespace openblack::ecs::archetypes;
using openblack::Locator;
using openblack::MobileStaticInfo;
using openblack::ecs::components::CreatureMindState;
using openblack::ecs::components::Transform;
using openblack::script::ObjectType;

/// The object types of the script language of the game that the program plays
const script::object_types::Table& ObjectTypes()
{
	return Locator::chlapi::has_value() ? Locator::chlapi::value().GetObjectTypes() : script::object_types::k_BaseTable;
}

/// A football made by a script goes to the nearest town, however far, for its people to play with; a town that already
/// has a football still about keeps that one
entt::entity CreateScriptBall(const glm::vec3& position)
{
	const auto ball = BallArchetype::Create(position);
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<ecs::town_playthings::Candidate> towns;
	registry.Each<const ecs::components::Town, const ecs::components::Transform>(
	    [&towns](entt::entity entity, const ecs::components::Town& town, const ecs::components::Transform& transform) {
		    towns.push_back({.town = entity, .owner = town.owner, .id = town.id, .position = transform.position});
	    });
	const auto nearest = ecs::town_playthings::Nearest(towns, position);
	if (!nearest.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Ball Created but unable to add it to a town.");
		return ball;
	}
	auto& town = registry.Get<ecs::components::Town>(*nearest);
	ecs::town_playthings::Add(town.playthings, ball, [&registry](entt::entity thing) {
		return registry.Valid(thing) && registry.AllOf<ecs::components::Ball>(thing);
	});
	return ball;
}

namespace
{
/// The rows that the info file adds after the rows of the base game. None when no info file is loaded.
const info::InfoExtras* LoadedExtras()
{
	return Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
}

/// In Creature Isle, the model of the dolphin: the mobile object row of the dolphin, the first row after the rows of the
/// base game. Nothing when the info file has no such row.
std::optional<MeshId> DolphinModel()
{
	const auto* extras = LoadedExtras();
	if (extras == nullptr)
	{
		return std::nullopt;
	}
	const auto row = extras->ExtraRow<GMobileObjectInfo>(info::Table::MobileObject, 0);
	if (!row.has_value())
	{
		return std::nullopt;
	}
	return row->meshId;
}
} // namespace

/// A villager a script makes: a grown-up just past growing up, or a child of ten, in no town, standing waiting for the
/// script
entt::entity CreateScriptVillager(bool child, uint32_t subtype, const glm::vec3& position)
{
	const auto* row = info::VillagerRowIn(Locator::infoConstants::value(), LoadedExtras(), subtype);
	if (row == nullptr)
	{
		ScriptMessage("Thing not created");
		return entt::null;
	}
	const auto made = script::create_rules::ScriptVillagerOf(child, row->grownUpAge);
	const auto villager =
	    VillagerArchetype::Create(position, position, static_cast<VillagerInfo>(subtype), made.age,
	                              made.joinsTown ? VillagerArchetype::Joins::NearestTown : VillagerArchetype::Joins::Nobody);
	if (Locator::livingActionSystem::has_value())
	{
		// Then it is set to the script's age, as big as that age and in its models, even when it was made a named
		// villager of another age
		Locator::livingActionSystem::value().VillagerSetAge(villager, made.age);
		Locator::livingActionSystem::value().VillagerSetScriptState(villager, VillagerStates::InScript);
	}
	return villager;
}

/// Makes a thing show only as a print on the land, the newest of the prints
void MarkGroundPrint(entt::entity thing)
{
	auto& registry = Locator::entitiesRegistry::value();
	uint32_t made = 0;
	registry.Each<const ecs::components::GroundPrint>(
	    [&made](const ecs::components::GroundPrint& print) { made = std::max(made, print.made + 1); });
	registry.AssignOrReplace<ecs::components::GroundPrint>(thing, ecs::components::GroundPrint {.made = made});
}

/// The point on the ground under where a script asks for a thing
glm::vec3 OnGround(const glm::vec3& position)
{
	return {position.x, Locator::terrainSystem::value().GetHeightAt(glm::vec2(position.x, position.z)), position.z};
}

/// Whether the info table puts a row of the mobile statics in the rock kind
bool IsRockKindRow(uint32_t subtype)
{
	const auto* row = GMobileStaticInfo::FindRow(static_cast<MobileStaticInfo>(subtype));
	return row != nullptr && row->mobileType == MobileStaticInfo::Rock;
}

/// The kind that the info table gives a row of the mobile objects, none when there is no table
MobileObjectInfo MobileObjectKindOf(MobileObjectInfo row)
{
	if (!Locator::infoConstants::has_value())
	{
		return MobileObjectInfo::None;
	}
	const auto* record = info::MobileObjectRowIn(Locator::infoConstants::value(), LoadedExtras(), static_cast<size_t>(row));
	return record != nullptr ? record->mobileType : MobileObjectInfo::None;
}

/// The rows of the mobile object table, the extra rows of the edition included
std::size_t MobileObjectRows()
{
	return Locator::infoConstants::has_value()
	           ? info::RowCountOf(Locator::infoConstants::value().mobileObject, LoadedExtras(), info::Table::MobileObject)
	           : static_cast<std::size_t>(MobileObjectInfo::_COUNT);
}

/// Whether the class of a thing that a script made lets it become a physics object now
bool CanBecomePhysicsObject(entt::entity thing)
{
	return thing != entt::null && Locator::dynamicsSystem::has_value() &&
	       Locator::dynamicsSystem::value().CanBecomePhysicsObject(thing);
}

/// A thing that a script made starts in the physics at rest. The physics puts it on the land when the start asks for
/// it, and then lifts it clear of the things under it. A rock above the land falls in the next turns.
void StartScriptPhysics(entt::entity thing, const script::create_rules::ScriptPhysicsStart& start)
{
	if (thing == entt::null || !Locator::dynamicsSystem::has_value())
	{
		return;
	}
	auto& dynamics = Locator::dynamicsSystem::value();
	const auto started = dynamics.InitialisePhysics(thing, {.add = true});
	if (started.entry == nullptr)
	{
		return;
	}
	if (start.settlesOnLand)
	{
		dynamics.SettleOnLand(*started.entry, false, true);
	}
	dynamics.RaiseClearOfWhatIsUnder(*started.entry);
}

/// A one-shot miracle globe a script puts straight into the first player's hand, charged in full and ready, if the hand
/// is free to take it: the seed, or none
entt::entity CreateScriptSeedInHand(uint32_t subtype)
{
	const auto player =
	    Locator::playerSystem::has_value() ? Locator::playerSystem::value().GetLocalPlayer() : PlayerNames::PLAYER_ONE;
	const auto seedType = static_cast<SpellSeedType>(subtype);
	// The hand takes the miracle only when it is ready for an object
	const bool holdsSomething =
	    (Locator::handGrabSystem::has_value() && Locator::handGrabSystem::value().GetHeldOf(player).has_value()) ||
	    Locator::magicSystem::value().IsHandBusyOf(player);
	const bool holdsCreature =
	    Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().GetLockedCreature(player).has_value();
	if (!hand_grab::ReadyForObject(holdsSomething, holdsCreature))
	{
		return entt::null;
	}
	const auto seed = Locator::magicSystem::value().GiveOneShotSeedToHand(player, seedType, magic::k_BasePowerUpLevel, 1.0f);
	if (seed == entt::null)
	{
		return entt::null;
	}
	// The player has now had the miracle that it casts
	auto& registry = Locator::entitiesRegistry::value();
	const auto type = magic::GetMagicTypeFromPowerUpLevel(magic::GetSpellSeedInfo(Locator::infoConstants::value(), seedType),
	                                                      magic::k_BasePowerUpLevel);
	if (const auto playerEntity = Locator::playerSystem::value().FindPlayer(player).value_or(entt::null);
	    registry.Valid(playerEntity))
	{
		if (auto* component = registry.TryGet<ecs::components::Player>(playerEntity))
		{
			player_miracles::MarkMagicTypeEverEnabled(component->miracles, type);
		}
	}
	return seed;
}

namespace
{
/// A building that a script makes with CREATE. The base game makes none and gives the error "Invalid create type". In
/// Creature Isle, it is a building of the row, of no town, standing built, with no food and no wood.
entt::entity CreateScriptAbode(uint32_t subtype, const glm::vec3& position, float yAngleRadians, float scale)
{
	if (!ObjectTypes().makesAbode)
	{
		ScriptMessage("Invalid create type");
		return entt::null;
	}
	const auto& info = Locator::infoConstants::value();
	if (!script::create_rules::IsRow(subtype, info.abode.size()))
	{
		return entt::null;
	}
	// A miracle dispenser and a field have a creation of their own, which openblack does not do yet
	const auto kind = info.abode.at(subtype).abodeType;
	if (kind == AbodeType::SpellDispenser || kind == AbodeType::Field)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "CREATE of building row {} of type {} is not made yet", subtype,
		                   static_cast<uint32_t>(kind));
		return entt::null;
	}
	return AbodeArchetype::Create(ecs::components::k_NoTown, position, static_cast<AbodeInfo>(subtype), yAngleRadians, scale, 0,
	                              0, 1.0f);
}
} // namespace

entt::entity CreateScriptObject(const ObjectType type, uint32_t subtype, const glm::vec3& position, float altitude,
                                float xAngleRadians, float yAngleRadians, const float zAngleRadians, const float scale)
{
	// TODO(Daniels118): handle all types
	switch (type)
	{
	// Asking for a mobile static or for a rock makes the same thing: whether it is a rock is up to its kind. The thing
	// goes onto the land under the place asked for. A holder of a singing stone, a lantern and a bonfire keep the
	// height that the script gave, because they can not move in the physics. A mobile static of the rock kind also
	// keeps the height, and the physics lets it fall.
	case ObjectType::MobileStatic:
	case ObjectType::Rock:
	{
		// The row is a row of the info struct, or in Creature Isle a row after them
		const auto& rows = Locator::infoConstants::value().mobileStatic;
		if (!script::create_rules::IsRow(subtype, info::RowCountOf(rows, LoadedExtras(), info::Table::MobileStatic)))
		{
			break;
		}
		// The street lantern row and the country lantern row make a lantern with its light. It is not made when another
		// static is too near it.
		if (ecs::mobile_static_rules::IsStreetLantern(static_cast<MobileStaticInfo>(subtype)))
		{
			const auto place = script::create_rules::KeepsScriptHeight(type, subtype) ? position : OnGround(position);
			return ecs::archetypes::StreetLanternArchetype::Create(place, static_cast<MobileStaticInfo>(subtype));
		}
		const bool rockKind = IsRockKindRow(subtype);
		const auto made = MobileStaticArchetype::Create(
		    script::create_rules::KeepsScriptHeight(type, subtype, rockKind) ? position : OnGround(position),
		    static_cast<MobileStaticInfo>(subtype), altitude, xAngleRadians, yAngleRadians, zAngleRadians, scale);
		// The holder of a singing stone shows only as a print of its model on the land
		if (static_cast<MobileStaticInfo>(subtype) == MobileStaticInfo::SingingStoneBase)
		{
			MarkGroundPrint(made);
		}
		if (const auto start = script::create_rules::PhysicsStartOf(
		        type, subtype, {.rock = rockKind, .canBecomePhysicsObject = CanBecomePhysicsObject(made)}))
		{
			StartScriptPhysics(made, *start);
		}
		return made;
	}
	case ObjectType::MobileObject:
	case ObjectType::Poo:
	case ObjectType::Ark:
	{
		// A mobile object of the row that the type gives, on the land under the place asked for. It belongs to nobody.
		// Then it starts in the physics as the kind of its row tells.
		const auto rows = MobileObjectRows();
		const auto row = script::create_rules::MobileObjectRowOf(type, subtype, rows);
		if (!row.has_value())
		{
			return entt::null;
		}
		const auto made = MobileObjectArchetype::Create(OnGround(position), *row, yAngleRadians, scale);
		if (const auto start = script::create_rules::PhysicsStartOf(type, subtype,
		                                                            {.mobileObject = MobileObjectKindOf(*row),
		                                                             .mobileObjectRows = rows,
		                                                             .canBecomePhysicsObject = CanBecomePhysicsObject(made)}))
		{
			StartScriptPhysics(made, *start);
		}
		return made;
	}
	case ObjectType::Ball:
	{
		// On the land under the place asked for, even when that is the hand up in the air. It then starts in the physics.
		const auto ball = CreateScriptBall(OnGround(position));
		if (const auto start =
		        script::create_rules::PhysicsStartOf(type, subtype, {.canBecomePhysicsObject = CanBecomePhysicsObject(ball)}))
		{
			StartScriptPhysics(ball, *start);
		}
		return ball;
	}
	case ObjectType::Marker:
	{
		// A marker stands at the map position of the point and keeps the height of the point above the land
		const auto& island = Locator::terrainSystem::value();
		return ScriptMarkerArchetype::Create(map_coords::ToWorld(island, map_coords::FromWorld(island, position)));
	}
	case ObjectType::PuzzleGame:
	{
		// The system makes a puzzle game of each kind. Only the beach temple puzzle and the tree puzzles have pieces now.
		const auto kind = static_cast<script::PuzzleGameType>(subtype);
		if (subtype < static_cast<uint32_t>(script::PuzzleGameType::Last) && Locator::puzzleGameSystem::has_value())
		{
			const auto puzzle = Locator::puzzleGameSystem::value().Create(kind, position, yAngleRadians, scale);
			if (puzzle != entt::null)
			{
				return puzzle;
			}
		}
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "CreateScriptObject not implemented for puzzle game kind {}", subtype);
		return entt::null;
	}
	// A scaffold of no town and no workshop, worth what its scale gives, on the land under the place asked for
	case ObjectType::Scaffold:
		if (!Locator::workshopSystem::has_value())
		{
			break;
		}
		{
			const auto scaffold = Locator::workshopSystem::value().CreateScaffold(OnGround(position), entt::null, entt::null,
			                                                                      yAngleRadians, scale);
			// It starts in the physics, because it is in no yard and on no building site
			if (const auto start = script::create_rules::PhysicsStartOf(
			        type, subtype, {.canBecomePhysicsObject = CanBecomePhysicsObject(scaffold)}))
			{
				StartScriptPhysics(scaffold, *start);
			}
			return scaffold;
		}
	case ObjectType::Villager:
	case ObjectType::VillagerChild:
		// Made standing on the land under the place asked for, whatever height the script gave
		return CreateScriptVillager(type == ObjectType::VillagerChild, subtype,
		                            script::create_rules::KeepsScriptHeight(type) ? position : OnGround(position));
	// The game's whale object type: the opening's sharks
	case ObjectType::Whale:
		return SharkArchetype::Create(position, scale);
	case ObjectType::Abode:
		return CreateScriptAbode(subtype, OnGround(position), yAngleRadians, scale);
	case ObjectType::Creature:
	case ObjectType::DumbCreature:
	case ObjectType::FemaleCreature:
	{
		// A creature of the species the scripts number, which belongs to no one and has its home where it is made. It
		// stands on the ground, as big as its species starts, named from the four creature names of the help texts.
		// A female creature of Creature Isle always has the body of the tiger, whatever kind the script gives.
		const auto row = type == ObjectType::FemaleCreature ? script::create_rules::k_FemaleCreatureRow : subtype;
		const auto species = script::property_rules::CreatureTypeFromScript(row, CreatureSpeciesCount());
		if (!species.has_value())
		{
			break;
		}
		const auto ground = Locator::terrainSystem::value().GetHeightAt(glm::vec2(position.x, position.z));
		const auto created = ecs::archetypes::CreatureArchetype::Create(
		    {position.x, ground, position.z}, PlayerNames::NEUTRAL, *species, 0, yAngleRadians,
		    ecs::archetypes::CreatureArchetype::StartScale(*species), ecs::archetypes::CreatureArchetype::StartBody(*species));
		// It takes no notice of reactions until a script tells it to, or until it gets a player's mind in a swap. This
		// stays when it becomes the player's creature, so the creature that the player picks in the glade does not react
		// on the first land.
		if (script::create_rules::IgnoresReactions(type))
		{
			ecs::creature_reaction_notice::SetTakesNotice(Locator::entitiesRegistry::value(), created, false);
		}
		// In Creature Isle, a dumb creature is the pet of no player. The scripts see it as a dumb creature, and a script
		// controls it from the start. A female creature is a dumb creature with a mesh of its own.
		if (type != ObjectType::Creature)
		{
			auto& registry = Locator::entitiesRegistry::value();
			registry.Assign<ecs::components::DumbCreature>(created);
			registry.AssignOrReplace<ecs::components::ScriptControlled>(created);
			if (type == ObjectType::FemaleCreature)
			{
				registry.Assign<ecs::components::FemaleCreature>(created);
				registry.AssignOrReplace<ecs::components::Mesh>(created, creature::k_FemaleMeshId);
			}
		}
		return created;
	}
	case ObjectType::Flowers:
		// In Creature Isle, flowers of a row of the flowers table, on the land under the place asked for. The row can be
		// a row that only the info file of Creature Isle has.
		return FlowersArchetype::Create(OnGround(position), static_cast<FlowersInfo>(subtype), yAngleRadians, scale);
	case ObjectType::Field:
	{
		// In Creature Isle, a bare field of the field type row, of no town, on the land under the place asked for. The base
		// game makes no field.
		const auto& info = Locator::infoConstants::value();
		if (!ObjectTypes().makesField || !script::create_rules::IsRow(subtype, info.fieldType.size()))
		{
			break;
		}
		return FieldArchetype::Create(-1, OnGround(position), static_cast<FieldTypeInfo>(subtype), yAngleRadians, scale);
	}
	case ObjectType::SpecialField:
	{
		// In Creature Isle, a field of a row of the crop field type table, with no town. Only a script makes its crop grow.
		// The row can be a row that only the info file of Creature Isle has.
		if (info::FieldTypeRowIn(Locator::infoConstants::value(), LoadedExtras(), subtype) == nullptr)
		{
			break;
		}
		const auto field = ecs::archetypes::FieldArchetype::Create(-1, OnGround(position), static_cast<FieldTypeInfo>(subtype),
		                                                           yAngleRadians, scale);
		if (field != entt::null)
		{
			Locator::entitiesRegistry::value().Assign<ecs::components::SpecialField>(field);
		}
		return field;
	}
	case ObjectType::Die:
	{
		// In Creature Isle, a die is a mobile static of the die row, on the land under the place asked for. The subtype has
		// no effect.
		const auto die =
		    MobileStaticArchetype::Create(OnGround(position), MobileStaticInfo::ToyDie, 0.0f, 0.0f, yAngleRadians, 0.0f, scale);
		if (die != entt::null)
		{
			Locator::entitiesRegistry::value().Assign<ecs::components::Die>(die);
		}
		return die;
	}
	case ObjectType::Dolphin:
	{
		// In Creature Isle, a dolphin with the model of its own mobile object row. The height of the script has no effect.
		const auto model = DolphinModel();
		if (!model.has_value())
		{
			break;
		}
		return ScriptDolphinArchetype::Create(position, *model, yAngleRadians, scale);
	}
	case ObjectType::Cannon:
	{
		// In Creature Isle, a water cannon on the land. It always has its own row and its own size.
		constexpr auto k_CannonRow = static_cast<MobileStaticInfo>(86);
		const auto* row = GMobileStaticInfo::FindRow(k_CannonRow);
		if (row == nullptr)
		{
			break;
		}
		const auto& numbers = pack_numbers::PackNumbersOf(edition::Edition::CreatureIsle);
		const auto barrel = static_cast<MeshId>(pack_numbers::GameModel(numbers, water_cannon::k_BarrelPackModel));
		return WaterCannonArchetype::Create(OnGround(position), row->meshId, barrel, yAngleRadians);
	}
	case ObjectType::Vortex:
	{
		// A vortex of the three kinds; the game makes nothing for any other
		if (subtype > static_cast<uint32_t>(VortexType::Volcano))
		{
			break;
		}
		const auto vortex = Locator::vortexSystem::value().Create(position, static_cast<VortexType>(subtype), altitude);
		return vortex != entt::null ? vortex : static_cast<entt::entity>(0);
	}
	case ObjectType::Feature:
	{
		const auto& info = Locator::infoConstants::value();
		if (!script::create_rules::IsRow(subtype, info::RowCountOf(info.feature, LoadedExtras(), info::Table::Feature)))
		{
			break;
		}
		return FeatureArchetype::Create(OnGround(position), static_cast<FeatureInfo>(subtype), yAngleRadians, scale);
	}
	case ObjectType::Totem:
	{
		// A puzzle totem: the building of the row, of no town, on the land under the place asked for
		const auto& info = Locator::infoConstants::value();
		if (!script::create_rules::IsRow(subtype, info.abode.size()))
		{
			break;
		}
		const auto made =
		    PuzzleTotemArchetype::Create(OnGround(position), static_cast<AbodeInfo>(subtype), yAngleRadians, scale);
		// It starts at height 0, down in the land
		if (Locator::puzzleTotemSystem::has_value())
		{
			Locator::puzzleTotemSystem::value().Place(made);
		}
		if (Locator::entitiesMap::has_value())
		{
			Locator::entitiesMap::value().Refile(made);
		}
		return made;
	}
	case ObjectType::Tree:
	{
		// A tree of the land's forests' kinds, in no forest, already as big as it will grow
		const auto& info = Locator::infoConstants::value();
		if (!script::create_rules::IsRow(subtype, info.tree.size()))
		{
			break;
		}
		return TreeArchetype::Create(0, OnGround(position), static_cast<TreeInfo>(subtype), false,
		                             script::create_rules::TreeAngle(yAngleRadians), scale, scale);
	}
	case ObjectType::DeadTree:
	{
		// A dead tree of the tree row, upright and at the size of its model. The angle and the scale of the script have no
		// effect. It belongs to nobody and has its full life. Then it starts in the physics on the land.
		const auto& info = Locator::infoConstants::value();
		if (!script::create_rules::IsRow(subtype, info.tree.size()))
		{
			break;
		}
		const auto made = DeadTreeArchetype::Create(OnGround(position), static_cast<TreeInfo>(subtype), 0.0f, 0.0f, 0.0f,
		                                            script::create_rules::k_DeadTreeScale);
		if (const auto start =
		        script::create_rules::PhysicsStartOf(type, subtype, {.canBecomePhysicsObject = CanBecomePhysicsObject(made)}))
		{
			StartScriptPhysics(made, *start);
		}
		return made;
	}
	case ObjectType::AnimatedStatic:
	{
		const auto& info = Locator::infoConstants::value();
		if (!script::create_rules::IsRow(subtype,
		                                 info::RowCountOf(info.animatedStatic, LoadedExtras(), info::Table::AnimatedStatic)))
		{
			break;
		}
		return AnimatedStaticArchetype::Create(OnGround(position), static_cast<AnimatedStaticInfo>(subtype), yAngleRadians,
		                                       scale);
	}
	case ObjectType::WeatherThing:
	{
		// A weather thing of a kind of weather brings a small storm of that weather to the place. The storm starts on
		// the land at the map position of the place.
		const auto& info = Locator::infoConstants::value();
		if (!script::create_rules::IsRow(subtype, info.weather.size()) || !Locator::weatherSystem::has_value())
		{
			break;
		}
		const auto centre =
		    map_coords::ToWorld(Locator::terrainSystem::value(), map_coords::FromMetres({position.x, position.z}));
		return Locator::weatherSystem::value().CreateWeatherThing(
		    script::create_rules::WeatherThingStorm(info.weather.at(subtype), centre));
	}
	case ObjectType::Store:
	{
		// A new pile of food or wood on the land, holding one of it and belonging to nobody. It thuds as it lands. The
		// script then fills it.
		const auto resource = script::create_rules::StoreResource(subtype);
		if (!resource.has_value() || !Locator::resourceStoreSystem::has_value())
		{
			break;
		}
		const auto pile = Locator::resourceStoreSystem::value().MakePile(*resource, position, 1);
		// The pile starts in the physics when its row lets it become a physics object
		if (const auto start =
		        script::create_rules::PhysicsStartOf(type, subtype, {.canBecomePhysicsObject = CanBecomePhysicsObject(pile)}))
		{
			StartScriptPhysics(pile, *start);
		}
		return pile;
	}
	case ObjectType::OneShotSpell:
	{
		// A globe of a seed at its plain miracle, lying on the ground. The globe starts in the physics, and the physics
		// keeps it on the land. A height that the script gives later thus does not lift the globe.
		const auto globe = Locator::magicSystem::value().CreateOneOffSeed(
		    OnGround(position), static_cast<SpellSeedType>(subtype), magic::k_BasePowerUpLevel, 1.0f);
		if (const auto start =
		        script::create_rules::PhysicsStartOf(type, subtype, {.canBecomePhysicsObject = CanBecomePhysicsObject(globe)}))
		{
			StartScriptPhysics(globe, *start);
		}
		return globe;
	}
	case ObjectType::OneShotSpellInHand:
		return CreateScriptSeedInHand(subtype);
	case ObjectType::SpellDispenser:
		// A dispenser building of the buildings' kinds, with no miracle, off until a script gives it a miracle. The script
		// gives it no town, so it belongs to the first town that the first player gained.
		return Locator::magicSystem::value().CreateScriptDispenser(position, static_cast<AbodeInfo>(subtype), yAngleRadians,
		                                                           scale, entt::null);
	case ObjectType::Animal:
	case ObjectType::Bird:
		// Made on its own and held still for the script: the land's birds, grazers and hunters
		if (Locator::animalSystem::has_value())
		{
			const auto animal = Locator::animalSystem::value().CreateScriptAnimal(static_cast<AnimalInfo>(subtype),
			                                                                      glm::vec2(position.x, position.z));
			if (animal != entt::null)
			{
				return animal;
			}
		}
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "CreateScriptObject not implemented for animal kind {}", subtype);
		return static_cast<entt::entity>(0);
	default:
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "CreateScriptObject not implemented for type {}", static_cast<int>(type));
	}
	return entt::null;
}

void GameThingClicked() // 016 GAME_THING_CLICKED
{
	const auto object = PopObject();
	if (object == entt::null || !Locator::entitiesRegistry::value().Valid(object))
	{
		ObjectNoLongerValid();
		Pushb(false);
		return;
	}
	auto* clicked = LocalHandClicked();
	const bool isClicked = clicked != nullptr && hand_click::IsThingClicked(*clicked, object);
	// A clicked scroll of leaving the land through its vortex first saves the land into the previous land's slot. The
	// click is forgotten while the game saves, so the save does not keep it, and then the scroll is clicked again on
	// this turn.
	const auto* highlight = Locator::entitiesRegistry::value().TryGet<const ecs::components::ScriptHighlight>(object);
	if (isClicked && highlight != nullptr &&
	    ecs::script_highlights::SavesPreviousLandOnClick(ecs::script_highlights::KindOfLoadedRow(highlight->kind),
	                                                     highlight->scriptId) &&
	    Locator::saveGameSystem::has_value())
	{
		hand_click::ClearThing(*clicked);
		Locator::saveGameSystem::value().InstantSave(gamesave::k_PreviousLandSlot);
		hand_click::ClickThing(*clicked, object, Locator::time::value().GetTurn());
	}
	Pushb(isClicked);
}

/// What a "get ... at" (no reach) or "get ... at ... radius" (a reach) asks for
struct ScriptFindRequest
{
	ObjectType type;
	uint32_t subtype;
	map_coords::MapCoords at;
	std::optional<float> radius;
	bool excludingScripted;
	/// Only livings in this state for themselves (the game's number), whatever their distance in the cells looked at.
	/// A living's state is a byte, so a number past 255 is never matched.
	std::optional<uint32_t> finalState;
};

namespace
{
/// The game's number for the state a living thing is in for itself, none for what isn't a villager or an animal
std::optional<uint8_t> FinalGameStateOf(const ecs::Registry& registry, entt::entity thing)
{
	if (const auto* action = registry.TryGet<const ecs::components::LivingAction>(thing);
	    action != nullptr && registry.AllOf<ecs::components::Villager>(thing) && Locator::livingActionSystem::has_value())
	{
		return static_cast<uint8_t>(Locator::livingActionSystem::value().VillagerGetFinalState(*action));
	}
	if (registry.AllOf<ecs::components::Animal>(thing) && Locator::animalSystem::has_value())
	{
		return Locator::animalSystem::value().FinalGameStateOf(thing);
	}
	return std::nullopt;
}

/// The map position from which the scripts' searches measure a thing: the altar of a worship site, else the thing
/// itself
map_coords::MapCoords ScriptFindPosition(const ecs::Registry& registry, entt::entity entity)
{
	const auto measured = ecs::script_find::MeasuredFrom(registry, entity);
	return ecs::thing_map_place::Of(registry, registry.AllOf<Transform>(measured) ? measured : entity);
}

/// The things in a cell of the map that a search asks for
std::vector<ecs::script_find::Candidate> ScriptFindCandidates(const ScriptFindRequest& request, glm::ivec2 cell)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const std::vector<entt::entity> things = Locator::entitiesMap::value().GetAllInCell(cell);
	std::vector<ecs::script_find::Candidate> found;
	for (const auto thing : things)
	{
		if (!registry.Valid(thing) || !registry.AllOf<Transform>(thing))
		{
			continue;
		}
		// The excluding variants pass over what a script holds already
		if (request.excludingScripted && registry.AllOf<ecs::components::InScript>(thing))
		{
			continue;
		}
		const auto kind = ecs::script_find::KindOf(registry, thing, ObjectTypes().globe);
		if (!kind.has_value() || !ecs::script_find::Matches(*kind, request.type, request.subtype))
		{
			continue;
		}
		if (request.finalState.has_value())
		{
			const auto state = FinalGameStateOf(registry, thing);
			if (!state.has_value() || static_cast<uint32_t>(*state) != *request.finalState)
			{
				continue;
			}
		}
		const auto at = ScriptFindPosition(registry, thing);
		if (request.radius.has_value() && gutils::GetDistanceInMetres(request.at, at) > *request.radius)
		{
			continue;
		}
		found.push_back({.entity = thing, .at = at});
	}
	return found;
}

/// The town nearest a place strictly within the reach, each player's towns in turn and the neutral ones last
entt::entity FindScriptTown(const map_coords::MapCoords& at, float reach)
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::vector<ecs::script_find::Candidate> ordered;
	for (const auto town : ecs::player_towns::AllInOrder(registry))
	{
		if (registry.AllOf<Transform>(town))
		{
			ordered.push_back({.entity = town, .at = ScriptFindPosition(registry, town)});
		}
	}
	return ecs::script_find::FindNearestTown(at, reach, ordered);
}

/// The creature a script's search finds, taken into the scripts' table, or none. The search looks at the creatures, the
/// newest first.
entt::entity FindCreatureForScript(uint32_t subtype, const glm::vec3& position, std::optional<float> radius)
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::vector<std::pair<uint64_t, ecs::script_find::CreatureCandidate>> made;
	registry.Each<const ecs::components::Creature, const ecs::components::LivingListPlace, const Transform>(
	    [&registry, &made](entt::entity entity, const ecs::components::Creature& /*creature*/,
	                       const ecs::components::LivingListPlace& place, const Transform& /*transform*/) {
		    const auto kind = ecs::script_find::KindOf(registry, entity, ObjectTypes().globe);
		    made.emplace_back(place.made, ecs::script_find::CreatureCandidate {
		                                      .entity = entity,
		                                      .at = ecs::thing_map_place::Of(registry, entity),
		                                      .subtype = kind.has_value() ? kind->subtype : std::nullopt,
		                                  });
	    });
	std::ranges::sort(made, std::ranges::greater {}, &decltype(made)::value_type::first);
	std::vector<ecs::script_find::CreatureCandidate> newestFirst;
	newestFirst.reserve(made.size());
	std::ranges::transform(made, std::back_inserter(newestFirst), &decltype(made)::value_type::second);
	const auto found =
	    ecs::script_find::FindCreature(map_coords::FromMetres({position.x, position.z}), radius, subtype, newestFirst);
	if (found != entt::null)
	{
		Locator::scriptObjects::value().Register(found, false);
	}
	return found;
}

/// The thing a script's search finds, taken into the scripts' table, or none. Types with no search (markers, dances,
/// flocks and two unused ones) and types out of range are an error. A creature has a search of its own. A search for
/// livings in a state looks through the cells within the radius but doesn't measure the distance of what it finds there.
entt::entity FindForScript(int32_t type, uint32_t subtype, const glm::vec3& position, std::optional<float> radius,
                           bool excludingScripted, std::optional<uint32_t> inState = std::nullopt)
{
	const auto search = script::object_types::SearchOf(ObjectTypes(), type);
	if (!search.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Script object type {} out of range", type);
		return entt::null;
	}
	const auto objectType = static_cast<ObjectType>(type);
	switch (*search)
	{
	case script::object_types::Search::None:
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "No search for script object type {}", type);
		return entt::null;
	case script::object_types::Search::Creature:
		// The search for a creature does not look at the state or at script control: a search for a creature in a
		// state finds the same creature as the search near the place
		return FindCreatureForScript(subtype, position, radius);
	case script::object_types::Search::Map:
		break;
	}
	const auto at = map_coords::FromMetres({position.x, position.z});
	entt::entity found = entt::null;
	if (objectType == ObjectType::Town)
	{
		found = FindScriptTown(at, radius.value_or(ecs::script_find::k_TownAtReach));
	}
	else
	{
		const ScriptFindRequest request {.type = objectType,
		                                 .subtype = subtype,
		                                 .at = at,
		                                 .radius = inState.has_value() ? std::nullopt : radius,
		                                 .excludingScripted = excludingScripted,
		                                 .finalState = inState};
		found = ecs::script_find::FindNearest(at, radius.value_or(ecs::script_find::k_AtReach),
		                                      [&request](glm::ivec2 cell) { return ScriptFindCandidates(request, cell); });
	}
	if (found == entt::null)
	{
		// Not finding a thing is no mistake: scripts that wait for one to come (the singing stones put in their places)
		// ask again and again. Only the closest tracing says which script asks and for what
		const auto& tasks = Locator::vm::value().GetTasks();
		[[maybe_unused]] const auto task = tasks.find(CurrentTask());
		SPDLOG_LOGGER_TRACE(spdlog::get("scripting"), "Thing not found: type {} subtype {} at ({}, {}) radius {} for {}", type,
		                    subtype, position.x, position.z, radius.value_or(0.0f),
		                    task != tasks.end() ? task->second.name : std::string("no script"));
		return entt::null;
	}
	Locator::scriptObjects::value().Register(found, false);
	return found;
}
} // namespace

void Call() // 026 CALL
{
	// The nearest thing of the type and subtype in the cells within a metre of the place
	const auto excludingScripted = Pop().intVal != 0;
	const auto position = PopVec();
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	const auto found = FindForScript(type, subtype, position, std::nullopt, excludingScripted);
	Pusho(found == entt::null ? 0u : static_cast<uint32_t>(found));
}

namespace
{
/// A thing that a script makes goes into the map cells immediately, as the game puts each new thing in the map when it
/// makes it. A script can then make a villager and release it in the same turn: the villager stands in the map and
/// starts its usual tasks again. A thing in a hand or in flight does not go into the cells.
void FileInMapAtOnce(entt::entity object)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object) || !Locator::entitiesMap::has_value() ||
	    registry.AllOf<ecs::components::MapCellResident>(object) ||
	    registry.AnyOf<ecs::components::InHand, ecs::components::InPhysics>(object))
	{
		return;
	}
	Locator::entitiesMap::value().Refile(object);
}
} // namespace

/// CREATE and CREATE_WITH_ANGLE_AND_SCALE: a thing of a type the scripts may create, turned and scaled, which the script
/// then holds; none for any other type, or when nothing could be made
void CreateForScript(int32_t type, int32_t subtype, const glm::vec3& position, float yAngleRadians, float scale)
{
	if (!script::object_types::IsCreatable(ObjectTypes(), type))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Invalid type {}", type);
		PushObject(entt::null);
		return;
	}
	auto object = CreateScriptObject(static_cast<ObjectType>(type), static_cast<uint32_t>(subtype), position, 0.0f, 0.0f,
	                                 yAngleRadians, 0.0f, scale);
	if (object == static_cast<entt::entity>(0))
	{
		object = entt::null;
	}
	if (object == entt::null)
	{
		ScriptMessage("Thing not created");
	}
	FileInMapAtOnce(object);
	RegisterCreated(object);
	PushObject(object);
}

void Create() // 027 CREATE
{
	const auto position = PopVec();
	const auto subtype = Pop().intVal;
	const auto type = Pop().intVal;
	CreateForScript(type, subtype, position, 0.0f, 1.0f);
}

void MoveGameThing() // 033 MOVE_GAME_THING
{
	// How near a creature has to come; others go to the point itself
	const auto radius = Popf();
	const auto position = PopVec();
	const auto object = PopObject();
	if (!Locator::entitiesRegistry::value().Valid(object))
	{
		ObjectNoLongerValid();
		return;
	}
	if (IsDirectableVillager(object))
	{
		// One in a hand or drowning stays where it is. One that flies in the script's hands walks when it lands. One that a
		// creature lost from its hand comes back on the map and walks when it lands (deviation row 328). The goal keeps
		// the height of the script's point above the land, so a point with no height gives a goal below the land.
		Locator::livingActionSystem::value().VillagerScriptMoveTo(
		    object, map_coords::FromWorld(Locator::terrainSystem::value(), position));
		return;
	}
	if (Locator::entitiesRegistry::value().AllOf<ecs::components::Animal>(object))
	{
		// An animal walks there and is held still for the script, or is held at once when already there
		if (Locator::animalSystem::has_value())
		{
			Locator::animalSystem::value().ScriptMoveTo(object, glm::vec2(position.x, position.z));
		}
		return;
	}
	if (ecs::script_flocks::IsFlock(Locator::entitiesRegistry::value(), object))
	{
		// Its place moves, and the goal of its leader, who isn't sent there
		ecs::script_flocks::MoveTo(Locator::entitiesRegistry::value(), object,
		                           map_coords::FromMetres({position.x, position.z}));
		return;
	}
	if (const auto* creature = Locator::entitiesRegistry::value().TryGet<const ecs::components::Creature>(object);
	    creature != nullptr)
	{
		// One in the map walks there under the script's control; one in a hand or in the air stays put
		const auto& registry = Locator::entitiesRegistry::value();
		const bool inMap =
		    ecs::InMapCells(registry, object) &&
		    !registry.AnyOf<ecs::components::InHand, ecs::components::InPhysics, ecs::components::CarriedByTornado>(object);
		if (inMap && Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().CarryOutForScript(
			    object,
			    creature_mind::MoveForScript(ecs::thing_map_place::FlatOf(registry, object), position,
			                                 script::property_rules::CreatureHeight(ecs::components::ShownSize(*creature)),
			                                 radius, ecs::CreatureScriptWalkRules()));
		}
		return;
	}
	// A weather thing's storm sets off for the point at its speed
	if (Locator::weatherSystem::has_value() && Locator::weatherSystem::value().MoveWeatherThing(object, position))
	{
		return;
	}
	// In Creature Isle, a dolphin swims to the point. A point off the map gives the edge of the map.
	if (Locator::dolphinSystem::has_value() &&
	    Locator::dolphinSystem::value().SwimTo(object, map_coords::HeldOnMap(map_coords::FromMetres({position.x, position.z}))))
	{
		return;
	}
	// TODO(opening): computer players and other things
	NotImplemented();
}

namespace
{
/// A thing a script deletes goes at once: a creature leaves the game, a dance's dancers go back to deciding what to do,
/// a flock's members are in no flock any more
void DeleteNow(entt::entity object)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (registry.AllOf<ecs::components::Creature>(object))
	{
		static_cast<void>(ecs::creature_removal::RemoveFromGame(object));
	}
	else if (ecs::dances::IsDance(registry, object))
	{
		Locator::danceSystem::value().Destroy(object);
	}
	else if (ecs::script_flocks::IsFlock(registry, object))
	{
		ecs::script_flocks::Destroy(registry, object);
	}
	else if (const auto* spell = registry.TryGet<const ecs::components::Spell>(object);
	         spell != nullptr && Locator::magicSystem::has_value())
	{
		// A shield miracle takes its shield with it at once
		if (spell->spellClass == magic::SpellClass::Shield && Locator::magicShieldSystem::has_value())
		{
			Locator::magicShieldSystem::value().RemoveWithSpell(object);
		}
		// A miracle goes at once with its effect. The effect does not die away.
		Locator::magicSystem::value().DeleteSpell(object);
		ecs::world_objects::Remove(object);
	}
	else
	{
		ecs::world_objects::Remove(object);
	}
}
} // namespace

void ObjectDelete() // 048 OBJECT_DELETE
{
	namespace script_delete = ecs::script_delete;
	const auto mode = Pop().intVal;
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		return;
	}
	const auto* temple = registry.TryGet<const ecs::components::Temple>(object);
	const auto step = script_delete::Choose(mode, {.puzzleGame = registry.AllOf<ecs::components::PuzzleGame>(object),
	                                               .object = IsScriptObject(registry, object),
	                                               .creature = registry.AllOf<ecs::components::Creature>(object),
	                                               .temple = temple != nullptr,
	                                               .templeDestroying = temple != nullptr && temple->destroying});
	// The pieces fly out from the map position of the thing, at the height of the land there plus its altitude
	const auto position = registry.AllOf<Transform>(object) ? ecs::thing_map_place::PointOf(registry, object) : glm::vec3(0.0f);
	switch (step)
	{
	case script_delete::Step::Remove:
		DeleteNow(object);
		return;
	case script_delete::Step::Fizz:
		Locator::creatureFizzSystem::value().SetFizz(object, 1.0f, 2.0f, true);
		break;
	case script_delete::Step::GhostThenRemove:
		ecs::world_objects::LeaveGhost(object);
		DeleteNow(object);
		return;
	case script_delete::Step::BreakUpThenRemove:
		// The pieces fly out from the place where it stood
		Locator::particleRuleSystem::value().ExplodeObject(object, position, script_delete::k_ExplodeSpeed);
		DeleteNow(object);
		return;
	case script_delete::Step::StartTempleDestruction:
		if (Locator::templeDestructionSystem::has_value())
		{
			Locator::templeDestructionSystem::value().Start(object);
		}
		break;
	case script_delete::Step::BreakUpTemple:
		// The temple stays until its destruction ends
		Locator::particleRuleSystem::value().ExplodeObject(object, position, script_delete::k_TempleExplodeSpeed);
		break;
	case script_delete::Step::ClearPuzzle:
		// The puzzle game stays, but its pieces go
		if (Locator::puzzleGameSystem::has_value())
		{
			static_cast<void>(Locator::puzzleGameSystem::value().DeletePieces(object));
		}
		break;
	case script_delete::Step::LetGo:
		break;
	}
	// The script lets go of the thing. A flock or a dance that stays loses its members
	if (registry.Valid(object))
	{
		static_cast<void>(Locator::scriptObjects::value().Disband(object));
	}
}

void CallNear() // 051 CALL_NEAR
{
	// The nearest thing of the type and subtype within the radius of the place
	const auto excludingScripted = Pop().intVal != 0;
	const auto radius = Popf();
	const auto position = PopVec();
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	const auto found = FindForScript(type, subtype, position, radius, excludingScripted);
	Pusho(found == entt::null ? 0u : static_cast<uint32_t>(found));
}

void CallIn() // 055 CALL_IN
{
	const auto excludingScripted = Pop().intVal != 0;
	const auto container = PopObject();
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	auto& registry = Locator::entitiesRegistry::value();
	if (container == entt::null || !registry.Valid(container))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "Cannot find in");
		Pusho(0);
		return;
	}
	if (!IsScriptContainer(registry, container))
	{
		ScriptMessage("Cannot look in object");
		ScriptMessage("Cannot find in");
		Pusho(0);
		return;
	}
	const auto objectType = static_cast<ObjectType>(type);
	// A store in a town is its main storage pit, of any subtype, also when a script holds it
	if (registry.AllOf<ecs::components::Town>(container) && objectType == ObjectType::Store)
	{
		if (const auto pit = ecs::construction::StoragePitOf(container))
		{
			Locator::scriptObjects::value().Register(*pit, false);
			Pusho(static_cast<uint32_t>(*pit));
			return;
		}
		ScriptMessage("Cannot find in");
		Pusho(0);
		return;
	}
	const auto town = registry.AllOf<ecs::components::Town>(container);
	if (town && objectType != ObjectType::Villager && objectType != ObjectType::VillagerChild &&
	    objectType != ObjectType::Animal)
	{
		ScriptMessage("Looking for strange type in Town");
		ScriptMessage("Cannot find in");
		Pusho(0);
		return;
	}
	// The first of its things of the type and subtype, passing over those a script holds when asked to. The animals of
	// a town are the animals in its flocks.
	const auto members = town && objectType == ObjectType::Animal ? ecs::script_flocks::TownAnimals(registry, container)
	                                                              : ContainerMembers(registry, container);
	for (const auto member : members)
	{
		if (!registry.Valid(member) || (excludingScripted && registry.AllOf<ecs::components::InScript>(member)))
		{
			continue;
		}
		const auto kind = ecs::script_find::KindOf(registry, member, ObjectTypes().globe);
		if (kind.has_value() && ecs::script_find::Matches(*kind, objectType, subtype))
		{
			Locator::scriptObjects::value().Register(member, false);
			Pusho(static_cast<uint32_t>(member));
			return;
		}
	}
	ScriptMessage("Cannot find in");
	Pusho(0);
}

namespace
{
/// The first thing of a type and subtype in a container, inside the radius of a place or outside it. The game uses
/// the same search for a town or a flock in the two cases, and only the distance test changes.
void CallInByDistance(bool near)
{
	const auto excludingScripted = Pop().intVal != 0;
	const auto radius = Popf();
	const auto position = PopVec();
	const auto container = PopObject();
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	auto& registry = Locator::entitiesRegistry::value();
	// Not finding one is no mistake: the Pied Piper asks every few seconds for a child near him. Only the closest tracing
	// tells of it
	const auto notFound = [=]() {
		SPDLOG_LOGGER_TRACE(spdlog::get("scripting"), "Cannot find in Near. {}.{}", type, subtype);
		Pusho(0);
	};
	if (container == entt::null || !registry.Valid(container))
	{
		notFound();
		return;
	}
	if (!IsScriptContainer(registry, container))
	{
		ScriptMessage("Cannot look in object");
		notFound();
		return;
	}
	const auto objectType = static_cast<ObjectType>(type);
	const auto town = registry.AllOf<ecs::components::Town>(container);
	if (town && objectType != ObjectType::Villager && objectType != ObjectType::VillagerChild &&
	    objectType != ObjectType::Animal)
	{
		ScriptMessage("Looking for strange type in Town");
		notFound();
		return;
	}
	// The first of its things of the type and subtype on the correct side of the radius, passing over those a script
	// holds when asked to. The animals of a town are the animals in its flocks, the newest flock first.
	const auto at = map_coords::FromMetres({position.x, position.z});
	const auto members = town && objectType == ObjectType::Animal ? ecs::script_flocks::TownAnimals(registry, container)
	                                                              : ContainerMembers(registry, container);
	for (const auto member : members)
	{
		if (!registry.Valid(member) || !registry.AllOf<Transform>(member) ||
		    (excludingScripted && registry.AllOf<ecs::components::InScript>(member)))
		{
			continue;
		}
		const auto kind = ecs::script_find::KindOf(registry, member, ObjectTypes().globe);
		if (!kind.has_value() || !ecs::script_find::Matches(*kind, objectType, subtype))
		{
			continue;
		}
		const float distance = gutils::GetDistanceInMetres(at, ScriptFindPosition(registry, member));
		if (near ? distance > radius : !ecs::script_containers::IsNotNear(distance, radius))
		{
			continue;
		}
		Locator::scriptObjects::value().Register(member, false);
		Pusho(static_cast<uint32_t>(member));
		return;
	}
	notFound();
}
} // namespace

void CallInNear() // 067 CALL_IN_NEAR
{
	CallInByDistance(true);
}

void GetObjectDropped() // 088 GET_OBJECT_DROPPED
{
	// The last thing a creature let go of, none once it has gone; asked only of creatures
	const auto creature = PopObject();
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* dropped = registry.Valid(creature) && registry.AllOf<ecs::components::Creature>(creature)
	                          ? registry.TryGet<const ecs::components::CreatureDroppedObject>(creature)
	                          : nullptr;
	if (registry.Valid(creature) && !registry.AllOf<ecs::components::Creature>(creature))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "GET_OBJECT_DROPPED: only creatures drop things");
	}
	const bool exists = dropped != nullptr && dropped->object != entt::null && registry.Valid(dropped->object);
	Pusho(exists ? static_cast<uint32_t>(dropped->object) : 0);
}

void ClearDroppedByObject() // 089 CLEAR_DROPPED_BY_OBJECT
{
	// The creature forgets what it last let go of
	const auto creature = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (registry.Valid(creature) && registry.AllOf<ecs::components::CreatureDroppedObject>(creature))
	{
		registry.Remove<ecs::components::CreatureDroppedObject>(creature);
	}
}

void CreateReaction() // 090 CREATE_REACTION
{
	// The living around the thing react to it as to the kind of reaction given (the kind is taken as a byte, its
	// last number meaning none). It belongs to no player, so it impresses no one, and its time starts when the first of
	// them takes it up.
	const auto type = static_cast<uint8_t>(Pop().intVal);
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("no reaction for thing");
		return;
	}
	if (type == std::numeric_limits<uint8_t>::max() || !registry.AllOf<Transform>(object) ||
	    !Locator::reactionSystem::has_value())
	{
		return;
	}
	// The reaction starts at the map position of the thing
	Locator::reactionSystem::value().Create({.initiator = object,
	                                         .type = static_cast<Reaction>(type),
	                                         .player = PlayerNames::NEUTRAL,
	                                         .position = ecs::thing_map_place::PointOf(registry, object),
	                                         .playerless = true});
}

void RemoveReaction() // 091 REMOVE_REACTION
{
	// The reactions that the thing started stop. A group stops the reactions of each of its members, not its own.
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("no reaction for thing");
		return;
	}
	if (!Locator::reactionSystem::has_value())
	{
		return;
	}
	auto& reactions = Locator::reactionSystem::value();
	if (IsScriptContainer(registry, object))
	{
		for (const auto member : ContainerMembers(registry, object))
		{
			reactions.RemoveFrom(member);
		}
		return;
	}
	reactions.RemoveFrom(object);
}

void GetTargetObject() // 097 GET_TARGET_OBJECT
{
	// The thing that the creature's plan acts on. After the plan stops, the native gives the thing of the last plan
	// until the creature starts a new plan. The native gives 0 when there is no such thing, or when the thing is gone.
	// When the script gives no object, the native puts nothing on the stack, as the game does.
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("no object");
		return;
	}
	if (!registry.AllOf<ecs::components::Creature>(object))
	{
		ScriptMessage("Only for creatures");
		PushObject(entt::null);
		return;
	}
	const auto* mind = registry.TryGet<const CreatureMindState>(object);
	std::optional<uint32_t> target;
	if (mind != nullptr)
	{
		target = mind->planner.current.has_value() ? mind->planner.current->object : mind->planner.lastObject;
	}
	const auto thing = target.has_value() ? static_cast<entt::entity>(*target) : entt::null;
	PushObject(registry.Valid(thing) ? thing : entt::null);
}

void LookGameThing() // 100 LOOK_GAME_THING
{
	// The advisor comes out and keeps looking at the thing, wherever it goes, until it is gone or told otherwise
	const auto target = PopObject();
	const auto spirit = ScriptHelpSpirit(Pop().intVal);
	if (target == entt::null || !Locator::entitiesRegistry::value().Valid(target))
	{
		ObjectNoLongerValid();
		return;
	}
	if (auto* advisors = ScriptAdvisors(); advisors != nullptr)
	{
		advisors->SpiritLookObject(spirit, entt::to_integral(target));
	}
}

void GetObjectDestination() // 101 GET_OBJECT_DESTINATION
{
	// The place where a living thing goes, with the land under it. A thing that does not live gives 0, 0, 0.
	const auto object = PopObject();
	const auto destination = ecs::script_destination::Of(Locator::entitiesRegistry::value(), object);
	if (!destination.has_value() || !Locator::terrainSystem::has_value())
	{
		PushVec(glm::vec3(0.0f));
		return;
	}
	PushVec(map_coords::ToWorld(Locator::terrainSystem::value(), *destination));
}

void AddReference() // 110 ADD_REFERENCE
{
	// A script takes hold of an object. The game's table says one value comes back, but the game's function pushes none
	// A variable that holds no object references nothing
	if (const auto id = Pop().uintVal; id != 0)
	{
		Locator::scriptObjects::value().AddReference(static_cast<entt::entity>(id));
	}
}

void RemoveReference() // 111 REMOVE_REFERENCE
{
	if (const auto id = Pop().uintVal; id != 0)
	{
		Locator::scriptObjects::value().RemoveReference(static_cast<entt::entity>(id));
	}
}

namespace
{
/// Send the thing towards the place at the speed. No one throws a thing at rest: it gets the given spin, or a random spin
/// when there is none. A thing in flight only changes its velocity.
void SendTowardsPlace(std::optional<glm::vec3> givenSpin)
{
	const auto speed = Popf();
	const auto place = PopVec();
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		return;
	}
	const auto* transform = registry.TryGet<const Transform>(object);
	// The velocity starts at the map position of the thing, at its height above the land there
	const auto velocity =
	    script::property_rules::HeadingVelocity(ecs::thing_map_place::PointOf(registry, object), place, speed);
	// A weather thing takes the velocity as the wind of its storm
	if (Locator::weatherSystem::has_value() &&
	    Locator::weatherSystem::value().ChangeWeatherThing(
	        object, [velocity](ecs::components::Storm& storm) { ecs::script_weather::SetMovement(storm, velocity); }))
	{
		return;
	}
	if (!IsWorldObject(object) || transform == nullptr || !Locator::dynamicsSystem::has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Thing not an object or weather for Physics");
		return;
	}
	auto& dynamics = Locator::dynamicsSystem::value();
	if (registry.AllOf<ecs::components::InPhysics>(object))
	{
		if (auto* entry = dynamics.Find(object); entry != nullptr && entry->body != nullptr)
		{
			entry->body->velocity = velocity;
		}
		return;
	}
	glm::vec3 spin(0.0f);
	if (givenSpin.has_value())
	{
		spin = *givenSpin;
	}
	else
	{
		auto& random = Locator::gameRandom::value();
		spin.x = script::property_rules::HeadingSpin(random.GameFloatRand(script::property_rules::k_HeadingSpinDraw));
		spin.y = script::property_rules::HeadingSpin(random.GameFloatRand(script::property_rules::k_HeadingSpinDraw));
		spin.z = script::property_rules::HeadingSpin(random.GameFloatRand(script::property_rules::k_HeadingSpinDraw));
	}
	dynamics.InitialisePhysics(object, {.velocity = velocity, .spin = spin});
}
} // namespace

void SetHeadingAndSpeed() // 127 SET_HEADING_AND_SPEED
{
	SendTowardsPlace(std::nullopt);
}

void SetHeadingSpeedAndSpin() // Creature Isle 121 SET_HEADING_AND_SPEED
{
	// In Creature Isle, a script can also give the spin of the thing, as it does for the die that the ogre rolls
	SendTowardsPlace(script::property_rules::GivenSpin(PopVec()));
}

void SetAffectedByWind() // 131 SET_AFFECTED_BY_WIND
{
	const auto object = PopObject();
	const auto affected = static_cast<bool>(Pop().intVal);
	if (object == entt::null || !Locator::entitiesRegistry::value().Valid(object))
	{
		ScriptMessage("Invalid thing");
		return;
	}
	// Only a weather thing's storm can be blown along; anything else takes no notice
	if (Locator::weatherSystem::has_value())
	{
		Locator::weatherSystem::value().SetWeatherThingAffectedByWind(object, affected);
	}
}

void GetTargetRelativePos() // 136 GET_TARGET_RELATIVE_POS
{
	// The point at the distance past the second point, on the line from the first point, turned by the angle
	const auto angle = Popf();
	const auto distance = Popf();
	const auto to = PopVec();
	const auto from = PopVec();
	PushVec(script::property_rules::TargetRelativePosition(from, to, distance, angle));
}

void StopPointing() // 137 STOP_POINTING
{
	const auto spirit = ScriptHelpSpirit(Pop().intVal);
	if (auto* advisors = ScriptAdvisors(); advisors != nullptr)
	{
		advisors->SpiritStopPointing(spirit);
	}
}

void StopLooking() // 138 STOP_LOOKING
{
	const auto spirit = ScriptHelpSpirit(Pop().intVal);
	if (auto* advisors = ScriptAdvisors(); advisors != nullptr)
	{
		advisors->SpiritStopLooking(spirit);
	}
}

void LookAtPosition() // 139 LOOK_AT_POSITION
{
	const auto position = PopVec();
	const auto spirit = ScriptHelpSpirit(Pop().intVal);
	if (auto* advisors = ScriptAdvisors(); advisors != nullptr)
	{
		advisors->SpiritLookAtPosition(spirit, position);
	}
}

void CallInNotNear() // 141 CALL_IN_NOT_NEAR
{
	// The first thing of the type and subtype in the container that is farther from the place than the radius
	CallInByDistance(false);
}

void GetObjectState() // 143 GET_OBJECT_STATE
{
	const auto object = PopObject();
	const auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("Thing invalid");
		Pushi(0);
		return;
	}
	// A villager or an animal gives the game's number of the state that it is in for itself
	if (const auto state = FinalGameStateOf(registry, object))
	{
		Pushi(*state);
		return;
	}
	// A creature is a living thing that keeps no such state, so it gives 0
	if (registry.AllOf<ecs::components::Creature>(object))
	{
		Pushi(0);
		return;
	}
	// A puzzle game that nobody has started gives whether it has played
	if (Locator::puzzleGameSystem::has_value())
	{
		if (const auto state = Locator::puzzleGameSystem::value().State(object))
		{
			Pushi(static_cast<int32_t>(*state));
			return;
		}
	}
	ScriptMessage("Thing not a known type for function");
	Pushi(0);
}

void GetInclusionDistance() // 150 GET_INCLUSION_DISTANCE
{
	// The world camera's distance to the fence from its last fence test
	const auto view = ScriptView();
	Pushf(view.has_value() ? view->inclusionDistance : 0.0f);
}

void ReleaseFromScript() // 159 RELEASE_FROM_SCRIPT
{
	Locator::scriptObjects::value().ReleaseFromScript(PopObject());
}

void SetIdMoveable() // 168 SET_ID_MOVEABLE
{
	const auto object = PopObject();
	const auto moveable = static_cast<bool>(Pop().intVal);
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "SET_ID_MOVEABLE: thing not valid");
		return;
	}
	// A thing made unmoveable is held where it is: the physics never takes it
	if (moveable)
	{
		registry.Remove<ecs::components::Immovable>(object);
	}
	else
	{
		registry.AssignOrReplace<ecs::components::Immovable>(object);
	}
}

void SetIdPickupable() // 169 SET_ID_PICKUPABLE
{
	const auto object = PopObject();
	const auto pickupable = Pop().uintVal != 0;
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "SET_ID_PICKUPABLE: thing not valid");
		return;
	}
	// A thing a script says can't be picked up is left by the hand
	if (pickupable)
	{
		registry.Remove<ecs::components::CannotBePickedUp>(object);
	}
	else
	{
		registry.AssignOrReplace<ecs::components::CannotBePickedUp>(object);
	}
}

void SetTarget() // 176 SET_TARGET
{
	// The thing flies with no air drag and gets to the place after the time
	const auto seconds = Popf();
	const auto place = PopVec();
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	const bool valid = object != entt::null && registry.Valid(object);
	if (!valid)
	{
		ScriptMessage("Thing not valid");
	}
	// A time of zero or less, or a time that is not a number, is not a time
	const bool timeValid = seconds > 0.0f;
	if (!timeValid)
	{
		ScriptMessage("Invalid time");
	}
	if (!valid || !timeValid || !IsWorldObject(object) || !Locator::dynamicsSystem::has_value())
	{
		return;
	}
	const auto* transform = registry.TryGet<const Transform>(object);
	if (transform == nullptr)
	{
		return;
	}
	// The arc starts at the map position of the thing, at its height above the land there
	const auto velocity =
	    script::property_rules::TargetVelocity(ecs::thing_map_place::PointOf(registry, object), place, seconds);
	// The game takes the three draws of the spin before it looks at the physics, so it also takes them for a flying thing
	auto& random = Locator::gameRandom::value();
	glm::vec3 spin;
	spin.x = script::property_rules::HeadingSpin(random.GameFloatRand(script::property_rules::k_HeadingSpinDraw));
	spin.y = script::property_rules::HeadingSpin(random.GameFloatRand(script::property_rules::k_HeadingSpinDraw));
	spin.z = script::property_rules::HeadingSpin(random.GameFloatRand(script::property_rules::k_HeadingSpinDraw));
	auto& dynamics = Locator::dynamicsSystem::value();
	if (registry.AllOf<ecs::components::InPhysics>(object))
	{
		// A thing that flies already only changes its velocity
		if (auto* entry = dynamics.Find(object); entry != nullptr && entry->body != nullptr)
		{
			entry->body->velocity = velocity;
			entry->body->SetDrag(0.0f);
		}
		return;
	}
	const auto started = dynamics.InitialisePhysics(object, {.velocity = velocity, .spin = spin});
	if (started.entry != nullptr && started.entry->body != nullptr)
	{
		started.entry->body->SetDrag(0.0f);
	}
}

void WalkPath() // 177 WALK_PATH
{
	const auto to = Popf();
	const auto from = Popf();
	const auto path = Pop().intVal;
	const auto forward = Pop().intVal != 0;
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		ScriptMessage("Thing not valid");
		return;
	}
	if (registry.AllOf<ecs::components::Villager>(object))
	{
		// A villager walks the track at its own speed, then waits for the script
		if (!ecs::villager_script::StartPathWalk(object, path, forward, from, to))
		{
			SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "Cannot load track No {}", path);
		}
		return;
	}
	if (registry.AnyOf<ecs::components::Creature, ecs::components::Animal>(object))
	{
		// TODO(opening): creatures and animals walk the track at their own speed too
		NotImplemented();
		return;
	}
	// The things that move as the game's mobile objects do walk the track, anything else can't
	if (!registry.AnyOf<ecs::components::Shark, ecs::components::MobileObject>(object))
	{
		ScriptMessage("Thing is invalid for move path");
		return;
	}
	static_cast<void>(Locator::walkPathSystem::value().Start(object, path, forward, from, to));
}

void GetWalkPathPercentage() // 179 GET_WALK_PATH_PERCENTAGE
{
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		ScriptMessage("Thing not valid");
		Pushf(1.0f);
		return;
	}
	if (registry.AllOf<ecs::components::Villager>(object))
	{
		// How much of its track it has walked
		// TODO(opening): the game reads the walk of a villager given none to walk; here it has walked the whole way
		Pushf(ecs::villager_script::PathWalkPercentage(object).value_or(1.0f));
		return;
	}
	if (registry.AnyOf<ecs::components::Creature, ecs::components::Animal>(object))
	{
		// TODO(opening): how much of its track a creature or an animal has walked
		NotImplemented();
		Pushf(1.0f);
		return;
	}
	// Anything else, the things walking tracks too, has always walked the whole way
	Pushf(1.0f);
}

void IsOfType() // 192 IS_OF_TYPE
{
	// Whether a thing is of a script type and subtype, the subtype 5000 meaning any of the type
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	const auto object = PopObject();
	constexpr int32_t k_LastType = 41;
	if (type < 1 || type > k_LastType)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Script object type {} out of range", type);
		Pushb(false);
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ObjectNoLongerValid();
		Pushb(false);
		return;
	}
	const auto kind = ecs::script_find::KindOf(registry, object, ObjectTypes().globe);
	Pushb(kind.has_value() && ecs::script_find::Matches(*kind, static_cast<ObjectType>(type), subtype));
}

void SetDolphinMove() // Creature Isle 488 SET_DOLPHIN_MOVE
{
	// The dolphin swims to the first place, then to the second place and back, and it waits at each place
	const auto to = PopVec();
	const auto from = PopVec();
	const auto object = PopObject();
	const auto place = [](const glm::vec3& point) {
		return map_coords::MapCoords {.x = map_coords::ToFixed(point.x), .z = map_coords::ToFixed(point.z), .altitude = 0.0f};
	};
	if (object == entt::null || !Locator::dolphinSystem::has_value() ||
	    !Locator::dolphinSystem::value().StartTrip(object, place(from), place(to)))
	{
		ScriptMessage("That's not a dolphin");
	}
}

void FireGun() // Creature Isle 494 FIRE_GUN
{
	const auto object = PopObject();
	if (object == entt::null || !Locator::waterCannonSystem::has_value() || !Locator::waterCannonSystem::value().Fire(object))
	{
		ScriptMessage("That's not a cannon");
	}
}

void GunAnglePitch() // Creature Isle 495 GUN_ANGLE_PITCH
{
	const auto down = Popf();
	const auto across = Popf();
	const auto object = PopObject();
	if (object == entt::null || !Locator::waterCannonSystem::has_value() ||
	    !Locator::waterCannonSystem::value().Aim(object, across, down))
	{
		ScriptMessage("That's not a cannon");
	}
}

void ClearHitObject() // 193 CLEAR_HIT_OBJECT
{
	// The physics forgets the last thing hit and what hit it
	Locator::dynamicsSystem::value().RecordHit(entt::null, entt::null);
}

void GameThingHit() // 194 GAME_THING_HIT
{
	const auto object = PopObject();
	if (object == entt::null || !Locator::entitiesRegistry::value().Valid(object))
	{
		ObjectNoLongerValid();
		Pushb(false);
		return;
	}
	// Whether it is the thing the physics last saw hit, until a script clears it
	const auto hit = Locator::dynamicsSystem::value().GetHitObject();
	if (hit == object)
	{
		Pushb(true);
		return;
	}
	// The physics sees only the dome of a shield miracle. A hit on the dome is also a hit on its miracle (deviation 180).
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* shield =
	    hit != entt::null && registry.Valid(hit) ? registry.TryGet<const ecs::components::MagicShield>(hit) : nullptr;
	Pushb(shield != nullptr && shield->spell == object);
}

namespace
{
/// The walk speed of a thing in metres a turn, as the slowest speed of a group reads it: an animal's speed also when it
/// is dead, a villager's speed of its walk, and 0 for a thing that does not walk
float WalkSpeedOf(const ecs::Registry& registry, entt::entity thing)
{
	if (const auto* animal = registry.TryGet<const ecs::components::Animal>(thing); animal != nullptr)
	{
		return animals::SpeedForScript(animal->move.speed, false);
	}
	if (const auto* wallHug = registry.TryGet<const ecs::components::WallHug>(thing); wallHug != nullptr)
	{
		return ecs::villager_script_rules::WalkSpeedToScriptSpeed(wallHug->speed);
	}
	return 0.0f;
}
} // namespace

void GetSlowestSpeed() // 198 GET_SLOWEST_SPEED
{
	// The lowest walk speed of the members of a town, a flock or a dance
	const auto container = PopObject();
	const auto& registry = Locator::entitiesRegistry::value();
	if (container == entt::null || !registry.Valid(container))
	{
		ObjectNoLongerValid();
		Pushf(0.0f);
		return;
	}
	if (!IsScriptContainer(registry, container))
	{
		ScriptMessage("Object not container");
		Pushf(0.0f);
		return;
	}
	std::vector<float> speeds;
	for (const auto member : ContainerMembers(registry, container))
	{
		speeds.push_back(WalkSpeedOf(registry, member));
	}
	Pushf(ecs::script_containers::SlowestSpeed(speeds));
}

void GetObjectHeld199() // 199 GET_OBJECT_HELD
{
	// What the hand of this computer holds, if anything: a thing it took hold of, else the miracle in it. In a network
	// game each computer reads the hand of its own god, thus a script that acts on the answer can part the game
	// (vanilla-bugs row 497).
	auto held = Locator::handGrabSystem::has_value() ? Locator::handGrabSystem::value().GetHeld() : std::nullopt;
	if (!held.has_value() && Locator::magicSystem::has_value())
	{
		held = Locator::magicSystem::value().GetHeldSeed();
	}
	if (!held.has_value() || !Locator::entitiesRegistry::value().Valid(*held))
	{
		PushObject(entt::null);
		return;
	}
	Locator::scriptObjects::value().Register(*held, false);
	PushObject(*held);
}

void GetHitObject() // 224 GET_HIT_OBJECT
{
	// The last thing a body in the physics hit, none once it has gone
	const auto hit = Locator::dynamicsSystem::value().GetHitObject();
	Pusho(hit == entt::null ? 0 : static_cast<uint32_t>(hit));
}

void GetObjectWhichHit() // 225 GET_OBJECT_WHICH_HIT
{
	// What hit it, none once it has gone
	const auto hitter = Locator::dynamicsSystem::value().GetObjectWhichHit();
	Pusho(hitter == entt::null ? 0 : static_cast<uint32_t>(hitter));
}

void GetLastObjectWhichHitLand() // Creature Isle 517 GET_LAST_OBJECT_WHICH_HIT_LAND
{
	// The last thing whose body touched the land, none once it has gone
	const auto landed = Locator::dynamicsSystem::value().GetLastObjectWhichHitLand();
	Pusho(landed == entt::null ? 0 : static_cast<uint32_t>(landed));
}

void ClearHitLandObject() // Creature Isle 518 CLEAR_HIT_LAND_OBJECT
{
	Locator::dynamicsSystem::value().ClearHitLandObject();
}

void CreateWithAngleAndScale() // 252 CREATE_WITH_ANGLE_AND_SCALE
{
	// The angle is given in degrees
	const auto position = PopVec();
	const auto subtype = Pop().intVal;
	const auto type = Pop().intVal;
	const auto scale = Popf();
	const auto angle = script::create_rules::AngleFromDegrees(Popf());
	CreateForScript(type, subtype, position, angle, scale);
}

namespace
{
/// Sets a street lantern or a country lantern active: its flames then burn by day too
void SetLanternActive(entt::entity lantern, bool active)
{
	Locator::entitiesRegistry::value().Each<ecs::components::VillageLight>(
	    [lantern, active](ecs::components::VillageLight& light) {
		    if (light.owner == lantern)
		    {
			    light.burnsByDay = active;
		    }
	    });
}

/// Sets a thing active, or not. `lanterns` tells whether the game knows an active lantern.
void SetThingActive(bool lanterns)
{
	const auto object = PopObject();
	const auto active = Pop().intVal != 0;
	if (object == entt::null)
	{
		ObjectNoLongerValid();
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	if (registry.AllOf<ecs::components::ScriptHighlight>(object))
	{
		Locator::scriptHighlightSystem::value().SetActive(object, active);
		return;
	}
	// A dispenser set active floats a new bubble at once
	if (registry.AllOf<ecs::components::SpellDispenser>(object))
	{
		Locator::magicSystem::value().SetDispenserActive(object, active);
		return;
	}
	// A scaffold set active starts its building at once where it stands, for no player. Set inactive, it does nothing.
	if (registry.AllOf<ecs::components::Scaffold>(object))
	{
		if (active && Locator::workshopSystem::has_value())
		{
			Locator::workshopSystem::value().ForceBuild(object, std::nullopt);
		}
		return;
	}
	if (lanterns && registry.AllOf<ecs::components::StreetLantern>(object))
	{
		SetLanternActive(object, active);
		return;
	}
	SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Invalid object type");
}
} // namespace

void SetActive() // 255 SET_ACTIVE
{
	SetThingActive(false);
}

void SetActiveOfIsle() // SET_ACTIVE of Creature Isle, which knows a lantern too
{
	SetThingActive(true);
}

void ThingValid() // 256 THING_VALID
{
	// No object, one that has gone or one no longer to be dealt with is not valid; a town is valid while any of it stands
	const auto object = PopObject();
	const auto* town =
	    object != entt::null ? Locator::entitiesRegistry::value().TryGet<const ecs::components::Town>(object) : nullptr;
	Pushb(object != entt::null && (town == nullptr || !TownCompletelyDestroyed(*town)));
}

void RemoveReactionOfType() // 258 REMOVE_REACTION_OF_TYPE
{
	// The reactions of that kind the thing made go; a group's are those its members made
	const auto type = static_cast<Reaction>(Pop().intVal);
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("no reaction for thing");
		return;
	}
	if (!Locator::reactionSystem::has_value())
	{
		return;
	}
	auto& reactions = Locator::reactionSystem::value();
	if (IsScriptContainer(registry, object))
	{
		for (const auto member : ContainerMembers(registry, object))
		{
			reactions.RemoveFrom(member, type);
		}
		return;
	}
	reactions.RemoveFrom(object, type);
}

void GetObjectFade() // 265 GET_OBJECT_FADE
{
	// How much of its script fade a mist did, from 0 to 1. Any other object gives 1.
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("Thing deleted");
		Pushf(1.0f);
		return;
	}
	const auto* mist = registry.TryGet<const ecs::components::Mist>(object);
	if (mist == nullptr)
	{
		ScriptMessage("Must be mist object!");
		Pushf(1.0f);
		return;
	}
	// A mist that no script faded has no fade turns, so it gives 0 / 0 as a fade of 0 seconds does
	Pushf(mists::FadeDone(mist->fadeElapsed, mist->fadeTurns));
}

void GetObjectHeld273() // 273 GET_OBJECT_HELD
{
	// What a creature holds in its hand, if anything
	const auto creature = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (creature == entt::null || !registry.Valid(creature))
	{
		ScriptMessage("No creature");
		PushObject(entt::null);
		return;
	}
	if (!registry.AllOf<ecs::components::Creature>(creature))
	{
		ScriptMessage("Not creature");
		PushObject(entt::null);
		return;
	}
	const auto held = Locator::creatureObjectActionSystem::has_value()
	                      ? Locator::creatureObjectActionSystem::value().GetCarried(creature)
	                      : std::nullopt;
	if (!held.has_value())
	{
		PushObject(entt::null);
		return;
	}
	Locator::scriptObjects::value().Register(*held, false);
	PushObject(*held);
}

void SetSkeleton() // 291 SET_SKELETON
{
	const auto object = PopObject();
	const auto enable = Pop().intVal != 0;
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("Thing not valid");
		return;
	}
	// A group makes each of its members a skeleton, or themselves again. An animal or a creature gets only the mark;
	// anything that does not live is left as it is.
	if (IsScriptContainer(registry, object))
	{
		for (const auto member : ContainerMembers(registry, object))
		{
			villager_skeleton::SetByScript(member, enable);
		}
		return;
	}
	villager_skeleton::SetByScript(object, enable);
}

void IsSkeleton() // 292 IS_SKELETON
{
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		ScriptMessage("Thing not valid");
		Pushb(false);
		return;
	}
	// Only a villager, animal or creature that a script made a skeleton is one; a body lying as bones is not
	Pushb(villager_skeleton::Is(object));
}

void SetIndestructable() // 298 SET_INDESTRUCTABLE
{
	const auto object = PopObject();
	const bool indestructible = (Pop().uintVal & 1u) != 0;
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "SET_INDESTRUCTABLE: thing not valid");
		return;
	}
	const auto mark = [&registry, indestructible](entt::entity thing) {
		if (indestructible)
		{
			registry.AssignOrReplace<ecs::components::Indestructible>(thing);
		}
		else
		{
			registry.Remove<ecs::components::Indestructible>(thing);
		}
	};
	// A town, a flock or a dance is marked through each of its members, not itself. Anything else is marked itself.
	if (IsScriptContainer(registry, object))
	{
		std::ranges::for_each(ContainerMembers(registry, object), mark);
		return;
	}
	mark(object);
}

void SetOpenClose() // 307 SET_OPEN_CLOSE
{
	const auto object = PopObject();
	// The script's word is kept as it is: 1 opens, 0 closes
	const auto open = static_cast<int32_t>(Pop().uintVal);
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "SET_OPEN_CLOSE: thing not found");
		return;
	}
	if (!Locator::animatedStaticSystem::has_value() || !Locator::animatedStaticSystem::value().SetOpenState(object, open))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "SET_OPEN_CLOSE: thing must be an animated static");
	}
}

void SetIntroBuilding() // 308 SET_INTRO_BUILDING
{
	// The lowest bit of the value tells the builders that need wood to walk away from their sites and wait for it
	Locator::entitiesRegistry::value().Context().scriptBuildersWaitForWood = (Pop().uintVal & 1u) != 0;
}

void CallNearInState() // 316 CALL_NEAR_IN_STATE
{
	// The nearest living thing of the type and subtype in the state, in the cells within the radius of the place
	const auto excludingScripted = Pop().intVal != 0;
	const auto radius = Popf();
	const auto position = PopVec();
	const auto state = Pop().uintVal;
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	const auto found = FindForScript(type, subtype, position, radius, excludingScripted, state);
	Pusho(found == entt::null ? 0u : static_cast<uint32_t>(found));
}

void ObjectInfoBits() // 320 OBJECT_INFO_BITS
{
	// What the gate stones laid in a plinth are worth: ape 1, tiger 2, cow 4. Asked of anything else, the original
	// reports the error and pushes no answer at all, so the script's next pop finds whatever lies below.
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "OBJECT_INFO_BITS: thing not valid");
		return;
	}
	const auto value = Locator::animatedStaticSystem::has_value()
	                       ? Locator::animatedStaticSystem::value().GateStoneValue(object)
	                       : std::nullopt;
	if (!value.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "OBJECT_INFO_BITS: thing must be an animated static");
		return;
	}
	Pushf(static_cast<float>(*value));
}

void ConfinedObject() // 322 CONFINED_OBJECT
{
	// The creature is kept within the radius of the point, on the ground, while no working leash is on it
	const auto radius = Popf();
	const auto point = PopVec();
	const auto creature = CreatureForNative(PopObject());
	if (!creature.has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& leash = registry.TryGet<ecs::components::CreatureLeash>(*creature) != nullptr
	                  ? registry.Get<ecs::components::CreatureLeash>(*creature)
	                  : registry.Assign<ecs::components::CreatureLeash>(*creature);
	const auto area = script::creature_rules::ConfinementFor(point, radius);
	leash.confinementCentre = area.centre;
	leash.confinementRadius = area.radius;
}

void ClearConfinedObject() // 323 CLEAR_CONFINED_OBJECT
{
	// The creature is free of the area it is kept in
	const auto creature = CreatureForNative(PopObject());
	if (!creature.has_value())
	{
		return;
	}
	if (auto* leash = Locator::entitiesRegistry::value().TryGet<ecs::components::CreatureLeash>(*creature))
	{
		leash->confinementRadius = 0.0f;
	}
}

namespace
{
/// The specials of PLAY_JC_SPECIAL that both games play in the same way. The others do nothing in the base game.
void PlaySharedJcSpecial(int32_t special)
{
	switch (special)
	{
	case 14:
	case 15:
		// The camera's bookmarks are shown and taken again, or put away
		Locator::cameraBookmarkSystem::value().SetEnabled(special == 14);
		return;
	case 0:
	case 1:
	case 2:
	case 4:
	case 5:
		// The opening's light from the sky, the camera chasing it, and the hand that lifts the boy from the sea and sets
		// him down beside his parents
		Locator::introSystem::value().Play(special);
		return;
	case 3:
		// TODO(opening): the clouds' effect, which no script uses
		NotImplemented(special);
		return;
	case 6:
		// The explorers push their boat into the sea and sail away
		Locator::boatLaunchSystem::value().Play();
		return;
	default:
		// The others do nothing
		return;
	}
}
} // namespace

void PlayJcSpecial() // 326 PLAY_JC_SPECIAL
{
	PlaySharedJcSpecial(Pop().intVal);
}

void PlayJcSpecialOfIsle() // Creature Isle 319 PLAY_JC_SPECIAL
{
	// Creature Isle adds the specials 20 to 32. The specials of the base game do the same work.
	constexpr int32_t k_BoatArrival = 20;
	constexpr int32_t k_BoatArrivalEnd = 21;
	constexpr int32_t k_StartEye = 23;
	constexpr int32_t k_EndEye = 24;
	constexpr int32_t k_ZoomEye = 25;
	constexpr int32_t k_BoatLaunch = 26;
	constexpr int32_t k_BoatLaunchEnd = 27;
	constexpr int32_t k_BoatCrash = 28;
	constexpr int32_t k_BoatCrashAgain = 29;
	constexpr int32_t k_BoatCrashEnd = 30;
	constexpr int32_t k_InfluenceOn = 31;
	constexpr int32_t k_InfluenceOff = 32;
	const auto special = Pop().intVal;
	switch (special)
	{
	case k_BoatArrival:
		// The boat of the missionaries comes in from the sea
		Locator::boatLaunchSystem::value().PlayArrival(ecs::boat_launch::k_ArrivalStart);
		return;
	case k_BoatArrivalEnd:
	case k_BoatLaunchEnd:
	case k_BoatCrashEnd:
		// The boat film goes at once
		Locator::boatLaunchSystem::value().Stop();
		return;
	case k_BoatLaunch:
		// The boat of the missionaries leaves with one sailor on its deck
		Locator::boatLaunchSystem::value().PlayIsleFilm(ecs::boat_launch::Film::IsleLaunch);
		return;
	case k_BoatCrash:
		Locator::boatLaunchSystem::value().PlayIsleFilm(ecs::boat_launch::Film::Crash);
		return;
	case k_BoatCrashAgain:
		Locator::boatLaunchSystem::value().PlayIsleFilm(ecs::boat_launch::Film::ShortCrash);
		return;
	case k_InfluenceOn:
	case k_InfluenceOff:
		// The border of the influence, the light columns and the symbols of belief show or go from the land
		if (Locator::influenceSystem::has_value())
		{
			Locator::influenceSystem::value().SetDisplaysShown(special == k_InfluenceOn);
		}
		return;
	case k_EndEye:
		// No eye can exist, because no script of Creature Isle starts one. Thus the end of the eye does nothing.
		return;
	case k_StartEye:
	case k_ZoomEye:
		// TODO(creature-isle): the eye over the screen. No script of Creature Isle uses these specials.
		NotImplemented(special);
		return;
	default:
		PlaySharedJcSpecial(special);
		return;
	}
}

void IsPlayingJcSpecial() // 327 IS_PLAYING_JC_SPECIAL
{
	// Every special counts as playing, but for whether the hand's lifting clip has come round
	constexpr int32_t k_LiftComeRound = 13;
	const auto special = Pop().intVal;
	Pushb(special != k_LiftComeRound || Locator::introSystem::value().HasLiftFinished());
}

namespace
{
/// The orders of THING_JC_SPECIAL that both games give in the same way
void GiveThingSpecial(entt::entity target, ecs::high_detail_rules::ThingSpecial special, bool on)
{
	if (special == ecs::high_detail_rules::ThingSpecial::NeverFade)
	{
		// The one order any thing takes, drawn in high detail or not: it stays in view however far off it is, whatever
		// `on` says
		Locator::entitiesRegistry::value().AssignOrReplace<ecs::components::NeverFades>(target);
		return;
	}
	// The other orders are for a thing drawn in high detail and are ignored by anything else
	const bool drawnInHighDetail = Locator::highDetailSystem::value().Order(target, special, on);
	if (drawnInHighDetail && special == ecs::high_detail_rules::ThingSpecial::ReleaseIntroSpecials)
	{
		// Given to one drawn in high detail, the opening's light, its hand and its chasing camera all go
		Locator::introSystem::value().ReleaseAll();
	}
}
} // namespace

void ThingJcSpecial() // 349 THING_JC_SPECIAL
{
	const auto target = PopObject();
	const auto special = static_cast<ecs::high_detail_rules::ThingSpecial>(Pop().intVal);
	const auto on = Pop().intVal != 0;
	if (target == entt::null || !Locator::entitiesRegistry::value().Valid(target))
	{
		ObjectNoLongerValid();
		return;
	}
	GiveThingSpecial(target, special, on);
}

void ThingJcSpecialOfIsle() // Creature Isle 342 THING_JC_SPECIAL
{
	// In Creature Isle, a fourth value is on the top of the stack. Only the raise of a plinth uses it: it is the number of
	// the plinth, with its fraction cut off.
	constexpr int32_t k_RaisePlinth = 22;
	const auto plinth = static_cast<int32_t>(Pop().floatVal);
	const auto target = PopObject();
	const auto special = Pop().intVal;
	const auto on = Pop().intVal != 0;
	if (target == entt::null || !Locator::entitiesRegistry::value().Valid(target))
	{
		ObjectNoLongerValid();
		return;
	}
	if (special == k_RaisePlinth)
	{
		// The plinth of the Dojo rises, whatever `on` says
		Locator::dojoPlinthSystem::value().Raise(target, plinth);
		return;
	}
	GiveThingSpecial(target, static_cast<ecs::high_detail_rules::ThingSpecial>(special), on);
}

void CreateRandomVillagerOfTribe() // 353 CREATE_RANDOM_VILLAGER_OF_TRIBE
{
	const auto position = PopVec();
	const auto tribe = Pop().intVal;
	// Any of the tribe's kinds of villager, a grown-up, belonging to no town and left to decide for itself what to do
	const auto draw = Locator::gameRandom::value().GameRand(script::create_rules::k_VillagersPerTribe);
	const auto& infos = Locator::infoConstants::value().villager;
	const auto row = script::create_rules::TribeVillagerRow(tribe, draw, infos.size());
	if (!row.has_value())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Villager not created");
		Pusho(0);
		return;
	}
	const auto villager = VillagerArchetype::Create(position, position, static_cast<VillagerInfo>(*row),
	                                                infos.at(*row).grownUpAge, VillagerArchetype::Joins::Nobody);
	RegisterCreated(villager);
	Pusho(static_cast<uint32_t>(villager));
}

void SexIsMale() // 358 SEX_IS_MALE
{
	// Only a villager can be female: anything else, or a thing that has gone, answers male
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	const auto* villager =
	    object != entt::null && registry.Valid(object) ? registry.TryGet<const ecs::components::Villager>(object) : nullptr;
	Pushb(villager == nullptr || villager->sex == ecs::components::Villager::Sex::MALE);
}

void IsActive() // 361 IS_ACTIVE
{
	const auto object = PopObject();
	if (object == entt::null)
	{
		ObjectNoLongerValid();
		Pushb(false);
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	if (const auto* highlight = registry.TryGet<const ecs::components::ScriptHighlight>(object); highlight != nullptr)
	{
		Pushb(highlight->active);
		return;
	}
	if (const auto* dispenser = registry.TryGet<const ecs::components::SpellDispenser>(object); dispenser != nullptr)
	{
		Pushb(dispenser->timer.active);
		return;
	}
	// A reward is active once the player has tapped it open
	if (registry.AllOf<ecs::components::Reward>(object))
	{
		Pushb(Locator::rewardSystem::has_value() && Locator::rewardSystem::value().IsOpened(object));
		return;
	}
	// Nothing else is ever active
	Pushb(false);
}

void CallFlying() // 383 CALL_FLYING
{
	// The first thing of the type and subtype in the physics within the radius of the place, measured across the land:
	// the search examines the bodies in the order of the physics' list
	const auto excludingScripted = Pop().intVal != 0;
	const auto radius = Popf();
	const auto position = PopVec();
	const auto subtype = Pop().uintVal;
	const auto type = Pop().intVal;
	if (!Locator::dynamicsSystem::has_value())
	{
		Pusho(0);
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto at = map_coords::FromMetres({position.x, position.z});
	const auto objectType = static_cast<ObjectType>(type);
	entt::entity found = entt::null;
	Locator::dynamicsSystem::value().ForEachEntry([&](const ecs::PhysicsEntry& entry) {
		const auto thing = entry.entity;
		if (found != entt::null || !registry.Valid(thing) || !registry.AllOf<Transform>(thing))
		{
			return;
		}
		// The excluding variant does not use a thing that a script holds already
		if (excludingScripted && registry.AllOf<ecs::components::InScript>(thing))
		{
			return;
		}
		const auto kind = ecs::script_find::KindOf(registry, thing, ObjectTypes().globe);
		if (!kind.has_value() || !ecs::script_find::Matches(*kind, objectType, subtype))
		{
			return;
		}
		if (gutils::GetDistanceInMetres(at, ScriptFindPosition(registry, thing)) <= radius)
		{
			found = thing;
		}
	});
	if (found == entt::null)
	{
		Pusho(0);
		return;
	}
	Locator::scriptObjects::value().Register(found, false);
	Pusho(static_cast<uint32_t>(found));
}

void SetObjectFadeIn() // 384 SET_OBJECT_FADE_IN
{
	// A creature drops out of sight at once (with the energise sound) and fizzes back in over the seconds given. The
	// game fades nothing else in: any other object is only reported.
	const auto seconds = Popf();
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Object dead man!");
		return;
	}
	if (!registry.AllOf<ecs::components::Creature>(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "SET_OBJECT_FADE_IN: only creatures fade in");
		return;
	}
	auto& fizz = Locator::creatureFizzSystem::value();
	fizz.SetFizz(object, 1.0f, 0.0f, false);
	fizz.SetFizz(object, 0.0f, seconds, false);
}

void SquareRoot() // 397 SQUARE_ROOT
{
	// The game does not check the value: a negative value gives the FPU's NaN
	Pushf(x87::SqrtAsFpu(Popf()));
}

void RestartObject() // 406 RESTART_OBJECT
{
	// A maze puzzle starts again. Any other thing does not change.
	const auto object = PopObject();
	if (object == entt::null || !Locator::entitiesRegistry::value().Valid(object))
	{
		ScriptMessage("Object should be alive!");
		return;
	}
	if (Locator::puzzleGameSystem::has_value())
	{
		Locator::puzzleGameSystem::value().Restart(object);
	}
}

void SetObjectCarrying() // 440 SET_OBJECT_CARRYING
{
	// A villager holds the object the script gives. The next change of its state animation can replace it, but not
	// while the villager is under the script.
	const auto carried = ecs::script_containers::CarriedObjectFromScript(Pop().uintVal);
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	auto* villager =
	    object != entt::null && registry.Valid(object) ? registry.TryGet<ecs::components::Villager>(object) : nullptr;
	if (villager == nullptr)
	{
		ScriptMessage("Villager invalid!");
		return;
	}
	villager->carried = static_cast<CarriedObject>(carried);
}

void GetTimeSinceObjectAttacked() // 442 GET_TIME_SINCE_OBJECT_ATTACKED
{
	const auto town = PopObject();
	const auto player = ScriptPlayerName(Popf());
	auto& registry = Locator::entitiesRegistry::value();
	// Only a town keeps a record of attacks. Any other thing gives the largest float.
	const auto* aggression = registry.Valid(town) ? registry.TryGet<const ecs::components::TownAggression>(town) : nullptr;
	if (aggression == nullptr || !Locator::time::has_value())
	{
		Pushf(std::numeric_limits<float>::max());
		return;
	}
	const auto msPerTurn =
	    std::chrono::duration_cast<std::chrono::milliseconds>(ecs::systems::TimeSystemInterface::k_TurnDuration);
	Pushf(ecs::town_aggression::SecondsSinceAttacked(aggression->record, player, Locator::time::value().GetTurn(),
	                                                 static_cast<uint32_t>(msPerTurn.count())));
}

namespace
{
/// What the search for the dead looks at in a thing
script::dead_living::LivingFacts DeadLivingFactsOf(const ecs::Registry& registry, entt::entity thing)
{
	using script::dead_living::LivingFacts;
	if (registry.AllOf<ecs::components::Villager>(thing))
	{
		const auto* action = registry.TryGet<const ecs::components::LivingAction>(thing);
		if (action == nullptr || !Locator::livingActionSystem::has_value())
		{
			return {};
		}
		return {.kind = LivingFacts::Kind::Villager,
		        .deathMark = registry.AllOf<ecs::components::VillagerDeath>(thing),
		        .topState = action->states.at(static_cast<size_t>(ecs::components::LivingAction::Index::Top)),
		        .finalState = static_cast<uint8_t>(Locator::livingActionSystem::value().VillagerGetFinalState(*action))};
	}
	if (const auto* animal = registry.TryGet<const ecs::components::Animal>(thing))
	{
		// Of the animal states, only the dead state has the game's number of the dead state
		return {.kind = LivingFacts::Kind::Animal,
		        .deathMark = animal->dying,
		        .topState =
		            animal->state == ecs::components::AnimalState::Dead ? script::dead_living::k_DeadState : uint8_t {0},
		        .life = animal->life};
	}
	return {};
}
} // namespace

void GetDeadLiving() // 446 GET_DEAD_LIVING
{
	// The nearest dead villager or animal in the cells within the radius of the point. A thing farther than the radius
	// in these cells also counts. The script then holds the thing.
	const auto radius = Popf();
	const auto position = PopVec();
	const auto at = map_coords::FromMetres({position.x, position.z});
	const auto found = ecs::script_find::FindNearest(at, radius, [](glm::ivec2 cell) {
		const auto& registry = Locator::entitiesRegistry::value();
		std::vector<ecs::script_find::Candidate> dead;
		for (const auto thing : Locator::entitiesMap::value().GetAllInCell(cell))
		{
			if (registry.Valid(thing) && registry.AllOf<Transform>(thing) &&
			    script::dead_living::IsDead(DeadLivingFactsOf(registry, thing)))
			{
				dead.push_back({.entity = thing, .at = ScriptFindPosition(registry, thing)});
			}
		}
		return dead;
	});
	if (found == entt::null)
	{
		Pusho(0);
		return;
	}
	Locator::scriptObjects::value().Register(found, false);
	Pusho(static_cast<uint32_t>(found));
}

void CanBeLeashed() // Creature Isle 498 CAN_BE_LEASHED
{
	// In Creature Isle, the script allows or stops the leash on any thing. The function does not examine the type of the
	// thing.
	const auto object = PopObject();
	const bool allowed = Pop().uintVal != 0;
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		return;
	}
	if (allowed)
	{
		registry.Remove<ecs::components::CannotBeLeashed>(object);
	}
	else if (!registry.AllOf<ecs::components::CannotBeLeashed>(object))
	{
		registry.Assign<ecs::components::CannotBeLeashed>(object);
	}
}

void EnableObjectImmuneToSpells() // Creature Isle 524 ENABLE_OBJECT_IMMUNE_TO_SPELLS
{
	// In Creature Isle, the script makes a creature immune to the miracles that the hand casts on things, or ends this.
	// The function does nothing to a thing that is not a creature.
	const auto object = PopObject();
	const bool immune = Pop().uintVal != 0;
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object) || !registry.AllOf<ecs::components::Creature>(object))
	{
		return;
	}
	if (!immune)
	{
		registry.Remove<ecs::components::ImmuneToSpells>(object);
	}
	else if (!registry.AllOf<ecs::components::ImmuneToSpells>(object))
	{
		registry.Assign<ecs::components::ImmuneToSpells>(object);
	}
}

void SetObjectNavigation() // Creature Isle 479 SET_OBJECT_NAVIGATION
{
	// In Creature Isle, the script turns the navigation of a creature off or on. With the navigation off, the route of
	// the creature goes round the land that it cannot walk on, but straight through the things on the land. The function
	// does nothing to a thing that is not a creature.
	const auto object = PopObject();
	const bool navigation = Pop().uintVal != 0;
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object) || !registry.AllOf<ecs::components::Creature>(object))
	{
		return;
	}
	ecs::SetCreatureNavigation(registry, object, navigation);
}

void ClearSpellsOnObject() // Creature Isle 523 CLEAR_SPELLS_ON_OBJECT
{
	// In Creature Isle, the script brings each miracle on a creature to its end: none holds on, and one that holds now
	// finishes at the next turn. The function does nothing to a thing that is not a creature.
	const auto object = PopObject();
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object) || !registry.AllOf<ecs::components::Creature>(object))
	{
		return;
	}
	if (auto* spells = registry.TryGet<ecs::components::CreatureSpells>(object))
	{
		static_cast<void>(creature_spells::TryFinishAll(spells->spells));
	}
}

void IsObjectImmuneToSpells() // Creature Isle 525 IS_OBJECT_IMMUNE_TO_SPELLS
{
	// In Creature Isle, true when a script made the thing immune to miracles. Only a creature can be immune.
	// The original Creature Isle gives no result when it does not find the object. openblack gives false.
	const auto object = PopObject();
	const auto& registry = Locator::entitiesRegistry::value();
	Pushb(object != entt::null && registry.Valid(object) && registry.AllOf<ecs::components::ImmuneToSpells>(object));
}

void GetObjectEp() // Creature Isle 466 GET_OBJECT_EP
{
	// In Creature Isle, the script gets the world position of a numbered point of the model of a thing. The model
	// keeps the point in its own space, and the matrix of the thing moves the point into the world. A thing that has
	// gone, or a model with no such point, gives the origin.
	const auto object = PopObject();
	const auto point = x87::ToInteger(Popf());
	auto& registry = Locator::entitiesRegistry::value();
	if (object == entt::null || !registry.Valid(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "thing invalid!");
		PushVec(glm::vec3(0.0f));
		return;
	}
	const auto* transform = registry.TryGet<const Transform>(object);
	const auto* mesh = registry.TryGet<const ecs::components::Mesh>(object);
	if (transform == nullptr || mesh == nullptr || point < 0 || !Locator::resources::has_value() ||
	    !Locator::resources::value().GetMeshes().Contains(mesh->id))
	{
		PushVec(glm::vec3(0.0f));
		return;
	}
	const auto& points = Locator::resources::value().GetMeshes().Handle(mesh->id)->GetExtraMetrics();
	if (static_cast<size_t>(point) >= points.size())
	{
		PushVec(glm::vec3(0.0f));
		return;
	}
	const auto matrix =
	    ecs::workshop::BuildingMatrix(ecs::placed_turn::AnglesOf(registry, object), ecs::placed_turn::CanLean(registry, object),
	                                  transform->scale.x, transform->position);
	PushVec(ecs::workshop::SpecialPointOf(points.at(static_cast<size_t>(point)), matrix));
}

void SetBookmarkOnObject() // Creature Isle 499 SET_BOOKMARK_ON_OBJECT
{
	// In Creature Isle, a script keeps the camera bookmarks off a thing. Its scripts put no bookmark on a thing.
	const auto object = PopObject();
	if (Pop().intVal != 0)
	{
		NotImplemented();
		return;
	}
	if (object == entt::null || !Locator::cameraBookmarkSystem::has_value())
	{
		return;
	}
	auto& bookmarks = Locator::cameraBookmarkSystem::value();
	const auto kept = bookmarks.GetPlayerBookmarks();
	for (size_t slot = 0; slot < kept.slots.size(); ++slot)
	{
		if (kept.IsOn(slot, object))
		{
			bookmarks.ClearBookmark(slot);
		}
	}
}

} // namespace openblack::chlapi
