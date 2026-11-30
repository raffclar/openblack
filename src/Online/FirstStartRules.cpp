/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FirstStartRules.h"

#include <algorithm>
#include <utility>

#include <LobbyApiJson.h>
#include <fmt/format.h>

namespace openblack::online::first_start
{
namespace
{

/// The text with no spaces and no line ends at its start and at its end
std::string_view Trimmed(std::string_view text)
{
	constexpr std::string_view k_Space = " \t\r\n";
	const auto first = text.find_first_not_of(k_Space);
	if (first == std::string_view::npos)
	{
		return {};
	}
	const auto last = text.find_last_not_of(k_Space);
	return text.substr(first, last - first + 1);
}

/// The text with each control character changed to a space
std::string Printable(std::string_view text)
{
	std::string result(text.substr(0, k_MostReasonCharacters));
	std::ranges::replace_if(
	    result, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7f; }, ' ');
	return result;
}

} // namespace

bool ShowsWindow(const StartFacts& facts) noexcept
{
	return !facts.web && facts.window && !facts.gamePathValid && facts.siteConfigured && !facts.automated;
}

std::filesystem::path DefaultFolder(const std::optional<std::filesystem::path>& profileFolder,
                                    const std::filesystem::path& workingFolder)
{
	const auto base =
	    profileFolder.has_value() && profileFolder->has_parent_path() ? profileFolder->parent_path() : workingFolder;
	return base / k_FolderName;
}

std::string RefusalReason(std::string_view answer)
{
	if (const auto problem = lobby_api::ParseProblem(answer); problem.has_value())
	{
		if (const auto detail = Trimmed(problem->detail); !detail.empty())
		{
			return Printable(detail);
		}
		return std::string(k_NoAccessText);
	}
	// An answer that is not a problem of the site, for example the text of a proxy
	if (const auto text = Trimmed(answer); !text.empty() && text.front() != '{' && text.front() != '<')
	{
		return Printable(text);
	}
	return std::string(k_NoAccessText);
}

DownloadEnd DownloadEndOf(GameFilesDownload::State state, GameFilesDownload::Failure failure) noexcept
{
	using State = GameFilesDownload::State;
	using Failure = GameFilesDownload::Failure;
	switch (state)
	{
	case State::Ready:
		return DownloadEnd::Ready;
	case State::Stopped:
		return DownloadEnd::Stopped;
	case State::Failed:
		switch (failure)
		{
		case Failure::NoMark:
			return DownloadEnd::NoAccess;
		case Failure::Refused:
			return DownloadEnd::Refused;
		case Failure::SignedOut:
			return DownloadEnd::SignedOut;
		case Failure::Network:
			return DownloadEnd::NoNetwork;
		default:
			return DownloadEnd::Failed;
		}
	default:
		return DownloadEnd::None;
	}
}

std::string_view FailureText(GameFilesDownload::Failure failure) noexcept
{
	using Failure = GameFilesDownload::Failure;
	switch (failure)
	{
	case Failure::Network:
		return "The site did not answer. Make sure that the computer is connected to the internet, then try again.";
	case Failure::List:
		return "The list of the game files from the site is not correct. Try again later.";
	case Failure::Check:
		return "A game file from the site did not pass its check. Try again.";
	case Failure::Store:
		return "The folder cannot keep the game files. Make space on the disk, or choose another folder.";
	default:
		return "The download of the game files stopped. Try again.";
	}
}

float ProgressFraction(const GameFilesDownload::Progress& progress) noexcept
{
	if (progress.bytesTotal == 0)
	{
		return progress.filesTotal == 0
		           ? 0.0f
		           : static_cast<float>(static_cast<double>(std::min(progress.filesDone, progress.filesTotal)) /
		                                static_cast<double>(progress.filesTotal));
	}
	return static_cast<float>(static_cast<double>(std::min(progress.bytesDone, progress.bytesTotal)) /
	                          static_cast<double>(progress.bytesTotal));
}

std::string ProgressText(const GameFilesDownload::Progress& progress)
{
	constexpr uint64_t k_Megabyte = 1024ULL * 1024ULL;
	return fmt::format("{} MB of {} MB, {} of {} files", progress.bytesDone / k_Megabyte,
	                   (progress.bytesTotal + k_Megabyte - 1) / k_Megabyte, progress.filesDone, progress.filesTotal);
}

std::string_view SignInFailureText(ecs::systems::LobbyErrorKind error) noexcept
{
	using Kind = ecs::systems::LobbyErrorKind;
	switch (error)
	{
	case Kind::InvalidName:
		return "The name of the account has 3 to 32 letters and digits.";
	case Kind::InvalidPassword:
		return "Type the password of the account.";
	case Kind::Refused:
	case Kind::NotLoggedIn:
		return "The name or the password is not correct.";
	case Kind::Network:
	case Kind::Tls:
	case Kind::Timeout:
		return "The site did not answer. Make sure that the computer is connected to the internet, then try again.";
	case Kind::RateLimited:
		return "The site got too many tries. Wait some minutes, then try again.";
	case Kind::ServerFault:
		return "The site has a problem. Try again later.";
	default:
		return "The sign-in did not work. Try again.";
	}
}

bool IsNoNetwork(ecs::systems::LobbyErrorKind error) noexcept
{
	using Kind = ecs::systems::LobbyErrorKind;
	return error == Kind::Network || error == Kind::Tls || error == Kind::Timeout;
}

bool FolderIsComplete(const GameFilesStoreInterface& store)
{
	const auto text = store.LoadRecord();
	const auto record = lobby_api::ParseGameFilesRecord(text);
	return record.has_value() &&
	       lobby_api::IsGameFolderComplete(*record, lobby_api::ParseGameFilesComplete(text),
	                                       [&store](std::string_view path) { return store.FileSize(path); });
}

Flow::Flow(std::filesystem::path folder, bool folderKept)
    : _folder(std::move(folder))
    , _folderKept(folderKept)
{
}

bool Flow::CanPlayWithNoNetwork() const noexcept
{
	return _noNetwork && _folderKept && _folderComplete && (_step == Step::SignIn || _step == Step::Failed);
}

void Flow::FolderComplete(bool complete)
{
	_folderComplete = complete;
}

void Flow::AfterSignIn()
{
	_noNetwork = false;
	_message.clear();
	_step = _folderKept ? Step::Downloading : Step::Folder;
}

void Flow::SessionResumed(bool signedIn, bool noNetwork)
{
	if (_step != Step::ResumingSession)
	{
		return;
	}
	if (signedIn)
	{
		AfterSignIn();
		return;
	}
	// With no kept session, the window asks for the name and the password, and shows no problem. When the site did not
	// answer, the window tells the player.
	_noNetwork = noNetwork;
	if (noNetwork)
	{
		_message = std::string(SignInFailureText(ecs::systems::LobbyErrorKind::Network));
	}
	_step = Step::SignIn;
}

void Flow::SignInSent()
{
	if (_step == Step::SignIn)
	{
		_noNetwork = false;
		_message.clear();
		_step = Step::SigningIn;
	}
}

void Flow::SignInDone(bool signedIn, std::string message, bool noNetwork)
{
	if (_step != Step::SigningIn)
	{
		return;
	}
	if (signedIn)
	{
		AfterSignIn();
		return;
	}
	_noNetwork = noNetwork;
	_message = std::move(message);
	_step = Step::SignIn;
}

void Flow::FolderChosen(std::filesystem::path folder)
{
	if (_step != Step::Folder || folder.empty())
	{
		return;
	}
	_folder = std::move(folder);
	_folderKept = true;
	_message.clear();
	_step = Step::Downloading;
}

void Flow::ChangeFolder()
{
	if (_step == Step::Failed || _step == Step::Refused || _step == Step::Downloading)
	{
		_noNetwork = false;
		_step = Step::Folder;
	}
}

void Flow::DownloadEnded(DownloadEnd end, std::string_view answer, std::string_view failureText)
{
	if (_step != Step::Downloading)
	{
		return;
	}
	switch (end)
	{
	case DownloadEnd::None:
		return;
	case DownloadEnd::Ready:
		_message.clear();
		_step = Step::Ready;
		return;
	case DownloadEnd::NoAccess:
		_message = std::string(k_NoAccessText);
		_step = Step::Refused;
		return;
	case DownloadEnd::Refused:
		_message = RefusalReason(answer);
		_step = Step::Refused;
		return;
	case DownloadEnd::SignedOut:
		_message = "The session ended. Sign in again.";
		_step = Step::SignIn;
		return;
	case DownloadEnd::NoNetwork:
		_noNetwork = true;
		_message = std::string(failureText);
		_step = Step::Failed;
		return;
	case DownloadEnd::Failed:
		_message = std::string(failureText);
		_step = Step::Failed;
		return;
	case DownloadEnd::Stopped:
		_message.clear();
		_step = Step::Folder;
		return;
	}
}

void Flow::Retry()
{
	if (_step == Step::Failed)
	{
		_noNetwork = false;
		_message.clear();
		_step = Step::Downloading;
	}
}

void Flow::SignInAgain()
{
	if (_step == Step::Refused || _step == Step::Failed || _step == Step::Folder)
	{
		_noNetwork = false;
		_step = Step::SignIn;
	}
}

void Flow::PlayWithNoNetwork()
{
	if (CanPlayWithNoNetwork())
	{
		_message.clear();
		_step = Step::Ready;
	}
}

void Flow::Quit()
{
	if (_step != Step::Ready)
	{
		_step = Step::Quit;
	}
}

} // namespace openblack::online::first_start
