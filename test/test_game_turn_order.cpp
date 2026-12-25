/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "GameTurnOrder.h"

using namespace openblack::game_turn;

namespace
{

/// Records the steps that the turn does, in the order that it does them
class TurnRecorder
{
public:
	void operator()(Step step) { _steps.push_back(step); }

	[[nodiscard]] const std::vector<Step>& Steps() const { return _steps; }

	/// Where the step is in the record
	[[nodiscard]] std::ptrdiff_t IndexOf(Step step) const
	{
		return std::distance(_steps.begin(), std::ranges::find(_steps, step));
	}

	[[nodiscard]] bool Before(Step first, Step second) const { return IndexOf(first) < IndexOf(second); }

private:
	std::vector<Step> _steps;
};

/// The steps of the turn alone
TurnRecorder PlayTurnSteps()
{
	TurnRecorder recorder;
	PlayTurn([&recorder](Step step) { recorder(step); });
	return recorder;
}

/// The turn with the creatures' turn in the turn of the living, as the game plays it with a creature
TurnRecorder PlayOneTurn()
{
	TurnRecorder recorder;
	PlayTurn([&recorder](Step step) {
		recorder(step);
		if (step == Step::Living)
		{
			PlayCreaturesTurn([&recorder](Step creatureStep) { recorder(creatureStep); });
		}
	});
	return recorder;
}

} // namespace

TEST(GameTurnOrder, EachStepHappensOnceInATurn)
{
	const auto recorder = PlayOneTurn();
	ASSERT_EQ(recorder.Steps().size(), static_cast<size_t>(Step::_Count));
	for (size_t i = 0; i < static_cast<size_t>(Step::_Count); ++i)
	{
		const auto step = static_cast<Step>(i);
		EXPECT_EQ(std::ranges::count(recorder.Steps(), step), 1) << "step " << i;
	}
}

TEST(GameTurnOrder, TheTurnDoesItsStepsInTheOrderOfTheList)
{
	const auto recorder = PlayTurnSteps();
	ASSERT_EQ(recorder.Steps().size(), k_Turn.size());
	for (size_t i = 0; i < k_Turn.size(); ++i)
	{
		EXPECT_EQ(recorder.Steps().at(i), k_Turn.at(i).step) << "place " << i;
	}
}

TEST(GameTurnOrder, TheStepsFollowTheStagesOfTheGame)
{
	EXPECT_TRUE(InGameOrder(k_Turn));
}

TEST(GameTurnOrder, AStepOfAnEarlierStageAfterALaterOneIsOutOfOrder)
{
	constexpr std::array k_Wrong = std::to_array<Place>({
	    {.step = Step::Scripts, .stage = Stage::Scripts},
	    {.step = Step::Physics, .stage = Stage::Physics},
	});
	EXPECT_FALSE(InGameOrder(k_Wrong));
	// A step with no stage keeps its place and does not count
	constexpr std::array k_Unknown = std::to_array<Place>({
	    {.step = Step::Physics, .stage = Stage::Physics},
	    {.step = Step::Teleports, .stage = std::nullopt},
	    {.step = Step::Scripts, .stage = Stage::Scripts},
	});
	EXPECT_TRUE(InGameOrder(k_Unknown));
}

TEST(GameTurnOrder, TheHandInputComesBeforeTheTurnCountMovesOn)
{
	const auto recorder = PlayOneTurn();
	// The drawn things go back to the places of the last turn first. The commands of the players come next, then the
	// hand's own work of the turn.
	EXPECT_EQ(recorder.IndexOf(Step::DrawnPlaces), 0);
	EXPECT_EQ(recorder.IndexOf(Step::PlayerCommands), 1);
	EXPECT_EQ(recorder.IndexOf(Step::HandStillness), 2);
	EXPECT_TRUE(recorder.Before(Step::HandStillness, Step::Clock));
}

TEST(GameTurnOrder, TheHandDoesItsOwnWorkAfterTheCommandsOfTheTurn)
{
	const auto recorder = PlayOneTurn();
	// The commands of the turn come first, so a command that the hand sends in its own work waits for a later turn
	EXPECT_TRUE(recorder.Before(Step::PlayerCommands, Step::HandInterface));
	EXPECT_TRUE(recorder.Before(Step::HandStillness, Step::HandInterface));
	EXPECT_TRUE(recorder.Before(Step::HandInterface, Step::Clock));
}

TEST(GameTurnOrder, TheHandTakesAThingBeforeACreatureCanPickItUpInTheSameTurn)
{
	const auto recorder = PlayOneTurn();
	// The take of the hand is a command of the turn. It runs before the creatures take their turns, so a creature that
	// gets to the moment of its pick-up in the same turn finds the thing out of the map and does not get it.
	EXPECT_TRUE(recorder.Before(Step::PlayerCommands, Step::CreaturesTurnStart));
	EXPECT_TRUE(recorder.Before(Step::PlayerCommands, Step::Living));
}

// The share of influence that each hand keeps past the border is part of the input of the players: after the reports of
// the hands and their stillness, before the hand's own work and before the players and the computer minds act
TEST(GameTurnOrder, TheHandsKeepTheirShareOfInfluenceInTheInputOfThePlayers)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::PlayerCommands, Step::VirtualInfluence));
	EXPECT_TRUE(recorder.Before(Step::HandStillness, Step::VirtualInfluence));
	EXPECT_TRUE(recorder.Before(Step::VirtualInfluence, Step::HandInterface));
	EXPECT_TRUE(recorder.Before(Step::VirtualInfluence, Step::Clock));
	EXPECT_TRUE(recorder.Before(Step::VirtualInfluence, Step::Players));
	EXPECT_TRUE(recorder.Before(Step::VirtualInfluence, Step::ComputerPlayers));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::VirtualInfluence));
}

TEST(GameTurnOrder, TheRingsOfInfluenceTakeThePlacesOfTheirThingsAfterTheWeatherAndBeforeThePlayers)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Snow, Step::InfluenceRings));
	EXPECT_TRUE(recorder.Before(Step::InfluenceRings, Step::Players));
	// A paused turn does not move the rings, as it does not move the world
	const auto ring = std::ranges::find_if(k_Turn, [](const Place& place) { return place.step == Step::InfluenceRings; });
	EXPECT_FALSE(PlaysWhileStopped(k_Turn, static_cast<size_t>(ring - k_Turn.begin())));
}

TEST(GameTurnOrder, TheStormsMoveBeforeThePlayersAndTheClimatesAfterTheTimeOfDay)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Moon, Step::Storms));
	EXPECT_TRUE(recorder.Before(Step::Storms, Step::Snow));
	EXPECT_TRUE(recorder.Before(Step::Snow, Step::Players));
	EXPECT_TRUE(recorder.Before(Step::TimeOfDay, Step::WeatherThings));
	EXPECT_TRUE(recorder.Before(Step::WeatherThings, Step::CameraBookmarks));
	EXPECT_TRUE(recorder.Before(Step::CameraBookmarks, Step::ScriptHighlights));
	EXPECT_TRUE(recorder.Before(Step::ScriptHighlights, Step::Climates));
}

// The moon takes its place from the clock as the turn starts: before the creatures look at it, and before the clock moves
TEST(GameTurnOrder, TheMoonTakesItsPlaceBeforeTheLivingAndTheTimeOfDay)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Moon, Step::Living));
	EXPECT_TRUE(recorder.Before(Step::Moon, Step::Scripts));
	EXPECT_TRUE(recorder.Before(Step::Moon, Step::TimeOfDay));
}

TEST(GameTurnOrder, TheCameraTakesItsAlignmentAtTheEndOfThePlayersTurns)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Players, Step::TempleLooks));
	EXPECT_TRUE(recorder.Before(Step::TempleLooks, Step::PlayerAlignment));
	EXPECT_TRUE(recorder.Before(Step::WorshipSiteLooks, Step::PlayerAlignment));
	EXPECT_TRUE(recorder.Before(Step::PlayerAlignment, Step::Dances));
}

TEST(GameTurnOrder, TheFieldsAndFishFarmsComeBeforeTheTracksAndTheFootpaths)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Dances, Step::Fields));
	EXPECT_TRUE(recorder.Before(Step::Fields, Step::FishFarms));
	EXPECT_TRUE(recorder.Before(Step::FishFarms, Step::WalkPaths));
	EXPECT_TRUE(recorder.Before(Step::WalkPaths, Step::Mists));
	EXPECT_TRUE(recorder.Before(Step::Mists, Step::Footpaths));
	EXPECT_TRUE(recorder.Before(Step::Footpaths, Step::ForestGrowth));
}

// The puzzle games take their turn in the lists, after the tracks and before the footpaths
TEST(GameTurnOrder, ThePuzzleGamesComeBeforeTheFootpaths)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::WalkPaths, Step::PuzzleGames));
	EXPECT_TRUE(recorder.Before(Step::PuzzleGames, Step::Footpaths));
}

// The dice of Creature Isle look at the turn that the physics gave them at the end of the last turn
TEST(GameTurnOrder, TheDiceComeInTheListsBeforeThePhysics)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::PuzzleGames, Step::Dice));
	EXPECT_TRUE(recorder.Before(Step::Dice, Step::Physics));
}

TEST(GameTurnOrder, TheAnimalsTakeTheirTurnWithTheLivingBeforeTheFires)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::ForestGrowth, Step::Living));
	EXPECT_TRUE(recorder.Before(Step::Living, Step::Fires));
	EXPECT_TRUE(recorder.Before(Step::Fires, Step::Reactions));
	EXPECT_TRUE(recorder.Before(Step::Reactions, Step::Miracles));
}

TEST(GameTurnOrder, TheScriptsSeeTheWorldAfterTheMiraclesParticlesAndPhysics)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Miracles, Step::Particles));
	EXPECT_TRUE(recorder.Before(Step::Particles, Step::Fireflies));
	EXPECT_TRUE(recorder.Before(Step::Fireflies, Step::Physics));
	EXPECT_TRUE(recorder.Before(Step::Physics, Step::Vortices));
	EXPECT_TRUE(recorder.Before(Step::Vortices, Step::Scripts));
	EXPECT_TRUE(recorder.Before(Step::Scripts, Step::ScriptFade));
}

TEST(GameTurnOrder, TheScriptsSeeTheHandDemonstrationAtTheTimeOfTheTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Clock, Step::HandDemo));
	EXPECT_TRUE(recorder.Before(Step::HandDemo, Step::Scripts));
	EXPECT_TRUE(recorder.Before(Step::IntroLift, Step::Scripts));
}

TEST(GameTurnOrder, TheHelpComesAfterTheScriptsAndBeforeTheTimeOfDay)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::ScriptFade, Step::Advisors));
	EXPECT_TRUE(recorder.Before(Step::Advisors, Step::HandToolTips));
	EXPECT_TRUE(recorder.Before(Step::HandToolTips, Step::Banter));
	EXPECT_TRUE(recorder.Before(Step::Banter, Step::HelpProfile));
	EXPECT_TRUE(recorder.Before(Step::HelpProfile, Step::TimeOfDay));
}

TEST(GameTurnOrder, TheLateStepsOfTheTurnComeInTheGamesOrder)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Climates, Step::BeliefGained));
	EXPECT_TRUE(recorder.Before(Step::BeliefGained, Step::LosingBelief));
	EXPECT_TRUE(recorder.Before(Step::LosingBelief, Step::HeldThing));
	EXPECT_TRUE(recorder.Before(Step::HeldThing, Step::PlayerSparkles));
	EXPECT_TRUE(recorder.Before(Step::PlayerSparkles, Step::Rewards));
	EXPECT_TRUE(recorder.Before(Step::Rewards, Step::Guidance));
	EXPECT_TRUE(recorder.Before(Step::Guidance, Step::CameraChecks));
	EXPECT_TRUE(recorder.Before(Step::CameraChecks, Step::BuildingPieces));
	EXPECT_TRUE(recorder.Before(Step::BuildingPieces, Step::MusicMoods));
}

TEST(GameTurnOrder, TheEndOfTheTurnSoundsThenSavesThenEndsTheGame)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::MusicMoods, Step::PlaygroundLesson));
	EXPECT_TRUE(recorder.Before(Step::PlaygroundLesson, Step::SoundTags));
	EXPECT_TRUE(recorder.Before(Step::SoundTags, Step::Ambience));
	EXPECT_TRUE(recorder.Before(Step::Ambience, Step::Autosave));
	EXPECT_TRUE(recorder.Before(Step::Autosave, Step::GameOver));
	EXPECT_TRUE(recorder.Before(Step::GameOver, Step::WalkerLookahead));
	EXPECT_EQ(recorder.IndexOf(Step::InfluenceTurnEnd), static_cast<std::ptrdiff_t>(recorder.Steps().size()) - 3);
	// The checksum of the turn comes after all the work of the turn, just before a tool's run record
	EXPECT_EQ(recorder.IndexOf(Step::SyncChecksum), static_cast<std::ptrdiff_t>(recorder.Steps().size()) - 2);
}

TEST(GameTurnOrder, TheRunRecordSeesTheWorldAfterTheLastStepOfTheTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_EQ(recorder.IndexOf(Step::RunRecord), static_cast<std::ptrdiff_t>(recorder.Steps().size()) - 1);
}

// The real-world weather follows the turn of the game, before the walker that came up against an edge tries again
TEST(GameTurnOrder, TheRealWeatherFollowsTheTurnOfTheGame)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::GlobalStatistics, Step::RealWeather));
	EXPECT_TRUE(recorder.Before(Step::RealWeather, Step::WalkerLookahead));
}

TEST(GameTurnOrder, TheHandSpeedForTheSmokeIsPartOfTheInput)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::HandStillness, Step::ChimneySmoke));
	EXPECT_TRUE(recorder.Before(Step::ChimneySmoke, Step::Clock));
}

TEST(GameTurnOrder, TheTotemsTakeTheirTurnWithTheirTowns)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Players, Step::VillageTotems));
	EXPECT_TRUE(recorder.Before(Step::VillageTotems, Step::PlayerAlignment));
}

TEST(GameTurnOrder, TheTeleportTravellersAreDroppedAfterTheTownsAndBeforeTheComputerPlayers)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::VillageTotems, Step::Teleports));
	EXPECT_TRUE(recorder.Before(Step::Teleports, Step::ComputerPlayers));
	EXPECT_TRUE(recorder.Before(Step::Teleports, Step::Living));
	EXPECT_TRUE(recorder.Before(Step::Teleports, Step::Reactions));
}

TEST(GameTurnOrder, TheCreaturesHelpPictureAndAlignmentArePartOfTheirOwnTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreaturePlans, Step::CreatureCarryOver));
	EXPECT_TRUE(recorder.Before(Step::CreatureCarryOver, Step::CreatureWebPage));
	EXPECT_TRUE(recorder.Before(Step::CreatureWebPage, Step::CreatureAlignment));
	// So the scripts and the miracles see the alignment of this turn
	EXPECT_TRUE(recorder.Before(Step::CreatureAlignment, Step::Fires));
}

TEST(GameTurnOrder, TheLeashPullsACreatureBeforeItsBodyLivesTheTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreaturePens, Step::CreatureBreath));
	EXPECT_TRUE(recorder.Before(Step::CreatureBreath, Step::Leashes));
	EXPECT_TRUE(recorder.Before(Step::Leashes, Step::CreaturePhysiology));
	EXPECT_TRUE(recorder.Before(Step::CreaturePhysiology, Step::CreatureMinds));
}

// The map move of a creature looks at the mountains, the water and far about before the body grows in the turn. The
// creature forgets the things that went before these looks.
TEST(GameTurnOrder, TheMapMoveOfACreatureLooksAtTheLandBeforeItsBodyGrows)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Leashes, Step::CreatureMapMove));
	EXPECT_TRUE(recorder.Before(Step::CreatureMapMove, Step::CreatureMindStart));
	EXPECT_TRUE(recorder.Before(Step::CreatureMindStart, Step::CreaturePhysiology));
}

TEST(GameTurnOrder, TheAdvisorTellsOfACreatureBeforeItsDesiresChange)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreatureMinds, Step::CreatureHelp));
	EXPECT_TRUE(recorder.Before(Step::CreatureHelp, Step::CreatureDesires));
}

TEST(GameTurnOrder, ACreatureDecidesBeforeItDoesTheStepOfItsAgenda)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreatureDesires, Step::CreaturePlans));
	EXPECT_TRUE(recorder.Before(Step::CreaturePlans, Step::CreatureAgendas));
	EXPECT_TRUE(recorder.Before(Step::CreatureAgendas, Step::CreatureLocomotion));
}

TEST(GameTurnOrder, TheBodyOfACreatureFollowsItsFatnessAfterItsAction)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreatureFights, Step::CreatureBodies));
	EXPECT_TRUE(recorder.Before(Step::CreatureBodies, Step::CreatureFizz));
	// Then its body lives the turn, and takes its pose at the end
	EXPECT_TRUE(recorder.Before(Step::CreatureFizz, Step::CreatureSkin));
	EXPECT_TRUE(recorder.Before(Step::CreatureSkin, Step::CreatureMotes));
	EXPECT_TRUE(recorder.Before(Step::CreatureMotes, Step::CreatureBlood));
	// The shape that the body is drawn with follows what it became after the marks heal, before the motes, as the game's
	// creature does in its turn
	EXPECT_TRUE(recorder.Before(Step::CreatureSkin, Step::CreatureMorph));
	EXPECT_TRUE(recorder.Before(Step::CreatureMorph, Step::CreatureMotes));
	EXPECT_TRUE(recorder.Before(Step::CreatureBlood, Step::CreatureSway));
	EXPECT_TRUE(recorder.Before(Step::CreatureSway, Step::CreatureFightMoves));
	EXPECT_TRUE(recorder.Before(Step::CreatureFightMoves, Step::CreaturePoses));
}

TEST(GameTurnOrder, AFighterGetsBackStaminaAfterItsWebPage)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreatureWebPage, Step::CreatureFightStamina));
	EXPECT_TRUE(recorder.Before(Step::CreatureFightStamina, Step::CreatureAlignment));
}

TEST(GameTurnOrder, ThePartsOfTheCreaturesTurnsForNoOneCreatureComeBeforeTheLiving)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreaturesTurnStart, Step::Living));
	EXPECT_TRUE(recorder.Before(Step::ForestGrowth, Step::CreaturesTurnStart));
}

TEST(GameTurnOrder, TheTipBubbleClosesBetweenTheToolTipsAndTheBanter)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::HandToolTips, Step::TipBubble));
	EXPECT_TRUE(recorder.Before(Step::TipBubble, Step::Banter));
}

TEST(GameTurnOrder, TheAdvisorsCheerTheTurningAfterTheGuidance)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Guidance, Step::TurnCheering));
	EXPECT_TRUE(recorder.Before(Step::TurnCheering, Step::CameraChecks));
}

TEST(GameTurnOrder, TheCreaturesTurnIsPartOfTheTurnOfTheLiving)
{
	const auto turn = PlayTurnSteps();
	for (const auto step : k_CreaturesTurn)
	{
		EXPECT_EQ(std::ranges::count(turn.Steps(), step), 0) << "a creature step is not a step of the turn alone";
	}
	TurnRecorder creatures;
	PlayCreaturesTurn([&creatures](Step step) { creatures(step); });
	ASSERT_EQ(creatures.Steps().size(), k_CreaturesTurn.size());
	EXPECT_EQ(creatures.Steps().front(), Step::CreaturePens);
	EXPECT_EQ(creatures.Steps().back(), Step::CreatureAlignment);
}

TEST(GameTurnOrder, AStepCanEndTheTurnOfACreature)
{
	// In Creature Isle, a tyke that goes to a teleport stone in its leash step does no more of its turn
	TurnRecorder creatures;
	PlayCreaturesTurn([&creatures](Step step) { creatures(step); }, [](Step step) { return step == Step::Leashes; });
	EXPECT_EQ(creatures.Steps(), (std::vector<Step> {Step::CreaturePens, Step::CreatureBreath, Step::Leashes}));
	TurnRecorder whole;
	PlayCreaturesTurn([&whole](Step step) { whole(step); }, [](Step /*step*/) { return false; });
	EXPECT_EQ(whole.Steps().size(), k_CreaturesTurn.size());
}

// The body's actions play on in the creature's own turn before its pose, as its sway and its fight moves do, and its
// hands take hold of and let go of things after the pose
TEST(GameTurnOrder, TheBodysActionsPlayInTheTurnAroundThePose)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::CreatureSway, Step::CreatureBodyActions));
	EXPECT_TRUE(recorder.Before(Step::CreatureBodyActions, Step::CreatureFightMoves));
	EXPECT_TRUE(recorder.Before(Step::CreaturePoses, Step::CreatureHandMoments));
	EXPECT_TRUE(recorder.Before(Step::CreatureHandMoments, Step::CreatureCarryOver));
}

// The checksum of a network game reads the world as the turn left it, before a tool's run record
TEST(GameTurnOrder, TheChecksumComesAtTheEndOfTheTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::GlobalStatistics, Step::SyncChecksum));
	EXPECT_TRUE(recorder.Before(Step::SyncChecksum, Step::RunRecord));
}

TEST(GameTurnOrder, TheFullTurnMeasuresTheInfluenceFromTheTurnHands)
{
	// The players' commands and the hand's own work come before the influence of the turn, and measure as it does
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::DrawnPlaces));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::PlayerCommands));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::HandStillness));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::HandInterface));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::InfluenceTurnStart));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::Influence));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::CreatureHandMoments));
	EXPECT_TRUE(MeasuresInfluenceFromTurnHands(Step::HeldThing));
	// After the end of that part, the frames measure from the hand that this computer shows
	EXPECT_FALSE(MeasuresInfluenceFromTurnHands(Step::InfluenceTurnEnd));
	EXPECT_FALSE(MeasuresInfluenceFromTurnHands(Step::SyncChecksum));
}

TEST(GameTurnOrder, EachStepOfTheTurnBeforeItsEndMeasuresFromTheTurnHands)
{
	// The turn with a creature's own steps in the turn of the living
	const auto recorder = PlayOneTurn();
	const auto& steps = recorder.Steps();
	const auto end = std::ranges::find(steps, k_TurnHandsInfluenceEnd);
	ASSERT_NE(end, steps.end());
	EXPECT_TRUE(std::all_of(steps.begin(), end, MeasuresInfluenceFromTurnHands));
	EXPECT_TRUE(std::none_of(end, steps.end(), MeasuresInfluenceFromTurnHands));
}

// The frames only draw: a creature that the turn made gets its skeleton and its first pose in the turn, before the
// checksum reads the world
TEST(GameTurnOrder, ANewCreatureGetsItsFirstPoseInTheTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::DrawnPlaces, Step::CreaturesTurnStart));
	EXPECT_TRUE(recorder.Before(Step::Living, Step::CreatureShapes));
	EXPECT_TRUE(recorder.Before(Step::CreatureShapes, Step::SyncChecksum));
}

// The frames only read the map's cells: the things that the turn made go into them at the end of the turn, before the
// checksum reads the world
TEST(GameTurnOrder, TheThingsThatTheTurnMadeGoIntoTheMapAtItsEnd)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::WalkerLookahead, Step::MapCellsAtTurnEnd));
	EXPECT_TRUE(recorder.Before(Step::MapCellsAtTurnEnd, Step::SyncChecksum));
}

// A frame changes no synced thing: the light of a street lantern that the turn removed goes in the turn, after the steps
// that can remove the lantern and before the checksum reads the world
TEST(GameTurnOrder, TheLightOfARemovedLanternGoesInTheTurn)
{
	const auto recorder = PlayOneTurn();
	EXPECT_TRUE(recorder.Before(Step::Living, Step::LanternLights));
	EXPECT_TRUE(recorder.Before(Step::GameOver, Step::LanternLights));
	EXPECT_TRUE(recorder.Before(Step::LanternLights, Step::SyncChecksum));
}

// After the game is decided, the turn does only the input of the players, the turn count and the steps after the turn
TEST(GameTurnOrder, ADecidedGameDoesOnlyTheInputTheCountAndTheStepsAfterTheTurn)
{
	TurnRecorder recorder;
	PlayTurn([&recorder](Step step) { recorder(step); }, true);
	const std::vector<Step> expected {
	    Step::DrawnPlaces,      Step::PlayerCommands, Step::HandStillness, Step::VirtualInfluence,
	    Step::HandInterface,    Step::ChimneySmoke,   Step::Clock,         Step::RealWeather,
	    Step::WalkerLookahead,  Step::CreatureShapes, Step::LanternLights, Step::MapCellsAtTurnEnd,
	    Step::InfluenceTurnEnd, Step::SyncChecksum,   Step::RunRecord};
	EXPECT_EQ(recorder.Steps(), expected);
}

// When the input of the turn stops the clock, for example with a tap on the entrance of the temple, the world does not
// do its turn. The input, the turn count, the end of the turn and the steps after the turn still play.
TEST(GameTurnOrder, AnInputThatStopsTheClockSkipsTheTurnOfTheWorld)
{
	TurnRecorder recorder;
	bool stopped = false;
	PlayTurn(
	    [&recorder, &stopped](Step step) {
		    recorder(step);
		    // The commands of the players take the player into the temple
		    if (step == Step::PlayerCommands)
		    {
			    stopped = true;
		    }
	    },
	    false, [&stopped] { return stopped; });
	const std::vector<Step> expected {
	    Step::DrawnPlaces,     Step::PlayerCommands, Step::HandStillness, Step::VirtualInfluence,  Step::HandInterface,
	    Step::ChimneySmoke,    Step::Clock,          Step::SoundTags,     Step::Ambience,          Step::ScriptMusic,
	    Step::Music,           Step::Autosave,       Step::GameOver,      Step::GlobalStatistics,  Step::RealWeather,
	    Step::WalkerLookahead, Step::CreatureShapes, Step::LanternLights, Step::MapCellsAtTurnEnd, Step::InfluenceTurnEnd,
	    Step::SyncChecksum,    Step::RunRecord};
	EXPECT_EQ(recorder.Steps(), expected);
}

// The clock that stops after the clock step does not change the turn
TEST(GameTurnOrder, AClockThatStopsAfterTheClockStepPlaysTheWholeTurn)
{
	TurnRecorder recorder;
	bool stopped = false;
	PlayTurn(
	    [&recorder, &stopped](Step step) {
		    recorder(step);
		    if (step == Step::Living)
		    {
			    stopped = true;
		    }
	    },
	    false, [&stopped] { return stopped; });
	EXPECT_EQ(recorder.Steps(), PlayTurnSteps().Steps());
}

// A step with no stage after the start of the turn follows the stage before it, so a stopped clock skips it
TEST(GameTurnOrder, AStoppedClockSkipsAStepWithNoStageInTheTurnOfTheWorld)
{
	const auto index =
	    static_cast<size_t>(std::distance(k_Turn.begin(), std::ranges::find(k_Turn, Step::TownFlags, &Place::step)));
	EXPECT_FALSE(PlaysWhileStopped(k_Turn, index));
	EXPECT_TRUE(PlaysWhileStopped(k_Turn, 0));
}

// A step with no stage between two steps of the players' turns is part of the players' turns
TEST(GameTurnOrder, AStepWithNoStageFollowsTheStepBeforeIt)
{
	const auto index =
	    static_cast<size_t>(std::distance(k_Turn.begin(), std::ranges::find(k_Turn, Step::TownFlags, &Place::step)));
	EXPECT_FALSE(PlaysOnceDecided(k_Turn, index));
	EXPECT_TRUE(PlaysOnceDecided(k_Turn, 0));
}

TEST(GameTurnOrder, TheGodsGetTheirConditionsAfterTheJoinsAndBeforeTheWorldCounts)
{
	const auto recorder = PlayOneTurn();
	// The humans join with the commands of the first turn. The gods get the conditions before any step can count.
	EXPECT_TRUE(recorder.Before(Step::PlayerCommands, Step::GameConditions));
	EXPECT_TRUE(recorder.Before(Step::Clock, Step::GameConditions));
	EXPECT_TRUE(recorder.Before(Step::GameConditions, Step::Players));
	EXPECT_TRUE(recorder.Before(Step::GameConditions, Step::Living));
	// A decided game gives no conditions
	TurnRecorder decided;
	PlayTurn([&decided](Step step) { decided(step); }, true);
	EXPECT_EQ(std::ranges::count(decided.Steps(), Step::GameConditions), 0);
}

TEST(GameTurnOrder, TheThreadsStartTheFirstBlendsAfterTheCommandsAndBeforeTheSlowSteps)
{
	const auto recorder = PlayOneTurn();
	// The commands can make creatures. The threads make their first blends while the players and the temples take
	// their turns, before the creatures' steps use the blends.
	EXPECT_TRUE(recorder.Before(Step::PlayerCommands, Step::CreatureFirstBlends));
	EXPECT_TRUE(recorder.Before(Step::CreatureFirstBlends, Step::Players));
	EXPECT_TRUE(recorder.Before(Step::CreatureFirstBlends, Step::TempleLooks));
	EXPECT_TRUE(recorder.Before(Step::CreatureFirstBlends, Step::CreaturesTurnStart));
	EXPECT_TRUE(recorder.Before(Step::CreatureFirstBlends, Step::Living));
	EXPECT_EQ(std::ranges::count(recorder.Steps(), Step::CreatureFirstBlends), 1);
	// A decided game makes no creatures and starts no blends
	TurnRecorder decided;
	PlayTurn([&decided](Step step) { decided(step); }, true);
	EXPECT_EQ(std::ranges::count(decided.Steps(), Step::CreatureFirstBlends), 0);
}

// A turn that stops between two players of its players' step, and continues in later frames, does each step once and in
// the same order as a turn that does not stop. The players' step starts again at the next player each time.
TEST(GameTurnOrder, ATurnThatStopsBetweenTwoPlayersContinuesWithTheSameSteps)
{
	TurnRecorder recorder;
	std::vector<size_t> firstPlayers;
	constexpr size_t k_Players = 4;
	std::optional<TurnPlace> place = TurnPlace {};
	size_t parts = 0;
	while (place.has_value())
	{
		++parts;
		place = PlayTurnFrom(
		    *place,
		    [&recorder, &firstPlayers](Step step, size_t firstPlayer) -> std::optional<size_t> {
			    if (step != Step::Players)
			    {
				    recorder(step);
				    return std::nullopt;
			    }
			    firstPlayers.push_back(firstPlayer);
			    // Each part of the turn does one player
			    if (firstPlayer + 1 < k_Players)
			    {
				    return firstPlayer + 1;
			    }
			    recorder(step);
			    return std::nullopt;
		    },
		    [] { return false; });
	}
	EXPECT_EQ(recorder.Steps(), PlayTurnSteps().Steps());
	EXPECT_EQ(firstPlayers, (std::vector<size_t> {0, 1, 2, 3}));
	EXPECT_EQ(parts, k_Players);
}

// The place where the turn continues keeps what the turn read at its start: a decided game and a stopped clock
TEST(GameTurnOrder, ATurnThatContinuesKeepsWhatItReadAtItsStart)
{
	const auto stop = PlayTurnFrom(
	    TurnPlace {.decided = true},
	    [](Step step, size_t /*firstPlayer*/) -> std::optional<size_t> {
		    // A decided game does no players' step, so the test stops at the clock instead
		    return step == Step::Clock ? std::optional<size_t>(0) : std::nullopt;
	    },
	    [] { return true; });
	ASSERT_TRUE(stop.has_value());
	EXPECT_TRUE(stop->decided);
	EXPECT_TRUE(stop->clockStopped);
	EXPECT_EQ(k_Turn[stop->index].step, Step::Clock);
}

// A turn that never stops does all of its steps and gives no place
TEST(GameTurnOrder, ATurnThatNeverStopsGivesNoPlace)
{
	TurnRecorder recorder;
	const auto place = PlayTurnFrom(
	    TurnPlace {},
	    [&recorder](Step step, size_t firstPlayer) -> std::optional<size_t> {
		    EXPECT_EQ(firstPlayer, 0u);
		    recorder(step);
		    return std::nullopt;
	    },
	    [] { return false; });
	EXPECT_FALSE(place.has_value());
	EXPECT_EQ(recorder.Steps(), PlayTurnSteps().Steps());
}
