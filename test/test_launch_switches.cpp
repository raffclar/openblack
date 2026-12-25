/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <optional>
#include <string>
#include <string_view>

#include <LaunchSwitches.h>
#include <gtest/gtest.h>

using namespace openblack::launch_switches;

TEST(LaunchSwitches, ASwitchStartsWithADashOrASlashInAnyCase)
{
	const auto switches = Scan(R"(C:\Games\runblack.exe -newgame /NoLoadMusic -PreIntroVideoPlease)");
	EXPECT_TRUE(switches.newGame);
	EXPECT_TRUE(switches.noLoadMusic);
	// Other text can follow the name
	EXPECT_TRUE(switches.preIntroVideo);
	EXPECT_FALSE(switches.skirmish);
	EXPECT_FALSE(switches.convert);
	EXPECT_FALSE(switches.settingsFile.has_value());
}

TEST(LaunchSwitches, TheCharacterAfterADashNeverStartsASwitch)
{
	EXPECT_FALSE(Scan("game --NEWGAME").newGame);
	EXPECT_FALSE(Scan("game -/NEWGAME").newGame);
	EXPECT_TRUE(Scan("game -x-NEWGAME").newGame);
	// The name must be all there
	EXPECT_FALSE(Scan("game -NEWGAM").newGame);
	EXPECT_FALSE(Scan("game -").newGame);
}

TEST(LaunchSwitches, TheScanIncludesTheProgramPath)
{
	// A "/" or a "-" in the path of the program also starts a switch
	EXPECT_TRUE(Scan("E:/openblack/builds/skirmish-2/bin/openblack.exe").skirmish);
	EXPECT_TRUE(Scan(R"("C:\Program Files\Black-Skirmish\runblack.exe" -NEWGAME)").skirmish);
	EXPECT_TRUE(Scan(R"("C:\My Games\b&w\-newgame\runblack.exe")").newGame);
	// A "\" does not start a switch
	EXPECT_FALSE(Scan(R"("C:\Games\Skirmish\runblack.exe")").skirmish);
	EXPECT_FALSE(Scan(R"("E:\openblack\builds\skirmish-2\openblack.exe" -NEWGAME)").skirmish);
	// A real switch after a path with spaces and quotes still counts
	EXPECT_TRUE(Scan(R"("C:\Program Files\Lionhead\runblack.exe" -SKIRMISH)").skirmish);
	EXPECT_TRUE(Scan(R"("C:\Program Files\Lionhead\runblack.exe" "/skirmish")").skirmish);
}

TEST(LaunchSwitches, OnlyTheFirstOfNewGameAndMultiplayerCounts)
{
	const auto first = Scan("game -NEWGAME -MULTIPLAYER");
	EXPECT_TRUE(first.newGame);
	EXPECT_FALSE(first.multiplayer);
	const auto second = Scan("game -MULTIPLAYER -NEWGAME");
	EXPECT_FALSE(second.newGame);
	EXPECT_TRUE(second.multiplayer);
}

TEST(LaunchSwitches, NewGameComesBeforeSkirmishAndSkirmishBeforeMultiplayer)
{
	EXPECT_EQ(FirstGameOf(Scan("game")), FirstGame::Plain);
	EXPECT_EQ(FirstGameOf(Scan("game -SKIRMISH -NEWGAME")), FirstGame::NewGame);
	EXPECT_EQ(FirstGameOf(Scan("game -MULTIPLAYER -SKIRMISH")), FirstGame::Skirmish);
	EXPECT_EQ(FirstGameOf(Scan("game -MULTIPLAYER")), FirstGame::Multiplayer);
}

TEST(LaunchSwitches, TheSettingsSwitchTakesTheTextUpToTheNextSpace)
{
	EXPECT_EQ(Scan("game -SETTINGS:mods\\my.txt -NEWGAME").settingsFile, std::optional<std::string>("mods\\my.txt"));
	// A later switch replaces the file, and an empty name gives no file
	EXPECT_EQ(Scan("game -settings:a.txt /SETTINGS:b.txt").settingsFile, std::optional<std::string>("b.txt"));
	EXPECT_FALSE(Scan("game -SETTINGS:a.txt -SETTINGS: -NEWGAME").settingsFile.has_value());
	// The text of the name can hold another switch
	EXPECT_TRUE(Scan("game -SETTINGS:a-CONVERT").convert);
}

TEST(LaunchSwitches, TheSwitchesThatNothingUsesAreRead)
{
	const auto switches = Scan("game -LAND -EDITOR -FORCEINETCONN -NOINETCONN -VERSION -CONVERT");
	EXPECT_TRUE(switches.land);
	EXPECT_TRUE(switches.editor);
	EXPECT_TRUE(switches.forceInternetCheck);
	EXPECT_TRUE(switches.noInternetCheck);
	EXPECT_TRUE(switches.version);
	EXPECT_TRUE(switches.convert);
}

TEST(LaunchSwitches, TheJoypadSwitchOfCreatureIsleIsRead)
{
	EXPECT_TRUE(Scan("game -JOYPAD").joypad);
	EXPECT_TRUE(Scan("game /joypad").joypad);
	EXPECT_FALSE(Scan("game -NEWGAME").joypad);
	// The switch is taken out of the command line, so the options of openblack do not see it
	EXPECT_TRUE(IsSwitchArgument("-JOYPAD"));
}

TEST(LaunchSwitches, OpenblacksOwnOptionsAreNotSwitches)
{
	EXPECT_TRUE(IsSwitchArgument("-NEWGAME"));
	EXPECT_TRUE(IsSwitchArgument("/settings:x.txt"));
	EXPECT_FALSE(IsSwitchArgument("--new-game"));
	EXPECT_FALSE(IsSwitchArgument("-n"));
	EXPECT_FALSE(IsSwitchArgument("--game-path"));
	EXPECT_FALSE(IsSwitchArgument("NEWGAME"));
	EXPECT_FALSE(IsSwitchArgument(""));
}

TEST(LaunchSwitches, TheLastQuestFolderLineOfTheSettingsFileCounts)
{
	EXPECT_EQ(QuestFolderOf("QUESTDIR .\\Scripts\\MyQuests\\\r\n"), std::optional<std::string>(".\\Scripts\\MyQuests\\"));
	EXPECT_EQ(QuestFolderOf("QUESTDIR a\\\nQUESTDIR,b\\\n"), std::optional<std::string>("b\\"));
	// Words are divided by spaces, commas and tabs, and the leading ones are passed over
	EXPECT_EQ(QuestFolderOf("  \tQUESTDIR\tc\\ d\n"), std::optional<std::string>("c\\"));
	// A carriage return that is not before a line end stays in the word
	EXPECT_EQ(QuestFolderOf("QUESTDIR e\\\r"), std::optional<std::string>("e\\\r"));
	// The word is compared in capitals only, and a line with no folder changes nothing
	EXPECT_FALSE(QuestFolderOf("questdir f\\\n").has_value());
	EXPECT_EQ(QuestFolderOf("QUESTDIR g\\\nQUESTDIR\n"), std::optional<std::string>("g\\"));
	EXPECT_FALSE(QuestFolderOf("").has_value());
}

TEST(LaunchSwitches, ASlashFirstOrSecondInTheFirstWordMakesAComment)
{
	EXPECT_FALSE(QuestFolderOf("// QUESTDIR a\\\n").has_value());
	EXPECT_FALSE(QuestFolderOf("/QUESTDIR a\\\n").has_value());
	// The second character of the first word counts too
	EXPECT_FALSE(QuestFolderOf("Q/ QUESTDIR a\\\n").has_value());
	EXPECT_EQ(QuestFolderOf("QUESTDIR /a/\n"), std::optional<std::string>("/a/"));
}

TEST(LaunchSwitches, ACtrlZEndsTheSettingsFile)
{
	EXPECT_FALSE(QuestFolderOf("\x1aQUESTDIR a\\\n").has_value());
	EXPECT_EQ(QuestFolderOf("QUESTDIR a\\\n\x1aQUESTDIR b\\\n"), std::optional<std::string>("a\\"));
}

TEST(LaunchSwitches, TheChallengeFileNameFollowsTheFolderText)
{
	EXPECT_EQ(ChallengePath(k_DefaultQuestFolder), "Scripts/Quests/Challenge.chl");
	EXPECT_EQ(ChallengePath(".\\Scripts\\MyQuests\\"), "Scripts/MyQuests/Challenge.chl");
	// With no "\" at its end, the folder's last name becomes part of the file name
	EXPECT_EQ(ChallengePath("Mods\\Quests"), "Mods/QuestsChallenge.chl");
	EXPECT_EQ(ChallengePath("C:\\Mods\\"), "C:/Mods/Challenge.chl");
}

namespace
{
/// The text of the settings file Scripts/creatureisles.cfg of the Creature Isle disc, with its line ends
constexpr std::string_view k_IsleSettings =
    "//--------\r\n// The creature Isles Config File\r\n// For use with black.exe -SETTINGS:.\\scripts\\creatureisles.cfg\r\n"
    "//--------\r\nQUESTDIR .\\scripts\\creatureisles\\\r\nMAPFILE .\\Scripts\\creatureisles\\IsleMap.txt\r\n\r\n\r\n"
    "//--------\r\n// End\r\n//--------\r\n\r\n";
/// The text of the settings file Scripts/OriginalGame.cfg of the Creature Isle disc
constexpr std::string_view k_OriginalGameSettings =
    "//--------\r\n// The Original Game Config File\r\n// For use with black.exe -SETTINGS:.\\scripts\\originalgame.cfg\r\n"
    "//--------\r\nQUESTDIR .\\scripts\\quests\\\r\nMAPFILE .\\Scripts\\Map.txt\r\n\r\n//--------\r\n// "
    "End\r\n//--------\r\n\r\n";
} // namespace

TEST(LaunchSwitches, OnlyTheReaderOfCreatureIsleKnowsTheMapFile)
{
	EXPECT_EQ(SettingsOf(k_IsleSettings, true), (SettingsFile {.questFolder = ".\\scripts\\creatureisles\\",
	                                                           .mapFile = ".\\Scripts\\creatureisles\\IsleMap.txt"}));
	EXPECT_EQ(SettingsOf(k_OriginalGameSettings, true),
	          (SettingsFile {.questFolder = ".\\scripts\\quests\\", .mapFile = ".\\Scripts\\Map.txt"}));
	// The base game reads only the folder of the same file
	EXPECT_EQ(SettingsOf(k_OriginalGameSettings, false), (SettingsFile {.questFolder = ".\\scripts\\quests\\"}));
	EXPECT_EQ(QuestFolderOf(k_OriginalGameSettings), std::optional<std::string>(".\\scripts\\quests\\"));
}

TEST(LaunchSwitches, TheMapFileLineHasTheRulesOfTheFolderLine)
{
	EXPECT_EQ(SettingsOf("MAPFILE a.txt\nMAPFILE,b.txt\n", true).mapFile, std::optional<std::string>("b.txt"));
	EXPECT_FALSE(SettingsOf("mapfile a.txt\n", true).mapFile.has_value());
	EXPECT_FALSE(SettingsOf("// MAPFILE a.txt\n", true).mapFile.has_value());
	EXPECT_EQ(SettingsOf("MAPFILE a.txt\nMAPFILE\n", true).mapFile, std::optional<std::string>("a.txt"));
	EXPECT_EQ(SettingsOf("MAPFILE a.txt\n", true), (SettingsFile {.mapFile = "a.txt"}));
	// The original Creature Isle stops at a QUESTDIR line with no folder. openblack ignores the line.
	EXPECT_EQ(SettingsOf("QUESTDIR g\\\nQUESTDIR\nMAPFILE m.txt\n", true),
	          (SettingsFile {.questFolder = "g\\", .mapFile = "m.txt"}));
}

TEST(LaunchSwitches, AfterTheFolderTheReaderOfCreatureIsleComparesTheFolderWithTheMapFileWord)
{
	EXPECT_EQ(SettingsOf("QUESTDIR MAPFILE m.txt\n", true), (SettingsFile {.questFolder = "MAPFILE", .mapFile = "m.txt"}));
	EXPECT_EQ(SettingsOf("QUESTDIR MAPFILE m.txt\n", false), (SettingsFile {.questFolder = "MAPFILE"}));
	// A third word after a usual folder is not read
	EXPECT_EQ(SettingsOf("QUESTDIR q\\ m.txt\n", true), (SettingsFile {.questFolder = "q\\"}));
}

TEST(LaunchSwitches, APathOfTheSettingsFileIsRelativeToTheGameFolder)
{
	EXPECT_EQ(GamePath(".\\Scripts\\creatureisles\\IsleMap.txt"), "Scripts/creatureisles/IsleMap.txt");
	EXPECT_EQ(GamePath("./Scripts/Map.txt"), "Scripts/Map.txt");
	EXPECT_EQ(GamePath("C:\\Mods\\Map.txt"), "C:/Mods/Map.txt");
}
