/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#if !defined(OPENBLACK_DEVELOPER_TOOLS)
#error "The draw trace is a developer tool: a build without the developer tools has no trace."
#endif

#include <cstdint>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

/// The draw trace of the developer tools: a list of each draw on the synced seed, with its turn and the place of its call.
/// Two computers of one network game must make the same draws in the same order, so the first line where their traces
/// are not the same shows the call that made the extra draw.
///
/// The trace is a text file with one line for each event, and tabs between the fields:
/// - "draw", the turn, "turn" or "frame", the count of synced draws after the draw, the file and line, the function, and
///   the context: the script task that runs, or nothing.
/// - "restart", when the generator goes back to its start for a new network game.
/// - "set" and the count, when a world load puts back the count of synced draws.
/// - "stop", the turn, the phase and the script task, when a script task stops. A task that stops makes the tasks
///   before it in the list count the turn two times, so a stop at another turn moves the waits of other tasks.
namespace openblack
{
class GameRandomInterface;
}

namespace openblack::draw_trace
{

/// Where a draw occurs: in a game turn, or between the turns (a frame step or other code outside the turns)
enum class Phase : uint8_t
{
	Turn,
	Frame,
};

/// The word for the phase in the trace
[[nodiscard]] constexpr std::string_view NameOf(Phase phase) noexcept
{
	return phase == Phase::Turn ? "turn" : "frame";
}

/// The path of a source file from its "src" folder on, with forward slashes. A path with no "src" folder stays as it is.
[[nodiscard]] std::string ShortFile(std::string_view path);

/// The line of the trace for a draw, without the line end
[[nodiscard]] std::string DrawLine(uint32_t turn, Phase phase, uint64_t index, const std::source_location& site,
                                   std::string_view context = {});

/// Writes the events of the synced generator to a stream. The game turn tells the trace when each turn starts and ends.
class DrawTrace
{
public:
	explicit DrawTrace(std::unique_ptr<std::ostream> out);

	/// A trace that writes to a new file at the path, or none when the file does not open. The path "-" writes each line
	/// to the standard output after the tag of the checksum lines (for the web build).
	[[nodiscard]] static std::shared_ptr<DrawTrace> ToFile(const std::filesystem::path& path);

	/// The game turn with this number starts. The draws until the end of the turn are in the turn phase.
	void BeginTurn(uint32_t turn) noexcept;
	/// The game turn ends. The draws until the next turn are in the frame phase.
	void EndTurn();

	/// Records a draw on the synced seed. The index is the count of synced draws after this draw.
	void Draw(uint64_t index, const std::source_location& site);
	/// Records that the generator goes back to its start. The turn goes back to 0.
	void Restart();
	/// Records that a world load puts back the count of synced draws
	void SetDraws(uint64_t draws);
	/// Records that a script task stops
	void TaskStopped(std::string_view task);
	/// The function that gives the context of each draw, such as the script task that runs. None gives no context.
	void SetContext(std::function<std::string()> context) { _context = std::move(context); }

	[[nodiscard]] uint32_t Turn() const noexcept { return _turn; }
	[[nodiscard]] Phase CurrentPhase() const noexcept { return _phase; }

private:
	std::unique_ptr<std::ostream> _out;
	uint32_t _turn {0};
	Phase _phase {Phase::Frame};
	std::function<std::string()> _context;
};

/// One synced draw that the recent draws keep
struct KeptDraw
{
	uint32_t turn {0};
	Phase phase {Phase::Frame};
	/// The count of synced draws after this draw
	uint64_t index {0};
	std::source_location site;
};

/// A request to log the kept draws of the turns where the world of a network game parted from the other world
struct PartLog
{
	/// The first checked turn at which the two checksums differ
	uint32_t partTurn {0};
	/// The turns between two checksums. The draws from the last checked turn that agreed to the part turn go to the log.
	uint32_t interval {1};
	/// The computer that logs, for example "the client" or "the server for slot 2"
	std::string who;
};

/// The most part logs of one network game. After that, a new part of the same game logs no draws.
inline constexpr uint32_t k_MostPartLogs = 4;
/// The most draws that one part log writes. The log keeps the first draws of the turns of the part.
inline constexpr size_t k_MostPartLogLines = 2000;
/// The start of each log line of a kept draw. The rest of the line is the line of the draw trace.
inline constexpr std::string_view k_PartDrawTag = "Synced draw before the part:";

/// The last synced draws of this computer, in memory and with no file. Each build with the developer tools keeps them,
/// also with no trace. When the world of a network game parts, the log gets the draws of the turns of the part. Then the
/// log of the client and the log of the server show the call that made a draw on one computer only.
///
/// Only the thread of the turns draws, thus only that thread reads the kept draws. Another thread asks for a part log
/// (AskForPartLog), and the next turn writes it (TakePartLog).
class RecentDraws
{
public:
	/// The most draws that it keeps. A new draw removes the oldest draw.
	static constexpr size_t k_Kept = size_t {1} << 16U;

	explicit RecentDraws(size_t kept = k_Kept);

	/// The game turn with this number starts. The draws until the end of the turn are in the turn phase.
	void BeginTurn(uint32_t turn) noexcept;
	/// The game turn ends. The draws until the next turn are in the frame phase.
	void EndTurn() noexcept;
	/// Keeps a draw on the synced seed. The index is the count of synced draws after this draw.
	void Draw(uint64_t index, const std::source_location& site);
	/// The generator goes back to its start for a new network game: it removes each kept draw and each request, the turn
	/// goes back to 0, and the new game can log k_MostPartLogs parts
	void Restart();

	/// The kept draws of the turns from first to last, both included, the oldest first. A draw between two turns has
	/// the number of the turn before it.
	[[nodiscard]] std::vector<KeptDraw> OfTurns(uint32_t first, uint32_t last) const;
	/// The turn of the oldest kept draw, or none when it keeps no draw
	[[nodiscard]] std::optional<uint32_t> OldestTurn() const noexcept;
	[[nodiscard]] size_t Size() const noexcept { return _size; }

	/// Any thread: asks the next turn to log the draws of a part. False when this game logged k_MostPartLogs parts, or
	/// when a request waits already.
	bool AskForPartLog(PartLog log);
	/// The thread of the turns: the request that waits, or none
	[[nodiscard]] std::optional<PartLog> TakePartLog();

private:
	size_t _kept;
	std::vector<KeptDraw> _draws;
	size_t _next {0};
	size_t _size {0};
	uint32_t _turn {0};
	Phase _phase {Phase::Frame};

	std::mutex _askMutex;
	std::optional<PartLog> _asked;
	/// A request waits: the turns read this flag, and lock the mutex only when it is set
	std::atomic<bool> _hasAsk {false};
	uint32_t _logsLeft {k_MostPartLogs};
};

/// The lines that the log gets for a part: a first line that tells the turns, then one line for each kept draw of the
/// turns from the last checked turn that agreed to the part turn
[[nodiscard]] std::vector<std::string> PartLogLines(const RecentDraws& recent, const PartLog& log);

/// Starts a trace of the generator's synced draws in a new file at the path, with the script task that runs as the
/// context of each draw. False when the file does not open.
[[nodiscard]] bool Start(GameRandomInterface& random, const std::filesystem::path& path);

/// Asks the next turn to write the kept draws of a part to the game log. A generator that keeps no draws does nothing.
void AskForPartLog(GameRandomInterface& random, uint32_t partTurn, uint32_t interval, std::string who);

/// Tells a trace and the recent draws that a turn starts, and that it ends when the scope ends. A null trace or null
/// recent draws do nothing. When a part log waits, the start of the turn writes it to the game log.
class TurnScope
{
public:
	TurnScope(DrawTrace* trace, uint32_t turn, RecentDraws* recent = nullptr) noexcept;
	~TurnScope();
	TurnScope(const TurnScope&) = delete;
	TurnScope& operator=(const TurnScope&) = delete;
	TurnScope(TurnScope&&) = delete;
	TurnScope& operator=(TurnScope&&) = delete;

private:
	DrawTrace* _trace;
	RecentDraws* _recent;
};

} // namespace openblack::draw_trace
