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

#include <array>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <GameFilesIndex.h>

#include "HttpClientInterface.h"

namespace openblack::online
{
class GameFilesStoreInterface;

/// The download of the game files for a desktop game with no install (deviation 313). The site gives the list of the
/// files at /assets/index.json, and each file or pack at /assets/sha256/<SHA-256>, to an account with the stream_assets
/// mark.
/// 1. The download gets the list. The files that the folder already holds with the right size and the checked SHA-256
///    do not come again, so a second start gets only the files that changed.
/// 2. A pack of small files comes in one request when the files that the folder needs have half of its bytes or more
///    (PlanGameFilePacks). The download checks the pack and each file in it. A pack that fails sends its files alone.
/// 3. The download gets each other file in chunks. A chunk of a file that has block hashes is checked at once. When all
///    the bytes are there, the SHA-256 of the file must be the one of the list, and the file goes to its path.
/// 4. The download sends at most k_SmallDownloads requests for small files and k_OtherDownloads requests for the other
///    files and the packs at the same time, in the order of the list. These are the numbers of the web page.
/// 5. The download keeps the record of the checked files every few files and at the end. At the end, the record also
///    gets the mark that the folder is complete for the list.
/// 6. A stop, or a start after a stop, continues: the files that were done stay, and a file that was in parts continues
///    from the last whole block, or from the last whole chunk.
/// The download gets a file that fails its check again one time. A second failure ends the download. The calls and the
/// callbacks run on the thread that polls the client of the web calls.
class GameFilesDownload
{
public:
	enum class State : uint8_t
	{
		Idle,
		/// The download gets the list of the files
		GettingList,
		/// The download gets the files
		Downloading,
		/// The folder holds all the files of the list
		Ready,
		/// The download ended with a failure
		Failed,
		/// The player stopped the download
		Stopped,
	};

	enum class Failure : uint8_t
	{
		None,
		/// The account has no access token
		SignedOut,
		/// The site answered 401 or 403. The refusal text is the answer of the site.
		Refused,
		/// The site answered 204 for the list: the account has no stream_assets mark
		NoMark,
		/// The site did not answer, or answered with a status or a size that does not fit
		Network,
		/// The list is not correct
		List,
		/// The bytes of a file did not match its hashes, also after the second try
		Check,
		/// The folder could not keep a part or a file
		Store,
	};

	struct Progress
	{
		uint64_t filesDone {0};
		uint64_t filesTotal {0};
		uint64_t bytesDone {0};
		uint64_t bytesTotal {0};
	};

	/// Gives the access token of the account for a request, or none when the account is signed out. The caller refreshes a
	/// token that has less than 2 minutes left before it gives it.
	using AccessToken = std::function<std::optional<std::string>()>;

	/// The most bytes of one request for a file
	static constexpr uint64_t k_ChunkBytes = 16ULL * 1024 * 1024;
	/// The tries of a request that failed with a network error or a refused token
	static constexpr int k_RequestTries = 3;
	/// The files between two saves of the record
	static constexpr uint64_t k_SaveEvery = 25;
	/// A file or a pack below this size goes in the lane of the small files, because its time is mostly the time of its
	/// request
	static constexpr uint64_t k_SmallFileBytes = 256ULL * 1024;
	/// The requests for small files at the same time. The site sends many requests on one connection.
	static constexpr size_t k_SmallDownloads = 16;
	/// The requests for the other files and the packs at the same time
	static constexpr size_t k_OtherDownloads = 4;

	/// The site is the address of the site with no "/" at the end, for example "https://bw.zanidrak.com"
	GameFilesDownload(HttpClientInterface& http, GameFilesStoreInterface& store, std::string site, AccessToken token);
	~GameFilesDownload();
	GameFilesDownload(const GameFilesDownload&) = delete;
	GameFilesDownload& operator=(const GameFilesDownload&) = delete;
	GameFilesDownload(GameFilesDownload&&) = delete;
	GameFilesDownload& operator=(GameFilesDownload&&) = delete;

	/// Starts the download. It does nothing while a download runs.
	void Start();
	/// Stops the download and keeps what it did. A result that comes later does not change the state.
	void Stop();

	[[nodiscard]] State GetState() const noexcept { return _state; }
	[[nodiscard]] Failure GetFailure() const noexcept { return _failure; }
	/// The text of the answer of the site for a refusal, else empty
	[[nodiscard]] const std::string& GetRefusal() const noexcept { return _refusal; }
	[[nodiscard]] Progress GetProgress() const noexcept { return _progress; }

private:
	enum class Lane : uint8_t
	{
		Small,
		Other,
	};
	static constexpr size_t k_LaneCount = 2;

	/// The files with the same content: the download gets the bytes one time and puts them at each path
	struct Item
	{
		const lobby_api::GameFile* first {nullptr};
		std::vector<const lobby_api::GameFile*> files;
		/// The pack that brings the bytes, none when the file comes alone
		std::optional<size_t> pack;
		/// The lane of the file when it comes alone and its job started
		std::optional<Lane> lane;
		/// The next byte of the file
		uint64_t offset {0};
		int tries {0};
		bool retried {false};
		bool done {false};
		std::optional<HttpRequestId> request;
	};

	/// A pack and the items that it brings
	struct PackJob
	{
		const lobby_api::GameFilePack* pack {nullptr};
		std::vector<size_t> items;
		Lane lane {Lane::Other};
		int tries {0};
		std::optional<HttpRequestId> request;
	};

	/// A job in the queue of a lane: an item that comes alone, or a pack
	struct Job
	{
		bool isPack {false};
		size_t number {0};
	};

	/// The result of the check of a part file
	enum class Check : uint8_t
	{
		/// The file is at its paths
		Done,
		/// The file starts again from its first byte
		Again,
		/// The download failed
		Failed,
	};

	[[nodiscard]] std::optional<HttpRequestId> SendRequest(std::string address,
	                                                       std::optional<std::pair<uint64_t, uint64_t>> range, uint64_t most,
	                                                       std::function<void(HttpResponse&&)> done);
	void OnList(HttpResponse&& response);
	/// Starts the jobs that the lanes have space for, and sets the state to ready when all the items are done
	void Pump();
	void StartItem(size_t number);
	void StartPack(size_t number);
	void SendChunk(size_t number);
	void OnChunk(size_t number, uint64_t offset, uint64_t count, HttpResponse&& response);
	void OnPack(size_t number, HttpResponse&& response);
	/// Puts the items of a pack that failed in the queues to come alone, before the other jobs
	void DropPack(size_t number);
	/// Checks the part file and puts the file at its paths
	[[nodiscard]] Check Finish(size_t number);
	/// Removes the part file for a bad check. False when the file already started again one time, and the download failed.
	[[nodiscard]] bool RestartFile(size_t number);
	void EndItem(size_t number);
	void Fail(Failure failure);
	void Refuse(const HttpResponse& response);
	void CancelAll();
	void SaveRecord();
	[[nodiscard]] static Lane LaneOf(uint64_t size) noexcept { return size < k_SmallFileBytes ? Lane::Small : Lane::Other; }
	[[nodiscard]] bool Active() const noexcept { return _state == State::GettingList || _state == State::Downloading; }

	HttpClientInterface& _http;
	GameFilesStoreInterface& _store;
	std::string _site;
	AccessToken _token;
	/// The callbacks of the requests hold a weak copy, so that a callback after the destructor does nothing
	std::shared_ptr<bool> _alive {std::make_shared<bool>(true)};

	/// The number of the start or stop that the results of the requests belong to
	uint64_t _run {0};
	State _state {State::Idle};
	Failure _failure {Failure::None};
	std::string _refusal;
	Progress _progress;
	/// The request for the list
	std::optional<HttpRequestId> _listRequest;

	lobby_api::GameFilesIndex _index;
	lobby_api::GameFilesRecord _record;
	/// The mark of the record when the folder holds all the files of a list, else none
	std::optional<lobby_api::GameFilesComplete> _complete;
	/// The SHA-256 of the text of the list
	std::string _listSha256;
	std::vector<Item> _items;
	std::vector<PackJob> _packs;
	std::array<std::deque<Job>, k_LaneCount> _queues;
	std::array<size_t, k_LaneCount> _running {};
	/// The items that are not done
	size_t _left {0};
	uint64_t _sinceSave {0};
};

} // namespace openblack::online
