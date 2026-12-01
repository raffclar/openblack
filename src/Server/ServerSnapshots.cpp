/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ServerSnapshots.h"

#include <charconv>

#include <algorithm>
#include <array>
#include <bit>
#include <iterator>
#include <limits>
#include <ranges>
#include <system_error>
#include <utility>

#include <fmt/format.h>

namespace openblack::server::snapshots
{
namespace
{

constexpr std::array<uint8_t, 8> k_SnapshotMagic {'O', 'B', 'S', 'N', 'A', 'P', 'S', 'H'};
constexpr std::array<uint8_t, 8> k_JournalMagic {'O', 'B', 'J', 'O', 'U', 'R', 'N', 'L'};
/// Version 2 keeps a salted hash of each secret of a session. The files of version 1 kept the secrets, and do not load.
/// Version 3 keeps the last block of commands of each god. The files of version 2 do not load.
/// Version 4 keeps the names of the observers and whether the god of the observers is in the game. The files of version 3
/// still load, with no names and with the god of the observers out of the game.
/// Version 6 keeps the claims of the join tickets of the gods and the observers. The files of versions 3 to 5 still load,
/// with no claims.
/// Version 7 keeps the clock of the room and the files of the editor. The files of versions 3 to 6 still load, with the
/// clock at the normal speed and with no files.
/// Version 8 keeps the accounts of the observers. The files of versions 3 to 7 still load, with no accounts.
/// Version 9 keeps the start of the game before a change of its land. The files of versions 3 to 8 still load, with no
/// change of the land.
/// Version 10 keeps the time between two turns that the speed of the game set. The files of versions 3 to 9 still load,
/// with the time of a turn of the clock only.
/// Version 11 keeps the land from before the land generator. The files of versions 3 to 10 still load, with no such land.
constexpr uint32_t k_FormatVersion = 11;
constexpr uint32_t k_OldestFormatVersion = 3;

/// True for a version of the format that the server reads
[[nodiscard]] bool ReadsVersion(uint32_t version) noexcept
{
	return version >= k_OldestFormatVersion && version <= k_FormatVersion;
}
/// The bit of the editor claim in the byte of the claims of a god or an observer
constexpr uint8_t k_EditorClaimBit = 1;
/// The bit of the debugger claim in the same byte. A file that has no such bit gives no debugger claim.
constexpr uint8_t k_DebuggerClaimBit = 2;
constexpr std::string_view k_SnapshotPrefix = "snapshot-";
constexpr std::string_view k_SnapshotExtension = ".obsnap";
constexpr std::string_view k_JournalPrefix = "journal-";
constexpr std::string_view k_JournalExtension = ".objournal";
constexpr std::string_view k_TemporaryExtension = ".tmp";
/// The bytes of a record before its contents: the kind and the size
constexpr size_t k_RecordHead = 1 + 4;
constexpr size_t k_ChecksumBytes = 8;

/// The 64-bit FNV-1a hash of no bytes
constexpr uint64_t k_ChecksumStart = 14695981039346656037ull;

/// A 64-bit FNV-1a hash of the bytes. The hash of bytes in parts continues from the hash of the parts before.
[[nodiscard]] uint64_t Checksum(std::span<const uint8_t> bytes, uint64_t hash = k_ChecksumStart) noexcept
{
	for (const auto byte : bytes)
	{
		hash = (hash ^ byte) * 1099511628211ull;
	}
	return hash;
}

void PutU8(std::vector<uint8_t>& out, uint8_t value)
{
	out.push_back(value);
}

void PutU16(std::vector<uint8_t>& out, uint16_t value)
{
	out.push_back(static_cast<uint8_t>(value));
	out.push_back(static_cast<uint8_t>(value >> 8));
}

void PutU32(std::vector<uint8_t>& out, uint32_t value)
{
	for (int shift = 0; shift < 32; shift += 8)
	{
		out.push_back(static_cast<uint8_t>(value >> shift));
	}
}

void PutU64(std::vector<uint8_t>& out, uint64_t value)
{
	for (int shift = 0; shift < 64; shift += 8)
	{
		out.push_back(static_cast<uint8_t>(value >> shift));
	}
}

void PutBytes(std::vector<uint8_t>& out, std::span<const uint8_t> bytes)
{
	PutU32(out, static_cast<uint32_t>(bytes.size()));
	out.insert(out.end(), bytes.begin(), bytes.end());
}

void PutText(std::vector<uint8_t>& out, std::string_view text)
{
	PutU32(out, static_cast<uint32_t>(text.size()));
	out.insert(out.end(), text.begin(), text.end());
}

void PutHash(std::vector<uint8_t>& out, const SessionHash& hash)
{
	out.insert(out.end(), hash.salt.begin(), hash.salt.end());
	out.insert(out.end(), hash.digest.begin(), hash.digest.end());
}

/// Reads values from bytes. After a read past the end, every read gives zero and Good gives false.
class Reader
{
public:
	explicit Reader(std::span<const uint8_t> bytes)
	    : _bytes(bytes)
	{
	}

	[[nodiscard]] bool Good() const { return _good; }
	[[nodiscard]] bool AtEnd() const { return _at == _bytes.size(); }
	[[nodiscard]] size_t At() const { return _at; }

	[[nodiscard]] std::span<const uint8_t> Take(size_t count)
	{
		if (!_good || _bytes.size() - _at < count)
		{
			_good = false;
			return {};
		}
		const auto taken = _bytes.subspan(_at, count);
		_at += count;
		return taken;
	}

	[[nodiscard]] uint8_t U8()
	{
		const auto bytes = Take(1);
		return bytes.empty() ? 0 : bytes[0];
	}

	[[nodiscard]] uint16_t U16()
	{
		const auto bytes = Take(2);
		return bytes.size() == 2 ? static_cast<uint16_t>(bytes[0] | (bytes[1] << 8)) : uint16_t {0};
	}

	[[nodiscard]] uint32_t U32()
	{
		uint32_t value = 0;
		const auto bytes = Take(4);
		for (size_t i = 0; i < bytes.size(); ++i)
		{
			value |= static_cast<uint32_t>(bytes[i]) << (8 * i);
		}
		return value;
	}

	[[nodiscard]] uint64_t U64()
	{
		uint64_t value = 0;
		const auto bytes = Take(8);
		for (size_t i = 0; i < bytes.size(); ++i)
		{
			value |= static_cast<uint64_t>(bytes[i]) << (8 * i);
		}
		return value;
	}

	[[nodiscard]] std::vector<uint8_t> Bytes()
	{
		const auto count = U32();
		const auto bytes = Take(count);
		return {bytes.begin(), bytes.end()};
	}

	[[nodiscard]] std::string Text()
	{
		const auto count = U32();
		const auto bytes = Take(count);
		return {bytes.begin(), bytes.end()};
	}

	[[nodiscard]] SessionHash Hash()
	{
		SessionHash hash;
		std::ranges::copy(Take(hash.salt.size()), hash.salt.begin());
		std::ranges::copy(Take(hash.digest.size()), hash.digest.begin());
		return hash;
	}

private:
	std::span<const uint8_t> _bytes;
	size_t _at {0};
	bool _good {true};
};

void PutBlocks(std::vector<uint8_t>& out, const BlockSequences& blocks)
{
	PutU32(out, static_cast<uint32_t>(blocks.size()));
	for (const auto& [seat, sequence] : blocks)
	{
		PutU8(out, seat);
		PutU16(out, sequence);
	}
}

[[nodiscard]] BlockSequences ReadBlocks(Reader& reader)
{
	BlockSequences blocks;
	const auto count = reader.U32();
	for (uint32_t i = 0; i < count && reader.Good(); ++i)
	{
		const auto seat = reader.U8();
		blocks[seat] = reader.U16();
	}
	return blocks;
}

[[nodiscard]] std::optional<uint32_t> TurnOfName(std::string_view name, std::string_view prefix, std::string_view extension)
{
	if (!name.starts_with(prefix) || !name.ends_with(extension))
	{
		return std::nullopt;
	}
	const auto digits = name.substr(prefix.size(), name.size() - prefix.size() - extension.size());
	uint32_t turn = 0;
	const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), turn);
	if (digits.empty() || result.ec != std::errc {} || result.ptr != digits.data() + digits.size())
	{
		return std::nullopt;
	}
	return turn;
}

[[nodiscard]] std::optional<std::vector<uint8_t>> ReadFile(const std::filesystem::path& path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		return std::nullopt;
	}
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	if (file.bad())
	{
		return std::nullopt;
	}
	return bytes;
}

/// The files of the folder whose names give a turn, by turn
template <typename TurnOf>
[[nodiscard]] std::map<uint32_t, std::filesystem::path> FilesByTurn(const std::filesystem::path& folder, TurnOf turnOf)
{
	std::map<uint32_t, std::filesystem::path> files;
	std::error_code error;
	for (const auto& entry : std::filesystem::directory_iterator(folder, error))
	{
		if (const auto turn = turnOf(entry.path().filename().string()); turn.has_value())
		{
			files.emplace(*turn, entry.path());
		}
	}
	return files;
}

/// Only the user of the server can read the files, because they keep the accounts of the players
void KeepPrivate(const std::filesystem::path& path)
{
	std::error_code error;
	std::filesystem::permissions(path, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
	                             std::filesystem::perm_options::replace, error);
}

} // namespace

std::vector<uint8_t> EncodeRoom(const Room& room)
{
	std::vector<uint8_t> out;
	PutText(out, room.start);
	PutU32(out, static_cast<uint32_t>(room.seats.size()));
	for (const auto& seat : room.seats)
	{
		PutU8(out, seat.state);
		PutU8(out, seat.session.has_value() ? 1 : 0);
		if (seat.session.has_value())
		{
			PutHash(out, *seat.session);
		}
		PutText(out, seat.account);
		PutText(out, seat.name);
	}
	PutU32(out, static_cast<uint32_t>(room.watchers.size()));
	for (const auto& watcher : room.watchers)
	{
		PutHash(out, watcher);
	}
	PutU8(out, room.stoppedAfter.has_value() ? 1 : 0);
	PutU32(out, room.stoppedAfter.value_or(0));
	PutBytes(out, room.leaving);
	PutBytes(out, room.joining);
	PutU32(out, static_cast<uint32_t>(room.watcherNames.size()));
	for (const auto& name : room.watcherNames)
	{
		PutText(out, name);
	}
	PutU8(out, room.observersIn ? 1 : 0);
	PutBytes(out, room.watcherNumbers);
	PutBytes(out, room.arrivingNumbers);
	PutU32(out, static_cast<uint32_t>(room.arrivingNames.size()));
	for (const auto& name : room.arrivingNames)
	{
		PutText(out, name);
	}
	PutBytes(out, room.departingNumbers);
	std::vector<uint8_t> seatClaims;
	seatClaims.reserve(room.seats.size());
	for (const auto& seat : room.seats)
	{
		seatClaims.push_back(
		    static_cast<uint8_t>((seat.editor ? k_EditorClaimBit : 0) | (seat.debugger ? k_DebuggerClaimBit : 0)));
	}
	PutBytes(out, seatClaims);
	std::vector<uint8_t> watcherClaims;
	watcherClaims.reserve(room.watcherEditors.size());
	for (size_t i = 0; i < room.watcherEditors.size(); ++i)
	{
		const bool debugger = i < room.watcherDebuggers.size() && room.watcherDebuggers[i];
		watcherClaims.push_back(
		    static_cast<uint8_t>((room.watcherEditors[i] ? k_EditorClaimBit : 0) | (debugger ? k_DebuggerClaimBit : 0)));
	}
	PutBytes(out, watcherClaims);
	PutU8(out, room.clock.paused ? 1 : 0);
	PutU32(out, std::bit_cast<uint32_t>(room.clock.speed));
	PutU32(out, room.clock.steps);
	PutU32(out, static_cast<uint32_t>(room.watcherAccounts.size()));
	for (const auto& account : room.watcherAccounts)
	{
		PutText(out, account);
	}
	PutText(out, room.firstStart);
	PutU32(out, room.clock.period.value_or(0));
	PutText(out, room.landBefore);
	PutText(out, room.openingBefore);
	return out;
}

std::optional<Room> DecodeRoom(std::span<const uint8_t> bytes)
{
	Reader reader(bytes);
	Room room;
	room.start = reader.Text();
	const auto seats = reader.U32();
	for (uint32_t i = 0; i < seats && reader.Good(); ++i)
	{
		RoomSeat seat;
		seat.state = reader.U8();
		if (reader.U8() != 0)
		{
			seat.session = reader.Hash();
		}
		seat.account = reader.Text();
		seat.name = reader.Text();
		room.seats.push_back(std::move(seat));
	}
	const auto watchers = reader.U32();
	for (uint32_t i = 0; i < watchers && reader.Good(); ++i)
	{
		room.watchers.push_back(reader.Hash());
	}
	const bool stopped = reader.U8() != 0;
	const auto stoppedAfter = reader.U32();
	if (stopped)
	{
		room.stoppedAfter = stoppedAfter;
	}
	room.leaving = reader.Bytes();
	room.joining = reader.Bytes();
	// The room of a file of format 3 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		const auto names = reader.U32();
		for (uint32_t i = 0; i < names && reader.Good(); ++i)
		{
			room.watcherNames.push_back(reader.Text());
		}
		room.observersIn = reader.U8() != 0;
	}
	// The room of a file of format 4 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		room.watcherNumbers = reader.Bytes();
		room.arrivingNumbers = reader.Bytes();
		const auto names = reader.U32();
		for (uint32_t i = 0; i < names && reader.Good(); ++i)
		{
			room.arrivingNames.push_back(reader.Text());
		}
		room.departingNumbers = reader.Bytes();
	}
	// The room of a file of format 5 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		const auto seatClaims = reader.Bytes();
		const auto watcherClaims = reader.Bytes();
		if (seatClaims.size() != room.seats.size())
		{
			return std::nullopt;
		}
		for (size_t i = 0; i < seatClaims.size(); ++i)
		{
			room.seats[i].editor = (seatClaims[i] & k_EditorClaimBit) != 0;
			room.seats[i].debugger = (seatClaims[i] & k_DebuggerClaimBit) != 0;
		}
		room.watcherEditors.reserve(watcherClaims.size());
		room.watcherDebuggers.reserve(watcherClaims.size());
		for (const auto claims : watcherClaims)
		{
			room.watcherEditors.push_back((claims & k_EditorClaimBit) != 0);
			room.watcherDebuggers.push_back((claims & k_DebuggerClaimBit) != 0);
		}
		// A room with no observer that has the debugger claim keeps no list of the debugger claims
		if (std::ranges::none_of(room.watcherDebuggers, [](bool debugger) { return debugger; }))
		{
			room.watcherDebuggers.clear();
		}
	}
	// The room of a file of format 6 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		room.clock.paused = reader.U8() != 0;
		room.clock.speed = std::bit_cast<float>(reader.U32());
		room.clock.steps = reader.U32();
	}
	// The room of a file of format 7 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		const auto accounts = reader.U32();
		for (uint32_t i = 0; i < accounts && reader.Good(); ++i)
		{
			room.watcherAccounts.push_back(reader.Text());
		}
	}
	// The room of a file of format 8 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		room.firstStart = reader.Text();
	}
	// The room of a file of format 9 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		if (const auto period = reader.U32(); period != 0)
		{
			room.clock.period = period;
		}
	}
	// The room of a file of format 10 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		room.landBefore = reader.Text();
		room.openingBefore = reader.Text();
	}
	if (!reader.Good() || !reader.AtEnd())
	{
		return std::nullopt;
	}
	return room;
}

std::vector<uint8_t> EditorFileRecordBytes(const EditorFile& file)
{
	std::vector<uint8_t> out;
	out.reserve(1 + 4 + file.bytes.size());
	PutU8(out, static_cast<uint8_t>(file.kind));
	PutBytes(out, file.bytes);
	return out;
}

std::optional<EditorFile> ReadEditorFileRecord(std::span<const uint8_t> bytes)
{
	Reader reader(bytes);
	const auto kind = reader.U8();
	EditorFile file {.kind = static_cast<EditorFileKind>(kind), .bytes = reader.Bytes()};
	if (!reader.Good() || !reader.AtEnd() || kind > static_cast<uint8_t>(EditorFileKind::LandScript))
	{
		return std::nullopt;
	}
	return file;
}

bool SameGame(const game_socket::Start& saved, const game_socket::Start& now)
{
	return saved.land == now.land && saved.testbed == now.testbed && saved.seed == now.seed && saved.opening == now.opening &&
	       saved.godsRingMap == now.godsRingMap && saved.allComputerGods == now.allComputerGods && saved.aiSeed == now.aiSeed &&
	       saved.scenario == now.scenario;
}

namespace
{
/// The bytes of a snapshot file before the size of the world state
[[nodiscard]] std::vector<uint8_t> SnapshotHead(const Snapshot& snapshot)
{
	std::vector<uint8_t> out(k_SnapshotMagic.begin(), k_SnapshotMagic.end());
	PutU32(out, k_FormatVersion);
	PutU32(out, snapshot.turn);
	PutBytes(out, EncodeRoom(snapshot.room));
	return out;
}

/// The bytes of a snapshot file after the world state and before the checksum
[[nodiscard]] std::vector<uint8_t> SnapshotTail(const Snapshot& snapshot)
{
	std::vector<uint8_t> out;
	PutBlocks(out, snapshot.blocks);
	PutU32(out, static_cast<uint32_t>(snapshot.editorFiles.size()));
	for (const auto& file : snapshot.editorFiles)
	{
		PutBytes(out, EditorFileRecordBytes(file));
	}
	return out;
}

/// Writes all the bytes to the file. Gives false when the write failed.
bool WriteAll(std::fstream& file, std::span<const uint8_t> bytes)
{
	file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	return static_cast<bool>(file);
}

/// The checksum of the first `size` bytes of the file, as Checksum gives it for the same bytes in memory. None when the
/// read failed.
[[nodiscard]] std::optional<uint64_t> ChecksumOfFile(std::fstream& file, uint64_t size)
{
	constexpr uint64_t k_ReadBytes = uint64_t {1} << 20;
	std::vector<uint8_t> buffer(static_cast<size_t>(std::min(size, k_ReadBytes)));
	uint64_t hash = k_ChecksumStart;
	file.seekg(0);
	for (uint64_t done = 0; done < size;)
	{
		const auto count = static_cast<size_t>(std::min<uint64_t>(size - done, buffer.size()));
		file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(count));
		if (!file)
		{
			return std::nullopt;
		}
		hash = Checksum(std::span<const uint8_t>(buffer).first(count), hash);
		done += count;
	}
	return hash;
}
} // namespace

std::vector<uint8_t> EncodeSnapshot(const Snapshot& snapshot)
{
	auto out = SnapshotHead(snapshot);
	const auto tail = SnapshotTail(snapshot);
	out.reserve(out.size() + 4 + snapshot.world.size() + tail.size() + k_ChecksumBytes);
	PutBytes(out, snapshot.world);
	out.insert(out.end(), tail.begin(), tail.end());
	PutU64(out, Checksum(out));
	return out;
}

std::optional<Snapshot> DecodeSnapshot(std::span<const uint8_t> bytes)
{
	if (bytes.size() < k_SnapshotMagic.size() + k_ChecksumBytes)
	{
		return std::nullopt;
	}
	const auto body = bytes.first(bytes.size() - k_ChecksumBytes);
	Reader tail(bytes.last(k_ChecksumBytes));
	if (tail.U64() != Checksum(body))
	{
		return std::nullopt;
	}
	Reader reader(body);
	const auto magic = reader.Take(k_SnapshotMagic.size());
	if (!std::ranges::equal(magic, k_SnapshotMagic) || !ReadsVersion(reader.U32()))
	{
		return std::nullopt;
	}
	Snapshot snapshot;
	snapshot.turn = reader.U32();
	const auto room = DecodeRoom(reader.Bytes());
	snapshot.world = reader.Bytes();
	snapshot.blocks = ReadBlocks(reader);
	// The snapshot of a file of format 6 ends here
	if (reader.Good() && !reader.AtEnd())
	{
		const auto files = reader.U32();
		for (uint32_t i = 0; i < files && reader.Good(); ++i)
		{
			auto file = ReadEditorFileRecord(reader.Bytes());
			if (!file.has_value())
			{
				return std::nullopt;
			}
			snapshot.editorFiles.push_back(std::move(*file));
		}
	}
	if (!reader.Good() || !reader.AtEnd() || !room.has_value())
	{
		return std::nullopt;
	}
	snapshot.room = *room;
	return snapshot;
}

std::vector<uint8_t> EncodeRecord(RecordKind kind, std::span<const uint8_t> bytes)
{
	std::vector<uint8_t> out;
	out.reserve(k_RecordHead + bytes.size() + k_ChecksumBytes);
	PutU8(out, static_cast<uint8_t>(kind));
	PutBytes(out, bytes);
	PutU64(out, Checksum(out));
	return out;
}

std::vector<uint8_t> TurnRecordBytes(uint32_t turn, std::span<const uint8_t> bytes, const BlockSequences& blocks)
{
	std::vector<uint8_t> out;
	out.reserve(8 + 3 * blocks.size() + bytes.size());
	PutU32(out, turn);
	PutBlocks(out, blocks);
	out.insert(out.end(), bytes.begin(), bytes.end());
	return out;
}

std::optional<TurnRecord> ReadTurnRecord(std::span<const uint8_t> bytes)
{
	Reader reader(bytes);
	TurnRecord record;
	record.turn = reader.U32();
	record.blocks = ReadBlocks(reader);
	if (!reader.Good())
	{
		return std::nullopt;
	}
	const auto rest = bytes.subspan(reader.At());
	record.bytes.assign(rest.begin(), rest.end());
	return record;
}

std::vector<uint8_t> JournalHeader()
{
	std::vector<uint8_t> out(k_JournalMagic.begin(), k_JournalMagic.end());
	PutU32(out, k_FormatVersion);
	return out;
}

std::pair<std::vector<Record>, bool> ReadJournal(std::span<const uint8_t> bytes)
{
	std::vector<Record> records;
	Reader reader(bytes);
	const auto magic = reader.Take(k_JournalMagic.size());
	if (!std::ranges::equal(magic, k_JournalMagic) || !ReadsVersion(reader.U32()))
	{
		return {records, true};
	}
	while (!reader.AtEnd())
	{
		const auto start = reader.At();
		const auto kind = reader.U8();
		const auto contents = reader.Bytes();
		const auto end = reader.At();
		const auto checksum = reader.U64();
		if (!reader.Good() || checksum != Checksum(bytes.subspan(start, end - start)) ||
		    (kind != static_cast<uint8_t>(RecordKind::Turn) && kind != static_cast<uint8_t>(RecordKind::Room) &&
		     kind != static_cast<uint8_t>(RecordKind::EditorFile)))
		{
			return {records, true};
		}
		records.push_back({.kind = static_cast<RecordKind>(kind), .bytes = contents});
	}
	return {records, false};
}

std::string SnapshotFileName(uint32_t turn)
{
	return fmt::format("{}{:010}{}", k_SnapshotPrefix, turn, k_SnapshotExtension);
}

std::string JournalFileName(uint32_t turn)
{
	return fmt::format("{}{:010}{}", k_JournalPrefix, turn, k_JournalExtension);
}

std::optional<uint32_t> SnapshotTurnOf(std::string_view fileName)
{
	return TurnOfName(fileName, k_SnapshotPrefix, k_SnapshotExtension);
}

std::optional<uint32_t> JournalTurnOf(std::string_view fileName)
{
	return TurnOfName(fileName, k_JournalPrefix, k_JournalExtension);
}

Store::Store(std::filesystem::path folder, uint32_t keep)
    : _folder(std::move(folder))
    , _keep(std::max<uint32_t>(keep, 1))
{
}

Store::~Store() = default;

bool Store::Write(uint32_t turn, std::span<const uint8_t> bytes) const
{
	return WriteFile(turn, [bytes](std::fstream& file) { return WriteAll(file, bytes); });
}

bool Store::Write(const Snapshot& snapshot, const WorldStateParts& world) const
{
	return WriteFile(snapshot.turn, [&snapshot, &world](std::fstream& file) {
		const auto head = SnapshotHead(snapshot);
		// The size of the world state comes before it, and the size is known only after the last part. Thus the write
		// keeps the place of the size, and puts the size there after the parts.
		if (!WriteAll(file, head) || !WriteAll(file, std::array<uint8_t, 4> {}))
		{
			return false;
		}
		uint64_t worldBytes = 0;
		bool written = true;
		world([&file, &worldBytes, &written](std::span<const uint8_t> part) {
			written = written && WriteAll(file, part);
			worldBytes += part.size();
		});
		const auto tail = SnapshotTail(snapshot);
		if (!written || worldBytes > std::numeric_limits<uint32_t>::max() || !WriteAll(file, tail))
		{
			return false;
		}
		std::vector<uint8_t> size;
		PutU32(size, static_cast<uint32_t>(worldBytes));
		const auto bodyBytes = head.size() + size.size() + worldBytes + tail.size();
		file.seekp(static_cast<std::streamoff>(head.size()));
		if (!WriteAll(file, size))
		{
			return false;
		}
		// The checksum is of all the bytes before it, thus the write reads the file again
		file.flush();
		const auto checksum = ChecksumOfFile(file, bodyBytes);
		if (!checksum.has_value())
		{
			return false;
		}
		std::vector<uint8_t> end;
		PutU64(end, *checksum);
		file.seekp(static_cast<std::streamoff>(bodyBytes));
		return WriteAll(file, end);
	});
}

bool Store::WriteFile(uint32_t turn, const std::function<bool(std::fstream&)>& fill) const
{
	std::error_code error;
	std::filesystem::create_directories(_folder, error);
	const auto path = _folder / SnapshotFileName(turn);
	auto temporary = path;
	temporary += k_TemporaryExtension;
	{
		std::fstream file(temporary, std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
		if (!file)
		{
			return false;
		}
		KeepPrivate(temporary);
		const bool filled = fill(file);
		file.flush();
		if (!filled || !file)
		{
			file.close();
			std::filesystem::remove(temporary, error);
			return false;
		}
	}
	// Only a complete file gets the name of a snapshot
	std::filesystem::rename(temporary, path, error);
	if (error)
	{
		std::filesystem::remove(temporary, error);
		return false;
	}
	Rotate();
	return true;
}

void Store::Rotate() const
{
	std::error_code error;
	const auto snapshots = FilesByTurn(_folder, SnapshotTurnOf);
	if (snapshots.empty())
	{
		return;
	}
	auto kept = snapshots.rbegin();
	std::advance(kept, std::min<size_t>(_keep, snapshots.size()) - 1);
	const auto oldestKept = kept->first;
	for (const auto& [turn, path] : snapshots)
	{
		if (turn < oldestKept)
		{
			std::filesystem::remove(path, error);
		}
	}
	for (const auto& [turn, path] : FilesByTurn(_folder, JournalTurnOf))
	{
		if (turn < oldestKept)
		{
			std::filesystem::remove(path, error);
		}
	}
}

bool Store::OpenJournal(uint32_t turn, const Room& room)
{
	if (_journal.is_open())
	{
		_journal.close();
	}
	std::error_code error;
	std::filesystem::create_directories(_folder, error);
	const auto path = _folder / JournalFileName(turn);
	_journal.open(path, std::ios::binary | std::ios::trunc);
	if (!_journal)
	{
		_journal.close();
		return false;
	}
	KeepPrivate(path);
	const auto header = JournalHeader();
	_journal.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
	AddRoom(room);
	return static_cast<bool>(_journal);
}

void Store::AddRecord(RecordKind kind, std::span<const uint8_t> bytes)
{
	if (!_journal.is_open())
	{
		return;
	}
	const auto record = EncodeRecord(kind, bytes);
	_journal.write(reinterpret_cast<const char*>(record.data()), static_cast<std::streamsize>(record.size()));
	// The system gets each record at once, so that the record stays when the server stops with no warning
	_journal.flush();
}

void Store::AddTurn(uint32_t turn, std::span<const uint8_t> bytes, const BlockSequences& blocks)
{
	AddRecord(RecordKind::Turn, TurnRecordBytes(turn, bytes, blocks));
}

void Store::AddRoom(const Room& room)
{
	AddRecord(RecordKind::Room, EncodeRoom(room));
}

void Store::AddEditorFile(const EditorFile& file)
{
	AddRecord(RecordKind::EditorFile, EditorFileRecordBytes(file));
}

std::optional<Restored> Store::LoadNewest() const
{
	const auto snapshots = FilesByTurn(_folder, SnapshotTurnOf);
	const auto journals = FilesByTurn(_folder, JournalTurnOf);
	std::vector<std::string> skipped;
	for (const auto& [turn, path] : snapshots | std::views::reverse)
	{
		const auto bytes = ReadFile(path);
		auto snapshot = bytes.has_value() ? DecodeSnapshot(*bytes) : std::nullopt;
		if (!snapshot.has_value() || snapshot->turn != turn)
		{
			skipped.push_back(path.filename().string());
			continue;
		}
		Restored restored {.snapshot = std::move(*snapshot),
		                   .room = {},
		                   .turns = {},
		                   .blocks = {},
		                   .editorFiles = {},
		                   .skipped = skipped,
		                   .tornJournal = false};
		restored.room = restored.snapshot.room;
		restored.blocks = restored.snapshot.blocks;
		// The files move out of the snapshot, so that the server keeps only one copy of them
		restored.editorFiles = std::move(restored.snapshot.editorFiles);
		// The turns after the snapshot follow one after the other through the journals. A gap or a torn record ends them.
		auto next = turn;
		bool ended = false;
		for (auto journal = journals.lower_bound(turn); journal != journals.end() && !ended; ++journal)
		{
			if (journal->first > next)
			{
				break;
			}
			const auto journalBytes = ReadFile(journal->second);
			if (!journalBytes.has_value())
			{
				restored.tornJournal = true;
				break;
			}
			const auto [records, torn] = ReadJournal(*journalBytes);
			for (const auto& record : records)
			{
				if (record.kind == RecordKind::Room)
				{
					if (auto room = DecodeRoom(record.bytes); room.has_value())
					{
						// A slot with a new session counts its blocks from 0 again
						for (size_t seat = 0; seat < room->seats.size(); ++seat)
						{
							if (seat >= restored.room.seats.size() ||
							    room->seats[seat].session != restored.room.seats[seat].session)
							{
								restored.blocks.erase(static_cast<uint8_t>(seat));
							}
						}
						restored.room = std::move(*room);
					}
					continue;
				}
				if (record.kind == RecordKind::EditorFile)
				{
					// The file came before the turns that use it
					if (auto file = ReadEditorFileRecord(record.bytes); file.has_value())
					{
						restored.editorFiles.push_back(std::move(*file));
					}
					continue;
				}
				auto turnRecord = ReadTurnRecord(record.bytes);
				if (!turnRecord.has_value() || turnRecord->turn > next)
				{
					ended = true;
					break;
				}
				if (turnRecord->turn == next)
				{
					restored.turns.emplace(next, std::move(turnRecord->bytes));
					restored.blocks = std::move(turnRecord->blocks);
					++next;
				}
			}
			if (torn)
			{
				restored.tornJournal = true;
				ended = true;
			}
		}
		return restored;
	}
	return std::nullopt;
}

void Store::Clear()
{
	if (_journal.is_open())
	{
		_journal.close();
	}
	std::error_code error;
	for (const auto& entry : std::filesystem::directory_iterator(_folder, error))
	{
		const auto name = entry.path().filename().string();
		const bool temporary = name.starts_with(k_SnapshotPrefix) && name.ends_with(k_TemporaryExtension);
		if (SnapshotTurnOf(name).has_value() || JournalTurnOf(name).has_value() || temporary)
		{
			std::filesystem::remove(entry.path(), error);
		}
	}
}

} // namespace openblack::server::snapshots
