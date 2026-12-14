/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Creature/CreatureMorph.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Registry.h"
#include "Physics/LivingRules.h"

using namespace openblack;
using namespace openblack::ecs::components;
using ecs::archetypes::CreatureArchetype;

namespace
{
entt::entity MakeCreature(ecs::Registry& registry)
{
	const auto entity = registry.Create();
	registry.Assign<Creature>(entity,
	                          Creature {.species = CreatureType::Tiger, .alignment = -0.3f, .fatness = 0.8f, .strength = 0.2f});
	// The body still shows a strong, good creature, as it did before the strength faded
	registry.Assign<CreatureMorph>(entity, CreatureMorph {.shownFatness = 0.5f, .strengthLook = 1.0f, .alignmentLook = 0.9f});
	return entity;
}
} // namespace

TEST(CreatureLooks, TheBodyTakesTheLooksOfTheCreature)
{
	ecs::Registry registry;
	const auto creature = MakeCreature(registry);
	CreatureArchetype::TakeLooks(registry, creature);
	const auto& morph = registry.Get<const CreatureMorph>(creature);
	EXPECT_EQ(morph.shownFatness, creature_morph::EaseFatness(0.5f, 0.8f));
	EXPECT_EQ(morph.alignmentLook, -0.3f);
	EXPECT_EQ(morph.strengthLook, creature_morph::StrengthLook(0.2f, CreatureArchetype::SpeciesStrength(CreatureType::Tiger)));
}

TEST(CreatureLooks, EachTimeTheShownFatnessMovesOneStep)
{
	ecs::Registry registry;
	const auto creature = MakeCreature(registry);
	CreatureArchetype::TakeLooks(registry, creature);
	CreatureArchetype::TakeLooks(registry, creature);
	EXPECT_EQ(registry.Get<const CreatureMorph>(creature).shownFatness,
	          creature_morph::EaseFatness(creature_morph::EaseFatness(0.5f, 0.8f), 0.8f));
}

TEST(CreatureLooks, AThingWithNoBodyIsLeftAlone)
{
	ecs::Registry registry;
	const auto thing = registry.Create();
	registry.Assign<Creature>(thing);
	CreatureArchetype::TakeLooks(registry, thing);
	EXPECT_FALSE(registry.AllOf<CreatureMorph>(thing));
}

TEST(CreatureLooks, APaintGivesTheSkinTheEvilToGoodTargetNotTheDrawnAxis)
{
	ecs::Registry registry;
	const auto creature = MakeCreature(registry);
	// The drawn axis is within the morph threshold of the target, so a new alignment does not paint the skin
	auto& morph = registry.Get<CreatureMorph>(creature);
	morph.drawn.evilGood = 0.88f;
	morph.paintedAlignment = 0.88f;
	CreatureArchetype::PaintWithTarget(registry, creature);
	EXPECT_EQ(morph.paintedAlignment, 0.9f);
	EXPECT_EQ(morph.drawn.evilGood, 0.88f);
}

TEST(CreatureLooks, BeforeItTakesLooksAPaintGivesTheSkinTheAlignment)
{
	ecs::Registry registry;
	const auto creature = registry.Create();
	registry.Assign<Creature>(creature, Creature {.species = CreatureType::Tiger, .alignment = -0.3f});
	registry.Assign<CreatureMorph>(creature);
	CreatureArchetype::PaintWithTarget(registry, creature);
	EXPECT_EQ(registry.Get<const CreatureMorph>(creature).paintedAlignment,
	          CreatureArchetype::Targets(registry.Get<const Creature>(creature), registry.Get<const CreatureMorph>(creature))
	              .evilGood);
}

TEST(CreatureLooks, APaintLeavesAThingWithNoBodyAlone)
{
	ecs::Registry registry;
	const auto thing = registry.Create();
	registry.Assign<Creature>(thing);
	CreatureArchetype::PaintWithTarget(registry, thing);
	EXPECT_FALSE(registry.AllOf<CreatureMorph>(thing));
}

TEST(CreatureLooks, AStepOfTheStrengthGivesTheVerticesAllThreeTargets)
{
	ecs::Registry registry;
	const auto creature = MakeCreature(registry);
	auto& morph = registry.Get<CreatureMorph>(creature);
	// Only the weak to strong axis is far enough from its target to move
	morph.drawn = {.evilGood = 0.89f, .thinFat = 0.0f, .weakStrong = 0.5f};
	ASSERT_TRUE(CreatureArchetype::MorphStep(registry, creature));
	const auto targets = CreatureArchetype::Targets(registry.Get<const Creature>(creature), morph);
	EXPECT_EQ(morph.drawn.evilGood, 0.89f);
	EXPECT_EQ(morph.drawn.weakStrong, targets.weakStrong);
	EXPECT_EQ(morph.vertices, targets);
}

TEST(CreatureLooks, NoStepKeepsTheVerticesOfTheLastStep)
{
	ecs::Registry registry;
	const auto creature = MakeCreature(registry);
	auto& morph = registry.Get<CreatureMorph>(creature);
	morph.drawn = CreatureArchetype::Targets(registry.Get<const Creature>(creature), morph);
	morph.vertices = {.evilGood = 0.1f, .thinFat = 0.2f, .weakStrong = 0.3f};
	ASSERT_TRUE(CreatureArchetype::MorphStep(registry, creature));
	EXPECT_EQ(morph.vertices, (creature_morph::Morph {.evilGood = 0.1f, .thinFat = 0.2f, .weakStrong = 0.3f}));
}

TEST(CreatureLooks, TheWeightComesFromTheTargetsNotTheDrawnAxes)
{
	ecs::Registry registry;
	const auto creature = MakeCreature(registry);
	auto& morph = registry.Get<CreatureMorph>(creature);
	morph.drawn = {.evilGood = 0.0f, .thinFat = -0.02f, .weakStrong = 0.98f};
	const auto& body = registry.Get<const Creature>(creature);
	const auto targets = CreatureArchetype::Targets(body, morph);
	EXPECT_EQ(CreatureArchetype::Mass(body, &morph),
	          physics::living::CreatureMass(ShownSize(body), targets.thinFat, targets.weakStrong));
	EXPECT_NE(CreatureArchetype::Mass(body, &morph), physics::living::CreatureMass(ShownSize(body), -0.02f, 0.98f));
	EXPECT_EQ(CreatureArchetype::Mass(body, nullptr), physics::living::CreatureMass(ShownSize(body), 0.0f, 0.0f));
}
