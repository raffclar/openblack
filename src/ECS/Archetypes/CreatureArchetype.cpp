/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureArchetype.h"

#include <tuple>

#include <glm/gtx/euler_angles.hpp>

#include "3D/CreatureBody.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GameRandom.h"
#include "Common/PortableRotations.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreaturePhysiology.h"
#include "Creature/TemplePen.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/LivingListPlace.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureHome.h"
#include "ECS/CreatureNaming.h"
#include "ECS/LivingBirth.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "Enums.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Physics/LivingRules.h"
#include "Resources/ResourcesInterface.h"
#include "Utils.h"

using namespace openblack;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;
using namespace openblack::creature;

namespace
{
// What is known of a species without the game's creature tables
constexpr float k_UnknownStartScale = 0.22f;

const GCreatureInfo* SpeciesInfo(CreatureType species)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& creatures = Locator::infoConstants::value().creature;
	const auto row = creature::InfoRow(species);
	return row < creatures.size() ? &creatures.at(row) : nullptr;
}

/// The strength and the fatness of a new creature after their random spread
struct StartSpread
{
	float strength;
	float fatness;
};

/// The draws of the body of a new creature, in the order of the game. The first number of each living thing comes
/// first. Then the body spreads the strength, then the fatness.
template <typename Rand, typename UpTo>
StartSpread SpreadStartBody(const GCreatureInfo& info, const Rand& rand, const UpTo& upTo)
{
	std::ignore = rand(ecs::living_birth::AgeDrawRange(info.startAge));
	const auto strength = creature_physiology::SpreadStart(info.strength, upTo);
	const auto fatness = creature_physiology::SpreadStart(info.startFatness, upTo);
	return {.strength = strength, .fatness = fatness};
}

} // namespace

float CreatureArchetype::DrawnScale(CreatureType species, float size)
{
	// With no meshes loaded the scale is as for a mesh that is not there
	if (!Locator::resources::has_value())
	{
		return creature_morph::DrawnScale(size, 0.0f);
	}
	const auto meshId = creature::GetIdFromType(species, CreatureBody::Appearance::Base);
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto restHeight =
	    meshes.Contains(meshId) ? creature_morph::RestHeight(meshes.Handle(meshId)->GetBoneMatrices()) : 0.0f;
	return creature_morph::DrawnScale(size, restHeight);
}

float CreatureArchetype::SpeciesStrength(CreatureType species)
{
	const auto* info = SpeciesInfo(species);
	return info != nullptr ? info->strength : creature_morph::k_UnknownSpeciesStrength;
}

creature_born::BornWith CreatureArchetype::SpeciesBornWith(CreatureType species)
{
	const auto* info = SpeciesInfo(species);
	return info != nullptr ? creature_born::FromSpecies(info->slowSpeed, info->walkSpeed, info->runSpeed)
	                       : creature_born::BornWith {};
}

float CreatureArchetype::StartScale(CreatureType species)
{
	const auto* info = SpeciesInfo(species);
	return info != nullptr ? info->startScale : k_UnknownStartScale;
}

CreatureArchetype::Body CreatureArchetype::StartBody(CreatureType species)
{
	const auto* info = SpeciesInfo(species);
	if (info == nullptr)
	{
		return {};
	}
	if (!Locator::gameRandom::has_value())
	{
		return BaseBody(species);
	}
	auto& random = Locator::gameRandom::value();
	const auto spread = SpreadStartBody(
	    *info, [&random](uint32_t range) { return random.GameRand(range); },
	    [&random](float most) { return random.GameFloatRand(most); });
	return {.alignment = 0.0f, .fatness = spread.fatness, .strength = spread.strength};
}

void CreatureArchetype::DrawStartBody(CreatureType species, game_random::SeedCopy& seed)
{
	// StartBody makes no draw when the game has no tables or no random numbers
	const auto* info = SpeciesInfo(species);
	if (info == nullptr || !Locator::gameRandom::has_value())
	{
		return;
	}
	std::ignore = SpreadStartBody(
	    *info, [&seed](uint32_t range) { return seed.Rand(range); }, [&seed](float most) { return seed.FloatRand(most); });
}

CreatureArchetype::Body CreatureArchetype::BaseBody(CreatureType species)
{
	const auto* info = SpeciesInfo(species);
	if (info == nullptr)
	{
		return {};
	}
	return {.alignment = 0.0f, .fatness = info->startFatness, .strength = info->strength};
}

void CreatureArchetype::ShowStrength(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.TryGet<const Creature>(creature);
	auto* morph = registry.TryGet<CreatureMorph>(creature);
	if (body != nullptr && morph != nullptr)
	{
		morph->strengthLook = creature_morph::StrengthLook(body->strength, SpeciesStrength(body->species));
	}
}

void CreatureArchetype::ShowOwnSize(Registry& registry, entt::entity creature)
{
	auto* body = registry.TryGet<Creature>(creature);
	if (body == nullptr)
	{
		return;
	}
	auto* transform = registry.TryGet<Transform>(creature);
	TakeOwnSize(*body, transform);
	if (transform != nullptr)
	{
		registry.SetDirty();
	}
}

void CreatureArchetype::TakeOwnSize(Creature& body, Transform* transform)
{
	ShowAtSize(body, body.size);
	if (transform != nullptr)
	{
		transform->scale = glm::vec3(DrawnScale(body.species, ShownSize(body)));
	}
}

void CreatureArchetype::TakeLooks(Registry& registry, entt::entity creature)
{
	const auto* body = registry.TryGet<const Creature>(creature);
	auto* morph = registry.TryGet<CreatureMorph>(creature);
	if (body == nullptr || morph == nullptr)
	{
		return;
	}
	const auto looks = creature_morph::TakeLooks(morph->shownFatness, body->fatness, body->alignment, body->strength,
	                                             SpeciesStrength(body->species));
	morph->shownFatness = looks.shownFatness;
	morph->alignmentLook = looks.evilGood;
	morph->strengthLook = looks.weakStrong;
}

creature_morph::Morph CreatureArchetype::Targets(const Creature& creature, const CreatureMorph& morph)
{
	auto targets = creature_morph::FromAttributes(creature.alignment, morph.shownFatness, creature.strength,
	                                              SpeciesStrength(creature.species));
	targets.evilGood = morph.alignmentLook.value_or(targets.evilGood);
	targets.weakStrong = morph.strengthLook.value_or(targets.weakStrong);
	return targets;
}

float CreatureArchetype::Mass(const Creature& creature, const CreatureMorph* morph)
{
	if (morph == nullptr)
	{
		return physics::living::CreatureMass(ShownSize(creature), 0.0f, 0.0f);
	}
	const auto targets = Targets(creature, *morph);
	return physics::living::CreatureMass(ShownSize(creature), targets.thinFat, targets.weakStrong);
}

void CreatureArchetype::PaintWithTarget(Registry& registry, entt::entity creature)
{
	const auto* body = registry.TryGet<const Creature>(creature);
	auto* morph = registry.TryGet<CreatureMorph>(creature);
	if (body == nullptr || morph == nullptr)
	{
		return;
	}
	morph->paintedAlignment = Targets(*body, *morph).evilGood;
}

bool CreatureArchetype::MorphStep(Registry& registry, entt::entity creature)
{
	const auto* body = registry.TryGet<const Creature>(creature);
	auto* morph = registry.TryGet<CreatureMorph>(creature);
	if (body == nullptr || morph == nullptr)
	{
		return false;
	}
	const auto targets = Targets(*body, *morph);
	const auto refresh = creature_morph::RefreshDrawn(morph->drawn, targets);
	morph->drawn = refresh.drawn;
	if (refresh.vertices)
	{
		morph->vertices = targets;
	}
	if (refresh.animations)
	{
		++morph->revision;
	}
	// A new alignment paints the skin and the hair with the evil to good target
	if (refresh.skin)
	{
		morph->paintedAlignment = targets.evilGood;
	}
	return true;
}

entt::entity CreatureArchetype::Create(const glm::vec3& position, PlayerNames playerName, CreatureType creatureType,
                                       entt::id_type creatureMindId, float yAngleRadians, float scale, const Body& body)
{
	// The web game asks for the art of a new species now. The game reads the base mesh at once, and the loading threads
	// read the other art.
	if (Locator::creatureArtSystem::has_value())
	{
		Locator::creatureArtSystem::value().AskFor(creatureType);
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	// It takes its place in the order of the things made
	const auto creationIndex = TakeThingMadePlace();
	const auto morph =
	    creature_morph::FromAttributes(body.alignment, body.fatness, body.strength, SpeciesStrength(creatureType));
	// The body keeps the speeds that its species has when the game makes it
	const auto bornWith = SpeciesBornWith(creatureType);
	registry.Assign<Creature>(entity, Creature {.owner = playerName,
	                                            .leashable = false,
	                                            .species = creatureType,
	                                            .mind = creatureMindId,
	                                            .alignment = body.alignment,
	                                            .fatness = body.fatness,
	                                            .strength = body.strength,
	                                            .size = scale,
	                                            .made = ++registry.Context().creaturesMade,
	                                            .creationIndex = creationIndex,
	                                            .bornWith = bornWith});
	// It goes to the front of the list of the living
	registry.Assign<LivingListPlace>(entity, LivingListPlace {.made = registry.Context().livingMade++});
	// The body is drawn with the base mesh's skins, its shape blended towards the other meshes
	registry.Assign<Mesh>(entity, creature::GetIdFromType(creatureType, CreatureBody::Appearance::Base));
	// A new body is drawn at the middle of each axis. Its first turn draws each axis that is far enough from the middle.
	registry.Assign<CreatureMorph>(entity, CreatureMorph {.shownFatness = body.fatness,
	                                                      .drawn = creature_morph::Morph {},
	                                                      .strengthLook = morph.weakStrong,
	                                                      .alignmentLook = morph.evilGood,
	                                                      .revision = 0});
	registry.Assign<CreatureAnimation>(entity);
	registry.Assign<CreatureEyes>(entity);
	registry.Assign<CreatureMindState>(entity);
	registry.Assign<CreatureNeeds>(entity);
	registry.Assign<CreatureHair>(entity);
	registry.Assign<CreatureTattoos>(entity);
	registry.Assign<CreatureMarks>(entity);
	registry.Assign<CreatureSkin>(entity);
	registry.Assign<CreatureLocomotion>(entity);
	// It is named as it is made, by who it belongs to and how many creatures there are with it
	registry.Get<Creature>(entity).name = creature_naming::NewName(playerName, registry.Size<Creature>());
	// Its own size is kept as given; only the size it is drawn at is kept within what a creature can be drawn at
	registry.Assign<Transform>(entity, position, portable_math::EulerAngleY(yAngleRadians),
	                           glm::vec3(DrawnScale(creatureType, creature_morph::ClampScale(scale))));
	// Its owner keeps their creatures in the order they got them, the first being their primary creature
	if (Locator::playerSystem::has_value())
	{
		Locator::playerSystem::value().AddCreature(entity);
	}
	// Its home is its player's temple's pen if the temple stands, else where it was made. The leash keeps the exact map
	// position of the home: the pen's, or the map position where the creature was made, with its height above the
	// ground there.
	auto& leash = registry.Assign<CreatureLeash>(entity);
	const auto pen = ecs::creature_home::HomeOf(registry, entity);
	leash.home = pen.value_or(position);
	if (pen.has_value() || !Locator::terrainSystem::has_value())
	{
		leash.homeOnMap = temple_pen::MapPosition(*leash.home);
	}
	else
	{
		leash.homeOnMap = map_coords::FromWorld(Locator::terrainSystem::value(), position);
	}
	// A player's first creature is the one they can lead on the leash
	if (Locator::leashSystem::has_value())
	{
		Locator::leashSystem::value().ClaimOnArrival(entity);
	}
	// The creature gets its mind as it is made, after its body, as the game makes it
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().SetUpNewMind(entity);
	}
	// Then it makes its own reaction, which the living things near it can take up. The reaction spreads at once,
	// before the creature is in the map's cells. It follows the creature for as long as the creature lives.
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().CreateForNewCreature(entity, playerName, position);
	}
	// A creature made for a mind file reads the file after the game made it
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().TakeUpPendingFile(entity);
	}
	return entity;
}
