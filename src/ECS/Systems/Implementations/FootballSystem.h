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

#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "ECS/Systems/FootballSystemInterface.h"
#include "Enums.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::components
{
struct FootballPitch;
}

namespace openblack::ecs::systems
{

class FootballSystem final: public FootballSystemInterface
{
public:
	void StartGame(bool addOnSwitch, bool multiplayer) override;
	[[nodiscard]] bool IsOn() const override;
	void ProcessTown(entt::entity town) override;
	[[nodiscard]] std::optional<float> RelaxationDesire(entt::entity town, entt::entity villager) const override;
	bool Join(entt::entity town, entt::entity villager) override;
	void Leave(entt::entity villager) override;
	[[nodiscard]] entt::entity PitchOf(entt::entity villager) const override;
	entt::entity BallOf(entt::entity pitch) override;
	uint32_t PlayRole(components::LivingAction& action) override;
	void RestartDeadBall(entt::entity villager) override;
	[[nodiscard]] std::optional<football_rules::PlayState> PlayStateOf(entt::entity pitch) const override;
	[[nodiscard]] bool IsPlaying(entt::entity villager) const override;
	[[nodiscard]] std::optional<bool> HomeMournsGoal(entt::entity pitch) const override;
	glm::vec3 AttackedGoalPosition(entt::entity pitch, bool homeTeam) override;
	[[nodiscard]] entt::entity FirstPlayer(entt::entity pitch, bool homeTeam) const override;
	[[nodiscard]] bool IsPitch(entt::entity thing) const override;
	[[nodiscard]] entt::entity TownPitch(entt::entity town) const override;
	void StopAllGames(entt::entity pitch) override;
	bool AttachToGame(entt::entity pitch, entt::entity villager, bool homeTeam) override;
	bool DetachFromGame(entt::entity pitch, entt::entity villager) override;
	bool DetachFirstPlayer(entt::entity pitch, bool homeTeam) override;
	void SetOnlyForScripts(entt::entity pitch, bool onlyForScripts) override;
	bool StartWithReferee(entt::entity pitch, entt::entity referee) override;
	[[nodiscard]] uint32_t TeamSize(entt::entity pitch, bool homeTeam) const override;

private:
	/// A goal of the goal model, in the model's own space
	struct GoalBox
	{
		glm::vec3 centre {0.0f};
		glm::vec3 halfSize {0.0f};
	};

	/// The goals of the goal model, read once they are first needed
	const std::vector<GoalBox>& Goals();
	/// A goal's centre on the land, in metres. The centre spot when the goal model has no such goal.
	glm::vec3 GoalPosition(entt::entity pitch, uint32_t goal);
	/// The same as a map position, with the height of the centre of the goal above the land
	map_coords::MapCoords GoalCoords(entt::entity pitch, uint32_t goal);
	/// A pitch that now works becomes its town's pitch, with a ball
	void MakeFunctional(entt::entity town, entt::entity pitch);
	/// One turn of a town's pitch
	void ProcessPitch(entt::entity town, entt::entity pitch);
	/// The ball in play: a goal, and whether the ball is on the pitch
	bool ProcessBall(entt::entity pitch, components::FootballPitch& football, entt::entity ball);
	void ScoreGoal(components::FootballPitch& football, uint32_t goal);
	void RankTeams(entt::entity pitch, components::FootballPitch& football);
	void GiveRoles(components::FootballPitch& football, size_t side);
	void ChooseTasks(entt::entity pitch, const components::FootballPitch& football, size_t side);
	void ChooseTask(entt::entity pitch, entt::entity villager);
	void StopMatch(entt::entity town, entt::entity pitch, components::FootballPitch& football);
	void SendPlayersHome(components::FootballPitch& football);
	/// The match data of a pitch, made when a script first asks for it. None for a thing that is not a pitch.
	components::FootballPitch* PitchData(entt::entity pitch);
	/// A player walks to a random place near the centre spot, to wait for the kick-off
	void SendToKickOff(entt::entity pitch, entt::entity villager);
	/// Forgets each villager of the match that is not in the world: the referee, the crowd and the players
	void ForgetGone(components::FootballPitch& football);
	/// Forgets each player that is not in the world, also the player that fetches a dead ball. The referee and the crowd
	/// stay until the end of the turn of the pitch, as in the original game.
	void ForgetGonePlayers(components::FootballPitch& football);

	/// A player's own place on the pitch
	glm::vec3 PlaceOf(entt::entity pitch, entt::entity villager);
	/// The same as a map position. The height above the land is the difference between the land at the centre spot and
	/// the land at the place.
	map_coords::MapCoords PlaceCoordsOf(entt::entity pitch, entt::entity villager);
	/// A point that a kick aims at moves by a random amount that grows with the distance from the player
	glm::vec3 Perturb(glm::vec3 target, entt::entity villager);
	void Kick(entt::entity pitch, entt::entity ball, glm::vec3 target, float speed, bool canScore);

	void DoTask(entt::entity pitch, entt::entity villager, VillagerStates role, uint8_t task);
	void GoToBall(entt::entity pitch, entt::entity villager, VillagerStates role);
	void Pass(entt::entity pitch, entt::entity villager, VillagerStates role);
	void RunForPass(entt::entity pitch, entt::entity villager);
	void IdleOutfield(entt::entity pitch, entt::entity villager);
	void GoalkeeperLook(entt::entity pitch, entt::entity villager);
	[[nodiscard]] bool Passes(entt::entity pitch, entt::entity villager, football_rules::Test test);
	[[nodiscard]] float Priority(entt::entity pitch, entt::entity villager, football_rules::Role role, uint8_t task);

	bool _on {false};
	std::optional<std::vector<GoalBox>> _goals;
	/// The match of only one pitch moves on in each game turn: the first pitch that the turn reaches
	std::optional<uint32_t> _lastMatchTurn;
};

} // namespace openblack::ecs::systems
