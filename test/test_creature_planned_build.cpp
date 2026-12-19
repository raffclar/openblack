/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>
#include <cstring>

#include <memory>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/CreaturePlannedBuild.h"
#include "Creature/CreatureSubStates.h"
#include "InfoConstants.h"

using namespace openblack;
using namespace openblack::creature_planned_build;
using creature_mind::Movement;
using creature_mind::Step;
using creature_sub_states::SubState;
namespace plan_actions = openblack::creature_plan_actions;

namespace
{
uint32_t First(uint32_t /*range*/)
{
	return 0;
}

constexpr uint32_t k_Town = 9;

/// A map position at the start of a cell
map_coords::MapCoords Cell(int32_t x, int32_t z)
{
	return {.x = x * map_coords::k_FixedPerCell, .z = z * map_coords::k_FixedPerCell, .altitude = 0.0f};
}

creature_mind::Senses SensesWithPlan(glm::vec2 point)
{
	return {.seconds = 0.1f, .plan = creature_mind::Senses::PlanView {.point = point, .nearDistance = 9.0f}};
}
} // namespace

TEST(CreaturePlannedBuild, OnlyCreatureIsleHasAnAgenda)
{
	EXPECT_EQ(RuleOf(edition::Edition::Base), (Rule {.agenda = Agenda::None}));
	EXPECT_EQ(RuleOf(edition::Edition::CreatureIsle), (Rule {.agenda = Agenda::PlanThenBuild}));
	EXPECT_FALSE(Steps(Agenda::None, Building::Abode, k_Town).has_value());
	EXPECT_FALSE(Steps(Agenda::None, Building::Civic, k_Town).has_value());
}

TEST(CreaturePlannedBuild, TheAbodeIsPlannedApproachedFacedCastAndStarted)
{
	const auto agenda = Steps(Agenda::PlanThenBuild, Building::Abode, k_Town);
	ASSERT_TRUE(agenda.has_value());
	ASSERT_EQ(agenda->size(), 5u);
	EXPECT_EQ((*agenda)[0].kind, Step::Kind::PlanAbode);
	EXPECT_EQ((*agenda)[0].object, k_Town);
	EXPECT_EQ((*agenda)[1].kind, Step::Kind::GoNearPlan);
	EXPECT_EQ((*agenda)[2].kind, Step::Kind::FacePlan);
	EXPECT_EQ((*agenda)[3].kind, Step::Kind::CastPlan);
	EXPECT_FLOAT_EQ((*agenda)[3].seconds, 3.0f);
	EXPECT_EQ((*agenda)[3].sequence, (std::array<size_t, 3> {43, 44, 45}));
	EXPECT_EQ((*agenda)[4].kind, Step::Kind::StartPlan);
	EXPECT_EQ((*agenda)[4].object, k_Town);
	// The steps are the kinds of step of Creature Isle, and only the cast needs empty hands
	EXPECT_EQ(creature_mind::SubStateOf((*agenda)[0]), SubState::CreatePlannedAbode);
	EXPECT_EQ(creature_mind::SubStateOf((*agenda)[1]), SubState::GoNearPlannedObject);
	EXPECT_EQ(creature_mind::SubStateOf((*agenda)[2]), SubState::TurnToFacePlannedObject);
	EXPECT_EQ(creature_mind::SubStateOf((*agenda)[3]), SubState::CastPlannedAbode);
	EXPECT_EQ(creature_mind::SubStateOf((*agenda)[4]), SubState::AddPlannedObject);
	EXPECT_EQ(creature_mind::HandsNeededFor((*agenda)[0]), creature_mind::HandsNeed::Any);
	EXPECT_EQ(creature_mind::HandsNeededFor((*agenda)[3]), creature_mind::HandsNeed::Free);
	EXPECT_EQ(creature_mind::HandsNeededFor((*agenda)[4]), creature_mind::HandsNeed::Any);
}

TEST(CreaturePlannedBuild, TheCivicBuildingTakesTheStaticActionInPlaceOfTheCast)
{
	const auto agenda = Steps(Agenda::PlanThenBuild, Building::Civic, k_Town);
	ASSERT_TRUE(agenda.has_value());
	ASSERT_EQ(agenda->size(), 5u);
	EXPECT_EQ((*agenda)[0].kind, Step::Kind::PlanCivicBuilding);
	EXPECT_EQ(creature_mind::SubStateOf((*agenda)[0]), SubState::CreatePlannedCivicBuilding);
	EXPECT_EQ((*agenda)[3].kind, Step::Kind::Static);
	EXPECT_EQ((*agenda)[3].animation, 44u);
	EXPECT_FLOAT_EQ((*agenda)[3].seconds, 3.0f);
	EXPECT_EQ((*agenda)[4].kind, Step::Kind::StartPlan);
}

TEST(CreaturePlannedBuild, TheActionsActOnTheTownThatTheCreatureHelps)
{
	for (const auto* name : {"CreatePlannedAbode", "CreatePlannedCivicBuilding"})
	{
		const auto* executor = plan_actions::For(name);
		ASSERT_NE(executor, nullptr) << name;
		EXPECT_EQ(executor->target, plan_actions::Target::None);
		plan_actions::Situation situation {.activity = k_Town};
		situation.activityIsTown = true;
		// The base game gives the actions no steps
		EXPECT_FALSE(plan_actions::Agenda(*executor, std::nullopt, {}, situation, First, std::nullopt).has_value());
		situation.plannedBuild = Agenda::PlanThenBuild;
		const auto agenda = plan_actions::Agenda(*executor, std::nullopt, {}, situation, First, std::nullopt);
		ASSERT_TRUE(agenda.has_value());
		EXPECT_EQ(agenda->front().object, k_Town);
		// With no town, the action has no steps
		situation.activityIsTown = false;
		EXPECT_FALSE(plan_actions::Agenda(*executor, std::nullopt, {}, situation, First, std::nullopt).has_value());
	}
}

TEST(CreaturePlannedBuild, ThePlanStepAsksTheWorldForThePlanAtOnce)
{
	creature_mind::IdleMind mind;
	mind.agenda = *Steps(Agenda::PlanThenBuild, Building::Civic, k_Town);
	const auto commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f, .bodyBusy = true}, First);
	ASSERT_TRUE(commands.planBuilding.has_value());
	EXPECT_EQ(commands.planBuilding->town, k_Town);
	EXPECT_TRUE(commands.planBuilding->civic);
	EXPECT_EQ(mind.step, 1u);
}

TEST(CreaturePlannedBuild, WithNoPlanTheWalkGivesUpTheAgenda)
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::GoNearPlan}, {.kind = Step::Kind::FacePlan}};
	static_cast<void>(creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f}, First));
	EXPECT_TRUE(mind.gaveUp);
	EXPECT_EQ(mind.step, mind.agenda.size());
}

TEST(CreaturePlannedBuild, TheWalkGoesNearThePlanAndEndsWhenTheBodyStops)
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::GoNearPlan}, {.kind = Step::Kind::FacePlan}};
	auto senses = SensesWithPlan({100.0f, 50.0f});
	const auto commands = creature_mind::Think(mind, senses, First);
	ASSERT_TRUE(commands.move.has_value());
	EXPECT_EQ(commands.move->kind, Movement::Kind::ToPoint);
	EXPECT_EQ(commands.move->point, glm::vec2(100.0f, 50.0f));
	EXPECT_FLOAT_EQ(commands.move->minDistance, 9.0f);
	EXPECT_FLOAT_EQ(commands.move->maxDistance, 13.5f);
	senses.moving = true;
	static_cast<void>(creature_mind::Think(mind, senses, First));
	EXPECT_EQ(mind.step, 0u);
	senses.moving = false;
	static_cast<void>(creature_mind::Think(mind, senses, First));
	EXPECT_EQ(mind.step, 1u);
}

TEST(CreaturePlannedBuild, TheTurnFacesThePlanUnlessTheCreatureStandsOnIt)
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::FacePlan}};
	auto commands = creature_mind::Think(mind, SensesWithPlan({10.0f, 0.0f}), First);
	ASSERT_TRUE(commands.move.has_value());
	EXPECT_EQ(commands.move->kind, Movement::Kind::TurnToFace);
	EXPECT_EQ(commands.move->point, glm::vec2(10.0f, 0.0f));

	creature_mind::IdleMind onIt;
	onIt.agenda = {{.kind = Step::Kind::FacePlan}, {.kind = Step::Kind::Wait, .seconds = 1.0f}};
	auto senses = SensesWithPlan({0.05f, 0.0f});
	commands = creature_mind::Think(onIt, senses, First);
	EXPECT_FALSE(commands.move.has_value());
	EXPECT_EQ(onIt.step, 1u);
}

TEST(CreaturePlannedBuild, TheCastStartsTheBeamAtTheLoopAndEndsWhenItsTurnsAreUsed)
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::CastPlan, .seconds = 0.3f, .animation = 44, .sequence = {43, 44, 45}},
	               {.kind = Step::Kind::Wait, .seconds = 1.0f}};
	auto senses = SensesWithPlan({0.0f, 0.0f});
	auto commands = creature_mind::Think(mind, senses, First);
	EXPECT_EQ(commands.startSequence, (std::array<size_t, 3> {43, 44, 45}));
	// Until the loop starts, the step waits
	senses.bodyBusy = true;
	commands = creature_mind::Think(mind, senses, First);
	EXPECT_FALSE(commands.planBeam.has_value());
	senses.bodyLooping = true;
	commands = creature_mind::Think(mind, senses, First);
	EXPECT_EQ(commands.planBeam, 3u);
	EXPECT_FALSE(commands.endSit);
	// Three turns of the beam, then the pose ends and the next step comes at once
	for (int turn = 0; turn < 2; ++turn)
	{
		commands = creature_mind::Think(mind, senses, First);
		EXPECT_FALSE(commands.endSit);
		EXPECT_EQ(mind.step, 0u);
	}
	commands = creature_mind::Think(mind, senses, First);
	EXPECT_TRUE(commands.endSit);
	EXPECT_EQ(mind.step, 1u);
}

TEST(CreaturePlannedBuild, TheStartOfThePlanNeedsAPlan)
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::StartPlan, .object = k_Town}};
	auto commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f}, First);
	EXPECT_FALSE(commands.startPlan.has_value());
	EXPECT_TRUE(mind.gaveUp);

	creature_mind::IdleMind planned;
	planned.agenda = {{.kind = Step::Kind::StartPlan, .object = k_Town}};
	commands = creature_mind::Think(planned, SensesWithPlan({0.0f, 0.0f}), First);
	EXPECT_EQ(commands.startPlan, k_Town);
	EXPECT_FALSE(planned.gaveUp);
}

TEST(CreaturePlannedBuild, TheNearDistanceIsTwiceTheRadiusAndFiveMetres)
{
	EXPECT_FLOAT_EQ(NearDistance(2.0f), 9.0f);
	EXPECT_FLOAT_EQ(NearDistance(0.0f), 5.0f);
}

TEST(CreaturePlannedBuild, TheSearchCoversTheLongerSideOfTheTownAndTwoCells)
{
	// 4 cells across and 2 down: a square of 6 cells a side
	EXPECT_EQ(SearchPlaces({Cell(10, 20).x, Cell(10, 20).z}, {Cell(14, 22).x, Cell(14, 22).z}), 36);
	// The order of the corners does not change the count
	EXPECT_EQ(SearchPlaces({Cell(14, 22).x, Cell(14, 22).z}, {Cell(10, 20).x, Cell(10, 20).z}), 36);
	EXPECT_EQ(SearchPlaces({0, 0}, {0, 0}), 4);
}

TEST(CreaturePlannedBuild, TheVariationIsTheHighestCornerLessTheLowest)
{
	std::vector<map_coords::MapCoords> asked;
	const auto ground = [&asked](const map_coords::MapCoords& coords) {
		asked.push_back(coords);
		return static_cast<float>(map_coords::CellX(coords)) * 2.0f + static_cast<float>(map_coords::CellZ(coords)) * 3.0f;
	};
	EXPECT_DOUBLE_EQ(VariationInAltitude(Cell(5, 7), ground), 5.0);
	ASSERT_EQ(asked.size(), 4u);
	// The corners are the position and the positions one cell along x, along z, and along both
	EXPECT_EQ(asked[0], Cell(5, 7));
	EXPECT_EQ(asked[1], Cell(6, 7));
	EXPECT_EQ(asked[2], Cell(5, 8));
	EXPECT_EQ(asked[3], Cell(6, 8));
}

TEST(CreaturePlannedBuild, ThePlaceIsTheFirstFlatCellOfTheSpiralWhereAnAngleFits)
{
	const auto flat = [](const map_coords::MapCoords& /*coords*/) { return 1.0f; };
	std::vector<float> angles;
	// Only the second cell of the spiral fits, and only at the third angle
	const auto fits = [&angles](const map_coords::MapCoords& coords, float angle) {
		if (coords == Cell(9, 10))
		{
			angles.push_back(angle);
		}
		return coords == Cell(9, 10) && angles.size() == 3;
	};
	const auto place = FindPlace(Cell(10, 10), 9, flat, fits);
	ASSERT_TRUE(place.has_value());
	EXPECT_EQ(*place, Cell(9, 10));
	ASSERT_EQ(angles.size(), 3u);
	EXPECT_FLOAT_EQ(angles[0], 0.0f);
	EXPECT_FLOAT_EQ(angles[2], 2.0f * k_AngleStep);
	// A search of one place examines only the centre
	EXPECT_FALSE(FindPlace(Cell(10, 10), 1, flat, fits).has_value());
}

TEST(CreaturePlannedBuild, ASteepPlaceIsNotTried)
{
	const auto steep = [](const map_coords::MapCoords& coords) { return static_cast<float>(map_coords::CellX(coords)) * 5.0f; };
	bool tried = false;
	const auto fits = [&tried](const map_coords::MapCoords& /*coords*/, float /*angle*/) {
		tried = true;
		return true;
	};
	EXPECT_FALSE(FindPlace(Cell(10, 10), 4, steep, fits).has_value());
	EXPECT_FALSE(tried);
}

TEST(CreaturePlannedBuild, ATownWantsACivicBuildingItHasNotBuiltWhenItHasThePeople)
{
	CivicTown town {.homeless = 1, .people = 20};
	EXPECT_TRUE(WantsCivic(town, 7, 0));
	EXPECT_TRUE(WantsCivic(town, 7, 20));
	EXPECT_FALSE(WantsCivic(town, 7, 21));
	EXPECT_FALSE(WantsCivic(town, 7, -1));
	town.built.at(7) = 1;
	EXPECT_FALSE(WantsCivic(town, 7, 0));
	// Too many homeless stop a building that the town needs only for its people
	town = {.homeless = 5, .people = 20};
	EXPECT_FALSE(WantsCivic(town, 7, 5));
	EXPECT_TRUE(WantsCivic(town, 7, 0));
	// A share of exactly a fifth is less than the float limit, as in the game
	town = {.homeless = 4, .people = 20};
	EXPECT_TRUE(WantsCivic(town, 7, 5));
}

TEST(CreaturePlannedBuild, TheChoiceIsTheFirstNumberWantedWithNoSite)
{
	CivicTown town {.homeless = 0, .people = 10};
	town.built.fill(1);
	town.built.at(3) = 0;
	town.built.at(8) = 0;
	town.built.at(12) = 0;
	const auto population = [](size_t number) -> std::optional<int32_t> {
		return number == 12 ? std::optional<int32_t>(0) : std::optional<int32_t>(5);
	};
	EXPECT_EQ(ChooseCivic(town, population, [](size_t /*number*/) { return false; }), 3u);
	EXPECT_EQ(ChooseCivic(town, population, [](size_t number) { return number == 3; }), 8u);
	// A number that the tribe has no building of is passed
	const auto noRow = [](size_t number) -> std::optional<int32_t> {
		return number == 12 ? std::optional<int32_t>(0) : std::nullopt;
	};
	EXPECT_EQ(ChooseCivic(town, noRow, [](size_t /*number*/) { return false; }), 12u);
	town.built.fill(1);
	EXPECT_FALSE(ChooseCivic(town, population, [](size_t /*number*/) { return false; }).has_value());
}

TEST(CreaturePlannedBuild, TheExtraActionsFillTheTownRowsOfAbodesAndCivicBuildings)
{
	// The town table names the actions after the actions of the info struct in its rows of abodes and civic buildings
	auto info = std::make_unique<InfoConstants>();
	const auto first = static_cast<uint32_t>(info->creatureAction.size());
	info->creatureDesireAction2.at(5).actions.at(0) = first;
	info->creatureDesireAction2.at(6).actions.at(0) = first + 1;
	std::vector<CreatureActionInfo> extras(2);
	std::memcpy(extras[0].name.data(), "CreatePlannedAbode", sizeof("CreatePlannedAbode"));
	std::memcpy(extras[1].name.data(), "CreatePlannedCivicBuilding", sizeof("CreatePlannedCivicBuilding"));
	extras[0].desireMultiplier = 0.8f;

	// With no extra actions, as in the base game, the rows stay empty
	const auto base = creature_mind_tables::Build(*info);
	EXPECT_EQ(base.actions.size(), first);
	EXPECT_TRUE(base.townActions.at(5).empty());
	EXPECT_TRUE(base.townActions.at(6).empty());

	const auto tables = creature_mind_tables::Build(*info, extras);
	ASSERT_EQ(tables.actions.size(), first + 2);
	EXPECT_EQ(tables.actions.at(first).name, "CreatePlannedAbode");
	EXPECT_FLOAT_EQ(tables.actions.at(first).desireMultiplier, 0.8f);
	EXPECT_EQ(tables.townActions.at(5), (std::vector<uint32_t> {first}));
	EXPECT_EQ(tables.townActions.at(6), (std::vector<uint32_t> {first + 1}));
	EXPECT_EQ(creature_mind_tables::FindAction(tables, "CreatePlannedCivicBuilding"), first + 1);
}
