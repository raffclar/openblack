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
#include <ranges>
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
	_packs.clear();
	for (auto& queue : _queues)
	{
		queue.clear();
	}
	_running = {};
	_left = 0;
	_sinceSave = 0;
	_listRequest = SendRequest(_site + "/assets/index.json", std::nullopt, k_MostListBytes, [this](HttpResponse&& r) {
		_listRequest.reset();
		OnList(std::move(r));
	});
}

void GameFilesDownload::Stop()
{
	if (!Active())
	{
		return;
	}
	++_run;
	CancelAll();
	SaveRecord();
	_state = State::Stopped;
}

std::optional<HttpRequestId> GameFilesDownload::SendRequest(std::string address,
                                                            std::optional<std::pair<uint64_t, uint64_t>> range, uint64_t most,
                                                            std::function<void(HttpResponse&&)> done)
{
	const auto token = _token();
	if (!token || token->empty())
	{
		Fail(Failure::SignedOut);
		return std::nullopt;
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
	return _http.Send(std::move(request),
	                  [this, run, alive = std::weak_ptr<bool>(_alive), done = std::move(done)](HttpResponse&& response) {
		                  if (alive.expired() || run != _run || !Active())
		                  {
			                  return;
		                  }
		                  done(std::move(response));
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
		Refuse(response);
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
	_left = _items.size();

	// A pack must come in one request
	const auto packs = lobby_api::PlanGameFilePacks(
	    _index, k_ChunkBytes, [&byContent](std::string_view sha256) { return byContent.contains(sha256); });
	for (const auto* pack : packs)
	{
		PackJob job {.pack = pack, .items = {}, .lane = LaneOf(pack->size)};
		for (const auto& member : pack->members)
		{
			if (const auto found = byContent.find(member.sha256); found != byContent.end())
			{
				_items[found->second].pack = _packs.size();
				job.items.push_back(found->second);
			}
		}
		_packs.push_back(std::move(job));
	}

	// The jobs go in the order of the list. A pack goes in the place of its first item.
	std::vector<bool> queued(_packs.size(), false);
	for (size_t number = 0; number < _items.size(); ++number)
	{
		const auto& item = _items[number];
		if (!item.pack)
		{
			_queues[static_cast<size_t>(LaneOf(item.first->size))].push_back({.isPack = false, .number = number});
		}
		else if (!queued[*item.pack])
		{
			queued[*item.pack] = true;
			_queues[static_cast<size_t>(_packs[*item.pack].lane)].push_back({.isPack = true, .number = *item.pack});
		}
	}
	_state = State::Downloading;
	Pump();
}

void GameFilesDownload::Pump()
{
	constexpr std::array<size_t, k_LaneCount> k_Limits {k_SmallDownloads, k_OtherDownloads};
	for (size_t lane = 0; lane < k_LaneCount; ++lane)
	{
		auto& queue = _queues[lane];
		while (Active() && _running[lane] < k_Limits[lane] && !queue.empty())
		{
			const auto job = queue.front();
			queue.pop_front();
			++_running[lane];
			if (job.isPack)
			{
				StartPack(job.number);
			}
			else
			{
				_items[job.number].lane = static_cast<Lane>(lane);
				StartItem(job.number);
			}
		}
	}
	if (_state == State::Downloading && _left == 0)
	{
		// The folder holds all the files of this list
		_complete = lobby_api::CompleteMarkOf(_index, _listSha256);
		SaveRecord();
		_state = State::Ready;
	}
}

void GameFilesDownload::StartItem(size_t number)
{
	auto& item = _items[number];
	const auto& file = *item.first;
	const uint64_t unit = file.blocks.empty() ? k_ChunkBytes : _index.blockSize;
	item.tries = 0;
	item.offset = 0;
	if (const auto part = _store.PartSize(file.sha256); part && *part <= file.size)
	{
		// The bytes before the last whole block or chunk are there. The final check of the SHA-256 finds a bad part.
		item.offset = *part >= file.size ? file.size : *part / unit * unit;
		_progress.bytesDone += item.offset;
	}
	if (file.size == 0 && !_store.WritePart(file.sha256, 0, {}))
	{
		Fail(Failure::Store);
		return;
	}
	if (item.offset < file.size)
	{
		SendChunk(number);
		return;
	}
	switch (Finish(number))
	{
	case Check::Done:
		EndItem(number);
		break;
	case Check::Again:
		SendChunk(number);
		break;
	case Check::Failed:
		break;
	}
}

void GameFilesDownload::SendChunk(size_t number)
{
	auto& item = _items[number];
	const auto& file = *item.first;
	const uint64_t chunk =
	    file.blocks.empty() ? k_ChunkBytes : std::max<uint64_t>(1, k_ChunkBytes / _index.blockSize) * _index.blockSize;
	const uint64_t count = std::min(chunk, file.size - item.offset);
	// A request of the whole file has no range
	std::optional<std::pair<uint64_t, uint64_t>> range;
	if (item.offset != 0 || count != file.size)
	{
		range.emplace(item.offset, item.offset + count - 1);
	}
	const auto offset = item.offset;
	item.request =
	    SendRequest(_site + "/assets/sha256/" + file.sha256, range, count,
	                [this, number, offset, count](HttpResponse&& r) { OnChunk(number, offset, count, std::move(r)); });
}

void GameFilesDownload::OnChunk(size_t number, uint64_t offset, uint64_t count, HttpResponse&& response)
{
	auto& item = _items[number];
	item.request.reset();
	const auto& file = *item.first;
	if (response.status == 403)
	{
		Refuse(response);
		return;
	}
	const bool whole = offset == 0 && count == file.size;
	const int expected = whole ? 200 : 206;
	if (response.error != HttpError::None || response.status != expected || response.body.size() != count)
	{
		// A 401 is an access token that ran out: the next request asks for a fresh one
		if (++item.tries < k_RequestTries)
		{
			SendChunk(number);
		}
		else if (response.status == 401)
		{
			Refuse(response);
		}
		else
		{
			Fail(Failure::Network);
		}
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
				if (RestartFile(number))
				{
					SendChunk(number);
				}
				return;
			}
		}
	}
	if (!_store.WritePart(file.sha256, offset, response.body))
	{
		Fail(Failure::Store);
		return;
	}
	item.tries = 0;
	item.offset = offset + count;
	_progress.bytesDone += count;
	if (item.offset < file.size)
	{
		SendChunk(number);
		return;
	}
	switch (Finish(number))
	{
	case Check::Done:
		EndItem(number);
		Pump();
		break;
	case Check::Again:
		SendChunk(number);
		break;
	case Check::Failed:
		break;
	}
}

void GameFilesDownload::StartPack(size_t number)
{
	auto& job = _packs[number];
	const auto& pack = *job.pack;
	job.request = SendRequest(_site + "/assets/sha256/" + pack.sha256, std::nullopt, pack.size,
	                          [this, number](HttpResponse&& r) { OnPack(number, std::move(r)); });
}

void GameFilesDownload::OnPack(size_t number, HttpResponse&& response)
{
	auto& job = _packs[number];
	job.request.reset();
	const auto& pack = *job.pack;
	if (response.status == 403)
	{
		Refuse(response);
		return;
	}
	if (response.error != HttpError::None || response.status != 200 || response.body.size() != pack.size)
	{
		if (++job.tries < k_RequestTries)
		{
			StartPack(number);
		}
		else if (response.status == 401)
		{
			Refuse(response);
		}
		else
		{
			DropPack(number);
			Pump();
		}
		return;
	}
	// Each file of the pack must have the size and the SHA-256 of the list before the download keeps one of them
	const auto body = std::span<const uint8_t>(response.body);
	std::vector<std::span<const uint8_t>> parts;
	parts.reserve(job.items.size());
	bool correct = sha256::HexOf(body) == pack.sha256;
	for (const auto itemNumber : job.items)
	{
		if (!correct)
		{
			break;
		}
		const auto& file = *_items[itemNumber].first;
		const auto member = std::ranges::find(pack.members, file.sha256, &lobby_api::GameFilePackMember::sha256);
		correct = member != pack.members.end() && member->size == file.size;
		if (correct)
		{
			parts.push_back(body.subspan(member->offset, member->size));
			correct = sha256::HexOf(parts.back()) == file.sha256;
		}
	}
	if (!correct)
	{
		DropPack(number);
		Pump();
		return;
	}
	--_running[static_cast<size_t>(job.lane)];
	for (size_t at = 0; at < job.items.size(); ++at)
	{
		const auto itemNumber = job.items[at];
		auto& item = _items[itemNumber];
		const auto& file = *item.first;
		if (!_store.WritePart(file.sha256, 0, parts[at]))
		{
			Fail(Failure::Store);
			return;
		}
		item.offset = file.size;
		_progress.bytesDone += file.size;
		switch (Finish(itemNumber))
		{
		case Check::Done:
			EndItem(itemNumber);
			break;
		case Check::Again:
			// The part file did not keep the bytes: the file comes alone, before the other jobs
			item.pack.reset();
			_queues[static_cast<size_t>(LaneOf(file.size))].push_front({.isPack = false, .number = itemNumber});
			break;
		case Check::Failed:
			return;
		}
	}
	Pump();
}

void GameFilesDownload::DropPack(size_t number)
{
	auto& job = _packs[number];
	--_running[static_cast<size_t>(job.lane)];
	// The files go before the other jobs, in the order of the pack
	for (const auto itemNumber : std::views::reverse(job.items))
	{
		auto& item = _items[itemNumber];
		if (!item.done)
		{
			item.pack.reset();
			_queues[static_cast<size_t>(LaneOf(item.first->size))].push_front({.isPack = false, .number = itemNumber});
		}
	}
}

bool GameFilesDownload::RestartFile(size_t number)
{
	auto& item = _items[number];
	_store.DropPart(item.first->sha256);
	if (item.retried)
	{
		Fail(Failure::Check);
		return false;
	}
	item.retried = true;
	_progress.bytesDone -= std::min(_progress.bytesDone, item.offset);
	item.offset = 0;
	item.tries = 0;
	return true;
}

GameFilesDownload::Check GameFilesDownload::Finish(size_t number)
{
	const auto& item = _items[number];
	const auto& file = *item.first;
	if (_store.PartSha256(file.sha256) != std::optional<std::string>(file.sha256))
	{
		return RestartFile(number) ? Check::Again : Check::Failed;
	}
	for (const auto* placed : item.files)
	{
		if (!_store.Place(file.sha256, placed->path))
		{
			Fail(Failure::Store);
			return Check::Failed;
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
	return Check::Done;
}

void GameFilesDownload::EndItem(size_t number)
{
	auto& item = _items[number];
	item.done = true;
	if (item.lane)
	{
		--_running[static_cast<size_t>(*item.lane)];
	}
	--_left;
}

void GameFilesDownload::Fail(Failure failure)
{
	++_run;
	CancelAll();
	SaveRecord();
	_state = State::Failed;
	_failure = failure;
}

void GameFilesDownload::Refuse(const HttpResponse& response)
{
	_refusal = std::string(response.Text().substr(0, k_MostRefusalChars));
	Fail(Failure::Refused);
}

void GameFilesDownload::CancelAll()
{
	const auto cancel = [this](std::optional<HttpRequestId>& request) {
		if (request)
		{
			_http.Cancel(*request);
			request.reset();
		}
	};
	cancel(_listRequest);
	for (auto& item : _items)
	{
		cancel(item.request);
	}
	for (auto& job : _packs)
	{
		cancel(job.request);
	}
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
