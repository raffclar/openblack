/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// Prints the hashes of the parts of generated lands, one line for each seed and count of players. Run it on each
// platform and compare the lines: the same lines show that each platform makes the same land.
//
//   landgen_hash [first seed] [count of seeds] [fewest players] [most players] [small] [times]
//
// The first values are seeds 1 to 20 for 2 to 4 players on the full map of 513 corners. These settings are the
// settings of the game for the first choices of the editor, with the seed and the count of players. The word "small"
// makes the small lands of SmallHashSettings, which the test LandgenHash pins. The word "times" writes the time of
// each land and the sum of the time of each stage of the generator to the error stream.
//
// LandHashes.txt holds the lines of the first values. The MSVC desktop build, the GCC 13 server build and the
// Emscripten web build all print these lines.

#include <cinttypes>
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <landgen/LandHash.h>

namespace
{
uint64_t Argument(int argc, char** argv, int index, uint64_t first)
{
	return index < argc ? std::strtoull(argv[index], nullptr, 10) : first;
}

/// True when one of the words after the four numbers is the word
bool HasWord(std::span<char*> arguments, std::string_view word)
{
	constexpr size_t k_Words = 5;
	return arguments.size() > k_Words &&
	       std::ranges::any_of(arguments.subspan(k_Words), [word](const char* argument) { return word == argument; });
}
} // namespace

int main(int argc, char** argv)
{
	using namespace openblack::landgen;
	const uint64_t firstSeed = Argument(argc, argv, 1, 1);
	const uint64_t seeds = Argument(argc, argv, 2, 20);
	const auto fewest = static_cast<uint32_t>(Argument(argc, argv, 3, 2));
	const auto most = static_cast<uint32_t>(Argument(argc, argv, 4, 4));
	const std::span arguments(argv, static_cast<size_t>(argc));
	const bool small = HasWord(arguments, "small");
	const bool times = HasWord(arguments, "times");
	std::vector<std::pair<std::string_view, double>> stages;

	std::printf("seed players all heights cells water features cursed towns paths\n");
	uint64_t total = 0xCBF29CE484222325ull;
	double seconds = 0.0;
	for (uint64_t seed = firstSeed; seed < firstSeed + seeds; ++seed)
	{
		for (uint32_t players = fewest; players <= most; ++players)
		{
			Settings settings = small ? SmallHashSettings(seed, players) : Settings {};
			settings.seed = seed;
			settings.players.count = players;
			const auto start = std::chrono::steady_clock::now();
			const auto land = Generate(settings);
			const double landSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
			seconds += landSeconds;
			const auto hashes = HashesOf(land);
			if (times)
			{
				std::fprintf(stderr, "seed %" PRIu64 " players %" PRIu32 ": %.2f s\n", seed, players, landSeconds);
				for (const auto& time : land.times)
				{
					auto found = std::ranges::find(stages, time.stage, &std::pair<std::string_view, double>::first);
					if (found == stages.end())
					{
						stages.emplace_back(time.stage, 0.0);
						found = std::prev(stages.end());
					}
					found->second += time.milliseconds;
				}
			}
			std::printf("%" PRIu64 " %" PRIu32 " %016" PRIX64 " %016" PRIX64 " %016" PRIX64 " %016" PRIX64 " %016" PRIX64
			            " %016" PRIX64 " %016" PRIX64 " %016" PRIX64 "\n",
			            seed, players, hashes.All(), hashes.heights, hashes.cells, hashes.water, hashes.features, hashes.cursed,
			            hashes.towns, hashes.paths);
			std::fflush(stdout);
			total = (total ^ hashes.All()) * 0x100000001B3ull;
		}
	}
	// The time goes to the error stream, so that the lines of two runs compare as they are
	std::fprintf(stderr, "%.1f s\n", seconds);
	for (const auto& [stage, milliseconds] : stages)
	{
		std::fprintf(stderr, "%8.0f ms %.*s\n", milliseconds, static_cast<int>(stage.size()), stage.data());
	}
	std::printf("total %016" PRIX64 "\n", total);
	return EXIT_SUCCESS;
}
