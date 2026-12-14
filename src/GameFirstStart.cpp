/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstring>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include <SDL.h>
#include <spdlog/spdlog.h>

#include "Common/PlayerProfiles.h"
#include "Debug/DebugGuiInterface.h"
#include "ECS/Systems/ComputerSettingsSystemInterface.h"
#include "ECS/Systems/LoadingScreenSystemInterface.h"
#include "ECS/Systems/LobbyClientSystemInterface.h"
#include "EngineConfig.h"
#include "Game.h"
#include "Gui/FirstStartWindow.h"
#include "Input/WindowPointer.h"
#include "Locator.h"
#include "Online/FirstStartRules.h"
#include "Online/GameFilesDownload.h"
#include "Online/GameFilesStore.h"
#include "Online/HttpClientInterface.h"
#include "StartupBoxFrames.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack;

namespace
{

namespace rules = online::first_start;
namespace window = gui::first_start;
using rules::Step;

/// The wait between two frames of the window, so that the window does not use a whole core of the processor
constexpr uint32_t k_FrameWaitMs = 15;

std::string Utf8Of(const std::filesystem::path& path)
{
	const auto text = path.u8string();
	return {text.begin(), text.end()};
}

std::filesystem::path PathOfUtf8(std::string_view text)
{
	return {std::u8string(text.begin(), text.end())};
}

/// Copies the text into the field, cut to the size of the field
template <size_t N>
void Fill(std::array<char, N>& field, std::string_view text)
{
	field.fill('\0');
	std::copy_n(text.begin(), std::min(text.size(), N - 1), field.begin());
}

std::string_view TextOf(const char* field)
{
	return {field, std::strlen(field)};
}

/// The address of the site with no "/" at the end
std::string SiteOf(std::string origin)
{
	while (!origin.empty() && origin.back() == '/')
	{
		origin.pop_back();
	}
	return origin;
}

} // namespace

std::optional<std::filesystem::path> Game::RunFirstStartWindow()
{
	auto& config = Locator::config::value();
	auto& settings = Locator::computerSettingsSystem::value();
	const auto profiles = ProfileStore();
	std::error_code error;
	const auto working = std::filesystem::current_path(error);
	const auto kept = settings.GetSettings().gameFilesFolder;
	rules::Flow flow(kept.has_value() ? PathOfUtf8(*kept) : rules::DefaultFolder(profiles.folder, working), kept.has_value());
	window::Fields fields;
	Fill(fields.folder, Utf8Of(flow.GetFolder()));
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "No folder of the game: the first-start window gets the game files from {}",
	                   config.lobbyOrigin.value_or(std::string()));

	// The web clients and the lobby client of the window. The refresh token of a sign-in stays in its store, so that the
	// lobby client of the game continues the session.
	InitializeFirstStartOnline(profiles);
	auto& http = Locator::httpClient::value();
	auto& lobby = Locator::lobbyClient::value();
	std::unique_ptr<online::GameFilesStore> store;
	std::unique_ptr<online::GameFilesDownload> download;
	std::filesystem::path downloadFolder;
	bool downloadRunning = false;

	lobby.ResumeSession(
	    [&flow](auto&& result) { flow.SessionResumed(result.Ok(), !result.Ok() && rules::IsNoNetwork(result.error.kind)); });

	// The window checks if the folder is complete at the start, when the folder changes and after each download. A
	// download that does not end removes the mark of a complete folder. The check reads no bytes of the files.
	const auto checkFolder = [&flow]() {
		flow.FolderComplete(rules::FolderIsComplete(online::GameFilesStore(flow.GetFolder())));
	};
	checkFolder();

	const auto stopDownload = [&]() {
		if (download != nullptr && downloadRunning)
		{
			download->Stop();
		}
		downloadRunning = false;
	};

	SDL_StartTextInput();
	StartupBoxFrames boxFrames(config.numFramesToSimulate);
	while (!flow.IsDone() && !_quitRequested)
	{
		if (boxFrames.Step())
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The run stops in the first-start window after {} frames",
			                   boxFrames.FrameLimit());
			flow.Quit();
			break;
		}
		SDL_Event event;
		while (SDL_PollEvent(&event) != 0)
		{
			input::PointWindowEvent(event);
			if (event.type == SDL_QUIT)
			{
				flow.Quit();
			}
			else
			{
				Locator::debugGui::value().ProcessContentEvent(event);
			}
		}
		http.Poll();
		lobby.Update();

		if (flow.GetStep() == Step::Downloading)
		{
			// A long download asks for a new access token before the old one stops
			static_cast<void>(lobby.AccessTokenFor(rules::k_TokenMargin));
			if (!downloadRunning)
			{
				if (download == nullptr || downloadFolder != flow.GetFolder())
				{
					download.reset();
					downloadFolder = flow.GetFolder();
					store = std::make_unique<online::GameFilesStore>(downloadFolder);
					download = std::make_unique<online::GameFilesDownload>(
					    http, *store, SiteOf(config.lobbyOrigin.value_or(std::string())),
					    [&lobby]() { return lobby.AccessTokenFor(rules::k_TokenMargin); });
				}
				download->Start();
				downloadRunning = true;
			}
			else if (const auto end = rules::DownloadEndOf(download->GetState(), download->GetFailure());
			         end != rules::DownloadEnd::None)
			{
				downloadRunning = false;
				if (end != rules::DownloadEnd::Ready)
				{
					SPDLOG_LOGGER_WARN(spdlog::get("game"), "The download of the game files stopped: failure {}",
					                   static_cast<int>(download->GetFailure()));
				}
				checkFolder();
				flow.DownloadEnded(end, download->GetRefusal(), rules::FailureText(download->GetFailure()));
			}
		}

		auto action = window::Action::None;
		const auto account = lobby.GetAccount();
		const auto progress = download != nullptr ? download->GetProgress() : online::GameFilesDownload::Progress {};
		Locator::loadingScreenSystem::value().PresentStartupFrame([&](glm::u16vec2 size) {
			Locator::debugGui::value().LoopWith([&]() {
				action = window::Draw({.flow = flow,
				                       .progress = progress,
				                       .account = account.has_value() ? std::string_view {account->name} : std::string_view {},
				                       .size = size},
				                      fields);
			});
			Locator::debugGui::value().Draw();
		});

		switch (action)
		{
		case window::Action::None:
			break;
		case window::Action::SignIn:
			flow.SignInSent();
			lobby.Login(
			    std::string(TextOf(fields.name.data())), std::string(TextOf(fields.password.data())), [&flow](auto&& result) {
				    flow.SignInDone(result.Ok(),
				                    result.Ok() ? std::string() : std::string(rules::SignInFailureText(result.error.kind)),
				                    !result.Ok() && rules::IsNoNetwork(result.error.kind));
			    });
			// The window keeps the password no longer than it needs it
			fields.password.fill('\0');
			break;
		case window::Action::ChooseFolder:
		{
			auto folder = PathOfUtf8(TextOf(fields.folder.data()));
			if (!folder.empty() && folder.is_relative())
			{
				folder = working / folder;
			}
			flow.FolderChosen(folder.lexically_normal());
			if (flow.GetStep() == Step::Downloading)
			{
				// The next start uses the same folder with no question
				settings.Keep({.gameFilesFolder = Utf8Of(flow.GetFolder())});
				Fill(fields.folder, Utf8Of(flow.GetFolder()));
				checkFolder();
			}
			break;
		}
		case window::Action::ChangeFolder:
			stopDownload();
			flow.ChangeFolder();
			break;
		case window::Action::Retry:
			flow.Retry();
			break;
		case window::Action::SignInAgain:
			// A new sign-in replaces the session of the other account
			stopDownload();
			flow.SignInAgain();
			break;
		case window::Action::Stop:
			stopDownload();
			flow.DownloadEnded(rules::DownloadEnd::Stopped, "", "");
			checkFolder();
			break;
		case window::Action::PlayWithNoNetwork:
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The site did not answer: the game starts on the complete folder {}",
			                   player_profiles::PathForLog(flow.GetFolder()));
			flow.PlayWithNoNetwork();
			break;
		case window::Action::Quit:
			flow.Quit();
			break;
		}
		SDL_Delay(k_FrameWaitMs);
	}
	SDL_StopTextInput();

	// The download uses the web client, thus it goes first
	stopDownload();
	download.reset();
	store.reset();
	ResetFirstStartOnline();

	if (flow.GetStep() != Step::Ready)
	{
		RequestQuit();
		return std::nullopt;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The first-start window has all the game files in {}",
	                   player_profiles::PathForLog(flow.GetFolder()));
	return flow.GetFolder();
}
