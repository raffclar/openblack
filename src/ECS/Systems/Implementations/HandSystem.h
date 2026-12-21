/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>

#include <optional>

#include <entt/entity/entity.hpp>

#include "Commands/PlayerCommands.h"
#include "ECS/Components/HandMorph.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "Hand/HandTrace.h"
#include "Hand/OwnHandReport.h"
#include "Hand/ThrowLead.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::ecs::systems
{

class HandSystem final: public HandSystemInterface
{
public:
	bool Initialize() noexcept override;
	void FindAfterLoad() override;
	[[nodiscard]] std::array<entt::entity, static_cast<size_t>(Side::_Count)> GetPlayerHands() const noexcept override;
	[[nodiscard]] std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetPlayerHandPositions() const noexcept override;
	[[nodiscard]] std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetHandPositionsOf(PlayerNames player) const noexcept override;
	[[nodiscard]] std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetOwnHandPositions() const noexcept override;
	void UpdateAlignmentMorph(std::optional<map_coords::MapCoords> picked, bool holdPoint) override;
	void KeepLooksForNextLand() override;
	void ForgetKeptLooks() override { _keptLooks.reset(); }
	[[nodiscard]] std::optional<glm::vec3> GetDrawnHandPosition() const noexcept override;
	[[nodiscard]] std::optional<std::array<entt::entity, static_cast<size_t>(Side::_Count)>>
	GetHandsOf(PlayerNames player) const noexcept override;
	std::array<entt::entity, static_cast<size_t>(Side::_Count)> MakeHandsOf(PlayerNames player) override;
	bool RemoveHandsOf(PlayerNames player) override;
	void LinkHandsOf(entt::entity playerEntity) override;
	void StartAtCitadel(PlayerNames owner, const glm::vec3& point) override;
	void ReportSent(const player_commands::HandReport& report) override;
	[[nodiscard]] uint32_t GetReportLatencyMs() const noexcept override { return _reportLatency.Milliseconds(); }
	void FixReportLatency(std::optional<uint32_t> latencyMs) override { _reportLatency.Fix(latencyMs); }
	void SetOwnPlayer(PlayerNames player) override { _ownPlayer = player; }
	void ClearOwnPlayer() override { _ownPlayer.reset(); }
	[[nodiscard]] PlayerNames GetOwnPlayer() const noexcept override { return _ownPlayer.value_or(PlayerNames::PLAYER_ONE); }
	[[nodiscard]] bool IsOwnPlayer(PlayerNames player) const noexcept override { return _ownPlayer == player; }
	[[nodiscard]] std::optional<ReportedCamera> GetReportedCamera(PlayerNames player) const noexcept override;
	[[nodiscard]] std::optional<glm::vec3> GetReportedPointUnderCursor(PlayerNames player) const noexcept override;
	void Report(PlayerNames player, const player_commands::HandReport& report) override;
	void ReportMind(PlayerNames player, const player_commands::HandReport& report, std::optional<glm::vec3> stepStart) override;
	void ReportPick(PlayerNames player, entt::entity object) override;
	void ReportView(PlayerNames player, const player_commands::ViewReport& report) override;
	[[nodiscard]] std::optional<ReportedView> GetReportedView(PlayerNames player) const noexcept override;
	[[nodiscard]] std::optional<ReportedPointer> AskForPointer(PlayerNames player) override;
	[[nodiscard]] bool PointerAsked(PlayerNames player) const noexcept override;
	[[nodiscard]] entt::entity GetReportedPickOf(PlayerNames player) const noexcept override;
	void ProcessTurn() override;
	void MarkOwnSend() override;
	void MarkSendDone(PlayerNames player, uint32_t turn) override;
	[[nodiscard]] bool OwnSendWaits() const noexcept override;
	void EndInterfaceLock(PlayerNames player) override;
	void EndOwnInterfaceLock() override;
	[[nodiscard]] hand_send_wait::OwnAction GetOwnAction() const override;
	[[nodiscard]] uint32_t GetHandStillTurnsOf(PlayerNames player) const noexcept override;
	[[nodiscard]] hand_trace::HandTrace* GetTrace() noexcept override { return &_trace; }
	[[nodiscard]] hand_report::OwnReporter* GetOwnReporter() noexcept override { return &_ownReporter; }

private:
	/// None on the game server and on an observer's computer
	std::optional<PlayerNames> _ownPlayer {PlayerNames::PLAYER_ONE};
	/// The latency of the reports of this computer's hand. It is not part of the world.
	hand_grab::throw_lead::ReportLatency _reportLatency;
	hand_trace::HandTrace _trace;
	/// What this computer last sent of its hand. It is not part of the world.
	hand_report::OwnReporter _ownReporter;
	/// The look of the hands of this computer, kept from the last land until the hands of the next land take it. It is
	/// not part of the world.
	std::optional<ecs::components::HandMorph> _keptLooks;
};
} // namespace openblack::ecs::systems
