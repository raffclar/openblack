/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The running state that each system keeps beside the entities goes into a saved world and comes back the same: a save,
// a load into a new system and a save again give the same bytes.

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <HNDFile.h>
#include <entt/core/hashed_string.hpp>
#include <entt/entity/entity.hpp>
#include <entt/meta/context.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/CameraTrack.h"
#include "3D/WaterRings.h"
#include "CHLApi.h"
#include "Camera/CameraBookmarks.h"
#include "Camera/ScriptCameraModel.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AdvisorVoiceSystemInterface.h"
#include "ECS/Systems/Implementations/AnimalSystem.h"
#include "ECS/Systems/Implementations/CameraBookmarkSystem.h"
#include "ECS/Systems/Implementations/CameraHelpSystem.h"
#include "ECS/Systems/Implementations/CameraPathSystem.h"
#include "ECS/Systems/Implementations/CameraZoneSystem.h"
#include "ECS/Systems/Implementations/CinematicDirectorSystem.h"
#include "ECS/Systems/Implementations/CreatureAudioSystem.h"
#include "ECS/Systems/Implementations/CreatureCaveSystem.h"
#include "ECS/Systems/Implementations/CreatureFightSystem.h"
#include "ECS/Systems/Implementations/CreatureHelpSystem.h"
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/CreaturePhysiologySystem.h"
#include "ECS/Systems/Implementations/DialogueControlSystem.h"
#include "ECS/Systems/Implementations/ExplosionSystem.h"
#include "ECS/Systems/Implementations/FireSystem.h"
#include "ECS/Systems/Implementations/ForestSystem.h"
#include "ECS/Systems/Implementations/GuidanceSystem.h"
#include "ECS/Systems/Implementations/HandDemoSystem.h"
#include "ECS/Systems/Implementations/HelpMessageSystem.h"
#include "ECS/Systems/Implementations/HelpTextSystem.h"
#include "ECS/Systems/Implementations/InfluenceSystem.h"
#include "ECS/Systems/Implementations/LandSystem.h"
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "ECS/Systems/Implementations/LiquidParticleSystem.h"
#include "ECS/Systems/Implementations/MagicShieldSystem.h"
#include "ECS/Systems/Implementations/MagicSystem.h"
#include "ECS/Systems/Implementations/MiracleFxSystem.h"
#include "ECS/Systems/Implementations/ScriptControlSystem.h"
#include "ECS/Systems/Implementations/ScriptMusicSystem.h"
#include "ECS/Systems/Implementations/SnowSystem.h"
#include "ECS/Systems/Implementations/TeleportSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"
#include "ECS/Systems/Implementations/TownSystem.h"
#include "ECS/Systems/Implementations/WaterRingSystem.h"
#include "ECS/Systems/Implementations/WeatherSystem.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Help/StoryHistory.h"
#include "Locator.h"
#include "Resources/Resources.h"
#include "Sound/GameMusic.h"

using namespace openblack;
using namespace openblack::ecs::systems;
namespace reflection = openblack::ecs::reflection;

namespace
{

const entt::meta_ctx& Context()
{
	static const auto k_Context = []() {
		auto made = std::make_unique<entt::meta_ctx>();
		reflection::RegisterComponents(*made);
		return made;
	}();
	return *k_Context;
}

std::vector<uint8_t> StateOf(const SavedStateInterface& system)
{
	reflection::BinaryWriter out(Context());
	system.SaveState(out);
	// Every value goes in: none is left out as a value the archive cannot keep
	for (const auto& unsaved : out.Unsaved())
	{
		ADD_FAILURE() << "not kept: " << unsaved.place << " (" << unsaved.type << ")";
	}
	return std::move(out.Bytes());
}

/// Loads the state of one system into another and checks that the other gives the same bytes
void LoadInto(SavedStateInterface& system, const std::vector<uint8_t>& bytes)
{
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), bytes, identity);
	ASSERT_TRUE(system.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_EQ(StateOf(system), bytes);
}

/// The bytes from the first byte to the end of the save that no presentation value holds
size_t SyncedBytesAfter(const SavedStateInterface& system, size_t first)
{
	reflection::BinaryWriter out(Context());
	system.SaveState(out);
	size_t synced = out.Size() - first;
	for (const auto& [start, end] : out.PresentationRanges())
	{
		if (end > first)
		{
			synced -= end - std::max(start, first);
		}
	}
	return synced;
}

} // namespace

TEST(SavedSystemState, TheScriptsScreenComesBack)
{
	CinematicDirectorSystem saved;
	saved.FadeTo(10, 20, 30, 2);
	saved.SetWideScreen(true, 7);
	saved.SetCloseClipping(true);
	saved.SetTextColour({200, 100, 50});
	saved.WriteText(u"Hello", {0.1f, 0.2f}, {0.5f, 0.1f}, 0.05f, 1.0f);
	saved.ProcessTurn();
	CinematicDirectorSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_EQ(loaded.GetFadeColour(), saved.GetFadeColour());
	EXPECT_TRUE(loaded.IsWideScreenOn());
	EXPECT_EQ(loaded.GetWideScreenOwner(), 7u);
	// The close clipping of the scripts is not kept: the game clears it when it loads a game
	EXPECT_FALSE(loaded.IsCloseClipping());
	ASSERT_EQ(loaded.GetTexts().size(), 1u);
	EXPECT_EQ(loaded.GetTexts().front().words, u"Hello");
}

TEST(SavedSystemState, ASavedGameKeepsNoFadeAndNoWordsOfTheScripts)
{
	CinematicDirectorSystem saved;
	saved.FadeTo(0, 0, 0, 2);
	saved.SetWideScreen(true, 7);
	saved.SetTextColour({200, 100, 50});
	saved.WriteText(u"Hello", {0.1f, 0.2f}, {0.5f, 0.1f}, 0.05f, 1.0f);
	saved.ProcessTurn();
	ASSERT_FALSE(saved.IsFadeFinished());
	saved.SetSavedGameForm(true);
	const auto bytes = StateOf(saved);
	saved.SetSavedGameForm(false);
	// The form of the save changes nothing in the world that saves
	EXPECT_FALSE(saved.IsFadeFinished());
	EXPECT_EQ(saved.GetTexts().size(), 1u);

	CinematicDirectorSystem loaded;
	loaded.SetTextColour({200, 100, 50});
	loaded.SetSavedGameForm(true);
	LoadInto(loaded, bytes);
	loaded.SetSavedGameForm(false);
	// The fade is over and clear, and no words show. The cinema bars stay.
	EXPECT_TRUE(loaded.IsFadeFinished());
	EXPECT_EQ(loaded.GetFadeColour(), 0u);
	EXPECT_TRUE(loaded.GetTexts().empty());
	EXPECT_TRUE(loaded.IsWideScreenOn());
	EXPECT_EQ(loaded.GetWideScreenOwner(), 7u);
}

TEST(SavedSystemState, TheLoadOfASavedGameKeepsTheColourOfTheWordsOfThisComputer)
{
	CinematicDirectorSystem saved;
	saved.FadeTo(0, 0, 0, 0);
	saved.SetTextColour({200, 100, 50});
	saved.WriteText(u"Hello", {0.1f, 0.2f}, {0.5f, 0.1f}, 0.05f, 1.0f);
	// A file of an older build keeps the fade and the words
	const auto bytes = StateOf(saved);

	CinematicDirectorSystem loaded;
	loaded.SetTextColour({1, 2, 3});
	loaded.SetSavedGameForm(true);
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), bytes, identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	loaded.SetSavedGameForm(false);
	EXPECT_TRUE(loaded.IsFadeFinished());
	EXPECT_EQ(loaded.GetFadeColour(), 0u);
	EXPECT_TRUE(loaded.GetTexts().empty());
	// The next words that a script writes have the colour of this computer
	loaded.WriteText(u"Again", {0.1f, 0.2f}, {0.5f, 0.1f}, 0.05f, 0.0f);
	ASSERT_EQ(loaded.GetTexts().size(), 1u);
	EXPECT_EQ(loaded.GetTexts().front().colour, glm::u8vec3(1, 2, 3));

	// A world state gives back the screen of the world exactly
	CinematicDirectorSystem world;
	LoadInto(world, bytes);
	EXPECT_EQ(world.GetFadeColour(), saved.GetFadeColour());
	EXPECT_EQ(world.GetTexts().size(), 1u);
}

TEST(SavedSystemState, TheOwnersOfTheDialogueAndOfTheSpeedComeBack)
{
	DialogueControlSystem dialogue;
	dialogue.Request(12, 0);
	DialogueControlSystem loadedDialogue;
	LoadInto(loadedDialogue, StateOf(dialogue));
	EXPECT_EQ(loadedDialogue.GetOwner(), 12u);

	ScriptControlSystem control;
	control.StartGameSpeed(5);
	control.StoreCameraDetails({.origin = {1.0f, 2.0f, 3.0f}, .focus = {4.0f, 5.0f, 6.0f}});
	ScriptControlSystem loadedControl;
	LoadInto(loadedControl, StateOf(control));
	// Another task cannot end the speed that task 5 holds
	EXPECT_FALSE(loadedControl.EndGameSpeed(6));
	EXPECT_EQ(loadedControl.GetCameraDetails().focus, glm::vec3(4.0f, 5.0f, 6.0f));
}

TEST(SavedSystemState, TheWordsOfTheSpeedShowAfterALoadAlsoWhenATaskHoldsTheSpeed)
{
	ScriptControlSystem control;
	EXPECT_FALSE(control.HidesSpeedWords());
	control.StartGameSpeed(5);
	EXPECT_TRUE(control.HidesSpeedWords());
	ScriptControlSystem loaded;
	LoadInto(loaded, StateOf(control));
	// The task holds the speed again, but the words of a slower or quicker game are not hidden
	EXPECT_EQ(loaded.GetGameSpeedOwner(), 5u);
	EXPECT_FALSE(loaded.HidesSpeedWords());
	// Only a new start of the control hides them again
	loaded.StartGameSpeed(5);
	EXPECT_TRUE(loaded.HidesSpeedWords());
}

TEST(SavedSystemState, TheEndOfTheControlOfTheSpeedShowsTheWordsAgain)
{
	ScriptControlSystem control;
	control.StartGameSpeed(5);
	// Another task does not take the speed or change the words
	control.StartGameSpeed(6);
	EXPECT_EQ(control.GetGameSpeedOwner(), 5u);
	EXPECT_FALSE(control.EndGameSpeed(6));
	EXPECT_TRUE(control.HidesSpeedWords());
	EXPECT_TRUE(control.EndGameSpeed(5));
	EXPECT_FALSE(control.HidesSpeedWords());
	control.StartGameSpeed(6);
	control.Reset();
	EXPECT_FALSE(control.HidesSpeedWords());
}

TEST(SavedSystemState, TheFightSwitchesOfCreatureIsleComeBack)
{
	CreatureFightSystem saved;
	// The base game sets no switch, so its saves have no section
	EXPECT_FALSE(saved.IsleSwitchesUsed());
	saved.SetFightExit(false);
	EXPECT_FALSE(saved.IsleSwitchesUsed());
	saved.SetFightLock(1);
	EXPECT_TRUE(saved.IsleSwitchesUsed());
	saved.SetFightQueueOnly(1);
	saved.SetFightCameraExit(false);
	CreatureFightSystem loaded;
	LoadInto(*loaded.GetIsleSwitchState(), StateOf(*saved.GetIsleSwitchState()));
	EXPECT_TRUE(loaded.FightLocked());
	EXPECT_TRUE(loaded.IsExitHeld());
	EXPECT_FALSE(loaded.GetFightExit());
	EXPECT_EQ(StateOf(*loaded.GetIsleSwitchState()), StateOf(*saved.GetIsleSwitchState()));
	// A save with no section puts the switches back
	loaded.ResetIsleSwitches();
	EXPECT_FALSE(loaded.IsleSwitchesUsed());
	EXPECT_TRUE(loaded.GetFightExit());
	// The switch of the base game stays as its scripts set it
	loaded.SetFightExit(false);
	loaded.ResetIsleSwitches();
	EXPECT_FALSE(loaded.GetFightExit());
}

TEST(SavedSystemState, TheVillagerSoundSwitchOfCreatureIsleComesBack)
{
	chlapi::CHLApi saved;
	const auto baseBytes = StateOf(saved);
	saved.SetVillagerSoundOn(false);
	// Only the switch that is off goes in the save, so the saves of the base game stay the same
	EXPECT_GT(StateOf(saved).size(), baseBytes.size());
	chlapi::CHLApi loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_FALSE(loaded.IsVillagerSoundOn());
	// A save with no value for the switch puts it on again
	LoadInto(loaded, baseBytes);
	EXPECT_TRUE(loaded.IsVillagerSoundOn());
}

TEST(SavedSystemState, TheCreaturesVoiceSwitchesComeBack)
{
	CreatureAudioSystem saved;
	saved.SetMuted(true);
	saved.SetOtherVoicesEnabled(false);
	CreatureAudioSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_TRUE(loaded.IsMuted());
}

TEST(SavedSystemState, TheSnowAndTheRingsOnTheWaterComeBack)
{
	SnowSystem snow;
	snow.Cover(42.0f);
	SnowSystem loadedSnow;
	LoadInto(loadedSnow, StateOf(snow));
	EXPECT_EQ(loadedSnow.GetDepth({1000.0f, 1000.0f}), snow.GetDepth({1000.0f, 1000.0f}));

	WaterRingSystem rings;
	ASSERT_TRUE(rings.Add({.position = {1.0f, 2.0f, 3.0f}, .age = 40, .growth = 2.0f, .cell = 0x31}));
	rings.Update(std::chrono::milliseconds(20), std::chrono::milliseconds(20));
	WaterRingSystem loadedRings;
	LoadInto(loadedRings, StateOf(rings));
	ASSERT_EQ(loadedRings.GetRings().size(), 1u);
	EXPECT_EQ(loadedRings.GetRings().front().age, rings.GetRings().front().age);
}

// The game keeps the snow, the change of the snow under each block and the melt in a saved game. Its load empties the list
// of the blocks to paint again.
TEST(SavedSystemState, ASavedGameKeepsTheSnowButNotTheListOfBlocksToPaint)
{
	SnowSystem snow;
	snow.Cover(40.0f);
	// The melt lists blocks to paint again after a while
	std::vector<uint8_t> world;
	std::vector<uint8_t> savedGame;
	for (int turn = 0; turn < 200 && world == savedGame; ++turn)
	{
		snow.ProcessTurn({});
		world = StateOf(snow);
		snow.SetSavedGameForm(true);
		savedGame = StateOf(snow);
		snow.SetSavedGameForm(false);
	}
	ASSERT_NE(world, savedGame);
	// The form of the save changes nothing in the world that saves
	EXPECT_EQ(StateOf(snow), world);

	SnowSystem loaded;
	loaded.SetSavedGameForm(true);
	LoadInto(loaded, savedGame);
	loaded.SetSavedGameForm(false);
	EXPECT_EQ(loaded.GetDepth({1000.0f, 1000.0f}), snow.GetDepth({1000.0f, 1000.0f}));
	EXPECT_EQ(StateOf(loaded), savedGame);

	// The load of a saved game from an older build also empties the list
	SnowSystem older;
	older.SetSavedGameForm(true);
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), world, identity);
	ASSERT_TRUE(older.LoadState(in));
	older.SetSavedGameForm(false);
	EXPECT_EQ(StateOf(older), savedGame);

	// A world state keeps the list
	SnowSystem exact;
	LoadInto(exact, world);
}

TEST(SavedSystemState, TheWeathersSwitchesComeBack)
{
	WeatherSystem saved;
	saved.SetClimateSystemEnabled(false);
	saved.SetStormCreationEnabled(false);
	WeatherSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_FALSE(loaded.IsClimateSystemEnabled());
	EXPECT_FALSE(loaded.IsStormCreationEnabled());
}

// The game keeps the two switches of the scripts in no save, and the clear of the land before a load sets them on
TEST(SavedSystemState, ASavedGameSetsTheWeathersSwitchesOn)
{
	WeatherSystem saved;
	saved.SetClimateSystemEnabled(false);
	saved.SetStormCreationEnabled(false);
	saved.SetSavedGameForm(true);
	const auto bytes = StateOf(saved);
	saved.SetSavedGameForm(false);
	// The form of the save changes nothing in the world that saves
	EXPECT_FALSE(saved.IsClimateSystemEnabled());
	EXPECT_FALSE(saved.IsStormCreationEnabled());

	WeatherSystem loaded;
	loaded.SetSavedGameForm(true);
	LoadInto(loaded, bytes);
	loaded.SetSavedGameForm(false);
	EXPECT_TRUE(loaded.IsClimateSystemEnabled());
	EXPECT_TRUE(loaded.IsStormCreationEnabled());
}

// A file of an older build keeps the switches off. The load of a saved game sets them on all the same.
TEST(SavedSystemState, TheLoadOfAnOlderSavedGameSetsTheWeathersSwitchesOn)
{
	WeatherSystem saved;
	saved.SetClimateSystemEnabled(false);
	saved.SetStormCreationEnabled(false);
	const auto bytes = StateOf(saved);

	WeatherSystem loaded;
	loaded.SetSavedGameForm(true);
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), bytes, identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	loaded.SetSavedGameForm(false);
	EXPECT_TRUE(loaded.IsClimateSystemEnabled());
	EXPECT_TRUE(loaded.IsStormCreationEnabled());
}

TEST(SavedSystemState, ALoadedGameHasCalmBackgroundWeather)
{
	WeatherSystem saved;
	saved.SetBackgroundWeather({.temperature = 11, .rain = 40, .overcast = 60});
	WeatherSystem loaded;
	loaded.SetBackgroundWeather({.temperature = 5, .snow = 20});
	LoadInto(loaded, StateOf(saved));
	const auto background = loaded.GetBackgroundWeather();
	EXPECT_EQ(background.temperature, 0);
	EXPECT_EQ(background.rain, 0);
	EXPECT_EQ(background.snow, 0);
	EXPECT_EQ(background.overcast, 0);
}

// The game sets its turn to 0 when it clears the land. A new land's climates then take the month of turn 0.
TEST(SavedSystemState, ANewLandsWeatherStartsAtTurnZero)
{
	Locator::entitiesRegistry::emplace<ecs::Registry>();
	WeatherSystem played;
	played.ProcessStorms(54321);
	played.Reset();
	WeatherSystem fresh;
	fresh.Reset();
	EXPECT_EQ(StateOf(played), StateOf(fresh));
	Locator::entitiesRegistry::reset();
}

TEST(SavedSystemState, AFireListWithNoFireComesBack)
{
	const FireSystem saved;
	FireSystem loaded;
	LoadInto(loaded, StateOf(saved));
}

TEST(SavedSystemState, TheShakesOfTheCameraAndTheCreaturesHelpComeBack)
{
	ExplosionSystem explosions;
	explosions.AddShake({1.0f, 2.0f, 3.0f}, 50.0f, 2.0f, 1000, false);
	ExplosionSystem loadedExplosions;
	LoadInto(loadedExplosions, StateOf(explosions));
	EXPECT_TRUE(loadedExplosions.IsShaking());

	CreatureHelpSystem help;
	help.SetHelpOn(false);
	CreatureHelpSystem loadedHelp;
	LoadInto(loadedHelp, StateOf(help));
	EXPECT_FALSE(loadedHelp.IsHelpOn());
}

TEST(SavedSystemState, TheStateOfANewLandComesBack)
{
	// Each system as a new land has it gives the same bytes after a load
	const auto check = [](auto saved, auto loaded) { LoadInto(loaded, StateOf(saved)); };
	check(AnimalSystem {}, AnimalSystem {});
	check(CreatureMindSystem {}, CreatureMindSystem {});
	check(CreaturePhysiologySystem {}, CreaturePhysiologySystem {});
	check(ForestSystem {}, ForestSystem {});
	check(GuidanceSystem {}, GuidanceSystem {});
	check(HelpMessageSystem {}, HelpMessageSystem {});
	check(InfluenceSystem {}, InfluenceSystem {});
	check(TeleportSystem {}, TeleportSystem {});
}

// The world state that the game server sends keeps the body time and the fainting switch of the creature tools. A client
// that loads the world of the server thus has the values of the room.
TEST(SavedSystemState, TheBodyTimeAndTheFaintingSwitchComeBack)
{
	CreaturePhysiologySystem saved;
	saved.SetTimeScale(60.0f);
	saved.SetFaintingEnabled(false);
	CreaturePhysiologySystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_EQ(loaded.GetTimeScale(), 60.0f);
	EXPECT_FALSE(loaded.IsFaintingEnabled());
}

TEST(SavedSystemState, TheGuidanceAfterALoadGivesTheSameBytesAndDrawsTheStampsAgain)
{
	// The stamps of this land are drawn: a load starts the guidance again, but a save before the next turn is the same
	GuidanceSystem saved;
	saved.EndWaits();
	ASSERT_FALSE(saved.StampsDue());
	GuidanceSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_TRUE(loaded.StampsDue());

	// A load of the loaded state asks for the stamps again too, and its bytes stay the same
	GuidanceSystem again;
	LoadInto(again, StateOf(loaded));
	EXPECT_TRUE(again.StampsDue());
	EXPECT_EQ(StateOf(again), StateOf(saved));
}

TEST(SavedSystemState, TheInfluenceStateKeepsTheOldPlaceOfTheRemovedTurnField)
{
	// A save from before the removal starts with the turn of the last share step, 4 bytes long. The state keeps that place,
	// so the size of the saved state does not change and an old save still loads.
	constexpr size_t k_RemovedFieldSize = sizeof(uint32_t);
	const auto bytes = StateOf(InfluenceSystem {});
	ASSERT_GT(bytes.size(), k_RemovedFieldSize);
	EXPECT_TRUE(std::all_of(bytes.begin(), bytes.begin() + k_RemovedFieldSize, [](uint8_t byte) { return byte == 0; }));

	auto old = bytes;
	old.at(0) = 77;
	InfluenceSystem loaded;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), old, identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_EQ(StateOf(loaded), bytes);
}

TEST(SavedSystemState, TheStoryHistoryComesBack)
{
	help::StoryHistory history;
	history.Add({.text = 12, .interaction = 1, .number = 2.5f, .narrator = 3});
	history.Add({.text = 40, .interaction = 0, .number = 0.0f, .narrator = 2});
	reflection::BinaryWriter out(Context());
	reflection::Save(out, history);
	help::StoryHistory loaded;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), out.Bytes(), identity);
	reflection::Load(in, loaded);
	ASSERT_FALSE(in.Failed());
	EXPECT_EQ(loaded.Count(), 2u);
	ASSERT_TRUE(loaded.Back(1).has_value());
	EXPECT_EQ(loaded.Back(1)->text, 12u);
	EXPECT_EQ(loaded.Back(1)->number, 2.5f);

	// The help's texts with no dialogue started give the same bytes after a load
	const HelpTextSystem texts;
	HelpTextSystem loadedTexts;
	LoadInto(loadedTexts, StateOf(texts));
	EXPECT_FALSE(loadedTexts.KeepsSelectPress());
}

TEST(SavedSystemState, TheSelectPressThatTheHelpKeepsComesBack)
{
	HelpTextSystem texts;
	texts.KeepSelectPress(true);
	HelpTextSystem loaded;
	LoadInto(loaded, StateOf(texts));
	EXPECT_TRUE(loaded.KeepsSelectPress());
	// A new land starts with no select press
	loaded.Reset();
	EXPECT_FALSE(loaded.KeepsSelectPress());
}

TEST(SavedSystemState, TheHelpOfEachComputerIsAPresentationPart)
{
	// Each computer has its own help level, help record and help scripts, so no byte of the help is synced. The owner of
	// the dialogue is a value of the help too.
	const auto wholeSection = [](const SavedStateInterface& system) {
		reflection::BinaryWriter out(Context());
		system.SaveState(out);
		using Ranges = std::vector<std::pair<size_t, size_t>>;
		EXPECT_EQ(out.PresentationRanges(), Ranges({{0, out.Bytes().size()}}));
	};
	wholeSection(HelpMessageSystem {});
	wholeSection(HelpTextSystem {});
	wholeSection(GuidanceSystem {});
	wholeSection(CreatureHelpSystem {});
	DialogueControlSystem dialogue;
	dialogue.Request(12, 0);
	wholeSection(dialogue);
}

TEST(SavedSystemState, TheHelpTextsStopTheAdvisorsWithNoVoicesOnTheComputer)
{
	// A computer that shows nothing, such as the dedicated server, has no advisors' voices
	ASSERT_FALSE(Locator::advisorVoiceSystem::has_value());
	HelpTextSystem texts;
	texts.StopVoices();
	texts.InterruptAdvisors();
	texts.InterruptAdvisorsByEscape();
	EXPECT_TRUE(texts.IsTextRead());
}

TEST(SavedSystemState, TheScriptsCameraComesBackAsItWas)
{
	const auto flat = [](float, float) { return 0.0f; };
	ScriptCameraModel saved({0.0f, 50.0f, 0.0f}, {10.0f, 0.0f, 10.0f}, flat);
	saved.MoveOrigin({100.0f, 60.0f, 40.0f}, 3.0f);
	saved.SetFollowSettings(30.0f, 0.5f, 1.0f, false);
	const auto bytes = [](const ScriptCameraModel& model) {
		reflection::BinaryWriter out(Context());
		reflection::Save(out, model.GetSaved());
		return std::move(out.Bytes());
	};
	const auto savedBytes = bytes(saved);
	ScriptCameraModel::Saved read;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), savedBytes, identity);
	reflection::Load(in, read);
	ASSERT_FALSE(in.Failed());
	EXPECT_EQ(in.Remaining(), 0u);
	ScriptCameraModel loaded({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, flat);
	loaded.Restore(read, {});
	EXPECT_EQ(bytes(loaded), savedBytes);
	EXPECT_EQ(loaded.GetTargetOrigin(), saved.GetTargetOrigin());
	EXPECT_FALSE(loaded.Arrived());
}

TEST(SavedSystemState, TheMagicSystemsHandAndListsComeBack)
{
	MagicSystem saved;
	saved.SetIgnoreInfluence(true);
	MagicSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_TRUE(loaded.IsIgnoringInfluence());
	EXPECT_FALSE(loaded.GetHeldSeed().has_value());
}

TEST(SavedSystemState, TheShieldsObjectsAndTheirReactionsComeBack)
{
	const auto spell = static_cast<entt::entity>(3);
	const auto dome = static_cast<entt::entity>(4);
	// The bytes as the shield system writes them: each shield miracle's object, the reactions, and the next to spread
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::unordered_map<entt::entity, entt::entity> {{spell, dome}});
	out.WriteSize(1);
	reflection::Save(out, uint32_t {7});
	reflection::Save(out, dome);
	reflection::Save(out, static_cast<Reaction>(1));
	reflection::Save(out, 25.0f);
	reflection::Save(out, uint32_t {100});
	reflection::Save(out, std::vector<entt::entity> {static_cast<entt::entity>(9)});
	reflection::Save(out, size_t {0});
	MagicShieldSystem loaded;
	LoadInto(loaded, out.Bytes());
	EXPECT_TRUE(loaded.HasObject(spell));
	EXPECT_FALSE(loaded.HasObject(dome));
}

TEST(SavedSystemState, TheTribesNamesThatSpinComeBackWithTheRingOfTheHand)
{
	MiracleFxSystem saved;
	saved.TribalPowerColumn(Tribe::CELTIC, {1.0f, 2.0f, 3.0f}, PlayerNames::PLAYER_TWO);
	saved.StartTribalPowerRing(Tribe::NORSE);
	MiracleFxSystem loaded;
	LoadInto(loaded, StateOf(saved));
	// The ring is the hand's ring again: stopping it in both leaves the same names
	saved.StopTribalPowerRing();
	loaded.StopTribalPowerRing();
	EXPECT_EQ(StateOf(loaded), StateOf(saved));
}

TEST(SavedSystemState, ThePauseOfTheCameraPathComesBack)
{
	CameraPathSystem saved;
	saved.Pause();
	CameraPathSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_TRUE(loaded.IsPaused());
	EXPECT_FALSE(loaded.HoldsCamera());
}

TEST(SavedSystemState, TheDropsTheDustAndTheMotesComeBack)
{
	const auto sources = []() {
		return LiquidParticleSystem::Sources {.random = []() { return 7; },
		                                      .altitude = [](int32_t /*x*/, int32_t /*z*/) { return 0.0f; },
		                                      .drawDue = [](frame_pace::Pace& /*pace*/) { return true; }};
	};
	LiquidParticleSystem saved(sources());
	saved.Add({1.0f, 20.0f, 3.0f}, {0.0f, 1.0f, 0.0f}, 2.0f, 0xFF800000u, liquid_particles::Kind::Liquid);
	saved.Add({4.0f, 5.0f, 6.0f}, {1.0f, 0.0f, 0.0f}, 1.0f, 0x80FFFFFFu, liquid_particles::Kind::Dust);
	saved.UpdateFrame(0.1f, true);
	LiquidParticleSystem loaded(sources());
	LoadInto(loaded, StateOf(saved));
	ASSERT_EQ(loaded.Particles().size(), saved.Particles().size());
	for (size_t i = 0; i < saved.Particles().size(); ++i)
	{
		EXPECT_EQ(loaded.Particles()[i].position, saved.Particles()[i].position);
		EXPECT_EQ(loaded.Particles()[i].age, saved.Particles()[i].age);
		EXPECT_EQ(loaded.Particles()[i].kind, saved.Particles()[i].kind);
	}
	// Both carry on the same
	saved.UpdateFrame(0.1f, true);
	loaded.UpdateFrame(0.1f, true);
	EXPECT_EQ(StateOf(loaded), StateOf(saved));
}

TEST(SavedSystemState, TheMusicThatTheScriptsChoseComesBack)
{
	audio::GameMusic saved;
	saved.AttachMusic(7, audio::MusicType::CelticChantVox);
	saved.AttachMusic(9, audio::MusicType::ScriptPiperTune);
	saved.SetAlignmentMusicEnabled(false);
	audio::GameMusic loaded;
	LoadInto(loaded, StateOf(saved));
	// The most recently attached stays first
	ASSERT_EQ(loaded.GetAttachedMusic().size(), 2u);
	EXPECT_EQ(loaded.GetAttachedMusic()[0].thing, 9u);
	EXPECT_EQ(loaded.GetAttachedMusic()[1].type, audio::MusicType::CelticChantVox);
	EXPECT_FALSE(loaded.IsAlignmentMusicEnabled());
	// No music plays after the load until a game turn picks it
	EXPECT_EQ(loaded.GetPlaying(), audio::MusicType::None);
}

TEST(SavedSystemState, TheMusicThatTheScriptsStartedComesBackWithItsLyricsAndNoSound)
{
	ecs::systems::ScriptMusicSystem saved;
	saved.SetBanksLoaded(false);
	saved.Start(audio::MusicType::NorseChant);
	ecs::systems::ScriptMusicSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_EQ(loaded.GetMusic().GetType(), audio::MusicType::NorseChant);
	EXPECT_FALSE(loaded.GetMusic().IsStarted());
	EXPECT_FALSE(loaded.GetMusic().GetPlace().has_value());
	EXPECT_EQ(loaded.GetMusic().GetLyrics().line, 0);
}

TEST(SavedSystemState, EachVillageCentreKeepsTheEffectOfItsSymbols)
{
	const std::unordered_map<entt::entity, uint32_t> symbols {{static_cast<entt::entity>(5), 9u},
	                                                          {static_cast<entt::entity>(12), 31u}};
	reflection::BinaryWriter out(Context());
	reflection::Save(out, symbols);
	TownSystem towns;
	LoadInto(towns, out.Bytes());
}

TEST(SavedSystemState, TheVillageCentresLetTheirSymbolsGoToMakeThemAgain)
{
	const std::unordered_map<entt::entity, uint32_t> symbols {{static_cast<entt::entity>(5), 9u}};
	reflection::BinaryWriter out(Context());
	reflection::Save(out, symbols);
	TownSystem towns;
	LoadInto(towns, out.Bytes());
	ASSERT_EQ(towns.BeliefSymbolsOf(static_cast<entt::entity>(5)), std::optional<uint32_t>(9u));
	// Players joined after the land made its centres: each centre starts a new effect at the next frame
	towns.MakeBeliefSymbolsAgain();
	EXPECT_FALSE(towns.BeliefSymbolsOf(static_cast<entt::entity>(5)).has_value());
}

TEST(SavedSystemState, WhatTheCameraLetsThePlayerDoComesBack)
{
	CameraHelpSystem saved;
	saved.Get().features = 0x15;
	saved.Get().autoPitch = 0.25f;
	saved.Get().autoPitchHeight = 80.0f;
	saved.Get().handReach = 123.0f;
	CameraHelpSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_EQ(loaded.Get().features, 0x15u);
	EXPECT_FLOAT_EQ(loaded.Get().autoPitch, 0.25f);
	EXPECT_FLOAT_EQ(loaded.Get().autoPitchHeight, 80.0f);
	// With no level from a script, the load sets the normal level, which gives the normal reach of the hand
	EXPECT_FLOAT_EQ(loaded.Get().handReach, camera_help::CameraHelp {}.handReach);
	EXPECT_FALSE(loaded.Get().interfaceLevel.has_value());
}

TEST(SavedSystemState, TheLoadSetsTheSavedInterfaceLevelAgainAndKeepsTheSavedFeatures)
{
	CameraHelpSystem saved;
	ASSERT_TRUE(saved.Get().SetInterfaceLevel(1));
	saved.Get().features = 0x15;
	saved.Get().autoPitch = 0.25f;
	saved.Get().autoPitchHeight = 80.0f;
	CameraHelpSystem loaded;
	LoadInto(loaded, StateOf(saved));
	ASSERT_TRUE(loaded.Get().interfaceLevel.has_value());
	EXPECT_EQ(*loaded.Get().interfaceLevel, 1);
	// The keys and the reach of the hand come from the level
	EXPECT_TRUE(loaded.Get().cameraKeys);
	EXPECT_FALSE(loaded.Get().placeKeys);
	EXPECT_FLOAT_EQ(loaded.Get().handReach, 75.0f);
	// The saved features and the saved pitch replace those of the level
	EXPECT_EQ(loaded.Get().features, 0x15u);
	EXPECT_FLOAT_EQ(loaded.Get().autoPitch, 0.25f);
	EXPECT_FLOAT_EQ(loaded.Get().autoPitchHeight, 80.0f);
}

TEST(SavedSystemState, ASaveWithNoInterfaceLevelSetsTheNormalLevel)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, 0x15u);
	reflection::Save(out, 0.25f);
	reflection::Save(out, 80.0f);
	const auto bytes = out.Bytes();
	CameraHelpSystem loaded;
	ASSERT_TRUE(loaded.Get().SetInterfaceLevel(1));
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), bytes, identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_FALSE(loaded.Get().interfaceLevel.has_value());
	EXPECT_TRUE(loaded.Get().placeKeys);
	EXPECT_FLOAT_EQ(loaded.Get().handReach, camera_help::CameraHelp {}.handReach);
	EXPECT_EQ(loaded.Get().features, 0x15u);
}

namespace
{
/// The game's clock and a recording in the cache: a record each 10 hundredths, a mark at records 12 and 40
class SavedHandDemonstration: public testing::Test
{
protected:
	static constexpr size_t k_Records = 60;

	void SetUp() override
	{
		Locator::time::emplace<TimeSystem>([] { return uint32_t {0}; });
		auto file = std::make_shared<hnd::HNDFile>();
		file->records.resize(k_Records);
		for (size_t i = 0; i < k_Records; ++i)
		{
			file->records[i].time = 5000 + static_cast<uint32_t>(i * 10);
			file->records[i].trigger = i == 12 || i == 40 ? 1 : 0;
			file->records[i].cameraPosition[0] = static_cast<float>(i);
		}
		Locator::resources::emplace<resources::Resources>();
		Locator::resources::value().GetHandDemos().Register(entt::hashed_string("rotate").value(), [file] { return file; });
	}
	void TearDown() override
	{
		Locator::resources::reset();
		Locator::time::reset();
	}

	static void Turn(HandDemoSystem& system, uint32_t turn)
	{
		Locator::time::value().ResumeAtTurn(turn, 0);
		system.ProcessTurn();
	}
	/// Plays the turns, and reads a mark as soon as it comes. Returns the turns of the marks, then the turn of the end.
	static std::vector<uint32_t> Finish(HandDemoSystem& system, uint32_t from)
	{
		std::vector<uint32_t> turns;
		for (uint32_t turn = from; turn < from + 20; ++turn)
		{
			Turn(system, turn);
			if (!system.IsPlaying(0))
			{
				turns.push_back(turn);
				break;
			}
			if (system.TakeTrigger())
			{
				turns.push_back(turn);
			}
		}
		return turns;
	}
};
} // namespace

TEST_F(SavedHandDemonstration, ContinuesFromItsPlaceAfterALoad)
{
	constexpr uint32_t k_Task = 28;
	Locator::time::value().ResumeAtTurn(100, 0);
	HandDemoSystem saved;
	saved.Play("rotate", k_Task, true, true);
	Turn(saved, 101);
	Turn(saved, 102);
	ASSERT_TRUE(saved.TakeTrigger());
	Turn(saved, 103);
	const auto bytes = StateOf(saved);
	const auto before = saved.GetStatus();
	ASSERT_TRUE(before.has_value());

	HandDemoSystem loaded;
	LoadInto(loaded, bytes);
	EXPECT_TRUE(loaded.IsPlaying(k_Task));
	EXPECT_FALSE(loaded.IsPlaying(k_Task + 1));
	EXPECT_TRUE(loaded.IsReplaying());
	const auto after = loaded.GetStatus();
	ASSERT_TRUE(after.has_value());
	EXPECT_EQ(after->record, before->record);
	EXPECT_EQ(after->name, "rotate");
	// The camera is where the last record had it
	ASSERT_TRUE(loaded.GetCamera().has_value());
	EXPECT_FLOAT_EQ(loaded.GetCamera()->origin.x, static_cast<float>(before->record - 1));
	// The mark that the script read before the save does not come again, and the next mark and the end come on time
	const auto withNoLoad = Finish(saved, 104);
	EXPECT_EQ(withNoLoad.size(), 2u);
	EXPECT_EQ(Finish(loaded, 104), withNoLoad);
}

TEST_F(SavedHandDemonstration, HoldsAtAMarkThatNoScriptReadAfterALoad)
{
	Locator::time::value().ResumeAtTurn(100, 0);
	HandDemoSystem saved;
	saved.Play("rotate", 28, true, true);
	Turn(saved, 101);
	Turn(saved, 102);
	HandDemoSystem loaded;
	LoadInto(loaded, StateOf(saved));
	Turn(loaded, 103);
	ASSERT_TRUE(loaded.GetStatus().has_value());
	EXPECT_TRUE(loaded.GetStatus()->holding);
	EXPECT_EQ(loaded.GetStatus()->record, 13u);
	EXPECT_TRUE(loaded.TakeTrigger());
	EXPECT_FALSE(loaded.TakeTrigger());
	Turn(loaded, 104);
	EXPECT_GT(loaded.GetStatus()->record, 13u);
}

TEST_F(SavedHandDemonstration, WithNoFileAfterALoadTheScriptDoesNotWait)
{
	HandDemoSystem saved;
	saved.Play("rotate", 28, true, true);
	const auto bytes = StateOf(saved);
	Locator::resources::emplace<resources::Resources>();
	HandDemoSystem loaded;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), bytes, identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_FALSE(loaded.IsPlaying(0));
	EXPECT_TRUE(loaded.TakeTrigger());
}

TEST_F(SavedHandDemonstration, AnOldSaveLetsItsScriptContinueUntilADemonstrationStarts)
{
	// An old save has the mark alone
	for (const bool mark : {false, true})
	{
		reflection::BinaryWriter out(Context());
		reflection::Save(out, mark);
		HandDemoSystem loaded;
		LoadInto(loaded, out.Bytes());
		EXPECT_FALSE(loaded.IsPlaying(0));
		EXPECT_FALSE(loaded.IsReplaying());
		// The script can wait for more than one mark
		EXPECT_TRUE(loaded.TakeTrigger());
		EXPECT_TRUE(loaded.TakeTrigger());
		// A demonstration that starts gives its own marks
		loaded.Play("rotate", 28, true, true);
		EXPECT_FALSE(loaded.TakeTrigger());
		loaded.Stop();
		EXPECT_FALSE(loaded.TakeTrigger());
	}
}

TEST(SavedSystemState, ASaveWithNoHandDemonstrationKeepsTheMarkAlone)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, false);
	EXPECT_EQ(StateOf(HandDemoSystem {}), out.Bytes());
}

TEST(SavedSystemState, TheScriptsSwitchForTheLeashesComesBack)
{
	LeashSystem saved;
	EXPECT_TRUE(saved.IsDrawn());
	saved.SetDrawn(false);
	LeashSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_FALSE(loaded.IsDrawn());
	saved.SetDrawn(true);
	LoadInto(loaded, StateOf(saved));
	EXPECT_TRUE(loaded.IsDrawn());
}

TEST(SavedSystemState, TheScriptsSwitchForTheCreatureInTheTempleComesBack)
{
	CreatureCaveSystem saved;
	EXPECT_TRUE(saved.IsCreatureShown());
	saved.SetCreatureShown(false);
	CreatureCaveSystem loaded;
	LoadInto(loaded, StateOf(saved));
	EXPECT_FALSE(loaded.IsCreatureShown());
	saved.SetCreatureShown(true);
	LoadInto(loaded, StateOf(saved));
	EXPECT_TRUE(loaded.IsCreatureShown());
}

// The script of the third land hides the creature. A new game or an earlier save in the same program shows it again.
TEST(SavedSystemState, ANewLandShowsTheCreatureInTheTempleAgain)
{
	CreatureCaveSystem cave;
	cave.SetCreatureShown(false);
	cave.Reset();
	EXPECT_TRUE(cave.IsCreatureShown());
}

// Only the player at this computer sees the creature room
TEST(SavedSystemState, TheSwitchForTheCreatureInTheTempleIsAPresentationValue)
{
	const CreatureCaveSystem cave;
	EXPECT_EQ(SyncedBytesAfter(cave, 0), 0u);
}

TEST(SavedSystemState, TheCameraZonesComeBack)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::string("land1.exc"));
	reflection::Save(out, false);
	reflection::Save(out, true);
	reflection::Save(out, true);
	reflection::Save(out, false);
	reflection::Save(out, 700.0f);
	reflection::Save(out, 200.0f);
	reflection::Save(out, std::vector<glm::vec3> {{1.0f, 0.0f, 2.0f}, {3.0f, 0.0f, 4.0f}, {5.0f, 0.0f, 1.0f}});
	reflection::Save(out, size_t {1});
	reflection::Save(out, glm::vec3 {10.0f, 2.0f, 20.0f});
	reflection::Save(out, 30.0f);
	reflection::Save(out, 40.0f);
	reflection::Save(out, camera_zones::Exclusion::Kind::Cylinder);
	CameraZoneSystem zones;
	LoadInto(zones, out.Bytes());
	EXPECT_EQ(zones.GetFileName(), "land1.exc");
	EXPECT_FALSE(zones.GetZones().exclusionsOn);
	EXPECT_TRUE(zones.GetZones().fenceOn);
	EXPECT_FLOAT_EQ(zones.GetZones().maxAltitude, 700.0f);
	ASSERT_EQ(zones.GetZones().fence.size(), 3u);
	ASSERT_EQ(zones.GetZones().exclusions.size(), 1u);
	EXPECT_EQ(zones.GetZones().exclusions.front().kind, camera_zones::Exclusion::Kind::Cylinder);
}

TEST(SavedSystemState, ANewLandHasNoCameraZones)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::string("land1.exc"));
	reflection::Save(out, false);
	reflection::Save(out, true);
	reflection::Save(out, true);
	reflection::Save(out, false);
	reflection::Save(out, 700.0f);
	reflection::Save(out, 200.0f);
	reflection::Save(out, std::vector<glm::vec3> {{1.0f, 0.0f, 2.0f}, {3.0f, 0.0f, 4.0f}, {5.0f, 0.0f, 1.0f}});
	reflection::Save(out, size_t {1});
	reflection::Save(out, glm::vec3 {10.0f, 2.0f, 20.0f});
	reflection::Save(out, 30.0f);
	reflection::Save(out, 40.0f);
	reflection::Save(out, camera_zones::Exclusion::Kind::Cylinder);
	CameraZoneSystem zones;
	LoadInto(zones, out.Bytes());
	ASSERT_TRUE(zones.GetZones().fenceOn);
	zones.Reset();
	const camera_zones::Zones fresh;
	EXPECT_TRUE(zones.GetFileName().empty());
	EXPECT_EQ(zones.GetZones().exclusionsOn, fresh.exclusionsOn);
	EXPECT_FALSE(zones.GetZones().fenceOn);
	EXPECT_FALSE(zones.GetZones().useMaxAltitude);
	EXPECT_FLOAT_EQ(zones.GetZones().maxAltitude, camera_zones::k_DefaultLimit);
	EXPECT_FLOAT_EQ(zones.GetZones().heightAboveLand, camera_zones::k_DefaultLimit);
	EXPECT_TRUE(zones.GetZones().fence.empty());
	EXPECT_TRUE(zones.GetZones().exclusions.empty());
}

TEST(SavedSystemState, TheGoBackViewTheFollowAndTheBookmarkSwitchComeBack)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::optional(glm::vec3 {100.0f, 5.0f, 200.0f}));
	reflection::Save(out, std::optional(glm::vec3 {0.0f, 60.0f, -40.0f}));
	reflection::Save(out, size_t {3});
	reflection::Save(out, std::optional(size_t {3}));
	reflection::Save(out, false);
	// The place that the town key keeps
	reflection::Save(out, std::optional(glm::vec3 {300.0f, 8.0f, 400.0f}));
	reflection::Save(out, std::optional(glm::vec3 {-24.0f, 28.0f, 47.0f}));
	// The bookmark of each number key: only the key 4 has one
	for (size_t slot = 0; slot < camera_bookmarks::k_KeySlots; ++slot)
	{
		reflection::Save(out, slot == 3);
		reflection::Save(out, glm::vec3 {static_cast<float>(slot), 1.0f, 2.0f});
		reflection::Save(out, entt::entity {entt::null});
		reflection::Save(out, glm::vec3 {0.0f, 50.0f, -80.0f});
	}
	CameraBookmarkSystem bookmarks;
	LoadInto(bookmarks, out.Bytes());
	EXPECT_EQ(bookmarks.GetFollowed(), std::optional(size_t {3}));
	EXPECT_FALSE(bookmarks.IsEnabled());
	EXPECT_TRUE(bookmarks.IsSet(3));
	EXPECT_FALSE(bookmarks.IsSet(0));
}

TEST(SavedSystemState, BookmarksSavedWithTheLandHaveNoSlotsInTheSystem)
{
	// A world that the land kept the bookmarks of has the slots among its entities, not in the state of the system
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::optional<glm::vec3>());
	reflection::Save(out, std::optional<glm::vec3>());
	reflection::Save(out, size_t {0});
	reflection::Save(out, std::optional<size_t>());
	reflection::Save(out, true);
	reflection::Save(out, std::optional<glm::vec3>());
	reflection::Save(out, std::optional<glm::vec3>());
	CameraBookmarkSystem bookmarks;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), out.Bytes(), identity);
	ASSERT_TRUE(bookmarks.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	for (size_t slot = 0; slot < camera_bookmarks::k_KeySlots; ++slot)
	{
		EXPECT_FALSE(bookmarks.IsSet(slot));
	}
}

TEST(SavedSystemState, BookmarksSavedBeforeTheTownKeyComeBack)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::optional<glm::vec3>());
	reflection::Save(out, std::optional<glm::vec3>());
	reflection::Save(out, size_t {2});
	reflection::Save(out, std::optional<size_t>());
	reflection::Save(out, true);
	CameraBookmarkSystem bookmarks;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(Context(), out.Bytes(), identity);
	ASSERT_TRUE(bookmarks.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_TRUE(bookmarks.IsEnabled());
}

TEST(SavedSystemState, BookmarksWithNoGoBackViewAndNoFollowComeBack)
{
	const CameraBookmarkSystem saved;
	CameraBookmarkSystem bookmarks;
	LoadInto(bookmarks, StateOf(saved));
	EXPECT_FALSE(bookmarks.GetFollowed().has_value());
	EXPECT_TRUE(bookmarks.IsEnabled());
}

// A new land clears the bookmarks, the current slot, the followed bookmark and the town of the Tab key. The throb of
// the markers runs on from the last land.
TEST(SavedSystemState, ANewLandClearsTheBookmarksButNotTheThrobOfTheMarkers)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::optional(glm::vec3 {100.0f, 5.0f, 200.0f}));
	reflection::Save(out, std::optional(glm::vec3 {0.0f, 60.0f, -40.0f}));
	reflection::Save(out, size_t {3});
	reflection::Save(out, std::optional(size_t {3}));
	reflection::Save(out, true);
	reflection::Save(out, std::optional(glm::vec3 {300.0f, 8.0f, 400.0f}));
	reflection::Save(out, std::optional(glm::vec3 {-24.0f, 28.0f, 47.0f}));
	for (size_t slot = 0; slot < camera_bookmarks::k_KeySlots; ++slot)
	{
		reflection::Save(out, slot == 3);
		reflection::Save(out, glm::vec3 {static_cast<float>(slot), 1.0f, 2.0f});
		reflection::Save(out, entt::entity {entt::null});
		reflection::Save(out, glm::vec3 {0.0f, 50.0f, -80.0f});
	}
	CameraBookmarkSystem bookmarks;
	// A frame that draws the land moves the throb on
	bookmarks.Update(std::chrono::milliseconds(300), true);
	const auto throb = bookmarks.GetMarkerHalfSize();
	ASSERT_NE(throb, camera_bookmarks::MarkerHalfSize(0));
	LoadInto(bookmarks, out.Bytes());

	bookmarks.ForgetLand();

	EXPECT_FALSE(bookmarks.GetFollowed().has_value());
	EXPECT_FALSE(bookmarks.IsSet(3));
	EXPECT_EQ(bookmarks.GetMarkerHalfSize(), throb);
	// All the rest is as a system that saw no land has it: the current slot is the first, no go-back view, no town key
	EXPECT_EQ(StateOf(bookmarks), StateOf(CameraBookmarkSystem {}));
}

/// The saved state of the bookmarks: the go-back view, the current slot, the follow, the switch, the town key and the
/// number keys. Only the key of the slot that has a bookmark has one.
namespace
{
std::vector<uint8_t> BookmarkState(float x, size_t slot, bool enabled)
{
	reflection::BinaryWriter out(Context());
	reflection::Save(out, std::optional(glm::vec3 {x, 5.0f, 200.0f}));
	reflection::Save(out, std::optional(glm::vec3 {0.0f, 60.0f, -40.0f}));
	reflection::Save(out, slot);
	reflection::Save(out, std::optional(slot));
	reflection::Save(out, enabled);
	reflection::Save(out, std::optional(glm::vec3 {x, 8.0f, 400.0f}));
	reflection::Save(out, std::optional(glm::vec3 {-24.0f, 28.0f, 47.0f}));
	for (size_t key = 0; key < camera_bookmarks::k_KeySlots; ++key)
	{
		reflection::Save(out, key == slot);
		reflection::Save(out, glm::vec3 {x, 1.0f, static_cast<float>(key)});
		reflection::Save(out, entt::entity {entt::null});
		reflection::Save(out, glm::vec3 {0.0f, 50.0f, -80.0f});
	}
	return std::move(out.Bytes());
}
} // namespace

// A world state from the game server puts back the bookmarks of the server. The bookmarks of the player at this
// computer come back after it, but the switch that the scripts write stays as the server has it.
TEST(SavedSystemState, AWorldStateKeepsThePlayerBookmarksAndTakesTheSwitchOfTheServer)
{
	CameraBookmarkSystem bookmarks;
	LoadInto(bookmarks, BookmarkState(100.0f, 3, true));
	const auto player = bookmarks.GetPlayerBookmarks();

	LoadInto(bookmarks, BookmarkState(900.0f, 5, false));
	ASSERT_TRUE(bookmarks.IsSet(5));
	bookmarks.KeepPlayerBookmarks(player);

	EXPECT_FALSE(bookmarks.IsEnabled());
	EXPECT_TRUE(bookmarks.IsSet(3));
	EXPECT_FALSE(bookmarks.IsSet(5));
	EXPECT_EQ(bookmarks.GetFollowed(), std::optional(size_t {3}));
	// All the rest is as the player had it, also the go-back view and the town key
	EXPECT_EQ(StateOf(bookmarks), BookmarkState(100.0f, 3, false));
}

// A world state that comes with the switch on gives the player back the keys, with the bookmarks of the player
TEST(SavedSystemState, AWorldStateWithTheSwitchOnKeepsThePlayerBookmarks)
{
	CameraBookmarkSystem bookmarks;
	LoadInto(bookmarks, BookmarkState(100.0f, 2, false));
	const auto player = bookmarks.GetPlayerBookmarks();

	LoadInto(bookmarks, BookmarkState(900.0f, 6, true));
	bookmarks.KeepPlayerBookmarks(player);

	EXPECT_TRUE(bookmarks.IsEnabled());
	EXPECT_EQ(StateOf(bookmarks), BookmarkState(100.0f, 2, true));
}

// The names of the tribes that spin in the world are of this computer only: all of the save of the miracle effects is a
// presentation value
TEST(SavedSystemState, TheSpinningNamesOfTheTribesAreAPresentationValue)
{
	MiracleFxSystem effects;
	effects.StartTribalPowerRing(Tribe::NORSE);
	effects.ReleaseTribalPowerRing(Tribe::CELTIC, {1.0f, 2.0f, 3.0f});
	EXPECT_EQ(SyncedBytesAfter(effects, 0), 0u);
}

// The path of a miracle that holds the camera of this computer is a presentation value. The script's path stays synced.
TEST(SavedSystemState, ThePathOfAMiracleIsAPresentationValue)
{
	CameraPathSystem paths;
	paths.Pause();
	reflection::BinaryWriter out(Context());
	paths.SaveState(out);
	ASSERT_EQ(out.PresentationRanges().size(), 1u);
	// The placed path is the last part of the save: only whether there is one, when there is none
	EXPECT_EQ(out.PresentationRanges().front().second, out.Size());
	EXPECT_EQ(out.PresentationRanges().front().first + 1, out.Size());
	EXPECT_GT(SyncedBytesAfter(paths, 0), 0u);
}

// The script's camera is the camera of this computer. The owners of the camera and of the game speed stay synced.
TEST(SavedSystemState, TheCameraOfTheScriptIsAPresentationValue)
{
	const ScriptControlSystem control;
	reflection::BinaryWriter out(Context());
	control.SaveState(out);
	ASSERT_EQ(out.PresentationRanges().size(), 1u);
	EXPECT_EQ(out.PresentationRanges().front().second, out.Size());
	EXPECT_GT(SyncedBytesAfter(control, 0), 0u);
	EXPECT_EQ(SyncedBytesAfter(control, out.PresentationRanges().front().first), 0u);
}

TEST(SavedSystemState, TheStartPlaceOfTheCameraComesBack)
{
	LandSystem saved;
	saved.SetStartCameraPlace({1234.5f, 678.25f}, {123450, 67825});
	LandSystem loaded;
	LoadInto(loaded, StateOf(saved));
	ASSERT_TRUE(loaded.GetStartCameraPlace().has_value());
	EXPECT_EQ(*loaded.GetStartCameraPlace(), glm::ivec2(123450, 67825));
}

TEST(SavedSystemState, ALandWithNoStartPlaceOfTheCameraHasNoneAfterALoad)
{
	const LandSystem saved;
	LandSystem loaded;
	loaded.SetStartCameraPlace({10.0f, 20.0f}, {1000, 2000});
	LoadInto(loaded, StateOf(saved));
	EXPECT_FALSE(loaded.GetStartCameraPlace().has_value());
}

// The name of the fly-by file is not in the save, as in the game: a load keeps the name that the land has
TEST(SavedSystemState, ALoadKeepsTheNameOfTheFlyByFile)
{
	const LandSystem saved;
	LandSystem loaded;
	loaded.SetFlyByFile("flyby.txt");
	LoadInto(loaded, StateOf(saved));
	EXPECT_EQ(loaded.GetFlyByFile(), "flyby.txt");
}

TEST(PlayerCameraBookmarks, ASlotIsOnAThingOnlyWhileItsBookmarkIsSet)
{
	const auto wolf = entt::entity {5};
	ecs::systems::PlayerCameraBookmarks bookmarks;
	bookmarks.slots.at(2) = {.number = 2, .set = true, .thing = wolf};
	bookmarks.slots.at(3) = {.number = 3, .set = false, .thing = wolf};
	bookmarks.slots.at(4) = {.number = 4, .set = true};
	EXPECT_TRUE(bookmarks.IsOn(2, wolf));
	EXPECT_FALSE(bookmarks.IsOn(3, wolf));
	// A bookmark on the land is on no thing
	EXPECT_FALSE(bookmarks.IsOn(4, wolf));
	EXPECT_FALSE(bookmarks.IsOn(4, entt::null));
}
