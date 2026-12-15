/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The load of the switch that shows the player's creature in the temple: from the save, or from the story when a save
// of an older build does not keep the switch.

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <LHVMFile.h>
#include <WorldFile.h>
#include <entt/meta/context.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CaveCreatureShown.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Systems/Implementations/CreatureCaveSystem.h"
#include "ECS/WorldSave.h"
#include "Locator.h"

using namespace openblack;
using cave_creature_shown::ShownByStory;

namespace
{

lhvm::VMVar Global(std::string name, float value)
{
	return {lhvm::DataType::Float, lhvm::VMValue(value), std::move(name)};
}

lhvm::VMTask Task(uint32_t id, std::string name)
{
	return {{}, 1, id, 0, 0, {}, std::move(name), "story.txt", lhvm::ScriptType::Script};
}

/// The scripts of a save: one control script runs, with the values of the two globals of the story
std::vector<uint8_t> ScriptsOfSave(const std::string& control, float lethysGone, float statues)
{
	const std::vector<std::string> names {"LethysGone", "PrisonStatuesDeactivated"};
	// A load takes the name of a task from the table of the scripts
	const std::vector<lhvm::VMScript> scripts {lhvm::VMScript(control, "story.txt", lhvm::ScriptType::Script, 2, {}, 0, 0, 1)};
	const lhvm::LHVMFile file(lhvm::LHVMVersion::BlackAndWhite, names, {lhvm::VMInstruction {}}, {}, scripts, {}, {},
	                          {Global(names[0], lethysGone), Global(names[1], statues)}, {Task(1, control)}, 0, 0, 1, 0, 0);
	std::ostringstream stream(std::ios::binary);
	file.Write(stream);
	const auto text = stream.str();
	return {text.begin(), text.end()};
}

class CaveCreatureLoad: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The load writes to the log of the game
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_mt>("game");
		}
		Locator::vm::emplace();
		Locator::creatureCaveSystem::emplace<ecs::systems::CreatureCaveSystem>();
	}
	void TearDown() override
	{
		Locator::creatureCaveSystem::reset();
		Locator::vm::reset();
	}

	/// Loads a save with these scripts and these sections of the systems, and tells if the temple shows the creature
	[[nodiscard]] static bool ShownAfterLoad(std::vector<uint8_t> scripts,
	                                         const std::vector<ecs::reflection::NamedSection>& sections)
	{
		gamesave::WorldFile world;
		world.chunks.push_back({.tag = gamesave::k_ScriptTag, .bytes = std::move(scripts)});
		world.chunks.push_back({.tag = gamesave::k_SystemsTag, .bytes = ecs::reflection::SaveSections(sections)});
		const entt::meta_ctx reflection;
		// The new land of the load comes first
		Locator::creatureCaveSystem::value().Reset();
		EXPECT_TRUE(ecs::world_save::LoadRunningState(reflection, world, 0, ecs::world_save::LoadKind::SavedGame));
		return Locator::creatureCaveSystem::value().IsCreatureShown();
	}
};

} // namespace

TEST(CaveCreatureShown, LethysHoldsTheCreatureFromHisVortexToTheLastStatue)
{
	EXPECT_TRUE(ShownByStory({}));
	EXPECT_TRUE(ShownByStory({.secondLandRuns = true}));
	EXPECT_FALSE(ShownByStory({.secondLandRuns = true, .lethysTakesCreature = true}));
	EXPECT_FALSE(ShownByStory({.lethysTakesCreature = true, .thirdLandRuns = true, .statuesDown = 0}));
	EXPECT_FALSE(ShownByStory({.lethysTakesCreature = true, .thirdLandRuns = true, .statuesDown = 2}));
	EXPECT_TRUE(ShownByStory({.lethysTakesCreature = true, .thirdLandRuns = true, .statuesDown = 3}));
}

// The globals of the story keep their values on the later lands
TEST(CaveCreatureShown, TheLaterLandsShowTheCreature)
{
	EXPECT_TRUE(ShownByStory({.lethysTakesCreature = true, .statuesDown = 3}));
	EXPECT_TRUE(ShownByStory({.lethysTakesCreature = true, .statuesDown = 0}));
}

TEST(CaveCreatureShown, TheFactsComeFromTheTasksAndTheGlobals)
{
	const std::map<uint32_t, lhvm::VMTask> tasks {{4, Task(4, "LandControl3")}};
	const std::vector<lhvm::VMVar> globals {Global("LethysGone", 1.0f), Global("PrisonStatuesDeactivated", 2.0f)};
	const auto facts = cave_creature_shown::FactsOf(tasks, globals);
	EXPECT_FALSE(facts.secondLandRuns);
	EXPECT_TRUE(facts.thirdLandRuns);
	EXPECT_TRUE(facts.lethysTakesCreature);
	EXPECT_EQ(facts.statuesDown, 2);

	const auto none = cave_creature_shown::FactsOf({}, {});
	EXPECT_FALSE(none.thirdLandRuns);
	EXPECT_FALSE(none.lethysTakesCreature);
	EXPECT_EQ(none.statuesDown, 0);
}

TEST_F(CaveCreatureLoad, ASaveOfAnOlderBuildTakesTheSwitchFromTheStory)
{
	EXPECT_FALSE(ShownAfterLoad(ScriptsOfSave("LandControl3", 1.0f, 1.0f), {}));
	EXPECT_TRUE(ShownAfterLoad(ScriptsOfSave("LandControl3", 1.0f, 3.0f), {}));
	EXPECT_FALSE(ShownAfterLoad(ScriptsOfSave("LandControl2", 1.0f, 0.0f), {}));
	EXPECT_TRUE(ShownAfterLoad(ScriptsOfSave("LandControl2", 0.0f, 0.0f), {}));
	EXPECT_TRUE(ShownAfterLoad(ScriptsOfSave("LandControl1", 0.0f, 0.0f), {}));
}

// The switch of the save wins over the place in the story
TEST_F(CaveCreatureLoad, TheSwitchOfTheSaveComesBack)
{
	const entt::meta_ctx reflection;
	for (const bool shown : {false, true})
	{
		Locator::creatureCaveSystem::value().SetCreatureShown(shown);
		const auto sections = ecs::world_save::SavedSystemSections(reflection);
		EXPECT_EQ(ShownAfterLoad(ScriptsOfSave("LandControl3", 1.0f, shown ? 0.0f : 3.0f), sections), shown);
	}
}
