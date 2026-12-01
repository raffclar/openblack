/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "Online/FirstStartRules.h"
#include "Online/GameFilesStoreInterface.h"

using namespace openblack::online;
using namespace openblack::online::first_start;
using State = GameFilesDownload::State;
using Failure = GameFilesDownload::Failure;

TEST(FirstStartRules, TheWindowShowsOnlyForADesktopPlayerWithNoFolderOfTheGame)
{
	const StartFacts player {.web = false, .window = true, .gamePathValid = false, .siteConfigured = true, .automated = false};
	EXPECT_TRUE(ShowsWindow(player));
	// An install or the -g switch gives the folder: the game starts as before
	auto facts = player;
	facts.gamePathValid = true;
	EXPECT_FALSE(ShowsWindow(facts));
	// The web page gives the game files itself
	facts = player;
	facts.web = true;
	EXPECT_FALSE(ShowsWindow(facts));
	// With no window, no site or a run of a tool, the game shows the message of the missing folder
	facts = player;
	facts.window = false;
	EXPECT_FALSE(ShowsWindow(facts));
	facts = player;
	facts.siteConfigured = false;
	EXPECT_FALSE(ShowsWindow(facts));
	facts = player;
	facts.automated = true;
	EXPECT_FALSE(ShowsWindow(facts));
}

TEST(FirstStartRules, TheFirstFolderIsNextToTheProfileFolder)
{
	const std::filesystem::path working = "/games/openblack";
	EXPECT_EQ(DefaultFolder(std::filesystem::path("/games/openblack/Profiles"), working),
	          std::filesystem::path("/games/openblack/game-files"));
	// With no profile folder, the folder is in the working folder
	EXPECT_EQ(DefaultFolder(std::nullopt, working), std::filesystem::path("/games/openblack/game-files"));
}

TEST(FirstStartRules, TheReasonOfARefusalIsTheDetailOfTheSite)
{
	EXPECT_EQ(RefusalReason(R"({"detail": "Your account cannot download the game files yet.", "code": "game_files_refused"})"),
	          "Your account cannot download the game files yet.");
	EXPECT_EQ(RefusalReason(R"({"detail": "  Staff stopped the downloads.\n", "code": "x"})"), "Staff stopped the downloads.");
	// A problem with no detail, an empty answer or a page of HTML gives the text of the site for no access
	EXPECT_EQ(RefusalReason(R"({"code": "game_files_refused"})"), k_NoAccessText);
	EXPECT_EQ(RefusalReason(""), k_NoAccessText);
	EXPECT_EQ(RefusalReason("<html><body>403</body></html>"), k_NoAccessText);
	// Plain text stays, with its control characters changed to spaces and its length cut
	EXPECT_EQ(RefusalReason("Not\tallowed"), "Not allowed");
	EXPECT_EQ(RefusalReason(std::string(1000, 'a')).size(), k_MostReasonCharacters);
}

TEST(FirstStartRules, TheEndOfADownloadFollowsItsStateAndFailure)
{
	EXPECT_EQ(DownloadEndOf(State::Downloading, Failure::None), DownloadEnd::None);
	EXPECT_EQ(DownloadEndOf(State::GettingList, Failure::None), DownloadEnd::None);
	EXPECT_EQ(DownloadEndOf(State::Ready, Failure::None), DownloadEnd::Ready);
	EXPECT_EQ(DownloadEndOf(State::Stopped, Failure::None), DownloadEnd::Stopped);
	EXPECT_EQ(DownloadEndOf(State::Failed, Failure::NoMark), DownloadEnd::NoAccess);
	EXPECT_EQ(DownloadEndOf(State::Failed, Failure::Refused), DownloadEnd::Refused);
	EXPECT_EQ(DownloadEndOf(State::Failed, Failure::SignedOut), DownloadEnd::SignedOut);
	EXPECT_EQ(DownloadEndOf(State::Failed, Failure::Network), DownloadEnd::NoNetwork);
	EXPECT_EQ(DownloadEndOf(State::Failed, Failure::Check), DownloadEnd::Failed);
	EXPECT_EQ(DownloadEndOf(State::Failed, Failure::Store), DownloadEnd::Failed);
	EXPECT_FALSE(FailureText(Failure::Network).empty());
	EXPECT_NE(FailureText(Failure::Network), FailureText(Failure::Store));
}

TEST(FirstStartRules, AKeptSessionAndAKeptFolderGoStraightToTheDownload)
{
	Flow flow("/games/game-files", true);
	EXPECT_EQ(flow.GetStep(), Step::ResumingSession);
	flow.SessionResumed(true);
	EXPECT_EQ(flow.GetStep(), Step::Downloading);
	flow.DownloadEnded(DownloadEnd::Ready, "", "");
	EXPECT_EQ(flow.GetStep(), Step::Ready);
	EXPECT_TRUE(flow.IsDone());
	// A close after the end does not stop the game
	flow.Quit();
	EXPECT_EQ(flow.GetStep(), Step::Ready);
}

TEST(FirstStartRules, ANewPlayerSignsInThenChoosesTheFolder)
{
	Flow flow("/games/game-files", false);
	flow.SessionResumed(false);
	EXPECT_EQ(flow.GetStep(), Step::SignIn);
	EXPECT_TRUE(flow.GetMessage().empty());
	flow.SignInSent();
	EXPECT_EQ(flow.GetStep(), Step::SigningIn);
	flow.SignInDone(false, "The name or the password is not correct.");
	EXPECT_EQ(flow.GetStep(), Step::SignIn);
	EXPECT_EQ(flow.GetMessage(), "The name or the password is not correct.");
	flow.SignInSent();
	flow.SignInDone(true, "");
	EXPECT_EQ(flow.GetStep(), Step::Folder);
	EXPECT_TRUE(flow.GetMessage().empty());
	// An empty folder is not a choice
	flow.FolderChosen({});
	EXPECT_EQ(flow.GetStep(), Step::Folder);
	flow.FolderChosen("/data/bw");
	EXPECT_EQ(flow.GetStep(), Step::Downloading);
	EXPECT_EQ(flow.GetFolder(), std::filesystem::path("/data/bw"));
}

TEST(FirstStartRules, AnAccountWithNoAccessGetsTheReasonAndTheOwnInstallText)
{
	Flow flow("/games/game-files", true);
	flow.SessionResumed(true);
	flow.DownloadEnded(DownloadEnd::NoAccess, "", "");
	EXPECT_EQ(flow.GetStep(), Step::Refused);
	EXPECT_EQ(flow.GetMessage(), k_NoAccessText);
	EXPECT_TRUE(flow.ShowsOwnInstallText());
	// The player can sign in with another account
	flow.SignInAgain();
	EXPECT_EQ(flow.GetStep(), Step::SignIn);
	EXPECT_FALSE(flow.ShowsOwnInstallText());

	Flow refused("/games/game-files", true);
	refused.SessionResumed(true);
	refused.DownloadEnded(DownloadEnd::Refused, R"({"detail": "The beta is closed.", "code": "beta_closed"})", "");
	EXPECT_EQ(refused.GetStep(), Step::Refused);
	EXPECT_EQ(refused.GetMessage(), "The beta is closed.");
}

TEST(FirstStartRules, AFailureOffersATryAgainAndAnotherFolder)
{
	Flow flow("/games/game-files", true);
	flow.SessionResumed(true);
	flow.DownloadEnded(DownloadEnd::Failed, "", FailureText(Failure::Network));
	EXPECT_EQ(flow.GetStep(), Step::Failed);
	EXPECT_EQ(flow.GetMessage(), FailureText(Failure::Network));
	flow.Retry();
	EXPECT_EQ(flow.GetStep(), Step::Downloading);
	EXPECT_TRUE(flow.GetMessage().empty());
	flow.DownloadEnded(DownloadEnd::Failed, "", FailureText(Failure::Store));
	flow.ChangeFolder();
	EXPECT_EQ(flow.GetStep(), Step::Folder);
	flow.FolderChosen("/other");
	EXPECT_EQ(flow.GetStep(), Step::Downloading);
	// A session that ended during the download goes back to the sign-in
	flow.DownloadEnded(DownloadEnd::SignedOut, "", "");
	EXPECT_EQ(flow.GetStep(), Step::SignIn);
	EXPECT_FALSE(flow.GetMessage().empty());
	// A stop goes back to the folder; the answer of a download that the flow does not wait for changes nothing
	flow.SignInSent();
	flow.SignInDone(true, "");
	EXPECT_EQ(flow.GetStep(), Step::Downloading);
	flow.DownloadEnded(DownloadEnd::Stopped, "", "");
	EXPECT_EQ(flow.GetStep(), Step::Folder);
	flow.DownloadEnded(DownloadEnd::Ready, "", "");
	EXPECT_EQ(flow.GetStep(), Step::Folder);
	flow.Quit();
	EXPECT_EQ(flow.GetStep(), Step::Quit);
	EXPECT_TRUE(flow.IsDone());
}

TEST(FirstStartRules, ASignInThatFailedGetsAPlainReason)
{
	using openblack::ecs::systems::LobbyErrorKind;
	EXPECT_EQ(SignInFailureText(LobbyErrorKind::Refused), "The name or the password is not correct.");
	EXPECT_EQ(SignInFailureText(LobbyErrorKind::NotLoggedIn), SignInFailureText(LobbyErrorKind::Refused));
	EXPECT_EQ(SignInFailureText(LobbyErrorKind::Timeout), SignInFailureText(LobbyErrorKind::Network));
	EXPECT_NE(SignInFailureText(LobbyErrorKind::RateLimited), SignInFailureText(LobbyErrorKind::Refused));
	EXPECT_FALSE(SignInFailureText(LobbyErrorKind::BadAnswer).empty());
}

TEST(FirstStartRules, TheProgressShowsTheBytesAndTheFiles)
{
	using Progress = GameFilesDownload::Progress;
	EXPECT_EQ(ProgressFraction(Progress {}), 0.0f);
	const Progress half {.filesDone = 51, .filesTotal = 1043, .bytesDone = 370ULL << 20U, .bytesTotal = 740ULL << 20U};
	EXPECT_FLOAT_EQ(ProgressFraction(half), 0.5f);
	EXPECT_EQ(ProgressText(half), "370 MB of 740 MB, 51 of 1043 files");
	// A list with no bytes counts the files, and the fraction stays at most 1
	EXPECT_FLOAT_EQ(ProgressFraction(Progress {.filesDone = 1, .filesTotal = 4}), 0.25f);
	EXPECT_FLOAT_EQ(ProgressFraction(Progress {.filesDone = 0, .filesTotal = 1, .bytesDone = 9, .bytesTotal = 4}), 1.0f);
	// A part of a megabyte counts as a whole megabyte in the total
	EXPECT_EQ(ProgressText(Progress {.filesDone = 0, .filesTotal = 1, .bytesDone = 0, .bytesTotal = 1}),
	          "0 MB of 1 MB, 0 of 1 files");
}

namespace
{

/// A folder that holds files of the given sizes and a record. It cannot get files.
class FolderStore final: public GameFilesStoreInterface
{
public:
	[[nodiscard]] std::optional<uint64_t> FileSize(std::string_view path) const override
	{
		const auto found = sizes.find(std::string(path));
		return found == sizes.end() ? std::nullopt : std::optional<uint64_t>(found->second);
	}
	[[nodiscard]] std::optional<uint64_t> PartSize(std::string_view /*sha256*/) const override { return std::nullopt; }
	bool WritePart(std::string_view /*sha256*/, uint64_t /*offset*/, std::span<const uint8_t> /*bytes*/) override
	{
		return false;
	}
	[[nodiscard]] std::optional<std::string> PartSha256(std::string_view /*sha256*/) const override { return std::nullopt; }
	bool Place(std::string_view /*sha256*/, std::string_view /*path*/) override { return false; }
	void DropPart(std::string_view /*sha256*/) override {}
	[[nodiscard]] std::string LoadRecord() const override { return record; }
	bool SaveRecord(std::string_view /*text*/) override { return false; }

	std::map<std::string, uint64_t> sizes;
	std::string record;
};

std::string Hex(char digit)
{
	// A braced list would make a string of two characters, not 64 digits
	return std::string(64, digit); // NOLINT(modernize-return-braced-init-list)
}

} // namespace

TEST(FirstStartRules, TheWindowReadsTheMarkOfACompleteFolder)
{
	FolderStore store;
	EXPECT_FALSE(FolderIsComplete(store));
	const openblack::lobby_api::GameFilesRecord record {{"Data/a.txt", Hex('a')}};
	const openblack::lobby_api::GameFilesComplete complete {.listSha256 = Hex('9'), .sizes = {{"Data/a.txt", 3}}};
	store.record = openblack::lobby_api::ToJson(record, complete);
	EXPECT_FALSE(FolderIsComplete(store));
	store.sizes["Data/a.txt"] = 3;
	EXPECT_TRUE(FolderIsComplete(store));
	// A record with no mark: the download did not end
	store.record = openblack::lobby_api::ToJson(record, std::nullopt);
	EXPECT_FALSE(FolderIsComplete(store));
}

TEST(FirstStartRules, OnlyAFailureOfTheNetworkIsNoNetwork)
{
	using openblack::ecs::systems::LobbyErrorKind;
	EXPECT_TRUE(IsNoNetwork(LobbyErrorKind::Network));
	EXPECT_TRUE(IsNoNetwork(LobbyErrorKind::Timeout));
	EXPECT_TRUE(IsNoNetwork(LobbyErrorKind::Tls));
	EXPECT_FALSE(IsNoNetwork(LobbyErrorKind::Refused));
	EXPECT_FALSE(IsNoNetwork(LobbyErrorKind::NotLoggedIn));
	EXPECT_FALSE(IsNoNetwork(LobbyErrorKind::ServerFault));
	EXPECT_FALSE(IsNoNetwork(LobbyErrorKind::RateLimited));
}

TEST(FirstStartRules, ACompleteFolderPlaysWhenTheDownloadGetsNoAnswer)
{
	Flow flow("/games/game-files", true);
	flow.FolderComplete(true);
	flow.SessionResumed(true);
	EXPECT_FALSE(flow.CanPlayWithNoNetwork());
	flow.DownloadEnded(DownloadEnd::NoNetwork, "", FailureText(Failure::Network));
	EXPECT_EQ(flow.GetStep(), Step::Failed);
	EXPECT_EQ(flow.GetMessage(), FailureText(Failure::Network));
	EXPECT_TRUE(flow.CanPlayWithNoNetwork());
	flow.PlayWithNoNetwork();
	EXPECT_EQ(flow.GetStep(), Step::Ready);
	EXPECT_TRUE(flow.IsDone());
	EXPECT_EQ(flow.GetFolder(), std::filesystem::path("/games/game-files"));
}

TEST(FirstStartRules, ACompleteFolderPlaysWhenTheSignInGetsNoAnswer)
{
	// The kept session did not get an answer
	Flow resumed("/games/game-files", true);
	resumed.FolderComplete(true);
	resumed.SessionResumed(false, true);
	EXPECT_EQ(resumed.GetStep(), Step::SignIn);
	EXPECT_FALSE(resumed.GetMessage().empty());
	EXPECT_TRUE(resumed.CanPlayWithNoNetwork());
	// A new try of the sign-in hides the choice until the answer
	resumed.SignInSent();
	EXPECT_FALSE(resumed.CanPlayWithNoNetwork());
	resumed.SignInDone(false, std::string(SignInFailureText(openblack::ecs::systems::LobbyErrorKind::Timeout)), true);
	EXPECT_TRUE(resumed.CanPlayWithNoNetwork());
	resumed.PlayWithNoNetwork();
	EXPECT_EQ(resumed.GetStep(), Step::Ready);

	// With no kept session and no network, the window shows no choice before a sign-in
	Flow noSession("/games/game-files", true);
	noSession.FolderComplete(true);
	noSession.SessionResumed(false);
	EXPECT_TRUE(noSession.GetMessage().empty());
	EXPECT_FALSE(noSession.CanPlayWithNoNetwork());
}

TEST(FirstStartRules, NoPlayWithNoNetworkForAnIncompleteFolderOrAnotherFailure)
{
	// The folder is not complete
	Flow incomplete("/games/game-files", true);
	incomplete.FolderComplete(false);
	incomplete.SessionResumed(true);
	incomplete.DownloadEnded(DownloadEnd::NoNetwork, "", FailureText(Failure::Network));
	EXPECT_FALSE(incomplete.CanPlayWithNoNetwork());
	incomplete.PlayWithNoNetwork();
	EXPECT_EQ(incomplete.GetStep(), Step::Failed);

	// The folder is not kept: the player did not choose it
	Flow notKept("/games/game-files", false);
	notKept.FolderComplete(true);
	notKept.SessionResumed(false, true);
	EXPECT_FALSE(notKept.CanPlayWithNoNetwork());

	// The site answered: a wrong password, a refusal or a failure of the folder
	Flow answered("/games/game-files", true);
	answered.FolderComplete(true);
	answered.SessionResumed(false);
	answered.SignInSent();
	answered.SignInDone(false, "The name or the password is not correct.", false);
	EXPECT_FALSE(answered.CanPlayWithNoNetwork());
	answered.SignInSent();
	answered.SignInDone(true, "");
	answered.DownloadEnded(DownloadEnd::Failed, "", FailureText(Failure::Store));
	EXPECT_FALSE(answered.CanPlayWithNoNetwork());
	answered.Retry();
	answered.DownloadEnded(DownloadEnd::Refused, "", "");
	EXPECT_FALSE(answered.CanPlayWithNoNetwork());

	// A try again hides the choice until the answer
	Flow retry("/games/game-files", true);
	retry.FolderComplete(true);
	retry.SessionResumed(true);
	retry.DownloadEnded(DownloadEnd::NoNetwork, "", FailureText(Failure::Network));
	retry.Retry();
	EXPECT_FALSE(retry.CanPlayWithNoNetwork());
}
