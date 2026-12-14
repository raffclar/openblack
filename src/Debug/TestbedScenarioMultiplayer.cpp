/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed scenarios of the multiplayer front end: each box over the temple's future room, with the demonstration
// lobby, which has no network

#include <array>
#include <string_view>
#include <vector>

#include "TestbedMultiplayer.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{

/// The lines of a land script that switch the computer mind of player two on and then off: the player stays a computer
/// player with no mind that plays
constexpr std::string_view k_StoppedComputerGod = R"(TOGGLE_COMPUTER_PLAYER("PLAYER_TWO", 1)
TOGGLE_COMPUTER_PLAYER("PLAYER_TWO", 0)
)";

/// The lines of a land that give player two a temple, and then a computer mind that has nothing to do
constexpr std::string_view k_ComputerGodAtCitadel = R"(CREATE_CITADEL("0.0,-90.0", 0, "PLAYER_TWO", 5690, 1000)
TOGGLE_COMPUTER_PLAYER("PLAYER_TWO", 1)
)";

struct BoxScenario
{
	std::string_view id;
	std::string_view name;
	testbed_multiplayer::Stage stage;
	std::string_view description;
	std::string_view expected;
};

} // namespace

void testbed_scenarios::AddMultiplayerFrontEndScenarios(std::vector<Scenario>& all)
{
	using Kind = Command::Kind;
	using Stage = testbed_multiplayer::Stage;
	const std::array<BoxScenario, 44> boxes = {{
	    {"multiplayer.choose_connection", "The multiplayer front end: choose a connection", Stage::ChooseConnection,
	     "The multiplayer front end opens with the demonstration lobby. The player goes straight into the temple's "
	     "future room.",
	     "The box \"Choose a connection from the list below.\" shows over the future room, which turns slowly behind "
	     "it. The room's words do not show. The list has \"1.Local Area Network\" and \"2. demo.invalid (default)\", the "
	     "second picked. Back is at the bottom left, Next at the bottom right."},
	    {"multiplayer.find_games", "The multiplayer front end: find games", Stage::FindGames,
	     "The front end goes past the connections' box.",
	     "The box \"Find Black & White games.\" has two round check boxes: \"On your Local Network\" above and \"On "
	     "the Internet\" below, the second ticked. A click on one takes the tick from the other."},
	    {"multiplayer.login", "The multiplayer front end: login", Stage::Login,
	     "The front end goes to the login box of the internet.",
	     "The box \"Login to Black & White online.\" has \"User Name:\" and \"Password:\" at the left of their boxes. "
	     "The name's box has the keyboard. The password shows a # for each character. Each box takes 32 characters."},
	    {"multiplayer.game_list", "The multiplayer front end: the game list", Stage::GameList,
	     "The player logs in as Alice, and the first game of the list is picked.",
	     "The box \"Find/Create a game on the Internet.\" lists \"Bob's game (2/4)\", \"Fun (1/2) - PLAYING\", \"Test "
	     "(1/4) (Wrong Version)\", \"Clan war (3/4)(Needs Password)-Locked\", \"Thirty-two gods (32/32)\" and \"Full "
	     "game (2/2)\". The "
	     "players of Bob's game show at the right. \"Join game\" is at the bottom right. Click no game: the help "
	     "shows, and the second box reads \"Game Name Filter:\"."},
	    {"multiplayer.room_chat", "The multiplayer front end: the game room's chat", Stage::RoomChat,
	     "The player joins Bob's game. The lobby gives a ticket, and the game socket opens. Bob's game has Bob and Alice as "
	     "gods 1 and 2, and Eve as an observer, on Bombardment.",
	     "The game room has four tabs: Chat, Landscape, Clans and Player Details. The caption reads \"Alice, you are "
	     "in Bob's game, landscape: Bombardment - 2 players (2 players).\". The gods show in their colours, and the "
	     "observer in grey. The chat shows the lines of Bob and Eve in white and Alice's own line as \"Alice> Hi, "
	     "all!\" in light grey. Type a line and push Return: it comes back as Alice's line."},
	    {"multiplayer.room_landscape", "The multiplayer front end: the game room's land", Stage::RoomLandscape,
	     "The player joins Bob's game and opens the Landscape tab. Bob's game has Bob and Alice as gods 1 and 2, and Eve as an "
	     "observer, on Bombardment.",
	     "The lands of the local maps show, with \"(HOST)\" after Bombardment, which the server plays. Land Info shows "
	     "\"Bombardment action for 2 players...\". The thumbnail of Bombardment shows between the two lists, with the "
	     "marks of its citadels and towns. The gods' list does not show on this tab."},
	    {"multiplayer.room_clans", "The multiplayer front end: the game room's clans", Stage::RoomClans,
	     "The player joins Bob's game, opens the Clans tab and picks The Clan. Bob's game has Bob and Alice as gods 1 and 2, "
	     "and Eve as an observer, on Bombardment.",
	     "\"Alice's clans:\" lists The Clan and Other Clan. \"Clan The Clan info:\" shows \"Clan Description: Our "
	     "motto\", \"Clan Leader: Alice\", \"Clan URL: www.example.com\" and \"Credits 12.50\". \"Use This Clan\" "
	     "shows; a click on it changes it to \"Don't use any Clan.\". The clan's logo shows faintly behind the clan's "
	     "information, in its middle."},
	    {"multiplayer.room_player_details", "The multiplayer front end: the game room's player details",
	     Stage::RoomPlayerDetails,
	     "The player joins Bob's game, opens the Player Details tab and picks Bob. Bob's game has Bob and Alice as gods 1 and "
	     "2, and Eve as an observer, on Bombardment.",
	     "\"Player Bob information:\" shows, with the two lines of the demonstration lobby under it: \"Points:1000\" and "
	     "\"Games Played:12\". The lobby gives each label and each value. There is no space after the colon."},
	    {"multiplayer.conditions", "The multiplayer front end: the winning conditions", Stage::Conditions,
	     "The player joins Bob's game and clicks Next. Bob's game has Bob and Alice as gods 1 and 2, and Eve as an observer, "
	     "on Bombardment.",
	     "The list of the winning conditions is empty, because the game has no conditions. \"Time Limit "
	     "(Hours:Minutes):\" shows with 0:30, and \"View Chat\" is at the right. \"Condition Value:\" does not show. The "
	     "Ready box is at the bottom left."},
	    {"multiplayer.conditions_picked", "The multiplayer front end: the winning conditions that the server picked",
	     Stage::ConditionsPicked,
	     "The player joins Bob's game and clicks Next. The server of Bob's game picked three winning conditions and a "
	     "time limit of an hour and a half.",
	     "The list shows three lines, from the top: \"Number of trees grown (100)\", \"Amount of food in storage pit "
	     "(9000)\" and \"Number of houses built by a player in a town (20)\". The game adds each condition at the top of "
	     "the list, so the last condition shows first. \"Time Limit (Hours:Minutes):\" shows with 1:30. No check box "
	     "and no arrows show."},
	    {"multiplayer.waiting_for_start", "The multiplayer front end: joined and waiting for the start", Stage::WaitingForStart,
	     "The player joins Bob's game, goes to the conditions and ticks Ready. Bob's game has Bob and Alice as gods 1 and 2, "
	     "and Eve as an observer, on Bombardment.",
	     "The Ready box shows a tick. No message box shows, and the conditions page stays as it is. A click on the tick "
	     "takes the Ready away."},
	    {"multiplayer.lan_list", "The multiplayer front end: the local network's games", Stage::LanGameList,
	     "The front end looks for games on the demonstration's local network.",
	     "The box \"Find a game on your Local Network.\" lists \"Office game (1/4)\" and \"Upstairs (0/32)\". It has no "
	     "Refresh List and no password box."},
	    {"multiplayer.not_registered", "The multiplayer front end: a name with no account", Stage::NotRegistered,
	     "The player logs in as Zed, a name that has no account.",
	     "A white box says \"You are not registered. Please visit the Black & White registration pages.\" with Yes "
	     "and No. Yes opens the registration page of the lobby's site in the browser."},
	    {"multiplayer.room_chat_32_gods", "The multiplayer front end: the chat colours of 32 gods", Stage::RoomChat32,
	     "The player joins the game of 32 gods as god 32. Each of the other 31 gods says a line in the chat.",
	     "The chat shows 31 lines, \"God1: I am god 1.\" to \"God31: I am god 31.\", in white because each line goes "
	     "to all the players. Scroll the chat to see all the lines. In the list of gods at the side, gods 1 to 4 are red, "
	     "green, blue and yellow, and each of gods 5 to 32 has a different colour."},
	    {"multiplayer.full_room_observer", "The multiplayer front end: a full room joined as an observer",
	     Stage::FullRoomObserver,
	     "The player picks \"Full game (2/2)\" and joins it. The lobby gives no god's ticket for the full room.",
	     "No message shows. The game room of \"Full game\" opens, with Ivy and Jon as gods 1 and 2. The player is an "
	     "observer, with no god."},
	    {"multiplayer.start_transfer", "The multiplayer front end: the creature files of the start", Stage::StartTransfer,
	     "The player joins Bob's game and ticks Ready. The server asks for the land, and then for the creature files.",
	     "A white box says \"Sending/Receiving start data...\" with no button, over the dimmed room."},
	    {"multiplayer.start_cancelled", "The multiplayer front end: a start that another player stops", Stage::StartCancelled,
	     "The player joins Bob's game and ticks Ready. The server asks for the land, and another player does not have it.",
	     "A white box says \"The game could not be started because other people are still downloading the map.\" with "
	     "OK. OK closes the box, and the player stays ready."},
	    {"multiplayer.kicked_from_game", "The multiplayer front end: a land file that is not the server's",
	     Stage::KickedFromGame,
	     "The player joins Bob's game and ticks Ready. The player's land file is not the server's, so the server removes the "
	     "player from the room.",
	     "A white box says \"Bob's game has kicked you from the game.\" with OK. OK goes back to the game list."},
	    {"multiplayer.room_ping", "The multiplayer front end: the player's own ping in the game room", Stage::RoomPing,
	     "The player joins Bob's game with the ping display on, as the --show-ping switch does. The game socket of the "
	     "demonstration answers each ping after 48 ms.",
	     "The game room's player list shows \"God 2: Alice (CURRENT) ping 48\" in Alice's god colour, in the same letters "
	     "as the other lines. The lines of Bob and Eve show no ping. The number shows after the first second in the room."},
	    {"multiplayer.map_download_failed", "The multiplayer front end: a land that the lobby does not give",
	     Stage::MapDownloadFailed,
	     "The player joins Bob's game. The room plays a land that the player does not have, and the lobby of the "
	     "demonstration does not give its file (deviation 169).",
	     "A white box says \"ERROR: Could not download map from Internet.\" and \"Please check your Internet "
	     "connection.\" with OK, over the dimmed room. OK closes the box, and the player stays in the room."},
	    {"multiplayer.map_package_failed", "The multiplayer front end: a map package that gives no map",
	     Stage::MapPackageFailed,
	     "The player joins Bob's game. The lobby gives the land of the room as a map package, but the bytes of the "
	     "download are not that package (deviation 275).",
	     "The box \"Could not download map\" shows the vanilla text, and then the line \"The map file is not the map "
	     "of this game.\" with OK, over the dimmed room."},
	    {"multiplayer.lan_room_chat", "The multiplayer front end: the chat of a room on the local network", Stage::LanRoomChat,
	     "The player joins \"Office game\" on the demonstration's local network by the profile's name. The room's game "
	     "server sends a line of Ian, god 1.",
	     "The game room of \"Office game\" opens on the Chat tab. The chat shows \"Ian: Hello from the office!\" in white. "
	     "Type a line and push Return: it shows at once as \"name> text\" in light grey, with the profile's name, and "
	     "goes to the room's game server. A line of only spaces does not go."},
	    {"multiplayer.lan_room_private_chat", "The multiplayer front end: the private lines of a room's chat",
	     Stage::LanRoomPrivateChat,
	     "The player joins \"Office game\" on the demonstration's local network and picks Ian in the roster. The player "
	     "sends a line. The room's game server sends a line of Ian to all, then a private line of Ian to the player.",
	     "The roster shows Ian picked. The chat shows \"name> Only for you, Ian.\" in light grey, \"Ian: Hello from the "
	     "office!\" in white and \"Ian: This line is only for you.\" in light red. A click under the roster removes the "
	     "pick, and the next line goes to all the players."},
	    {"multiplayer.room_private_chat", "The multiplayer front end: the private lines of an internet room's chat",
	     Stage::RoomPrivateChat,
	     "The player joins Bob's game and picks Bob in the roster. The player sends a line, and the lobby sends it only "
	     "to Bob. Bob answers with a private line to the player.",
	     "The roster shows Bob picked. The chat shows the lines of Bob and Eve in white, \"Alice> Only for you, Bob.\" "
	     "in light grey and \"Bob: This line is only for you.\" in light red. A click under the roster removes the pick, "
	     "and the next line goes to all the players."},
	    {"multiplayer.lobby_list", "The lobby sessions: the lobby list", Stage::LobbyList,
	     "The player logs in as Alice. The demonstration lobby gives six sessions, and the first is picked.",
	     "The box lists the sessions in the columns Name, Host, Map, Gods and Status. \"# Clan practice\" has a password. "
	     "The status column shows Open, Full, \"In game 0:42\", \"Waiting for a server (2)\" and \"(Wrong Version)\". "
	     "The line under the list shows that all servers are in use. The buttons \"Create session\", \"Quick join\" "
	     "and \"Join by code\" are under the filters."},
	    {"multiplayer.lobby_list_playing", "The lobby sessions: a game that plays", Stage::LobbyListPlaying,
	     "The player logs in as Alice. The demonstration lobby gives six sessions. The player picks \"Evening game\", "
	     "a game that plays.",
	     "The status of \"Evening game\" is \"In game 0:42\", and its line is under the other sessions. The line under "
	     "the list shows \"Three gods - Host: Bob - Players: Bob, Carol, Dan\". There is no Join Game button."},
	    {"multiplayer.lobby_list_rejoin", "The lobby sessions: the game to rejoin", Stage::LobbyListRejoin,
	     "The player logs in as Alice. Alice lost the connection to the private game \"Last night\" and still holds a god "
	     "in it. The demonstration lobby gives six sessions and that game.",
	     "\"Last night\" is the first line, and it is picked. Its status is \"In game 1:15\". The line under the list "
	     "shows \"Two gods - Host: Carol - Players: Carol, Alice\". The button at the bottom right is \"Rejoin\"."},
	    {"multiplayer.lobby_map_picture", "The lobby sessions: the picture of the map", Stage::LobbyMapPicture,
	     "The player logs in as Alice. The demonstration lobby gives six sessions, and \"Clan practice\" is picked. Its "
	     "map is the land of the game for two gods.",
	     "The thumbnail of Bombardment shows at the right of the filters, under the list. The line that starts with \"Two "
	     "gods - Host: Carol\" and the line about the servers stop at the left of the picture. A click on \"Friday Ring\" "
	     "removes the picture, because its map has no thumbnail."},
	    {"multiplayer.lobby_create", "The lobby sessions: Create session", Stage::LobbyCreate,
	     "The player opens the box \"Create session\" from the lobby list.",
	     "The box has the name \"<profile>'s game\", the list of the maps with \"Ring of gods (8) - download\" picked, 8 "
	     "gods, the time limit 0:30, the Private box and a password box that shows a # for each character."},
	    {"multiplayer.lobby_room_host", "The lobby sessions: the room of the host", Stage::LobbyRoomHost,
	     "The player makes a session. Bob and Carol come in. Bob is ready, and Carol does not have the map yet.",
	     "The room shows the slots with Alice (HOST), Bob with a ready tick and Carol with a warning symbol and "
	     "\"downloading map\". The pointer on the symbol shows the text of the user. The host has the maps, Password, "
	     "Close and \"! Start\". The chat shows the line of Alice and the line of Bob."},
	    {"multiplayer.lobby_room_player", "The lobby sessions: the room of a player", Stage::LobbyRoomPlayer,
	     "The player joins \"Friday Ring\" and ticks Ready. Bob says a line.",
	     "The slots show Bob (HOST) ready, Carol with the warning symbol, and Alice (CURRENT) ready. The player has no "
	     "host controls and no Start. The chat shows the line of Bob."},
	    {"multiplayer.lobby_queue", "The lobby sessions: the wait for a server", Stage::LobbyQueue,
	     "The player makes a session. All the servers are in use, so the session waits in the line.",
	     "The line under the caption shows \"Waiting for a server (2)\". The button at the bottom right is Cancel. The "
	     "Ready box does not show."},
	    {"multiplayer.lobby_kicked", "The lobby sessions: kicked", Stage::LobbyKicked,
	     "The player joins \"Friday Ring\", and the host Bob kicks the player.",
	     "The lobby list shows, with a box over it: \"Bob has kicked you from the game.\" and OK. The box is not the "
	     "vanilla \"Connection Failed.\"."},
	    {"multiplayer.lobby_password", "The lobby sessions: a session with a password", Stage::LobbyPassword,
	     "The player picks \"Clan practice\", which has a password, and clicks Join Game.",
	     "A box asks \"This game needs a password.\" with a box that shows a # for each character, and OK. The "
	     "password \"secret\" opens the room; another password shows \"Incorrect password\"."},
	    {"multiplayer.lobby_map_too_small", "The lobby sessions: a map with too few places", Stage::LobbyMapTooSmall,
	     "The player makes a session with three players, and then picks a land of two places.",
	     "The box tells \"Remove players first: this land has 2 places.\" and OK. The map of the room does not change. "
	     "The lands with too few places are grey in the list of the maps."},
	    {"multiplayer.lobby_settings", "The lobby sessions: the host changes the settings", Stage::LobbySettings,
	     "The player makes a session with three players, and then clicks Settings in the room.",
	     "The box \"Session settings\" shows the name, the map, the gods, the time limit, Private and a new password. "
	     "\"Change settings\" sends the changes and goes back to the room, where the ready ticks are clear. Back keeps "
	     "the old settings. Two gods or a land of two places gives \"Remove players first: this land has 2 places.\"."},
	    {"multiplayer.lobby_chat_room", "The lobby sessions: the main lobby room", Stage::LobbyChatRoom,
	     "The player logs in as Alice and comes to the lobby list. The main lobby room gives its people and its last "
	     "lines. The player sends a line.",
	     "The panel at the right of the list shows \"Incoming chat messages:\", \"In the room (4)\" with Alice, Ann, Bob "
	     "and Carol, and the lines of Bob and Carol in white. The long line of Carol wraps. The line of the staff "
	     "account Ann is yellow. The line of the player is last, as \"Alice> text\" in light grey."},
	    {"multiplayer.lobby_wrong_version", "The lobby sessions: a session of another version", Stage::LobbyWrongVersion,
	     "The player picks \"Old friends\", a session of another version, and clicks Join Game.",
	     "The lobby list shows, with a box over it: \"Wrong Version. This game needs version 0.0.1+old/codec1. You have "
	     "version <this build>. Get the new version at bw.zanidrak.com.\" and OK. A web page tells the player to "
	     "load the page again. The box is not the vanilla \"Connection Failed.\"."},
	    {"multiplayer.lobby_server_version", "The lobby sessions: a game server of another version", Stage::LobbyServerVersion,
	     "The player joins \"Friday Ring\". The game server of the start has another version, so the service stops the "
	     "start. The service needs a new version of the game.",
	     "The chat of the room shows \"The game could not start: the game server has version 0.9.0+new/codec36.\". A "
	     "box over the room tells \"Wrong Version. This game needs version 0.9.0+new/codec36. You have version <this "
	     "build>. Get the new version at bw.zanidrak.com.\" and OK."},
	    {"multiplayer.lobby_server_problem", "The lobby sessions: a map that the game server cannot play",
	     Stage::LobbyServerProblem,
	     "The player makes a session and clicks Start. The game server of the site plays only another map, so the "
	     "service refuses the start (deviation 275).",
	     "A box over the room tells \"The game server cannot play this game.\" and, on a second line, \"This server "
	     "plays only Two Gods for up to 2 gods.\" with OK. The room stays open."},
	    {"multiplayer.lobby_map_package_missing", "The lobby sessions: a map that the site does not have",
	     Stage::LobbyMapPackageMissing,
	     "The player makes a session and clicks Start. The site does not have the map package of the session's map, so "
	     "the service refuses the start (deviation 275).",
	     "A box over the room tells \"The site does not have the map of this game.\" with OK. The room stays open."},
	    {"multiplayer.lobby_create_server_map", "The lobby sessions: the map of the fixed game server",
	     Stage::LobbyCreateServerMap,
	     "The site has one fixed game server that plays only one map. The player opens the box that makes a session "
	     "(deviation 277).",
	     "Between the Back and Create session buttons, the box shows \"The game server plays only the map Two Gods, "
	     "with a maximum of 2 gods.\""},
	    {"multiplayer.lobby_settings_server_problem", "The lobby sessions: the server problem in the settings",
	     Stage::LobbySettingsServerProblem,
	     "The player makes a session that the game server cannot play, and opens the session settings (deviation 277).",
	     "Between the Back and Change settings buttons, the box shows \"This server plays only Two Gods for up to 2 "
	     "gods.\""},
	    {"multiplayer.lobby_notices", "The lobby sessions: the notices of the room", Stage::LobbyNotices,
	     "The player joins \"Friday Ring\". Each two seconds an event occurs: Dave joins, Dave is ready, Bob starts the "
	     "countdown, and Bob kicks the player. Run the game in the background, so that the window does not have the "
	     "focus.",
	     "Each event plays the click sound of the front end. The start of the countdown and the kick flash the window "
	     "on the taskbar until it gets the focus. In a browser, the tab shows \"(!) openblack\" in place of its title. "
	     "With the focus, the window does not flash, but the sounds play."},
	}};
	for (const auto& box : boxes)
	{
		// The texts are literals, which the scenario keeps as views
		Scenario scenario {
		    .id = box.id,
		    .name = box.name,
		    .facet = Facet::Interface,
		    .description = box.description,
		    .expected = box.expected,
		    .framing = {.shot = Shot::Overview},
		    .commands = {{.kind = Kind::OpenMultiplayerBox, .delaySeconds = 1.0f, .value = static_cast<size_t>(box.stage)}},
		};
		all.push_back(std::move(scenario));
	}
	// The pointer rests over the room of the online front end, where the temple does not draw the hand
	all.push_back({
	    .id = "hand.hidden_in_online_room",
	    .name = "The hand stays out of view in the online front end's game room",
	    .facet = Facet::Hand,
	    .description = "The pointer rests in the middle of the screen. After one second, the player joins Bob's game, and "
	                   "the game room shows over the temple's future room. The pointer then goes to the left of the room.",
	    .expected = "Before the room opens, the hand shows under the pointer. While the room is up, no part of the hand "
	                "shows: only the turning arrow of the front end shows at the pointer. A click on the room does nothing "
	                "to the temple.",
	    .framing = {.shot = Shot::Overview},
	    .commands = {{.kind = Kind::PointerTo, .delaySeconds = 0.0f, .point = {0.5f, 0.5f}},
	                 {.kind = Kind::OpenMultiplayerBox, .delaySeconds = 1.0f, .value = static_cast<size_t>(Stage::RoomChat)},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.2f, 0.6f}}},
	});
}

void testbed_scenarios::AddJoinOnlineScenarios(std::vector<Scenario>& all)
{
	using Kind = Command::Kind;
	// The page's Join Online Game button, pressed while a script's cut scene has the cinema bars in
	all.push_back({
	    .id = "multiplayer.page_join_online",
	    .name = "The page's Join Online Game button in a cut scene",
	    .facet = Facet::Interface,
	    .description = "A script's cinema bars slide in after half a second. One second later the player presses the Join "
	                   "Online Game button of the browser page, which the scenario does for the page. Escape does not "
	                   "open the menu while the bars are in.",
	    .expected = "The multiplayer front end opens in the temple's future room with the box \"Choose a connection from "
	                "the list below.\". The land behind stops. Click Back: the front end closes, the land shows again "
	                "with the cinema bars in, and the land continues.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview},
	    .commands = {{.kind = Kind::WideScreen, .delaySeconds = 0.5f, .value = 1},
	                 {.kind = Kind::JoinOnline, .delaySeconds = 1.0f}},
	});
}

void testbed_scenarios::AddOtherGodScenarios(std::vector<Scenario>& all)
{
	using Kind = Command::Kind;
	// Another god's hand holds a barrel high over the land, and that god's camera stands above it
	all.push_back({
	    .id = "multiplayer.other_god_hand",
	    .name = "Another god's sparkles and held thing",
	    .facet = Facet::Multiplayer,
	    .description = "The testbed acts as a network game in which the second player is another god. After a second, the "
	                   "second player's hand takes the barrel to the east, and the second player reports the hand 5 m above "
	                   "the land to the west and the camera 30 m above that hand. This computer does not draw the hand of "
	                   "the other god.",
	    .expected = "The barrel moves from where it stood to the west and stays in the air 5 m above the land, with no hand "
	                "about it. High above the barrel, sparkles in the second player's colour come out one after another "
	                "and fall down slowly. They do not stop while the scenario runs.",
	    .environment = {.clockRuns = false, .dispenserGrid = false, .networkGame = true},
	    .framing = {.shot = Shot::Placed, .eye = {-10.0f, 22.0f, -40.0f}, .look = {-20.0f, 20.0f, 0.0f}},
	    .objects = {{.type = MobileObjectInfo::EgyptBarrel, .offset = {20.0f, 0.0f}}},
	    .commands = {{.kind = Kind::OtherGodHand,
	                  .player = PlayerNames::PLAYER_TWO,
	                  .delaySeconds = 1.0f,
	                  .point = {-20.0f, 0.0f},
	                  .object = 0,
	                  .radius = 5.0f}},
	});
	// The symbol of a computer god over its sparkles, seen from near
	all.push_back({
	    .id = "multiplayer.other_god_symbol",
	    .name = "The symbol of a computer god over its sparkles",
	    .facet = Facet::Multiplayer,
	    .description = "As on the second land, the land script makes the temple of the second player (Khazar) 90 m from "
	                   "the middle of the testbed and switches on his computer mind. The sheet of the players' symbols is "
	                   "then made again, as at the start of a land. The camera of the god starts 20 m above the base of "
	                   "the temple, 20 m nearer the middle of the testbed, and this camera looks at that point from 22 m.",
	    .expected = "Yellow sparkles come out one after another beside the temple and fall down slowly. Over the bright "
	                "middle of the sparkles, the picture of Khazar (a cross) shows as a faint grey picture, 6 m across. "
	                "It turns slowly, one full turn in about 13 seconds. Where the sparkles are not bright, the picture "
	                "is almost not seen.",
	    .environment = {.clockRuns = false,
	                    .dispenserGrid = false,
	                    .symbolsAfterLandScript = true,
	                    .landNumber = 2,
	                    .players = {PlayerNames::PLAYER_TWO}},
	    .framing = {.shot = Shot::Placed, .eye = {12.0f, 23.5f, -52.0f}, .look = {0.0f, 20.0f, -70.0f}},
	    .landScript = k_ComputerGodAtCitadel,
	});
	// Another god's hand holds a miracle seed whose model shows in the hand, and that god's camera stands above it
	all.push_back({
	    .id = "multiplayer.other_god_seed",
	    .name = "Another god's held miracle",
	    .facet = Facet::Multiplayer,
	    .description = "The testbed acts as a network game in which the second player is another god. After a second, the "
	                   "second player's hand holds a miracle seed, and the second player reports the hand 5 m above the "
	                   "land to the west and the camera 30 m above that hand. This computer does not draw the hand of the "
	                   "other god, or the effect of the seed in that hand.",
	    .expected = "After a short time, the model of the miracle shows 5 m above the land to the west, with no hand about it "
	                "and no effect round it. High above it, sparkles in the second player's colour come out one after "
	                "another and fall down slowly.",
	    .environment = {.clockRuns = false, .dispenserGrid = false, .networkGame = true},
	    .framing = {.shot = Shot::Placed, .eye = {-10.0f, 22.0f, -40.0f}, .look = {-20.0f, 20.0f, 0.0f}},
	    .commands = {{.kind = Kind::OtherGodHand,
	                  .player = PlayerNames::PLAYER_TWO,
	                  .delaySeconds = 1.0f,
	                  .point = {-20.0f, 0.0f},
	                  .heldSeed = SpellSeedType::Food,
	                  .radius = 5.0f}},
	});
	// Two observers watch the game. Each observer has a camera of its own, and sparkles in orange come out at each camera.
	all.push_back({
	    .id = "multiplayer.observer_sparkles",
	    .name = "The sparkles of two observers",
	    .facet = Facet::Multiplayer,
	    .description = "The testbed acts as a network game. After a second, the god of the observers comes in as the god "
	                   "of the eighth player. Observer 1 reports its hand 5 m above the land to the west and observer 2 "
	                   "reports its hand 5 m above the land to the east. The camera of each observer is 30 m above its "
	                   "hand.",
	    .expected = "High above the land to the west and high above the land to the east, orange sparkles come out one "
	                "after another and fall down slowly. The two groups of sparkles have the same orange as the seventh "
	                "player. They do not stop while the scenario runs.",
	    .environment = {.clockRuns = false, .dispenserGrid = false, .networkGame = true},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 25.0f, -60.0f}, .look = {0.0f, 20.0f, 0.0f}},
	    .commands = {{.kind = Kind::ObserverCamera,
	                  .player = static_cast<PlayerNames>(8),
	                  .delaySeconds = 1.0f,
	                  .point = {-20.0f, 0.0f},
	                  .value = 1,
	                  .radius = 5.0f},
	                 {.kind = Kind::ObserverCamera,
	                  .player = static_cast<PlayerNames>(8),
	                  .delaySeconds = 1.0f,
	                  .point = {20.0f, 0.0f},
	                  .value = 2,
	                  .radius = 5.0f}},
	});
	// A computer god whose mind stopped keeps its hands and its last camera, but it shows no sparkles
	all.push_back({
	    .id = "multiplayer.stopped_god_sparkles",
	    .name = "No sparkles of a computer god whose mind stopped",
	    .facet = Facet::Multiplayer,
	    .description = "The testbed acts as a network game. The land script switches on the computer mind of the second "
	                   "player and then switches it off again. After a second, the second player's hand takes the barrel "
	                   "to the west, and the second player reports the hand 5 m above the land and the camera 30 m above "
	                   "that hand, as in the scenario of another god's sparkles.",
	    .expected = "The barrel moves from where it stood to the west and stays in the air 5 m above the land, with no hand "
	                "about it. No sparkles come out above the barrel while the scenario runs: a computer god shows its "
	                "sparkles only while its mind plays.",
	    .environment = {.clockRuns = false, .dispenserGrid = false, .players = {PlayerNames::PLAYER_TWO}, .networkGame = true},
	    .framing = {.shot = Shot::Placed, .eye = {-10.0f, 22.0f, -40.0f}, .look = {-20.0f, 20.0f, 0.0f}},
	    .objects = {{.type = MobileObjectInfo::EgyptBarrel, .offset = {20.0f, 0.0f}}},
	    .landScript = k_StoppedComputerGod,
	    .commands = {{.kind = Kind::OtherGodHand,
	                  .player = PlayerNames::PLAYER_TWO,
	                  .delaySeconds = 1.0f,
	                  .point = {-20.0f, 0.0f},
	                  .object = 0,
	                  .radius = 5.0f}},
	});
	// The camera of a computer god starts above its temple, so its sparkles come out there before its hand moves
	all.push_back({
	    .id = "multiplayer.citadel_start_sparkles",
	    .name = "The sparkles of a computer god above its new temple",
	    .facet = Facet::Multiplayer,
	    .description = "The testbed acts as a network game. The land script makes the temple of the second player 90 m from "
	                   "the middle of the testbed, and then switches on the computer mind of that player. The mind has no "
	                   "town and does not move its hand. The camera of a god starts 20 m higher than the base of its temple, "
	                   "20 m nearer the middle of the testbed.",
	    .expected = "Sparkles in the second player's colour come out one after another at that point in front of the temple "
	                "and fall down slowly. They do not stop while the scenario runs.",
	    .environment = {.clockRuns = false, .dispenserGrid = false, .players = {PlayerNames::PLAYER_TWO}, .networkGame = true},
	    .framing = {.shot = Shot::Placed, .eye = {40.0f, 35.0f, -20.0f}, .look = {0.0f, 20.0f, -70.0f}},
	    .landScript = k_ComputerGodAtCitadel,
	});
	// The second god brings its player's creature at the start of a network game
	all.push_back({
	    .id = "multiplayer.brought_creature",
	    .name = "A god brings its player's creature into a network game",
	    .facet = Facet::Multiplayer,
	    .description = "A temple of player two stands to the north. After a second, the god of player two brings a creature "
	                   "as at the start of a network game. The mind file LethysCreature of the game takes the place of the "
	                   "creature file that the player of that god sends before the start.",
	    .expected = "A grown ape named Matey comes at the creature home of the temple of player two, at once and with no "
	                "sparkle. It belongs to player two, it knows every leash, and its mind and body come from the file.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {-30.0f, 18.0f, 60.0f}, .look = {-14.0f, 6.0f, 88.0f}},
	    .temples = {{.offset = {0.0f, 90.0f}, .owner = PlayerNames::PLAYER_TWO}},
	    .commands = {{.kind = Kind::BringCreature,
	                  .player = PlayerNames::PLAYER_TWO,
	                  .delaySeconds = 1.0f,
	                  .mindFile = "LethysCreature"}},
	});
	// The player's own ping in the top left corner, as --show-ping shows it in a network game (deviation 143)
	all.push_back({
	    .id = "multiplayer.ping_line",
	    .name = "The player's own ping on the game screen",
	    .facet = Facet::Multiplayer,
	    .description = "After a second, the game screen shows a made-up ping, as --show-ping does in a network game. The "
	                   "round trip starts at 40 ms and grows by 8 ms each second to 64 ms, then starts again.",
	    .expected = "A small white line \"ping 40\" with a black shadow shows in the top left corner of the screen. Each "
	                "second the number changes: 48, 56, 64, then 40 again. The menu (Escape) hides the line.",
	    .framing = {.shot = Shot::Overview},
	    .commands = {{.kind = Kind::ShowDemoPing, .delaySeconds = 1.0f, .value = 1}},
	});
}
