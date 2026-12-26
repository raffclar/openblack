/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "3D/ModelSurface.h"
#include "ECS/TownAggression.h"
#include "Enums.h"
#include "Help/VillageVoices.h"

namespace openblack
{
struct GObjectInfo;
struct GAbodeInfo;
struct InfoConstants;
} // namespace openblack

namespace openblack::ecs
{
class Registry;
} // namespace openblack::ecs

/// What the world's objects have in common however they are made: the table row of their kind, how big they stand, their
/// life and what happens as they lose it, and taking one away. Fire and the miracles that break things share these.
namespace openblack::ecs::world_objects
{

/// The table row that gives the weight and the collision sound of a thing in the physics, for the kinds that `InfoOf` does
/// not know: an animal, a miracle's seed, the physical shield, a vortex and an altar. None for any other thing.
[[nodiscard]] const GObjectInfo* PhysicsInfoOf(const InfoConstants& info, const Registry& registry, entt::entity object);

/// The table row of an object's kind: a villager's, a creature's species', a tree's, a building's and so on; none for
/// an object the tables don't cover
[[nodiscard]] const GObjectInfo* InfoOf(entt::entity object);
/// The table row that sets how an object takes the effects of miracles and heat: the row of its kind, and also the rows
/// of flowers, worship sites and the temple's heart
[[nodiscard]] const GObjectInfo* EffectInfoOf(entt::entity object);
/// The table row that the help reads for the texts of an object: the row of its kind, and also the row of the vortex
/// between the lands in the table of static things. In Creature Isle, the dolphin of a script and the water cannon also
/// have a row for the help. The other users of the rows do not know these things.
[[nodiscard]] const GObjectInfo* HelpInfoOf(entt::entity object);
/// A building's own row, found by its number and model
[[nodiscard]] const GAbodeInfo* AbodeInfoOf(entt::entity object);

/// How big an object stands: its radius across the ground and its height, from its model as it is scaled
struct Size
{
	float radius;
	float height;
};
[[nodiscard]] Size SizeOf(entt::entity object);
/// How big a model stands at a scale; none when the model is not loaded
[[nodiscard]] std::optional<Size> SizeOfModel(entt::id_type model, float scale);

/// The triangles of the parts of an object's model drawn at the finest detail when it is whole, in its model's space;
/// none without a model
[[nodiscard]] std::vector<model_surface::Triangle> DrawnTrianglesOf(entt::entity object);
/// Where an object's model is placed in the world: moved, turned and scaled as it is drawn
[[nodiscard]] glm::mat4 PlacementOf(entt::entity object);

/// Its life, 0 to 1: a villager's or a creature's life, any other object's own (1 until it is hurt)
[[nodiscard]] float LifeOf(entt::entity object);
/// An object's life set outright, as a script sets it: a villager counts as injured or not as it passes seven tenths,
/// a tree with no life left goes from the world; anything else simply takes it. Unless allowed, the life isn't changed
/// (a villager is still counted).
void SetLife(entt::entity object, float life, bool allowed = true);
/// Life taken from an object, as each kind takes it: a building's people come out, and it stops working once low; a
/// field loses food rather than life; a creature that runs out is knocked out. Its life after. The player who did it,
/// if any, is counted as destroying a settled building it puts out of action. In a network game the player also counts a
/// building smashed, by a creature when the harm comes from a creature.
float ReduceLife(entt::entity object, float damage, std::optional<PlayerNames> by = std::nullopt, bool byCreature = false);

/// Whether a building, a field, a wonder, a spell dispenser and the like: what a miracle that destroys things leaves
/// standing at no life
[[nodiscard]] bool IsBuilding(entt::entity object);
/// Whether a script holds the thing while the script owns the widescreen bars of a cutscene
[[nodiscard]] bool HeldDuringCutscene(entt::entity object);
/// Whether a miracle may destroy an object, as the blast's wave shatters what it reaches and the tornado carries off
/// what it picks up. The object must be an effect receiver when no effect is given (see IsEffectReceiver). Not a
/// creature, a field, the temple, a worship site or its altar, nor something a script made indestructible. Nor a thing
/// that a script holds while its cutscene runs, unless a script controls the miracle (spell).
[[nodiscard]] bool CanBeDestroyedBySpell(entt::entity object, entt::entity spell = entt::null);
[[nodiscard]] bool IsVillager(entt::entity object);
[[nodiscard]] bool IsCreature(entt::entity object);

/// What an effect that destroys things does to an object: a building is left standing with no life, a villager dies,
/// anything else goes from the world. A creature is never destroyed.
void Destroy(entt::entity object);
/// The object goes from the world at once, with its physics and its place in its building or town
void Remove(entt::entity object);
/// A ghost of an object about to go flickers out where it is drawn for half a second, as things taken into a store or
/// poured out of a pot vanish
void LeaveGhost(entt::entity object);
/// What an effect such as fire does to an object it has burnt down: a building flickers out as a ghost of itself and
/// goes, leaving no ruin; a field loses its crop and its fire; a villager dies; anything else goes from the world. A
/// creature is never destroyed.
/// Who an effect's death is put down to: the player behind the effect (none for nobody) and how much the death weighs with
/// the victim's town, which is the life the effect took
struct EffectDeath
{
	std::optional<PlayerNames> killer;
	float weight {0.0f};
};
/// As above; a villager's death is then remembered as killed by an effect, put down to the effect's player
void DestroyedByEffect(entt::entity object, const EffectDeath& death);
/// A building that a script holds stays when an effect destroys it. Its town gets a site there if it has none. A building
/// of no town stays as it is, with its fire. Else an unfinished building gets all of its life again, and its fire stops.
void KeepForScript(entt::entity building);

/// The player an object belongs to, whom a fire a script lights on it is put down to: a creature's owner; a villager's,
/// a building's or a field's town's owner; a magic tree's caster. A villager or field without a town, a tree and a dead
/// tree the land made belong to nobody; a building without a town and anything else to the neutral player, whom a
/// fire credits no more than nobody.
[[nodiscard]] std::optional<PlayerNames> PlayerOf(entt::entity object);

/// The player a miracle icon shows its miracle for: a stone hand's town's owner, a worship site icon's site's player,
/// the neutral player for anything else
[[nodiscard]] PlayerNames IconPlayer(const Registry& registry, entt::entity icon);

/// A villager's life went from one value to another: its town counts one more of its people injured when it falls under
/// seven tenths, one fewer when it rises back over
void CountInjury(entt::entity villager, float before, float after);
/// Harm done to a town's villager or building is an attack on its town by whoever did it; the player at this machine's
/// advisors may remark on it. The caused player is none when no player caused the harm: the town then counts the
/// neutral player as the attacker. The creature is the creature that applied the harm, entt::null for harm that no
/// creature applied. The people of the town may cry out in the voice that the harm gives, if it gives one. The town
/// keeps how much the attack burnt, crushed and hit.
void AttackTown(entt::entity object, float damage, std::optional<PlayerNames> causedBy, const town_aggression::Harm& harm,
                entt::entity creature = entt::null, std::optional<guidance::TownAttackVoice> cry = std::nullopt);
/// The town that harm to an object attacks, and the row of the object's kind that sets how much the attack counts
struct TownAttackTarget
{
	entt::entity town {entt::null};
	const GObjectInfo* kind {nullptr};
};
/// The town that harm to the object attacks: none for an object of no town, or of a kind that no town counts
[[nodiscard]] std::optional<TownAttackTarget> TownAttackTargetOf(entt::entity object);
/// Harm done to an object of a town that was found before, as AttackTown does it. The object can be gone.
void AttackTown(const TownAttackTarget& target, float damage, std::optional<PlayerNames> causedBy,
                const town_aggression::Harm& harm, entt::entity creature, std::optional<guidance::TownAttackVoice> cry);

/// Life given back to an object other than a living thing, as a miracle's heal gives it: never above 1. Its life after.
float IncreaseLife(entt::entity object, float amount);
/// Whether crushing an object makes the people nearby react to it: anything living, and anything fixed to the land, such
/// as a building, a tree, a field or a rock, but not what can be picked up and moved
[[nodiscard]] bool CanBeCrushed(entt::entity object);
/// Whether an area effect can find an object. A villager that goes to the dying state is not available. Every other
/// object is available.
[[nodiscard]] bool IsAvailable(entt::entity object);
/// The parts of an effect that tell if an object takes it
struct EffectTest
{
	float burn {0.0f};
	float heal {0.0f};
};
/// Whether an object is a receiver of an effect, each kind by its own rule. With no effect, the answer is the one that a
/// miracle asks before it destroys the object.
/// - A town's desire flag, a vortex, a script highlight, a town centre's totem, a totem, a teleport stone, a worship
///   site's icon or altar, a spell seed, a one-off spell seed and the spiritual shield's object take no effect.
/// - The physical shield's dome takes an effect that does not burn. With no effect, it is a receiver.
/// - A pot takes an effect only while it holds something.
/// - A field takes an effect that burns only while its crop has an age and food.
/// - A villager takes an effect that heals while it is not dead. It takes another effect, or no effect, only while it
///   is available, not in its home, not in a hand and not on its way to hide in a building.
/// - Every other object takes every effect.
[[nodiscard]] bool IsEffectReceiver(entt::entity object, std::optional<EffectTest> effect);
/// Whether an object takes an effect that burns and heals by these values (see IsEffectReceiver)
[[nodiscard]] bool TakesEffect(entt::entity object, float burn, float heal);

} // namespace openblack::ecs::world_objects
