/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>

#include <entt/entity/entity.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/Animal.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Registry.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"

using namespace openblack;
using namespace openblack::ecs::components;
using ecs::world_objects::PhysicsInfoOf;

namespace
{
class PhysicsInfo: public ::testing::Test
{
protected:
	[[nodiscard]] SoundCollisionType SoundOf(entt::entity object) const
	{
		const auto* row = PhysicsInfoOf(*_info, _registry, object);
		return row != nullptr ? row->collideSound : SoundCollisionType::Default;
	}

	ecs::Registry _registry;
	std::unique_ptr<InfoConstants> _info {std::make_unique<InfoConstants>()};
};
} // namespace

TEST_F(PhysicsInfo, AnAnimalHasTheRowOfItsKind)
{
	_info->animal.at(static_cast<size_t>(AnimalInfo::Sheep)).collideSound = SoundCollisionType::Flesh;
	const auto sheep = _registry.Create();
	_registry.Assign<Animal>(sheep).type = AnimalInfo::Sheep;
	EXPECT_EQ(SoundOf(sheep), SoundCollisionType::Flesh);
}

TEST_F(PhysicsInfo, TheShieldHasTheRowOfThePhysicalShield)
{
	_info->mapShield.at(static_cast<size_t>(MapShieldInfo::Magic)).collideSound = SoundCollisionType::Ground;
	_info->mapShield.at(static_cast<size_t>(MapShieldInfo::Physical)).collideSound = SoundCollisionType::PhysicalShield;
	const auto shield = _registry.Create();
	_registry.Assign<MagicShield>(shield).kind = MagicShield::Kind::Physical;
	EXPECT_EQ(SoundOf(shield), SoundCollisionType::PhysicalShield);
}

TEST_F(PhysicsInfo, ASeedAndAVortexHaveTheirOwnRows)
{
	_info->mobileObject.at(static_cast<size_t>(MobileObjectInfo::OneOffSpellSeed)).collideSound =
	    SoundCollisionType::SpellBubble;
	_info->mobileStatic.at(static_cast<size_t>(MobileStaticInfo::Vortex)).collideSound = SoundCollisionType::Muck;
	const auto seed = _registry.Create();
	_registry.Assign<OneOffSpellSeed>(seed);
	const auto vortex = _registry.Create();
	_registry.Assign<Vortex>(vortex);
	EXPECT_EQ(SoundOf(seed), SoundCollisionType::SpellBubble);
	EXPECT_EQ(SoundOf(vortex), SoundCollisionType::Muck);
}

TEST_F(PhysicsInfo, AnAltarHasTheRowOfItsSitesTribe)
{
	_info->worshipSite.at(static_cast<size_t>(Tribe::NORSE)).collideSound = SoundCollisionType::Ground;
	const auto site = _registry.Create();
	_registry.Assign<WorshipSite>(site).tribe = Tribe::NORSE;
	const auto altar = _registry.Create();
	_registry.Assign<WorshipAltar>(altar).site = site;
	EXPECT_EQ(SoundOf(altar), SoundCollisionType::Ground);
	// The altar of a site that is gone has no row
	_registry.Destroy(site);
	EXPECT_EQ(PhysicsInfoOf(*_info, _registry, altar), nullptr);
}

TEST_F(PhysicsInfo, AnyOtherThingHasNoRowHere)
{
	EXPECT_EQ(PhysicsInfoOf(*_info, _registry, _registry.Create()), nullptr);
}
