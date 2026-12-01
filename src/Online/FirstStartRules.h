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

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "ECS/Systems/LobbyClientSystemInterface.h"
#include "GameFilesDownload.h"
#include "GameFilesStoreInterface.h"

/// The rules of the first-start window of the desktop game with no install (deviation 313). The game has no folder of
/// the game: no -g and no folder of an install. The window then does these steps:
/// 1. It signs in to the site: first with the session that this computer keeps, else with the name and the password.
/// 2. It asks for the folder of the game files. A folder that the settings of this computer keep needs no question.
/// 3. It gets the game files of the account from the site into the folder, and shows the progress.
/// 4. The game starts on the folder.
/// An account with no access to the game files gets the reason of the site and the text of the -g switch. When the site
/// does not answer and the kept folder is complete, the player can play with no network.
namespace openblack::online::first_start
{

/// True in the web build, which gets the game files from its page
#if defined(__EMSCRIPTEN__)
inline constexpr bool k_WebBuild = true;
#else
inline constexpr bool k_WebBuild = false;
#endif
/// The name of the folder of the game files that the window offers first, next to the profile folder
inline constexpr std::string_view k_FolderName = "game-files";
/// The time before the access token stops at which the window gets a new token
inline constexpr std::chrono::seconds k_TokenMargin {120};

/// The text for an account that has no access to the game files, the same text that the site gives
inline constexpr std::string_view k_NoAccessText = "Your account cannot download the game files yet.";
/// The text that tells the player how to play with an install of their own
inline constexpr std::string_view k_OwnInstallText =
    "To play with your own copy of Black & White, start openblack with the -g switch and the folder of the game, "
    "for example: openblack -g \"C:\\Program Files\\Lionhead Studios Ltd\\Black & White\"";

/// What the game knows at the start, when it decides if the window shows
struct StartFacts
{
	/// The game runs in a web browser, which gets its game files from the page
	bool web {false};
	/// The game has a window and a renderer
	bool window {false};
	/// The -g switch or the install gave a folder of the game that exists
	bool gamePathValid {false};
	/// The game has the address of a site
	bool siteConfigured {false};
	/// A developer or a tool started the game
	bool automated {false};
};

/// True when the game shows the first-start window in place of the message that the folder of the game is missing
[[nodiscard]] bool ShowsWindow(const StartFacts& facts) noexcept;

/// The folder of the game files that the window offers first: next to the profile folder, else in the working folder
[[nodiscard]] std::filesystem::path DefaultFolder(const std::optional<std::filesystem::path>& profileFolder,
                                                  const std::filesystem::path& workingFolder);

/// The reason of a refusal: the "detail" of the answer of the site, else the text of the answer, else k_NoAccessText.
/// The reason has a maximum of k_MostReasonCharacters characters.
inline constexpr size_t k_MostReasonCharacters = 300;
[[nodiscard]] std::string RefusalReason(std::string_view answer);

enum class Step : uint8_t
{
	/// The window tries the session that this computer keeps
	ResumingSession,
	/// The window asks for the name and the password
	SignIn,
	/// The site has the name and the password, and the window waits for the answer
	SigningIn,
	/// The window asks for the folder of the game files
	Folder,
	/// The window gets the game files
	Downloading,
	/// The site refused the game files to the account
	Refused,
	/// The download stopped with a failure
	Failed,
	/// The folder holds all the game files, and the game starts
	Ready,
	/// The player closed the window, and the game stops
	Quit,
};

/// How a download ended, for the window
enum class DownloadEnd : uint8_t
{
	/// The download continues
	None,
	Ready,
	/// The account has no access to the game files
	NoAccess,
	/// The site refused the request, with a reason
	Refused,
	/// The session ended, so the player must sign in again
	SignedOut,
	/// The site did not answer
	NoNetwork,
	/// The download stopped with a failure of the files or of the folder
	Failed,
	/// The player stopped the download
	Stopped,
};

/// The end of a download from its state and its failure
[[nodiscard]] DownloadEnd DownloadEndOf(GameFilesDownload::State state, GameFilesDownload::Failure failure) noexcept;

/// The text that the window shows for a failure of the download
[[nodiscard]] std::string_view FailureText(GameFilesDownload::Failure failure) noexcept;

/// The part of the download that is done, from 0 to 1
[[nodiscard]] float ProgressFraction(const GameFilesDownload::Progress& progress) noexcept;
/// The text of the progress, for example "120 MB of 740 MB, 51 of 1043 files"
[[nodiscard]] std::string ProgressText(const GameFilesDownload::Progress& progress);

/// The text that the window shows for a sign-in that failed
[[nodiscard]] std::string_view SignInFailureText(ecs::systems::LobbyErrorKind error) noexcept;

/// True when a sign-in failed because the site did not answer
[[nodiscard]] bool IsNoNetwork(ecs::systems::LobbyErrorKind error) noexcept;

/// True when the record of the folder has the mark of a complete folder, and the folder holds each file of the mark with
/// its size. The check reads no bytes of the files.
[[nodiscard]] bool FolderIsComplete(const GameFilesStoreInterface& store);

/// The steps of the window. The window sends the actions of the player and the answers of the site, and the flow gives
/// the step to show and the text of the last problem.
class Flow
{
public:
	/// A folder that the settings keep goes to the download at once after the sign-in
	Flow(std::filesystem::path folder, bool folderKept);

	[[nodiscard]] Step GetStep() const noexcept { return _step; }
	[[nodiscard]] const std::filesystem::path& GetFolder() const noexcept { return _folder; }
	/// The text of the last problem, empty when there is none
	[[nodiscard]] const std::string& GetMessage() const noexcept { return _message; }
	/// True when the reason of the site and the text of the -g switch show
	[[nodiscard]] bool ShowsOwnInstallText() const noexcept { return _step == Step::Refused; }
	/// True when the window has nothing more to do: the game starts or stops
	[[nodiscard]] bool IsDone() const noexcept { return _step == Step::Ready || _step == Step::Quit; }
	/// True when the player can start the game on the kept folder: the site did not answer, and the folder is complete
	[[nodiscard]] bool CanPlayWithNoNetwork() const noexcept;

	/// The window found that the kept folder is complete, or not
	void FolderComplete(bool complete);
	/// The kept session gave an account, or did not. With no network, the site did not answer.
	void SessionResumed(bool signedIn, bool noNetwork = false);
	/// The player sent the name and the password
	void SignInSent();
	/// The answer of the site to the name and the password. The message is the text of a refusal. With no network, the
	/// site did not answer.
	void SignInDone(bool signedIn, std::string message, bool noNetwork = false);
	/// The player chose the folder of the game files
	void FolderChosen(std::filesystem::path folder);
	/// The player wants to choose another folder
	void ChangeFolder();
	/// The download ended. The answer is the text of the site for a refusal.
	void DownloadEnded(DownloadEnd end, std::string_view answer, std::string_view failureText);
	/// The player tries the download again after a failure
	void Retry();
	/// The player wants to sign in with another account
	void SignInAgain();
	/// The player starts the game on the kept folder with no network
	void PlayWithNoNetwork();
	/// The player closed the window
	void Quit();

private:
	void AfterSignIn();

	Step _step {Step::ResumingSession};
	std::filesystem::path _folder;
	bool _folderKept {false};
	/// The kept folder holds all the files of a list
	bool _folderComplete {false};
	/// The last answer of the site did not come
	bool _noNetwork {false};
	std::string _message;
};

} // namespace openblack::online::first_start
