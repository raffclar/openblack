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
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "ECS/PlannedBuildingRules.h"
#include "ECS/ScaffoldOfferRules.h"
#include "Enums.h"

namespace openblack::ecs
{
class Registry;
}

/// A town starting the buildings it planned: a villager with nothing to build asks its town, at most once a game turn,
/// for a new house or civic building, and the town starts the one of its plans it wants most, standing with nothing of
/// it built and a site for its builders
namespace openblack::ecs::town_planning
{

/// Whether a fixed thing in the cells of an outline stops a new building in that outline. Buildings, features, flowers,
/// forests, spell dispensers, teleport stones, worship sites and their icons, temples, totems and fish farms stop it.
/// Rocks, dead trees, pieces of broken buildings, vortices, trees, shields and all things that move do not stop it.
[[nodiscard]] bool SolidToNewBuilding(const Registry& registry, entt::entity thing);

/// Whether a town may still be asked this game turn to start a planned building; asking it uses the turn's ask
[[nodiscard]] bool AskThisTurn(entt::entity town);

/// The town starts the planned house it wants most, if the land where it was planned takes a new house. Whether it
/// started one.
bool StartBestHouse(entt::entity town);

/// The town starts the planned civic building (or temple) it wants most, wherever it was planned. Whether it started one.
bool StartBestCivicBuilding(entt::entity town);

/// A script names a place with a desire: every town, the players' towns first and then the neutral ones, starts the one
/// of its own plans nearest the place (within a metre beyond its model's reach), whatever kind of building it is and
/// without checking the land, its site wanting builders by five times the script's desire. The buildings started.
std::vector<entt::entity> StartPlannedAt(glm::vec3 place, float scriptDesire);

/// How much one of a town's plans wants repairing: a plan of a building that had been finished before it went wants it
/// as much as its kind wants mending, any other plan not at all
[[nodiscard]] float PlanDesireToBeRepaired(entt::entity plan);

/// The lists that MendBest fills each turn. The caller keeps them from turn to turn, so that their memory stays.
struct MendLists
{
	std::vector<entt::entity> plans;
	std::vector<float> planDesires;
	std::vector<entt::entity> buildings;
	std::vector<planned_building::MendCandidate> candidates;
};

/// A town's turn: it puts up at most one thing for mending, the building with no site it hasn't put up already or the
/// plan of a finished building that went, whichever wants repair most (see planned_building::ChooseToMend). A building
/// gets a site for its builders; a plan goes up again with nothing of it built.
void MendBest(entt::entity town, MendLists& lists);

/// A town's building going from the land is planned again by its town, where it stood and as it was turned, after the
/// town's other plans; the plan remembers whether the building had been finished. A building of no town is not.
void PlanAgain(entt::entity building);

/// A building that the editor makes again where it went takes the place of the plan that its town made then. The plan
/// goes from the town's plans, and its footpaths go back to the building. If the town started the plan already, the
/// unfinished building of the plan goes, and its town does not plan it again. With no such plan, all stays as it is.
void TakeBackPlan(entt::entity building);

/// The buildings of a tribe that a town can build from a held scaffold of a value at a place, in the order of their
/// abode numbers, each with how much the town wants it. With an abode number, only the building of that number. A
/// number that the tribe has no building of is left out. The wonder is of the wonder tribe, and its size comes from the
/// power of a wonder of the town at the place.
[[nodiscard]] std::vector<scaffold_offer::Candidate> ScaffoldCandidates(entt::entity town, Tribe tribe, uint32_t value,
                                                                        std::optional<AbodeNumber> only, glm::vec3 place,
                                                                        Tribe wonderTribe);

/// Whether a building that a scaffold offers fits on the land at a place, turned by an angle and at a scale. The land at
/// the place must be dry and not on the coast. No building may stand in the cells of its outline nearer than their radii
/// together. An outline that covers no cell fits. The check ignores the building `ignored`, when it is given.
[[nodiscard]] bool FitsForScaffold(glm::vec3 place, MeshId mesh, float yAngle, float scale, entt::entity ignored = entt::null);

/// Whether a building fits on the land at a place, turned by an angle and at a scale. In Creature Isle, this is the test
/// of the plan of a creature and of the building that a scaffold offers. Each cell of the outline must be land with no
/// water, not on the coast, and with no mark that keeps buildings off it. No building may stand in the cells of the
/// outline nearer than their radii together. An outline that covers no cell fits. The check ignores the building
/// `ignored`, when it is given.
[[nodiscard]] bool FitsOnEachCell(glm::vec3 place, MeshId mesh, float yAngle, float scale, entt::entity ignored = entt::null);

/// The facts of a town that its plans read: its people, its homeless, and its built buildings of each abode number
[[nodiscard]] planned_building::TownForPlans PlanFactsOf(entt::entity town);

/// The abode numbers of the buildings at which a town has a site, in the order of the town's sites. A site of a temple
/// gives no number.
[[nodiscard]] std::vector<AbodeNumber> SiteNumbersOf(entt::entity town);

/// A town starts one of its plans with no test of the land: the building stands where the plan was, with nothing of it
/// built, and its site wants builders by no desire. The plan goes. The building, none when the town or the plan is not
/// valid or the building did not go up.
entt::entity StartPlanned(entt::entity town, entt::entity plan);

/// Whether a new building of a town fits at a place, turned by an angle and at a scale. Near enough another town, it
/// fits at once. Elsewhere the land at the place must be dry. Also, no building may stand in the cells of its outline
/// nearer than their radii together.
[[nodiscard]] bool FitsInTown(entt::entity town, AbodeInfo info, glm::vec3 place, float yAngle, float scale);

/// Whether a new fixed thing of a model fits at a place, turned by an angle and at a scale. The land at the place must be
/// dry. Also, no building may stand in the cells of its outline nearer than their radii together.
[[nodiscard]] bool FitsAsFixed(glm::vec3 place, MeshId mesh, float yAngle, float scale);

/// A town starts a building that a held scaffold offered, at a place on the land, turned by an angle and at a scale. The
/// building stands with nothing of it built, and its site wants builders. The building, none when it did not go up.
entt::entity StartForScaffold(entt::entity town, AbodeInfo info, glm::vec3 place, float yAngle, float scale);

/// The plans of every town under a new building go: each plan whose model reaches the building's circle, of a radius
/// about a place
void DropPlansUnder(glm::vec3 place, float buildingRadius);

} // namespace openblack::ecs::town_planning
