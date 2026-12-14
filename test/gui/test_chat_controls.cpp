/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include <SDL_keycode.h>
#include <gtest/gtest.h>

#include "FakeGameFont.h"
#include "Gui/ChatControls.h"
#include "Gui/ChatControlsRules.h"

using namespace openblack;
using namespace openblack::gui;
namespace rules = openblack::gui::chat_controls;

TEST(ChatControlsRules, ThePlayerListIsAsHighAsItsItemsUpToHalfOfTheScreen)
{
	EXPECT_EQ(rules::PlayerListRect(800, 600, 0).min, glm::ivec2(670, 20));
	EXPECT_EQ(rules::PlayerListRect(800, 600, 0).Height(), 10);
	EXPECT_EQ(rules::PlayerListRect(800, 600, 40).Height(), 48);
	EXPECT_EQ(rules::PlayerListRect(800, 600, 1000).Height(), 300);
}

TEST(ChatControlsRules, TheQuickListIsAtMost520Wide)
{
	EXPECT_EQ(rules::QuickListRect(800, 600).min, glm::ivec2(280, 20));
	EXPECT_EQ(rules::QuickListRect(800, 600).Height(), 300);
	// A narrow screen keeps 50 units at the left
	EXPECT_EQ(rules::QuickListRect(500, 400).min, glm::ivec2(50, 20));
	EXPECT_EQ(rules::QuickListRect(570, 400).min, glm::ivec2(50, 20));
	EXPECT_EQ(rules::QuickListRect(571, 400).min, glm::ivec2(51, 20));
}

TEST(ChatControlsRules, TheLineIsAtTheLeftOfTheSendButton)
{
	const auto edit = rules::EditRect(800, 90);
	EXPECT_EQ(edit.min, glm::ivec2(690, 0));
	EXPECT_EQ(edit.max, glm::ivec2(780, 20));
	EXPECT_EQ(rules::QuickButtonRect(edit).min, glm::ivec2(670, 0));
	EXPECT_EQ(rules::CornerButtonRect(800).min, glm::ivec2(780, 0));
}

TEST(ChatControlsRules, ThePicturesComeFromTheCellsOfTheButtons)
{
	const auto speech = rules::PictureOf(rules::Look::Speech, false);
	EXPECT_FLOAT_EQ(speech.uvMin.x, 0.125f + (1.0f / 512.0f));
	EXPECT_FLOAT_EQ(speech.uvMin.y, 0.25f + (1.0f / 512.0f));
	EXPECT_FLOAT_EQ(speech.uvMax.x - speech.uvMin.x, 0.1875f - (1.0f / 256.0f));
	EXPECT_FLOAT_EQ(rules::PictureOf(rules::Look::Speech, true).uvMin.x, 0.5f + (1.0f / 512.0f));
	EXPECT_FLOAT_EQ(rules::PictureOf(rules::Look::NoSpeech, false).uvMin.x, 0.3125f + (1.0f / 512.0f));
	EXPECT_FLOAT_EQ(rules::PictureOf(rules::Look::ExclaimArrow, true).uvMin.y, 0.4375f + (1.0f / 512.0f));
	EXPECT_EQ(rules::SendLook(true), rules::Look::NoSpeech);
	EXPECT_EQ(rules::SendLook(false), rules::Look::RightArrow);
	EXPECT_EQ(rules::OpenLook(true), rules::Look::ExclaimArrow);
	EXPECT_EQ(rules::OpenLook(false), rules::Look::Speech);
}

TEST(ChatControlsRules, TheControlsShowInANetworkGameUntilTheCreatureIsInTheHand)
{
	rules::ShowFacts facts {.connected = true, .singlePlayer = false, .inGame = true};
	EXPECT_TRUE(rules::ShowsNext(true, facts));
	EXPECT_FALSE(rules::ShowsNext(false, facts));
	facts.creatureInteracting = true;
	EXPECT_FALSE(rules::ShowsNext(true, facts));
	facts.creatureInteracting = false;
	// The button stays away after the creature leaves the hand, until a message comes in
	EXPECT_FALSE(rules::ShowsNext(false, facts));
	facts.incoming = true;
	EXPECT_TRUE(rules::ShowsNext(false, facts));
}

TEST(ChatControlsRules, AGameOfOnePlayerShowsTheControlsOnlyWithMusicOrAnOpenChat)
{
	rules::ShowFacts facts {.connected = true, .singlePlayer = true, .inGame = true};
	EXPECT_FALSE(rules::ShowsNext(true, facts));
	facts.music = true;
	EXPECT_TRUE(rules::ShowsNext(false, facts));
	facts.music = false;
	facts.open = true;
	EXPECT_TRUE(rules::ShowsNext(false, facts));
	// Out of the world, nothing changes after the first rule
	facts = {.connected = false, .singlePlayer = false, .inGame = false, .open = true};
	EXPECT_FALSE(rules::ShowsNext(true, facts));
	facts.connected = true;
	EXPECT_TRUE(rules::ShowsNext(true, facts));
	EXPECT_FALSE(rules::ShowsNext(false, facts));
}

TEST(ChatControlsRules, TheChatClosesOnlyWhenALiveNetworkGameEnds)
{
	EXPECT_TRUE(rules::NetworkGameEnded(true, false));
	EXPECT_FALSE(rules::NetworkGameEnded(true, true));
	EXPECT_FALSE(rules::NetworkGameEnded(false, true));
	EXPECT_FALSE(rules::NetworkGameEnded(false, false));
}

TEST(ChatControlsRules, APlayerGoesHalfOfTheWayToWhite)
{
	EXPECT_EQ(rules::PlayerColour(0xFFFF0000u), 0x00FF7F7Fu);
	EXPECT_EQ(rules::PlayerColour(0xFF000000u), 0x007F7F7Fu);
	EXPECT_EQ(rules::PlayerColour(0x00204060u), 0x008F9FAFu);
}

namespace
{
struct ChatFixture: public ::testing::Test
{
	GameFont font = test::LoadFont();
	ChatControls chat {font, nullptr};
	rules::ShowFacts network {.connected = true, .singlePlayer = false, .inGame = true};
	static constexpr glm::ivec2 k_OpenButton {790, 10};
	/// The first row of the quick chat list
	static constexpr glm::ivec2 k_FirstTaunt {500, 25};

	ChatFixture()
	{
		chat.SetTexts({.taunts = {u"AB", u"BA", u"W"},
		               .players = u"A",
		               .friends = u"F",
		               .others = u"O",
		               .makeFriends = u"Make",
		               .makeNotFriends = u"Unmake"});
		chat.SetPlayers({{.slot = PlayerNames::PLAYER_THREE, .name = u"B", .selected = false},
		                 {.slot = PlayerNames::PLAYER_TWO, .name = u"A", .selected = false}});
	}

	bool Update(bool onlyShift = false)
	{
		network.open = chat.IsOpen();
		return chat.Update({.show = network, .otherBox = false, .onlyShift = onlyShift, .layoutSize = {800, 600}});
	}

	void Click(glm::ivec2 point)
	{
		chat.MouseMove(point);
		chat.MouseDown(point);
		chat.MouseUp(point, false, false, false);
	}
};
} // namespace

TEST_F(ChatFixture, TheSpeechButtonComesOnInANetworkGame)
{
	EXPECT_TRUE(Update());
	EXPECT_TRUE(chat.IsActive());
	EXPECT_FALSE(chat.IsOpen());
	EXPECT_FALSE(Update());
	// Another box over the world hides the controls
	EXPECT_FALSE(chat.Update({.show = network, .otherBox = true, .onlyShift = false, .layoutSize = {800, 600}}));
	EXPECT_FALSE(chat.IsActive());
}

TEST_F(ChatFixture, AClickOnTheSpeechButtonOpensTheLine)
{
	Update();
	Click(k_OpenButton);
	EXPECT_TRUE(chat.IsOpen());
	Update();
	EXPECT_TRUE(chat.WantsKeys(false));
	EXPECT_FALSE(chat.WantsKeys(true));
}

TEST_F(ChatFixture, ReturnSendsTheLineAndTheChatStaysOpen)
{
	Update();
	Click(k_OpenButton);
	Update();
	chat.TextInput(u"AB");
	EXPECT_EQ(chat.GetLine(), u"AB");
	EXPECT_TRUE(chat.KeyDown(SDLK_RETURN, false));
	const auto sent = chat.TakeSent();
	ASSERT_EQ(sent.size(), 1);
	EXPECT_EQ(sent[0].line, u"AB");
	EXPECT_FALSE(sent[0].taunt.has_value());
	EXPECT_TRUE(chat.IsOpen());
	EXPECT_TRUE(chat.GetLine().empty());
	// The line loses the focus
	Update();
	EXPECT_FALSE(chat.WantsKeys(false));
	EXPECT_TRUE(chat.TakeSent().empty());
}

TEST_F(ChatFixture, ReturnOnAnEmptyLineClosesTheChat)
{
	Update();
	Click(k_OpenButton);
	Update();
	chat.KeyDown(SDLK_RETURN, false);
	EXPECT_FALSE(chat.IsOpen());
	EXPECT_TRUE(chat.TakeSent().empty());
}

TEST_F(ChatFixture, EscapeClosesTheChat)
{
	Update();
	Click(k_OpenButton);
	Update();
	chat.TextInput(u"A");
	EXPECT_TRUE(chat.KeyDown(SDLK_ESCAPE, false));
	EXPECT_FALSE(chat.IsOpen());
	EXPECT_TRUE(chat.TakeSent().empty());
}

TEST_F(ChatFixture, WithShiftThePressOnTheSpeechButtonSendsATauntAndCloses)
{
	Update(true);
	chat.MouseMove(k_OpenButton);
	chat.MouseDown(k_OpenButton);
	EXPECT_TRUE(chat.IsOpen());
	EXPECT_TRUE(chat.IsQuickChatOpen());
	chat.MouseMove(k_FirstTaunt);
	Update(true);
	// The line shows the taunt under the pointer
	EXPECT_EQ(chat.GetLine(), u"AB");
	chat.MouseUp(k_FirstTaunt, false, false, false);
	const auto sent = chat.TakeSent();
	ASSERT_EQ(sent.size(), 1);
	EXPECT_EQ(sent[0].taunt, 0u);
	EXPECT_FALSE(chat.IsOpen());
	EXPECT_FALSE(chat.IsQuickChatOpen());
}

TEST_F(ChatFixture, AtFirstALineGoesToAllOfThePlayers)
{
	const auto recipients = chat.Recipients();
	EXPECT_EQ(recipients, (std::vector<PlayerNames> {PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE}));
	// The list is in the order of the god slots
	ASSERT_EQ(chat.GetPeople().players.people.size(), 2);
	EXPECT_EQ(chat.GetPeople().players.people[0].slot, PlayerNames::PLAYER_TWO);
}

namespace
{
/// The name of the friend button, when it shows
std::optional<std::u16string> FriendButtonName(const std::vector<Dialog::NamedControl>& controls)
{
	const auto found = std::ranges::find_if(
	    controls, [](const auto& control) { return control.name == u"Make" || control.name == u"Unmake"; });
	return found != controls.end() ? std::optional(found->name) : std::nullopt;
}

/// The centre of the friend button, when it shows
std::optional<glm::ivec2> FriendButtonCentre(const std::vector<Dialog::NamedControl>& controls)
{
	const auto found = std::ranges::find_if(
	    controls, [](const auto& control) { return control.name == u"Make" || control.name == u"Unmake"; });
	return found != controls.end() ? std::optional((found->rect.min + found->rect.max) / 2) : std::nullopt;
}
} // namespace

TEST_F(ChatFixture, TheFriendButtonShowsOnlyWithTheFriendsOn)
{
	Update();
	Click(k_OpenButton);
	Update();
	// Both players are selected at first, and neither is a friend
	EXPECT_FALSE(FriendButtonName(chat.GetNamedControls()).has_value());
	chat.SetFriendsOn(true);
	Update();
	EXPECT_EQ(FriendButtonName(chat.GetNamedControls()), u"Make");
}

TEST_F(ChatFixture, TheFriendButtonMakesTheSelectedPlayersFriends)
{
	chat.SetPlayers({{.slot = PlayerNames::PLAYER_THREE, .user = 30u, .name = u"B"},
	                 {.slot = PlayerNames::PLAYER_TWO, .user = 20u, .name = u"A"}});
	chat.SetFriends(std::vector<openblack::chat::people::FriendRecord> {{.user = 7, .name = u"Old"}});
	chat.SetFriendsOn(true);
	Update();
	Click(k_OpenButton);
	Update();
	const auto centre = FriendButtonCentre(chat.GetNamedControls());
	ASSERT_TRUE(centre.has_value());
	Click(*centre);
	const auto kept = chat.TakeChangedFriends();
	ASSERT_TRUE(kept.has_value());
	// Each new friend goes to the top: the second player in the list comes first
	EXPECT_EQ(*kept, (std::vector<openblack::chat::people::FriendRecord> {
	                     {.user = 30, .name = u"B"}, {.user = 20, .name = u"A"}, {.user = 7, .name = u"Old"}}));
	EXPECT_FALSE(chat.TakeChangedFriends().has_value());
	// The players stay selected, and now they are friends
	Update();
	EXPECT_EQ(FriendButtonName(chat.GetNamedControls()), u"Unmake");
}

TEST_F(ChatFixture, TheChatOfANetworkGameClosesWhenTheGameEnds)
{
	chat.FollowNetworkGame(true);
	Update();
	Click(k_OpenButton);
	Update();
	chat.TextInput(u"AB");
	chat.KeyDown(SDLK_RETURN, false);
	chat.TextInput(u"BA");
	ASSERT_TRUE(chat.IsOpen());
	// The player leaves the game with the chat open: the next game alone shows no chat and no speech button
	chat.FollowNetworkGame(false);
	EXPECT_FALSE(chat.IsOpen());
	EXPECT_FALSE(chat.IsQuickChatOpen());
	EXPECT_TRUE(chat.GetLine().empty());
	EXPECT_TRUE(chat.TakeSent().empty());
	const rules::ShowFacts alone {.connected = true, .singlePlayer = true, .inGame = true, .open = chat.IsOpen()};
	chat.Update({.show = alone, .otherBox = false, .onlyShift = false, .layoutSize = {800, 600}});
	EXPECT_FALSE(chat.IsActive());
	EXPECT_TRUE(chat.GetNamedControls().empty());
}

TEST_F(ChatFixture, AChatThatOpensInAGameAloneStaysOpen)
{
	chat.FollowNetworkGame(false);
	chat.Open();
	chat.FollowNetworkGame(false);
	EXPECT_TRUE(chat.IsOpen());
}

TEST(ChatControlsRules, TheTalkKeyDoesNothingWhileAScriptHoldsTheCinemaBars)
{
	EXPECT_TRUE(rules::TalkOpensChat(false));
	EXPECT_FALSE(rules::TalkOpensChat(true));
}

TEST_F(ChatFixture, TheTalkKeyOpensTheLineAndTheChatClosesAfterItSends)
{
	Update();
	chat.Talk();
	EXPECT_TRUE(chat.IsOpen());
	Update();
	EXPECT_TRUE(chat.WantsKeys(false));
	chat.TextInput(u"AB");
	EXPECT_TRUE(chat.KeyDown(SDLK_RETURN, false));
	const auto sent = chat.TakeSent();
	ASSERT_EQ(sent.size(), 1);
	EXPECT_EQ(sent[0].line, u"AB");
	EXPECT_FALSE(chat.IsOpen());
}

TEST_F(ChatFixture, TheTalkKeyEmptiesTheLineOfAnOpenChat)
{
	Update();
	Click(k_OpenButton);
	Update();
	chat.TextInput(u"A");
	chat.Talk();
	EXPECT_TRUE(chat.GetLine().empty());
	EXPECT_TRUE(chat.IsOpen());
}

TEST_F(ChatFixture, TheTalkKeyOpensTheLineInAGameAlone)
{
	chat.FollowNetworkGame(false);
	network.connected = true;
	network.singlePlayer = true;
	chat.Talk();
	Update();
	EXPECT_TRUE(chat.IsActive());
	EXPECT_TRUE(chat.IsOpen());
}

TEST(ChatControlsRules, TheWorldDoesNotShowInAVideoOrInTheTemple)
{
	EXPECT_TRUE(rules::InWorld(false, false));
	EXPECT_FALSE(rules::InWorld(true, false));
	EXPECT_FALSE(rules::InWorld(false, true));
	EXPECT_FALSE(rules::InWorld(true, true));
}

TEST_F(ChatFixture, TheOpenChatGoesInTheTempleAndComesBackOpen)
{
	Update();
	Click(k_OpenButton);
	Update();
	ASSERT_TRUE(chat.IsOpen());
	ASSERT_TRUE(chat.IsActive());
	// In the temple the controls do not show and take no pointer and no keys
	network.inGame = rules::InWorld(false, true);
	Update();
	EXPECT_FALSE(chat.IsActive());
	EXPECT_FALSE(chat.WantsMouse(false));
	EXPECT_FALSE(chat.WantsKeys(false));
	EXPECT_TRUE(chat.IsOpen());
	// Out of the temple the chat shows again, still open
	network.inGame = rules::InWorld(false, false);
	EXPECT_TRUE(Update());
	EXPECT_TRUE(chat.IsActive());
	EXPECT_TRUE(chat.IsOpen());
}
