/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>
#include <cstdio>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "Online/GameFilesDownload.h"
#include "Online/GameFilesStore.h"
#include "Online/GameFilesStoreInterface.h"
#include "Online/HttpClientInterface.h"
#include "Online/Sha256.h"

using namespace openblack;
using online::GameFilesDownload;
using online::HttpResponse;

namespace
{

std::vector<uint8_t> Bytes(std::string_view text)
{
	return {text.begin(), text.end()};
}

std::string HashOf(std::string_view text)
{
	return online::sha256::HexOf(Bytes(text));
}

/// The site: the list and the files by SHA-256. It answers the requests that the download made, with the rules of the real
/// site: a range gives 206, a missing token 401 and the mark check 403.
class FakeSite final: public online::HttpClientInterface
{
public:
	struct Waiting
	{
		online::HttpRequest request;
		online::HttpCallback callback;
		online::HttpRequestId id;
	};

	online::HttpRequestId Send(online::HttpRequest request, online::HttpCallback callback) override
	{
		requests.push_back(request);
		pending.push_back({std::move(request), std::move(callback), ++lastId});
		return lastId;
	}
	void Cancel(online::HttpRequestId id) override { cancelled.push_back(id); }
	void Poll() override {}
	[[nodiscard]] size_t Pending() const override { return pending.size(); }

	/// Answers each request until none is left or a step count ends it
	void Run(size_t most = 100000)
	{
		while (!pending.empty() && most-- > 0)
		{
			auto next = std::move(pending.front());
			pending.pop_front();
			next.callback(Answer(next.request));
		}
	}

	HttpResponse Answer(const online::HttpRequest& request)
	{
		const auto auth = Header(request, "Authorization");
		if (!auth || *auth != "Bearer good")
		{
			return {.status = 401, .body = Bytes("signed out")};
		}
		if (!marked)
		{
			return request.url.ends_with("index.json") ? HttpResponse {.status = 204}
			                                           : HttpResponse {.status = 403, .body = Bytes("game_files_refused")};
		}
		if (request.url.ends_with("/assets/index.json"))
		{
			return {.status = 200, .body = Bytes(listText)};
		}
		const auto slash = request.url.rfind('/');
		const auto sha = request.url.substr(slash + 1);
		const auto found = files.find(sha);
		if (found == files.end())
		{
			return {.status = 404};
		}
		auto data = found->second;
		if (corruptNext > 0 && data.size() > 1 && --corruptNext == 0)
		{
			data[0] ^= 0xFF;
		}
		const auto range = Header(request, "Range");
		if (!range)
		{
			return {.status = 200, .body = std::move(data)};
		}
		uint64_t from = 0;
		uint64_t to = 0;
		if (std::sscanf(range->c_str(), "bytes=%llu-%llu", reinterpret_cast<unsigned long long*>(&from),
		                reinterpret_cast<unsigned long long*>(&to)) != 2 ||
		    to < from || to >= data.size())
		{
			return {.status = 416};
		}
		return {.status = 206,
		        .body = {data.begin() + static_cast<std::ptrdiff_t>(from), data.begin() + static_cast<std::ptrdiff_t>(to) + 1}};
	}

	static std::optional<std::string> Header(const online::HttpRequest& request, std::string_view name)
	{
		for (const auto& [key, value] : request.headers)
		{
			if (key == name)
			{
				return value;
			}
		}
		return std::nullopt;
	}

	/// The addresses of the files that the download asked for, in order (not the list)
	[[nodiscard]] std::vector<std::string> FileRequests() const
	{
		std::vector<std::string> result;
		for (const auto& request : requests)
		{
			if (!request.url.ends_with("index.json"))
			{
				result.push_back(request.url.substr(request.url.rfind('/') + 1));
			}
		}
		return result;
	}

	std::deque<Waiting> pending;
	std::vector<online::HttpRequest> requests;
	std::vector<online::HttpRequestId> cancelled;
	online::HttpRequestId lastId {0};
	std::string listText;
	std::map<std::string, std::vector<uint8_t>> files;
	bool marked {true};
	/// The nth next answer for a file with more than one byte has a wrong first byte
	int corruptNext {0};
};

class FakeStore final: public online::GameFilesStoreInterface
{
public:
	[[nodiscard]] std::optional<uint64_t> FileSize(std::string_view path) const override
	{
		const auto found = placed.find(std::string(path));
		return found == placed.end() ? std::nullopt : std::optional<uint64_t>(found->second.size());
	}
	[[nodiscard]] std::optional<uint64_t> PartSize(std::string_view sha256) const override
	{
		const auto found = parts.find(std::string(sha256));
		return found == parts.end() ? std::nullopt : std::optional<uint64_t>(found->second.size());
	}
	bool WritePart(std::string_view sha256, uint64_t offset, std::span<const uint8_t> bytes) override
	{
		auto& part = parts[std::string(sha256)];
		if (offset > part.size() || failWrite)
		{
			return false;
		}
		part.resize(offset);
		part.insert(part.end(), bytes.begin(), bytes.end());
		return true;
	}
	[[nodiscard]] std::optional<std::string> PartSha256(std::string_view sha256) const override
	{
		const auto found = parts.find(std::string(sha256));
		return found == parts.end() ? std::nullopt : std::optional<std::string>(online::sha256::HexOf(found->second));
	}
	bool Place(std::string_view sha256, std::string_view path) override
	{
		placed[std::string(path)] = parts.at(std::string(sha256));
		return true;
	}
	void DropPart(std::string_view sha256) override { parts.erase(std::string(sha256)); }
	[[nodiscard]] std::string LoadRecord() const override { return record; }
	bool SaveRecord(std::string_view text) override
	{
		if (failSave)
		{
			return false;
		}
		record = std::string(text);
		++saves;
		return true;
	}

	std::map<std::string, std::vector<uint8_t>> placed;
	std::map<std::string, std::vector<uint8_t>> parts;
	std::string record;
	int saves {0};
	bool failWrite {false};
	bool failSave {false};
};

/// A site with files, and the list that describes them. The audio bank is in blocks of 4 bytes.
struct Fixture
{
	static constexpr std::string_view k_A = "abc";
	static constexpr std::string_view k_Empty {};
	static constexpr std::string_view k_Bank = "0123456789";

	Fixture()
	{
		for (const auto text : {k_A, k_Empty, k_Bank})
		{
			site.files[HashOf(text)] = Bytes(text);
		}
		RebuildList();
		token = "good";
	}

	void RebuildList()
	{
		const std::string blocks = "\"" + HashOf("0123") + "\",\"" + HashOf("4567") + "\",\"" + HashOf("89") + "\"";
		site.listText = R"({"format":2,"block_size":4,"hashed_addresses":true,"files":{)"
		                R"("Data/a.txt":{"size":3,"sha256":")" +
		                HashOf(k_A) + R"("},"Data/copy.txt":{"size":3,"sha256":")" + HashOf(k_A) +
		                R"("},"Data/empty.txt":{"size":0,"sha256":")" + HashOf(k_Empty) +
		                R"("},"Audio/bank.bin":{"size":10,"sha256":")" + HashOf(k_Bank) + R"(","blocks":[)" + blocks + "]}}}";
	}

	std::unique_ptr<GameFilesDownload> Make()
	{
		return std::make_unique<GameFilesDownload>(site, store, "https://site.example", [this]() { return token; });
	}

	FakeSite site;
	FakeStore store;
	std::optional<std::string> token;
};

} // namespace

TEST(GameFilesDownload, GetsEveryFileOfTheList)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::GettingList);
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.at("Data/a.txt"), Bytes("abc"));
	EXPECT_EQ(f.store.placed.at("Data/copy.txt"), Bytes("abc"));
	EXPECT_EQ(f.store.placed.at("Data/empty.txt"), Bytes(""));
	EXPECT_EQ(f.store.placed.at("Audio/bank.bin"), Bytes("0123456789"));
	EXPECT_TRUE(f.store.parts.empty());
	const auto progress = download->GetProgress();
	EXPECT_EQ(progress.filesDone, 4U);
	EXPECT_EQ(progress.filesTotal, 4U);
	EXPECT_EQ(progress.bytesDone, 13U);
	EXPECT_EQ(progress.bytesTotal, 13U);
}

TEST(GameFilesDownload, FilesWithTheSameBytesComeOnce)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	const auto requests = f.site.FileRequests();
	EXPECT_EQ(std::ranges::count(requests, HashOf("abc")), 1);
}

TEST(GameFilesDownload, EveryRequestCarriesTheToken)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_FALSE(f.site.requests.empty());
	for (const auto& request : f.site.requests)
	{
		EXPECT_EQ(FakeSite::Header(request, "Authorization"), "Bearer good");
		EXPECT_EQ(request.url.rfind("https://site.example/assets/", 0), 0U);
	}
	EXPECT_EQ(f.site.requests.front().url, "https://site.example/assets/index.json");
}

TEST(GameFilesDownload, ASecondStartGetsOnlyTheFilesThatChanged)
{
	Fixture f;
	{
		auto first = f.Make();
		first->Start();
		f.site.Run();
		ASSERT_EQ(first->GetState(), GameFilesDownload::State::Ready);
	}
	f.site.requests.clear();
	// The bank changes
	const std::string bank = "ABCDEFGHIJ";
	f.site.files[HashOf(bank)] = Bytes(bank);
	f.site.listText.replace(f.site.listText.find(HashOf("0123456789")), 64, HashOf(bank));
	f.site.listText.replace(f.site.listText.find(HashOf("0123")), 64, HashOf("ABCD"));
	f.site.listText.replace(f.site.listText.find(HashOf("4567")), 64, HashOf("EFGH"));
	f.site.listText.replace(f.site.listText.find(HashOf("89")), 64, HashOf("IJ"));

	auto second = f.Make();
	second->Start();
	f.site.Run();
	ASSERT_EQ(second->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.site.FileRequests().size(), 1U);
	EXPECT_EQ(second->GetProgress().filesTotal, 1U);
	EXPECT_EQ(f.store.placed.at("Audio/bank.bin"), Bytes(bank));
}

TEST(GameFilesDownload, AFileThatFitsOneChunkComesWithNoRange)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	// The chunk is 16 MiB, so the 10 bytes of the bank come in one request with a range of the whole file
	bool bankRequest = false;
	for (const auto& request : f.site.requests)
	{
		if (request.url.ends_with(HashOf("0123456789")))
		{
			bankRequest = true;
			EXPECT_FALSE(FakeSite::Header(request, "Range"));
			EXPECT_TRUE(request.large);
			EXPECT_EQ(request.mostBytes, 10U);
		}
	}
	EXPECT_TRUE(bankRequest);
}

TEST(GameFilesDownload, AFilePartContinuesFromTheLastWholeBlock)
{
	Fixture f;
	// A stop left 6 bytes of the bank: one whole block and a half block
	f.store.parts[HashOf("0123456789")] = Bytes("012345");
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	for (const auto& request : f.site.requests)
	{
		if (request.url.ends_with(HashOf("0123456789")))
		{
			EXPECT_EQ(FakeSite::Header(request, "Range"), "bytes=4-9");
		}
	}
	EXPECT_EQ(f.store.placed.at("Audio/bank.bin"), Bytes("0123456789"));
	EXPECT_EQ(download->GetProgress().bytesDone, 13U);
}

TEST(GameFilesDownload, ABadBlockStartsTheFileAgainOneTime)
{
	Fixture f;
	// The first answer for a file of more than 1 byte has a wrong first byte: the bank, which has block hashes
	f.site.corruptNext = 1;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.at("Audio/bank.bin"), Bytes("0123456789"));
	EXPECT_EQ(std::ranges::count(f.site.FileRequests(), HashOf("0123456789")), 2);
}

TEST(GameFilesDownload, AFileWithABadHashStartsAgainOneTime)
{
	Fixture f;
	// The second answer for a file of more than 1 byte is the file "abc", which has no block hashes
	f.site.corruptNext = 2;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.at("Data/a.txt"), Bytes("abc"));
	EXPECT_EQ(std::ranges::count(f.site.FileRequests(), HashOf("abc")), 2);
}

TEST(GameFilesDownload, ASecondBadAnswerFailsTheDownload)
{
	Fixture f;
	// Corrupt the bank twice: its blocks have hashes, so the bad block shows at once
	f.site.files[HashOf("0123456789")][0] = 'X';
	auto download = f.Make();
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Failed);
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::Check);
	EXPECT_EQ(f.store.placed.count("Audio/bank.bin"), 0U);
	EXPECT_TRUE(f.store.parts.empty());
}

TEST(GameFilesDownload, AnAccountWithNoMarkGetsNoFiles)
{
	Fixture f;
	f.site.marked = false;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Failed);
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::NoMark);
	EXPECT_TRUE(f.store.placed.empty());
}

TEST(GameFilesDownload, ARefusedAccountGivesTheTextOfTheSite)
{
	Fixture f;
	f.token = "stale";
	auto download = f.Make();
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Failed);
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::Refused);
	EXPECT_EQ(download->GetRefusal(), "signed out");
}

TEST(GameFilesDownload, ASignedOutAccountDoesNotAsk)
{
	Fixture f;
	f.token.reset();
	auto download = f.Make();
	download->Start();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Failed);
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::SignedOut);
	EXPECT_TRUE(f.site.requests.empty());
}

TEST(GameFilesDownload, ATokenThatRanOutIsAskedForAgain)
{
	Fixture f;
	int calls = 0;
	auto download = std::make_unique<GameFilesDownload>(f.site, f.store, "https://site.example", [&]() {
		// The 3rd token is stale (the request of the small file), the next one is fresh
		return ++calls == 3 ? std::optional<std::string>("stale") : std::optional<std::string>("good");
	});
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Ready);
}

TEST(GameFilesDownload, ALostConnectionTriesAgainThenFails)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run(1); // the list
	// The bank and the small file come at the same time. Each request fails.
	int answers = 0;
	while (!f.site.pending.empty() && download->GetState() == GameFilesDownload::State::Downloading)
	{
		auto next = std::move(f.site.pending.front());
		f.site.pending.pop_front();
		next.callback({.error = online::HttpError::Network});
		++answers;
	}
	// The bank tries 3 times, and the small file tries 2 times before the third failure of the bank
	EXPECT_EQ(answers, 2 * GameFilesDownload::k_RequestTries - 1);
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Failed);
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::Network);
}

TEST(GameFilesDownload, AListThatIsNotCorrectFails)
{
	Fixture f;
	f.site.listText = R"({"format":1,"hashed_addresses":true,"files":{"../x":{"size":1,"sha256":")" + HashOf("x") + R"("}}})";
	auto download = f.Make();
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::List);
}

TEST(GameFilesDownload, AStoreThatCannotWriteFails)
{
	Fixture f;
	f.store.failWrite = true;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::Store);
}

TEST(GameFilesDownload, AStopKeepsTheRecordAndAnAnswerAfterItDoesNothing)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run(2); // the list, and the bank
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Downloading);
	download->Stop();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Stopped);
	EXPECT_EQ(f.site.cancelled.size(), 1U);
	EXPECT_GT(f.store.saves, 0);
	const auto placed = f.store.placed.size();
	// The client answers the cancelled request
	f.site.Run();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Stopped);
	EXPECT_EQ(f.store.placed.size(), placed);

	// A new start continues with the files that are left
	f.site.requests.clear();
	download->Start();
	f.site.Run();
	EXPECT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.size(), 4U);
}

TEST(GameFilesDownload, ADestroyedDownloadIgnoresTheLateAnswer)
{
	Fixture f;
	{
		auto download = f.Make();
		download->Start();
	}
	// The request is still pending in the client, and the answer comes after the download is gone
	f.site.Run();
	EXPECT_TRUE(f.store.placed.empty());
}

namespace
{

/// A list of the third format: the files "abc" and "de" in one pack, and the file "wxyz" alone
struct PackFixture: Fixture
{
	static constexpr std::string_view k_PackBytes = "abcde";

	PackFixture()
	{
		site.files.clear();
		for (const auto text : {std::string_view("abc"), std::string_view("de"), std::string_view("wxyz"), k_PackBytes})
		{
			site.files[HashOf(text)] = Bytes(text);
		}
		site.listText = R"({"format":3,"hashed_addresses":true,"files":{"Data/a.txt":{"size":3,"sha256":")" + HashOf("abc") +
		                R"("},"Data/b.txt":{"size":2,"sha256":")" + HashOf("de") + R"("},"Data/c.txt":{"size":4,"sha256":")" +
		                HashOf("wxyz") + R"("}},"packs":[{"sha256":")" + HashOf(k_PackBytes) + R"(","size":5,"members":[[")" +
		                HashOf("abc") + R"(",0,3],[")" + HashOf("de") + R"(",3,2]]}]})";
	}
};

/// A list of small files, each with its own bytes
std::string SmallFilesList(FakeSite& site, int count)
{
	std::string files;
	for (int number = 0; number < count; ++number)
	{
		const auto text = "file " + std::to_string(number);
		site.files[HashOf(text)] = Bytes(text);
		files += (number == 0 ? "" : ",") + std::string(R"("Data/f)") + std::to_string(number) + R"(.txt":{"size":)" +
		         std::to_string(text.size()) + R"(,"sha256":")" + HashOf(text) + R"("})";
	}
	return R"({"format":1,"hashed_addresses":true,"files":{)" + files + "}}";
}

} // namespace

TEST(GameFilesDownload, APackBringsItsSmallFilesInOneRequest)
{
	PackFixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.at("Data/a.txt"), Bytes("abc"));
	EXPECT_EQ(f.store.placed.at("Data/b.txt"), Bytes("de"));
	EXPECT_EQ(f.store.placed.at("Data/c.txt"), Bytes("wxyz"));
	const auto requests = f.site.FileRequests();
	EXPECT_EQ(requests.size(), 2U);
	EXPECT_EQ(std::ranges::count(requests, HashOf(PackFixture::k_PackBytes)), 1);
	EXPECT_EQ(std::ranges::count(requests, HashOf("abc")), 0);
	EXPECT_EQ(std::ranges::count(requests, HashOf("de")), 0);
	EXPECT_TRUE(f.store.parts.empty());
	const auto progress = download->GetProgress();
	EXPECT_EQ(progress.filesDone, 3U);
	EXPECT_EQ(progress.bytesDone, 9U);
	EXPECT_EQ(progress.bytesTotal, 9U);
}

TEST(GameFilesDownload, APackWithBadBytesSendsItsFilesAlone)
{
	PackFixture f;
	f.site.files[HashOf(PackFixture::k_PackBytes)][4] = 'X';
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.at("Data/a.txt"), Bytes("abc"));
	EXPECT_EQ(f.store.placed.at("Data/b.txt"), Bytes("de"));
	const auto requests = f.site.FileRequests();
	EXPECT_EQ(std::ranges::count(requests, HashOf(PackFixture::k_PackBytes)), 1);
	EXPECT_EQ(std::ranges::count(requests, HashOf("abc")), 1);
	EXPECT_EQ(std::ranges::count(requests, HashOf("de")), 1);
	EXPECT_EQ(download->GetProgress().bytesDone, 9U);
}

TEST(GameFilesDownload, APackThatTheSiteDoesNotHaveSendsItsFilesAlone)
{
	PackFixture f;
	f.site.files.erase(HashOf(PackFixture::k_PackBytes));
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(std::ranges::count(f.site.FileRequests(), HashOf(PackFixture::k_PackBytes)), GameFilesDownload::k_RequestTries);
	EXPECT_EQ(f.store.placed.at("Data/b.txt"), Bytes("de"));
}

TEST(GameFilesDownload, APackWithFewWantedBytesDoesNotCome)
{
	PackFixture f;
	// The folder holds the larger file of the pack. The other file has less than half of the bytes of the pack.
	f.store.placed["Data/a.txt"] = Bytes("abc");
	f.store.record = R"({"format":1,"files":{"Data/a.txt":")" + HashOf("abc") + R"("}})";
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	const auto requests = f.site.FileRequests();
	EXPECT_EQ(std::ranges::count(requests, HashOf(PackFixture::k_PackBytes)), 0);
	EXPECT_EQ(std::ranges::count(requests, HashOf("de")), 1);
	EXPECT_EQ(requests.size(), 2U);
}

TEST(GameFilesDownload, SmallFilesComeAtTheSameTimeUpToTheLimit)
{
	Fixture f;
	constexpr int k_Files = 20;
	f.site.listText = SmallFilesList(f.site, k_Files);
	auto download = f.Make();
	download->Start();
	f.site.Run(1); // the list
	EXPECT_EQ(f.site.pending.size(), GameFilesDownload::k_SmallDownloads);
	// Each answer lets the next file start
	f.site.Run(1);
	EXPECT_EQ(f.site.pending.size(), GameFilesDownload::k_SmallDownloads);
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.size(), static_cast<size_t>(k_Files));
	EXPECT_EQ(f.site.FileRequests().size(), static_cast<size_t>(k_Files));
}

TEST(GameFilesDownload, LargeFilesComeAtTheSameTimeUpToTheLimit)
{
	Fixture f;
	constexpr int k_Files = 6;
	std::string files;
	for (int number = 0; number < k_Files; ++number)
	{
		const std::string text(static_cast<size_t>(GameFilesDownload::k_SmallFileBytes), static_cast<char>('a' + number));
		f.site.files[HashOf(text)] = Bytes(text);
		files += (number == 0 ? "" : ",") + std::string(R"("Data/big)") + std::to_string(number) + R"(.bin":{"size":)" +
		         std::to_string(text.size()) + R"(,"sha256":")" + HashOf(text) + R"("})";
	}
	f.site.listText = R"({"format":1,"hashed_addresses":true,"files":{)" + files + "}}";
	auto download = f.Make();
	download->Start();
	f.site.Run(1); // the list
	EXPECT_EQ(f.site.pending.size(), GameFilesDownload::k_OtherDownloads);
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(f.store.placed.size(), static_cast<size_t>(k_Files));
}

TEST(GameFilesDownload, AFailureCancelsTheOtherRequests)
{
	Fixture f;
	f.site.listText = SmallFilesList(f.site, 5);
	f.store.failWrite = true;
	auto download = f.Make();
	download->Start();
	f.site.Run(2); // the list, and the first file
	EXPECT_EQ(download->GetFailure(), GameFilesDownload::Failure::Store);
	EXPECT_EQ(f.site.cancelled.size(), 4U);
	f.site.Run();
	EXPECT_TRUE(f.store.placed.empty());
}

TEST(GameFilesStore, KeepsPartsAndPlacesFiles)
{
	const auto root = std::filesystem::temp_directory_path() / "openblack_game_files_store_test";
	std::filesystem::remove_all(root);
	{
		online::GameFilesStore store(root);
		const auto sha = HashOf("hello world");
		EXPECT_FALSE(store.PartSize(sha));
		ASSERT_TRUE(store.WritePart(sha, 0, Bytes("hello ")));
		EXPECT_EQ(store.PartSize(sha), 6U);
		// An offset after the end is refused, and an offset inside drops the bytes after it
		EXPECT_FALSE(store.WritePart(sha, 7, Bytes("x")));
		ASSERT_TRUE(store.WritePart(sha, 6, Bytes("worldXX")));
		ASSERT_TRUE(store.WritePart(sha, 6, Bytes("world")));
		EXPECT_EQ(store.PartSha256(sha), sha);
		ASSERT_TRUE(store.Place(sha, "Data/Landscape/a.txt"));
		EXPECT_EQ(store.FileSize("Data/Landscape/a.txt"), 11U);
		store.DropPart(sha);
		EXPECT_FALSE(store.PartSize(sha));
		// A path or a name that leaves the folder does nothing
		EXPECT_FALSE(store.Place(sha, "../outside.txt"));
		EXPECT_FALSE(store.WritePart("../outside", 0, Bytes("x")));
		EXPECT_FALSE(store.FileSize("../a"));

		EXPECT_TRUE(store.LoadRecord().empty());
		ASSERT_TRUE(store.SaveRecord("{\"a\":1}"));
		EXPECT_EQ(store.LoadRecord(), "{\"a\":1}");
	}
	EXPECT_FALSE(std::filesystem::exists(root.parent_path() / "outside.txt"));
	std::filesystem::remove_all(root);
}

TEST(GameFilesDownload, AFolderWithAllTheFilesGetsTheMarkOfTheList)
{
	Fixture f;
	auto download = f.Make();
	download->Start();
	f.site.Run();
	ASSERT_EQ(download->GetState(), GameFilesDownload::State::Ready);
	const auto complete = lobby_api::ParseGameFilesComplete(f.store.record);
	ASSERT_TRUE(complete);
	EXPECT_EQ(complete->listSha256, HashOf(f.site.listText));
	EXPECT_EQ(complete->sizes.size(), 4U);
	EXPECT_EQ(complete->sizes.at("Audio/bank.bin"), 10U);

	// A second start with the same list changes no file and keeps the mark
	auto again = f.Make();
	again->Start();
	f.site.Run();
	ASSERT_EQ(again->GetState(), GameFilesDownload::State::Ready);
	EXPECT_EQ(lobby_api::ParseGameFilesComplete(f.store.record), complete);
}

TEST(GameFilesDownload, ADownloadThatChangesTheFolderRemovesTheMarkFirst)
{
	Fixture f;
	{
		auto first = f.Make();
		first->Start();
		f.site.Run();
		ASSERT_TRUE(lobby_api::ParseGameFilesComplete(f.store.record));
	}
	// The bank changes, and the site does not answer for the new bank
	const std::string bank = "ABCDEFGHIJ";
	f.site.listText.replace(f.site.listText.find(HashOf("0123456789")), 64, HashOf(bank));
	auto second = f.Make();
	second->Start();
	f.site.Run(1); // the list
	ASSERT_EQ(second->GetState(), GameFilesDownload::State::Downloading);
	EXPECT_FALSE(lobby_api::ParseGameFilesComplete(f.store.record));
	EXPECT_EQ(lobby_api::ParseGameFilesRecord(f.store.record)->size(), 4U);
	for (int i = 0; i < GameFilesDownload::k_RequestTries; ++i)
	{
		ASSERT_EQ(f.site.pending.size(), 1U);
		auto next = std::move(f.site.pending.front());
		f.site.pending.pop_front();
		next.callback({.error = online::HttpError::Network});
	}
	ASSERT_EQ(second->GetFailure(), GameFilesDownload::Failure::Network);
	EXPECT_FALSE(lobby_api::ParseGameFilesComplete(f.store.record));
}

TEST(GameFilesDownload, AStoreThatCannotRemoveTheMarkChangesNoFile)
{
	Fixture f;
	{
		auto first = f.Make();
		first->Start();
		f.site.Run();
	}
	const auto placed = f.store.placed;
	f.site.listText.replace(f.site.listText.find(HashOf("abc")), 64, HashOf("xyz"));
	f.site.files[HashOf("xyz")] = Bytes("xyz");
	f.store.failSave = true;
	auto second = f.Make();
	second->Start();
	f.site.Run();
	EXPECT_EQ(second->GetFailure(), GameFilesDownload::Failure::Store);
	EXPECT_EQ(f.store.placed, placed);
}
