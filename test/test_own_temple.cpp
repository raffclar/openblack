/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureHome.h"
#include "ECS/OwnTemple.h"
#include "ECS/Registry.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{
/// A registry with the players one and two, and temples that become the own temple of their player as a new temple does
class OwnTempleTest: public ::testing::Test
{
protected:
	OwnTempleTest()
	{
		for (const auto name : {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO})
		{
			_registry.Assign<Player>(_registry.Create(), Player {.name = name});
		}
	}

	entt::entity MakeTemple(PlayerNames owner, glm::vec3 position = glm::vec3(0.0f))
	{
		const auto temple = _registry.Create();
		_registry.Assign<Transform>(temple, position, glm::mat3(1.0f), glm::vec3(1.0f));
		_registry.Assign<Temple>(temple, Temple {.owner = owner});
		own_temple::Link(_registry, temple, owner);
		return temple;
	}

	Registry _registry;
};
} // namespace

TEST_F(OwnTempleTest, APlayerWithNoTempleHasNoOwnTemple)
{
	EXPECT_TRUE(own_temple::Of(_registry, PlayerNames::PLAYER_ONE) == entt::null);
}

TEST_F(OwnTempleTest, TheTempleThatThePlayerGotLastIsTheOwnTemple)
{
	const auto older = MakeTemple(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(own_temple::Of(_registry, PlayerNames::PLAYER_ONE), older);
	const auto newer = MakeTemple(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(own_temple::Of(_registry, PlayerNames::PLAYER_ONE), newer);
	// The temple of another player does not change the link
	MakeTemple(PlayerNames::PLAYER_TWO);
	EXPECT_EQ(own_temple::Of(_registry, PlayerNames::PLAYER_ONE), newer);
}

TEST_F(OwnTempleTest, WhenTheOwnTempleGoesThePlayerHasNoneAlsoWithAnOlderTemple)
{
	const auto older = MakeTemple(PlayerNames::PLAYER_ONE);
	const auto newer = MakeTemple(PlayerNames::PLAYER_ONE);
	_registry.Destroy(newer);
	ASSERT_TRUE(_registry.Valid(older));
	EXPECT_TRUE(own_temple::Of(_registry, PlayerNames::PLAYER_ONE) == entt::null);
	// A new temple becomes the own temple again
	const auto next = MakeTemple(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(own_temple::Of(_registry, PlayerNames::PLAYER_ONE), next);
}

TEST_F(OwnTempleTest, ATempleOfAnotherPlayerIsNotTheOwnTemple)
{
	const auto temple = MakeTemple(PlayerNames::PLAYER_ONE);
	_registry.Get<Temple>(temple).owner = PlayerNames::PLAYER_TWO;
	EXPECT_TRUE(own_temple::Of(_registry, PlayerNames::PLAYER_ONE) == entt::null);
	EXPECT_TRUE(own_temple::Of(_registry, PlayerNames::PLAYER_TWO) == entt::null);
}

TEST_F(OwnTempleTest, TheOwnTemplesOfThePlayersAreInTheOrderOfTheirNumbers)
{
	const auto two = MakeTemple(PlayerNames::PLAYER_TWO);
	MakeTemple(PlayerNames::PLAYER_ONE);
	const auto one = MakeTemple(PlayerNames::PLAYER_ONE);
	const auto own = own_temple::OfPlayers(_registry, 3);
	ASSERT_EQ(own.size(), 3u);
	EXPECT_EQ(own[static_cast<size_t>(PlayerNames::PLAYER_ONE)], one);
	EXPECT_EQ(own[static_cast<size_t>(PlayerNames::PLAYER_TWO)], two);
	EXPECT_TRUE(own[static_cast<size_t>(PlayerNames::PLAYER_THREE)] == entt::null);
	// A shorter list leaves out the later players
	EXPECT_EQ(own_temple::OfPlayers(_registry, 1).size(), 1u);
}

TEST_F(OwnTempleTest, TheCreatureHomeIsAtTheOwnTemple)
{
	MakeTemple(PlayerNames::PLAYER_ONE, {100.0f, 0.0f, 100.0f});
	const auto newer = MakeTemple(PlayerNames::PLAYER_ONE, {900.0f, 0.0f, 900.0f});
	const auto home = creature_home::CitadelCreatureHomeOf(_registry, PlayerNames::PLAYER_ONE);
	ASSERT_TRUE(home.has_value());
	const auto& at = _registry.Get<const Transform>(newer).position;
	EXPECT_NEAR(map_coords::ToMetres(home->x), at.x, 50.0f);
	EXPECT_NEAR(map_coords::ToMetres(home->z), at.z, 50.0f);
	// When the own temple goes, the player has no home by a temple, also with the older temple
	_registry.Destroy(newer);
	EXPECT_FALSE(creature_home::CitadelCreatureHomeOf(_registry, PlayerNames::PLAYER_ONE).has_value());
}
