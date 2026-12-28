/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <PhysiqueFile.h>
#include <gtest/gtest.h>

#include "Common/PlayerProfiles.h"
#include "Gui/TextDatabase.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/PlayerProfileSystem.h"
#include "TestTempFolder.h"

using namespace openblack;
using namespace openblack::player_profiles;

namespace
{
/// A folder of its own under the system's temporary folder, gone with the test
class ProfilesFolder
{
public:
	explicit ProfilesFolder(std::string_view name)
	    : _path(openblack::test::UniqueTempPath(name))
	{
		std::error_code error;
		std::filesystem::remove_all(_path, error);
		std::filesystem::create_directories(_path, error);
	}
	~ProfilesFolder()
	{
		std::error_code error;
		std::filesystem::remove_all(_path, error);
	}
	ProfilesFolder(const ProfilesFolder&) = delete;
	ProfilesFolder& operator=(const ProfilesFolder&) = delete;
	ProfilesFolder(ProfilesFolder&&) = delete;
	ProfilesFolder& operator=(ProfilesFolder&&) = delete;

	[[nodiscard]] const std::filesystem::path& Path() const { return _path; }

private:
	std::filesystem::path _path;
};

/// A computer whose account is Matt and whose clock reads 0
ecs::systems::PlayerProfileSystem::Machine FakeMachine()
{
	return {.accountName = []() { return std::u16string(u"Matt"); }, .ticks = []() { return 0u; }};
}

Store StoreIn(const std::filesystem::path& folder)
{
	return {
	    .folder = folder, .creatureMinds = folder / "Scripts" / "CreatureMind", .developer = false, .takesFrom = std::nullopt};
}
} // namespace

TEST(PlayerProfiles, ACreatureFileIsNamedAfterTheScrambledTime)
{
	// Each byte has the next of the C runtime's numbers from seed 0x913 added: 7624, 7051, 2652 and 32074, their low
	// bytes 0xc8, 0x8b, 0x5c and 0x4a
	EXPECT_EQ(ScrambleTicks(0), 0x4a5c8bc8u);
	EXPECT_EQ(ScrambleTicks(0x12345678), 0x5c90e140u);
	EXPECT_EQ(CreatureFileName(0), "C4a5c8bc8.erc");
	// Lower-case hexadecimal without leading zeros, as the installed game's own file C4a4f6e63.erc
	EXPECT_EQ(CreatureFileName(0xb6000000), "C5c8bc8.erc");
}

TEST(PlayerProfiles, ANewNameMustNotBeKeptAlreadyNorBeEmptyNorTooLong)
{
	Profiles profiles;
	Add(profiles, u"Matt", u"", "C1.erc", 0);
	EXPECT_EQ(CheckNewName(profiles, u"Ann"), NameCheck::Accepted);
	// Plain letters match whatever their case; anything else must be the same
	EXPECT_EQ(CheckNewName(profiles, u"mATT"), NameCheck::AlreadyExists);
	EXPECT_EQ(CheckNewName(profiles, u"Matt "), NameCheck::Accepted);
	EXPECT_FALSE(SameName(u"Émile", u"émile"));
	EXPECT_EQ(CheckNewName(profiles, u""), NameCheck::Invalid);
	EXPECT_EQ(CheckNewName(profiles, std::u16string(k_LongestName, u'a')), NameCheck::Accepted);
	EXPECT_EQ(CheckNewName(profiles, std::u16string(k_LongestName + 1, u'a')), NameCheck::Invalid);
	// Spaces alone make a name
	EXPECT_EQ(CheckNewName(profiles, u"  "), NameCheck::Accepted);
}

TEST(PlayerProfiles, TheFirstProfileMadeIsTheOnePlayed)
{
	Profiles profiles;
	EXPECT_EQ(Current(profiles), nullptr);
	const auto& made = Add(profiles, u"Matt", u"", "C1.erc", 3);
	EXPECT_EQ(made.creatureName, "Matt");
	EXPECT_EQ(made.symbol, 3);
	ASSERT_NE(Current(profiles), nullptr);
	EXPECT_EQ(Current(profiles)->creatureFile, "C1.erc");
	// Another is kept, but not played; a name already kept keeps its own file
	Add(profiles, u"Ann", u"", "C2.erc", 0);
	EXPECT_EQ(Add(profiles, u"matt", u"", "C3.erc", 0).creatureFile, "C1.erc");
	EXPECT_EQ(profiles.profiles.size(), 2u);
	EXPECT_EQ(profiles.current, "Matt");
}

TEST(PlayerProfiles, AProfileMadeWithoutANameTakesTheAccountsName)
{
	Profiles profiles;
	EXPECT_EQ(Add(profiles, u"", u"Matt", "C1.erc", 0).name, "Matt");
	EXPECT_EQ(Add(profiles, u"", u"", "C2.erc", 0).name, k_UnnamedPlayer);
}

TEST(PlayerProfiles, ANameLongerThanTheLongestANewProfileMayTakeIsCut)
{
	const std::u16string longest(k_LongestName, u'a');
	EXPECT_EQ(FitName(longest), longest);
	EXPECT_EQ(FitName(longest + u"b"), longest);
	// The cut does not keep the first half of a character pair
	EXPECT_EQ(FitName(std::u16string(k_LongestName - 1, u'a') + u"😀"), std::u16string(k_LongestName - 1, u'a'));

	// The account's name can be longer than a typed name
	Profiles profiles;
	EXPECT_EQ(Add(profiles, u"", std::u16string(300, u'm'), "C1.erc", 0).name, std::string(k_LongestName, 'm'));
	EXPECT_EQ(profiles.current, std::string(k_LongestName, 'm'));
}

TEST(PlayerProfiles, ANameTooLongInTheProfilesFileIsCutWhereverItIsUsed)
{
	Profiles written;
	Add(written, u"Matt", u"", "C1.erc", 0);
	auto text = Write(written);
	// Someone changed the file: the name has 300 characters, in each line that uses it
	const std::string longName(300, 'z');
	for (size_t at = text.find("Matt"); at != std::string::npos; at = text.find("Matt", at + longName.size()))
	{
		text.replace(at, 4, longName);
	}
	const auto read = Read(text);
	ASSERT_EQ(read.profiles.size(), 1u);
	EXPECT_EQ(read.profiles[0].name, std::string(k_LongestName, 'z'));
	EXPECT_EQ(read.current, read.profiles[0].name);
	ASSERT_NE(Current(read), nullptr);
	EXPECT_EQ(Current(read)->creatureFile, "C1.erc");
	// A name with 64 characters of two bytes each stays as the file has it
	Profiles wide;
	const std::u16string accents(k_LongestName, u'é');
	Add(wide, accents, u"", "C2.erc", 0);
	EXPECT_EQ(Read(Write(wide)).profiles[0].name, gui::ToUtf8(accents));
}

TEST(PlayerProfiles, ProfilesAreReadBackAsWritten)
{
	Profiles profiles;
	Add(profiles, u"Matt Smith", u"", "C4a4f6e63.erc", 5);
	Add(profiles, u"Émile", u"", "C2.erc", 15);
	EXPECT_EQ(Read(Write(profiles)), profiles);
	// Lines it doesn't understand are passed over, and Windows line ends are read too
	const auto read = Read("current\tAnn\r\nnonsense\nprofile\tAnn\tC2.erc\t7\tRex\r\nprofile\tBob\n");
	ASSERT_EQ(read.profiles.size(), 1u);
	EXPECT_EQ(read.profiles.front().creatureFile, "C2.erc");
	EXPECT_EQ(read.profiles.front().symbol, 7);
	EXPECT_EQ(read.profiles.front().creatureName, "Rex");
	EXPECT_EQ(read.current, "Ann");
}

TEST(PlayerProfiles, TheAlignmentKeptIsReadBackAsWrittenAndIsNeitherGoodNorEvilUntilKept)
{
	Profiles profiles;
	Add(profiles, u"Ann", u"", "C2.erc", 1);
	EXPECT_EQ(profiles.profiles.front().alignment, 0.0);
	profiles.profiles.front().alignment = static_cast<double>(-0.123456789f);
	const auto read = Read(Write(profiles));
	ASSERT_EQ(read.profiles.size(), 1u);
	EXPECT_EQ(read.profiles.front().alignment, profiles.profiles.front().alignment);
	// A value that can't be read leaves the profile neither good nor evil
	const auto bad = Read("profile\tAnn\tC2.erc\t7\tRex\nalignment\tAnn\tgood\n");
	ASSERT_EQ(bad.profiles.size(), 1u);
	EXPECT_EQ(bad.profiles.front().alignment, 0.0);
}

TEST(PlayerProfiles, TheListIsInTheOrderOfTheNamesWhateverTheirCase)
{
	Profiles profiles;
	Add(profiles, u"matt", u"", "C1.erc", 0);
	Add(profiles, u"Ann", u"", "C2.erc", 0);
	Add(profiles, u"bob", u"", "C3.erc", 0);
	Add(profiles, u"Ab", u"", "C4.erc", 0);
	ASSERT_EQ(profiles.profiles.size(), 4u);
	EXPECT_EQ(profiles.profiles[0].name, "Ab");
	EXPECT_EQ(profiles.profiles[1].name, "Ann");
	EXPECT_EQ(profiles.profiles[2].name, "bob");
	EXPECT_EQ(profiles.profiles[3].name, "matt");
	EXPECT_EQ(IndexOf(profiles, u"BOB"), 2u);
	EXPECT_FALSE(IndexOf(profiles, u"Zed").has_value());
	// Read back in the list's order, whatever the file's
	const auto read = Read("profile\tzed\tC1.erc\t0\tz\nprofile\tAl\tC2.erc\t0\ta\n");
	ASSERT_EQ(read.profiles.size(), 2u);
	EXPECT_EQ(read.profiles[0].name, "Al");
}

TEST(PlayerProfiles, PickingAndForgettingProfiles)
{
	Profiles profiles;
	Add(profiles, u"Matt", u"", "C1.erc", 0);
	Add(profiles, u"Ann", u"", "C2.erc", 0);
	EXPECT_EQ(profiles.current, "Matt");
	EXPECT_TRUE(Select(profiles, u"ann"));
	EXPECT_EQ(profiles.current, "Ann");
	EXPECT_FALSE(Select(profiles, u"Zed"));
	EXPECT_EQ(profiles.current, "Ann");
	// Forgetting another leaves the one played; forgetting the one played leaves none
	EXPECT_TRUE(Remove(profiles, u"Matt"));
	EXPECT_EQ(profiles.current, "Ann");
	EXPECT_FALSE(Remove(profiles, u"Matt"));
	EXPECT_TRUE(Remove(profiles, u"ANN"));
	EXPECT_TRUE(profiles.current.empty());
	EXPECT_TRUE(profiles.profiles.empty());
}

TEST(PlayerProfiles, TheCreaturesNameIsThePlayersUntilOneIsGivenAndTheSymbolOneOfSixteen)
{
	Profile profile {.name = "Matt", .creatureFile = "C1.erc", .creatureName = "Matt", .symbol = 0, .settings = {}};
	Edit(profile, u"Rex", 15);
	EXPECT_EQ(profile.creatureName, "Rex");
	EXPECT_EQ(profile.symbol, 15);
	Edit(profile, u"", 16);
	EXPECT_EQ(profile.creatureName, "Matt");
	EXPECT_EQ(profile.symbol, 0);
	Edit(profile, u"Rex", -1);
	EXPECT_EQ(profile.symbol, 0);
}

TEST(PlayerProfiles, SettingsAreTheGamesOwnUntilKeptAndAreReadBackAsWritten)
{
	// The game's own: intelligent tooltips, the important texts, help level 3, creature help, middle reading speed, the
	// newest text at the top, the right hand, no push scrolling, saving automatically, sending crash reports
	constexpr Settings k_Default;
	EXPECT_EQ(k_Default.toolTips, 2);
	EXPECT_EQ(k_Default.storyText, 1);
	EXPECT_EQ(k_Default.helpLevel, 3);
	EXPECT_TRUE(k_Default.creatureHelp);
	EXPECT_FLOAT_EQ(k_Default.readSpeed, 0.5f);
	EXPECT_FALSE(k_Default.textFromBottom);
	EXPECT_FALSE(k_Default.leftHanded);
	EXPECT_FALSE(k_Default.pushScrolling);
	EXPECT_TRUE(k_Default.autoSave);
	EXPECT_TRUE(k_Default.crashReports);

	Profiles profiles;
	Add(profiles, u"Matt", u"", "C1.erc", 0);
	Add(profiles, u"Ann", u"", "C2.erc", 0);
	auto& matt = profiles.profiles.at(*IndexOf(profiles, u"Matt"));
	matt.settings = {.toolTips = 0,
	                 .storyText = 2,
	                 .helpLevel = 4,
	                 .creatureHelp = false,
	                 .readSpeed = 0.25f,
	                 .textFromBottom = true,
	                 .leftHanded = true,
	                 .pushScrolling = true,
	                 .autoSave = false,
	                 .crashReports = true};
	EXPECT_EQ(Read(Write(profiles)), profiles);
	// A file kept before the settings were has the game's own; a value not understood is passed over
	const auto read = Read("profile\tAnn\tC2.erc\t7\tRex\nsetting\tAnn\thelp_level\tlots\nsetting\tAnn\ttooltips\t3\n");
	ASSERT_EQ(read.profiles.size(), 1u);
	EXPECT_EQ(read.profiles.front().settings.helpLevel, 3);
	EXPECT_EQ(read.profiles.front().settings.toolTips, 3);
	// A profile with no crash_reports field reads as the default, set. A stored 0 stays 0.
	EXPECT_TRUE(read.profiles.front().settings.crashReports);
	const auto cleared = Read("profile\tAnn\tC2.erc\t7\tRex\nsetting\tAnn\tcrash_reports\t0\n");
	ASSERT_EQ(cleared.profiles.size(), 1u);
	EXPECT_FALSE(cleared.profiles.front().settings.crashReports);
}

TEST(PlayerProfiles, ToolsAndDevelopersKeepTheirProfileApartFromThePlayers)
{
	const std::filesystem::path user = "user";
	// The player's are kept in the game's own folder
	const auto player = StoreFor({.profileFolder = std::nullopt, .userFolder = user, .automated = false});
	EXPECT_FALSE(player.developer);
	EXPECT_EQ(player.folder, user);
	EXPECT_EQ(player.creatureMinds, user / "Scripts" / "CreatureMind");
	// A developer's run has its own
	const auto developer = StoreFor({.profileFolder = std::nullopt, .userFolder = user, .automated = true});
	EXPECT_TRUE(developer.developer);
	EXPECT_EQ(developer.creatureMinds, user / "developer" / "Scripts" / "CreatureMind");
	// A folder given is kept as a player's, whatever started the game
	const auto given = StoreFor({.profileFolder = std::filesystem::path("clean"), .userFolder = user, .automated = true});
	EXPECT_FALSE(given.developer);
	EXPECT_EQ(given.folder, std::filesystem::path("clean"));
}

TEST(PlayerProfiles, EachGameKeepsItsProfilesApart)
{
	const std::filesystem::path user = "user";
	const std::filesystem::path isle = "CreatureIsle";
	// The base game keeps the folders that it had
	const auto base = StoreFor({.profileFolder = std::nullopt, .userFolder = user, .automated = false});
	EXPECT_EQ(base.folder, user);
	// Creature Isle keeps its own sub-folder in each folder
	const auto player = StoreFor({.profileFolder = std::nullopt, .userFolder = user, .automated = false, .gameFolder = isle});
	EXPECT_EQ(player.folder, user / isle);
	EXPECT_EQ(player.creatureMinds, user / isle / "Scripts" / "CreatureMind");
	const auto developer = StoreFor({.profileFolder = std::nullopt, .userFolder = user, .automated = true, .gameFolder = isle});
	EXPECT_EQ(developer.folder, user / "developer" / isle);
	const auto given =
	    StoreFor({.profileFolder = std::filesystem::path("clean"), .userFolder = user, .automated = false, .gameFolder = isle});
	EXPECT_EQ(given.folder, std::filesystem::path("clean") / isle);
	// Creature Isle takes the profiles and the creatures from the folders of the base game, and the base game from none
	EXPECT_FALSE(base.takesFrom.has_value());
	ASSERT_TRUE(player.takesFrom.has_value());
	EXPECT_EQ(player.takesFrom->folder, user);
	EXPECT_EQ(player.takesFrom->creatureMinds, user / "Scripts" / "CreatureMind");
	ASSERT_TRUE(developer.takesFrom.has_value());
	EXPECT_EQ(developer.takesFrom->folder, user / "developer");
	const auto nowhere =
	    StoreFor({.profileFolder = std::nullopt, .userFolder = std::nullopt, .automated = false, .gameFolder = isle});
	EXPECT_FALSE(nowhere.takesFrom.has_value());
}

TEST(PlayerProfiles, CreatureIsleListsTheProfilesOfTheBaseGameWithItsOwn)
{
	Profiles isle;
	Add(isle, u"Ann", u"", "C1.erc", 2);
	Profiles base;
	Add(base, u"Matt", u"", "C2.erc", 0);
	Add(base, u"ann", u"", "C3.erc", 5);
	EXPECT_TRUE(Select(base, u"Matt"));

	// A name of the two games keeps the profile of Creature Isle, and the profile that Creature Isle played stays current
	const auto joined = Join(isle, base);
	ASSERT_EQ(joined.profiles.profiles.size(), 2u);
	EXPECT_EQ(joined.profiles.profiles[0].creatureFile, "C1.erc");
	EXPECT_EQ(joined.profiles.profiles[1].name, "Matt");
	EXPECT_EQ(joined.profiles.current, "Ann");
	EXPECT_EQ(joined.notPlayed, std::vector<std::string> {"Matt"});
	// Creature Isle keeps in its file only the profiles that it played
	EXPECT_EQ(OwnProfiles(joined.profiles, joined.notPlayed).profiles.size(), 1u);
	auto played = joined.profiles;
	EXPECT_TRUE(Select(played, u"matt"));
	EXPECT_EQ(OwnProfiles(played, joined.notPlayed).profiles.size(), 2u);

	// At the first start, the current profile of the base game is played, with its creature file
	const auto first = Join({}, base);
	EXPECT_EQ(first.profiles.current, "Matt");
	ASSERT_NE(Current(first.profiles), nullptr);
	EXPECT_EQ(Current(first.profiles)->creatureFile, "C2.erc");
	EXPECT_EQ(first.notPlayed, std::vector<std::string> {"ann"});
	// With no profile in either game there is none
	EXPECT_TRUE(Join({}, {}).profiles.current.empty());
}

TEST(PlayerProfiles, CreatureIsleListsTheProfilesOfTheBaseGameFirst)
{
	Profiles isle;
	Add(isle, u"Adam", u"", "C1.erc", 2);
	Add(isle, u"zoe", u"", "C2.erc", 2);
	Profiles base;
	Add(base, u"Matt", u"", "C3.erc", 0);
	Add(base, u"Zoe", u"", "C4.erc", 0);
	Add(base, u"bob", u"", "C5.erc", 0);
	// The profiles of the base game come first, by name, then the profiles of Creature Isle only
	auto joined = Join(isle, base);
	ASSERT_EQ(joined.profiles.profiles.size(), 4u);
	EXPECT_EQ(joined.profiles.profiles[0].name, "bob");
	EXPECT_EQ(joined.profiles.profiles[1].name, "Matt");
	EXPECT_EQ(joined.profiles.profiles[2].creatureFile, "C2.erc");
	EXPECT_EQ(joined.profiles.profiles[3].name, "Adam");
	// A new profile of Creature Isle goes with the profiles of Creature Isle only
	Add(joined.profiles, u"Carl", u"", "C6.erc", 1);
	ListOtherFirst(joined.profiles, joined.otherNames);
	ASSERT_EQ(joined.profiles.profiles.size(), 5u);
	EXPECT_EQ(joined.profiles.profiles[2].creatureFile, "C2.erc");
	EXPECT_EQ(joined.profiles.profiles[3].name, "Adam");
	EXPECT_EQ(joined.profiles.profiles[4].name, "Carl");
}

TEST(PlayerProfileSystem, AFirstStartHasNoProfileUntilOneIsMade)
{
	const ProfilesFolder folder("player_profiles_made");
	const auto store = StoreIn(folder.Path());
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	EXPECT_EQ(system.GetProfileCount(), 0u);
	EXPECT_FALSE(system.CreatureFile().has_value());
	EXPECT_FALSE(system.CurrentProfileHasCreature());
	// Nothing is written until a profile is made
	EXPECT_FALSE(std::filesystem::exists(folder.Path() / ecs::systems::PlayerProfileSystem::k_ProfilesFile));

	system.CreateProfile(u"Ann", 4);
	EXPECT_EQ(system.GetProfileCount(), 1u);
	EXPECT_EQ(system.CreatureFile(), "C4a5c8bc8.erc");
	ASSERT_TRUE(system.GetCurrentProfile().has_value());
	EXPECT_EQ(system.GetCurrentProfile()->symbol, 4);
	EXPECT_EQ(system.CheckNewName(u"ann"), NameCheck::AlreadyExists);

	// A later game reads the profile back, and knows its creature once its file is there
	const ecs::systems::PlayerProfileSystem later(store, FakeMachine());
	EXPECT_EQ(later.GetProfileCount(), 1u);
	EXPECT_EQ(later.CreatureFile(), "C4a5c8bc8.erc");
	EXPECT_FALSE(later.CurrentProfileHasCreature());
	std::filesystem::create_directories(*store.creatureMinds);
	std::ofstream(*store.creatureMinds / "C4a5c8bc8.erc") << "mind";
	EXPECT_TRUE(later.CurrentProfileHasCreature());
}

TEST(PlayerProfileSystem, PickingDeletingAndEditingProfilesIsKept)
{
	const ProfilesFolder folder("player_profiles_kept");
	const auto store = StoreIn(folder.Path());
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	system.CreateProfile(u"Matt", 0);
	system.CreateProfile(u"Ann", 0);
	// The profile made is the one played
	EXPECT_EQ(system.GetProfiles().current, "Ann");
	EXPECT_TRUE(system.SelectProfile(u"matt"));
	system.EditCurrentProfile(u"Rex", 9);
	auto settings = system.GetCurrentProfile()->settings;
	settings.helpLevel = 0;
	system.SetCurrentSettings(settings);
	system.SetCurrentAlignment(0.75);
	EXPECT_TRUE(system.DeleteProfile(u"Ann"));
	EXPECT_FALSE(system.DeleteProfile(u"Ann"));

	const ecs::systems::PlayerProfileSystem later(store, FakeMachine());
	ASSERT_EQ(later.GetProfileCount(), 1u);
	const auto profile = later.GetCurrentProfile();
	ASSERT_TRUE(profile.has_value());
	EXPECT_EQ(profile->name, "Matt");
	EXPECT_EQ(profile->creatureName, "Rex");
	EXPECT_EQ(profile->symbol, 9);
	EXPECT_EQ(profile->settings.helpLevel, 0);
	EXPECT_EQ(profile->alignment, 0.75);
}

TEST(PlayerProfiles, TheTimePlayedIsTheTimeKeptAndTheTimeSinceTheGameStarted)
{
	EXPECT_EQ(TimePlayed(100, 1000, 1060), 160u);
	// The count wraps as a 32-bit count does
	EXPECT_EQ(TimePlayed(0xFFFFFFF0u, 0, 0x20), 0x10u);
}

TEST(PlayerProfiles, TheStatisticsAreKeptWithTheProfile)
{
	Profiles profiles;
	Add(profiles, u"Ann", u"", "C1.erc", 0);
	profiles.profiles.front().statistics = {.secondsPlayed = 3725, .saves = 4, .loads = 2};
	const auto read = Read(Write(profiles));
	ASSERT_EQ(read.profiles.size(), 1u);
	EXPECT_EQ(read.profiles.front().statistics, (Statistics {.secondsPlayed = 3725, .saves = 4, .loads = 2}));
	// A line that cannot be read leaves the counts at zero
	const auto bad = Read("profile\tAnn\tC1.erc\t0\tAnn\nstatistics\tAnn\t5\tx\t1\n");
	ASSERT_EQ(bad.profiles.size(), 1u);
	EXPECT_EQ(bad.profiles.front().statistics, Statistics {});
}

TEST(PlayerProfileSystem, TheTimePlayedAndTheSavesAndLoadsAreKeptAsTheGameEnds)
{
	const ProfilesFolder folder("player_profiles_statistics");
	const auto store = StoreIn(folder.Path());
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	system.CreateProfile(u"Ann", 0);
	system.StartPlaying(1000);
	EXPECT_EQ(system.TimePlayed(1030), 30u);
	system.CountSave();
	system.CountSave();
	system.CountLoad();
	// The counts are kept only with the next change of the profile
	{
		const ecs::systems::PlayerProfileSystem before(store, FakeMachine());
		EXPECT_EQ(before.GetCurrentProfile()->statistics, Statistics {});
	}
	system.StopPlaying(1100);
	ecs::systems::PlayerProfileSystem later(store, FakeMachine());
	EXPECT_EQ(later.GetCurrentProfile()->statistics, (Statistics {.secondsPlayed = 100, .saves = 2, .loads = 1}));
	later.StartPlaying(5000);
	EXPECT_EQ(later.TimePlayed(5010), 110u);
}

TEST(PlayerProfileSystem, ADevelopersRunPlaysAsAProfileNeverKept)
{
	const ProfilesFolder folder("player_profiles_developer");
	auto store = StoreIn(folder.Path());
	store.developer = true;
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	EXPECT_EQ(system.GetProfileCount(), 1u);
	EXPECT_EQ(system.CreatureFile(), k_DeveloperCreatureFile);
	system.CreateProfile(u"Ann", 0);
	EXPECT_FALSE(std::filesystem::exists(folder.Path() / ecs::systems::PlayerProfileSystem::k_ProfilesFile));
}

TEST(PlayerProfileSystem, WithNowhereToKeepThemThereAreNoProfiles)
{
	const ecs::systems::PlayerProfileSystem system({}, FakeMachine());
	EXPECT_FALSE(system.CreatureFile().has_value());
	EXPECT_EQ(system.GetProfileCount(), 0u);
}

TEST(PlayerProfiles, AProfilesFolderIsNamedByItsKey)
{
	// Plain letters and digits each after an underscore, anything else as four hexadecimal digits
	EXPECT_EQ(ProfileKey(u"Bob 2"), "_B_o_b0020_2");
	EXPECT_EQ(ProfileKey(u"J\u00e9r\u00f4me!"), "_J00e9_r00f4_m_e0021");
	EXPECT_EQ(ProfileKey(u""), "");
	// It stops once it reaches its longest, finishing the character it is on
	EXPECT_EQ(ProfileKey(std::u16string(200, u'a')).size(), k_LongestKey);
	EXPECT_EQ(ProfileKey(std::u16string(1, u'a') + std::u16string(100, u'.')).size(), 254u);
}

TEST(PlayerProfileSystem, DeletingAProfileDeletesItsCreaturesMindFileButNotItsPhysique)
{
	const ProfilesFolder folder("player_profiles_delete_creature");
	const auto store = StoreIn(folder.Path());
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	system.CreateProfile(u"Ann", 0);
	const auto file = system.CreatureFile();
	ASSERT_TRUE(file.has_value());
	std::filesystem::create_directories(*store.creatureMinds);
	const auto mind = *store.creatureMinds / *file;
	const auto physique = *store.creatureMinds / creaturemind::PhysiqueFileName(*file);
	std::ofstream(mind) << "mind";
	std::ofstream(physique) << "physique";

	EXPECT_TRUE(system.DeleteProfile(u"Ann"));
	EXPECT_FALSE(std::filesystem::exists(mind));
	EXPECT_TRUE(std::filesystem::exists(physique));
}

// The original Creature Isle deletes only the mind file of the creature. The files of its tyke and its physique stay.
TEST(PlayerProfileSystem, DeletingAProfileInCreatureIsleKeepsThePhysiqueAndTheTyke)
{
	const ProfilesFolder folder("player_profiles_isle_delete_creature");
	const auto store = StoreIn(folder.Path() / "CreatureIsle");
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	system.CreateProfile(u"Ann", 0);
	const auto file = system.CreatureFile();
	ASSERT_TRUE(file.has_value());
	std::filesystem::create_directories(*store.creatureMinds);
	const auto mind = *store.creatureMinds / *file;
	const auto physique = *store.creatureMinds / creaturemind::PhysiqueFileName(*file);
	const auto tyke = *store.creatureMinds / ("T" + *file);
	for (const auto& path : {mind, physique, tyke})
	{
		std::ofstream(path) << "file";
	}

	EXPECT_TRUE(system.DeleteProfile(u"Ann"));
	EXPECT_FALSE(std::filesystem::exists(mind));
	EXPECT_TRUE(std::filesystem::exists(physique));
	EXPECT_TRUE(std::filesystem::exists(tyke));
}

TEST(PlayerProfileSystem, CreatureIslePlaysTheProfileAndTheCreatureOfTheBaseGame)
{
	const ProfilesFolder folder("player_profiles_isle_takes_base");
	const auto base = StoreIn(folder.Path());
	auto isle = StoreIn(folder.Path() / "CreatureIsle");
	isle.takesFrom = Origin {.folder = *base.folder, .creatureMinds = *base.creatureMinds};
	std::string file;
	{
		ecs::systems::PlayerProfileSystem system(base, FakeMachine());
		system.CreateProfile(u"Ann", 3);
		system.CreateProfile(u"Bob", 1);
		EXPECT_TRUE(system.SelectProfile(u"Ann"));
		file = system.CreatureFile().value_or("");
	}
	std::filesystem::create_directories(*base.creatureMinds);
	std::ofstream(*base.creatureMinds / file) << "mind";
	std::ofstream(*base.creatureMinds / creaturemind::PhysiqueFileName(file)) << "physique";

	// The first start copies the creatures of the base game, and plays the current profile of the base game
	{
		ecs::systems::PlayerProfileSystem system(isle, FakeMachine());
		EXPECT_EQ(system.GetProfileCount(), 2u);
		EXPECT_EQ(system.CreatureFile(), file);
		EXPECT_TRUE(system.CurrentProfileHasCreature());
		EXPECT_TRUE(std::filesystem::exists(*isle.creatureMinds / creaturemind::PhysiqueFileName(file)));
		ASSERT_TRUE(system.GetCurrentProfile().has_value());
		EXPECT_EQ(system.GetCurrentProfile()->symbol, 3);
		system.EditCurrentProfile(u"Rex", 3);
	}
	// Creature Isle keeps only the profile that it played, and later creatures of the base game are not copied
	std::ofstream(*base.creatureMinds / "Later.erc") << "mind";
	auto alone = isle;
	alone.takesFrom.reset();
	const ecs::systems::PlayerProfileSystem own(alone, FakeMachine());
	ASSERT_EQ(own.GetProfileCount(), 1u);
	EXPECT_EQ(own.GetCurrentProfile()->creatureName, "Rex");
	const ecs::systems::PlayerProfileSystem later(isle, FakeMachine());
	EXPECT_EQ(later.GetProfileCount(), 2u);
	EXPECT_EQ(later.GetCurrentProfile()->creatureName, "Rex");
	EXPECT_FALSE(std::filesystem::exists(*isle.creatureMinds / "Later.erc"));
	// The base game does not change
	const ecs::systems::PlayerProfileSystem baseLater(base, FakeMachine());
	EXPECT_EQ(baseLater.GetCurrentProfile()->creatureName, "Ann");
}

TEST(PlayerProfiles, TheBindingsAreKeptWithTheProfile)
{
	player_profiles::Profiles kept;
	kept.profiles.push_back({.name = "Ann", .creatureFile = "C1.erc", .creatureName = "Ann"});
	kept.current = "Ann";
	kept.profiles.front().keys = {{0, {.primary = 0x3B, .primaryModifier = 0, .mouseButton = 0}},
	                              {29, {.primary = 0x1F, .primaryModifier = 0x1D, .mouseButton = 5}}};
	const auto read = player_profiles::Read(player_profiles::Write(kept));
	ASSERT_EQ(read.profiles.size(), 1u);
	EXPECT_EQ(read.profiles.front().keys, kept.profiles.front().keys);
	// A line that can't be read leaves the bindings out
	const auto broken = player_profiles::Read("profile\tAnn\tC1.erc\t0\tAnn\nkeys\tAnn\t3\t1\tx\t0\n");
	ASSERT_EQ(broken.profiles.size(), 1u);
	EXPECT_TRUE(broken.profiles.front().keys.empty());
}

TEST(PlayerProfiles, AGameServerKeepsNoProfileAndNoSavedGames)
{
	const auto store = ServerStore();
	EXPECT_FALSE(store.folder.has_value());
	EXPECT_FALSE(store.creatureMinds.has_value());
	ecs::systems::PlayerProfileSystem system(store, FakeMachine());
	// It plays as a profile in memory, not as the profile of the computer's account
	ASSERT_EQ(system.GetProfileCount(), 1u);
	EXPECT_EQ(system.GetCurrentProfile()->name, k_DeveloperName);
	// No file for the profiles, and no folder for saved games
	EXPECT_FALSE(system.ProfilesFileJob());
	EXPECT_FALSE(system.SavedGamesFolder().has_value());
	system.StartPlaying(1000);
	system.SetCurrentAlignment(0.5);
	system.StopPlaying(2000);
	system.CreateProfile(u"Ann", 0);
}

TEST(PlayerProfiles, ThePathForTheLogHidesTheNameOfThePlayer)
{
	const auto key = player_profiles::ProfileKey(u"Zorblax Quillfeather");
	const std::filesystem::path folder = "/game/tool-files";
	EXPECT_EQ(player_profiles::PathForLog(folder / key / "Saved Games" / "Pictures"),
	          "/game/tool-files/<player>/Saved Games/Pictures");
	// A name with other characters has hexadecimal digits in its key
	EXPECT_EQ(player_profiles::PathForLog(folder / player_profiles::ProfileKey(u"\u00c9mile") / "C1a2b.erc"),
	          "/game/tool-files/<player>/C1a2b.erc");
	EXPECT_EQ(player_profiles::PathForLog(folder / "Profiles.txt"), "/game/tool-files/Profiles.txt");
	EXPECT_EQ(player_profiles::PathForLog("Saved Games/Land1"), "Saved Games/Land1");
}

TEST(PlayerProfiles, ThePathForTheLogHidesTheAccountOfTheComputer)
{
	EXPECT_EQ(player_profiles::PathForLog("C:/Users/Zorblax/AppData/openblack/Profiles.txt"),
	          "C:/Users/<user>/AppData/openblack/Profiles.txt");
	EXPECT_EQ(player_profiles::PathForLog("/home/zorblax/.local/share/openblack"), "/home/<user>/.local/share/openblack");
	EXPECT_EQ(player_profiles::PathForLog("/Users/Zorblax/Library"), "/Users/<user>/Library");
	// Only the first such folder counts, and a path without one does not change
	EXPECT_EQ(player_profiles::PathForLog("/home/home/x"), "/home/<user>/x");
	EXPECT_EQ(player_profiles::PathForLog("/game/users"), "/game/users");
	EXPECT_EQ(player_profiles::PathForLog("/game/tool-files/Profiles.txt"), "/game/tool-files/Profiles.txt");
}
