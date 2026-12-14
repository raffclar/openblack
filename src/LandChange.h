/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

/// What of the last land goes, and what stays, when another land is loaded. Black & White clears the land the same way
/// every time, but around that it does more or less depending on why the land changes: the story moving on keeps
/// everything that isn't the land's, the land menu starts the scripts again first, and a new game starts everything.
namespace openblack::land_change
{

/// Why a land is being loaded
enum class Kind
{
	/// The story moves on to its next land: the scripts go on running
	Story,
	/// A land loaded from the land menu: the challenge's scripts start again from scratch first
	FreshScripts,
	/// A new game, the game's first start included: everything starts afresh
	NewGame,
	/// A skirmish on a playground land, picked from the land menu: a new game on that land, everything starting afresh,
	/// with the challenge's scripts started again from scratch
	Skirmish,
	/// The developers' testbed: a workbench outside the game, where nothing carries over
	Testbed,
	/// A saved game loads: the save gives the whole world, so nothing of the last land carries over and no script starts.
	/// Each load starts a game as the profile picked now, and the player starts as good or evil as their profile keeps.
	SavedGame,
};

/// What becomes of the two advisors
enum class Advisors
{
	/// They carry on as they were: out, flying home or at home
	CarryOn,
	/// They are sent home, flying there as they always do
	SentHome,
	/// They start at home, out of sight, as they do in a new game
	Afresh,
};

/// What becomes of the commands that the players made on the last land and that wait for a turn
enum class Commands
{
	/// Every command goes. The new land keeps none.
	Removed,
	/// The game continues in the same session. The blocks that went before the change go. The open block stays open and
	/// goes after the turns of the frame, so that the first turn of the new land does its commands.
	OpenBlockStays,
	/// The game starts a new session. The blocks that went before the change go. The open block goes at once, so that
	/// the first turn of the new land does its commands.
	OpenBlockSent,
};

struct Rules
{
	Advisors advisors;
	/// The scripts' hold on the screen stays: their fade, their cinema bars, their texts on screen, the interface
	/// switched off
	bool scriptScreenKept;
	/// Each player's heartbeat beats on as it was, rather than starting calm
	bool heartbeatsCarried;
	/// The players go on as they were: their alignment, the miracles they have ever had, their histories. Otherwise they
	/// start afresh, neither good nor evil, with no miracles and no history
	bool playersCarried;
	/// The hand keeps the look of alignment that it shows. The game keeps one hand for all the lands of a game. A new
	/// game and a load make a new hand, which starts neutral.
	bool handLookCarried;
	/// The player starts as good or evil as their profile last kept them
	bool alignmentFromProfile;
	/// A new game starts: it is played as the profile picked now, which keeps its creature from now on, the last game's
	/// creature having been kept for the profile that game was played as
	bool gameStarts;
	/// The help's texts stay in the dialogue as they were, only their voices stopping with every other sound
	bool helpTextsKept;
	/// The game's clock runs on, at the speed it had: only the turn count starts again from 0. Otherwise the clock starts
	/// afresh at turn 0, running at the normal speed, as a new game's does
	bool gameClockRunsOn;
	/// In the first turn, the god of the player brings the creature that the player's profile keeps, to the creature home
	/// of its temple. A network game brings the creatures of its players in its own way.
	bool profileCreatureBrought;
	/// What becomes of the commands that wait for a turn. The load of a saved game keeps its commands in its own way.
	Commands commands;
	/// The entities, the reactions and the particle rules get the ids of a program that loaded no land before. The count
	/// of the synced draws starts at 0. Thus a load in a running program makes the same world, with the same ids and
	/// checksums, as the first load of a new program.
	bool freshIds;
	/// The camera, and the reports of the hand and the view that this computer sends, start again as in a new program. On
	/// every other change of land, the camera stays where it is, as in the game, but it gets a new world model, which
	/// forgets its glides and its flight.
	bool cameraAfresh;
	/// The game makes a new temple, as at the start of each game and at each load. Every scroll of the temple's rooms
	/// then starts at its top again. A change of land in the same game keeps the temple.
	bool newTemple;
};

[[nodiscard]] constexpr Rules RulesFor(Kind kind)
{
	switch (kind)
	{
	case Kind::Story:
		return {.advisors = Advisors::CarryOn,
		        .scriptScreenKept = true,
		        .heartbeatsCarried = true,
		        .playersCarried = true,
		        .handLookCarried = true,
		        .alignmentFromProfile = false,
		        .gameStarts = false,
		        .helpTextsKept = true,
		        .gameClockRunsOn = true,
		        .profileCreatureBrought = false,
		        .commands = Commands::OpenBlockStays,
		        .freshIds = false,
		        .cameraAfresh = false,
		        .newTemple = false};
	case Kind::FreshScripts:
		return {.advisors = Advisors::SentHome,
		        .scriptScreenKept = false,
		        .heartbeatsCarried = true,
		        .playersCarried = true,
		        .handLookCarried = true,
		        .alignmentFromProfile = false,
		        .gameStarts = false,
		        .helpTextsKept = false,
		        .gameClockRunsOn = false,
		        .profileCreatureBrought = false,
		        .commands = Commands::OpenBlockSent,
		        .freshIds = false,
		        .cameraAfresh = false,
		        .newTemple = false};
	case Kind::NewGame:
	case Kind::Skirmish:
		return {.advisors = Advisors::Afresh,
		        .scriptScreenKept = false,
		        .heartbeatsCarried = false,
		        .playersCarried = false,
		        .handLookCarried = false,
		        .alignmentFromProfile = true,
		        .gameStarts = true,
		        .helpTextsKept = false,
		        .gameClockRunsOn = false,
		        .profileCreatureBrought = kind == Kind::Skirmish,
		        .commands = Commands::OpenBlockSent,
		        .freshIds = false,
		        .cameraAfresh = false,
		        .newTemple = true};
	case Kind::SavedGame:
		return {.advisors = Advisors::Afresh,
		        .scriptScreenKept = false,
		        .heartbeatsCarried = false,
		        .playersCarried = false,
		        .handLookCarried = false,
		        .alignmentFromProfile = true,
		        .gameStarts = true,
		        .helpTextsKept = false,
		        .gameClockRunsOn = false,
		        .profileCreatureBrought = false,
		        .commands = Commands::Removed,
		        .freshIds = false,
		        .cameraAfresh = false,
		        .newTemple = true};
	case Kind::Testbed:
		break;
	}
	return {.advisors = Advisors::Afresh,
	        .scriptScreenKept = false,
	        .heartbeatsCarried = false,
	        .playersCarried = false,
	        .handLookCarried = false,
	        .alignmentFromProfile = false,
	        .gameStarts = false,
	        .helpTextsKept = false,
	        .gameClockRunsOn = false,
	        .profileCreatureBrought = false,
	        .commands = Commands::Removed,
	        .freshIds = true,
	        .cameraAfresh = true,
	        .newTemple = true};
}

/// Whether the god of the player brings the creature that the profile keeps, in the first turn after a saved game
/// loads. A saved skirmish loads as a skirmish, and the god tries to bring the creature again, as at the start of the
/// skirmish. When the save kept the creature of the god, the god brings no second creature. A network game saves no
/// game.
[[nodiscard]] constexpr bool LoadBringsProfileCreature(bool skirmish, bool networkGame)
{
	return skirmish && !networkGame;
}

/// Whether the player takes the alignment that the profile of this computer keeps when a saved game loads. A network
/// game does not use the profile of one computer, so that each computer loads the same world.
[[nodiscard]] constexpr bool LoadTakesProfileAlignment(bool networkGame)
{
	return RulesFor(Kind::SavedGame).alignmentFromProfile && !networkGame;
}

/// How a land picked from the land menu is loaded: a playground land starts a skirmish, a new game on it; any other land
/// is loaded with the challenge's scripts started again, the game going on
[[nodiscard]] constexpr Kind FromLandMenu(bool playgroundLand)
{
	return playgroundLand ? Kind::Skirmish : Kind::FreshScripts;
}

} // namespace openblack::land_change
