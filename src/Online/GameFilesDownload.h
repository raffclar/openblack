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
/// files at /assets/index.json, and each file at /assets/sha256/<SHA-256>, to an account with the stream_assets mark.
/// 1. The download gets the list. The files that the folder already holds with the right size and the checked SHA-256
///    do not come again, so a second start gets only the files that changed.
/// 2. The download gets each other file in chunks, one request at a time. A chunk of a file that has block hashes is
///    checked at once. When all the bytes are there, the SHA-256 of the file must be the one of the list, and the file
///    goes to its path. The record of the checked files is kept every few files and at the end. At the end, the record
///    also gets the mark that the folder is complete for the list.
/// 3. A stop, or a start after a stop, continues: the files that were done stay, and a file that was in parts continues
///    from the last whole block, or from the last whole chunk.
/// A file that fails its check is got again one time. A second failure ends the download. The calls and the callbacks run
/// on the thread that polls the client of the web calls.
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
	/// The files with the same content: the download gets the bytes one time and puts them at each path
	struct Item
	{
		const lobby_api::GameFile* first {nullptr};
		std::vector<const lobby_api::GameFile*> files;
	};

	void SendRequest(std::string address, std::optional<std::pair<uint64_t, uint64_t>> range, uint64_t most,
	                 std::function<void(HttpResponse&&)> done);
	void OnList(HttpResponse&& response);
	void NextItem();
	void NextChunk();
	void OnChunk(uint64_t offset, uint64_t count, HttpResponse&& response);
	/// Checks the part file and puts the file at its paths. False when it did not finish: it failed, or the file starts again.
	[[nodiscard]] bool Finish(const Item& item);
	/// Removes the part file for a bad check. False when the file already started again one time, and the download failed.
	[[nodiscard]] bool RestartFile();
	void Fail(Failure failure);
	void SaveRecord();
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
	std::optional<HttpRequestId> _request;

	lobby_api::GameFilesIndex _index;
	lobby_api::GameFilesRecord _record;
	/// The mark of the record when the folder holds all the files of a list, else none
	std::optional<lobby_api::GameFilesComplete> _complete;
	/// The SHA-256 of the text of the list
	std::string _listSha256;
	std::vector<Item> _items;
	size_t _current {0};
	/// The next byte of the file of the current item
	uint64_t _offset {0};
	int _tries {0};
	bool _retriedFile {false};
	uint64_t _sinceSave {0};
};

} // namespace openblack::online
