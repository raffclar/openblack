/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// The JSON shapes of the lobby's REST API, version 1, and of the events of its push channel. The lobby is
/// bwgame-service. All shapes of the API are in this file, so that a test can compare them with the OpenAPI document
/// of the lobby. The names of the JSON members are in the comments of the members, and they are the same as the names
/// of the members in snake case.
///
/// The client sends and gets JSON with the content type application/json, except for these:
/// - The logo of a clan, which comes as a BMP file (image/bmp).
/// - The creature upload, which goes as multipart/form-data.
namespace openblack::lobby_api
{

/// The start of the path of each call of the API
constexpr std::string_view k_ApiPrefix = "/api/v1";
/// The path of the push channel, a WSS connection
constexpr std::string_view k_EventsPath = "/api/v1/events";

/// The fewest and the most characters of an account name
constexpr size_t k_FewestNameCharacters = 3;
constexpr size_t k_MostNameCharacters = 32;
/// The most characters of a password. The password box of the game takes 32 characters.
constexpr size_t k_MostPasswordCharacters = 32;

/// True when the text is an account name that the lobby can have: 3 to 32 plain (ASCII) letters and digits. The lobby
/// compares the names without regard to case.
[[nodiscard]] bool IsValidAccountName(std::string_view name) noexcept;

/// The kind of client. The lobby gives a desktop client its refresh token in the answer. The lobby gives a browser
/// client its refresh token in an HttpOnly cookie, which the script of the page cannot read.
enum class ClientKind : uint8_t
{
	Desktop,
	Browser,
};

/// POST /api/v1/sessions
struct LoginRequest
{
	/// "name": the lobby compares it without regard to case
	std::string name;
	/// "password"
	std::string password;
	/// "cookie": true for the browser, which gets its refresh token in an HttpOnly cookie
	bool cookie {false};
};

/// POST /api/v1/sessions/refresh. A refresh token works one time. The answer gives a new one.
struct RefreshRequest
{
	/// "refresh_token". A browser client sends none, because the cookie holds it.
	std::optional<std::string> refreshToken;
};

/// "account": an account by its id and its name
struct AccountRef
{
	/// "id"
	int64_t id {0};
	/// "name"
	std::string name;
};

/// The answer of a login (201) and of a refresh (200). The times are milliseconds since 1970 (UTC), from the ISO 8601
/// times of the lobby.
struct Session
{
	/// "access_token": the bearer token of the calls, which lasts 15 minutes
	std::string accessToken;
	/// "access_token_expires"
	int64_t accessTokenExpires {0};
	/// "refresh_token": null for the browser, whose cookie holds it
	std::optional<std::string> refreshToken;
	/// "refresh_token_expires"
	int64_t refreshTokenExpires {0};
	/// "account"
	AccountRef account;
	/// "email_required": the account has no email address. The lobby refuses every other call with 403
	/// "email_required" until the player adds an address on the account page of the site.
	bool emailRequired {false};
	/// "editor": the account has the editor right (optional). In a single player game, this right opens the editor and
	/// its debug cheats in a build that players get. In a network game, only the editor claim of the join ticket
	/// counts.
	bool editor {false};
	/// "debugger": the account has the debugger mark (optional). Outside a network game, only this mark shows the debug
	/// menu bar. In a network game, only the debugger claim of the join ticket counts.
	bool debugger {false};
	/// "error_reports": the choice of the account for the error reports (optional): "full", "anonymous" or "off". Empty
	/// when the account made no choice for the privacy notice of now, or the lobby is older.
	std::string errorReports;
};

/// The answer of the game page of the site in a guest session: the visitor typed the guest code of the day and has no
/// account and no token. The site refuses the lobby calls of a guest.
struct GuestRights
{
	/// "editor": the guest opens the editor and its debug cheats in a single player game
	bool editor {false};
	/// "debugger": the guest sees the debug menu bar
	bool debugger {false};
	/// "multiplayer": the guest can use the lobby. The site gives false.
	bool multiplayer {false};
	/// "expires": the end of the guest session, in milliseconds since 1970 (UTC)
	int64_t expires {0};
};

/// The answer of GET and PUT /api/v1/me/consent
struct Consent
{
	/// "error_reports": as in Session
	std::string errorReports;
	/// "notice_version": the version of the privacy notice that the site shows now
	int64_t noticeVersion {0};
};

/// A clan of the account in GET /api/v1/me
// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct ClanRef
{
	/// "id"
	int64_t id {0};
	/// "name"
	std::string name;
	/// "role": the role of the account in the clan
	std::string role;
};

/// GET /api/v1/me. The place (country, area, city) is for the real-world weather.
struct Me
{
	/// "id"
	int64_t id {0};
	/// "name"
	std::string name;
	/// "email"
	std::string email;
	/// "email_verified"
	bool emailVerified {false};
	/// "points"
	double points {0.0};
	/// "games_ranked"
	int32_t gamesRanked {0};
	/// "country": the two-letter code of Scripts/country.lhw, for example gb
	std::string country;
	/// "area"
	std::string area;
	/// "city"
	std::string city;
	/// "clans"
	std::vector<ClanRef> clans;
	/// "date_joined"
	int64_t dateJoined {0};
	/// "editor": the editor right of the account now. None when the lobby does not give it.
	std::optional<bool> editor;
	/// "debugger": the debugger mark of the account now. None when the lobby does not give it.
	std::optional<bool> debugger;
};

/// A god or an observer in the room of a game server
struct RoomPlayer
{
	/// "account"
	AccountRef account;
	/// "role": "god" or "observer"
	std::string role;
	/// "clan": the clan that the god plays for, or null
	std::optional<int64_t> clan;
};

/// A game server in the list of GET /api/v1/servers, and the "server" of the event "servers.changed"
struct ServerEntry
{
	/// "id"
	std::string id;
	/// "hostname": the name of the room
	std::string hostname;
	/// "land"
	std::string land;
	/// "gamemode": "openstaging" (in the room before the game), "closedplaying" or "exiting"
	std::string gamemode;
	/// "locked"
	bool locked {false};
	/// "password": the room needs a password, which the game server checks
	bool password {false};
	/// "numplayers": the gods in the room
	int32_t numplayers {0};
	/// "maxplayers"
	int32_t maxplayers {0};
	/// "gamever", "infoversion", "creatureversion", "oosversion": the versions of the game server
	std::string gamever;
	int32_t infoversion {0};
	int32_t creatureversion {0};
	int32_t oosversion {0};
	/// "players"
	std::vector<RoomPlayer> players;
	/// "url": the game socket, wss://<host>/game/<id>
	std::string url;
	/// "updated": the time of the last status of the server, 0 for none
	int64_t updated {0};
	/// "map": the SHA-256 (64 hex digits) of the land of the room that the players get from the lobby (an entry of GET
	/// /api/v1/maps), or empty when the room plays a land of the game
	std::string map;
	/// Not in the lobby's list: the pin of the public key of the own certificate of a game server on the local network,
	/// from its answer to the search, as 64 hex digits. The client accepts only that key at the address. Empty for a room
	/// of the lobby, and for a server on the local network with a certificate of an authority.
	std::string key;
};

/// The answer of a game server on the local network to a search (deviation 113), with the room in the shape of the
/// lobby's list. There is no lobby, so the players have no account id.
struct LanAnswer
{
	/// "hostname": the name of the room
	std::string hostname;
	/// "land"
	std::string land;
	/// "gamemode": "openstaging" or "closedplaying"
	std::string gamemode;
	/// "password": the room needs a password
	bool password {false};
	/// "numplayers": the gods in the room
	int32_t numplayers {0};
	/// "maxplayers"
	int32_t maxplayers {0};
	/// "gamever": the version of the game server
	std::string gamever;
	/// "port": the TCP port of the game socket
	uint16_t port {0};
	/// "host": the name of the computer in the address of the game socket, which its TLS certificate names. Empty: the
	/// address of the computer that sent the answer.
	std::string host;
	/// "players": the gods and the observers, each with the account id 0
	std::vector<RoomPlayer> players;
	/// "key": the SHA-256 of the public key of the certificate that the server made for itself, as 64 hex digits. Empty:
	/// the certificate of the game socket comes from an authority and names the host.
	std::string key;
};

/// A land of a network game in GET /api/v1/maps: a land that the players do not have, which the lobby gives to the
/// players of a room that plays it. The list has the columns of the game's own list of lands and the place to get the
/// file, with the hash and the start checksum of the file, so that a player asks only for a file that it does not have.
struct OnlineMap
{
	/// "number": the number of the land in the list
	int64_t number {0};
	/// "name": the name that the list shows
	std::string name;
	/// "file": the name of the file with no folder and no extension, for example "obm_32p_1"
	std::string file;
	/// "players": the gods that the land takes
	int32_t players {0};
	/// "sha256": the SHA-256 of the bytes of the file, as 64 hex digits
	std::string sha256;
	/// "checksum": the start checksum of the file (the checksum that the players compare before the start), as 16 hex
	/// digits
	uint64_t checksum {0};
	/// "size": the bytes of the file
	int64_t size {0};
	/// "url": the path of the file on the lobby, /api/v1/maps/<sha256>
	std::string url;
	/// "package_sha256": the SHA-256 of the map package of the land, as 64 hex digits (deviation 249). Empty for a land
	/// with no package. The player's game makes the file from the package and its own game data.
	std::string packageSha256;
	/// "package_size": the bytes of the package
	int64_t packageSize {0};
	/// "package_url": the path of the package on the site, /maps/<package sha256>.obmap
	std::string packageUrl;
};

/// The start of the path of a map package on the site
inline constexpr std::string_view k_MapPackagePath = "/maps/";

/// GET /api/v1/maps: {"maps": [...]}
struct MapList
{
	std::vector<OnlineMap> maps;
};

/// The bytes from first to last of a file, both included, as the header Content-Range of an answer gives them
struct ByteRange
{
	uint64_t first {0};
	uint64_t last {0};
	/// The bytes of the full file
	uint64_t total {0};
};

/// A piece of the file of a map or of its package. An answer to the request of a range gives that range. An answer that
/// gives the full file gives a piece at offset 0 with all the bytes.
struct FilePiece
{
	/// The place of the first byte in the file
	uint64_t offset {0};
	/// The bytes of the full file
	uint64_t total {0};
	std::vector<uint8_t> bytes;
};

/// A god or an observer in the status report of a game server
struct ServerStatusPlayer
{
	/// "account": the account id from the player's ticket
	int64_t account {0};
	/// "role": "god" or "observer"
	std::string role;
	/// "clan": the clan that the god plays for, or null
	std::optional<int64_t> clan;
	/// "away": the player of the god lost the connection and can come back. The god keeps its seat.
	bool away {false};

	bool operator==(const ServerStatusPlayer&) const = default;
};

/// The most characters of the "gamever" of a status report: the build id of the game server, which the lobby keeps whole
constexpr size_t k_MostGameVersionCharacters = 64;
/// The most characters of the "gamever" that an older lobby keeps. A game server cuts its build id to this length when
/// such a lobby refuses the whole build id.
constexpr size_t k_OldMostGameVersionCharacters = 16;

/// True when the "gamever" of a game in the list is the build id of this client. An older lobby keeps only the first 16
/// characters of a build id, so a "gamever" of exactly 16 characters is the same when the build id starts with it.
[[nodiscard]] constexpr bool SameGameVersion(std::string_view listed, std::string_view own) noexcept
{
	if (listed == own)
	{
		return true;
	}
	return listed.size() == k_OldMostGameVersionCharacters && own.size() > listed.size() && own.starts_with(listed);
}

/// PUT /api/v1/servers/{id}/status: the report of a game server every 5 seconds, over mutual TLS
struct ServerStatus
{
	/// "hostname": the name of the room
	std::string hostname;
	/// "land"
	std::string land;
	/// "gamemode": "openstaging" (in the room before the game), "closedplaying" or "exiting"
	std::string gamemode;
	/// "locked"
	bool locked {false};
	/// "password": the room needs a password
	bool password {false};
	/// "maxplayers": 1 to 32 gods
	int32_t maxplayers {1};
	/// "gamever": the build id of the game server, 64 characters at most (16 for an older lobby)
	std::string gamever;
	/// "players"
	std::vector<ServerStatusPlayer> players;
};

/// A god that plays for a clan, in the answer to a status report
struct ServerStatusClan
{
	/// "account"
	int64_t account {0};
	/// "clan"
	int64_t clan {0};
};

/// The answer to PUT /api/v1/servers/{id}/status
struct ServerStatusReply
{
	/// "next_status_in": the seconds until the next report
	int32_t nextStatusIn {0};
	/// "listed": the server is in the players' list now
	bool listed {false};
	/// "clans": the gods of the room that play for a clan
	std::vector<ServerStatusClan> clans;
	/// "editors": the accounts of the room that have the editor right now. None when the lobby does not give them: the
	/// server then keeps the claims of the join tickets.
	std::optional<std::vector<int64_t>> editors;
	/// "debuggers": the accounts of the room that have the debugger mark now. None when the lobby does not give them: the
	/// server then keeps the claims of the join tickets.
	std::optional<std::vector<int64_t>> debuggers;
};

/// GET /api/v1/servers: {"servers": [...]}
struct ServerList
{
	std::vector<ServerEntry> servers;
};

/// A ban of an account from one game server
struct ServerBan
{
	/// "account"
	AccountRef account;
	/// "reason"
	std::string reason;
};

/// GET /api/v1/servers/{id}/bans: {"bans": [...]}, the bans of the server that did not end, over mutual TLS
struct ServerBanList
{
	std::vector<ServerBan> bans;
};

/// A god in the report of the end of a game
struct ResultGod
{
	/// "account"
	int64_t account {0};
	/// "clan": the clan that the god played for. None for a god with no clan.
	std::optional<int64_t> clan;
	/// "position": 1 is the winner, and gods with the same position share it
	int32_t position {1};
	/// "gods_defeated": the gods that this god defeated, as the end statistics give them
	std::optional<int32_t> godsDefeated;
	/// "time_played": the game time that this god played, in seconds (game turns over 10)
	std::optional<int64_t> timePlayed;
};

/// POST /api/v1/servers/{id}/results: the end of a game, over mutual TLS and signed with the server's Ed25519 key
struct ResultReport
{
	/// "game": the game server's own id for this game, 64 characters at most
	std::string game;
	/// "land"
	std::string land;
	/// "gods": 2 to 32 gods
	std::vector<ResultGod> gods;
};

/// The answer to POST /api/v1/servers/{id}/results
struct ResultAnswer
{
	/// "result": the id of the result in the lobby
	int64_t result {0};
};

/// The roles of a join ticket
constexpr std::string_view k_GodRole = "god";

/// The body of POST /api/v1/servers/{id}/tickets
struct TicketRequest
{
	/// "role": "god" takes a god slot. "observer" only watches, takes no slot and can join a full room.
	std::string role {k_GodRole};
};

/// POST /api/v1/servers/{id}/tickets (201)
struct JoinTicket
{
	/// "url": the WSS address of the game socket of the server
	std::string url;
	/// "ticket": a PASETO v4.public token that the client sends when the game socket opens
	std::string ticket;
	/// "expires": 60 seconds after the lobby made it
	int64_t expires {0};
	/// "role": the role that the ticket gives
	std::string role {k_GodRole};
};

/// The codes of the problems that the front end tells the player about
namespace problems
{
/// The account has no email address (403)
constexpr std::string_view k_EmailRequired = "email_required";
/// The gods fill the room of the server. An observer ticket can still join (409).
constexpr std::string_view k_ServerFull = "server_full";
/// The game of the server started (409)
constexpr std::string_view k_GameStarted = "game_started";
/// The room of the server is locked (409)
} // namespace problems

/// A clan in a list. Not in the contract of the lobby yet: the shape of the plan.
struct ClanSummary
{
	/// "id"
	int64_t id {0};
	/// "name"
	std::string name;
	/// "points"
	double points {0.0};
};

/// GET /api/v1/me/clans: {"clans": [...]}. Not in the contract of the lobby yet.
struct ClanList
{
	std::vector<ClanSummary> clans;
};

/// GET /api/v1/clans/{id}. Not in the contract of the lobby yet.
// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct ClanDetails
{
	/// "id"
	int64_t id {0};
	/// "name"
	std::string name;
	/// "description": the motto of the clan
	std::string description;
	/// "leader": the name of the leader's account
	std::string leader;
	/// "url": the web site of the clan, can be empty
	std::string url;
	/// "points": the credits of the clan
	double points {0.0};
	/// "members": the number of members
	int32_t members {0};
};

/// A line of a ranking
struct RankingEntry
{
	/// "position": 1 for the first
	int32_t position {0};
	/// The player ("account" "id") or the clan ("id")
	int64_t id {0};
	/// The player ("account" "name") or the clan ("name")
	std::string name;
	/// "points"
	double points {0.0};
	/// "games_ranked" of a player. A clan has none.
	int32_t gamesRanked {0};
};

/// The rows of a ranking, from an offset
struct RankingQuery
{
	/// At most this many rows, from 1 to 100
	int32_t limit {50};
	/// The rows to skip
	int32_t offset {0};
};

/// GET /api/v1/rankings/players?limit=N&offset=M ("players") and GET /api/v1/rankings/clans?limit=N&offset=M
/// ("clans")
// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct RankingPage
{
	/// "count": the number of rows of the whole ranking
	int32_t count {0};
	/// "players" or "clans"
	std::vector<RankingEntry> entries;
};

/// A line of the Player Details tab: a label and a value, as the lobby gives them
struct PlayerDetailLine
{
	/// "label"
	std::string label;
	/// "value"
	std::string value;
};

/// GET /api/v1/players/{id}/details?version=<game version>: the lines of the Player Details tab for a player, in the
/// order of the lobby. The lobby gives all the labels and all the values (deviation 226).
struct PlayerDetailLines
{
	/// "lines"
	std::vector<PlayerDetailLine> lines;
};

/// GET /api/v1/players/{id}: the profile of a player.
// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct PlayerDetails
{
	/// "id"
	int64_t id {0};
	/// "name"
	std::string name;
	/// "points"
	double points {0.0};
	/// "games_ranked"
	int32_t gamesRanked {0};
	/// "clans"
	std::vector<ClanSummary> clans;
};

/// GET /api/v1/me/weather?date=YYYY-MM-DD: the real-world weather at the place of the player on a day. Not in the
/// contract of the lobby yet.
struct RealWeather
{
	/// "temperature": in degrees
	int32_t temperature {0};
	/// "visibility"
	int32_t visibility {0};
	/// "type": the weather preset, 0 to 12
	int32_t type {0};
	/// "city"
	std::string city;
	/// "area": can be empty
	std::string area;
	/// "country": the two-letter code of the country
	std::string country;
};

/// A day of the calendar, for the weather
struct Date
{
	int32_t year {0};
	int32_t month {0};
	int32_t day {0};
};

/// POST /api/v1/me/creatures: the files of the player's creature as multipart/form-data, as the creature upload tool of
/// the game sent them
struct CreatureUpload
{
	/// The field "lhp": creature.lhp, the package of the values and the pictures of the creature's web page
	std::vector<uint8_t> package;
	/// The field "mind": the creature's mind file, with its file name
	std::vector<uint8_t> mind;
	std::string mindFileName;
	/// The field "physique": the creature's physique file, with its file name
	std::vector<uint8_t> physique;
	std::string physiqueFileName;
};

/// The names of the fields of the creature upload
constexpr std::string_view k_UploadPackageField = "lhp";
constexpr std::string_view k_UploadMindField = "mind";
constexpr std::string_view k_UploadPhysiqueField = "physique";
constexpr std::string_view k_UploadPackageFileName = "creature.lhp";

/// The answer of POST /api/v1/me/creatures
struct CreatureUploadReply
{
	/// "url": the web page of the creature
	std::string url;
};

/// The creature of a clan, at /api/v1/clans/{id}/creature. The game of the team leader sent it at the end of the last
/// clan game. The lobby gives it to the player who uses the clan in a room. It takes it one time from the player who
/// played for the clan, after the result of the game. The two buffers go as base64 in the JSON.
// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct ClanCreature
{
	/// "alignment": the alignment of the god of the team leader at the end of the game
	float alignment {0.0f};
	/// "mind": the creature file of the clan creature
	std::vector<uint8_t> mind;
	/// "physique": the second buffer of the game. The lobby calls it the physique, but the game puts the user data of
	/// the team leader in it (the profile record with no login name and no password, deviation 326). The lobby never
	/// reads the bytes.
	std::vector<uint8_t> physique;
};

/// Before the first clan game the clan has no creature. The lobby then tells the game to make a new creature of a type
/// with a name.
// The report comes from the copy of an optional that holds a value.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct NewClanCreature
{
	/// "creature_type": the row of the creature table, 0 to 16
	int32_t type {0};
	/// "name"
	std::string name;
};

/// What the lobby has for a clan
enum class ClanCreatureKind : uint8_t
{
	/// "none": the clan has no creature. The god brings the creature of its player.
	None,
	/// "stored": the creature that the clan kept from its last game
	Stored,
	/// "create": the order to make a new creature
	Create,
};

/// GET /api/v1/clans/{id}/creature: {"kind": "stored" | "create" | "none", "alignment", "mind", "physique",
/// "creature_type", "name", "updated"}. Only the members of the kind have a value.
struct ClanCreatureReply
{
	ClanCreatureKind kind {ClanCreatureKind::None};
	/// The stored creature, when the kind is Stored
	std::optional<ClanCreature> creature;
	/// The order for a new creature, when the kind is Create
	std::optional<NewClanCreature> make;
};

/// The body of an answer with an error (RFC 9457, application/problem+json)
struct Problem
{
	/// "type"
	std::string type;
	/// "title"
	std::string title;
	/// "status"
	int32_t status {0};
	/// "detail"
	std::string detail;
	/// "code": the code of the error that a program can read
	std::string code;
	/// "members" and "slots" of the problem "too_many_players": the players of the lobby and the slots of the new map. 0
	/// when the problem does not give them.
	int32_t members {0};
	int32_t slots {0};
	/// "expected" of the problem "wrong_version": the build id that the service needs. Empty when the problem does not
	/// give it.
	std::string expected;
	/// "download" of the problem "wrong_version": the page where the player gets the new version. Can be empty.
	std::string download;
	/// The names of the members of "errors": the fields of the request that the lobby did not take. Empty when the problem
	/// gives no errors.
	std::vector<std::string> errorFields;
};

/// A frame of the push channel. An event: {"seq": n, "type": "...", "time": "...", "data": {...}}. A control frame
/// ("hello", "subscribed", "unsubscribed", "resumed", "resync", "error") has no "seq".
struct PushEvent
{
	/// "seq": the number of the event, which goes up by one for each event that the lobby sends to any client. None for
	/// a control frame.
	std::optional<int64_t> seq;
	/// "type", for example "servers.changed"
	std::string type;
	/// "time": the ISO 8601 time of the event, empty for a control frame
	std::string time;
	/// "data": the JSON text of the data of the frame
	std::string data;
};

/// The names of the frames of the push channel
namespace events
{
// The control frames
constexpr std::string_view k_Hello = "hello";
constexpr std::string_view k_Resumed = "resumed";
constexpr std::string_view k_Resync = "resync";
constexpr std::string_view k_Subscribed = "subscribed";
// The events
constexpr std::string_view k_ChatLine = "chat.line";
constexpr std::string_view k_ChatJoined = "chat.joined";
constexpr std::string_view k_ChatLeft = "chat.left";
constexpr std::string_view k_ServersChanged = "servers.changed";
constexpr std::string_view k_ServersRemoved = "servers.removed";
constexpr std::string_view k_RoomChanged = "room.changed";
constexpr std::string_view k_ServerBanned = "server.banned";
constexpr std::string_view k_AccountBanned = "account.banned";
constexpr std::string_view k_AccountEditor = "account.editor";
constexpr std::string_view k_AccountDebugger = "account.debugger";
constexpr std::string_view k_RoomClanChosen = "room.clan_chosen";
constexpr std::string_view k_PointsChanged = "points.changed";
constexpr std::string_view k_PingLine = "ping.line";
constexpr std::string_view k_PingHere = "ping.here";
} // namespace events

/// The data of "hello" (the first frame on each connection), "resumed" and "resync": the epoch of the push process
/// and the number of its last event
struct PushPosition
{
	/// "epoch": a new push process has a new epoch, and the events of the old one are lost
	std::string epoch;
	/// "seq"
	int64_t seq {0};
};

/// The data of "error"
struct PushError
{
	/// "code"
	std::string code;
	/// "detail"
	std::string detail;
	/// "channel", when the error is about a channel
	std::string channel;
};

/// The data of "servers.changed" ({"server": {...}}) and of "servers.removed" ({"id": "...", "reason": "..."})
struct ServerChange
{
	ServerEntry server;
	bool removed {false};
	/// The reason of a removal
	std::string reason;
};

/// The data of "points.changed" after a ranked game
struct PointsChange
{
	/// "points": the new points of the player
	double points {0.0};
	/// "games_ranked"
	int32_t gamesRanked {0};
	/// "position": the place of the player in the game
	int32_t position {0};
	/// "change": the points won or lost
	double change {0.0};
};

/// The most characters of a chat line. The chat box of the game takes 254 characters.
constexpr size_t k_MostChatCharacters = 254;

/// POST /api/v1/chat/channels/{channel}/messages: a line of 1 to 254 characters to the lobby or to the room of a server
struct ChatLineRequest
{
	/// "text"
	std::string text;
	/// "to": the account of the one player of the room that gets a private line. None for a line to all.
	std::optional<int64_t> to;
};

/// The data of "chat.line": {"channel": "...", "from": {"id": n, "name": "..."}, "text": "..."}
struct ChatLine
{
	/// "channel"
	std::string channel;
	/// "from"
	AccountRef from;
	/// "text"
	std::string text;
	/// "staff": true for a line of a confirmed staff account, false when it is missing
	bool staff {false};
	/// "to": the one player that gets a private line. None for a line to all.
	std::optional<AccountRef> to;
};

/// A line of "history" in "subscribed": {"seq": n, "time": "...", "from": {...}, "text": "...", "staff": true}
struct ChatHistoryLine
{
	/// "seq": the number of the "chat.line" event of the line, 0 when it is missing
	int64_t seq {0};
	/// "time": milliseconds since 1970 (UTC)
	int64_t time {0};
	/// "from"
	AccountRef from;
	/// "text"
	std::string text;
	/// "staff"
	bool staff {false};
};

/// The data of the control frame "subscribed": the channel, the people in a chat channel and, for the main lobby
/// room, its last lines
struct ChannelSubscribed
{
	/// "channel"
	std::string channel;
	/// "members": the account of each person, from {"account": {...}, "status": "..."}
	std::vector<AccountRef> members;
	/// "history": the last lines, the oldest first. Empty for a channel that has no history.
	std::vector<ChatHistoryLine> history;
};

/// The data of "chat.joined" and of "chat.left": {"channel": "...", "account": {...}}
struct ChatPresence
{
	/// "channel"
	std::string channel;
	/// "account"
	AccountRef account;
};

/// The ping server of the game goes through the lobby (user answer GBX-1 b): the ping, the lines to one account, and the
/// lines and announcements of the staff as push events.
/// POST /api/v1/me/pings: the ping, with the account ids of the player's friends
struct PingRequest
{
	/// "friends"
	std::vector<int64_t> friends;
};

/// The most friends that one ping can send
constexpr size_t k_MostPingFriends = 100;

/// The answer of a ping: {"online": [...], "here": [{"id": n, "name": "..."}, ...]}
struct PingReply
{
	/// "online": the friends that are online
	std::vector<int64_t> online;
	/// "here": the announcements, each a number of the staff with its line as the name
	std::vector<AccountRef> here;
};

/// The data of "ping.line": {"from": {"id": n, "name": "..."}, "text": "..."}. A line from a person to the player, or a
/// line of the staff. POST /api/v1/accounts/{id}/lines sends a line to one account, with a ChatLineRequest.
struct PingLine
{
	/// "from"
	AccountRef from;
	/// "text"
	std::string text;
};

/// The data of "ping.here": {"people": [{"id": n, "name": "..."}, ...]}, the announcements
struct PingHere
{
	/// "people"
	std::vector<AccountRef> people;
};

/// GET /api/v1/account-names/{name}: whether a name can have a new account
struct AccountNameCheck
{
	/// "name"
	std::string name;
	/// "valid": 3 to 32 letters and digits, with no blocked word or reserved name
	bool valid {false};
	/// "available": valid, and no account has it
	bool available {false};
};

/// PUT /api/v1/servers/{id}/clan: "Use This Clan" for a god in the room of the server, or none to play for itself
struct UseClanRequest
{
	/// "clan": null to play for itself
	std::optional<int64_t> clan;
};

/// The answer of "Use This Clan": {"clan": {...}} or {"clan": null}
struct UsedClan
{
	std::optional<ClanRef> clan;
};

/// The data of "room.changed": who is in the room of a server
struct RoomChange
{
	/// "server": the id of the server
	std::string server;
	/// "gamemode"
	std::string gamemode;
	/// "players"
	std::vector<RoomPlayer> players;
};

/// The data of "room.clan_chosen": a god in the room plays for a clan, or for itself
struct RoomClanChoice
{
	/// "server"
	std::string server;
	/// "account"
	AccountRef account;
	/// "clan": none when the god plays for itself
	std::optional<ClanRef> clan;
};

/// The data of "server.banned": a game server banned the account
struct ServerBanned
{
	/// "server": "id"
	std::string server;
	/// "server": "name"
	std::string name;
	/// "reason"
	std::string reason;
};

/// The data of "account.editor": staff gave or removed the editor right of the account
struct EditorChange
{
	/// "editor"
	bool editor {false};
};

/// The data of "account.debugger": staff gave or removed the debugger mark of the account
struct DebuggerChange
{
	/// "debugger"
	bool debugger {false};
};

/// The data of "account.banned"
struct Ban
{
	/// "reason"
	std::string reason;
};

/// The channels of the push channel
constexpr std::string_view k_ServersChannel = "servers";
/// The main lobby room: the chat beside the list of the sessions
constexpr std::string_view k_LobbyChannel = "lobby";
/// The channel of the room of a game server is this text and the id of the server
constexpr std::string_view k_ServerChannelPrefix = "server-";

/// The close codes of the push channel
constexpr uint16_t k_CloseSignedOut = 4001;
constexpr uint16_t k_CloseBanned = 4003;

} // namespace openblack::lobby_api
