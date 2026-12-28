/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ComputerPlayerSystem.h"

#include <cstring>

#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <fmt/ranges.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GameRandom.h"
#include "ComputerGameHandObjects.h"
#include "ComputerMindCreature.h"
#include "ComputerMindWorld.h"
#include "Creature/CreatureFileLoad.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Archetypes/PlayerArchetype.h"
#include "ECS/Components/Alignment.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureHeldScale.h"
#include "ECS/Components/HandStart.h"
#include "ECS/Components/PlayerRelations.h"
#include "ECS/Components/PlayerStatistics.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureFromFile.h"
#include "ECS/CreatureHome.h"
#include "ECS/CreatureNaming.h"
#include "ECS/GamePlayers.h"
#include "ECS/OwnTemple.h"
#include "ECS/PlayerRelations.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ProfileFolderSystemInterface.h"
#include "ECS/Systems/TempleExteriorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gui/TextDatabase.h"
#include "Hand/HandStart.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "ScriptHeaders/ScriptPropertyRules.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{

/// The entity of the player, none when the land has no such player
entt::entity FoundPlayer(PlayerNames player)
{
	entt::entity entity = entt::null;
	Locator::entitiesRegistry::value().Each<const Player>([&entity, player](entt::entity each, const Player& name) {
		if (name.name == player && entity == entt::null)
		{
			entity = each;
		}
	});
	return entity;
}

/// A component of the player, none when the land has no such player or the player has no such component
template <typename Component>
Component* PlayerComponent(PlayerNames player)
{
	const auto entity = FoundPlayer(player);
	return entity != entt::null ? Locator::entitiesRegistry::value().TryGet<Component>(entity) : nullptr;
}

/// The entity of the player. The game makes the player when the land has none, and the player is known to the players at
/// once, so that a creature made for it next is its creature.
entt::entity PlayerEntity(PlayerNames player)
{
	entt::entity entity = FoundPlayer(player);
	if (entity == entt::null)
	{
		entity = ecs::archetypes::PlayerArchetype::Create(player);
		if (Locator::playerSystem::has_value())
		{
			Locator::playerSystem::value().AddPlayer(entity);
		}
	}
	return entity;
}

/// The game's own world, through the registry and the systems in the locator
class GameWorld final: public computer_player::World
{
public:
	[[nodiscard]] PlayerNames LocalPlayer() const override
	{
		return Locator::playerSystem::has_value() ? Locator::playerSystem::value().GetLocalPlayer() : PlayerNames::PLAYER_ONE;
	}

	[[nodiscard]] std::optional<entt::entity> Creature(PlayerNames player) const override
	{
		return Locator::playerSystem::has_value() ? Locator::playerSystem::value().GetPrimaryCreature(player) : std::nullopt;
	}

	[[nodiscard]] float ShownSize(entt::entity creature) const override
	{
		const auto* body = Locator::entitiesRegistry::value().TryGet<const ecs::components::Creature>(creature);
		return body != nullptr ? ecs::components::ShownSize(*body) : 0.0f;
	}

	void SetSize(entt::entity creature, float size) override
	{
		auto& registry = Locator::entitiesRegistry::value();
		auto* body = registry.TryGet<ecs::components::Creature>(creature);
		if (body == nullptr)
		{
			return;
		}
		// In Creature Isle, a creature that a script holds at a scale keeps its size
		if (registry.AllOf<ecs::components::CreatureHeldScale>(creature))
		{
			return;
		}
		// It grows or shrinks to the size at once, as a script that sets its scale does
		body->size = size;
		ecs::components::ShowAtSize(*body, size);
		if (auto* transform = registry.TryGet<Transform>(creature); transform != nullptr)
		{
			transform->scale =
			    glm::vec3(ecs::archetypes::CreatureArchetype::DrawnScale(body->species, ecs::components::ShownSize(*body)));
			registry.SetDirty();
		}
	}

	[[nodiscard]] bool HasTemple(PlayerNames player) const override
	{
		// The own temple of the player
		return ecs::own_temple::Of(Locator::entitiesRegistry::value(), player) != entt::null;
	}

	[[nodiscard]] std::optional<glm::vec3> Pen(PlayerNames player) const override
	{
		auto pen = ecs::creature_home::TemplePenOf(Locator::entitiesRegistry::value(), player);
		// The creature stands on the land at the pen
		if (pen.has_value() && Locator::terrainSystem::has_value())
		{
			pen->y = Locator::terrainSystem::value().GetHeightAt({pen->x, pen->z});
		}
		return pen;
	}

	[[nodiscard]] bool Skirmish() const override { return Locator::entitiesRegistry::value().Context().skirmish; }

	[[nodiscard]] bool NetworkGame() const override
	{
		return Locator::time::has_value() && Locator::time::value().IsNetworkGame();
	}

	[[nodiscard]] Player::Miracles Miracles(PlayerNames player) const override
	{
		Player::Miracles miracles;
		Locator::entitiesRegistry::value().Each<const Player>([&miracles, player](const Player& each) {
			if (each.name == player)
			{
				miracles = each.miracles;
			}
		});
		return miracles;
	}

	[[nodiscard]] size_t MagicTypeCount() const override
	{
		return Locator::infoConstants::has_value() ? magic::MagicTypeCount(Locator::infoConstants::value())
		                                           : Player::k_MagicTypeCount;
	}

	[[nodiscard]] uint32_t SpeciesCount() const override { return static_cast<uint32_t>(CreatureSpeciesCount()); }

	void MakeCreature(PlayerNames player, CreatureType species, const glm::vec3& position) override
	{
		// The same steps as a script that loads a creature from a mind file
		ecs::creature_from_file::Make({.owner = player,
		                               .speciesRow = script::property_rules::ScriptCreatureType(species),
		                               .fileName = std::string(computer_player::k_CreatureMindFile),
		                               .place = glm::vec2(position.x, position.z)});
	}

	void Teach(entt::entity creature, MagicType miracle) override
	{
		if (Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().SetKnowsAction(creature, CreatureActionLearningType::Magic,
			                                                    static_cast<uint32_t>(miracle), true);
		}
	}

	[[nodiscard]] bool ScriptControls(entt::entity creature) const override
	{
		const auto& registry = Locator::entitiesRegistry::value();
		return registry.Valid(creature) && registry.AllOf<ecs::components::ScriptControlled>(creature);
	}

	uint32_t GameRand(uint32_t range) override { return Locator::gameRandom::value().GameRand(range); }

	float GameFloatRand(float most) override { return Locator::gameRandom::value().GameFloatRand(most); }

	void SetPersonality(PlayerNames player, std::string_view need, float weight) override
	{
		// The weight goes to the node of the need in the decision tree of the god
		Locator::computerPlayerSystem::value().SetPersonality(player, need, weight);
	}

	void StartGodAt(PlayerNames player, float alignment) override
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = PlayerEntity(player);
		// Only the alignment changes: a change still to come stays
		if (auto* kept = registry.TryGet<ecs::components::Alignment>(entity); kept != nullptr)
		{
			kept->value = alignment;
		}
		else
		{
			registry.Assign<ecs::components::Alignment>(entity, alignment, 0.0f);
		}
		if (auto* statistics = registry.TryGet<ecs::components::PlayerStatistics>(entity); statistics != nullptr)
		{
			statistics->startAlignment = alignment;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The computer god {} starts at the random alignment {}",
		                   static_cast<int>(player), alignment);
	}

	void StartCreatureAt(entt::entity creature, float alignment) override
	{
		auto& registry = Locator::entitiesRegistry::value();
		auto* body = registry.TryGet<ecs::components::Creature>(creature);
		if (body == nullptr)
		{
			return;
		}
		// Its body takes its looks at once, as a script that sets the alignment of a creature does
		body->alignment = alignment;
		ecs::archetypes::CreatureArchetype::TakeLooks(registry, creature);
		if (auto* statistics = registry.TryGet<ecs::components::PlayerStatistics>(PlayerEntity(body->owner));
		    statistics != nullptr)
		{
			statistics->startCreatureAlignment = alignment;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The creature of the computer god {} starts at the random alignment {}",
		                   static_cast<int>(body->owner), alignment);
	}
};

/// The game's own world for the start of a network game
/// The creature home of the citadel of the player, when it is on the land and the game can make the creature of a slot
/// there
std::optional<map_coords::MapCoords> SlotCreatureHome(PlayerNames player)
{
	const auto home = ecs::creature_home::CitadelCreatureHomeOf(Locator::entitiesRegistry::value(), player);
	if (!home.has_value() || !map_coords::InBounds(*home) || !Locator::terrainSystem::has_value())
	{
		return std::nullopt;
	}
	return home;
}

class GameSlotWorld final: public computer_player::SlotWorld
{
public:
	explicit GameSlotWorld(ComputerPlayerSystemInterface& minds)
	    : _minds(minds)
	{
	}

	[[nodiscard]] bool HasCitadel(PlayerNames player) const override
	{
		// The own temple of the player
		return ecs::own_temple::Of(Locator::entitiesRegistry::value(), player) != entt::null;
	}

	[[nodiscard]] bool IsComputerPlayer(PlayerNames player) const override
	{
		bool computer = false;
		Locator::entitiesRegistry::value().Each<const Player, const ComputerPlayer>(
		    [&computer, player](const Player& each, const ComputerPlayer& mind) {
			    computer = computer || (each.name == player && mind.marked);
		    });
		return computer;
	}

	void MakePlayer(PlayerNames player) override { std::ignore = PlayerEntity(player); }

	void SwitchOn(PlayerNames player) override { _minds.SwitchOn(player, true); }

	[[nodiscard]] std::string SpeciesDebugName(CreatureType species) const override
	{
		const auto* info = LoadedCreatureRow(creature::InfoRow(species));
		if (info == nullptr)
		{
			return {};
		}
		const auto& debugString = info->debugString;
		return {debugString.data(), strnlen(debugString.data(), debugString.size())};
	}

	bool MakeSlotCreature(PlayerNames player, CreatureType species, std::string_view name, uint32_t stage) override
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto home = SlotCreatureHome(player);
		if (!home.has_value())
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"),
			                   "No creature made for the computer god {}: its citadel has no home on the land",
			                   static_cast<int>(player));
			return false;
		}
		const auto position = map_coords::ToWorld(Locator::terrainSystem::value(), *home);
		const auto creature = ecs::archetypes::CreatureArchetype::Create(
		    position, player, species, 0, creature_file_load::k_StartYaw,
		    ecs::archetypes::CreatureArchetype::StartScale(species), ecs::archetypes::CreatureArchetype::StartBody(species));
		if (Locator::playerSystem::has_value())
		{
			Locator::playerSystem::value().MakePrimaryCreature(creature);
		}
		registry.Get<ecs::components::Creature>(creature).name = gui::ToUtf16(name);
		if (Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().MoveToStage(creature, stage);
		}
		SPDLOG_LOGGER_INFO(
		    spdlog::get("game"), "Made creature {} \"{}\" of species {} for the computer god {} at {:.1f}, {:.1f}",
		    entt::to_integral(creature), name, static_cast<int>(species), static_cast<int>(player), position.x, position.z);
		return true;
	}

	void LeadNewCreature(PlayerNames player) override
	{
		if (!Locator::playerSystem::has_value() || !Locator::leashSystem::has_value())
		{
			return;
		}
		if (const auto creature = Locator::playerSystem::value().GetPrimaryCreature(player); creature.has_value())
		{
			static_cast<void>(Locator::leashSystem::value().SetLeashable(*creature, true));
		}
	}

	void LearnEveryLeash(PlayerNames player) override
	{
		if (!Locator::playerSystem::has_value() || !Locator::creatureMindSystem::has_value())
		{
			return;
		}
		if (const auto creature = Locator::playerSystem::value().GetPrimaryCreature(player); creature.has_value())
		{
			Locator::creatureMindSystem::value().LearnEveryLeash(*creature);
		}
	}

	uint32_t GameRand(uint32_t range) override { return Locator::gameRandom::value().GameRand(range); }

	void MakeSymbolsAgain() override
	{
		if (Locator::landSystem::has_value())
		{
			Locator::landSystem::value().MakeSymbolSheetAgain();
		}
		// The village centres made their symbols of belief before the humans joined. They make them again, so that each
		// centre also shows the symbols of the humans and of the computer gods of the empty slots.
		if (Locator::townSystem::has_value())
		{
			Locator::townSystem::value().MakeBeliefSymbolsAgain();
		}
	}

private:
	ComputerPlayerSystemInterface& _minds;
};

/// What ForecastSlotSpecies reads in the game. It reads the same facts as the fill.
class GameSlotForecastWorld final: public computer_player::SlotForecastWorld
{
public:
	explicit GameSlotForecastWorld(ComputerPlayerSystemInterface& minds)
	    : _slots(minds)
	{
	}

	[[nodiscard]] bool HasCitadel(PlayerNames player) const override { return _slots.HasCitadel(player); }
	[[nodiscard]] bool IsComputerPlayer(PlayerNames player) const override { return _slots.IsComputerPlayer(player); }
	[[nodiscard]] bool CanMakeSlotCreature(PlayerNames player) const override { return SlotCreatureHome(player).has_value(); }

	void DrawSlotCreature(CreatureType species, game_random::SeedCopy& seed) const override
	{
		// The game draws for the body of the creature, then for its mind, as MakeSlotCreature makes it
		ecs::archetypes::CreatureArchetype::DrawStartBody(species, seed);
		if (Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().DrawNewMind(species, seed);
		}
	}

private:
	GameSlotWorld _slots;
};

/// The places of a personality file, in the order that a load looks at them. A full path is the only place. A relative
/// name is in the profile folder, then in the game folder. A save writes only to the first place. The letter case of a
/// relative name has no effect, because a script gives the name.
std::vector<std::filesystem::path> PersonalityPlaces(std::string_view file)
{
	std::vector<std::filesystem::path> places;
	const std::filesystem::path name(file);
	if (name.empty())
	{
		return places;
	}
	if (name.is_absolute())
	{
		places.push_back(name);
		return places;
	}
	if (Locator::profileFolderSystem::has_value())
	{
		if (const auto folder = Locator::profileFolderSystem::value().GetFolder(); folder.has_value())
		{
			places.push_back(filesystem::FileSystemInterface::PathInAnyCase(*folder, name));
		}
	}
	if (Locator::filesystem::has_value())
	{
		places.push_back(filesystem::FileSystemInterface::PathInAnyCase(Locator::filesystem::value().GetGamePath(), name));
	}
	return places;
}

} // namespace

ComputerPlayerSystem::ComputerPlayerSystem()
    : _world(std::make_unique<GameWorld>())
{
}

ComputerPlayerSystem::ComputerPlayerSystem(std::unique_ptr<computer_player::World> world)
    : _world(std::move(world))
{
}

ComputerPlayerSystem::~ComputerPlayerSystem() = default;

ComputerPlayer& ComputerPlayerSystem::MindOf(PlayerNames player)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = PlayerEntity(player);
	auto* mind = registry.TryGet<ComputerPlayer>(entity);
	if (mind == nullptr)
	{
		mind = &registry.Assign<ComputerPlayer>(entity);
		// A mind that the game makes after the citadel of its player has its camera at the citadel
		if (const auto* start = registry.TryGet<const HandStart>(entity))
		{
			mind->hand.camera = hand_start::CameraOf(start->point);
		}
	}
	auto& state = *mind;
	// Every player has the tree of needs from its start, so a land script can set its weights at any time
	if (state.mind.nodes.empty())
	{
		state.mind = computer_mind::MakeMind();
	}
	return state;
}

ComputerPlayer* ComputerPlayerSystem::FindMind(PlayerNames player)
{
	auto& registry = Locator::entitiesRegistry::value();
	ComputerPlayer* found = nullptr;
	registry.Each<const Player>([&registry, &found, player](entt::entity each, const Player& name) {
		if (name.name == player && found == nullptr)
		{
			found = registry.TryGet<ComputerPlayer>(each);
		}
	});
	if (found != nullptr && found->mind.nodes.empty())
	{
		found->mind = computer_mind::MakeMind();
	}
	return found;
}

void ComputerPlayerSystem::SwitchOn(PlayerNames player, bool on)
{
	computer_player::SwitchOn(MindOf(player), on);
}

void ComputerPlayerSystem::GiveToHuman(PlayerNames player)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Each<const Player, ComputerPlayer>([player](entt::entity, const Player& name, ComputerPlayer& mind) {
		if (name.name == player)
		{
			mind.switchedOn = false;
			mind.marked = false;
		}
	});
}

void ComputerPlayerSystem::SetCreatureLike(PlayerNames player, PlayerNames like)
{
	MindOf(player).creatureLike = like;
}

void ComputerPlayerSystem::SetActive(PlayerNames player, bool on)
{
	MindOf(player).switchedOn = on;
}

void ComputerPlayerSystem::SetPaused(PlayerNames player, bool paused)
{
	auto& mind = MindOf(player);
	mind.mind.paused = paused;
	mind.mind.scriptHold = paused;
	// The hand of the action gets the speed of the god again
	mind.hand.speed = mind.speed;
}

bool ComputerPlayerSystem::ForceAction(PlayerNames player, std::string_view name, entt::entity first, entt::entity second)
{
	auto* mind = FindMind(player);
	if (mind == nullptr)
	{
		return false;
	}
	const uint32_t turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	computer_world::GameMindWorld world(player, *mind);
	return computer_mind::ForceAction(mind->mind, world, name, first, second, 1.0f, turn);
}

void ComputerPlayerSystem::QueueAction(PlayerNames player, std::string_view name, entt::entity first, entt::entity second)
{
	if (auto* mind = FindMind(player); mind != nullptr)
	{
		const uint32_t turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
		computer_mind::QueueAction(mind->mind, name, first, second, turn);
	}
}

void ComputerPlayerSystem::ClearActions(PlayerNames player)
{
	if (auto* mind = FindMind(player); mind != nullptr)
	{
		// The action stops, and the hand puts down what it holds where it is
		computer_hand::Clear(mind->hand);
		computer_world::GameHandObjects objects(player, *mind);
		if (!objects.HandHasRoom())
		{
			objects.PutDownHeld(mind->hand.hand);
		}
		mind->mind.queue.clear();
	}
}

void ComputerPlayerSystem::SetSpeed(PlayerNames player, float speed)
{
	if (auto* mind = FindMind(player); mind != nullptr)
	{
		mind->speed = speed;
		mind->hand.speed = speed;
	}
}

void ComputerPlayerSystem::ScriptHandStep(PlayerNames player, computer_hand::StepKind kind, glm::vec3 place, float speed)
{
	auto* mind = FindMind(player);
	if (mind == nullptr)
	{
		return;
	}
	computer_hand::Clear(mind->hand);
	mind->hand.speed = speed;
	// The hand puts down what it holds before it goes
	computer_world::GameHandObjects objects(player, *mind);
	objects.PutDownHeld(mind->hand.hand);
	computer_hand::Add(mind->hand, kind, {computer_hand::Argument {.place = place}});
	mind->mind.scriptHand = true;
	mind->mind.scriptHold = true;
}

void ComputerPlayerSystem::MoveHand(PlayerNames player, glm::vec3 place, float speed, bool fixedHeight)
{
	auto* mind = FindMind(player);
	if (mind == nullptr)
	{
		return;
	}
	mind->switchedOn = true;
	if (mind->mind.paused)
	{
		SetPaused(player, false);
	}
	ScriptHandStep(player,
	               fixedHeight ? computer_hand::StepKind::MoveHandToPos
	                           : computer_hand::StepKind::MoveHandToPosDirectYInterpolation,
	               place, speed);
}

void ComputerPlayerSystem::SetHand(PlayerNames player, glm::vec3 place, bool fixedHeight)
{
	auto* mind = FindMind(player);
	if (mind == nullptr)
	{
		return;
	}
	ScriptHandStep(player, fixedHeight ? computer_hand::StepKind::SetHandToPos : computer_hand::StepKind::SetHandToPosDirectY,
	               place, mind->speed);
}

std::optional<glm::vec3> ComputerPlayerSystem::HandPosition(PlayerNames player)
{
	if (FindMind(player) == nullptr)
	{
		return std::nullopt;
	}
	return HandPositionForView(player);
}

std::optional<glm::vec3> ComputerPlayerSystem::HandPositionForView(PlayerNames player) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const ComputerPlayer* mind = nullptr;
	registry.Each<const Player>([&registry, &mind, player](entt::entity each, const Player& name) {
		if (name.name == player && mind == nullptr)
		{
			mind = registry.TryGet<const ComputerPlayer>(each);
		}
	});
	if (mind == nullptr)
	{
		return std::nullopt;
	}
	// The map position of the hand, and the height of the land there
	const auto& coords = mind->hand.coords;
	const float land =
	    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetAltitude(coords.x, coords.z) : 0.0f;
	return glm::vec3(map_coords::ToMetres(coords.x), land + coords.altitude, map_coords::ToMetres(coords.z));
}

void ComputerPlayerSystem::SetPersonality(PlayerNames player, std::string_view name, float weight)
{
	computer_mind::SetPersonality(MindOf(player).mind, name, weight, computer_world::SharedNodeNames());
}

void ComputerPlayerSystem::SetSuppression(PlayerNames player, std::string_view name, float suppression)
{
	computer_mind::SetSuppression(MindOf(player).mind, name, suppression, computer_world::SharedNodeNames());
}

bool ComputerPlayerSystem::Ready(PlayerNames player)
{
	return !computer_hand::Busy(MindOf(player).hand);
}

void ComputerPlayerSystem::SetAttitude(PlayerNames player, PlayerNames other, float attitude)
{
	const auto index = static_cast<size_t>(other);
	if (index >= k_PlayerRecordSize)
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = PlayerEntity(player);
	auto* attitudes = registry.TryGet<ComputerAttitudes>(entity);
	auto& kept = attitudes != nullptr ? *attitudes : registry.Assign<ComputerAttitudes>(entity);
	kept.kept.at(index) = player_relations::KeptAttitude(attitude);
}

float ComputerPlayerSystem::Attitude(PlayerNames player, PlayerNames other) const
{
	const auto index = static_cast<size_t>(other);
	if (index >= k_PlayerRecordSize)
	{
		return 0.0f;
	}
	const auto* attitudes = PlayerComponent<const ComputerAttitudes>(player);
	return player_relations::ReadAttitude(attitudes != nullptr ? attitudes->kept.at(index) : ComputerAttitudes::k_StartValue);
}

bool ComputerPlayerSystem::SavePersonality(PlayerNames player, std::string_view file)
{
	const auto places = PersonalityPlaces(file);
	if (places.empty() || !Locator::filesystem::has_value())
	{
		return false;
	}
	// A player with no mind yet has the first weights of each node
	const auto* found = FindMind(player);
	const auto bytes = computer_mind::PersonalityFile(found != nullptr ? found->mind : computer_mind::MakeMind(),
	                                                  computer_world::SharedNodeNames());
	return Locator::filesystem::value().WriteAll(places.front(), bytes);
}

bool ComputerPlayerSystem::LoadPersonality(PlayerNames player, std::string_view file)
{
	if (!Locator::filesystem::has_value())
	{
		return false;
	}
	auto& files = Locator::filesystem::value();
	for (const auto& place : PersonalityPlaces(file))
	{
		if (!files.Exists(place))
		{
			continue;
		}
		std::vector<uint8_t> bytes;
		try
		{
			bytes = files.ReadAll(place);
		}
		catch (const std::exception& error)
		{
			// The game cannot open a folder or a locked file, so the load looks at the next place
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "The personality file {} did not open: {}", place.string(), error.what());
			continue;
		}
		// The names in the file become the names of the nodes for all the gods
		auto& names = computer_world::SharedNodeNamesToChange();
		computer_mind::ReadPersonalityFile(MindOf(player).mind, names, bytes);
		return true;
	}
	return false;
}

void ComputerPlayerSystem::PlayerTurn(PlayerNames name)
{
	auto& registry = Locator::entitiesRegistry::value();
	std::optional<entt::entity> found;
	registry.Each<const Player>([&found, name](entt::entity entity, const Player& player) {
		if (player.name == name && !found.has_value())
		{
			found = entity;
		}
	});
	if (!found.has_value())
	{
		return;
	}
	const auto entity = *found;
	const uint32_t turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	if (_timesEvery == 0)
	{
		MindTurn(name, entity, turn);
	}
	else
	{
		_seeMs = 0.0;
		_handMs = 0.0;
		const auto start = std::chrono::steady_clock::now();
		if (MindTurn(name, entity, turn))
		{
			const auto fullMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			_times.Add(static_cast<int>(name), turn, _seeMs, _handMs, fullMs);
			if (fullMs >= computer_god_times::k_SlowTurnMs)
			{
				SPDLOG_LOGGER_INFO(spdlog::get("game"), "Computer god {} slow turn {}: {:.3f} ms, see {:.3f} hand {:.3f}",
				                   static_cast<int>(name), turn, fullMs, _seeMs, _handMs);
			}
		}
	}
}

void ComputerPlayerSystem::ProcessTurn()
{
	const uint32_t turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	if (_timesEvery != 0 && turn % _timesEvery == 0 && !_times.Gods().empty())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "{}", _times.Report(turn));
	}
}

bool ComputerPlayerSystem::MindTurn(PlayerNames name, entt::entity entity, uint32_t turn)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* mind = registry.TryGet<ComputerPlayer>(entity);
	if (mind == nullptr)
	{
		return false;
	}
	if (mind->mind.nodes.empty())
	{
		mind->mind = computer_mind::MakeMind();
	}
	computer_world::Validate(name, *mind);
	if (!mind->switchedOn || mind->mind.paused || computer_world::HeldByHelp(*mind))
	{
		return false;
	}
	if (computer_player::DueToStart(*mind))
	{
		// The hand starts at the temple, or at a fixed place when the god has none
		mind->hand.hand = computer_player::StartingHand(computer_world::StartingHand(name));
		// A start can make a creature, so the mind is found again after it
		if (_aiSeed.has_value())
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The computer god {} starts with the personality of AI seed {}",
			                   static_cast<int>(name), *_aiSeed);
		}
		const auto number = static_cast<size_t>(name);
		const auto alignment =
		    number < _startAlignments.size() ? _startAlignments.at(number) : computer_player::StartAlignment::Vanilla;
		computer_player::Start(*_world, name, *mind, _aiSeed, alignment);
		mind = registry.TryGet<ComputerPlayer>(entity);
		if (mind == nullptr)
		{
			return false;
		}
	}
	const auto seeStart = std::chrono::steady_clock::now();
	computer_world::SeeNearHand(*mind, turn);
	if (_timesEvery != 0)
	{
		_seeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - seeStart).count();
	}
	computer_world::CheckCreatureLeash(name);
	computer_world::GameMindWorld world(name, *mind);
	world.TimeHand(_timesEvery != 0);
	computer_mind::ProcessTurn(mind->mind, world, turn);
	_handMs = world.HandMs();
	return true;
}

void ComputerPlayerSystem::FillEmptySlots(std::span<const PlayerNames> gods, std::span<const PlayerNames> humans)
{
	GameSlotWorld world(*this);
	computer_player::FillEmptySlots(world, gods, humans);
}

void ComputerPlayerSystem::FillSlotOf(PlayerNames player, bool makeCreature)
{
	GameSlotWorld world(*this);
	world.MakePlayer(player);
	computer_player::FillSlot(world, player, makeCreature);
}

void ComputerPlayerSystem::AskForCreatureChoices(CreatureArtSystemInterface& art)
{
	// The art of each species comes one time, so the first god that will get a creature asks for all of them
	bool asked = false;
	Locator::entitiesRegistry::value().Each<const Player, const ComputerPlayer>(
	    [this, &art, &asked](const Player& player, const ComputerPlayer& mind) {
		    asked = asked || computer_player::AskForCreatureChoices(*_world, player.name, mind, art);
	    });
	if (Locator::entitiesRegistry::value().Context().slotsWaitForHumans)
	{
		AskForSlotSpecies(art);
	}
}

void ComputerPlayerSystem::AskForSlotSpecies(CreatureArtSystemInterface& art)
{
	// The land waits for its humans. No turn comes before the humans join, so the seed of the game stays the same until
	// the fill. ForecastSlotSpecies gives the species of the creatures of the slots with no player. Their art loads now.
	if (!Locator::gameRandom::has_value())
	{
		return;
	}
	const auto seed = Locator::gameRandom::value().GetSeeds().synced;
	const GameSlotForecastWorld world(*this);
	const auto species = computer_player::ForecastSlotSpecies(world, GodsOfGame(), _sessionHumans, seed);
	std::vector<int> numbers;
	for (const auto each : species)
	{
		art.AskFor(each);
		numbers.push_back(static_cast<int>(each));
	}
	if (!species.empty())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The slots with no player will get {} creatures: species [{}]", species.size(),
		                   fmt::join(numbers, ", "));
	}
	_slotForecast = SlotForecast {.seed = seed, .humans = _sessionHumans};
}

void ComputerPlayerSystem::SetSessionHumans(std::span<const PlayerNames> humans)
{
	_sessionHumans.assign(humans.begin(), humans.end());
	// A join from the command line loads the land before the start of the game names the humans. When the land already
	// waits for its humans, ForecastSlotSpecies starts again with these humans.
	const bool waits =
	    Locator::entitiesRegistry::has_value() && Locator::entitiesRegistry::value().Context().slotsWaitForHumans;
	if (waits && _slotForecast.has_value() && !std::ranges::is_permutation(_slotForecast->humans, humans) &&
	    Locator::creatureArtSystem::has_value())
	{
		AskForSlotSpecies(Locator::creatureArtSystem::value());
	}
}

std::vector<PlayerNames> ComputerPlayerSystem::GodsOfGame() const
{
	// The gods of the slots of the game: the 7 of a land, or more on a land with more god slots. No god plays a slot
	// that the lobby closed.
	auto all = ecs::game_players::Gods();
	const std::vector<PlayerNames> allGods(all.begin(), all.end());
	return computer_player::GodsOfOpenSlots(allGods, Locator::entitiesRegistry::value().Context().closedSlots);
}

void ComputerPlayerSystem::WaitForHumans(std::span<const uint8_t> closedSlots)
{
	Locator::entitiesRegistry::value().Context().slotsWaitForHumans = true;
	CloseSlots(closedSlots);
}

void ComputerPlayerSystem::CloseSlots(std::span<const uint8_t> closedSlots)
{
	// The slots fill one time on the land: after that, the closed slots change nothing
	auto& context = Locator::entitiesRegistry::value().Context();
	if (context.slotsWaitForHumans)
	{
		context.closedSlots = computer_player::ClosedPlayers(closedSlots);
	}
}

void ComputerPlayerSystem::HumansJoined(std::span<const PlayerNames> humans)
{
	// The slots fill one time on the land
	auto& context = Locator::entitiesRegistry::value().Context();
	const bool waits = std::exchange(context.slotsWaitForHumans, false);
	GameSlotWorld world(*this);
	const auto gods = GodsOfGame();
	const auto allGods = static_cast<size_t>(std::ranges::distance(ecs::game_players::Gods()));
	if (waits && gods.size() != allGods)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The lobby closed {} god slots: no computer god takes them",
		                   allGods - gods.size());
	}
	if (waits)
	{
		CheckSlotForecast(humans);
	}
	computer_player::HumansJoin(world, gods, humans, waits);
}

void ComputerPlayerSystem::CheckSlotForecast(std::span<const PlayerNames> humans)
{
	// ForecastSlotSpecies only tells which art loads early. When it started from another seed or other humans, the art
	// of a species can come when the game makes the creature. The world stays the same.
	const auto forecast = std::exchange(_slotForecast, std::nullopt);
	if (!forecast.has_value() || !Locator::gameRandom::has_value())
	{
		return;
	}
	const bool sameSeed = forecast->seed == Locator::gameRandom::value().GetSeeds().synced;
	const bool sameHumans = std::ranges::is_permutation(forecast->humans, humans);
	if (!sameSeed || !sameHumans)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"),
		                   "The forecast of the slots with no player started from another {}: the art of a species can "
		                   "come late",
		                   sameSeed ? "list of humans" : "seed");
	}
}
