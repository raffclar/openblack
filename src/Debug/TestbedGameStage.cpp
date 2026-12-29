/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TestbedGameStage.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <SDL_keycode.h>
#include <fmt/format.h>

#include "Common/MachineClock.h"
#include "Debug/TestbedMultiplayer.h"
#include "Debug/TestbedPingServer.h"
#include "Debug/TestbedScenarioRegistry.h"
#include "ECS/Systems/GatheringBoxSystemInterface.h"
#include "ECS/Systems/HandPressSystemInterface.h"
#include "ECS/Systems/LoadingScreenSystemInterface.h"
#include "ECS/Systems/TattooMenuSystemInterface.h"
#include "Game.h"
#include "Gui/EndGameBoxRules.h"
#include "Gui/GameInterface.h"
#include "Gui/OnlineMapTexts.h"
#include "Gui/TextDatabase.h"
#include "Locator.h"

namespace openblack::testbed_scenarios
{

bool TestbedGameStage::HasInterface() const
{
	return Locator::gameInterface::has_value();
}

const gui::TextDatabase* TestbedGameStage::GetTexts() const
{
	return HasInterface() ? &Locator::gameInterface::value().GetTexts() : nullptr;
}

std::string TestbedGameStage::OpenTattooMenu()
{
	if (!HasInterface() || !Locator::tattooMenuSystem::has_value())
	{
		return "failed: no menu";
	}
	// The menu opens on its Players page, and the tattoo editor over it, as the Edit Tattoo button of the page opens it
	auto& interface = Locator::gameInterface::value();
	interface.OpenMenu();
	interface.GetMenu().ShowPage(gui::GameMenu::Page::Players);
	Locator::tattooMenuSystem::value().Open();
	return Locator::tattooMenuSystem::value().IsOpen() ? "the tattoo editor shows its creature over the menu"
	                                                   : "failed: the editor did not open";
}

std::string TestbedGameStage::TattooEditorAsNetworkGame(bool asNetworkGame)
{
	if (!HasInterface())
	{
		return "failed: no interface";
	}
	Locator::gameInterface::value().SetTattooEditorAsNetworkGame(asNetworkGame);
	return asNetworkGame ? "OK warns about a change first" : "OK closes the editor";
}

std::string TestbedGameStage::OpenControlsBox(size_t row)
{
	if (!HasInterface())
	{
		return "failed: no menu";
	}
	auto& interface = Locator::gameInterface::value();
	interface.OpenMenu();
	auto& menu = interface.GetMenu();
	menu.ShowPage(gui::GameMenu::Page::Controls);
	const auto& list = menu.GetControls();
	for (int y = list.rect.min.y; y < list.rect.max.y; ++y)
	{
		if (list.ItemAt(y) == row)
		{
			const glm::ivec2 point {list.rect.Centre().x, y + 4};
			menu.MouseDown(point);
			menu.MouseUp(point);
			menu.DoubleClick(point);
			break;
		}
	}
	return menu.IsCapturing() ? fmt::format("the box asks for the new input of row {}", row) : "failed: no box";
}

void TestbedGameStage::OpenChat(std::u16string_view line)
{
	auto& controls = Locator::gameInterface::value().GetChatControls();
	controls.Open();
	controls.TextInput(std::u16string(line));
}

std::string TestbedGameStage::OpenChatWithFriends()
{
	auto& controls = Locator::gameInterface::value().GetChatControls();
	// Carol was seen now and is online. Dave was never seen and is not online. Eve is a person of the staff.
	constexpr chat::people::UserId k_Carol = 301;
	constexpr chat::people::UserId k_Dave = 302;
	constexpr chat::people::UserId k_Eve = 9999999;
	const std::vector<chat::people::FriendRecord> friends {{.user = k_Carol, .name = u"Carol"},
	                                                       {.user = k_Dave, .name = u"Dave"}};
	controls.SetFriendsOn(true);
	controls.SetFriends(friends);
	controls.AddOther(u"Eve", k_Eve);
	const std::vector seen {k_Carol};
	controls.UpdateOnline(seen, chat::people::k_OnlineClockStart + 1000);
	controls.Open();
	return "the chat opens with the friends Carol (online) and Dave, and Eve in the others";
}

std::string TestbedGameStage::PingServerSays(size_t value, std::u16string_view text)
{
	if (!Locator::gatheringBoxSystem::has_value())
	{
		return "failed: no gathering box";
	}
	// The testbed ping server stays for the run, so that the lines of the game go to the same mailbox
	auto& mailbox = _pingMailbox;
	auto& gathering = Locator::gatheringBoxSystem::value();
	if (mailbox == nullptr || !gathering.HasPingServer())
	{
		mailbox = std::make_shared<TestbedPingServer::Mailbox>();
		gathering.SetPingServer(std::make_unique<TestbedPingServer>(mailbox));
	}
	if (value == k_ChatAnnouncement)
	{
		// Each part of the text between the '|' marks is the name of one person of the staff
		gathering_box::UserId user = gathering_box::k_AdminUser + 1;
		size_t count = 0;
		for (size_t start = 0; start <= text.size(); ++user, ++count)
		{
			const auto end = std::min(text.find(u'|', start), text.size());
			mailbox->toGame.emplace_back(
			    online::PingServerInterface::Here {.user = user, .name = std::u16string(text.substr(start, end - start))});
			start = end + 1;
		}
		return fmt::format("the ping server announces {} lines", count);
	}
	mailbox->toGame.emplace_back(
	    online::PingServerInterface::Line {.user = gathering_box::k_AdminUser, .name = u"Staff", .text = std::u16string(text)});
	return fmt::format("the admin of the ping server says \"{}\"", gui::ToUtf8(text));
}

std::string TestbedGameStage::OpenMultiplayerBox(size_t stage)
{
	auto* game = Game::Instance();
	if (!HasInterface() || stage >= static_cast<size_t>(testbed_multiplayer::Stage::_Count))
	{
		return "failed: no interface";
	}
	auto maps = gui::ReadOnlineMapTexts();
	auto frontEnd = testbed_multiplayer::MakeDemoFrontEnd(static_cast<testbed_multiplayer::Stage>(stage), u"Alice",
	                                                      std::move(maps.localMaps), std::move(maps.conditionTemplate));
	if (!game->OpenMultiplayerFrontEnd(std::move(frontEnd)))
	{
		return "failed: no temple";
	}
	return fmt::format("the front end goes to stage {}", stage);
}

std::string TestbedGameStage::OpenMenuPage(size_t page, bool noSound)
{
	if (!HasInterface() || page >= static_cast<size_t>(gui::GameMenu::Page::_Count))
	{
		return "failed: no menu";
	}
	auto& interface = Locator::gameInterface::value();
	interface.OpenMenu();
	auto& menu = interface.GetMenu();
	if (noSound)
	{
		menu.SetSoundInstalled(false);
	}
	menu.ShowPage(static_cast<gui::GameMenu::Page>(page));
	return fmt::format("the menu shows page {}{}", page, noSound ? " as with no sound" : "");
}

std::string TestbedGameStage::PressMenuKey(size_t key, bool shift)
{
	if (!HasInterface() || !Locator::gameInterface::value().GetMenu().IsOpen())
	{
		return "failed: the menu is not open";
	}
	auto& menu = Locator::gameInterface::value().GetMenu();
	const auto action = static_cast<int>(key) == SDLK_ESCAPE ? menu.Escape() : menu.KeyDown(static_cast<int>(key), shift);
	if (action == gui::GameMenu::Action::Continue)
	{
		menu.Close();
	}
	return fmt::format("key {}{} pressed", key, shift ? " with Shift" : "");
}

std::string TestbedGameStage::OpenSkirmishMenu(bool askLeave)
{
	auto& interface = Locator::gameInterface::value();
	auto& menu = interface.GetMenu();
	menu.SetSkirmish(true);
	interface.OpenMenu();
	if (!askLeave)
	{
		return "the main menu of a skirmish opens";
	}
	// A click on Leave Skirmish Game: the menu asks whether to leave
	const auto controls = menu.GetNamedControls();
	const auto leave = std::ranges::find_if(controls, [&interface](const gui::Dialog::NamedControl& control) {
		return control.name == interface.GetTexts().Get("HELP_TEXT_DIALOG_ADDITION_170");
	});
	if (leave != controls.end())
	{
		const auto middle = (leave->rect.min + leave->rect.max) / 2;
		menu.MouseDown(middle);
		[[maybe_unused]] const auto action = menu.MouseUp(middle);
	}
	return fmt::format("the main menu of a skirmish {}", menu.IsAskingToQuit() ? "asks to leave the skirmish" : "did not ask");
}

std::string TestbedGameStage::OpenSkirmishBox(bool selectSecond)
{
	auto* game = Game::Instance();
	// The box holds the game, so that the clock of the scenario stops while the box is up
	const bool opened = game->OpenSkirmishBoxOverGame();
	if (opened && selectSecond)
	{
		Locator::gameInterface::value().GetSkirmishBox().Select(1);
	}
	return opened ? fmt::format("the box shows {} lands", game->GetSkirmishLands().size()) : "failed";
}

std::string TestbedGameStage::OpenEndBox(size_t value)
{
	auto* game = Game::Instance();
	if (value == 3)
	{
		Locator::gameInterface::value().GetMenu().SetNetworkGame(true);
		Locator::gameInterface::value().OpenMenu();
		return "the main menu of a network game opens";
	}
	if (value == 0)
	{
		game->AskToLeaveNetworkGame();
		return "the question to leave opens";
	}
	if (value == k_EndBoxPlayerLeft)
	{
		Locator::gameInterface::value().ShowPlayerLeft(u"Carol");
		return "the box that tells that Carol left opens";
	}
	if (value == k_EndBoxConnectionLost)
	{
		Locator::gameInterface::value().ShowConnectionLost();
		return "the box that tells that the connection is lost opens";
	}
	if (value == k_EndBoxLeave)
	{
		// A click on the button of the end box, in the space of the dialog
		auto& interface = Locator::gameInterface::value();
		auto& box = interface.GetEndGameBox();
		const auto leave = interface.GetTexts().Get("HELP_TEXT_DIALOG_LEAVE_GAME");
		const auto controls = box.GetNamedControls();
		const auto button = std::ranges::find_if(controls, [leave](const auto& control) { return control.name == leave; });
		if (button == controls.end())
		{
			return "the end box shows no Leave Game";
		}
		const auto middle = (button->rect.min + button->rect.max) / 2;
		box.MouseDown(middle);
		box.MouseUp(middle);
		return "Leave Game is pressed";
	}
	if (value == k_EndBoxServerSilence)
	{
		Locator::gameInterface::value().StageServerSilence(machine_clock::Ticks());
		return "the red text of a silence of the game server shows and counts up";
	}
	if (value >= 4)
	{
		const auto notches = static_cast<int>(value) - 3;
		const bool moved = Locator::gameInterface::value().GetEndGameBox().ScrollGodWindow(notches);
		return fmt::format("the window of gods {} {} notches on", moved ? "scrolls" : "does not scroll", notches);
	}
	const bool statistics = value == k_EndBoxStatistics;
	const bool opened = Locator::gameInterface::value().GetEndGameBox().OpenTab(statistics ? end_game_box::Tab::Statistics
	                                                                                       : end_game_box::Tab::Conditions);
	return fmt::format("the tab of the {} {}", statistics ? "statistics" : "winning conditions",
	                   opened ? "opens its box" : "does not open");
}

std::string TestbedGameStage::ShowCustomMusicControls(size_t value)
{
	auto& controls = Locator::gameInterface::value().GetMusicControls();
	if (value == k_PressMusicButton)
	{
		controls.PressMusicButton();
	}
	else
	{
		controls.ShowControls(value >= 1, value >= 2);
	}
	return fmt::format("buttons {}, play list {}, the controls {}", controls.GetPanel().controlsShown ? "shown" : "hidden",
	                   controls.GetPanel().playListShown ? "shown" : "hidden", controls.IsActive() ? "show" : "hide now");
}

void TestbedGameStage::MakePlayersSymbols(std::optional<uint32_t> symbol)
{
	if (auto* game = Game::Instance(); game != nullptr)
	{
		game->MakePlayersSymbols(symbol);
	}
}

void TestbedGameStage::SetDemoRoundTrip(std::optional<uint64_t> microseconds)
{
	if (auto* game = Game::Instance(); game != nullptr)
	{
		game->SetDemoRoundTrip(microseconds);
	}
}

void TestbedGameStage::SetMousePosition(glm::ivec2 position)
{
	Locator::handPressSystem::value().MovePointer(position);
}

bool TestbedGameStage::RequestJoinOnline()
{
	auto* game = Game::Instance();
	if (game == nullptr)
	{
		return false;
	}
	game->RequestJoinOnline();
	return true;
}

void TestbedGameStage::PlayLogoEffect()
{
	if (Locator::loadingScreenSystem::has_value())
	{
		Locator::loadingScreenSystem::value().PlayLogoEffect();
	}
}

bool TestbedGameStage::ContinueFromExitSave()
{
	auto* game = Game::Instance();
	return game != nullptr && game->ContinueFromExitSave();
}

void TestbedGameStage::RequestQuit()
{
	if (auto* game = Game::Instance(); game != nullptr)
	{
		game->RequestQuit();
	}
}

std::optional<bool> TestbedGameStage::IsHandShown() const
{
	const auto* game = Game::Instance();
	return game != nullptr ? std::optional(game->IsHandDrawn()) : std::nullopt;
}

std::optional<bool> TestbedGameStage::IsHandToolTipShown() const
{
	if (!Locator::gameInterface::has_value())
	{
		return std::nullopt;
	}
	return Locator::gameInterface::value().GetToolTips().GetShown().has_value();
}

void TestbedGameStage::CloseBoxes()
{
	if (Locator::gameInterface::has_value())
	{
		Locator::gameInterface::value().CloseBoxesForScenario();
	}
}

void TestbedGameStage::ReportChecks(checks::Report report, bool quit)
{
	auto* game = Game::Instance();
	if (game == nullptr)
	{
		return;
	}
	if (quit)
	{
		// The lines go to the console too, where a tool that runs the game reads them
		for (const auto& line : report.lines)
		{
			fmt::print("{}\n", line);
		}
		game->SetExitCode(checks::ExitCodeOf(report.verdict));
		game->RequestQuit();
	}
	game->SetScenarioChecks(std::move(report));
}

} // namespace openblack::testbed_scenarios
