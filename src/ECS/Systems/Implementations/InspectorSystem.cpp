/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "InspectorSystem.h"

#include <cstdlib>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include <SDL_events.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Camera/Camera.h"
#include "Camera/CameraModel.h"
#include "Common/DeveloperToolsGate.h"
#include "Common/PlayerProfiles.h"
#include "Common/RandomNumberManager.h"
#include "Debug/TestbedScenarioRegistry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/FightTranscriptSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/OwnReportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Input/GameActionMapInterface.h"
#include "Input/InjectedInput.h"
#include "Input/InputDeviceInterface.h"
#include "Inspector/CameraControl.h"
#include "Inspector/ComponentReflection.h"
#include "Inspector/FightAutopilot.h"
#include "Inspector/GameControls.h"
#include "Inspector/GameInput.h"
#include "Inspector/GameProviders.h"
#include "Inspector/GameSeamInterface.h"
#include "Inspector/GameWorldEdit.h"
#include "Inspector/InputControl.h"
#include "Inspector/RunControl.h"
#include "Inspector/SimRecorder.h"
#include "Inspector/StartupBoxInput.h"
#include "Locator.h"
#include "Simulation/TurnBody.h"

// The build's configuration, given by the build files
#if !defined(OPENBLACK_BUILD_TYPE)
#define OPENBLACK_BUILD_TYPE ""
#endif

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{

/// The game's clock and the testbed's scenarios, through the locator
// The inspector's seeded date is the game's own
static_assert(inspector::GameProvider::k_SeededDate == TimeSystemInterface::k_DeterministicDate);

class GameRunTarget final: public inspector::RunTargetInterface
{
public:
	/// With no seam, no scenario loads
	explicit GameRunTarget(inspector::GameSeamInterface* seam)
	    : _seam(seam)
	{
	}
	[[nodiscard]] inspector::Json GraphicsDevice() const override
	{
		return _seam != nullptr ? _seam->GraphicsDevice() : inspector::Json(nullptr);
	}
	bool RestoreGraphicsDevice(bool lose) override { return _seam != nullptr && _seam->RestoreGraphicsDevice(lose); }

	[[nodiscard]] std::string_view EditionId() const override
	{
		return edition::Id(Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base);
	}
	[[nodiscard]] bool IsPaused() const override { return Locator::time::has_value() && Locator::time::value().IsPaused(); }
	void SetPaused(bool paused) override
	{
		if (Locator::time::has_value())
		{
			Locator::time::value().SetPaused(paused);
		}
	}
	/// The whole turns: a step of turns ends after the end of a turn that waits to continue
	[[nodiscard]] uint32_t GetTurn() const override { return simulation::WholeTurns(); }
	[[nodiscard]] float GetSpeed() const override
	{
		return Locator::time::has_value() ? Locator::time::value().GetSpeed() : 1.0f;
	}
	void SetSpeed(float speed) override
	{
		if (Locator::time::has_value())
		{
			Locator::time::value().SetSpeed(speed);
		}
	}
	void SetFixedFrameTime(std::optional<uint32_t> milliseconds) override
	{
		if (Locator::time::has_value())
		{
			Locator::time::value().SetFixedFrameTime(
			    milliseconds.has_value() ? std::optional(std::chrono::milliseconds(*milliseconds)) : std::nullopt);
		}
	}
	[[nodiscard]] uint32_t GetSeed() const override
	{
		return Locator::rng::has_value() ? Locator::rng::value().GetRunSeed() : 0;
	}
	void SetSeed(uint32_t seed, std::optional<int64_t> date) override
	{
		if (Locator::rng::has_value())
		{
			Locator::rng::value().SetRunSeed(seed);
		}
		if (Locator::time::has_value())
		{
			Locator::time::value().RestartClock(date);
		}
		// The mouse that the view report gives does not follow the system in a seeded run
		if (Locator::ownReportSystem::has_value())
		{
			Locator::ownReportSystem::value().PinSystemMouse(platform_mouse::k_DeterministicRunMouse);
		}
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Inspector: seeded run, seed {}{}", seed,
		                   date.has_value() ? ", date pinned" : ", wall clock");
	}
	[[nodiscard]] std::optional<int64_t> GetPinnedDate() const override
	{
		return Locator::time::has_value() ? Locator::time::value().GetPinnedDate() : std::nullopt;
	}
	[[nodiscard]] uint32_t GetTicks() const override
	{
		return Locator::time::has_value() ? Locator::time::value().GetTicks() : 0;
	}
	[[nodiscard]] std::optional<uint32_t> GetFixedFrameTime() const override
	{
		if (!Locator::time::has_value())
		{
			return std::nullopt;
		}
		const auto fixed = Locator::time::value().GetFixedFrameTime();
		return fixed.has_value()
		           ? std::optional(static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(*fixed).count()))
		           : std::nullopt;
	}
	[[nodiscard]] inspector::Json InputLock() const override { return inspector::InputLockState(); }
	bool LoadScenario(std::string_view id) override
	{
		if (_seam == nullptr || testbed_scenarios::Find(id) == nullptr)
		{
			return false;
		}
		return _seam->RequestScenario(id);
	}
	[[nodiscard]] inspector::Json ScenarioChecks() const override
	{
		const auto report = _seam != nullptr ? _seam->GetScenarioChecks() : std::nullopt;
		if (!report.has_value())
		{
			return nullptr;
		}
		return {{"scenario", report->scenario},
		        {"verdict", std::string(testbed_scenarios::checks::Name(report->verdict))},
		        {"lines", report->lines}};
	}
	[[nodiscard]] std::vector<inspector::ScenarioSummary> Scenarios() const override
	{
		std::vector<inspector::ScenarioSummary> summaries;
		for (const auto& scenario : testbed_scenarios::All())
		{
			summaries.push_back({
			    .id = std::string(scenario.id),
			    .name = std::string(scenario.name),
			    .facet = std::string(testbed_scenarios::Name(scenario.facet)),
			    .description = std::string(scenario.description),
			});
		}
		return summaries;
	}

private:
	inspector::GameSeamInterface* _seam;
};

} // namespace

InspectorSystem::InspectorSystem(std::unique_ptr<inspector::Server> server, std::unique_ptr<inspector::GameSeamInterface> seam)
    : _server(std::move(server))
    , _seam(std::move(seam))
    , _reflection(std::make_unique<entt::meta_ctx>())
    , _runTarget(std::make_unique<GameRunTarget>(_seam.get()))
    , _worldEdit(std::make_unique<inspector::GameWorldEdit>())
    , _inputTarget(std::make_unique<inspector::GameInput>())
    , _controls(std::make_unique<inspector::GameControlSet>(*_inputTarget, _seam.get()))
{
	// Points of the world are found on the screen through the view drawn, an override's while one is shown
	_inputTarget->SetCamera(_controls->camera);
	inspector::reflection::RegisterComponents(*_reflection);
	// A live network game refuses the queries that change the shared world, on a client and on the game server
	_inspector.SetNetworkGameLive([this]() { return _hostsNetworkGame || developer_tools::NetworkSessionLive(); });
	// An edit of the inspector sees only whole turns: a turn that waits between two players to continue ends first
	_inspector.SetBeforeWrite([]() {
		if (Locator::landSystem::has_value())
		{
			Locator::landSystem::value().FinishSplitTurn();
		}
	});
	_inspector.SetWriteLog([this](const inspector::Request& request, const inspector::QueryResult& answer) {
		if (answer.Ok())
		{
			// A thing that a tool made or moved shows in the next frame, also in a picture of a held run. The land's draw
			// list is made again for it, as for a cut of the camera.
			if (inspector::WriteChangesHeldView(request.query))
			{
				++_viewWrites;
				if (Locator::objectDrawListSystem::has_value() &&
				    Locator::objectDrawListSystem::value().GetSummary().rebuildsAsked == 0)
				{
					Locator::objectDrawListSystem::value().RequestRebuild(1);
				}
			}
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Inspector wrote: {} {}", request.query, inspector::Dump(request.params));
		}
		else
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Inspector refused: {} {}: {}", request.query,
			                   inspector::Dump(request.params), answer.error);
		}
	});

	_game = inspector::AddGameProviders(_inspector, *_reflection, *_runTarget, *_worldEdit, _controls->View());
	auto screenshots = std::make_unique<inspector::ScreenshotProvider>(_controls->screenshots, _controls->camera);
	_screenshots = screenshots.get();
	_inspector.Add(std::move(screenshots));
	auto sim = std::make_unique<inspector::SimProvider>(*_reflection);
	_sim = sim.get();
	_inspector.Add(std::move(sim));
	auto input = std::make_unique<inspector::InputProvider>(*_inputTarget);
	_input = input.get();
	_inspector.Add(std::move(input));
	// The fight autopilot fights for the player through the same input
	_autopilot = std::make_unique<inspector::FightAutopilot>(*_inputTarget);
	// A recording of the input also has the input of the autopilot
	_autopilot->SetRecorder(
	    [input = _input](uint64_t frame, const inspector::InputEvent& event) { input->Record(frame, event); });
	// The game's dialogs are clicked through the input's queue, behind any input asked for before
	_controls->gui->SetInputSender(
	    [input = _input](std::span<const inspector::InputEvent> events) { return input->Send(events); });

	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Inspector listening on 127.0.0.1:{}", _server->Port());

	// Tools find this game, among others running, by its file in the shared folder; looking for it with a ping doesn't
	// keep the player out
	_server->SetControlFilter(&inspector::Inspector::TakesControl);
	namespace discovery = inspector::discovery;
	const auto executable = discovery::ExecutablePath();
	// Builds live apart from their worktrees: the worktree is the one ob-build run names, else the one the game was
	// built from
#if defined(OPENBLACK_BUILT_SOURCE_DIR)
	const std::filesystem::path builtFrom = OPENBLACK_BUILT_SOURCE_DIR;
#else
	const std::filesystem::path builtFrom;
#endif
	auto worktree = discovery::GameWorktree(builtFrom, executable);
	const auto* fromEnvironment = std::getenv("OPENBLACK_WORKTREE");
	if (fromEnvironment != nullptr && *fromEnvironment != '\0')
	{
		worktree = std::filesystem::path(fromEnvironment);
	}
	discovery::GameRecord record {
	    .port = _server->Port(),
	    .pid = discovery::CurrentProcessId(),
	    .worktree = worktree.has_value() ? worktree->generic_string() : std::string(),
	    .executable = executable.generic_string(),
	    .buildType = OPENBLACK_BUILD_TYPE,
	    .land = _controls->levels.Current(),
	    .startTime =
	        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(),
	};
	_discovery = std::make_unique<discovery::DiscoveryFile>(discovery::DefaultFolder(), std::move(record));
	_inspector.SetIdentity(_discovery->Identity());
	if (_discovery->Written())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The inspector wrote its discovery file {}",
		                   player_profiles::PathForLog(_discovery->Path()));
	}
	else
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The inspector couldn't write its discovery file {}",
		                   player_profiles::PathForLog(_discovery->Path()));
	}
}

InspectorSystem::~InspectorSystem()
{
	StopLoadingHelper();
	WriteRecordedInput();
}

void InspectorSystem::RecordInputOnLoad(const std::filesystem::path& path)
{
	_recordInputTo = path;
	_recordInputOnLoad = true;
}

void InspectorSystem::WriteRecordedInput()
{
	if (!_recordInputTo.has_value() || _input == nullptr)
	{
		return;
	}
	std::ofstream file(*_recordInputTo, std::ios::binary | std::ios::trunc);
	if (!file.is_open())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The recorded input does not write to {}", _recordInputTo->string());
		return;
	}
	// One event a line, as the files of tools/sim/hand_inputs keep them
	const auto events = _input->StopRecording();
	file << "[\n";
	for (size_t i = 0; i < events.size(); ++i)
	{
		file << events[i].dump() << (i + 1 < events.size() ? ",\n" : "\n");
	}
	file << "]\n";
	_recordInputTo.reset();
}

void InspectorSystem::BeginLoading(std::string_view what)
{
	if (_loadingDepth++ > 0)
	{
		return;
	}
	{
		const std::scoped_lock lock(_loadingMutex);
		_loading = what;
	}
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Inspector: answering as loading {}", what);
	_stopLoadingHelper = false;
	_loadingHelper = std::thread([this] { AnswerWhileLoading(); });
}

void InspectorSystem::EndLoading()
{
	if (_loadingDepth == 0 || --_loadingDepth > 0)
	{
		return;
	}
	StopLoadingHelper();
	// A scenario asked for meanwhile is loaded next: the game goes on answering as loading until it is laid out
	RequestQueuedScenario();
	// The land has started, and none of its frames has run yet
	_game->Loaded();
	// A tool's camera stands where the recorded input expects it before the first frame of the land, once a land is there.
	// It takes the place of the start view: the flight of a new game to the player's temple does not start, so the pixels
	// of the input fall on the same things at any start.
	if (_cameraOnLoad.has_value() && Locator::terrainSystem::has_value() && Locator::terrainSystem::value().IsLoaded())
	{
		std::string error;
		const auto now = _controls->camera.State();
		const auto pose =
		    now.has_value() ? inspector::ResolveCameraPose(*_cameraOnLoad, *now, _controls->camera, error) : std::nullopt;
		if (pose.has_value())
		{
			error = _controls->camera.Set(*pose);
		}
		if (error.empty() && pose.has_value() && Locator::camera::has_value())
		{
			Locator::camera::value().GetModel().StopFlight();
		}
		if (!error.empty() || !now.has_value())
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The camera of the recorded input is not put: {}", error);
		}
		_cameraOnLoad.reset();
	}
	// A tool's recording of the input starts at the same frame as a replay would
	if (_recordInputOnLoad)
	{
		_input->StartRecording();
		_recordInputOnLoad = false;
	}
	// A tool's recorded input starts at the first frame of the land
	if (_replayOnLoad.has_value())
	{
		std::string error;
		if (!_input->Replay(*_replayOnLoad, inspector::InputEvent::Timing::Mouse, error).has_value())
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The recorded input does not replay: {}", error);
		}
		_replayOnLoad.reset();
	}
}

void InspectorSystem::AnswerWhileLoading()
{
	constexpr auto k_Interval = std::chrono::milliseconds(20);
	while (!_stopLoadingHelper)
	{
		std::string loading;
		{
			const std::scoped_lock lock(_loadingMutex);
			loading = _loading;
		}
		// Only what reads nothing of the game is answered here; the game's own frames answer the rest once loaded
		_server->Poll([this, &loading](std::string_view line) {
			return _inspector.HandleWhileLoading(
			    line, loading, [this](const inspector::Request& request) { return QueueWhileLoading(request); });
		});
		std::unique_lock lock(_stopMutex);
		_stopSignal.wait_for(lock, k_Interval, [this] { return _stopLoadingHelper.load(); });
	}
}

void InspectorSystem::StopLoadingHelper()
{
	{
		const std::scoped_lock lock(_stopMutex);
		_stopLoadingHelper = true;
	}
	_stopSignal.notify_all();
	if (_loadingHelper.joinable())
	{
		_loadingHelper.join();
	}
}

std::optional<inspector::QueryResult> InspectorSystem::QueueWhileLoading(const inspector::Request& request)
{
	// The box before the first land shows while the game answers as loading: its keys and letters go to it at once
	if (_startupBoxShown && (request.query == "input.text" || request.query == "input.key"))
	{
		return SendToStartupBox(request);
	}
	if (request.query != "game.scenario")
	{
		return std::nullopt;
	}
	const auto id = request.params.is_object() && request.params.contains("id") && request.params["id"].is_string()
	                    ? request.params["id"].get<std::string>()
	                    : std::string();
	if (testbed_scenarios::Find(id) == nullptr)
	{
		return inspector::QueryResult::Error("no scenario " + id + "; ask game.scenarios for them");
	}
	{
		const std::scoped_lock lock(_loadingMutex);
		_queuedScenario = id;
	}
	return inspector::QueryResult::Value({{"loading", id}, {"queued", true}});
}

inspector::QueryResult InspectorSystem::SendToStartupBox(const inspector::Request& request)
{
	auto made = inspector::startup_box::FromRequest(request.query, request.params);
	if (const auto* error = std::get_if<std::string>(&made); error != nullptr)
	{
		return inspector::QueryResult::Error(*error);
	}
	auto& device = input::Device();
	const auto& inputs = std::get<std::vector<inspector::startup_box::Input>>(made);
	// The names are checked before any input goes, so that a wrong name sends nothing
	for (const auto& each : inputs)
	{
		if (const auto* key = std::get_if<inspector::startup_box::Key>(&each);
		    key != nullptr && device.ScancodeFromName(key->name) == SDL_SCANCODE_UNKNOWN)
		{
			return inspector::QueryResult::Error("no key " + key->name +
			                                     R"(; keys go by SDL's names, as "Return", "Backspace" or "A")");
		}
	}
	// The SDL event queue takes events from any thread. The box reads them in its own loop.
	for (const auto& each : inputs)
	{
		SDL_Event event {};
		if (const auto* key = std::get_if<inspector::startup_box::Key>(&each); key != nullptr)
		{
			const auto scancode = device.ScancodeFromName(key->name);
			event.type = key->down ? SDL_KEYDOWN : SDL_KEYUP;
			event.key.state = key->down ? SDL_PRESSED : SDL_RELEASED;
			event.key.keysym.scancode = scancode;
			event.key.keysym.sym = device.KeyFromScancode(scancode);
		}
		else
		{
			const auto& text = std::get<inspector::startup_box::Text>(each).text;
			event.type = SDL_TEXTINPUT;
			std::ranges::copy(text, event.text.text);
		}
		input::MarkInjected(event);
		device.PushEvent(event);
	}
	inspector::Json answer = {{"to", "startup box"}, {"events", inputs.size()}};
	// The answer does not repeat the letters, which can be a password
	if (request.query == "input.key")
	{
		answer["key"] = inspector::StringMember(request.params, "key").value_or("");
	}
	return inspector::QueryResult::Value(std::move(answer));
}

void InspectorSystem::RequestQueuedScenario()
{
	std::optional<std::string> id;
	{
		const std::scoped_lock lock(_loadingMutex);
		id = std::exchange(_queuedScenario, std::nullopt);
	}
	if (id.has_value())
	{
		// As the query would have been answered had the game been ready
		const auto line = inspector::Json {{"query", "game.scenario"}, {"params", {{"id", *id}}}}.dump();
		static_cast<void>(_inspector.Handle(line));
	}
}

void InspectorSystem::Service()
{
	AnswerRequests();
	DoFrameWork();
}

void InspectorSystem::ServiceHeld()
{
	AnswerRequests();
	// While the tool holds the run, the frame does not count, and the inspector makes no input or record of the frame
	if (_game->HoldsFrame())
	{
		return;
	}
	DoFrameWork();
}

void InspectorSystem::AnswerRequests()
{
	// The player's input is kept out while a client is connected (and a moment after), as the lock's mode says
	const auto now = std::chrono::steady_clock::now();
	const auto seconds = std::chrono::duration<float>(now - _lastService).count();
	_lastService = now;
	// The camera shown elsewhere last frame (an override, a picture's) gets its own state back before anything moves it
	_controls->camera.Unpin();
	// A scenario asked for is loading from the moment it is asked until its things are laid out: the frames before the
	// scenarios' window starts it answer as loading too, so that nothing reads the testbed without them
	const auto pendingId = _seam != nullptr ? _seam->GetPendingScenario() : std::nullopt;
	const auto pending = pendingId.has_value() ? std::optional<std::string_view>(*pendingId) : std::nullopt;
	if (const auto loading = inspector::ScenarioLoading(pending); loading.has_value())
	{
		_server->Poll([this, &loading](std::string_view line) {
			return _inspector.HandleWhileLoading(
			    line, *loading, [this](const inspector::Request& request) { return QueueWhileLoading(request); });
		});
		// A scenario asked for over the one loading replaces it
		RequestQueuedScenario();
	}
	else
	{
		// A request answered here may load a land, while the loading helper answers the others
		_server->Poll([this](std::string_view line) {
			auto answer = _inspector.Handle(line);
			// The letters of input.text can be a password: the log does not keep the request
			SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Inspector: {} -> {} bytes",
			                    line.find("\"input.text\"") == std::string_view::npos ? line : "input.text", answer.size());
			return answer;
		});
	}
	if (Locator::gameActionSystem::has_value())
	{
		// Only a client driving this game keeps the player out: tools pinging it to find it don't
		Locator::gameActionSystem::value().UpdateInputLock(_server->ControllingClientCount() > 0, seconds);
	}
	// Tools listing the running games see the land each is on
	const auto land = _controls->levels.Current();
	if (land != _discovery->Record().land)
	{
		_discovery->SetLand(land);
		_inspector.SetIdentity(_discovery->Identity());
	}
}

void InspectorSystem::DoFrameWork()
{
	// A frame that only draws a picture while the run holds after a fixed step must not change what the next stepped
	// frame shows. The input that is due then waits for that frame.
	const bool onlyDraws = _game->HoldsFixedStep();
	_game->Frame();
	// The fight transcript stamps its records with this frame and the game time so far
	if (Locator::fightTranscript::has_value())
	{
		const auto gameMs =
		    Locator::time::has_value() ? static_cast<float>(Locator::time::value().GetFrameGameTime().count()) : 0.0f;
		Locator::fightTranscript::value().Frame(_game->FrameNumber(), gameMs);
	}
	// The run record writes its record of the turns before this frame
	_sim->Frame(_game->FrameNumber());
	if (!onlyDraws)
	{
		// The fight autopilot gives its input for this frame before the game reads its input
		_autopilot->Frame(_game->FrameNumber());
		// The input due this frame is made before the game reads its input
		_input->Frame(_game->FrameNumber());
	}
	// The pictures due this frame are asked for before it is drawn
	_screenshots->Frame(_game->FrameNumber());
}

void InspectorSystem::PlaceCamera()
{
	inspector::ShowCameraForDrawing(_controls->camera, *_screenshots);
	// The game shows the camera two times in each frame. Look for a change of the camera only at the first time.
	const auto frame = _game->FrameNumber();
	if (_cutsCheckedAt == frame)
	{
		return;
	}
	_cutsCheckedAt = frame;
	std::optional<inspector::CameraPose> shown;
	if (_controls->camera.Pinned())
	{
		if (const auto state = _controls->camera.State(); state.has_value())
		{
			shown = inspector::CameraPose {.origin = state->origin, .focus = state->focus};
		}
	}
	// When the view changes to a different camera, ask for a rebuild of the land's draw list, as a script's camera does.
	// A request from the game also rebuilds the list on this frame, so do not replace it.
	if (_shownCameraCuts.Next(shown) && Locator::objectDrawListSystem::has_value())
	{
		auto& drawList = Locator::objectDrawListSystem::value();
		if (drawList.GetSummary().rebuildsAsked == 0)
		{
			drawList.RequestRebuild(1);
		}
	}
}

void InspectorSystem::GiveCameraBack()
{
	_controls->camera.Unpin();
}

void InspectorSystem::ShowOverrideToPointer()
{
	// Given back by GiveCameraBack
	static_cast<void>(inspector::ShowOverrideToPointer(_controls->camera));
}

fight_autopilot::AutopilotInterface* InspectorSystem::GetFightAutopilot()
{
	return _autopilot.get();
}

uint16_t InspectorSystem::GetPort() const
{
	return _server->Port();
}

void InspectorSystem::AddProvider(std::unique_ptr<inspector::ProviderInterface> provider)
{
	_inspector.Add(std::move(provider));
}

void InspectorSystem::RemoveProvider(std::string_view name)
{
	_inspector.Remove(name);
}

void InspectorSystem::SetHostsNetworkGame(bool hosts)
{
	_hostsNetworkGame = hosts;
}

std::optional<std::string> InspectorSystem::StartSimRecord(const std::filesystem::path& path, uint32_t every,
                                                           const std::optional<std::filesystem::path>& limits,
                                                           sim_run::HashDetail hashParts, uint32_t fieldsEvery)
{
	_sim->SetHashParts(hashParts);
	_sim->SetFieldsEvery(fieldsEvery);
	return _sim->StartRecord(path, every, limits);
}

std::optional<std::string> InspectorSystem::ReplayOnLoad(const std::filesystem::path& path)
{
	std::ifstream file(path);
	if (!file.is_open())
	{
		return "the file of the recorded input does not open: " + path.string();
	}
	auto events = inspector::Json::parse(file, nullptr, false);
	// The object form keeps the list in "events", and can put the camera first
	if (events.is_object())
	{
		if (const auto camera = events.find("camera"); camera != events.end() && camera->is_object())
		{
			_cameraOnLoad = *camera;
		}
		auto list = events.find("events") != events.end() ? events["events"] : inspector::Json();
		events = std::move(list);
	}
	if (events.is_discarded() || !events.is_array())
	{
		return "the file of the recorded input is not a list of {frame, event}: " + path.string();
	}
	_replayOnLoad = std::move(events);
	return std::nullopt;
}

bool InspectorSystem::InputWaits() const
{
	return _replayOnLoad.has_value() || (_input != nullptr && _input->Timeline().Pending() != 0);
}

bool InspectorSystem::HoldsRun() const
{
	return _game != nullptr && _game->HoldsRun();
}

bool InspectorSystem::HoldsFixedStep() const
{
	return _game != nullptr && _game->HoldsFixedStep();
}

bool InspectorSystem::HoldsFixedStepAtService() const
{
	return _game != nullptr && _game->HoldsFixedStepAtFrame();
}

bool InspectorSystem::RunsFixedStep() const
{
	return _game != nullptr && _game->RunsFixedStep();
}

bool InspectorSystem::PictureWaits() const
{
	return _screenshots != nullptr && _screenshots->WaitsForFrames();
}

void InspectorSystem::PauseOnLoad(bool pause)
{
	_game->SetPauseOnLoad(pause);
}
