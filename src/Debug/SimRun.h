/*******************************************************************************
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
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/mat4x4.hpp>

#include "Common/DeveloperTools.h"
#include "ECS/GameEndConditions.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Debug/RowDump.h"
#include "Simulation/WorldStateAtTurn.h"
#endif

/// The fast simulation mode for long tool runs, such as a creature's whole life. Each frame takes a fixed game time, so a
/// frame plays the same turns at any speed. In fast mode the game plays its frames one after the other as fast as the
/// processor can, and it draws none of them or only a few. Without the mode the game runs as usual.
namespace openblack::sim_run
{

/// How much of the synced world each record of a run keeps besides its hash
enum class HashDetail : uint8_t
{
	/// Only the hash
	None,
	/// The hash of each component
	Components,
	/// The hash of each component and of each field of each component
	Fields,
};

/// Tests: at a turn, the temple of a player starts its destruction, as when its heart loses the last of its life. Each
/// computer of a network game must have the same switch, so that every world does the same at the same turn. A range of
/// players loses the temple of each god from the first player to the last player.
struct TempleLoss
{
	/// The number of the player, from 0
	uint8_t player {0};
	uint32_t turn {0};
	/// The number of the last player of a range. The same as the player for one player.
	uint8_t lastPlayer {0};
};

/// Tools: the winning conditions that a test switch gives a network game, as the host picks them. The values are checked
/// against the limits of a land in "Online Maps\ConditionTemplate.txt".
struct ConditionsRequest
{
	/// The land whose limits the values must keep to, such as "mpm_2p_1". Empty: the land of the game.
	std::string limitsLand;
	/// The conditions in the order of the text. A condition with no value takes the first value of the land.
	std::vector<game_end::SwitchedCondition> conditions;
};

/// The picks of a request that gives a value to each condition. None when a condition has no value, because only the
/// limits of a land give that value.
[[nodiscard]] std::optional<std::vector<game_end::ConditionPick>> PicksWithValues(const ConditionsRequest& request);

/// How the game runs its frames
struct Settings
{
	/// Play the frames one after the other and draw only some of them
	bool fast {false};
	/// In fast mode, draw one frame in this many (0 for no frame)
	uint32_t drawEvery {0};
	/// Without fast mode, and with a fixed frame time: wait at the end of each frame until the frame takes its game
	/// time in real time too, so that the run goes at the normal speed
	bool paceToWallClock {false};
	/// Stop the game once it gets to this turn
	std::optional<uint32_t> untilTurn;
	/// The hand stays where it starts and does not follow the pointer: the player gives no input with the hand. The
	/// frames ease the hand to the pointer, so a hand that moves gives other places at other frame rates.
	bool stillHand {false};
	/// Tools: the player's computer sends no report of its hand, its view or the thing under its hand. The reports
	/// carry the camera, and the camera moves at each frame. So two runs give other reports at other turns, and the
	/// shared worlds of two runs with the same seed and land are different until the camera stops.
	bool noHandReports {false};
	/// Tests: the loss of a temple at a turn
	std::optional<TempleLoss> templeLoss;
	/// Tests: a god with no temple stays in a network game. For tool runs of a land that makes no temple at its start,
	/// such as a story land. Each computer of a network game must have the same switch.
	bool godsNeedNoTemple {false};
	/// Tests: the time limit of a network game in minutes, in place of the default time limit. The game server sends its
	/// time limit to the clients at the start.
	std::optional<uint32_t> timeLimit;
	/// Tools: the winning conditions of a network game, in place of the host's pick. The game server sends its
	/// conditions to the clients at the start.
	std::vector<game_end::ConditionPick> conditions;
	/// Tests: at this turn the player of a network game leaves it as a player does: Escape, Exit Online Game, Leave Game
	std::optional<uint32_t> leaveAt;
	/// Tests: at this turn the player of a network game presses Back in the land information box, as a player clicks it
	std::optional<uint32_t> landInfoBoxBackAt;
};

/// What the command line asks of a simulation run
struct Request
{
	Settings settings {};
	/// Tools: the modes of the AI soak for the first land. A game that joins a game server takes them from the server.
	developer_tools::SoakTools soak;
	/// The god slots from 0 whose computer god and its creature start the first land at a random alignment, for a tool
	/// run (deviation 280). A game that joins a game server takes them from the server.
	std::vector<uint8_t> randomAlignmentSlots;
	/// Tools: the synced seed that each map starts with, in place of the 0 of the game. A story land then has another
	/// life for each value. None keeps the game's 0.
	std::optional<uint32_t> worldSeed;
	/// The game time of each frame, none for the wall clock
	std::optional<std::chrono::microseconds> frameTime;
	/// The file to write the run record to, as JSON lines
	std::optional<std::filesystem::path> recordPath;
	/// The file to write the draw trace to: each draw on the synced seed, with its turn and the place of its call
	std::optional<std::filesystem::path> traceDrawsPath;
	/// Write a record each time this many turns go by
	uint32_t recordEvery {k_DefaultRecordEvery};
	/// The record reads every field of the creature only on the turns that this number divides
	uint32_t recordFieldsEvery {1};
	/// The table of the longest time that a plan or an activity can stay the same, as JSON
	std::optional<std::filesystem::path> limitsPath;
	/// What the records keep of the hash of the parts of the world
	HashDetail hashParts {HashDetail::None};
	/// Each land starts paused, before any of its frames, for a tool that steps it through the inspector
	bool startPaused {false};
	/// The file of recorded input that the first land makes from its first frame on, as input.record answers it
	std::optional<std::filesystem::path> inputPath;
	/// Tools: the input made from the first frame of the first land on goes to this file as the game ends
	std::optional<std::filesystem::path> recordInputPath;
	/// The file to write the commands of each turn to, for a dedicated server that does the same commands (command_log)
	std::optional<std::filesystem::path> commandsPath;
	/// The file to write the checksum of each turn to (checksum_log), or "-" for the standard output
	std::optional<std::filesystem::path> checksumsPath;
	/// What the checksum of each turn keeps of the hash of the parts of the synced world
	HashDetail checksumParts {HashDetail::None};
	/// The turn at which the checksum also writes each field of each row of some components, and those components
	std::optional<std::pair<uint32_t, std::vector<std::string>>> checksumDump;
	/// The file of the commands of each turn (command_log) that the run does at their turns. The run then does no
	/// command of its own player: as a computer that only receives the commands of a network game.
	std::optional<std::filesystem::path> playCommandsPath;
	/// Tools: log each frame step that changes the synced world, with the parts (the components, or with Fields their
	/// fields) that it changes. None: no guard.
	HashDetail frameGuard {HashDetail::None};
	/// The guard starts to look at this turn, because a sample at each step is slow
	uint32_t frameGuardFrom {0};
	/// The frame write guard also looks at the saved state of each system, which is outside the registry
	bool frameGuardSystems {false};
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	/// Tools: the file of the row dump (row_dump::RowDump), and what it keeps and writes
	std::optional<std::filesystem::path> rowDumpPath;
	row_dump::Settings rowDump;
	/// Tools: the turns at which this computer writes its world state, and the folder of the files
	std::optional<world_state_at_turn::Settings> worldStates;
#endif

	static constexpr uint32_t k_DefaultRecordEvery = 100;
};

/// The game time of each frame in fast mode when the command line gives none: five frames a turn, near the 60 frames a
/// second of the screen's refresh
constexpr uint32_t k_DefaultFastFrameMs = 20;

/// The longest fixed frame time, which is the longest time the inspector also accepts
constexpr uint32_t k_LongestFrameMs = 1000;

/// The fixed frame time from a number of milliseconds with a part of a millisecond, to the nearest microsecond: none
/// when it is not from 1 to the longest frame time
[[nodiscard]] std::optional<std::chrono::microseconds> FrameTimeFromMs(double milliseconds);

/// Whether the game draws this frame. In the fast mode, the game also draws a frame when a tool asks for a picture of
/// it, because a frame that is not drawn gives no picture.
[[nodiscard]] bool DrawsFrame(const Settings& settings, uint64_t frame, bool pictureWanted = false);

/// Whether the run is at its end at this turn
[[nodiscard]] bool Finished(const Settings& settings, uint32_t turn);

/// Whether a turn-limited run ends because the temple holds the world. In a game alone, the world's turns stop while
/// the player is in the temple, so the last turn does not come. The run ends when the temple holds the clock and the
/// input of the tool is complete, because then nothing takes the player out of the temple. A network game does not stop
/// its turns, and in a run with no input from a tool, the player can still go out.
[[nodiscard]] bool EndsHeldInTemple(const Settings& settings, bool clockHeld, bool networkGame, bool toolInputDone);

/// Whether the input of the tool that runs the game is complete: the scenario of the run gave all its commands, or the
/// run plays from files and no event of a file of recorded input waits. A file of recorded input gives events by the
/// frames. A file of commands gives commands only by the turns, which do not come while the temple holds the world.
/// While a tool that steps the run holds it (paused between its steps, or in a step), the input is not complete: the
/// tool can take the player out of the temple or load a game.
[[nodiscard]] bool ToolInputDone(bool scenarioGaveAll, bool playsFiles, bool recordedInputWaits, bool toolHoldsRun);

/// Whether a turn-limited run ends because the game is over. When the player loses the temple, the script of the game's
/// end plays and then keeps the player in the save game room of the temple. The temple holds the world, and the only
/// exit from the room ends the game, so the last turn does not come.
[[nodiscard]] bool EndsAtGameOver(const Settings& settings, bool clockHeld, bool gameOver);

/// Whether the game skips a frame of a run that a tool steps through the inspector. While the tool holds the run, the
/// game is paused and the frame only gives the answers to the tool. The wall clock sets the number of these frames.
/// Thus they must not move the clock, the camera or the hand, because the turns get the camera and the hand from the
/// reports. A frame with work that the tool waits for still plays, for example a scenario to lay out or a picture.
[[nodiscard]] bool SkipsHeldFrame(bool steppedByTool, bool paused, bool workWaits);

/// Whether a frame that plays while the tool holds the run after a step with a fixed frame time only draws. Such a frame
/// gives a picture to the tool. It gets no time, and the steps of the frame that move the world, the hand and the
/// camera wait. Thus a picture shows the last stepped frame again. A scenario that waits to be laid out plays its frame.
[[nodiscard]] bool OnlyDrawsHeldFrame(bool holdsFixedStep, bool scenarioWaits);

/// Whether a frame that only draws a held run makes the things in view ready again before its picture. The frame does
/// this when it draws the things and its camera is not the camera that last made them ready, for example the camera of
/// a picture. Then the picture shows what its own camera sees, not the list of the camera of the last stepped frame.
/// The frame also does this when a tool changed the world since the things were last made ready, for example when it made
/// or moved a thing. Then the picture shows the new thing and the thing at its new place, not only their shadows.
///
/// None for the last camera means that nothing is ready: no frame made the things ready yet, or a world loaded in the
/// middle of the frame. Then a frame in play also makes them ready, because the old draw lists name models that the load
/// removed.
[[nodiscard]] bool RefreshesHeldView(bool onlyDrawsHeldFrame, bool drawsEntities, const std::optional<glm::mat4>& readyFor,
                                     const glm::mat4& drawnFrom, bool writtenSinceReady);

/// The time that a frame gives to the hand, the camera and the other animations of the frames:
/// - the fixed frame time, when the frames take a fixed time;
/// - the time of the last frame that played, when the tool held the frames before this frame;
/// - else the time that the wall clock measured since the last frame.
/// The frames that the tool holds do not play. Thus the wall clock time over them does not go into the next frame.
[[nodiscard]] std::chrono::microseconds FrameDeltaTime(std::chrono::microseconds measured, std::chrono::microseconds lastPlayed,
                                                       bool heldBefore, std::optional<std::chrono::microseconds> fixed);

/// The loss of a temple from the text "player:turn", such as "1:300". None for another text or a player past the seventh.
/// Reads PLAYER:TURN or FIRST-LAST:TURN. The players are numbers from 0 to the last god of a network game of 32 gods.
[[nodiscard]] std::optional<TempleLoss> ParseTempleLoss(std::string_view text);

/// The winning conditions from the text "[LAND:]NAME[=VALUE],...", such as "mpm_2p_1:WC_HOUSES_BUILT=3,WC_GROW_TREES".
/// A name is the name of the condition in the template file, or its number from 0. A name with no "=VALUE" keeps the
/// first value of the land. None for another text, or for a condition that the text names two times.
[[nodiscard]] std::optional<ConditionsRequest> ParseConditions(std::string_view text);

/// Whether the frames of the run wait so that they take their fixed game time in real time: not in fast mode, not in a
/// run that does not follow the wall clock, and not without a fixed frame time
[[nodiscard]] bool Paces(const Settings& settings, std::optional<std::chrono::microseconds> frameTime);

/// How long the frame waits at its end so that it takes its fixed game time in real time; no wait in fast mode, without
/// a fixed frame time, or once the frame took that long or longer
[[nodiscard]] std::chrono::microseconds PaceWait(const Settings& settings, std::optional<std::chrono::microseconds> frameTime,
                                                 std::chrono::microseconds frameTook);

/// The times of the turns and the frames since the last record
struct Timings
{
	uint32_t turns {0};
	float turnTotalMs {0.0f};
	float turnLongestMs {0.0f};
	uint32_t frames {0};
	float frameTotalMs {0.0f};
	float frameLongestMs {0.0f};
	/// The time of each stage of the profiler over the frames, by the stage's number
	std::vector<float> stageTotalMs;
	/// The times of the steps of the tools that record the run. The time of a turn does not include them.
	uint32_t records {0};
	float recordTotalMs {0.0f};
	float recordLongestMs {0.0f};
	/// The time of the records since the last turn time, which the next turn time does not include
	float recordSinceTurnMs {0.0f};
	/// The processor time of the thread that played the turns. Other load on the machine does not make it longer. It is
	/// known only when each turn since the last record gave it.
	uint32_t cpuTurns {0};
	float turnCpuTotalMs {0.0f};
	/// The processor time of the records since the last turn time
	float recordCpuSinceTurnMs {0.0f};

	/// Adds a turn time, and the processor time of the turn when it is known. The time of the records since the last
	/// turn time is not part of the turn.
	void AddTurn(float ms, std::optional<float> cpuMs = std::nullopt);
	/// Adds the time of the step that records the run, which is part of the next turn time, and its processor time when
	/// it is known
	void AddRecord(float ms, std::optional<float> cpuMs = std::nullopt);
	void AddFrame(float ms);
	/// Adds the time that each stage took in a frame, by the stage's number
	void AddStages(std::span<const float> ms);
	[[nodiscard]] float TurnAverageMs() const;
	/// The average processor time of the turns, when each turn gave it
	[[nodiscard]] std::optional<float> TurnCpuAverageMs() const;
	[[nodiscard]] float FrameAverageMs() const;
	[[nodiscard]] float RecordAverageMs() const;
};

} // namespace openblack::sim_run
