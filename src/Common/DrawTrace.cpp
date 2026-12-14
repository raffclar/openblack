/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DrawTrace.h"

#include <cstdio>

#include <algorithm>
#include <exception>
#include <fstream>
#include <streambuf>
#include <utility>

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "GameRandom.h"
#include "LHVM.h"
#include "Locator.h"
#include "Simulation/ChecksumLog.h"

using namespace openblack::draw_trace;

std::string openblack::draw_trace::ShortFile(std::string_view path)
{
	std::string out(path);
	std::ranges::replace(out, '\\', '/');
	if (const auto found = out.rfind("/src/"); found != std::string::npos)
	{
		return out.substr(found + 1);
	}
	return out;
}

std::string openblack::draw_trace::DrawLine(uint32_t turn, Phase phase, uint64_t index, const std::source_location& site,
                                            std::string_view context)
{
	return fmt::format("draw\t{}\t{}\t{}\t{}:{}\t{}\t{}", turn, NameOf(phase), index, ShortFile(site.file_name()), site.line(),
	                   site.function_name(), context);
}

DrawTrace::DrawTrace(std::unique_ptr<std::ostream> out)
    : _out(std::move(out))
{
}

namespace
{
/// Writes each line to the standard output after the tag of the checksum lines. The web page keeps these lines for
/// the test tools, because the web build has no file that a tool can read.
class TaggedLineBuffer final: public std::streambuf
{
protected:
	int_type overflow(int_type character) override
	{
		if (traits_type::eq_int_type(character, traits_type::eof()))
		{
			return traits_type::not_eof(character);
		}
		if (traits_type::to_char_type(character) == '\n')
		{
			std::fputs(fmt::format("{}{}\n", openblack::checksum_log::k_OutputTag, _line).c_str(), stdout);
			_line.clear();
		}
		else
		{
			_line.push_back(traits_type::to_char_type(character));
		}
		return character;
	}

	int sync() override
	{
		std::fflush(stdout);
		return 0;
	}

private:
	std::string _line;
};

/// A stream that owns its line buffer
class TaggedLineStream final: public std::ostream
{
public:
	TaggedLineStream()
	    : std::ostream(nullptr)
	{
		rdbuf(&_buffer);
	}

private:
	TaggedLineBuffer _buffer;
};
} // namespace

std::shared_ptr<DrawTrace> DrawTrace::ToFile(const std::filesystem::path& path)
{
	if (path == std::filesystem::path(openblack::checksum_log::k_StandardOutput))
	{
		return std::make_shared<DrawTrace>(std::make_unique<TaggedLineStream>());
	}
	auto file = std::make_unique<std::ofstream>(path, std::ios::out | std::ios::trunc);
	if (!file->is_open())
	{
		return nullptr;
	}
	return std::make_shared<DrawTrace>(std::move(file));
}

void DrawTrace::BeginTurn(uint32_t turn) noexcept
{
	_turn = turn;
	_phase = Phase::Turn;
}

void DrawTrace::EndTurn()
{
	_phase = Phase::Frame;
	// The file keeps each whole turn, also when a tool stops the program
	_out->flush();
}

void DrawTrace::Draw(uint64_t index, const std::source_location& site)
{
	*_out << DrawLine(_turn, _phase, index, site, _context ? _context() : std::string()) << '\n';
}

void DrawTrace::Restart()
{
	// The new game has no turn yet
	_turn = 0;
	_phase = Phase::Frame;
	// A file trace keeps all lines up to the restart, also when the program stops later
	*_out << "restart\n" << std::flush;
}

void DrawTrace::TaskStopped(std::string_view task)
{
	*_out << "stop\t" << _turn << '\t' << NameOf(_phase) << '\t' << task << '\n';
}

void DrawTrace::SetDraws(uint64_t draws)
{
	*_out << "set\t" << draws << '\n';
}

namespace
{
/// The script task that runs, as its file, its name and the address of its next instruction, or nothing
std::string ScriptTaskContext()
{
	if (!openblack::Locator::vm::has_value())
	{
		return {};
	}
	const auto& vm = openblack::Locator::vm::value();
	const auto number = vm.GetCurrentTaskNumber();
	const auto found = vm.GetTasks().find(number);
	if (number == 0 || found == vm.GetTasks().end())
	{
		return {};
	}
	return fmt::format("script {} {} at {}", found->second.filename, found->second.name, found->second.instructionAddress);
}
} // namespace

bool openblack::draw_trace::Start(GameRandomInterface& random, const std::filesystem::path& path)
{
	auto trace = DrawTrace::ToFile(path);
	if (trace == nullptr)
	{
		return false;
	}
	trace->SetContext(ScriptTaskContext);
	random.SetDrawTrace(std::move(trace));
	return true;
}

RecentDraws::RecentDraws(size_t kept)
    : _kept(std::max<size_t>(kept, 1))
{
}

void RecentDraws::BeginTurn(uint32_t turn) noexcept
{
	_turn = turn;
	_phase = Phase::Turn;
}

void RecentDraws::EndTurn() noexcept
{
	_phase = Phase::Frame;
}

void RecentDraws::Draw(uint64_t index, const std::source_location& site)
{
	// The memory comes with the first draw, so that a generator that never draws costs nothing
	if (_draws.empty())
	{
		_draws.resize(_kept);
	}
	_draws[_next] = KeptDraw {.turn = _turn, .phase = _phase, .index = index, .site = site};
	_next = (_next + 1) % _kept;
	_size = std::min(_size + 1, _kept);
}

void RecentDraws::Restart()
{
	_next = 0;
	_size = 0;
	_turn = 0;
	_phase = Phase::Frame;
	const std::scoped_lock lock(_askMutex);
	_asked.reset();
	_hasAsk.store(false, std::memory_order_release);
	_logsLeft = k_MostPartLogs;
}

std::vector<KeptDraw> RecentDraws::OfTurns(uint32_t first, uint32_t last) const
{
	std::vector<KeptDraw> found;
	// The oldest kept draw is at the next place when all places are full, else at the start
	const size_t oldest = _size == _kept ? _next : 0;
	for (size_t i = 0; i < _size; ++i)
	{
		const auto& draw = _draws[(oldest + i) % _kept];
		if (draw.turn >= first && draw.turn <= last)
		{
			found.push_back(draw);
		}
	}
	return found;
}

std::optional<uint32_t> RecentDraws::OldestTurn() const noexcept
{
	if (_size == 0)
	{
		return std::nullopt;
	}
	return _draws[_size == _kept ? _next : 0].turn;
}

bool RecentDraws::AskForPartLog(PartLog log)
{
	const std::scoped_lock lock(_askMutex);
	if (_logsLeft == 0 || _asked.has_value())
	{
		return false;
	}
	--_logsLeft;
	_asked = std::move(log);
	_hasAsk.store(true, std::memory_order_release);
	return true;
}

std::optional<PartLog> RecentDraws::TakePartLog()
{
	if (!_hasAsk.load(std::memory_order_acquire))
	{
		return std::nullopt;
	}
	const std::scoped_lock lock(_askMutex);
	_hasAsk.store(false, std::memory_order_release);
	return std::exchange(_asked, std::nullopt);
}

std::vector<std::string> openblack::draw_trace::PartLogLines(const RecentDraws& recent, const PartLog& log)
{
	// The last checked turn that agreed. Its draws between the turns count in the next checksum, so the log starts there.
	const uint32_t interval = std::max<uint32_t>(log.interval, 1);
	const uint32_t first = log.partTurn > interval ? log.partTurn - interval : 0;
	const auto draws = recent.OfTurns(first, log.partTurn);
	const auto oldest = recent.OldestTurn();
	std::vector<std::string> lines;
	lines.push_back(fmt::format(
	    "The synced draws of {} from turn {} to the part at turn {}: {} draws kept, {} in the log{}", log.who, first,
	    log.partTurn, draws.size(), std::min(draws.size(), k_MostPartLogLines),
	    oldest.has_value() && *oldest > first ? fmt::format(" (the oldest kept draw is of turn {})", *oldest) : std::string()));
	const size_t count = std::min(draws.size(), k_MostPartLogLines);
	for (size_t i = 0; i < count; ++i)
	{
		const auto& draw = draws[i];
		lines.push_back(fmt::format("{} {}", k_PartDrawTag, DrawLine(draw.turn, draw.phase, draw.index, draw.site)));
	}
	return lines;
}

void openblack::draw_trace::AskForPartLog(GameRandomInterface& random, uint32_t partTurn, uint32_t interval, std::string who)
{
	if (auto* recent = random.GetRecentDraws(); recent != nullptr)
	{
		recent->AskForPartLog({.partTurn = partTurn, .interval = interval, .who = std::move(who)});
	}
}

TurnScope::TurnScope(DrawTrace* trace, uint32_t turn, RecentDraws* recent) noexcept
    : _trace(trace)
    , _recent(recent)
{
	if (_trace != nullptr)
	{
		_trace->BeginTurn(turn);
	}
	if (_recent == nullptr)
	{
		return;
	}
	_recent->BeginTurn(turn);
	// The thread of the turns writes a part log that waits. A fault of the log does not stop the turn.
	try
	{
		if (const auto log = _recent->TakePartLog(); log.has_value())
		{
			if (const auto logger = spdlog::get("game"))
			{
				for (const auto& line : PartLogLines(*_recent, *log))
				{
					logger->warn("{}", line);
				}
			}
		}
	}
	catch (const std::exception&)
	{
		return;
	}
}

TurnScope::~TurnScope()
{
	if (_trace != nullptr)
	{
		_trace->EndTurn();
	}
	if (_recent != nullptr)
	{
		_recent->EndTurn();
	}
}
