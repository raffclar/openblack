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

#include <bit>
#include <memory>
#include <optional>
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include <source_location>
#endif

#include <glm/vec3.hpp>

namespace openblack
{

/// The game's own random numbers, drawn exactly as the game draws them.
///
/// The arithmetic is float, one operation per statement: the game computes at single precision, so each of its
/// operations rounds as a float operation does, and keeping one operation per statement stops the compiler contracting
/// them.
namespace game_random
{
/// Both seeds start here when the game starts
constexpr uint32_t k_InitialSeed = 0x88F89F;
/// The range of the draw behind every float
constexpr uint32_t k_FloatRandRange = 0xFFFF;
/// About 1/65535, from the game's bits
inline constexpr float k_FloatRandScale = std::bit_cast<float>(0x37800080u);
/// About 1/32767, from the game's bits
inline constexpr float k_CrtRandomScale = std::bit_cast<float>(0x38000100u);

/// The game's generator: the seed becomes rotr(seed * 9377 + 0x24DF, 13), and the draw is it modulo n (unsigned). n must
/// not be 0
[[nodiscard]] constexpr uint32_t LHRand(uint32_t n, uint32_t& seed) noexcept
{
	seed = std::rotr(seed * 9377u + 0x24DFu, 13);
	return seed % n;
}

/// A double rounded to 24 bits of mantissa, to the nearest and to even at a tie, as the FPU at 24-bit precision rounds.
/// The exponent stays as wide as the double's.
[[nodiscard]] double RoundTo24Bits(double value) noexcept;

/// The float of a draw u up to x, as the game's FPU computes it: (u * x) * k. The FPU keeps a wider exponent than a float,
/// so a product above the float range does not become infinite before the multiply by k
[[nodiscard]] float FloatOf(uint32_t u, float x) noexcept;

/// A float draw up to x: 0 for +-0 or NaN without a draw, else (u * x) * k with u = LHRand(0xFFFF), so it has the sign of
/// x and |r| <= 65534/65535 |x|
[[nodiscard]] float FloatRand(float x, uint32_t& seed) noexcept;

/// The C runtime's rand() on its seed: seed * 0x343FD + 0x269EC3, bits 16..30
[[nodiscard]] constexpr int32_t CrtRand(uint32_t& seed) noexcept
{
	seed = seed * 0x343FDu + 0x269EC3u;
	return static_cast<int32_t>((seed >> 16u) & 0x7FFFu);
}

/// A copy of the synced seed. It draws by the same rules as the game, but the seed of the game does not change. Thus
/// it tells the values that the game will draw next.
class SeedCopy
{
public:
	explicit constexpr SeedCopy(uint32_t seed) noexcept
	    : _seed(seed)
	{
	}

	/// LHRand(n), and 0 for 0 without a draw, as GameRand
	[[nodiscard]] constexpr uint32_t Rand(uint32_t n) noexcept { return n == 0 ? 0 : LHRand(n, _seed); }
	/// FloatRand(x), as GameFloatRand
	[[nodiscard]] float FloatRand(float x) noexcept { return game_random::FloatRand(x, _seed); }
	[[nodiscard]] constexpr uint32_t Seed() const noexcept { return _seed; }

private:
	uint32_t _seed;
};
} // namespace game_random

#if defined(OPENBLACK_DEVELOPER_TOOLS)
/// The place in the source of a call that draws on the synced seed, for the draw trace of the developer tools
using DrawSite = std::source_location;

namespace draw_trace
{
class DrawTrace;
class RecentDraws;
} // namespace draw_trace
#else
/// A build without the developer tools keeps no place of a draw: the type is empty and costs nothing
struct DrawSite
{
	[[nodiscard]] static constexpr DrawSite current() noexcept { return {}; }
};
#endif

/// The seed every machine of a game shares, and this machine's own
struct GameRandomSeeds
{
	uint32_t synced {game_random::k_InitialSeed};
	uint32_t local {game_random::k_InitialSeed};

	bool operator==(const GameRandomSeeds&) const = default;
};

/// Which of the seeds particle effects draw from: the synced or the local one during each effect's step, and none outside
/// them, where every draw gives 0
enum class ParticleRandomStream : uint8_t
{
	None,
	Local,
	Synced,
};

class GameRandomInterface
{
public:
	virtual ~GameRandomInterface() = default;

	/// 0 for 0 without a draw, else LHRand(n) on the synced seed. The site is the place of the call, for the draw trace
	uint32_t GameRand(uint32_t n, DrawSite site = DrawSite::current()) { return SyncedRand(n, site); }
	/// FloatRand(x) on the synced seed. The site is the place of the call, for the draw trace
	float GameFloatRand(float x, DrawSite site = DrawSite::current()) { return SyncedFloatRand(x, site); }
	/// 0 for 0 without a draw, else LHRand(n) on the local seed (a negative n divides as a large unsigned one)
	virtual uint32_t LocalRand(int32_t n) = 0;
	/// FloatRand(x) on the local seed
	virtual float LocalFloatRand(float x) = 0;
	/// The game thread's C runtime rand(), whose seed starts at 1
	virtual int32_t CrtRand() = 0;
	/// The C runtime's srand()
	virtual void CrtSrand(uint32_t seed) = 0;

	/// The seed of the C library's generator, for a saved world; none for a source that keeps none
	[[nodiscard]] virtual std::optional<uint32_t> GetCrtSeed() const { return std::nullopt; }

	/// How many numbers were drawn on the synced seed since the game started, for tools that compare two runs; 0 for a
	/// source that does not count them
	[[nodiscard]] virtual uint64_t GetSyncedDraws() const { return 0; }
	/// Puts back the count of the synced draws, as a loaded world had it
	virtual void SetSyncedDraws([[maybe_unused]] uint64_t draws) {}

	[[nodiscard]] virtual GameRandomSeeds GetSeeds() const = 0;
	/// Both are k_InitialSeed when the game starts and 0 from every map loaded, and saved games keep and restore them
	virtual void SetSeeds(GameRandomSeeds seeds) = 0;

	/// Puts the state back as it is when the program starts: both seeds k_InitialSeed, no particle stream, the C runtime
	/// seed 1 and no synced draw counted. A network game that starts in a running program starts from this state, as the
	/// game server does. A source that keeps no state does nothing.
	virtual void Restart() {}

	/// The synced seed that each map starts with. The game starts each map with 0. Only a tool run can give it another
	/// value, so that a land can have a different life in each run.
	[[nodiscard]] virtual uint32_t GetMapStartSeed() const { return 0; }

	[[nodiscard]] virtual ParticleRandomStream GetParticleStream() const = 0;
	virtual void SetParticleStream(ParticleRandomStream stream) = 0;

#if defined(OPENBLACK_DEVELOPER_TOOLS)
	/// The developer tools: from now on, each draw on the synced seed goes to this trace. None stops the trace. A source
	/// that counts no draws ignores it.
	virtual void SetDrawTrace([[maybe_unused]] std::shared_ptr<draw_trace::DrawTrace> trace) {}
	/// The trace of the synced draws, or none
	[[nodiscard]] virtual draw_trace::DrawTrace* GetDrawTrace() const { return nullptr; }
	/// The last synced draws that the generator keeps in memory, also with no trace, or none for a source that keeps none
	[[nodiscard]] virtual draw_trace::RecentDraws* GetRecentDraws() { return nullptr; }
	/// The developer tools: the synced seed that each map starts with from now on. A restart keeps it. A source that
	/// keeps no state ignores it.
	virtual void SetMapStartSeed([[maybe_unused]] uint32_t seed) {}
#endif

	/// GameFloatRand(b - a) + a, b - a rounded to a float first
	float GameFloatRange(float a, float b, DrawSite site = DrawSite::current());
	/// ((CrtRand() * k) * (b - a)) + a
	float CrtRandom(float a, float b);

	/// 0 outside an effect's step, else (u * k) * x with u = LHRand(0xFFFF) on the stream's seed.
	/// Unlike GameFloatRand it draws even for x == 0
	float ParticleFloatRand(float x, DrawSite site = DrawSite::current());
	/// ParticleFloatRand(b - a) + a, b - a rounded to a float first
	float ParticleFloatRand(float a, float b, DrawSite site = DrawSite::current());
	/// 0 outside an effect's step, else GameRand(n) or LocalRand(n) by the stream
	int32_t ParticleRand(int32_t n, DrawSite site = DrawSite::current());
	/// A point in the unit ball, x, y and z drawn in that order as ParticleFloatRand(2) - 1 until
	/// (z^2 + y^2) + x^2 <= 1. Outside an effect's step the game would loop forever, which it never does; here it gives
	/// (-1, -1, -1)
	glm::vec3 ParticleRandR3(DrawSite site = DrawSite::current());

protected:
	/// The draw of GameRand, with the place of its call
	virtual uint32_t SyncedRand(uint32_t n, DrawSite site) = 0;
	/// The draw of GameFloatRand, with the place of its call
	virtual float SyncedFloatRand(float x, DrawSite site) = 0;
};

/// The game's random numbers for one system. It draws on the game's seeds when the locator has them. Else it draws on a
/// copy of the starting seeds of its own, for tests that make the system alone
class GameRandomSource
{
public:
	/// LHRand(n) on the synced seed, and 0 for 0 without a draw
	uint32_t GameRand(uint32_t n, DrawSite site = DrawSite::current());
	/// FloatRand(x) on the synced seed
	float GameFloatRand(float x, DrawSite site = DrawSite::current());
	/// LHRand(n) on the local seed, and 0 for 0 without a draw
	uint32_t LocalRand(int32_t n);
	/// FloatRand(x) on the local seed
	float LocalFloatRand(float x);

	/// GameRand as a function, for the rules that take the draw as a parameter. The draw trace shows the place that
	/// made the function
	[[nodiscard]] auto Game(DrawSite site = DrawSite::current())
	{
		return [this, site](uint32_t n) { return GameRand(n, site); };
	}
	/// GameFloatRand as a function, for the rules that take the draw as a parameter. The draw trace shows the place
	/// that made the function
	[[nodiscard]] auto GameFloat(DrawSite site = DrawSite::current())
	{
		return [this, site](float x) { return GameFloatRand(x, site); };
	}

private:
	GameRandomSeeds _own;
};

/// An effect's step drawing from the synced or local seed, by whether the effect is synced across the network, and then
/// from neither: the draws that give 0 are put back rather than whichever were set before
class ParticleRandomStep
{
public:
	ParticleRandomStep(GameRandomInterface& random, bool synced) noexcept;
	~ParticleRandomStep();
	ParticleRandomStep(const ParticleRandomStep&) = delete;
	ParticleRandomStep& operator=(const ParticleRandomStep&) = delete;
	ParticleRandomStep(ParticleRandomStep&&) = delete;
	ParticleRandomStep& operator=(ParticleRandomStep&&) = delete;

private:
	GameRandomInterface& _random;
};

} // namespace openblack
