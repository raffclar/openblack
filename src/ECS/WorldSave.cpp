/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WorldSave.h"

#include <cstddef>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <LHVMFile.h>
#include <fmt/format.h>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/CameraEdits.h"
#include "3D/LandIslandInterface.h"
#include "3D/TempleInteriorInterface.h"
#include "CHLApi.h"
#include "Camera/Camera.h"
#include "Camera/SavedCamera.h"
#include "Camera/ZoomToPlaces.h"
#include "Common/GameRandom.h"
#include "Common/RandomNumberManager.h"
#include "Creature/CaveCreatureShown.h"
#include "Creature/CreatureHandGlow.h"
#include "ECS/Archetypes/ArenaArchetype.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Cloud.h"
#include "ECS/Components/ComputerPlayer.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureArena.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureFriends.h"
#include "ECS/Components/CreatureHandGlows.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Footpath.h"
#include "ECS/Components/PlayerStatistics.h"
#include "ECS/Components/Sky.h"
#include "ECS/Components/SoundTag.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WalkPath.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/Map.h"
#include "ECS/OwnTemple.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/RegistryContext.h"
#include "ECS/Statistics.h"
#include "ECS/SyncedState.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureAudioSystemInterface.h"
#include "ECS/Systems/CreatureCaveSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreaturePhysiologySystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/DialogueControlSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EditorSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/FireflySystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/HandDemoSystemInterface.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/ParticleSystemInterface.h"
#include "ECS/Systems/PlaygroundTripSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "ECS/Systems/ScriptControlSystemInterface.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/Systems/WaterRingSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "Input/LocalPlayer.h"
#include "Locator.h"
#include "Particles/LightSheet.h"
#include "Sound/GameMusic.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs;

namespace
{

std::shared_ptr<spdlog::logger> Log()
{
	return spdlog::get("game");
}

/// The state of a generator of random numbers as text, which the standard library reads back to the same state
std::string GeneratorText(const std::mt19937& generator)
{
	std::ostringstream text;
	text << generator;
	return text.str();
}

/// The block of the game clock and the random numbers, from the services of the game. A saved game writes the speed
/// that its load gives.
world_save::PendingChunk ClockChunk(world_save::LoadKind kind)
{
	// The generators are copied now. Their text, which takes long to make, is made on the thread of the writer.
	world_save::ClockState state;
	if (Locator::rng::has_value())
	{
		auto& rng = Locator::rng::value();
		state.runSeed = rng.GetRunSeed();
		for (size_t stream = 0; stream < static_cast<size_t>(RandomStream::Count); ++stream)
		{
			state.streams.push_back(rng.Stream(static_cast<RandomStream>(stream)));
		}
		// Last, the general stream of the game's thread, which the weather and other systems draw from
		state.general = rng.GeneralStream();
	}
	if (Locator::time::has_value())
	{
		const auto& time = Locator::time::value();
		state.speed = world_save::SpeedAfterLoad(kind, time.GetSpeed());
		state.paused = time.IsPaused();
		state.remainderMs = time.GetTurnRemainderMs();
		state.place = time.GetClockPlace();
	}
	if (Locator::gameRandom::has_value())
	{
		const auto& random = Locator::gameRandom::value();
		state.seeds = random.GetSeeds();
		state.particles = random.GetParticleStream();
		state.crtSeed = random.GetCrtSeed();
		state.syncedDraws = random.GetSyncedDraws();
	}
	auto saved = std::make_shared<const world_save::ClockState>(std::move(state));
	return {.tag = gamesave::k_ClockTag, .bytes = [saved]() { return world_save::WriteClock(*saved); }};
}

bool LoadClock(std::span<const uint8_t> bytes, uint32_t turn, world_save::LoadKind kind)
{
	const auto state = world_save::ReadClock(bytes);
	if (!state.has_value())
	{
		return false;
	}
	if (Locator::time::has_value())
	{
		auto& time = Locator::time::value();
		time.SetSpeed(world_save::SpeedAfterLoad(kind, state->speed));
		if (state->place.has_value())
		{
			time.ResumeAtPlace(turn, *state->place);
		}
		else
		{
			time.ResumeAtTurn(turn, state->remainderMs);
		}
		time.SetPaused(state->paused);
	}
	if (Locator::gameRandom::has_value())
	{
		Locator::gameRandom::value().SetSeeds(state->seeds);
		Locator::gameRandom::value().SetParticleStream(state->particles);
		if (state->crtSeed.has_value())
		{
			Locator::gameRandom::value().CrtSrand(*state->crtSeed);
		}
		if (state->syncedDraws.has_value())
		{
			Locator::gameRandom::value().SetSyncedDraws(*state->syncedDraws);
		}
	}
	if (Locator::rng::has_value() && state->streams.size() == static_cast<size_t>(RandomStream::Count))
	{
		auto& rng = Locator::rng::value();
		rng.SetRunSeed(state->runSeed);
		for (size_t stream = 0; stream < state->streams.size(); ++stream)
		{
			rng.Stream(static_cast<RandomStream>(stream)) = state->streams[stream];
		}
		// The new run seed starts the general stream again first; then it takes the saved state
		if (state->general.has_value())
		{
			rng.GeneralStream() = *state->general;
		}
	}
	return true;
}

gamesave::Chunk CameraChunk()
{
	const entt::meta_ctx context;
	reflection::BinaryWriter out(context);
	const auto& camera = Locator::camera::value();
	const auto saved =
	    world_save::CameraToSave(Locator::temple::has_value() ? Locator::temple::value().GetOutsideCamera() : std::nullopt,
	                             {.origin = camera.GetOrigin(), .focus = camera.GetFocus()}, camera.GetLastCorrectPose());
	reflection::Save(out, saved.origin);
	reflection::Save(out, saved.focus);
	return {.tag = gamesave::k_CameraTag, .bytes = std::move(out.Bytes())};
}

/// The place of the player to look at when a save has no usable camera, on the land: the temple, else the creature, else
/// the middle of the island
glm::vec3 PlaceOfPlayer()
{
	const auto onLand = [](glm::vec2 place) {
		const float height = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(place) : 0.0f;
		return glm::vec3(place.x, height, place.y);
	};
	const auto usable = [](const components::Transform* transform) {
		return transform != nullptr && camera_saved::IsUsable(transform->position);
	};
	const auto& registry = Locator::entitiesRegistry::value();
	const auto player = input::LocalPlayer(Locator::handSystem::has_value() ? &Locator::handSystem::value() : nullptr);
	const auto temple = own_temple::Of(registry, player);
	const auto* place = temple != entt::null ? registry.TryGet<const components::Transform>(temple) : nullptr;
	if (!usable(place))
	{
		registry.Each<const components::Creature, const components::Transform>(
		    [&place, &usable, player](const components::Creature& creature, const components::Transform& transform) {
			    if (creature.owner == player && usable(&transform))
			    {
				    place = &transform;
			    }
		    });
	}
	if (usable(place))
	{
		return onLand(glm::xz(place->position));
	}
	try
	{
		const auto blocks = Locator::terrainSystem::value().GetIndexExtent();
		return onLand(zoom_to::IslandCentre(blocks.minimum, blocks.maximum));
	}
	catch (const std::runtime_error&)
	{
		// No land is loaded
		return glm::vec3(0.0f);
	}
}

bool LoadCamera(std::span<const uint8_t> bytes)
{
	const entt::meta_ctx context;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(context, bytes, identity);
	glm::vec3 origin {0.0f};
	glm::vec3 focus {0.0f};
	reflection::Load(in, origin);
	reflection::Load(in, focus);
	if (in.Failed())
	{
		return false;
	}
	Locator::camera::value().SetOrigin(origin).SetFocus(focus);
	world_save::RepairCamera();
	return true;
}

/// The sounds of a world state start again on this computer: the emitters are of the computer that made the state
void ForgetEmitters(Registry& registry)
{
	if (Locator::sounds::has_value())
	{
		Locator::sounds::value().ForgetSavedEmitters();
	}
	registry.Each<components::SoundTag>([](entt::entity, components::SoundTag& tag) { tag.emitter = entt::null; });
}

/// The rooms of the temple are not a part of the land. The temple makes them again when the player goes into it.
void ForgetTempleRooms(entt::registry& registry)
{
	const auto rooms = registry.view<const components::TempleInteriorPart>();
	registry.destroy(rooms.begin(), rooms.end());
}

/// Whether the load of a saved game gives the creatures their creed powers again one by one
bool CreedPowersComeBack()
{
	return Locator::soundTagSystem::has_value() && Locator::creatureAnimationSystem::has_value();
}

/// The sounds that played at the save do not come back, as the game keeps no sound in its saves. The objects' own sounds
/// start again on the next turn, and a creature whose creed powers glow hums again, as a creature that the game loads
/// gets its creed powers one by one.
void ForgetSavedSounds(Registry& registry)
{
	if (Locator::sounds::has_value())
	{
		Locator::sounds::value().ForgetSavedEmitters();
	}
	if (!Locator::soundTagSystem::has_value())
	{
		return;
	}
	Locator::soundTagSystem::value().ForgetSavedSounds();
	if (!Locator::creatureAnimationSystem::has_value())
	{
		Locator::soundTagSystem::value().ForgetUnclaimedSounds();
		return;
	}
	using creature_hand_glow::k_PlaceCount;
	std::vector<std::pair<entt::entity, std::array<creature_hand_glow::SavedPower, k_PlaceCount>>> creatures;
	registry.Underlying().view<const components::Creature, components::CreatureHandGlows>().each(
	    [&creatures](entt::entity entity, const components::Creature&, components::CreatureHandGlows& glows) {
		    std::array<creature_hand_glow::SavedPower, k_PlaceCount> powers {};
		    for (size_t place = 0; place < k_PlaceCount; ++place)
		    {
			    powers.at(place) = creature_hand_glow::SavedPowerOf(glows.glows, static_cast<creature_hand_glow::Place>(place));
		    }
		    // The loaded creature has no glows before it gets its powers
		    glows.glows = {};
		    glows.motion = {};
		    creatures.emplace_back(entity, powers);
	    });
	for (const auto& [entity, powers] : creatures)
	{
		Locator::creatureAnimationSystem::value().LoadCreedPowers(entity, powers);
	}
	Locator::soundTagSystem::value().ForgetUnclaimedSounds();
}

template <typename Service>
systems::SavedStateInterface* FindSystem()
{
	return Service::has_value() ? &Service::value() : nullptr;
}

/// The game's music, which the game keeps for as long as it runs
systems::SavedStateInterface* FindGameMusic()
{
	return Locator::gameMusic::has_value() ? &Locator::gameMusic::value() : nullptr;
}

/// The part of the save of the particles that keeps the effects of this computer. Only a computer that draws the
/// effects keeps this part, so a dedicated server does not write or read it.
systems::SavedStateInterface* FindLocalParticles()
{
	if (!Locator::particleSystem::has_value() || !Locator::particleRuleSystem::has_value())
	{
		return nullptr;
	}
	return Locator::particleRuleSystem::value().LocalEffectsState();
}

/// The section of the miracles in a save from before the grid of recent miracles went out
systems::SavedStateInterface* FindOldMagic()
{
	return Locator::magicSystem::has_value() ? Locator::magicSystem::value().OldSaveState() : nullptr;
}

/// The one section of the particles in a save from before the split
systems::SavedStateInterface* FindOldParticles()
{
	return Locator::particleRuleSystem::has_value() ? Locator::particleRuleSystem::value().OldSaveState() : nullptr;
}

/// The section of the trial clock of Creature Isle
systems::SavedStateInterface* FindIsleClock()
{
	return Locator::scriptControlSystem::has_value() ? &Locator::scriptControlSystem::value().GetIsleClockState() : nullptr;
}

/// A save writes the section of the trial clock only when a script used the clock. The base game never uses it, so its
/// saves do not change.
bool IsleClockUsed()
{
	return Locator::scriptControlSystem::has_value() && !Locator::scriptControlSystem::value().GetIsleClock().IsUnused();
}

/// The section of the switches that the scripts of Creature Isle set for their fights
systems::SavedStateInterface* FindIsleFight()
{
	return Locator::creatureFightSystem::has_value() ? Locator::creatureFightSystem::value().GetIsleSwitchState() : nullptr;
}

/// A save writes the section of the fight switches only when a script set one of them. The base game never sets them, so
/// its saves do not change.
bool IsleFightUsed()
{
	return Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsleSwitchesUsed();
}

using SystemFinder = systems::SavedStateInterface* (*)();
using SectionTest = bool (*)();
/// A section of the running state of a system
struct SavedSystem
{
	std::string_view name;
	SystemFinder find;
	/// False for a section that only old saves have: the load reads it, but a save does not write it
	bool written {true};
	/// When it is set, a save writes the section only when this test is true
	SectionTest writtenWhen {nullptr};
};

/// The section of the switch that shows the creature in the temple. A save of an older build does not have it.
constexpr std::string_view k_CreatureCaveSection = "creatureCave";
/// The section of the fight switches of Creature Isle. Only a save that has a switch set has it.
constexpr std::string_view k_IsleFightSection = "isleFight";

/// The systems that keep running state of their own, by the names of their sections. A load gives each system its state
/// in this order: the map's lists first, then the systems that use them.
constexpr std::array<SavedSystem, 52> k_SavedSystems {{
    {"map", &FindSystem<Locator::entitiesMap>},
    {"particles", &FindOldParticles, false},
    {"syncedParticles", &FindSystem<Locator::particleRuleSystem>},
    {"localParticles", &FindLocalParticles},
    {"effectRequests", &FindSystem<Locator::effectRequestSystem>},
    {"towns", &FindSystem<Locator::townSystem>},
    {"magic", &FindOldMagic, false},
    {"miracles", &FindSystem<Locator::magicSystem>},
    {"magicShield", &FindSystem<Locator::magicShieldSystem>},
    {"miracleFx", &FindSystem<Locator::miracleFxSystem>},
    {"cameraPath", &FindSystem<Locator::cameraPathSystem>},
    {"liquidParticles", &FindSystem<Locator::liquidParticleSystem>},
    {"creatureLocomotion", &FindSystem<Locator::creatureLocomotionSystem>},
    {"fire", &FindSystem<Locator::fireSystem>},
    {"weather", &FindSystem<Locator::weatherSystem>},
    {"snow", &FindSystem<Locator::snowSystem>},
    {"waterRings", &FindSystem<Locator::waterRingSystem>},
    {"reactions", &FindSystem<Locator::reactionSystem>},
    {"cinematicDirector", &FindSystem<Locator::cinematicDirectorSystem>},
    {"dialogueControl", &FindSystem<Locator::dialogueControlSystem>},
    {"scriptControl", &FindSystem<Locator::scriptControlSystem>},
    {"isleClock", &FindIsleClock, true, &IsleClockUsed},
    {k_IsleFightSection, &FindIsleFight, true, &IsleFightUsed},
    {"scriptSwitches", &FindSystem<Locator::chlapi>},
    {"leashSwitch", &FindSystem<Locator::leashSystem>},
    {"handDemo", &FindSystem<Locator::handDemoSystem>},
    {"editorScripts", &FindSystem<Locator::editorSystem>},
    {"creatureAudio", &FindSystem<Locator::creatureAudioSystem>},
    {"scriptMusic", &FindSystem<Locator::scriptMusicSystem>},
    {"music", &FindGameMusic},
    {"dynamics", &FindSystem<Locator::dynamicsSystem>},
    {"helpText", &FindSystem<Locator::helpTextSystem>},
    {"temple", &FindSystem<Locator::temple>},
    {"forest", &FindSystem<Locator::forestSystem>},
    {"teleport", &FindSystem<Locator::teleportSystem>},
    {"animals", &FindSystem<Locator::animalSystem>},
    {"creaturePhysiology", &FindSystem<Locator::creaturePhysiologySystem>},
    {"creatureMind", &FindSystem<Locator::creatureMindSystem>},
    {"guidance", &FindSystem<Locator::guidanceSystem>},
    {"helpMessages", &FindSystem<Locator::helpMessageSystem>},
    {"creatureHelp", &FindSystem<Locator::creatureHelpSystem>},
    {"fireflies", &FindSystem<Locator::fireflySystem>},
    {"explosions", &FindSystem<Locator::explosionSystem>},
    {"influence", &FindSystem<Locator::influenceSystem>},
    {"vortex", &FindSystem<Locator::vortexSystem>},
    {"cameraZones", &FindSystem<Locator::cameraZoneSystem>},
    {"cameraHelp", &FindSystem<Locator::cameraHelpSystem>},
    {"scriptHighlights", &FindSystem<Locator::scriptHighlightSystem>},
    {"cameraBookmarks", &FindSystem<Locator::cameraBookmarkSystem>},
    {"playgroundTrip", &FindSystem<Locator::playgroundTripSystem>},
    {"land", &FindSystem<Locator::landSystem>},
    {k_CreatureCaveSection, &FindSystem<Locator::creatureCaveSystem>},
}};

/// While it exists, the systems that a saved game keeps in another form save and load in that form. A world state keeps
/// the state of these systems exactly.
/// - The scripts' screen (see CinematicDirectorSystemInterface::SetSavedGameForm).
/// - The switches of the scripts for the climate (see WeatherSystemInterface::SetSavedGameForm).
/// - The reaction that spread last (see ReactionSystemInterface::SetSavedGameForm).
/// - The list of the blocks that the snow paints again (see SnowSystemInterface::SetSavedGameForm).
class SavedGameSystemsForm
{
public:
	explicit SavedGameSystemsForm(world_save::LoadKind kind)
	    : _on(kind == world_save::LoadKind::SavedGame)
	{
		if (_on)
		{
			Set(true);
		}
	}
	~SavedGameSystemsForm()
	{
		if (_on)
		{
			Set(false);
		}
	}
	SavedGameSystemsForm(const SavedGameSystemsForm&) = delete;
	SavedGameSystemsForm& operator=(const SavedGameSystemsForm&) = delete;
	SavedGameSystemsForm(SavedGameSystemsForm&&) = delete;
	SavedGameSystemsForm& operator=(SavedGameSystemsForm&&) = delete;

private:
	static void Set(bool on)
	{
		if (Locator::cinematicDirectorSystem::has_value())
		{
			Locator::cinematicDirectorSystem::value().SetSavedGameForm(on);
		}
		if (Locator::weatherSystem::has_value())
		{
			Locator::weatherSystem::value().SetSavedGameForm(on);
		}
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().SetSavedGameForm(on);
		}
		if (Locator::snowSystem::has_value())
		{
			Locator::snowSystem::value().SetSavedGameForm(on);
		}
	}

	bool _on;
};

gamesave::Chunk SystemsChunk(const entt::meta_ctx& reflection, world_save::LoadKind kind)
{
	const SavedGameSystemsForm form(kind);
	return {.tag = gamesave::k_SystemsTag, .bytes = reflection::SaveSections(world_save::SavedSystemSections(reflection))};
}

/// The load of a save with no switch for the creature in the temple: the scripts of the save tell if Lethys holds it
void ShowCaveCreatureByStory()
{
	if (!Locator::creatureCaveSystem::has_value() || !Locator::vm::has_value())
	{
		return;
	}
	const auto& vm = Locator::vm::value();
	const bool shown = cave_creature_shown::ShownByStory(cave_creature_shown::FactsOf(vm.GetTasks(), vm.GetVariables()));
	Locator::creatureCaveSystem::value().SetCreatureShown(shown);
	SPDLOG_LOGGER_INFO(Log(), "The save does not tell if the temple shows the creature. From the story: {}",
	                   shown ? "shown" : "not shown");
}

bool LoadSystems(const entt::meta_ctx& reflection, std::span<const uint8_t> bytes, world_save::LoadKind kind)
{
	const SavedGameSystemsForm form(kind);
	const auto sections = reflection::LoadSections(bytes);
	if (!sections.has_value())
	{
		return false;
	}
	bool read = true;
	const reflection::EntityRemap identity;
	for (const auto& [name, find, written, writtenWhen] : k_SavedSystems)
	{
		// A load reads also the sections that a save does not write
		static_cast<void>(written);
		static_cast<void>(writtenWhen);
		auto* system = find();
		const auto section = std::ranges::find(*sections, name, &reflection::NamedSection::name);
		if (system == nullptr || section == sections->end())
		{
			continue;
		}
		reflection::BinaryReader in(reflection, section->bytes, identity);
		if (!system->LoadState(in) || in.Failed() || in.Remaining() != 0)
		{
			SPDLOG_LOGGER_WARN(Log(), "The saved state of the system {} does not read", name);
			read = false;
		}
	}
	if (std::ranges::find(*sections, k_CreatureCaveSection, &reflection::NamedSection::name) == sections->end())
	{
		ShowCaveCreatureByStory();
	}
	// With no section, no switch was set in the save. The switches of the game before the load go away.
	if (Locator::creatureFightSystem::has_value() &&
	    std::ranges::find(*sections, k_IsleFightSection, &reflection::NamedSection::name) == sections->end())
	{
		Locator::creatureFightSystem::value().ResetIsleSwitches();
	}
	return read;
}

/// Lists what the archive did not keep or did not read, one line for each kind
template <typename Range>
void LogNames(std::string_view what, const Range& names)
{
	if (names.empty())
	{
		return;
	}
	std::string joined;
	for (const auto& name : names)
	{
		joined += (joined.empty() ? "" : ", ") + std::string(name);
	}
	SPDLOG_LOGGER_INFO(Log(), "The saved world: {} {}: {}", names.size(), what, joined);
}

/// What the archive of the entities kept, and what it did not keep. The writer's thread logs it.
void LogWorldReport(const reflection::WorldSaveReport& report)
{
	SPDLOG_LOGGER_INFO(Log(), "The saved world keeps {} entities with {} components", report.entities, report.components);
	// A component with no registration is not in the save, so a load loses it: tell of each name once as an error. The
	// writer's thread calls this, so the names that were told of are kept under a lock.
	static std::mutex s_ToldMutex;
	static synced_state::UnregisteredReporter s_Told;
	std::vector<std::string> fresh;
	{
		const std::lock_guard lock(s_ToldMutex);
		fresh = s_Told.Fresh(report.unregisteredComponents);
	}
	if (!fresh.empty())
	{
		SPDLOG_LOGGER_ERROR(Log(), "{}", synced_state::UnregisteredLine(fresh));
	}
	std::vector<std::string> unsaved;
	unsaved.reserve(report.unsavedValues.size());
	for (const auto& value : report.unsavedValues)
	{
		unsaved.push_back(value.place + " (" + value.type + ")");
	}
	LogNames("values that the archive cannot keep", unsaved);
}

} // namespace

std::vector<reflection::NamedSection> world_save::SavedSystemSections(const entt::meta_ctx& reflection, bool valueEnds)
{
	std::vector<reflection::NamedSection> sections;
	for (const auto& [name, find, written, writtenWhen] : k_SavedSystems)
	{
		const bool writes = written && (writtenWhen == nullptr || writtenWhen());
		if (const auto* system = writes ? find() : nullptr; system != nullptr)
		{
			reflection::BinaryWriter out(reflection);
			if (valueEnds)
			{
				out.KeepValueEnds();
			}
			out.SetPlace(name, "");
			system->SaveState(out);
			sections.push_back({.name = std::string(name),
			                    .bytes = std::move(out.Bytes()),
			                    .valueEnds = out.ValueEnds(),
			                    .presentation = out.PresentationRanges()});
		}
	}
	return sections;
}

std::vector<world_save::PendingChunk> world_save::SaveWorld(const entt::meta_ctx& reflection, SaveSummary& summary,
                                                            LoadKind kind)
{
	std::vector<PendingChunk> chunks;
	auto& registry = Locator::entitiesRegistry::value();
	// A saved game keeps the entities and the context of the registry with the values that its load gives back. The
	// world gets its own values again after the copy of these blocks.
	std::optional<SavedGameForm> form;
	// Neither kind of file keeps the things that only the frames of this computer make
	std::optional<WithoutDrawnThings> withoutDrawnThings(std::in_place, registry.Underlying());
	if (kind == LoadKind::SavedGame)
	{
		form.emplace(registry, CreedPowersComeBack());
	}
	// The time that each block takes on the game's thread
	auto last = std::chrono::steady_clock::now();
	std::string times;
	const auto timed = [&last, &times, &chunks](PendingChunk chunk) {
		const auto now = std::chrono::steady_clock::now();
		times += fmt::format(" {}={:.1f}", std::string_view(chunk.tag.data(), chunk.tag.size()),
		                     std::chrono::duration<float, std::milli>(now - last).count());
		last = now;
		chunks.push_back(std::move(chunk));
	};
	const auto ready = [](gamesave::Tag tag, std::vector<uint8_t> bytes) {
		return PendingChunk {
		    .tag = tag, .bytes = [made = std::make_shared<const std::vector<uint8_t>>(std::move(bytes))]() { return *made; }};
	};
	// The entities and their components are copied now, and the writer encodes the copy on its own thread
	timed({.tag = gamesave::k_EntitiesTag,
	       .bytes = [snapshot = reflection::SnapshotWorld(registry.Underlying(), reflection), context = &reflection]() {
		       reflection::WorldSaveReport report;
		       auto bytes = reflection::SaveWorld(*snapshot, *context, &report);
		       LogWorldReport(report);
		       return bytes;
	       }});
	timed(ready(gamesave::k_ContextTag, reflection::SaveValue(reflection, registry.Context(), &summary.context)));
	withoutDrawnThings.reset();
	form.reset();
	timed(ClockChunk(kind));
	if (Locator::camera::has_value())
	{
		const auto camera = CameraChunk();
		timed(ready(camera.tag, camera.bytes));
	}
	if (Locator::vm::has_value())
	{
		// The scripts' running state is copied now. The VM shares its copy of the program, which does not change. The
		// thread of the writer puts them together into a script file.
		const auto& vm = Locator::vm::value();
		timed({.tag = gamesave::k_ScriptTag,
		       .bytes = [program = vm.ProgramFile(),
		                 state = std::make_shared<const lhvm::LHVM::RunningState>(vm.CopyRunningState())]() {
			       std::ostringstream stream(std::ios::binary);
			       lhvm::LHVM::StateFile(*program, *state).Write(stream);
			       const auto text = stream.str();
			       return std::vector<uint8_t>(text.begin(), text.end());
		       }});
	}
	if (Locator::scriptObjects::has_value())
	{
		timed(ready(gamesave::k_ScriptObjectsTag, Locator::scriptObjects::value().SaveTable()));
	}
	const auto systems = SystemsChunk(reflection, kind);
	timed(ready(systems.tag, systems.bytes));
	SPDLOG_LOGGER_INFO(Log(), "The saved world's blocks took (ms):{}", times);
	std::vector<std::string> unsaved;
	unsaved.reserve(summary.context.size());
	for (const auto& value : summary.context)
	{
		unsaved.push_back("context " + value.place + " (" + value.type + ")");
	}
	LogNames("values that the archive cannot keep", unsaved);
	return chunks;
}

std::optional<gamesave::Chunk> world_save::ScriptMusicChannelChunk(const entt::meta_ctx& reflection)
{
	if (!Locator::scriptMusicSystem::has_value())
	{
		return std::nullopt;
	}
	reflection::BinaryWriter out(reflection);
	Locator::scriptMusicSystem::value().SaveChannel(out);
	return gamesave::Chunk {.tag = gamesave::k_ScriptMusicChannelTag, .bytes = std::move(out.Bytes())};
}

bool world_save::HasWholeWorld(const gamesave::WorldFile& file)
{
	return gamesave::FindChunk(file, gamesave::k_EntitiesTag).has_value();
}

bool world_save::WorldReads(const entt::meta_ctx& reflection, const gamesave::WorldFile& file)
{
	const auto entities = gamesave::FindChunk(file, gamesave::k_EntitiesTag);
	if (!entities.has_value())
	{
		return false;
	}
	try
	{
		entt::registry registry;
		if (!reflection::LoadWorld(registry, reflection, *entities, reflection::WorldLoadMode::Exact).has_value())
		{
			SPDLOG_LOGGER_WARN(Log(), "The entities of the saved world do not read");
			return false;
		}
		// Each frame reads the clock of the sky from the dome, so a world with no dome cannot play
		const auto skies = registry.view<const components::SkyDome, const components::DayNightCycle>();
		if (skies.begin() == skies.end())
		{
			SPDLOG_LOGGER_WARN(Log(), "The saved world has no sky");
			return false;
		}
	}
	catch (const std::exception& error)
	{
		SPDLOG_LOGGER_WARN(Log(), "The entities of the saved world do not read: {}", error.what());
		return false;
	}
	return true;
}

bool world_save::ScriptObjectsFit(const gamesave::WorldFile& file)
{
	const auto table = gamesave::FindChunk(file, gamesave::k_ScriptObjectsTag);
	return !table.has_value() || !Locator::scriptObjects::has_value() || Locator::scriptObjects::value().TableFits(*table);
}

std::optional<reflection::WorldLoadReport> world_save::LoadEntities(const entt::meta_ctx& reflection,
                                                                    const gamesave::WorldFile& file, LoadKind kind)
{
	const auto entities = gamesave::FindChunk(file, gamesave::k_EntitiesTag);
	if (!entities.has_value())
	{
		return std::nullopt;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto result = reflection::LoadWorld(registry.Underlying(), reflection, *entities, reflection::WorldLoadMode::Exact);
	if (!result.has_value())
	{
		SPDLOG_LOGGER_WARN(Log(), "The entities of the saved world do not read");
		return std::nullopt;
	}
	// The load writes the stores directly, so the lists of the towns, their members, the
	// living things and the reactions are made again
	registry.TownMembersChanged();
	registry.TownsChanged();
	registry.StoresWritten();
	if (const auto context = gamesave::FindChunk(file, gamesave::k_ContextTag); context.has_value())
	{
		RegistryContext loaded;
		if (reflection::LoadValue(reflection, *context, loaded, result->remap))
		{
			// The maps that the game works out from the land are made again when they are next needed
			loaded.landAvoid.reset();
			// The creatures' map of the land comes from the land and its towns at the start of the land, and the towns
			// changed after. The load keeps the saved map, so that the creatures find the same places as before the save.
			registry.Context() = std::move(loaded);
		}
		else
		{
			SPDLOG_LOGGER_WARN(Log(), "The context of the saved world does not read; the land keeps a new context");
		}
	}
	// An older save keeps the sky's clouds as things of the land. The land laid out its own clouds when it loaded.
	RemoveSavedSkyClouds(registry.Underlying());
	// An older save keeps the heights of the blows of a fight in the scale of the world
	TakeBlowHeightsFromTheMesh(registry.Underlying());
	// Things the save does not keep go back to their start. A world state keeps them.
	if (kind == LoadKind::SavedGame)
	{
		ForgetUnsavedState(registry.Underlying());
	}
	else
	{
		ForgetTempleRooms(registry.Underlying());
	}
	// A file of an older build keeps the numbers of the things that its frames made
	ForgetDrawnThings(registry.Underlying());
	// What the hand holds stays in the hand: the hand's grab and the held thing are components. The physics takes its
	// bodies back with the running state of the systems.
	// A walk along a camera track takes its track again from the land's tracks, by its number
	std::vector<entt::entity> lost;
	for (auto&& [entity, path] : registry.Underlying().view<components::WalkPath>().each())
	{
		path.track = camera_edits::FindTrack(path.number);
		if (path.track == nullptr)
		{
			lost.push_back(entity);
		}
	}
	registry.Underlying().remove<components::WalkPath>(lost.begin(), lost.end());
	// A dance takes its file again, which the save does not keep
	TakeDanceFilesAgain(registry.Underlying(), [](DanceInfo type) {
		return Locator::danceSystem::has_value() ? Locator::danceSystem::value().FileOf(type) : nullptr;
	});
	// An arena that had a ring of light makes it again, shown while a fight is on in it
	for (auto&& [entity, arena] : registry.Underlying().view<components::CreatureArena>().each())
	{
		if (arena.ringRgb == 0)
		{
			arena.ring = nullptr;
			continue;
		}
		arena.ring = archetypes::ArenaArchetype::MakeRing(arena.place, arena.radius, arena.ringRgb);
		arena.ring->SetHidden(!arena.fightOn);
	}
	if (kind == LoadKind::SavedGame)
	{
		ForgetSavedSounds(registry);
	}
	else
	{
		ForgetEmitters(registry);
	}
	SPDLOG_LOGGER_INFO(Log(), "Loaded the saved world: {} entities with {} components", result->report.entities,
	                   result->report.components);
	LogNames("components that this build does not know", result->report.unknownComponents);
	LogNames("fields that this build does not know", result->report.unknownFields);
	LogNames("fields that did not read", result->report.damagedFields);
	LogNames("components that the load could not add", result->report.refusedComponents);
	return result->report;
}

std::vector<uint8_t> world_save::WriteClock(const ClockState& state)
{
	const entt::meta_ctx context;
	reflection::BinaryWriter out(context);
	reflection::Save(out, state.speed);
	reflection::Save(out, state.paused);
	reflection::Save(out, state.remainderMs);
	reflection::Save(out, state.seeds.synced);
	reflection::Save(out, state.seeds.local);
	reflection::Save(out, state.particles);
	reflection::Save(out, state.crtSeed);
	reflection::Save(out, state.runSeed);
	std::vector<std::string> streams;
	std::ranges::transform(state.streams, std::back_inserter(streams), GeneratorText);
	reflection::Save(out, streams);
	reflection::Save(out, state.general.has_value() ? GeneratorText(*state.general) : std::string {});
	reflection::Save(out, state.syncedDraws.value_or(0));
	if (state.place.has_value())
	{
		reflection::Save(out, state.place->timerMs);
		reflection::Save(out, state.place->frameSampleMs);
		reflection::Save(out, state.place->turnsAfterFrame);
		reflection::Save(out, state.place->input.owed);
		reflection::Save(out, state.place->input.taken);
	}
	return std::move(out.Bytes());
}

std::optional<world_save::ClockState> world_save::ReadClock(std::span<const uint8_t> bytes)
{
	const entt::meta_ctx context;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(context, bytes, identity);
	ClockState state;
	std::vector<std::string> streams;
	reflection::Load(in, state.speed);
	reflection::Load(in, state.paused);
	reflection::Load(in, state.remainderMs);
	reflection::Load(in, state.seeds.synced);
	reflection::Load(in, state.seeds.local);
	reflection::Load(in, state.particles);
	reflection::Load(in, state.crtSeed);
	reflection::Load(in, state.runSeed);
	reflection::Load(in, streams);
	// A save of an older build has no general stream
	std::string general;
	if (in.Remaining() > 0)
	{
		reflection::Load(in, general);
	}
	// Nor the count of the synced draws
	if (in.Remaining() > 0)
	{
		uint64_t draws = 0;
		reflection::Load(in, draws);
		state.syncedDraws = draws;
	}
	// Nor the place of the timer and the frame clock
	if (in.Remaining() > 0)
	{
		auto& place = state.place.emplace();
		place.remainderMs = state.remainderMs;
		reflection::Load(in, place.timerMs);
		reflection::Load(in, place.frameSampleMs);
		reflection::Load(in, place.turnsAfterFrame);
		reflection::Load(in, place.input.owed);
		reflection::Load(in, place.input.taken);
	}
	if (in.Failed())
	{
		return std::nullopt;
	}
	for (const auto& text : streams)
	{
		std::istringstream read(text);
		read >> state.streams.emplace_back();
	}
	if (!general.empty())
	{
		std::istringstream read(general);
		read >> state.general.emplace();
	}
	return state;
}

OutsideCamera world_save::CameraToSave(const std::optional<OutsideCamera>& outside, const OutsideCamera& current,
                                       const camera_drawn::Pose& lastCorrect)
{
	const auto camera = outside.value_or(current);
	if (camera_saved::IsUsable(camera))
	{
		return camera;
	}
	SPDLOG_LOGGER_WARN(Log(), "The camera has a point that is not made of numbers. The save keeps the last correct point.");
	return camera_saved::ToSave(camera, lastCorrect);
}

void world_save::RepairCamera()
{
	auto& camera = Locator::camera::value();
	if (camera_saved::IsUsable(OutsideCamera {.origin = camera.GetOrigin(), .focus = camera.GetFocus()}))
	{
		return;
	}
	const auto place = camera_saved::Over(PlaceOfPlayer());
	camera.SetOrigin(place.origin).SetFocus(place.focus);
	SPDLOG_LOGGER_WARN(Log(),
	                   "The camera of the save has a point that is not made of numbers. The camera now looks from ({}, {}, {}) "
	                   "at ({}, {}, {})",
	                   place.origin.x, place.origin.y, place.origin.z, place.focus.x, place.focus.y, place.focus.z);
}

void world_save::ForgetUnsavedState(entt::registry& registry)
{
	ForgetUnsavedValues(registry);
	// A save from inside the temple has the rooms of the temple, so the load removes them
	ForgetTempleRooms(registry);
}

void world_save::ForgetUnsavedValues(entt::registry& registry)
{
	registry.view<components::CreatureMindState>().each([](components::CreatureMindState& mind) {
		mind.leftAreaActions.clear();
		mind.agendaRefused = false;
	});
	// The save keeps no friends that a script made and no plan put aside
	std::vector<entt::entity> creatures;
	for (const auto entity : registry.view<components::CreatureMindState>())
	{
		creatures.push_back(entity);
	}
	for (const auto entity : registry.view<components::CreatureFriends>())
	{
		creatures.push_back(entity);
	}
	for (const auto creature : creatures)
	{
		ForgetUnsavedCreatureState(registry, creature);
	}
	// A footpath that the game still looks for starts its search again from its two ends, as the game loads it
	registry.view<components::FootpathFinder>().each([](components::FootpathFinder& finder) { finder.plan.reset(); });
	// The mind of each computer god starts again. It keeps only the parts that a saved game keeps.
	registry.view<components::ComputerPlayer>().each(
	    [](components::ComputerPlayer& player) { computer_player::StartAgainAfterLoad(player); });
}

void world_save::ForgetDrawnThings(entt::registry& registry)
{
	registry.view<components::AnimatedStaticPose>().each([](components::AnimatedStaticPose& pose) {
		pose.stones.clear();
		pose.pivot = entt::null;
		pose.arm = entt::null;
	});
}

void world_save::ForgetUnsavedCreatureState(entt::registry& registry, entt::entity creature)
{
	registry.remove<components::CreatureFriends>(creature);
	if (auto* mind = registry.try_get<components::CreatureMindState>(creature))
	{
		mind->keptPlan.reset();
	}
}

struct world_save::SavedGameForm::Kept
{
	template <typename Component>
	using Rows = std::vector<std::pair<entt::entity, Component>>;

	Rows<components::ComputerPlayer> computerPlayers;
	Rows<components::CreatureMindState> minds;
	Rows<components::CreatureFriends> friends;
	Rows<components::FootpathFinder> footpaths;
	Rows<components::CreatureHandGlows> glows;
	Rows<components::PlayerStatistics> statistics;
	uint32_t townsAtStart {0};

	/// The size that a creature shows and the scale of its body
	struct ShownSize
	{
		std::optional<float> size;
		std::optional<glm::vec3> scale;
	};
	Rows<ShownSize> shownSizes;

	/// Keeps a copy of each row of the component
	template <typename Component>
	static Rows<Component> Copy(const entt::registry& registry)
	{
		Rows<Component> rows;
		for (auto&& [entity, value] : registry.view<const Component>().each())
		{
			rows.emplace_back(entity, value);
		}
		return rows;
	}

	/// Gives each row its kept value again
	template <typename Component>
	static void PutBack(entt::registry& registry, Rows<Component>& rows)
	{
		for (auto& [entity, value] : rows)
		{
			registry.get<Component>(entity) = std::move(value);
		}
	}
};

world_save::SavedGameForm::SavedGameForm(Registry& registry, bool creedPowersComeBack)
    : _registry(registry)
    , _kept(std::make_unique<Kept>())
{
	auto& world = registry.Underlying();
	_kept->computerPlayers = Kept::Copy<components::ComputerPlayer>(world);
	_kept->minds = Kept::Copy<components::CreatureMindState>(world);
	_kept->friends = Kept::Copy<components::CreatureFriends>(world);
	_kept->footpaths = Kept::Copy<components::FootpathFinder>(world);
	_kept->statistics = Kept::Copy<components::PlayerStatistics>(world);
	_kept->townsAtStart = registry.Context().globalStatistics.townsAtStart;
	ForgetUnsavedValues(world);
	// The load shows each creature at its own size, as after the load of its mind file
	for (auto&& [entity, creature] : world.view<components::Creature>().each())
	{
		auto* transform = world.try_get<components::Transform>(entity);
		_kept->shownSizes.emplace_back(
		    entity,
		    Kept::ShownSize {.size = creature.shownSize,
		                     .scale = transform != nullptr ? std::optional<glm::vec3>(transform->scale) : std::nullopt});
		archetypes::CreatureArchetype::TakeOwnSize(creature, transform);
	}
	// The load gives each creature its saved creed powers again, with no glow placed yet
	if (creedPowersComeBack)
	{
		_kept->glows = Kept::Copy<components::CreatureHandGlows>(world);
		for (auto&& [entity, creature, glows] : world.view<const components::Creature, components::CreatureHandGlows>().each())
		{
			using creature_hand_glow::k_PlaceCount;
			std::array<creature_hand_glow::SavedPower, k_PlaceCount> powers {};
			for (size_t place = 0; place < k_PlaceCount; ++place)
			{
				powers.at(place) = creature_hand_glow::SavedPowerOf(glows.glows, static_cast<creature_hand_glow::Place>(place));
			}
			glows.glows = {};
			std::ignore = creature_hand_glow::LoadCreedPowers(glows.glows, powers);
			glows.placed = {};
			glows.motion = {};
		}
	}
	// Each load of a saved game starts a game, and the statistics note its start
	player_statistics::NoteStarts(registry);
}

world_save::SavedGameForm::~SavedGameForm()
{
	auto& world = _registry.Underlying();
	Kept::PutBack(world, _kept->computerPlayers);
	Kept::PutBack(world, _kept->minds);
	// The friends that a script made are not in a saved game, so the form took them off the creatures
	for (auto& [entity, friends] : _kept->friends)
	{
		world.emplace_or_replace<components::CreatureFriends>(entity, std::move(friends));
	}
	Kept::PutBack(world, _kept->footpaths);
	Kept::PutBack(world, _kept->glows);
	Kept::PutBack(world, _kept->statistics);
	for (const auto& [entity, shown] : _kept->shownSizes)
	{
		world.get<components::Creature>(entity).shownSize = shown.size;
		if (shown.scale.has_value())
		{
			world.get<components::Transform>(entity).scale = *shown.scale;
		}
	}
	_registry.Context().globalStatistics.townsAtStart = _kept->townsAtStart;
}

world_save::WithoutDrawnThings::WithoutDrawnThings(entt::registry& registry)
    : _registry(registry)
{
	for (auto&& [entity, pose] : registry.view<const components::AnimatedStaticPose>().each())
	{
		if (!pose.stones.empty() || pose.pivot != entt::null || pose.arm != entt::null)
		{
			_kept.push_back({.owner = entity, .stones = pose.stones, .pivot = pose.pivot, .arm = pose.arm});
		}
	}
	ForgetDrawnThings(registry);
}

world_save::WithoutDrawnThings::~WithoutDrawnThings()
{
	for (auto& [owner, stones, pivot, arm] : _kept)
	{
		auto& pose = _registry.get<components::AnimatedStaticPose>(owner);
		pose.stones = std::move(stones);
		pose.pivot = pivot;
		pose.arm = arm;
	}
}

void world_save::RemoveSavedSkyClouds(entt::registry& registry)
{
	const auto clouds = registry.view<const components::Cloud>();
	registry.destroy(clouds.begin(), clouds.end());
}

void world_save::TakeBlowHeightsFromTheMesh(entt::registry& registry)
{
	for (auto&& [entity, fighting] : registry.view<components::CreatureFighting>().each())
	{
		for (auto& reach : fighting.reaches)
		{
			reach.height = reach.point.y;
		}
	}
}

void world_save::TakeDanceFilesAgain(entt::registry& registry,
                                     const std::function<std::shared_ptr<const dance::DanceFile>(DanceInfo)>& fileOf)
{
	for (auto&& [entity, dance] : registry.view<components::Dance>().each())
	{
		dance.file = fileOf(dance.type);
	}
}

bool world_save::LoadRunningState(const entt::meta_ctx& reflection, const gamesave::WorldFile& file, uint32_t turn,
                                  LoadKind kind)
{
	bool read = true;
	if (const auto clock = gamesave::FindChunk(file, gamesave::k_ClockTag); clock.has_value())
	{
		read = LoadClock(*clock, turn, kind) && read;
	}
	if (const auto camera = gamesave::FindChunk(file, gamesave::k_CameraTag);
	    LoadsCamera(kind) && camera.has_value() && Locator::camera::has_value())
	{
		read = LoadCamera(*camera) && read;
	}
	if (const auto script = gamesave::FindChunk(file, gamesave::k_ScriptTag); script.has_value() && Locator::vm::has_value())
	{
		try
		{
			const std::vector<uint8_t> bytes(script->begin(), script->end());
			auto& vm = Locator::vm::value();
			read = vm.RestoreState(bytes) == EXIT_SUCCESS && read;
			// A save from inside a native function, such as the save of a finished temple, makes the task call that
			// native again with no arguments, as the game does
			for (const auto& cut : vm.NativesCutBySave())
			{
				const auto task = vm.GetTasks().find(cut.task);
				SPDLOG_LOGGER_INFO(
				    Log(), "The save stopped the task {} ({}) inside the native {}: it calls it again with no arguments",
				    cut.task, task != vm.GetTasks().end() ? task->second.name : "", vm.GetFunctions()->at(cut.native).name);
			}
		}
		catch (const std::exception& error)
		{
			SPDLOG_LOGGER_WARN(Log(), "The scripts of the saved world do not read: {}", error.what());
			read = false;
		}
	}
	// The table of the scripts' objects comes after the scripts, which let go of the objects of their old tasks first
	if (const auto table = gamesave::FindChunk(file, gamesave::k_ScriptObjectsTag);
	    table.has_value() && Locator::scriptObjects::has_value() && !Locator::scriptObjects::value().LoadTable(*table))
	{
		SPDLOG_LOGGER_WARN(Log(), "The table of the scripts' objects in the saved world does not fit");
		read = false;
	}
	// The systems take their running state last, with every entity and the clock back
	if (const auto systems = gamesave::FindChunk(file, gamesave::k_SystemsTag); systems.has_value())
	{
		read = LoadSystems(reflection, *systems, kind) && read;
	}
	// A world state then gives the channel of the scripts' music, after the section of the music cleared it
	if (const auto channel = gamesave::FindChunk(file, gamesave::k_ScriptMusicChannelTag);
	    kind == LoadKind::WorldState && channel.has_value() && Locator::scriptMusicSystem::has_value())
	{
		const reflection::EntityRemap identity;
		reflection::BinaryReader in(reflection, *channel, identity);
		if (!Locator::scriptMusicSystem::value().LoadChannel(in) || in.Failed() || in.Remaining() != 0)
		{
			SPDLOG_LOGGER_WARN(Log(), "The channel of the script music in the world state does not read");
			read = false;
		}
	}
	// The help shows its kept texts again, and the temple gives back the dialogue it kept, as the game does once every
	// part of a saved game has loaded
	if (Locator::temple::has_value())
	{
		Locator::temple::value().ShowHelpAfterLoad();
	}
	else if (Locator::helpTextSystem::has_value())
	{
		Locator::helpTextSystem::value().ShowTextAgain();
	}
	return read;
}
