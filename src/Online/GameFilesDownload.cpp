/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GameFilesDownload.h"

#include <algorithm>
#include <span>
#include <unordered_map>
#include <utility>

#include "GameFilesStoreInterface.h"
#include "Sha256.h"

namespace openblack::online
{

namespace
{
constexpr size_t k_MostRefusalChars = 512;
constexpr uint64_t k_MostListBytes = 16ULL * 1024 * 1024;
} // namespace

GameFilesDownload::GameFilesDownload(HttpClientInterface& http, GameFilesStoreInterface& store, std::string site,
                                     AccessToken token)
    : _http(http)
    , _store(store)
    , _site(std::move(site))
    , _token(std::move(token))
{
}

GameFilesDownload::~GameFilesDownload()
{
	if (Active())
	{
		Stop();
	}
}

void GameFilesDownload::Start()
{
	if (Active())
	{
		return;
	}
	++_run;
	_state = State::GettingList;
	_failure = Failure::None;
	_refusal.clear();
	_progress = {};
	_items.clear();
	_current = 0;
	_tries = 0;
	_sinceSave = 0;
	SendRequest(_site + "/assets/index.json", std::nullopt, k_MostListBytes,
	            [this](HttpResponse&& r) { OnList(std::move(r)); });
}

void GameFilesDownload::Stop()
{
	if (!Active())
	{
		return;
	}
	++_run;
	if (_request)
	{
		_http.Cancel(*_request);
		_request.reset();
	}
	SaveRecord();
	_state = State::Stopped;
}

void GameFilesDownload::SendRequest(std::string address, std::optional<std::pair<uint64_t, uint64_t>> range, uint64_t most,
                                    std::function<void(HttpResponse&&)> done)
{
	const auto token = _token();
	if (!token || token->empty())
	{
		Fail(Failure::SignedOut);
		return;
	}
	HttpRequest request {
	    .method = HttpMethod::Get,
	    .url = std::move(address),
	    .headers = {{"Authorization", "Bearer " + *token}},
	    .large = true,
	    .mostBytes = static_cast<size_t>(most),
	};
	if (range)
	{
		request.headers.emplace_back("Range", "bytes=" + std::to_string(range->first) + "-" + std::to_string(range->second));
	}
	const auto run = _run;
	_request = _http.Send(std::move(request),
	                      [this, run, alive = std::weak_ptr<bool>(_alive), done = std::move(done)](HttpResponse&& response) {
		                      if (alive.expired() || run != _run)
		                      {
			                      return;
		                      }
		                      _request.reset();
		                      if (Active())
		                      {
			                      done(std::move(response));
		                      }
	                      });
}

void GameFilesDownload::OnList(HttpResponse&& response)
{
	if (response.error != HttpError::None)
	{
		Fail(Failure::Network);
		return;
	}
	if (response.status == 204)
	{
		Fail(Failure::NoMark);
		return;
	}
	if (response.status == 401 || response.status == 403)
	{
		_refusal = std::string(response.Text().substr(0, k_MostRefusalChars));
		Fail(Failure::Refused);
		return;
	}
	if (response.status != 200)
	{
		Fail(Failure::Network);
		return;
	}
	auto index = lobby_api::ParseGameFilesIndex(response.Text());
	if (!index)
	{
		Fail(Failure::List);
		return;
	}
	_index = std::move(*index);
	_listSha256 = sha256::HexOf(response.body);
	const auto recordText = _store.LoadRecord();
	_record = lobby_api::ParseGameFilesRecord(recordText).value_or(lobby_api::GameFilesRecord {});
	_complete = lobby_api::ParseGameFilesComplete(recordText);
	const auto plan =
	    lobby_api::PlanGameFiles(_index, _record, [this](std::string_view path) { return _store.FileSize(path); });
	if (!plan.empty() && _complete.has_value())
	{
		// The download changes the folder, so the folder is not complete until the end. The record loses its mark before
		// the first file changes.
		_complete.reset();
		if (!_store.SaveRecord(lobby_api::ToJson(_record, _complete)))
		{
			Fail(Failure::Store);
			return;
		}
	}
	std::unordered_map<std::string_view, size_t> byContent;
	for (const auto* file : plan)
	{
		const auto [found, added] = byContent.try_emplace(file->sha256, _items.size());
		if (added)
		{
			_items.push_back({.first = file, .files = {}});
			_progress.bytesTotal += file->size;
		}
		_items[found->second].files.push_back(file);
	}
	_progress.filesTotal = plan.size();
	_state = State::Downloading;
	NextItem();
}

void GameFilesDownload::NextItem()
{
	while (_current < _items.size())
	{
		const auto& item = _items[_current];
		const auto& file = *item.first;
		const uint64_t unit = file.blocks.empty() ? k_ChunkBytes : _index.blockSize;
		_retriedFile = false;
		_tries = 0;
		_offset = 0;
		if (const auto part = _store.PartSize(file.sha256); part && *part <= file.size)
		{
			// The bytes before the last whole block or chunk are there. The final check of the SHA-256 finds a bad part.
			_offset = *part >= file.size ? file.size : *part / unit * unit;
			_progress.bytesDone += _offset;
		}
		if (file.size == 0 && !_store.WritePart(file.sha256, 0, {}))
		{
			Fail(Failure::Store);
			return;
		}
		if (_offset < file.size)
		{
			NextChunk();
			return;
		}
		if (!Finish(item))
		{
			return;
		}
		++_current;
	}
	// The folder holds all the files of this list
	_complete = lobby_api::CompleteMarkOf(_index, _listSha256);
	SaveRecord();
	_state = State::Ready;
}

void GameFilesDownload::NextChunk()
{
	const auto& file = *_items[_current].first;
	const uint64_t chunk =
	    file.blocks.empty() ? k_ChunkBytes : std::max<uint64_t>(1, k_ChunkBytes / _index.blockSize) * _index.blockSize;
	const uint64_t count = std::min(chunk, file.size - _offset);
	// A request of the whole file has no range
	std::optional<std::pair<uint64_t, uint64_t>> range;
	if (_offset != 0 || count != file.size)
	{
		range.emplace(_offset, _offset + count - 1);
	}
	const auto offset = _offset;
	SendRequest(_site + "/assets/sha256/" + file.sha256, range, count,
	            [this, offset, count](HttpResponse&& r) { OnChunk(offset, count, std::move(r)); });
}

void GameFilesDownload::OnChunk(uint64_t offset, uint64_t count, HttpResponse&& response)
{
	const auto& item = _items[_current];
	const auto& file = *item.first;
	if (response.status == 403)
	{
		_refusal = std::string(response.Text().substr(0, k_MostRefusalChars));
		Fail(Failure::Refused);
		return;
	}
	const bool whole = offset == 0 && count == file.size;
	const int expected = whole ? 200 : 206;
	if (response.error != HttpError::None || response.status != expected || response.body.size() != count)
	{
		// A 401 is an access token that ran out: the next request asks for a fresh one
		if (++_tries >= k_RequestTries)
		{
			if (response.status == 401)
			{
				_refusal = std::string(response.Text().substr(0, k_MostRefusalChars));
			}
			Fail(response.status == 401 ? Failure::Refused : Failure::Network);
			return;
		}
		NextChunk();
		return;
	}
	if (!file.blocks.empty())
	{
		const auto first = offset / _index.blockSize;
		for (uint64_t block = 0; block * _index.blockSize < count; ++block)
		{
			const auto start = block * _index.blockSize;
			const auto length = std::min<uint64_t>(_index.blockSize, count - start);
			const auto bytes = std::span<const uint8_t>(response.body).subspan(start, length);
			if (sha256::HexOf(bytes) != file.blocks[first + block])
			{
				// A bad block: the file starts again one time
				if (!RestartFile())
				{
					return;
				}
				NextChunk();
				return;
			}
		}
	}
	if (!_store.WritePart(file.sha256, offset, response.body))
	{
		Fail(Failure::Store);
		return;
	}
	_tries = 0;
	_offset = offset + count;
	_progress.bytesDone += count;
	if (_offset < file.size)
	{
		NextChunk();
		return;
	}
	if (Finish(item))
	{
		++_current;
		NextItem();
	}
}

bool GameFilesDownload::RestartFile()
{
	const auto& file = *_items[_current].first;
	_store.DropPart(file.sha256);
	if (_retriedFile)
	{
		Fail(Failure::Check);
		return false;
	}
	_retriedFile = true;
	_progress.bytesDone -= std::min(_progress.bytesDone, _offset);
	_offset = 0;
	_tries = 0;
	return true;
}

bool GameFilesDownload::Finish(const Item& item)
{
	const auto& file = *item.first;
	if (_store.PartSha256(file.sha256) != std::optional<std::string>(file.sha256))
	{
		if (!RestartFile())
		{
			return false;
		}
		NextChunk();
		return false;
	}
	for (const auto* placed : item.files)
	{
		if (!_store.Place(file.sha256, placed->path))
		{
			Fail(Failure::Store);
			return false;
		}
		_record[placed->path] = file.sha256;
	}
	_store.DropPart(file.sha256);
	_progress.filesDone += item.files.size();
	_sinceSave += item.files.size();
	if (_sinceSave >= k_SaveEvery)
	{
		SaveRecord();
	}
	return true;
}

void GameFilesDownload::Fail(Failure failure)
{
	++_run;
	if (_request)
	{
		_http.Cancel(*_request);
		_request.reset();
	}
	SaveRecord();
	_state = State::Failed;
	_failure = failure;
}

void GameFilesDownload::SaveRecord()
{
	_sinceSave = 0;
	if (!_record.empty() || _complete.has_value())
	{
		// A record that is not kept only costs a new download of the files at the next start
		static_cast<void>(_store.SaveRecord(lobby_api::ToJson(_record, _complete)));
	}
}

} // namespace openblack::online
