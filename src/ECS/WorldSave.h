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

#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <WorldFile.h>
#include <entt/entity/fwd.hpp>
#include <entt/meta/context.hpp>

#include "3D/TempleInteriorInterface.h"
#include "Camera/DrawnPose.h"
#include "Common/GameRandom.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Enums.h"

namespace openblack::dance
{
struct DanceFile;
}

namespace openblack::ecs
{
class Registry;
}

/// The whole world of a saved game in openblack's own layout (deviation 83): the entities and their components, the
/// values that the registry keeps beside them, the game clock, the streams of random numbers, the camera, and the
/// scripts with the table of the objects that they hold
namespace openblack::ecs::world_save
{

/// What a save of the whole world did not keep
struct SaveSummary
{
	/// The values in the context of the registry that the archive cannot keep
	std::set<reflection::UnsavedValue> context;
};

/// A block of the whole world. The game's thread takes what the block needs now; the function makes the bytes of the
/// block later, on the thread of the writer.
struct PendingChunk
{
	gamesave::Tag tag {};
	std::function<std::vector<uint8_t>()> bytes;
};

/// The game clock and the places of the streams of random numbers, as a save keeps them
struct ClockState
{
	/// The speed of the clock, whether the player paused it, and the time after the last turn
	float speed = 1.0f;
	bool paused = false;
	int32_t remainderMs = 0;
	/// The two seeds of the game, the stream that the particle effects draw from, and the seed of the C library
	GameRandomSeeds seeds;
	ParticleRandomStream particles = ParticleRandomStream::None;
	std::optional<uint32_t> crtSeed;
	/// The seed of the run, each stream of the run, and the general stream of the game's thread
	uint32_t runSeed = 0;
	std::vector<std::mt19937> streams;
	std::optional<std::mt19937> general;
	/// How many numbers the synced seed gave, which the checksum of each turn has. A save of an older build has none.
	std::optional<uint64_t> syncedDraws;
	/// Where the turn timer and the frame clock were. A save of an older build has none, and its load puts the timer at
	/// the time that the frames have drawn.
	std::optional<systems::TimeSystemInterface::ClockPlace> place;
};

/// The bytes of the block of the clock
[[nodiscard]] std::vector<uint8_t> WriteClock(const ClockState& state);
/// The clock that the bytes keep. Nothing when the bytes do not read. A save of an older build has no general stream.
[[nodiscard]] std::optional<ClockState> ReadClock(std::span<const uint8_t> bytes);

/// Whether the file keeps the whole world, or only the creatures of an older save
[[nodiscard]] bool HasWholeWorld(const gamesave::WorldFile& file);

/// What a save or a load of the whole world is for
enum class LoadKind : uint8_t
{
	/// A saved game: the load forgets what the game keeps in no save, such as the sounds that played
	SavedGame,
	/// The world state of a game server: the load puts back the world exactly, so that it turns as the server's world.
	/// Only the parts that show the world on one computer, such as the emitters of the sounds, start again.
	WorldState,
};

/// The blocks of the whole world, from the services of the game. A saved game writes the values that its load gives
/// back (see SavedGameForm), so that a save at once after the load has the same bytes. A world state writes the world
/// exactly. Neither keeps the things of the drawn registry (see WithoutDrawnThings).
[[nodiscard]] std::vector<PendingChunk> SaveWorld(const entt::meta_ctx& reflection, SaveSummary& summary,
                                                  LoadKind kind = LoadKind::SavedGame);

/// Whether a load puts the camera where the file keeps it. A saved game does. A world state does not: it is the world
/// that all computers share, and the camera is of this computer only. Thus the camera stays where the player has it
/// when the world of the game server comes, after a resynchronisation, a return or a join. The bookmarks of the camera
/// stay too, but the switch of the bookmarks that the scripts write comes from the world state.
[[nodiscard]] constexpr bool LoadsCamera(LoadKind kind)
{
	return kind == LoadKind::SavedGame;
}

/// The normal speed of the game clock
constexpr float k_NormalClockSpeed = 1.0f;

/// The speed of the clock after a load. A saved game loads at the normal speed. Before the load, the game ends the
/// control of the game speed by the scripts, and this sets the normal speed. The file keeps no speed. A world state
/// keeps the speed of the world.
[[nodiscard]] constexpr float SpeedAfterLoad(LoadKind kind, float speed)
{
	return kind == LoadKind::SavedGame ? k_NormalClockSpeed : speed;
}

/// The saved state of each system that a save keeps, by the name of the system. Each section also keeps the bytes of
/// its presentation values. With valueEnds, each section also keeps where each value ends, for tools.
[[nodiscard]] std::vector<reflection::NamedSection> SavedSystemSections(const entt::meta_ctx& reflection,
                                                                        bool valueEnds = false);

/// Whether the entities of the file load: the load into a registry of its own reads them, and the world has its sky and
/// its clock. A load asks this before the world in play goes, so that a file with damage, or a file of another version of
/// the archive, changes nothing. It does not test the values of the components.
[[nodiscard]] bool WorldReads(const entt::meta_ctx& reflection, const gamesave::WorldFile& file);
/// Whether the table of the scripts' objects in the file has the number of places of the game that plays. A file with
/// no table fits.
[[nodiscard]] bool ScriptObjectsFit(const gamesave::WorldFile& file);

/// Puts back the entities, their components and the context of the registry. The registry must have no live entity.
/// Returns nothing when the blocks do not read.
[[nodiscard]] std::optional<reflection::WorldLoadReport>
LoadEntities(const entt::meta_ctx& reflection, const gamesave::WorldFile& file, LoadKind kind = LoadKind::SavedGame);

/// The camera that a save keeps: the camera of the world. Inside the temple that is the camera that the player left
/// outside, not the camera of the temple's rooms. A point that is not made of numbers changes to the last correct one.
[[nodiscard]] OutsideCamera CameraToSave(const std::optional<OutsideCamera>& outside, const OutsideCamera& current,
                                         const camera_drawn::Pose& lastCorrect);

/// When the camera has a point that is not made of numbers, the camera goes over the temple of the player. Without a
/// temple the camera goes over the creature, and without a creature over the middle of the island. The log tells it.
void RepairCamera();

/// Forgets what the game does not keep in a save. After a load the creature wants again the actions that the area that
/// holds it refused. The rooms of the temple go, because the temple makes them when the player goes into it. A footpath
/// that the game still looks for starts its search again.
void ForgetUnsavedState(entt::registry& registry);

/// Forgets what a saved game does not keep of one creature: the friends that a script made for it, and the plan that it
/// put aside for a reaction or a gift. A load of a saved game makes each creature again from its record and its mind
/// file, which keep neither.
void ForgetUnsavedCreatureState(entt::registry& registry, entt::entity creature);

/// Forgets the things of the drawn registry that the things of the land keep: the stones on a plinth, and the pivot and
/// the arm of a ballista. The entities of these things are of the run of the game that made the file. In another run, the
/// same number can be another thing. The place of each clip stays, so that the next frame shows the things as they were.
void ForgetDrawnThings(entt::registry& registry);

/// The values of the components that ForgetUnsavedState starts again. The entities stay.
/// - The creature wants again the actions that the area that holds it refused.
/// - A footpath that the game still looks for starts its search again from its two ends.
/// - The mind of each computer god starts again with the parts that a saved game keeps.
void ForgetUnsavedValues(entt::registry& registry);

/// While it exists, the world has the values that the load of a saved game gives back. When it goes, the world gets
/// its own values again. A save of a game writes the world in this form, so that a save at once after the load has the
/// same bytes. The game does not see the change, because the save makes the form and removes it on the same call.
/// - The values that ForgetUnsavedValues starts again.
/// - When the creed powers come back one by one at the load: the glows of each creature, made again from their saved
///   powers, with no glow placed and no motion.
/// - Each creature shows its own size, and its body has the scale of that size, as after the load of its mind file.
/// - The statistics of the players note the start of the game again (player_statistics::NoteStarts).
class SavedGameForm
{
public:
	SavedGameForm(Registry& registry, bool creedPowersComeBack);
	~SavedGameForm();
	SavedGameForm(const SavedGameForm&) = delete;
	SavedGameForm& operator=(const SavedGameForm&) = delete;
	SavedGameForm(SavedGameForm&&) = delete;
	SavedGameForm& operator=(SavedGameForm&&) = delete;

private:
	/// The values of the world before the form
	struct Kept;

	Registry& _registry;
	std::unique_ptr<Kept> _kept;
};

/// While it exists, the things of the land keep no things of the drawn registry (see ForgetDrawnThings). When it goes,
/// they keep the same things again. Each file is written in this form, so that a file made at once after its load has
/// the same bytes.
class WithoutDrawnThings
{
public:
	explicit WithoutDrawnThings(entt::registry& registry);
	~WithoutDrawnThings();
	WithoutDrawnThings(const WithoutDrawnThings&) = delete;
	WithoutDrawnThings& operator=(const WithoutDrawnThings&) = delete;
	WithoutDrawnThings(WithoutDrawnThings&&) = delete;
	WithoutDrawnThings& operator=(WithoutDrawnThings&&) = delete;

private:
	struct Kept
	{
		entt::entity owner {entt::null};
		std::vector<entt::entity> stones;
		entt::entity pivot {entt::null};
		entt::entity arm {entt::null};
	};

	entt::registry& _registry;
	std::vector<Kept> _kept;
};

/// Removes the sky's clouds that a save from an older version keeps as things of the land. The clouds are now things of
/// the drawn registry, and the land lays them out when it loads.
void RemoveSavedSkyClouds(entt::registry& registry);

/// Gives each measured blow of a fight the height in the creature's mesh space. A save from an older version keeps the
/// height in the scale of the world. The point where the blow lands is in the mesh space in each version, so its height
/// is correct.
void TakeBlowHeightsFromTheMesh(entt::registry& registry);

/// A save does not keep the file of a dance. After a load each dance takes its file again from the row of the dances'
/// table that it dances, so its groups continue to move as before the save.
void TakeDanceFilesAgain(entt::registry& registry,
                         const std::function<std::shared_ptr<const dance::DanceFile>(DanceInfo)>& fileOf);

/// The block of the channel that plays the music of the scripts, none without the music system. Only a world state
/// writes it, so that its load hears the piece at the same place (see k_ScriptMusicChannelTag).
[[nodiscard]] std::optional<gamesave::Chunk> ScriptMusicChannelChunk(const entt::meta_ctx& reflection);

/// After the land starts again: puts back the game clock at the turn, the streams of random numbers, the camera (only
/// when the kind of load takes it), the scripts, the table of the objects that they hold and the running state of the
/// systems. A world state also puts back the channel of the scripts' music. Returns whether every block that the file
/// has read.
bool LoadRunningState(const entt::meta_ctx& reflection, const gamesave::WorldFile& file, uint32_t turn,
                      LoadKind kind = LoadKind::SavedGame);

} // namespace openblack::ecs::world_save
