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
#include <string_view>
#include <vector>

#include "Creature/CreatureDesires.h"

/// In Creature Isle, the rules of a young creature (a tyke) that follows its master. Each game turn, the area that holds
/// the tyke goes to its master. The tyke then walks back into that area as any creature does.
namespace openblack::creature_tyke
{

/// The values of the body that the rules read
struct Body
{
	float life {1.0f};
	float energy {1.0f};
	float exhaustion {0.0f};
};

/// The tyke has a problem of the body when its life or its energy is below 0.4, or its exhaustion is above 0.6. The
/// game compares the life and the energy with a double value.
constexpr double k_ProblemLowest = 0.4;
constexpr float k_ProblemExhaustion = 0.6f;
[[nodiscard]] bool HasBodyProblem(const Body& body);

/// The desire that a problem of the body makes dominant, in this order:
/// - life below 0.2: restore health
/// - else energy below 0.2: hunger
/// - else exhaustion above 1 less 0.2: tiredness
/// A smaller problem makes no desire dominant.
constexpr float k_DesireLowest = 0.2f;
[[nodiscard]] std::optional<creature_desires::Desire> BodyDesire(const Body& body);
/// The desire stays dominant for 5 seconds. The game gives it again each turn while the problem stays.
constexpr float k_BodyDesireSeconds = 5.0f;
/// The game puts the energy back between 0 and 1 when it makes a desire of the tyke dominant
[[nodiscard]] float KeptEnergy(float energy);

/// What decides whether the tyke follows its master in this turn
struct Follow
{
	/// A script lets the tyke follow its master
	bool follow {true};
	/// The tyke copies an action of the player
	bool mimicking {false};
	/// The tyke does a joint action with a partner
	bool partner {false};
	/// An order or a walk back forced the plan of the tyke
	bool planForced {false};
	/// The distance in metres from the master to the home of the tyke, and the largest distance from its home that a
	/// script gives the tyke
	float masterFromHome {0.0f};
	float largestFromHome {0.0f};
};
/// The tyke follows when a script lets it, it does not copy the player, it has no partner and no forced plan, and the
/// master is nearer than the largest distance to the home of the tyke. The tyke must also have no problem of the body.
[[nodiscard]] bool Follows(const Follow& follow);

/// The radius of the area round the master: 50 metres, and 1 metre more for each age step, to 200 metres at most
constexpr float k_LeastRadius = 50.0f;
constexpr uint32_t k_OldestAge = 150;
[[nodiscard]] float AreaRadius(uint32_t age);

/// What decides whether the tyke walks home in this turn
struct Home
{
	/// The tyke walks back or walks home now
	bool walking {false};
	/// A teleport stone controls the tyke
	bool teleporting {false};
	/// The distance in metres from the tyke to its home, and the largest distance from its home that a script gives
	float fromHome {0.0f};
	float largestFromHome {0.0f};
	/// The region of the walk map at the tyke and at its home
	uint8_t region {0};
	uint8_t homeRegion {0};
};
/// The tyke walks home when it does not walk already, no stone controls it, it is further from home than the largest
/// distance, and its home is in its region. A master does not change this rule.
[[nodiscard]] bool WalksHome(const Home& home);
/// The walk home ends at the radius of the area that holds the tyke, or at the height of the tyke when that is more
constexpr float k_HomeArrivalShare = 1.0f;

/// A teleport stone of the player of the master, as the test of the regions sees it
struct Stone
{
	/// The region of the walk map at the stone
	uint8_t region {0};
	/// The distance in three dimensions from the tyke to the stone
	float distance {0.0f};
};
/// What decides whether the tyke goes to a teleport stone in this turn
struct RegionTeleport
{
	/// A teleport stone controls the tyke now
	bool teleporting {false};
	/// The region of the walk map at the tyke and at its master
	uint8_t region {0};
	uint8_t masterRegion {0};
	/// The teleport stones of the player of the master, in the order of that player's list
	std::span<const Stone> stones;
};
/// When the tyke and its master are in different regions and no stone controls the tyke, the tyke goes to the stone in
/// its own region that is nearest to it. The first stone of the list wins a tie. The player of the master must also have
/// a stone in the region of the master. Otherwise the tyke goes to no stone. Gives the index of the stone in the list.
[[nodiscard]] std::optional<size_t> TeleportStone(const RegionTeleport& teleport);

/// When the tyke has a problem of the body, it stops a forced plan that moves it to a point
inline constexpr std::string_view k_StoppedMoveAction = "MoveToPos";
/// The tyke stops the plan when the plan is forced and its action is the move to a point
[[nodiscard]] bool StopsForcedMove(bool bodyProblem, bool planForced, std::string_view action);

/// A tyke with no activated desire goes back to the stage of a tyke, at the start of its turn
[[nodiscard]] bool ReturnsToTykeStage(const creature_desires::Desires& desires);

/// A script that stops the tyke from following sets the tyke free. The master and the tyke cannot want to befriend for
/// 600 seconds, and the tyke loses that desire.
constexpr float k_FreedBefriendSeconds = 600.0f;

/// The tykes of a creature after a swap of minds, in the order of their links. Each tyke of the old creature goes to the
/// front of the list, one after the other. Thus the moved tykes come first in the opposite order, then the tykes that the
/// creature had.
template <typename Tyke>
[[nodiscard]] std::vector<Tyke> TykesAfterSwap(std::span<const Tyke> moved, std::span<const Tyke> kept)
{
	std::vector<Tyke> tykes(moved.rbegin(), moved.rend());
	tykes.insert(tykes.end(), kept.begin(), kept.end());
	return tykes;
}

} // namespace openblack::creature_tyke
