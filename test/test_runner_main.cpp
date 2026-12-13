/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The main of openblack_tests, the program that holds the tests of the game's library. ctest runs it once for each
// test source with --openblack-test-source=<source, relative to the test folder>, and it runs only the tests written
// in that source. Without the option it runs every test, as a test program with Google Test's own main would.

#include <csignal>
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <spdlog/spdlog.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Locator.h"

namespace
{

constexpr std::string_view k_SourceOption = "--openblack-test-source=";

std::string Normalise(std::string_view path)
{
	std::string normalised(path);
	std::ranges::replace(normalised, '\\', '/');
	std::ranges::transform(normalised, normalised.begin(),
	                       [](char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); });
	return normalised;
}

/// A filter of the full names of the tests written in the source, e.g. "Suite.Test:Other.Test"
std::string FilterForSource(const std::string& source)
{
	const auto suffix = "/test/" + Normalise(source);
	std::string filter;
	const auto* unit = testing::UnitTest::GetInstance();
	for (int s = 0; s < unit->total_test_suite_count(); ++s)
	{
		const auto* suite = unit->GetTestSuite(s);
		for (int t = 0; t < suite->total_test_count(); ++t)
		{
			const auto* info = suite->GetTestInfo(t);
			const auto file = Normalise(info->file() != nullptr ? info->file() : "");
			if (file.ends_with(suffix))
			{
				filter += (filter.empty() ? "" : ":") + std::string(info->test_suite_name()) + "." + info->name();
			}
		}
	}
	return filter;
}

/// Gives each test suite the state of a new program.
/// A suite can leave a service, a logger or a folder behind. The suites after it must not see it, in any order.
class FreshStateListener final: public testing::EmptyTestEventListener
{
public:
	void OnTestProgramStart(const testing::UnitTest& /*unit*/) override { _folder = std::filesystem::current_path(); }

	void OnTestSuiteEnd(const testing::TestSuite& /*suite*/) override
	{
		using openblack::Locator;
#include "locator_resets.inc"
		spdlog::drop_all();
		std::error_code error;
		std::filesystem::current_path(_folder, error);
	}

private:
	std::filesystem::path _folder;
};

/// The folder of this program. A program started by hand may have any working directory.
std::filesystem::path ProgramFolder(const char* argv0)
{
#ifdef _WIN32
	std::wstring buffer(32768, L'\0');
	const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
	if (length > 0 && length < buffer.size())
	{
		buffer.resize(length);
		return std::filesystem::path(buffer).parent_path();
	}
#endif
	return std::filesystem::path(argv0).parent_path();
}

/// Sets the folders that depend on the checkout (the pinned data files and the source tree) for a program that
/// ctest did not start. ctest sets them itself, and a variable that is already set stays. The values are in a file
/// that the build writes next to the program, so no object that a compiler cache shares between checkouts holds them.
void ReadCheckoutFolders(const std::filesystem::path& folder)
{
	std::ifstream stream(folder / "openblack_test_paths.txt");
	std::string line;
	while (std::getline(stream, line))
	{
		while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
		{
			line.pop_back();
		}
		const auto split = line.find('=');
		if (split == std::string::npos || split == 0)
		{
			continue;
		}
		const std::string name = line.substr(0, split);
		// NOLINTNEXTLINE(concurrency-mt-unsafe): read only, and no other thread changes the environment
		const char* const old = std::getenv(name.c_str());
		if (old != nullptr && *old != '\0')
		{
			continue;
		}
#ifdef _WIN32
		_putenv_s(name.c_str(), line.c_str() + split + 1);
#else
		setenv(name.c_str(), line.c_str() + split + 1, 1);
#endif
	}
}

} // namespace

int main(int argc, char** argv)
{
#if defined(SIGPIPE)
	// The tests start the game server in this program. As in openblack-server, a write to a socket that the other side
	// closed must give an error that the server handles, not a signal that stops the tests.
	std::signal(SIGPIPE, SIG_IGN);
#endif
	ReadCheckoutFolders(ProgramFolder(argv[0]));
	testing::InitGoogleTest(&argc, argv);
	testing::UnitTest::GetInstance()->listeners().Append(new FreshStateListener);
	std::string source;
	for (int i = 1; i < argc; ++i)
	{
		const std::string_view argument(argv[i]);
		if (argument.starts_with(k_SourceOption))
		{
			source = argument.substr(k_SourceOption.size());
		}
	}
	if (!source.empty())
	{
		const auto filter = FilterForSource(source);
		if (filter.empty())
		{
			std::fprintf(stderr, "openblack_tests: no tests are written in %s\n", source.c_str());
			return 1;
		}
		if (GTEST_FLAG_GET(filter) != "*")
		{
			std::fprintf(stderr, "openblack_tests: --gtest_filter is ignored with --openblack-test-source\n");
		}
		GTEST_FLAG_SET(filter, filter);
	}
	return RUN_ALL_TESTS();
}
