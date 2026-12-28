/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// A saved world that does not read never takes the place of the world in play, and its file stays as it is. A load that
// fails later leaves no path of the land that did not load.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <Game.h>
#include <SaveSlots.h>
#include <WorldFile.h>
#include <entt/entity/registry.hpp>
#include <entt/meta/context.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "ECS/Components/Sky.h"
#include "ECS/Components/Transform.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Registry.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/ProfileFolderSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/WorldSave.h"
#include "FileSystem/FileSystemInterface.h"
#include "Locator.h"
#include "TestTempFolder.h"

using namespace openblack;
using openblack::ecs::systems::LandSystemInterface;

namespace
{

constexpr uint32_t k_Slot = 10;
/// The place of the version in the archive of a world, after the four letters of its start
constexpr size_t k_VersionAt = ecs::reflection::k_WorldArchiveMagic.size();
/// The place of the first saved entity: after the version, the count of the entities and the count of the live ones
constexpr size_t k_FirstEntityAt = k_VersionAt + 3 * sizeof(uint32_t);

/// The archive of a small world: three things of the land, and the sky when asked
std::vector<uint8_t> SmallWorld(const entt::meta_ctx& context, bool sky = true)
{
	entt::registry world;
	for (int i = 0; i < 3; ++i)
	{
		world.emplace<ecs::components::Transform>(world.create());
	}
	if (sky)
	{
		const auto dome = world.create();
		world.emplace<ecs::components::SkyDome>(dome);
		world.emplace<ecs::components::DayNightCycle>(dome);
	}
	return ecs::reflection::SaveWorld(world, context);
}

/// The archive as a build with a later version of the layout writes it
std::vector<uint8_t> OfAnotherVersion(std::vector<uint8_t> entities)
{
	const uint32_t later = ecs::reflection::k_WorldArchiveVersion + 1;
	std::memcpy(&entities.at(k_VersionAt), &later, sizeof(later));
	return entities;
}

gamesave::WorldFile FileOf(std::vector<uint8_t> entities)
{
	gamesave::WorldFile file;
	file.chunks.push_back(
	    gamesave::ToChunk(gamesave::GameChunk {.landscape = std::string(ecs::systems::k_TestbedLandPath),
	                                           .landscapeFile = std::string(ecs::systems::k_TestbedLandPath)}));
	file.chunks.push_back({.tag = gamesave::k_EntitiesTag, .bytes = std::move(entities)});
	return file;
}

class WorldReads: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The check writes its reason to the log of the game, which a test with no game does not have
		spdlog::null_logger_mt("game");
		ecs::reflection::RegisterComponents(_context);
	}
	void TearDown() override { spdlog::drop("game"); }
	[[nodiscard]] bool Reads(std::vector<uint8_t> entities) const
	{
		return ecs::world_save::WorldReads(_context, FileOf(std::move(entities)));
	}

	entt::meta_ctx _context;
};

/// A full game with no graphics, with its own profile folder
class LoadFailure: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto args = Arguments {
		    .graphicsBackend = GraphicsBackend::Noop,
		    .gamePath = (std::filesystem::path(TEST_BINARY_DIR) / "mock").string(),
		    .numFramesToSimulate = 0,
		    .logFile = "stdout",
		    .background = true,
		};
		std::ranges::fill(args.logLevels, spdlog::level::off);
		args.profileFolder = _profileFolder.Path();
		_game = std::make_unique<Game>(std::move(args));
		ASSERT_TRUE(_game->Initialize());
		ecs::reflection::RegisterComponents(_context);
		_inPlay = Locator::entitiesRegistry::value().Create();
	}
	void TearDown() override { _game.reset(); }

	/// Whether the world from before the load is still there
	[[nodiscard]] bool WorldInPlayStays() const { return Locator::entitiesRegistry::value().Valid(_inPlay); }

	const test::TestTempFolder _profileFolder;
	std::unique_ptr<Game> _game;
	entt::meta_ctx _context;
	entt::entity _inPlay {entt::null};
};

} // namespace

TEST_F(WorldReads, AGoodWorldReads)
{
	EXPECT_TRUE(Reads(SmallWorld(_context)));
}

TEST_F(WorldReads, AWorldOfAnotherVersionDoesNotRead)
{
	EXPECT_FALSE(Reads(OfAnotherVersion(SmallWorld(_context))));
}

TEST_F(WorldReads, ACutWorldDoesNotRead)
{
	const auto whole = SmallWorld(_context);
	for (size_t size = 0; size < whole.size(); ++size)
	{
		EXPECT_FALSE(Reads({whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)})) << size;
	}
}

TEST_F(WorldReads, AWorldWithNoSkyDoesNotRead)
{
	EXPECT_FALSE(Reads(SmallWorld(_context, false)));
}

TEST_F(WorldReads, AWorldWithTheSameEntityTwoTimesDoesNotRead)
{
	auto entities = SmallWorld(_context);
	std::memcpy(&entities.at(k_FirstEntityAt + sizeof(entt::entity)), &entities.at(k_FirstEntityAt), sizeof(entt::entity));
	EXPECT_FALSE(Reads(std::move(entities)));
}

TEST_F(WorldReads, AFileWithNoWorldDoesNotRead)
{
	EXPECT_FALSE(ecs::world_save::WorldReads(_context, gamesave::WorldFile {}));
}

TEST_F(LoadFailure, ASlotOfAnotherVersionKeepsTheFileAndItsCount)
{
	auto& files = Locator::filesystem::value();
	const auto folder = Locator::profileFolderSystem::value().GetPlayerFolder(u"Developer");
	ASSERT_TRUE(folder.has_value());
	const auto slot = *folder / gamesave::LoadSlotFolder(k_Slot, 0);
	std::filesystem::create_directories(slot);
	const auto path = slot / gamesave::WorldFileName(k_Slot);
	auto file = FileOf(OfAnotherVersion(SmallWorld(_context)));
	file.attempts = 1;
	const auto bytes = gamesave::Write(file);
	ASSERT_TRUE(files.WriteAll(path, bytes));

	// The player can try again and again: the game never refuses the file for its count
	for (int i = 0; i < 3; ++i)
	{
		EXPECT_FALSE(Locator::saveGameSystem::value().Load(k_Slot));
		EXPECT_EQ(files.ReadAll(path), bytes);
	}
	EXPECT_TRUE(WorldInPlayStays());
}

TEST(SaveEdition, AFileWithNoEditionIsASaveOfTheBaseGame)
{
	EXPECT_EQ(gamesave::EditionOf(gamesave::WorldFile {}), std::string(gamesave::k_BaseEditionId));
}

TEST(SaveEdition, TheEditionBlockNamesTheGameThatWroteTheFile)
{
	gamesave::WorldFile file;
	file.chunks.push_back(gamesave::ToEditionChunk("creature-isle"));
	const auto read = gamesave::ReadWorldFile(gamesave::Write(file));
	ASSERT_TRUE(read.has_value());
	EXPECT_EQ(gamesave::EditionOf(*read), "creature-isle");
	// A block that does not read names no game
	gamesave::WorldFile cut;
	cut.chunks.push_back({.tag = gamesave::k_EditionTag, .bytes = {9, 0}});
	EXPECT_FALSE(gamesave::EditionOf(cut).has_value());
}

TEST_F(LoadFailure, TheBaseGameRefusesASaveOfCreatureIsle)
{
	auto& files = Locator::filesystem::value();
	const auto folder = Locator::profileFolderSystem::value().GetPlayerFolder(u"Developer");
	ASSERT_TRUE(folder.has_value());
	const auto slot = *folder / gamesave::LoadSlotFolder(k_Slot, 0);
	std::filesystem::create_directories(slot);
	const auto path = slot / gamesave::WorldFileName(k_Slot);
	auto file = FileOf(SmallWorld(_context));
	file.chunks.push_back(gamesave::ToEditionChunk("creature-isle"));
	const auto bytes = gamesave::Write(file);
	ASSERT_TRUE(files.WriteAll(path, bytes));

	EXPECT_FALSE(Locator::saveGameSystem::value().Load(k_Slot));
	// The file stays as it is, so that Creature Isle can still load it
	EXPECT_EQ(files.ReadAll(path), bytes);
	EXPECT_TRUE(WorldInPlayStays());
}

TEST_F(LoadFailure, AWorldStateThatDoesNotReadKeepsTheWorldInPlay)
{
	auto& saves = Locator::saveGameSystem::value();
	const auto later = gamesave::Write(FileOf(OfAnotherVersion(SmallWorld(_context))));
	EXPECT_FALSE(saves.LoadWorldState(later));
	EXPECT_FALSE(saves.LoadServerWorldState(later));
	auto cut = gamesave::Write(FileOf(SmallWorld(_context)));
	cut.resize(cut.size() / 2);
	EXPECT_FALSE(saves.LoadWorldState(cut));
	EXPECT_FALSE(saves.LoadServerWorldState(cut));
	EXPECT_TRUE(WorldInPlayStays());
}

TEST_F(LoadFailure, ARestoreThatFailsGivesTheOpenLandBack)
{
	auto& lands = Locator::landSystem::value();
	const auto before = lands.GetLandPath();
	EXPECT_FALSE(lands.LoadSavedLand(
	    ecs::systems::k_TestbedLandPath, {}, [] { return false; }, LandSystemInterface::SavedLandUse::SavedGame));
	EXPECT_EQ(lands.GetLandPath(), before);
	EXPECT_FALSE(WorldInPlayStays());
	EXPECT_FALSE(lands.LoadSavedLand(
	    ecs::systems::k_TestbedLandPath, {}, []() -> bool { throw std::runtime_error("damage"); },
	    LandSystemInterface::SavedLandUse::WorldState));
	EXPECT_EQ(lands.GetLandPath(), before);
}

TEST(SaveStartFiles, TheBlockKeepsTheThreeNames)
{
	const gamesave::StartFileNames names {
	    .questFolder = R"(.\Scripts\Quests\)", .mapScript = "", .settingsFile = R"(.\Scripts\OriginalGame.cfg)"};
	gamesave::WorldFile file;
	EXPECT_FALSE(gamesave::StartFileNamesOf(file).has_value());
	file.chunks.push_back(gamesave::ToStartFilesChunk(names));
	const auto read = gamesave::ReadWorldFile(gamesave::Write(file));
	ASSERT_TRUE(read.has_value());
	EXPECT_EQ(gamesave::StartFileNamesOf(*read), names);
	// A block that does not read gives no names
	auto& bytes = file.chunks.back().bytes;
	for (size_t size = 0; size < gamesave::ToStartFilesChunk(names).bytes.size(); ++size)
	{
		bytes = gamesave::ToStartFilesChunk(names).bytes;
		bytes.resize(size);
		EXPECT_FALSE(gamesave::StartFileNamesOf(file).has_value()) << size;
	}
}

/// The names of the start files in a full game. The base game gives the save system no functions for them.
class SavedStartFiles: public LoadFailure
{
protected:
	void SetUp() override
	{
		LoadFailure::SetUp();
		const auto folder = Locator::profileFolderSystem::value().GetPlayerFolder(u"Developer");
		ASSERT_TRUE(folder.has_value());
		const auto slot = *folder / gamesave::LoadSlotFolder(k_Slot, 0);
		std::filesystem::create_directories(slot);
		_path = slot / gamesave::WorldFileName(k_Slot);
	}

	void GiveNames()
	{
		Locator::saveGameSystem::value().SetStartFiles({.get = [this]() { return _names; },
		                                                .put =
		                                                    [this](const gamesave::StartFileNames& names) {
			                                                    _names = names;
			                                                    _put.push_back(names);
		                                                    }});
	}

	/// The names of the blocks of a new save, and its names of the start files
	[[nodiscard]] std::pair<std::vector<gamesave::Tag>, std::optional<gamesave::StartFileNames>> Save() const
	{
		EXPECT_TRUE(Locator::saveGameSystem::value().Save(k_Slot, u"Test"));
		const auto world = gamesave::ReadWorldFile(Locator::filesystem::value().ReadAll(_path));
		if (!world.has_value())
		{
			ADD_FAILURE() << "the save does not read";
			return {};
		}
		std::vector<gamesave::Tag> tags;
		std::ranges::transform(world->chunks, std::back_inserter(tags), &gamesave::Chunk::tag);
		return {std::move(tags), gamesave::StartFileNamesOf(*world)};
	}

	/// Loads a save with the blocks of a small world and these names
	void Load(const std::optional<gamesave::StartFileNames>& saved)
	{
		auto file = FileOf(SmallWorld(_context));
		if (saved.has_value())
		{
			file.chunks.push_back(gamesave::ToStartFilesChunk(*saved));
		}
		ASSERT_TRUE(Locator::filesystem::value().WriteAll(_path, gamesave::Write(file)));
		_loaded = Locator::saveGameSystem::value().Load(k_Slot);
	}

	std::filesystem::path _path;
	gamesave::StartFileNames _names {.questFolder = "Own", .mapScript = "Own.txt", .settingsFile = "Own.cfg"};
	std::vector<gamesave::StartFileNames> _put;
	bool _loaded {false};
};

TEST_F(SavedStartFiles, ASaveOfTheBaseGameHasNoBlockForTheNames)
{
	const auto [base, noNames] = Save();
	EXPECT_FALSE(noNames.has_value());
	EXPECT_EQ(std::ranges::count(base, gamesave::k_StartFilesTag), 0);
	// With the functions of Creature Isle, the same save has the other blocks and this one more
	GiveNames();
	auto [isle, names] = Save();
	EXPECT_EQ(names, _names);
	EXPECT_EQ(std::erase(isle, gamesave::k_StartFilesTag), 1u);
	EXPECT_EQ(isle, base);
}

TEST_F(SavedStartFiles, ALoadPutsTheNamesOfTheSaveBack)
{
	GiveNames();
	const auto before = _names;
	const gamesave::StartFileNames saved {.questFolder = "Saved", .mapScript = "", .settingsFile = ""};
	Load(saved);
	ASSERT_FALSE(_put.empty());
	EXPECT_EQ(_put.front(), saved);
	// A load that fails gives the land that was open its own files again
	EXPECT_EQ(_names, _loaded ? saved : before);
}

TEST_F(SavedStartFiles, ASaveOfAnOlderBuildChangesNoNames)
{
	GiveNames();
	Load(std::nullopt);
	EXPECT_TRUE(_put.empty());
}
