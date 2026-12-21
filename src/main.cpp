/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <charconv>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <typeinfo>
#include <utility>
#include <vector>

#include <cxxopts.hpp>

#ifdef _WIN32
// clang-format off
// can't sort these includes
#include <wtypes.h>
#include <winreg.h>
#include <processenv.h>
// clang-format on
#endif
#if defined(_MSC_VER)
#include <intrin.h>
#endif

#include "3D/GeneratedLandChoices.h"
#include "Common/BuildVersion.h"
#include "Common/CrashHandler.h"
#include "Common/DeveloperTools.h"
#include "Common/Edition.h"
#include "Common/ErrorReportsInterface.h"
#include "Common/ErrorReportsRules.h"
#include "Common/FatalMessage.h"
#include "Common/MainThreadQueue.h"
#include "Common/Platform.h"
#include "Common/SystemLibraries.h"
#include "Common/ThreadPriority.h"
#include "Creature/BonusCreatures.h"
#include "Debug/ScenarioPlayer.h"
#include "Debug/ScreenshotSeries.h"
#include "ECS/ComputerPlayerStart.h"
#include "EngineConfig.h"
#include "Game.h"
#include "LaunchSwitches.h"
#include "Locator.h"
#include "Online/GameOrigin.h"
#include "Online/JoinName.h"
#include "Online/ServerKeyPin.h"
#if defined(__EMSCRIPTEN__)
#include "Web/WebPlatform.h"
#endif
#if defined(__APPLE__)
#include <pthread/qos.h>
#endif

namespace
{
/// The text of the whole command line, as the original game reads it
std::string CommandLineText(int argc, char** argv)
{
#ifdef _WIN32
	if (const char* line = GetCommandLineA(); line != nullptr)
	{
		return line;
	}
#endif
	std::string text;
	for (const auto* argument : std::span(argv, static_cast<size_t>(argc)))
	{
		if (!text.empty())
		{
			text += ' ';
		}
		text += argument;
	}
	return text;
}

/// Whether the command line asks for the version: the --version option or the original game's -VERSION switch
bool AsksForVersion(int argc, char** argv)
{
	const auto arguments = std::span(argv, static_cast<size_t>(argc));
	return std::ranges::any_of(arguments.subspan(1),
	                           [](const char* argument) { return std::string_view(argument) == "--version"; }) ||
	       openblack::launch_switches::Scan(CommandLineText(argc, argv)).version;
}

/// The join ticket of the options: the text of the ticket file, with no space or line end around it. The web build takes
/// the ticket itself. No ticket gives an empty text.
std::string JoinTicketOf(const cxxopts::ParseResult& result)
{
#if defined(__EMSCRIPTEN__)
	if (result.count("join-ticket") != 0)
	{
		return result["join-ticket"].as<std::string>();
	}
#endif
	if (result.count("join-ticket-file") == 0)
	{
		return {};
	}
	const auto path = result["join-ticket-file"].as<std::string>();
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		throw cxxopts::exceptions::parsing("--join-ticket-file: the file " + path + " does not open");
	}
	const std::string text {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	const auto ticket = openblack::online::TicketFileText(text);
	if (!ticket.has_value())
	{
		throw cxxopts::exceptions::parsing("--join-ticket-file: the file " + path + " does not hold one ticket");
	}
	return *ticket;
}

/// The key of the option --join-key, none without the option. A key that is not 64 hex digits stops the start.
std::optional<openblack::online::server_key::Pin> JoinKeyOf(const cxxopts::ParseResult& result)
{
	if (result.count("join-key") == 0)
	{
		return std::nullopt;
	}
	const auto pin = openblack::online::server_key::ParseHex(result["join-key"].as<std::string>());
	if (!pin.has_value())
	{
		throw cxxopts::exceptions::parsing("--join-key: the key is not 64 hex digits");
	}
	return pin;
}

/// The profile name of the developer option --join-name, none without the option. A name that a game server on the local
/// network refuses stops the start.
std::string JoinNameOf([[maybe_unused]] const cxxopts::ParseResult& result)
{
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	if (result.count("join-name") != 0)
	{
		const auto parsed = openblack::online::join_name::Parse(result["join-name"].as<std::string>());
		if (!parsed.valid)
		{
			throw cxxopts::exceptions::parsing("--join-name: the name is empty, has a control character or is too long");
		}
		return *parsed.name;
	}
#endif
	return {};
}
} // namespace

bool parseOptions(int argc, char** argv, openblack::Arguments& args, int& returnCode)
{
	cxxopts::Options options("openblack", "Open source reimplementation of the game Black & White (2001).");

	const std::string defaultLogFile =
#if defined(OPENBLACK_DEBUG) || defined(__EMSCRIPTEN__)
	    "stdout";
#else
	    "openblack.log";
#endif

	std::string loggingSubsystems = "all";
	for (const auto& system : openblack::k_LoggingSubsystemStrs)
	{
		loggingSubsystems += std::string(", ") + system.data();
	}

	// clang-format off
	options.add_options()
		("h,help", "Display this help message.")
		("version", "Write the version of openblack (the semantic version and the git commit) and exit. A game server of another version shows \"Wrong Version\" in the game list. The original game's -VERSION switch does the same.")
		("g,game-path", "Path to the Data/ and Scripts/ directories of the original Black & White game. (Required)", cxxopts::value<std::string>())
		("edition", "The game to play: base (Black & White, the default) or creature-isle (Creature Isle). Only a build with the developer tools starts Creature Isle. Creature Isle reads a file from its own folder first, then from the folder of the base game. Without its folder the base game starts, and the log tells why.", cxxopts::value<std::string>()->default_value("base"))
		("creature-isle-path", "With --edition creature-isle, the folder of the files of Creature Isle. Without it, the game looks in the sub-folder CreatureIsle of the base game's folder, as the original installer puts it.", cxxopts::value<std::string>())
		("W,width", "Window resolution in the x axis.", cxxopts::value<uint16_t>()->default_value("1280"))
		("H,height", "Window resolution in the y axis.", cxxopts::value<uint16_t>()->default_value("1024"))
		("V,vsync", "Enable Vertical Sync.")
		("detail-level", "Graphics detail level of the original game: 0 Minimum, 1 Low, 2 Medium, 3 High, 4 Maximum (the default), 5 Custom, 6 Super. Without it, the settings.json of this computer gives the level, if it keeps one; the same holds for the window's size and mode and the vertical sync.", cxxopts::value<uint16_t>()->default_value("4"))
		("m,window-mode", "Which mode to run window.", cxxopts::value<std::string>()->default_value("windowed"))
		("b,backend-type", "Which backend to use for rendering: Vulkan (VK), Direct3D12 (D3D12, DX12), Direct3D11 (D3D11, DX11), OpenGL (GL), Metal or Noop.", cxxopts::value<std::string>())
		("n,num-frames-to-simulate", "Number of frames to simulate before quitting.", cxxopts::value<uint32_t>()->default_value("0"))
		("l,log-file", "Output file for logs, 'stdout'/'logcat' for terminal output.", cxxopts::value<std::string>()->default_value(defaultLogFile))
		("L,log-level", "Level (trace, debug, info, warning, error, critical, off) of logging per subsystem (" + loggingSubsystems + ").",
		    cxxopts::value<std::vector<std::string>>()->default_value("all=debug"))
		("background", "Tools: keep the window out of the way of the desk: it never takes the focus, never comes to the front, never holds or moves the mouse, and it stays in a window (the display mode is ignored). Input from the inspector still works.")
		("dynamic-tree-shadows", "Trees cast their shadows as they are drawn each frame, swaying with them, rather than baked into the land as the game does.")
		("maximum-detail", "Start with the \"maximum detail\" option on: models, the land and effects show their most detailed form at all distances. Far villagers still change into their small shadows.")
		("pre-intro", "Play the pre-intro film at start-up, as the game does on a first run.")
		("new-game", "Start a new game on the first land, as the game's own new game option does, rather than continue from the save on exit.")
		("lobby", "The https:// origin of the lobby for the online services. The web build uses the origin of the page for any value.", cxxopts::value<std::string>()->default_value("https://bw.zanidrak.com"))
		("internet-weather", "Developer switch. The \"Online weather\" setting of the player's lobby account (the account page at bw.zanidrak.com) turns the real-world weather on; it is off until the player turns it on. With the setting on, the weather of the account's place changes the weather of a single-player game, as the original game's internet weather did. The game asks one time as a game starts and never waits; with no answer in 10 seconds, no login or the setting off, the land keeps its own weather. --internet-weather=false never asks the lobby.", cxxopts::value<bool>()->default_value("true")->implicit_value("true"))
		("show-ping", "Show the round trip of this computer's game socket in milliseconds in a network game, as \"ping 48\": after the player's own name in the room's player list. The original game shows no ping, so it is off by default.")
		("crash-dialogs", "Show the system's and C runtime's crash dialogs (Abort/Retry/Ignore) instead of writing a crash report to crashes/ and exiting.")
		("join", "Join the game server at this wss:// address once the land loaded. The world then turns only with the turns of the server. Needs --join-ticket-file.", cxxopts::value<std::string>())
		("join-ticket-file", "A file that holds the lobby's join ticket for --join. The ticket is not on the command line, so other users of the computer do not see it in the list of processes.", cxxopts::value<std::string>())
		("join-key", "The SHA-256 of the public key of a game server on the local network that made its own certificate, as 64 hex digits (its log and its answer to the search give it). The join then accepts only that key, and checks no authority or host name.", cxxopts::value<std::string>())
		("join-test-ca", "Tests on this computer only: a PEM file of a certificate authority of a test game server on a loopback address (127.0.0.1).", cxxopts::value<std::string>())
		("lobby-test-ca", "Tests on this computer only: a PEM file of a certificate authority of a test lobby on a loopback address (127.0.0.1). The lobby's calls, its push channel and the game sockets also trust it.", cxxopts::value<std::string>());
#if defined(__EMSCRIPTEN__)
	// The page of the web build gives the arguments, so no other user sees the ticket
	options.add_options()("join-ticket", "The lobby's join ticket for --join.", cxxopts::value<std::string>());
#endif
	// The options that only developers and tools use. A build without the developer tools ignores them (see
	// FilterDeveloperOptions), and its help does not show them.
	options.add_options("Developer")
		("u,ui-scale", "Scaling of the GUI", cxxopts::value<float>()->default_value("1.0"))
		("s,start-level", "Level that is loaded at start-up: a script in Scripts, such as Land2.txt, or a playground such as Playgrounds/construct.txt, which starts without the story", cxxopts::value<std::string>()->default_value(std::string(openblack::k_DefaultStartLevel)))
		("no-computer-gods", "Tools: on this computer alone, the god slots that no player holds stay empty, with no computer gods, to measure the cost of the villages alone. A network game ignores it.")
		("gods-ring-map", "Start on the network map for 32 gods instead of a level, as the game server does with the same switch.")
		("screenshot-frame", "Request a screenshot of the backbuffer at a certain frame number.", cxxopts::value<uint32_t>())
		("screenshot-path", "Path of the request a screenshot of the backbuffer.", cxxopts::value<std::filesystem::path>()->default_value("screenshot.png"))
		("screenshot-count", "Tools: with --screenshot-frame, take this many pictures to record the game in motion, also where the browser cannot record the game. With more than one, each picture adds its frame number to the name of --screenshot-path: shot.png gives shot_001200.png at frame 1200.", cxxopts::value<uint32_t>()->default_value("1"))
		("screenshot-every", "Tools: with --screenshot-count, the frames from one picture to the next (1 for each frame).", cxxopts::value<uint32_t>()->default_value("1"))
		("device-restore-frame", "For tests: make the graphics device again at this frame, as after a lost device.", cxxopts::value<uint32_t>())
		("device-loss-frame", "For tests: lose the graphics device at this frame, then find the loss and make the device again.", cxxopts::value<uint32_t>())
		("resize-window", "For tests: give the window a new size after this frame, as FRAME:WIDTHxHEIGHT (for example 300:1600x900), so that two runs change the size of the window at the same frame.", cxxopts::value<std::string>())
		("frame-stats", "Log the average and 95th percentile frame time, the profiler stages and the memory in use every so many frames (0 for never), and each frame of 10 ms or more with its stages.", cxxopts::value<uint32_t>()->default_value("0"))
		("frame-stats-views", "With --frame-stats, also profile and log the GPU time of each render view.")
		("lake-mirrors", "Developer switch: how the lakes above the sea draw their mirrors, in words that commas divide: off, no-floor, no-rects, occlusion, no-share, half=<share of the screen>, join=<height>, alternate=<share of the screen>.", cxxopts::value<std::string>()->default_value(""))
		("ai-times", "Tools: log the mean and longest time of the seen list, the mind and the hand of each computer god each time this many turns go by (0 for never).", cxxopts::value<uint32_t>()->default_value("0"))
		("script-lines", "Tools: when the game ends, write each native call of the scripts to this file, by the source file and line of the call, with the calls that went to a native that openblack does not have.", cxxopts::value<std::string>())
		("turn-step-times", "Tools: log the time of each step of each turn that takes this many milliseconds or more.", cxxopts::value<float>())
		("mind-frame-budget", "Developers: the milliseconds that the computer minds can use in one frame. A turn whose minds use them stops between two players and continues in the next frame (deviation row 288). 0 for never. 8 by default, but none by default with --sim-frame-ms or --sim-fast, because the budget follows the machine's clock and the frames of two runs would not be the same.", cxxopts::value<float>())
		("frame-stats-out", "With --frame-stats, write each frame of the run (its time, its time on the processor and the game turn) into this CSV file when the game ends.", cxxopts::value<std::string>())
		("no-stage-times", "Tools: do not time the profiler stages, also when --frame-stats, a benchmark, the run record or the profiler window reads them. A measured run then costs what a player's game costs. The frame times stay correct, and the stage times are zero.")
		("no-first-frame-warm-up", "Do not draw the first frame of a land behind the loading screen. Then the first frames of the game make the renderer's pipelines and render targets.")
		("instance-walk", "Developer: how the renderer walks the things with a model in each frame. kept (the default) keeps what it found for the things that show nothing; full visits each thing; check does both and logs each frame where they give different instances.", cxxopts::value<std::string>()->default_value("kept"))
		("parallel-draw-encode", "Developer: let worker threads encode some of the draws at the same time as the game's thread, in the same order and with the same picture. By default the game's thread encodes all draws.")
		("unlock-bonus-creatures", "Debug: take the Creature Breeder's bonus creatures as unlocked, which the game only had once an unlock from outside it was installed: all, none, or some of leopard, horse, mandrill, gorilla and rhino joined by commas. All by default.", cxxopts::value<std::string>())
		("football-add-on", "Debug: turn on the switch of the free Soccer Add-On. Towns then build football pitches, and their villagers play football. Off by default, as on a normal install. It has no effect in a multiplayer game.")
		("no-draw", "Tools: open the window but draw nothing on the graphics card, so that a long run that the inspector drives does not wait on a busy graphics card. Screenshots are black.")
		("skip-logos", "Leave out the logo pictures at start-up, and the pre-intro film of a first run.")
		("tips-screenshot", "Tools: save a picture of the tips screen at full fade, with its tip and version text, to this file. The renderer takes it, so it works with --background.", cxxopts::value<std::string>())
		("logo-effect", "For developers and tools: play the logo effect before the first game, as a plain start does. A developer's or a tool's run otherwise leaves it out.")
		("continue", "For developers and tools: start as a plain start does, a run of a developer too. The save on exit of the profile loads, with the menu over it, or a new game starts when there is none. A developer's or a tool's run otherwise starts a new game.")
		("skip-opening", "For developers: start the new game with the start-of-game question answered, the story then going as it does for that answer: creature (straight to choosing a creature, the opening skipped), story (all of the first land's creature tutorial skipped too), old (keep the old creature; story when the profile has none), cow (debug: skip the creature choice, the Cow is the player's creature), normal; or ask, to be asked it as every new game is.", cxxopts::value<std::string>())
		("direct-start-creature", "Debug only: with -s on a land after the first, start that land's story directly (its control script runs) and make the player's creature of this species (cow, tiger, leopard, wolf, lion, horse, tortoise, zebra, brownbear, polarbear, sheep, chimp, ogre, mandrill, rhino, gorilla, giantape) where the land loads the creature that came through the vortex. A creature that came through, or one the player has, is used instead. The start-of-game question is answered normal unless --skip-opening says otherwise. Has no effect on the first land.", cxxopts::value<std::string>())
		("play-video", "Play a full-screen video once the land is loaded: intro, fall (the falling spell, which needs the player's creature) or a path such as Data/logo.bik.", cxxopts::value<std::string>()->default_value(""))
		("film-surface", "Debug: the 16-bit surface that each film picture goes through: 555 (the default, as the game on the display cards of today), 565 (as on cards with no 555) or none (the full colour of the decoder).", cxxopts::value<std::string>()->default_value(""))
		("profile-folder", "For developers and tests: keep the players' profiles and their creatures in this folder rather than the Profiles folder in the working folder, as on a first start when it is empty (with --skip-opening, the new player gets the profile of one who gives no name, and sees no name box). Without it, a developer's or a tool's run (a level, the testbed, a scenario, --skip-opening, --skip-logos, the inspector, a seed, a video, a number of frames or a screenshot asked for) plays as a profile of its own, kept apart, and never sees the new player's box.", cxxopts::value<std::string>())
		("seed", "Start every random number the game draws from this seed and pin the date the game reads (1 January 2001), so that two runs of the same scenario with a fixed frame time and the same input go the same way.", cxxopts::value<uint32_t>())
		("sim-fast", "Tools: the fast simulation mode. The game plays its frames one after the other as fast as the processor can and draws none of them (see --sim-draw-every). Each frame takes the fixed game time of --sim-frame-ms, 20 ms by default in this mode, so the turns are the same as at the normal speed.")
		("sim-frame-ms", "Tools: each frame takes this fixed game time in milliseconds (1 to 1000) from the first frame. It can have a part of a millisecond, such as 16.7 for 60 frames a second. Without --sim-fast, each frame also waits until it took this time in real time, so the run goes at the normal speed.", cxxopts::value<double>())
		("sim-draw-every", "Tools: with --sim-fast, draw one frame in this many (0, the default, for no frame).", cxxopts::value<uint32_t>()->default_value("0"))
		("sim-until-turn", "Tools: stop the game once it gets to this game turn.", cxxopts::value<uint32_t>())
		("join-part-at", "Tests: at this turn the world of this computer draws one synced random number more, so that it parts from the server's world and resynchronises.", cxxopts::value<uint32_t>())
		("join-creature", "Tests: with --join, send this creature file before the start in place of the creature of the player's profile.", cxxopts::value<std::string>())
		("join-build-id", "Tests: with --join, give this build id in the join in place of the build id of this build, so that the game server refuses the join with \"version\".", cxxopts::value<std::string>())
		("join-part-again", "Tests: with --join-part-at, the world parts again after each load of the server's world, so that the resyncs do not work and the game shows the out-of-sync box.")
		("map-piece-delay-ms", "Tests: wait this many milliseconds before each request of a piece of a map that the lobby room downloads, so that a test can change the map while the download runs.", cxxopts::value<uint32_t>())
		("join-load-delay", "Tests: with --join, tell the game server this many seconds late that the world loaded, as a slow computer does. The other players of a lobby game then see the pause for the loads.", cxxopts::value<uint32_t>())
		("sim-network-game", "Tools: play the world as a network game does, with no network: the P key, the menu, the temple and the films do not stop the game's clock, and the turns read no part of a frame.")
		("throw-lead-latency-ms", "Tools: a fixed latency in milliseconds for the reports of the hand. A throw moves its start along the flight by one turn for each 100 ms, at most 5 turns. Without it the game measures the latency on its clock.", cxxopts::value<uint32_t>())
		("sim-gods-need-no-temple", "Tests: a god with no temple stays in a network game, for a land that makes no temple at its start (a story land). Each computer of a network game needs the same switch.")
		("sim-temple-loss", "Tests: at a turn, the temple of a player starts its destruction, as PLAYER:TURN (for example 1:300, the player from 0), or of each god of a range of players, as FIRST-LAST:TURN. Each computer of a network game needs the same switch.", cxxopts::value<std::string>())
		("sim-time-limit", "Tests: the time limit of a network game in minutes, in place of the default 30. A client of a game server takes the time limit of the server.", cxxopts::value<uint32_t>())
		("sim-conditions", "Tools: the winning conditions of a network game, as the host picks them: [LAND:]NAME=VALUE,... with the names of Online Maps/ConditionTemplate.txt or their numbers from 0 (for example WC_HOUSES_BUILT=3,WC_GROW_TREES=5). A client of a game server takes the conditions of the server.", cxxopts::value<std::string>())
		("sim-leave-at", "Tests: at this turn the player of a network game leaves it as a player does, by Escape, Exit Online Game and Leave Game.", cxxopts::value<uint32_t>())
		("sim-info-box-back-at", "Tests: at this turn the player of a network game clicks Back in the land information box. The player leaves the network game.", cxxopts::value<uint32_t>())
		("sim-account-editor", "Tools: the game acts as a build that players get, with a signed-in account that has the editor right (granted) or does not have it (refused). Use it to check the editor rule of a single player game.", cxxopts::value<std::string>())
		("sim-account-debugger", "Tools: the game acts as a build that players get, with a signed-in account that has the debugger right (granted) or does not have it (refused). Use it to check the rule of the debug menu bar of a single player game.", cxxopts::value<std::string>())
		("sim-still-hand", "Tools: the hand stays where it starts and does not follow the pointer, so that runs at other frame rates get the same input from the hand.")
		("sim-no-hand-reports", "Tools: the player's computer sends no report of its hand and its view in its commands, in a network game and in a single player game. The reports carry the camera, which moves at each frame, so two runs with the same seed get the same commands only with this switch.")
		("sim-checksums", "Tools: write the checksum of the synced world at the end of each turn to this file, as JSON lines (- for the standard output, as the web build needs). Two builds that play the same land, seed and commands must write the same lines.", cxxopts::value<std::string>())
		("sim-checksum-parts", "Tools: with --sim-checksums, also write the hash of each part of the synced world and the synced seed, draws, music and land, to find the part where two builds part.")
		("sim-checksum-fields", "Tools: as --sim-checksum-parts, and the hash of each field of each component too.")
		("sim-checksum-dump", "Tools: with --sim-checksums, write each field of each row of some components at one turn, as TURN:Component,Component (for example 7:CreatureMindState), to compare two builds value by value.", cxxopts::value<std::string>())
		("sim-frame-guard", "Tools: log each frame step that changes the synced world, and the components that it changes. The synced world must change only in the game turns. The run is slower.")
		("sim-frame-guard-fields", "Tools: as --sim-frame-guard, and the fields of the components too.")
		("sim-frame-guard-systems", "Tools: as --sim-frame-guard, and the saved state of each system too. A system can keep state that the turns read outside the registry.")
		("sim-frame-guard-from", "Tools: the turn at which --sim-frame-guard starts to look (0 by default).", cxxopts::value<uint32_t>()->default_value("0"))
		("sim-all-computer-gods", "Tools: every god with a citadel is a computer god, also the god of this computer, and no human plays (the AI soak). The hand of this computer does nothing.")
		("sim-ai-seed", "Tools: the seed of the personalities of the computer gods (the AI soak).", cxxopts::value<uint32_t>())
		("sim-random-alignment-slots", "Tools: the god slots from 0 whose computer god and its creature start at a random alignment in a tool run, such as 1,2.", cxxopts::value<std::string>())
		("sim-world-seed", "Tools: start the synced seed of each map at this value, in place of the 0 of the game, so that a story land has another life for each value. Not for a network game.", cxxopts::value<uint32_t>())
		("sim-play-commands", "Tools: do the commands of this file (as --sim-commands writes it) at their turns, and no command of the player of this computer, as a computer that only receives the commands of a network game.", cxxopts::value<std::string>())
		("sim-trace-draws", "Tools: write each draw on the synced random seed to this file, with its turn and the place of its call in the source (tools/sim/draw_trace.py compares two files).", cxxopts::value<std::string>());
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	// The testbed and its scenarios are developer tools: a build without them has no such options
	options.add_options("Developer")
		("testbed", "Start on the flat creature testbed, a plane with a lake, instead of a level.")
		("landgen", "Start on the land that the land generator makes from this seed, instead of a level: an island with mountains, rivers, lakes and biomes. The game folder must have the landscapes of the story. Choices can follow the seed as in the path of a generated land, such as 7;trees=4000 for 40 times the stands of trees.", cxxopts::value<std::string>())
		("scenario", "Start on the testbed and run the testbed scenario of this id, such as benchmark.creatures_100.", cxxopts::value<std::string>())
		("join-name", "With --join on the local network (no ticket), send this profile name to the game server in place of the name of a profile. The server refuses an empty name, a name with a control character and a name of more than 64 bytes.", cxxopts::value<std::string>())
		("scenario-check", "With --scenario, run the scenario's checks of its own outcome, write their report to the console, and quit with the exit code 0 when they pass, 1 when one fails, 2 when the scenario states none. Tools and the merge train use this.")
		("benchmark-warmup", "With --scenario, the frames a benchmark's crowd settles for once spawned, before it is measured.", cxxopts::value<uint32_t>()->default_value("120"))
		("benchmark-frames", "With --scenario, the frames of a benchmark measured.", cxxopts::value<uint32_t>()->default_value("600"))
		("scenario-hide-window", "With --scenario, keep the testbed's window of scenarios closed, so the view is clear.")
		("list-scenarios", "Tools: write the id of each testbed scenario, one on each line, and stop.")
		("benchmark-out", "With --scenario, where a benchmark writes its results (with .json and .csv after it); the game quits once they are written.", cxxopts::value<std::string>());
	options.add_options("Developer")
		("sim-row-dump", "Tools: keep each field of each row of the synced world of the last turns, and write the rows of a turn to this file when the world parts from the server's world (tools/sim/row_dump.py compares two files).", cxxopts::value<std::string>())
		("sim-row-dump-turn", "Tools: with --sim-row-dump, also write the rows of this turn.", cxxopts::value<uint32_t>())
		("sim-row-dump-keep", "Tools: with --sim-row-dump, the count of the last turns of which the dump keeps the rows.", cxxopts::value<uint32_t>()->default_value("8"))
		("sim-world-states", "Tools: write the world state of this computer to this folder at the end of each turn of --sim-world-state-turns, with a map of its synced bytes (tools/sim/save_diff.py --synced compares two computers).", cxxopts::value<std::string>())
		("sim-world-state-turns", "Tools: with --sim-world-states, the turns, such as 250 or 100,250,400.", cxxopts::value<std::string>())
		("sentry-test-error", "Developers: after the start, throw an exception with the message \"Sentry test error\" and the time, to test the error reports. The player's option for the reports must be on.")
		("sentry-test-trap", "Developers: after the start, stop the game with a trap of the processor (in the web game, a trap of the WebAssembly code), to test the crash reports. The player's option for the reports must be on.")
		("turn-api-check", "Developers: find the turn code that uses the graphics, the renderer or the audio directly, not through the queue of the main thread. report: the log gets each place and its count as the game ends. fail: the first such call stops the game.", cxxopts::value<std::string>())
		("draw-read-check", "Developers: find the reads of the registries of the world in the draw of the scene and of the film. The draw must read only the drawn copy. report: the log gets each kind of read and its count as the game ends. fail: the first such read stops the game.", cxxopts::value<std::string>())
		("turn-beside-draw", "Developers: on (the default): the turns of the next frame play on another thread beside the encode of the draw of this frame, on all lands (deviation row 153). A pause, a speed change, an inspector edit or a hand click then acts one turn later. off: the turns always play in their frame. auto: beside the draw on the map for 32 gods only. Give the value after a \"=\" or as the next word. With no value, the switch is on.", cxxopts::value<std::string>()->default_value("on")->implicit_value("on"))
		("encode-overlap", "Developers: on (the default): with the Maximum detail option on, the encode of a frame for the graphics runs on another thread beside the steps of the next frame (deviation row 294). The picture then shows one frame after the input. off: the frame encodes in its own frame. Give the value after an equals sign, such as --encode-overlap=off. With no value, the switch is on.", cxxopts::value<std::string>()->default_value("on")->implicit_value("on"));
#endif
	options.add_options("Developer")
		("sim-record", "Tools: write the run record to this file, as JSON lines: the player's creature, the counts, the times and the problems that the stability checks find. Starts the inspector on a free port when --inspect-port is not given.", cxxopts::value<std::string>())
		("sim-record-every", "Tools: with --sim-record, write a record each time this many game turns go by.", cxxopts::value<uint32_t>()->default_value("100"))
		("sim-record-fields-every", "Tools: with --sim-record, the record reads every field of the creature (its state hash, its lists and the checks of its numbers) only on the turns that this number divides. The other records keep the rest of the creature.", cxxopts::value<uint32_t>()->default_value("1"))
		("sim-start-paused", "Tools: each land starts paused, before any of its frames, for a tool that steps the run through the inspector.")
		("sim-hash-parts", "Tools: with --sim-record, also keep in each record the hash of the transforms of the entities of each component, to find what made two runs part.")
		("sim-hash-fields", "Tools: as --sim-hash-parts, and the synced hash of each field of each component too. The records get large: use it with few records.")
		("sim-record-input", "Tools: record the input that the game makes from the first frame of the first land on (also the input of the fight autopilot), and write it to this file as the game ends, as --sim-input reads it.", cxxopts::value<std::string>())
		("sim-input", "Tools: works alone and starts the inspector on a free port when --inspect-port is not given. The first land makes the recorded input of this file from its first frame on, as the inspector's input.replay. The file is a list of {frame, event}, as input.record answers it.", cxxopts::value<std::string>())
		("sim-commands", "Tools: write the commands of each turn to this file, as JSON lines, for a dedicated server that does the same commands (openblack-server --commands).", cxxopts::value<std::string>())
		("sim-limits", "Tools: with --sim-record, the JSON table of how long a plan or an activity can stay the same (tools/sim/stuck_limits.json).", cxxopts::value<std::string>())
		("inspect-port", "Start the debug inspector on this port of 127.0.0.1 (0 for any free port), for agents and tools to query and control the game. The player's mouse and keyboard are kept out while a client is connected; Ctrl+Alt+Shift+F12 takes the game back.", cxxopts::value<uint16_t>())
		("inspect-lock-input", "With --inspect-port, keep the player's mouse and keyboard out from the start, as for a headless scenario run.")
		("inspect-allow-player-input", "With --inspect-port, never keep the player's mouse and keyboard out.")
		("screenshot-root", "Where the inspector keeps pictures by feature, with their catalogue (default OPENBLACK_SCREENSHOT_ROOT, or E:/openblack/screenshots when E: is there).", cxxopts::value<std::string>())
		("fight-autopilot", "Start the fight autopilot, which fights for the player with the real mouse: lesson, aggressive, random or sequence. Starts the inspector on a free port when --inspect-port is not given.", cxxopts::value<std::string>())
		("fight-autopilot-seed", "The seed of the fight autopilot's random choices.", cxxopts::value<uint32_t>()->default_value("1"))
		("fight-autopilot-stage", "The stage of the fight lesson that the autopilot starts at: hit, hits, block, step or bout.", cxxopts::value<std::string>())
		("fight-autopilot-sequence", "The moves of the sequence policy, as seconds:move pairs divided by commas (\"1:high,2.5:block,4:step_back\").", cxxopts::value<std::string>())
		("fight-transcript-dir", "Write the transcript of each creature fight to this folder, as one file of JSON lines a fight. Starts the inspector on a free port when --inspect-port is not given.", cxxopts::value<std::string>());
	// clang-format on

	try
	{
		// The switches of the original game, such as -NEWGAME, are read from the whole command line. They are then taken
		// out, so that only openblack's own options are left for the parse.
		args.launchSwitches = openblack::launch_switches::Scan(CommandLineText(argc, argv));
		std::vector<char*> ownArguments;
		for (auto* argument : std::span(argv, static_cast<size_t>(argc)))
		{
			if (ownArguments.empty() || !openblack::launch_switches::IsSwitchArgument(argument))
			{
				ownArguments.push_back(argument);
			}
		}
		// An option with an optional value takes the value that follows it as well as the value after a "="
		std::vector<std::string> joinedStorage;
		{
			const std::vector<std::string_view> texts(ownArguments.begin(), ownArguments.end());
			joinedStorage =
			    openblack::developer_tools::JoinOptionalValues(texts, openblack::developer_tools::k_OptionalValueOptions);
			ownArguments.clear();
			for (auto& text : joinedStorage)
			{
				ownArguments.push_back(text.data());
			}
		}
		// A build without the developer tools ignores the developer options and their values. The game log tells which.
		if constexpr (!openblack::developer_tools::k_Built)
		{
			const std::vector<std::string_view> texts(ownArguments.begin(), ownArguments.end());
			auto filtered =
			    openblack::developer_tools::FilterDeveloperOptions(texts, openblack::developer_tools::k_DeveloperOptions);
			std::vector<char*> kept;
			kept.reserve(filtered.kept.size());
			std::ranges::transform(filtered.kept, std::back_inserter(kept),
			                       [&ownArguments](size_t index) { return ownArguments[index]; });
			ownArguments = std::move(kept);
			args.ignoredDeveloperOptions = std::move(filtered.ignored);
		}
		auto result = options.parse(static_cast<int>(ownArguments.size()), ownArguments.data());
		if (result["help"].as<bool>())
		{
			// The help of a build without the developer tools shows only the options of the player
			std::cout << (openblack::developer_tools::k_Built ? options.help() : options.help({""})) << '\n' << std::flush;
			returnCode = EXIT_SUCCESS;
			return false;
		}
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		if (result.count("list-scenarios") != 0)
		{
			for (const auto& id : openblack::testbed_scenarios::ScenarioIds())
			{
				std::cout << id << '\n';
			}
			std::cout << std::flush;
			returnCode = EXIT_SUCCESS;
			return false;
		}
#endif

		// pick a sane renderer based on the user os
		openblack::GraphicsBackend graphicsBackend;
#ifdef _APPLE_
		graphicsBackend = openblack::GraphicsBackend::Metal;
#else
		graphicsBackend = openblack::GraphicsBackend::Vulkan;
#endif
		if constexpr (openblack::k_Platform == openblack::Platform::Web)
		{
			// The web build draws with WebGPU. When the browser gives no WebGPU device, bgfx uses WebGL 2. The page also
			// selects WebGL 2 on the command line when it finds no WebGPU adapter.
			graphicsBackend = openblack::GraphicsBackend::WebGPU;
		}

		// allow user to specify a renderer
		if (result.count("backend-type") != 0)
		{
			const auto name = result["backend-type"].as<std::string>();
			if (const auto backend = openblack::ParseGraphicsBackend(name))
			{
				graphicsBackend = *backend;
			}
			else
			{
				throw cxxopts::exceptions::parsing("Unknown backend '" + name +
				                                   "': use Vulkan (VK), Direct3D12 (D3D12, DX12), Direct3D11 (D3D11, DX11), "
				                                   "OpenGL (GL), Metal or Noop");
			}
		}

		static const std::map<std::string_view, openblack::windowing::DisplayMode> k_DisplayModeLookup = {
		    std::pair {"windowed", openblack::windowing::DisplayMode::Windowed},
		    std::pair {"fullscreen", openblack::windowing::DisplayMode::Fullscreen},
		    std::pair {"borderless", openblack::windowing::DisplayMode::Borderless},
		};

		openblack::windowing::DisplayMode displayMode;
		auto displayModeIter = k_DisplayModeLookup.find(result["window-mode"].as<std::string>());
		if (displayModeIter != k_DisplayModeLookup.cend())
		{
			displayMode = displayModeIter->second;
		}
		else
		{
			throw cxxopts::exceptions::no_such_option(result["window-mode"].as<std::string>());
		}

		std::array<spdlog::level::level_enum, openblack::k_LoggingSubsystemStrs.size()> logLevels;
		{
			std::map<std::string, spdlog::level::level_enum> logLevelMap;
			logLevelMap.insert_or_assign("all", spdlog::level::debug);
			for (const auto& levelStr : result["log-level"].as<std::vector<std::string>>())
			{
				const auto delim = levelStr.find_first_of('=');
				const auto key = delim == std::string::npos ? "all" : levelStr.substr(0, delim);
				const auto value = spdlog::level::from_str(delim == std::string::npos ? levelStr : levelStr.substr(delim + 1));
				logLevelMap.insert_or_assign(key, value);
			}

			const auto all = logLevelMap["all"];
			for (auto& level : logLevels)
			{
				level = all;
			}
			// TODO (#749) use std::views::enumerate
			for (size_t i = 0; const auto& str : openblack::k_LoggingSubsystemStrs)
			{
				const auto iter = logLevelMap.find(str.data());
				if (iter != logLevelMap.cend())
				{
					logLevels.at(i) = iter->second;
				}
				++i;
			}
		}

		args.executablePath = argv[0];
#if defined(__EMSCRIPTEN__)
		if (result.count("game-path") == 0)
		{
			// In a web browser the game reads the folder that the page gives
			args.gamePath = std::string(openblack::web::k_GamePath);
		}
		else
#endif
		    if (result.count("game-path") == 0)
		{
#ifdef _WIN32
			// if we're on windows we can find the install path
			DWORD dataLen = 0;
			LSTATUS status = RegGetValue(HKEY_CURRENT_USER, "SOFTWARE\\Lionhead Studios Ltd\\Black & White", "GameDir",
			                             RRF_RT_REG_SZ, nullptr, nullptr, &dataLen);
			if (status == ERROR_SUCCESS)
			{
				// The string owns the buffer, so that nothing stays allocated after the read
				std::string path(dataLen, '\0');
				status = RegGetValue(HKEY_CURRENT_USER, "SOFTWARE\\Lionhead Studios Ltd\\Black & White", "GameDir",
				                     RRF_RT_REG_SZ, nullptr, path.data(), &dataLen);
				path.resize(status == ERROR_SUCCESS ? std::char_traits<char>::length(path.c_str()) : 0);
				args.gamePath = std::move(path);
			}
			else
#endif
			{
				// With no folder of the game, the game shows the first-start window, which gets the game files from the
				// site (deviation 313). Without a window or a site, the game shows the message of the missing folder.
				args.gamePath.clear();
			}
		}
		// NOLINTNEXTLINE(readability-misleading-indentation): the preprocessor branch above gives this indent
		else
		{
			args.gamePath = result["game-path"].as<std::string>();
		}

		{
			const auto text = result["edition"].as<std::string>();
			const auto edition = openblack::edition::Parse(text);
			if (!edition.has_value())
			{
				throw cxxopts::exceptions::parsing("Unknown edition '" + text + "': use base or creature-isle");
			}
			args.edition = *edition;
		}
		if (result.count("creature-isle-path") != 0)
		{
			args.creatureIslePath = result["creature-isle-path"].as<std::string>();
		}

		if (result.count("seed") != 0)
		{
			args.seed = result["seed"].as<uint32_t>();
		}
		args.networkGame = result.count("sim-network-game") != 0;
		if (result.count("throw-lead-latency-ms") != 0)
		{
			args.throwLeadLatencyMs = result["throw-lead-latency-ms"].as<uint32_t>();
		}
		if (result.count("join") != 0)
		{
			args.networkJoin = openblack::ecs::systems::NetworkJoin {
			    .url = result["join"].as<std::string>(),
			    .ticket = JoinTicketOf(result),
			    .gamePassword = {},
			    .name = JoinNameOf(result),
			    .testAuthorities =
			        result.count("join-test-ca") != 0 ? std::optional(result["join-test-ca"].as<std::string>()) : std::nullopt,
			    .partAt =
			        result.count("join-part-at") != 0 ? std::optional(result["join-part-at"].as<uint32_t>()) : std::nullopt,
			    .partAgain = result.count("join-part-again") != 0,
			    .testCreatureFile = result.count("join-creature") != 0
			                            ? std::optional(result["join-creature"].as<std::string>())
			                            : std::nullopt,
			    .origin = openblack::online::GameOrigin::Lan,
			    .serverKey = JoinKeyOf(result),
			    .testBuildId = result.count("join-build-id") != 0 ? std::optional(result["join-build-id"].as<std::string>())
			                                                      : std::nullopt,
			    .testLoadDelaySeconds = result.count("join-load-delay") != 0
			                                ? std::optional(result["join-load-delay"].as<uint32_t>())
			                                : std::nullopt,
			};
			// A ticket of the lobby makes the game a game of the internet lobby
			args.networkJoin->origin = openblack::online::OriginOfJoin(args.networkJoin->ticket);
		}
		if (result.count("sim-fast") != 0 || result.count("sim-frame-ms") != 0 || result.count("sim-until-turn") != 0)
		{
			openblack::sim_run::Request simulation {};
			simulation.settings.fast = result["sim-fast"].as<bool>();
			simulation.settings.drawEvery = result["sim-draw-every"].as<uint32_t>();
			if (result.count("sim-frame-ms") != 0)
			{
				const auto frameTime = openblack::sim_run::FrameTimeFromMs(result["sim-frame-ms"].as<double>());
				if (!frameTime.has_value())
				{
					throw cxxopts::exceptions::parsing("--sim-frame-ms is a number of milliseconds from 1 to 1000");
				}
				simulation.frameTime = frameTime;
			}
			else if (simulation.settings.fast)
			{
				simulation.frameTime = std::chrono::milliseconds(openblack::sim_run::k_DefaultFastFrameMs);
			}
			simulation.settings.paceToWallClock = !simulation.settings.fast && simulation.frameTime.has_value();
			if (result.count("sim-until-turn") != 0)
			{
				simulation.settings.untilTurn = result["sim-until-turn"].as<uint32_t>();
			}
			simulation.settings.stillHand = result.count("sim-still-hand") != 0;
			simulation.settings.godsNeedNoTemple = result.count("sim-gods-need-no-temple") != 0;
			if (result.count("sim-temple-loss") != 0)
			{
				simulation.settings.templeLoss =
				    openblack::sim_run::ParseTempleLoss(result["sim-temple-loss"].as<std::string>());
			}
			if (result.count("sim-time-limit") != 0)
			{
				simulation.settings.timeLimit = result["sim-time-limit"].as<uint32_t>();
			}
			if (result.count("sim-conditions") != 0)
			{
				// A run with no server reads no limits of a land, so each condition needs its value
				const auto conditions = openblack::sim_run::ParseConditions(result["sim-conditions"].as<std::string>());
				auto picks = conditions.has_value() ? openblack::sim_run::PicksWithValues(*conditions) : std::nullopt;
				if (!picks.has_value())
				{
					std::cerr << "The winning conditions of --sim-conditions are not NAME=VALUE,... with each condition once."
					          << '\n';
					returnCode = EXIT_FAILURE;
					return false;
				}
				simulation.settings.conditions = std::move(*picks);
			}
			if (result.count("sim-leave-at") != 0)
			{
				simulation.settings.leaveAt = result["sim-leave-at"].as<uint32_t>();
			}
			if (result.count("sim-info-box-back-at") != 0)
			{
				simulation.settings.landInfoBoxBackAt = result["sim-info-box-back-at"].as<uint32_t>();
			}
			if (result.count("sim-checksums") != 0)
			{
				simulation.checksumsPath = std::filesystem::path(result["sim-checksums"].as<std::string>());
				simulation.checksumParts = result.count("sim-checksum-fields") != 0 ? openblack::sim_run::HashDetail::Fields
				                           : result.count("sim-checksum-parts") != 0
				                               ? openblack::sim_run::HashDetail::Components
				                               : openblack::sim_run::HashDetail::None;
			}
			if (result.count("sim-checksum-dump") != 0)
			{
				const auto text = result["sim-checksum-dump"].as<std::string>();
				const auto colon = text.find(':');
				if (colon == std::string::npos)
				{
					throw cxxopts::exceptions::parsing("--sim-checksum-dump is TURN:Component,Component");
				}
				std::vector<std::string> components;
				for (size_t at = colon + 1; at <= text.size();)
				{
					const auto comma = std::min(text.find(',', at), text.size());
					if (comma > at)
					{
						components.emplace_back(text.substr(at, comma - at));
					}
					at = comma + 1;
				}
				simulation.checksumDump = std::make_pair(static_cast<uint32_t>(std::stoul(text.substr(0, colon))), components);
			}
			simulation.frameGuardSystems = result.count("sim-frame-guard-systems") != 0;
			simulation.frameGuard = result.count("sim-frame-guard-fields") != 0 ? openblack::sim_run::HashDetail::Fields
			                        : result.count("sim-frame-guard") != 0 || simulation.frameGuardSystems
			                            ? openblack::sim_run::HashDetail::Components
			                            : openblack::sim_run::HashDetail::None;
			simulation.frameGuardFrom = result["sim-frame-guard-from"].as<uint32_t>();
			simulation.soak.allComputerGods = result.count("sim-all-computer-gods") != 0;
			if (result.count("sim-ai-seed") != 0)
			{
				simulation.soak.aiSeed = result["sim-ai-seed"].as<uint32_t>();
			}
			if (result.count("sim-random-alignment-slots") != 0)
			{
				auto slots = openblack::computer_player::ParseSlotList(result["sim-random-alignment-slots"].as<std::string>());
				if (!slots.has_value())
				{
					std::cerr << "--sim-random-alignment-slots needs god slots from 0 with a comma between them" << '\n';
					returnCode = EXIT_FAILURE;
					return false;
				}
				simulation.randomAlignmentSlots = std::move(*slots);
			}
			if (result.count("sim-world-seed") != 0)
			{
				simulation.worldSeed = result["sim-world-seed"].as<uint32_t>();
			}
#if defined(OPENBLACK_DEVELOPER_TOOLS)
			if (result.count("sim-row-dump") != 0)
			{
				simulation.rowDumpPath = std::filesystem::path(result["sim-row-dump"].as<std::string>());
				simulation.rowDump.keptTurns = result["sim-row-dump-keep"].as<uint32_t>();
				if (result.count("sim-row-dump-turn") != 0)
				{
					simulation.rowDump.atTurn = result["sim-row-dump-turn"].as<uint32_t>();
				}
			}
			if (result.count("sim-world-states") != 0)
			{
				const auto turns =
				    result.count("sim-world-state-turns") != 0
				        ? openblack::world_state_at_turn::ParseTurns(result["sim-world-state-turns"].as<std::string>())
				        : std::nullopt;
				if (!turns.has_value())
				{
					std::cerr << "--sim-world-states needs --sim-world-state-turns with a list such as 100,250" << '\n';
					returnCode = EXIT_FAILURE;
					return false;
				}
				simulation.worldStates = openblack::world_state_at_turn::Settings {
				    .turns = *turns, .folder = std::filesystem::path(result["sim-world-states"].as<std::string>())};
			}
#endif
			if (result.count("sim-trace-draws") != 0)
			{
				simulation.traceDrawsPath = std::filesystem::path(result["sim-trace-draws"].as<std::string>());
			}
			args.simulation = simulation;
		}

#if defined(OPENBLACK_DEVELOPER_TOOLS)
		if (result.count("turn-api-check") != 0)
		{
			const auto check = result["turn-api-check"].as<std::string>();
			if (check == "report")
			{
				args.turnApiCheck = openblack::TurnApiCheck::Report;
			}
			else if (check == "fail")
			{
				args.turnApiCheck = openblack::TurnApiCheck::Fail;
			}
			else if (check != "off")
			{
				throw cxxopts::exceptions::parsing("--turn-api-check is off, report or fail");
			}
		}
		if (result.count("draw-read-check") != 0)
		{
			const auto check = result["draw-read-check"].as<std::string>();
			if (check == "report")
			{
				args.drawReadCheck = openblack::ecs::DrawReadCheck::Report;
			}
			else if (check == "fail")
			{
				args.drawReadCheck = openblack::ecs::DrawReadCheck::Fail;
			}
			else if (check != "off")
			{
				throw cxxopts::exceptions::parsing("--draw-read-check is off, report or fail");
			}
		}
		if (const auto mode = openblack::turn_beside_draw::ModeOf(result["turn-beside-draw"].as<std::string>());
		    mode.has_value())
		{
			args.turnBesideDraw = *mode;
		}
		else
		{
			throw cxxopts::exceptions::parsing("--turn-beside-draw is on, off or auto");
		}
		if (const auto overlap = result["encode-overlap"].as<std::string>(); overlap == "on" || overlap == "off")
		{
			args.encodeOverlap = overlap == "on";
		}
		else
		{
			throw cxxopts::exceptions::parsing("--encode-overlap is on or off");
		}
#endif
		if (result.count("screenshot-frame") != 0)
		{
			const openblack::screenshot_series::Series series {
			    .first = result["screenshot-frame"].as<uint32_t>(),
			    .count = std::max(1u, result["screenshot-count"].as<uint32_t>()),
			    .every = std::max(1u, result["screenshot-every"].as<uint32_t>()),
			    .path = result["screenshot-path"].as<std::filesystem::path>(),
			};
			args.requestScreenshot = std::make_pair(series.first, openblack::screenshot_series::PathOf(series, series.first));
			if (series.count > 1)
			{
				args.screenshotSeries = series;
			}
		}
		if (result.count("device-restore-frame") != 0)
		{
			args.deviceRestoreFrame = result["device-restore-frame"].as<uint32_t>();
		}
		if (result.count("device-loss-frame") != 0)
		{
			args.deviceLossFrame = result["device-loss-frame"].as<uint32_t>();
		}
		if (result.count("resize-window") != 0)
		{
			const auto text = result["resize-window"].as<std::string>();
			uint32_t frame = 0;
			int width = 0;
			int height = 0;
			const auto* const end = text.data() + text.size();
			auto read = std::from_chars(text.data(), end, frame);
			bool parsed = read.ec == std::errc() && read.ptr != end && *read.ptr == ':';
			if (parsed)
			{
				read = std::from_chars(read.ptr + 1, end, width);
				parsed = read.ec == std::errc() && read.ptr != end && *read.ptr == 'x';
			}
			if (parsed)
			{
				read = std::from_chars(read.ptr + 1, end, height);
				parsed = read.ec == std::errc() && read.ptr == end;
			}
			if (!parsed || width <= 0 || height <= 0)
			{
				throw cxxopts::exceptions::parsing("--resize-window is FRAME:WIDTHxHEIGHT, for example 300:1600x900");
			}
			args.resizeWindow = std::make_pair(frame, glm::ivec2(width, height));
		}

		args.windowWidth = result["width"].as<uint16_t>();
		args.windowHeight = result["height"].as<uint16_t>();
		args.guiScale = result["ui-scale"].as<float>();
		args.vsync = result["vsync"].as<bool>();
		args.detailLevel = static_cast<uint8_t>(std::min<uint16_t>(result["detail-level"].as<uint16_t>(), 6));
		args.displayMode = displayMode;
		args.givenOnCommandLine = {
		    .width = result.count("width") != 0,
		    .height = result.count("height") != 0,
		    .windowMode = result.count("window-mode") != 0,
		    .vsync = result.count("vsync") != 0,
		    .detailLevel = result.count("detail-level") != 0,
		};
		args.graphicsBackend = graphicsBackend;
		args.numFramesToSimulate = result["num-frames-to-simulate"].as<uint32_t>();
		args.logFile = result["log-file"].as<std::string>();
		args.logLevels = logLevels;
		args.startLevel = result["start-level"].as<std::string>();
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		args.startTestbed = result.count("testbed") != 0;
		if (result.count("landgen") != 0)
		{
			const auto text = result["landgen"].as<std::string>();
			args.startGeneratedLand =
			    openblack::generated_land::ChoicesOf(std::string(openblack::generated_land::k_PathPrefix) + text);
			if (!args.startGeneratedLand.has_value())
			{
				std::cerr << "--landgen needs a seed, then choices such as 7;trees=4000, not " << text << '\n';
				returnCode = EXIT_FAILURE;
				return false;
			}
		}
#endif
		args.startGodsRingMap = result.count("gods-ring-map") != 0;
		args.leaveSlotsEmpty = result.count("no-computer-gods") != 0;
		args.frameStatsInterval = result["frame-stats"].as<uint32_t>();
		args.frameStatsViews = result.count("frame-stats-views") != 0;
		args.lakeMirrors = result["lake-mirrors"].as<std::string>();
		args.aiTimesEvery = result["ai-times"].as<uint32_t>();
		if (result.count("script-lines") != 0)
		{
			args.scriptLinesPath = result["script-lines"].as<std::string>();
		}
		if (result.count("turn-step-times") != 0)
		{
			args.turnStepTimesMs = result["turn-step-times"].as<float>();
		}
		if (result.count("mind-frame-budget") != 0)
		{
			args.mindFrameBudgetMs = result["mind-frame-budget"].as<float>();
		}
		if (result.count("frame-stats-out") != 0)
		{
			args.frameStatsOut = result["frame-stats-out"].as<std::string>();
		}
		args.stageTimes = result.count("no-stage-times") == 0;
		args.warmUpFirstFrame = result.count("no-first-frame-warm-up") == 0;
		args.parallelDrawEncode = result.count("parallel-draw-encode") != 0;
		args.instanceWalk = result["instance-walk"].as<std::string>();
		args.lobbyOrigin = result["lobby"].as<std::string>();
		if (result.count("lobby-test-ca") != 0)
		{
			args.lobbyTestAuthorities = result["lobby-test-ca"].as<std::string>();
		}
		args.useInternetWeather = result["internet-weather"].as<bool>();
		if (result.count("sim-account-editor") != 0)
		{
			const auto right = result["sim-account-editor"].as<std::string>();
			if (right != "granted" && right != "refused")
			{
				throw cxxopts::exceptions::parsing("--sim-account-editor takes granted or refused");
			}
			args.simAccountEditor = right == "granted";
		}
		if (result.count("sim-account-debugger") != 0)
		{
			const auto right = result["sim-account-debugger"].as<std::string>();
			if (right != "granted" && right != "refused")
			{
				throw cxxopts::exceptions::parsing("--sim-account-debugger takes granted or refused");
			}
			args.simAccountDebugger = right == "granted";
		}
		args.showPing = result.count("show-ping") != 0;
		if (result.count("map-piece-delay-ms") != 0)
		{
			args.mapPieceDelayMs = result["map-piece-delay-ms"].as<uint32_t>();
		}
		args.dynamicTreeShadows = result.count("dynamic-tree-shadows") != 0;
		args.maximumDetail = result.count("maximum-detail") != 0;
		args.noDraw = result.count("no-draw") != 0;
		args.background = result.count("background") != 0;
		if (result.count("unlock-bonus-creatures") != 0)
		{
			const auto text = result["unlock-bonus-creatures"].as<std::string>();
			const auto unlocked = openblack::creature_swap::ParseUnlocked(text);
			if (!unlocked.has_value())
			{
				throw cxxopts::exceptions::incorrect_argument_type(text);
			}
			args.unlockedBonusCreatures = *unlocked;
		}
		args.footballAddOn = result.count("football-add-on") != 0;
		args.playVideo = result["play-video"].as<std::string>();
		args.filmSurface = result["film-surface"].as<std::string>();
		args.preIntro = result.count("pre-intro") != 0;
		args.skipLogos = result.count("skip-logos") != 0;
		if (result.count("tips-screenshot") != 0)
		{
			args.tipsScreenshot = std::filesystem::path(result["tips-screenshot"].as<std::string>());
		}
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		args.sentryTestError = result.count("sentry-test-error") != 0;
		args.sentryTestTrap = result.count("sentry-test-trap") != 0;
#endif
		args.logoEffect = result.count("logo-effect") != 0;
		args.newGame = result.count("new-game") != 0;
		args.continueGame = result.count("continue") != 0;
		if (result.count("profile-folder") != 0)
		{
			const auto folder = result["profile-folder"].as<std::string>();
			args.profileFolder = std::filesystem::path(std::u8string(folder.begin(), folder.end()));
		}
		if (result.count("skip-opening") != 0)
		{
			const auto text = result["skip-opening"].as<std::string>();
			args.newGameStart = openblack::new_game_choice::ParseNewGameStart(text);
			if (!args.newGameStart.has_value())
			{
				throw cxxopts::exceptions::incorrect_argument_type(text);
			}
		}
		if (result.count("direct-start-creature") != 0)
		{
			const auto text = result["direct-start-creature"].as<std::string>();
			const auto species = openblack::new_game_choice::ParseDirectCreature(text);
			if (!species.has_value())
			{
				throw cxxopts::exceptions::incorrect_argument_type(text);
			}
			if (!args.newGameStart.has_value())
			{
				args.newGameStart =
				    openblack::new_game_choice::NewGameStart {.answer = openblack::new_game_choice::Choice::StartNormally};
			}
			args.newGameStart->directCreature = species;
		}
		// These tool switches work also in a run that has no fixed frame time, and in a build with no inspector, such as the
		// web build: its run of the commands of a file does the commands of the file, not those of its own player
		const bool simNoHandReports = result.count("sim-no-hand-reports") != 0;
		const bool simPlayCommands = result.count("sim-play-commands") != 0;
		const bool simCommands = result.count("sim-commands") != 0;
		if (simNoHandReports || simPlayCommands || simCommands)
		{
			if (!args.simulation.has_value())
			{
				args.simulation = openblack::sim_run::Request {};
			}
			if (simCommands)
			{
				args.simulation->commandsPath = std::filesystem::path(result["sim-commands"].as<std::string>());
			}
			args.simulation->settings.noHandReports = simNoHandReports;
			if (simPlayCommands)
			{
				args.simulation->playCommandsPath = std::filesystem::path(result["sim-play-commands"].as<std::string>());
			}
		}
#if !defined(OPENBLACK_INSPECTOR)
		// A build with no inspector, such as the web build, cannot do the options that need it. It says so and stops.
		{
			std::vector<std::string> needInspector;
			for (const auto name : openblack::developer_tools::k_InspectorOptions)
			{
				if (result.count(std::string(name)) != 0)
				{
					needInspector.emplace_back(name);
				}
			}
			if (const auto error = openblack::developer_tools::InspectorOptionsError(needInspector); error.has_value())
			{
				std::cerr << *error << '\n';
				returnCode = EXIT_FAILURE;
				return false;
			}
		}
#else
		if (result.count("inspect-port") != 0)
		{
			args.inspectPort = result["inspect-port"].as<uint16_t>();
		}
		if (result.count("screenshot-root") != 0)
		{
			args.screenshotRoot = std::filesystem::path(result["screenshot-root"].as<std::string>());
		}
		if (result.count("fight-autopilot") != 0)
		{
			args.fightAutopilot = openblack::FightAutopilotRequest {
			    .policy = result["fight-autopilot"].as<std::string>(),
			    .seed = result["fight-autopilot-seed"].as<uint32_t>(),
			    .stage = result.count("fight-autopilot-stage") != 0 ? result["fight-autopilot-stage"].as<std::string>() : "",
			    .sequence =
			        result.count("fight-autopilot-sequence") != 0 ? result["fight-autopilot-sequence"].as<std::string>() : "",
			};
		}
		// A tool that steps the run holds each land before its first frame, also when the run keeps no record
		if (result["sim-start-paused"].as<bool>())
		{
			if (!args.simulation.has_value())
			{
				args.simulation = openblack::sim_run::Request {};
			}
			args.simulation->startPaused = true;
		}
		const bool simRecord = result.count("sim-record") != 0;
		const bool simInput = result.count("sim-input") != 0;
		const bool simLimits = result.count("sim-limits") != 0;
		if (simRecord || simInput || simLimits)
		{
			if (!args.simulation.has_value())
			{
				args.simulation = openblack::sim_run::Request {};
			}
			if (simRecord)
			{
				args.simulation->recordPath = std::filesystem::path(result["sim-record"].as<std::string>());
				args.simulation->recordEvery = std::max(1u, result["sim-record-every"].as<uint32_t>());
				args.simulation->recordFieldsEvery = std::max(1u, result["sim-record-fields-every"].as<uint32_t>());
				args.simulation->hashParts = result["sim-hash-fields"].as<bool>()  ? openblack::sim_run::HashDetail::Fields
				                             : result["sim-hash-parts"].as<bool>() ? openblack::sim_run::HashDetail::Components
				                                                                   : openblack::sim_run::HashDetail::None;
				if (result.count("sim-record-input") != 0)
				{
					args.simulation->recordInputPath = std::filesystem::path(result["sim-record-input"].as<std::string>());
				}
			}
			if (simInput)
			{
				args.simulation->inputPath = std::filesystem::path(result["sim-input"].as<std::string>());
			}
			if (simLimits)
			{
				args.simulation->limitsPath = std::filesystem::path(result["sim-limits"].as<std::string>());
			}
			// The record and the input replay both go through the inspector
			if ((simRecord || simInput) && !args.inspectPort.has_value())
			{
				args.inspectPort = 0;
			}
		}
		if (result.count("fight-transcript-dir") != 0)
		{
			args.fightTranscriptFolder = std::filesystem::path(result["fight-transcript-dir"].as<std::string>());
		}
		// The fight autopilot and the transcript's files need the inspector
		if (!args.inspectPort.has_value() && (args.fightAutopilot.has_value() || args.fightTranscriptFolder.has_value()))
		{
			args.inspectPort = 0;
		}
		if (result.count("inspect-lock-input") != 0)
		{
			args.inspectInputLock = openblack::input::LockMode::Locked;
		}
		else if (result.count("inspect-allow-player-input") != 0)
		{
			args.inspectInputLock = openblack::input::LockMode::Unlocked;
		}
#endif
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		if (result.count("scenario") != 0)
		{
			args.scenario = openblack::ScenarioRequest {
			    .id = result["scenario"].as<std::string>(),
			    .warmUpFrames = result["benchmark-warmup"].as<uint32_t>(),
			    .frames = std::max<uint32_t>(result["benchmark-frames"].as<uint32_t>(), 1),
			};
			args.scenario->hideWindow = result.count("scenario-hide-window") != 0;
			args.scenario->checks = result.count("scenario-check") != 0;
			if (result.count("benchmark-out") != 0)
			{
				args.scenario->results = std::filesystem::path(result["benchmark-out"].as<std::string>());
			}
		}
#endif
	}
	catch (cxxopts::exceptions::parsing& err)
	{
		std::cerr << err.what() << '\n';
		std::cerr << (openblack::developer_tools::k_Built ? options.help() : options.help({""})) << '\n';

		returnCode = EXIT_FAILURE;
		return false;
	}

	return true;
}

int main(int argc, char* argv[]) noexcept
{
#if defined(__APPLE__)
	// The game thread draws the frames that the player sees. Started from a shell, it otherwise gets the default class,
	// and on a light load macOS then moves it to the slow cores between the turns. The threads that it starts take the
	// same class.
	pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
	// Other programs must not stop the game thread for long, because then a frame goes past its time
	const openblack::thread_priority::Scope gameThreadPriority(openblack::thread_priority::k_GameThreadLevel);
	// When all processors are busy, the game threads must run before the threads of other programs
	const openblack::thread_priority::ProcessScope gameProcessPriority(openblack::thread_priority::ProcessLevel(
	    openblack::thread_priority::CurrentSystem(), openblack::thread_priority::Program::DesktopGame));
	const bool crashDialogs = openblack::crash_handler::WantsCrashDialogs(std::span(argv, static_cast<size_t>(argc)));
	if (!crashDialogs)
	{
		openblack::crash_handler::Install();
	}
	openblack::system_libraries::LoadBeforeDrivers();

	// The version goes to the standard output alone, with no banner, so that a tool can read it
	if (AsksForVersion(argc, argv))
	{
		std::cout << "openblack " << openblack::build_version::Text() << '\n' << std::flush;
		return EXIT_SUCCESS;
	}

	// clang-format off
	std::cout <<
	    "==============================================================================\n"
	    "   openblack - A modern reimplementation of Lionhead's Black & White (2001)   \n"
	    "==============================================================================\n"
	    "\n";
	// clang-format on

#if defined(__EMSCRIPTEN__)
	if (!openblack::web::PrepareFileSystem())
	{
		return EXIT_FAILURE;
	}
	openblack::crash_handler::SetReportFolder(openblack::web::CrashReportFolder());
#endif

	// The error reports stay until the end of main, after the services stop, so that an exception that ends the game
	// still gives a report
	std::optional<openblack::ErrorReportsScope> errorReports;
	try
	{
		openblack::Arguments args;
		int returnCode = EXIT_FAILURE;
		if (!parseOptions(argc, argv, args, returnCode))
		{
			return returnCode;
		}
		openblack::crash_handler::SetLogFile(args.logFile);
		errorReports.emplace(openblack::error_reports::Role::Client, args.logFile);
		const bool sentryTestError = args.sentryTestError;
		const bool sentryTestTrap = args.sentryTestTrap;
#if defined(__EMSCRIPTEN__)
		// The page gives links to the crash reports that the private storage of the site keeps, also with a log file
		openblack::crash_handler::SetReportFolder(openblack::web::CrashReportFolder());
#endif
		auto game = std::make_unique<openblack::Game>(std::move(args));
		if (!game->Initialize())
		{
			// A player who closes the first-start window stops the game with no failure
			return game->ClosedBeforeStart() ? EXIT_SUCCESS : EXIT_FAILURE;
		}
		// A developer test of the error reports. The exception goes to the crash handler as an uncaught exception.
		if (sentryTestError)
		{
			const auto now = std::chrono::system_clock::now().time_since_epoch();
			throw std::runtime_error(
			    openblack::error_reports::TestErrorMessage(std::chrono::duration_cast<std::chrono::seconds>(now).count()));
		}
		// A developer test of the crash reports. The trap goes to the crash handler as a crash of the system, and in a web
		// browser to the page as an error of the game thread.
		if (sentryTestTrap)
		{
#if defined(_MSC_VER)
			__ud2();
#else
			__builtin_trap();
#endif
		}
#if defined(__EMSCRIPTEN__)
		// In a web browser the game thread waits for the browser after each frame, so that the browser shows the frame
		switch (game->StartRun())
		{
		case openblack::Game::RunStart::Failed:
			return EXIT_FAILURE;
		case openblack::Game::RunStart::Done:
			openblack::web::ExitToHomepage();
			return EXIT_SUCCESS;
		case openblack::Game::RunStart::Play:
			break;
		}
		return openblack::web::RunFrames([&game]() { return game->RunFrame(); },
		                                 [&game]() {
			                                 game->EndRun();
			                                 openblack::web::ExitToHomepage();
			                                 return EXIT_SUCCESS;
		                                 });
#else
		if (!game->Run())
		{
			return EXIT_FAILURE;
		}
		// A run of a scenario's checks ends with the verdict as its code
		return game->GetExitCode();
#endif
	}
	catch (std::exception& e)
	{
		if (!crashDialogs)
		{
			openblack::crash_handler::ReportFatal(openblack::crash_report::CrashKind::UncaughtException, e.what(), {}, 0,
			                                      openblack::crash_report::ReadableTypeName(typeid(e)));
		}
		std::cerr << e.what() << '\n';
		openblack::ShowFatalMessage("Fatal error", e.what());
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}

#if defined(_WIN32) && !defined(_CONSOLE)
int WINAPI WinMain([[maybe_unused]] HINSTANCE hInstance, [[maybe_unused]] HINSTANCE hPrevInstance,
                   [[maybe_unused]] LPSTR lpCmdLine, [[maybe_unused]] int nShowCmd)
{
	return main(__argc, __argv);
}
#endif
