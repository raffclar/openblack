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
//   landgen_hash [first seed] [count of seeds] [fewest players] [most players] [small]
//
// The first values are seeds 1 to 20 for 2 to 4 players on the full map of 513 corners. These settings are the
// settings of the game for the first choices of the editor, with the seed and the count of players. The word "small"
// makes the small lands of SmallHashSettings, which the test LandgenHash pins.
//
// LandHashes.txt holds the lines of the first values. The MSVC desktop build, the GCC 13 server build and the
// Emscripten web build all print these lines.

#include <cinttypes>
#include <cstdio>
#include <cstdlib>

#include <chrono>
#include <string_view>

#include <landgen/LandHash.h>

namespace
{
uint64_t Argument(int argc, char** argv, int index, uint64_t first)
{
	return index < argc ? std::strtoull(argv[index], nullptr, 10) : first;
}
} // namespace

int main(int argc, char** argv)
{
	using namespace openblack::landgen;
	const uint64_t firstSeed = Argument(argc, argv, 1, 1);
	const uint64_t seeds = Argument(argc, argv, 2, 20);
	const auto fewest = static_cast<uint32_t>(Argument(argc, argv, 3, 2));
	const auto most = static_cast<uint32_t>(Argument(argc, argv, 4, 4));
	const bool small = argc > 5 && std::string_view(argv[5]) == "small";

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
			const auto hashes = HashesOf(Generate(settings));
			seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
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
	std::printf("total %016" PRIX64 "\n", total);
	return EXIT_SUCCESS;
}
