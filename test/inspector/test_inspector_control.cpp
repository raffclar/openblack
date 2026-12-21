/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <Inspector.h>
#include <Inspector/CameraControl.h>
#include <Inspector/GuiControl.h>
#include <Inspector/InputControl.h>
#include <Inspector/LevelControl.h>
#include <Inspector/RunControl.h>
#include <Inspector/ScriptControl.h>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

using namespace openblack::inspector;

namespace
{

Json Ask(Inspector& inspector, const std::string& line)
{
	const auto decoded = DecodeRequest(line);
	const auto answer = inspector.Answer(std::get<Request>(decoded));
	EXPECT_TRUE(answer.Ok()) << line << ": " << answer.error;
	return answer.value;
}

std::string Refused(Inspector& inspector, const std::string& line)
{
	const auto decoded = DecodeRequest(line);
	return inspector.Answer(std::get<Request>(decoded)).error;
}

/// A camera on flat land at height 10, which a path may hold
class FakeCamera final: public CameraControlInterface
{
public:
	[[nodiscard]] std::optional<CameraState> State() const override
	{
		const auto forward = glm::normalize(pose.focus - pose.origin);
		auto focus = pose.focus;
		// As the game's camera reads it back: where the middle of the view meets the land
		if (focusOnLand && forward.y < 0.0f)
		{
			focus = pose.origin + forward * ((10.0f - pose.origin.y) / forward.y);
		}
		return CameraState {.origin = pose.origin,
		                    .focus = focus,
		                    .forward = forward,
		                    .model = scriptHolds ? "script" : "world",
		                    .heldByPath = held,
		                    .heldByScript = scriptHolds};
	}
	std::string Set(const CameraPose& to) override
	{
		if (held)
		{
			return "held";
		}
		pose = to;
		++sets;
		return {};
	}
	std::string Fly(const CameraPose& to) override
	{
		flewTo = to;
		return {};
	}
	/// Shown there this frame: what the camera holds itself is kept aside, as the game's camera keeps its movement
	std::string Pin(const CameraPose& to) override
	{
		if (!own.has_value())
		{
			own = pose;
		}
		pose = to;
		// A camera that keeps itself above a height, which a picture asked for lower never gets
		pose.origin.y = std::max(pose.origin.y, lowest);
		++sets;
		++pins;
		return {};
	}
	void Unpin() override
	{
		if (own.has_value())
		{
			pose = *own;
		}
		own.reset();
	}
	[[nodiscard]] bool Pinned() const override { return own.has_value(); }
	void SetOverride(std::optional<CameraPose> to) override { overridden = to; }
	/// A frame's update: the camera moves itself somewhere, then the inspector puts a picture's camera back
	void PlaceCameraLikeTheGame(ScreenshotProvider& provider)
	{
		pose = {.origin = {0.0f, 100.0f, -100.0f}, .focus = {0.0f, 0.0f, 0.0f}};
		provider.PlaceCamera();
	}
	[[nodiscard]] std::optional<CameraPose> Override() const override { return overridden; }
	[[nodiscard]] float GroundHeight(glm::vec2 /*point*/) const override { return 10.0f; }
	[[nodiscard]] std::optional<glm::vec3> EntityPosition(uint32_t id) const override
	{
		return id == 7 ? std::optional(walker) : std::nullopt;
	}
	[[nodiscard]] std::optional<CameraKeepers> Keepers(const CameraPose& /*pose*/) const override { return keepers; }

	CameraPose pose {.origin = {0.0f, 100.0f, -100.0f}, .focus = {0.0f, 0.0f, 0.0f}};
	/// Entity 7, which may walk about
	glm::vec3 walker {50.0f, 10.0f, 50.0f};
	std::optional<CameraPose> flewTo;
	bool held {false};
	/// A script has taken the camera and moves it itself
	bool scriptHolds {false};
	bool focusOnLand {false};
	float lowest {-1000.0f};
	int sets {0};
	int pins {0};
	std::optional<CameraPose> own;
	std::optional<CameraPose> overridden;
	std::optional<CameraKeepers> keepers;
};

/// The world camera kept inside a fence round the square from 0 to 100 that a land's script set
CameraKeepers FencedWorldCamera()
{
	CameraKeepers keepers {.model = "world", .zoneFile = "Land1Choose.exc"};
	keepers.zones.fenceOn = true;
	keepers.zones.fence = {{0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 100.0f}, {0.0f, 0.0f, 100.0f}};
	return keepers;
}

bool Mentions(const std::vector<std::string>& warnings, std::string_view text)
{
	return std::ranges::any_of(warnings, [text](const auto& warning) { return warning.find(text) != std::string::npos; });
}

void ExpectNear(const Json& point, glm::vec3 expected)
{
	ASSERT_TRUE(point.is_array());
	EXPECT_NEAR(point[0].get<double>(), expected.x, 1e-3);
	EXPECT_NEAR(point[1].get<double>(), expected.y, 1e-3);
	EXPECT_NEAR(point[2].get<double>(), expected.z, 1e-3);
}

} // namespace

TEST(InspectorCamera, StateGivesItsAnglesAndDistance)
{
	FakeCamera camera;
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));
	const auto state = Ask(inspector, R"({"query": "camera.state"})");
	EXPECT_NEAR(state["yaw"].get<double>(), 0.0, 1e-4);
	EXPECT_NEAR(state["pitch"].get<double>(), 45.0, 1e-4);
	EXPECT_NEAR(state["distance"].get<double>(), std::sqrt(20000.0), 1e-3);
	EXPECT_EQ(state["model"], "world");
}

TEST(InspectorCamera, SetKeepsWhatIsntGiven)
{
	FakeCamera camera;
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));

	// A new focus on the land keeps the angles and distance
	Ask(inspector, R"({"query": "camera.set", "params": {"focus": [50, 20]}})");
	ExpectNear(Json::array({camera.pose.focus.x, camera.pose.focus.y, camera.pose.focus.z}), {50.0f, 10.0f, 20.0f});
	ExpectNear(Json::array({camera.pose.origin.x, camera.pose.origin.y, camera.pose.origin.z}), {50.0f, 110.0f, -80.0f});

	// Turning about the focus: looking along +x from 30 away, level
	const auto turned = Ask(inspector, R"({"query": "camera.set", "params": {"yaw": 90, "pitch": 0, "distance": 30}})");
	ExpectNear(turned["set_to"]["origin"], {20.0f, 10.0f, 20.0f});
	EXPECT_NEAR(turned["set_to"]["yaw"].get<double>(), 90.0, 1e-3);

	// A position alone keeps the way it looks
	Ask(inspector, R"({"query": "camera.set", "params": {"position": [0, 50, 0]}})");
	ExpectNear(Json::array({camera.pose.focus.x, camera.pose.focus.y, camera.pose.focus.z}), {30.0f, 50.0f, 0.0f});

	// Both
	Ask(inspector, R"({"query": "camera.set", "params": {"position": [1, 2, 3], "focus": [4, 5, 6]}})");
	ExpectNear(Json::array({camera.pose.origin.x, camera.pose.origin.y, camera.pose.origin.z}), {1.0f, 2.0f, 3.0f});

	EXPECT_FALSE(Refused(inspector, R"({"query": "camera.set", "params": {}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "camera.set", "params": {"position": [0, 0, 0], "yaw": 3}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "camera.set", "params": {"pitch": 95}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "camera.set", "params": {"position": [1, 2]}})").empty());
}

TEST(InspectorCamera, FlyGoesThroughTheFlightAndAPathRefusesASet)
{
	FakeCamera camera;
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));
	const auto flying = Ask(inspector, R"({"query": "camera.fly", "params": {"focus": [100, 0, 100], "distance": 50}})");
	ASSERT_TRUE(camera.flewTo.has_value());
	ExpectNear(flying["flying_to"]["focus"], {100.0f, 0.0f, 100.0f});
	EXPECT_EQ(camera.sets, 0);

	camera.held = true;
	EXPECT_EQ(Refused(inspector, R"({"query": "camera.set", "params": {"yaw": 10}})"),
	          "held; override: true shows the camera there over it");
}

// A script moving the camera itself would carry it off at once: a plain set, frame or flight is refused, saying so, and
// an override still shows the camera there over the script's
TEST(InspectorCamera, AScriptHoldingTheCameraRefusesAPlainSet)
{
	FakeCamera camera;
	camera.scriptHolds = true;
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));

	EXPECT_EQ(Refused(inspector, R"({"query": "camera.set", "params": {"focus": [50, 20], "yaw": 10}})"),
	          "a script holds the camera and moves it itself; override: true shows the camera there over it");
	EXPECT_EQ(Refused(inspector, R"({"query": "camera.frame", "params": {"id": 7, "distance": 20}})"),
	          "a script holds the camera and moves it itself; override: true shows the camera there over it");
	EXPECT_EQ(Refused(inspector, R"({"query": "camera.fly", "params": {"focus": [100, 0, 100]}})"),
	          "a script holds the camera and moves it itself");
	EXPECT_EQ(camera.sets, 0);
	EXPECT_FALSE(camera.flewTo.has_value());

	const auto state = Ask(inspector, R"({"query": "camera.state"})");
	EXPECT_EQ(state["held_by_script"], true);
	EXPECT_EQ(state["model"], "script");

	Ask(inspector, R"({"query": "camera.set", "params": {"position": [1, 2, 3], "focus": [4, 5, 6], "override": true}})");
	ASSERT_TRUE(camera.overridden.has_value());
	EXPECT_EQ(camera.overridden->origin, glm::vec3(1.0f, 2.0f, 3.0f));
}

// What keeps the camera from staying where it is put: the camera fence and height limit the land's script set, which the
// world camera keeps to every frame, or another camera that moves it itself
TEST(InspectorCamera, WarningsSayWhatWillMoveTheCameraOn)
{
	const CameraPose inside {.origin = {50.0f, 40.0f, 50.0f}, .focus = {60.0f, 0.0f, 60.0f}};
	const CameraPose outside {.origin = {300.0f, 40.0f, 300.0f}, .focus = {310.0f, 0.0f, 310.0f}};
	auto keepers = FencedWorldCamera();
	EXPECT_TRUE(CameraSetWarnings(inside, keepers).empty());
	const auto fenced = CameraSetWarnings(outside, keepers);
	ASSERT_EQ(fenced.size(), 1U);
	EXPECT_TRUE(Mentions(fenced, "camera fence"));
	EXPECT_TRUE(Mentions(fenced, "Land1Choose.exc"));
	EXPECT_TRUE(Mentions(fenced, "override: true"));

	keepers.zones.fenceOn = false;
	EXPECT_TRUE(CameraSetWarnings(outside, keepers).empty());

	keepers.zones.useMaxAltitude = true;
	keepers.zones.maxAltitude = 30.0f;
	EXPECT_TRUE(Mentions(CameraSetWarnings(inside, keepers), "height limit"));
	keepers.zones.exclusionsOn = false;
	EXPECT_TRUE(CameraSetWarnings(inside, keepers).empty());

	keepers.model = "creature";
	EXPECT_TRUE(Mentions(CameraSetWarnings(inside, keepers), "creature camera"));
	keepers.model = "editor";
	EXPECT_TRUE(CameraSetWarnings(outside, keepers).empty());
}

// A plain camera.set still moves the camera but warns when the land's fence will put it back; an override never warns
TEST(InspectorCamera, SetWarnsWhenTheFenceWillPutItBack)
{
	FakeCamera camera;
	camera.keepers = FencedWorldCamera();
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));
	const auto kept = Ask(inspector, R"({"query": "camera.set", "params": {"position": [50, 40, 50], "focus": [60, 0, 60]}})");
	ASSERT_TRUE(kept["warnings"].is_array());
	EXPECT_TRUE(kept["warnings"].empty());

	const auto pushed =
	    Ask(inspector, R"({"query": "camera.set", "params": {"position": [300, 40, 300], "focus": [310, 0, 310]}})");
	ASSERT_EQ(pushed["warnings"].size(), 1U);
	EXPECT_NE(pushed["warnings"][0].get<std::string>().find("camera fence"), std::string::npos);
	EXPECT_EQ(camera.sets, 2);

	const auto overridden =
	    Ask(inspector,
	        R"({"query": "camera.set", "params": {"position": [300, 40, 300], "focus": [310, 0, 310], "override": true}})");
	EXPECT_TRUE(overridden["warnings"].empty());
	EXPECT_EQ(camera.sets, 2);

	const auto framed = Ask(inspector, R"({"query": "camera.frame", "params": {"id": 7}})");
	ASSERT_TRUE(framed["warnings"].is_array());
}

TEST(InspectorCamera, AnglesRoundTrip)
{
	const CameraPose pose {.origin = {3.0f, 40.0f, -7.0f}, .focus = {20.0f, 5.0f, 9.0f}};
	const auto angles = AnglesOf(pose);
	const auto origin = OriginFor(pose.focus, angles);
	EXPECT_NEAR(origin.x, pose.origin.x, 1e-3);
	EXPECT_NEAR(origin.y, pose.origin.y, 1e-3);
	EXPECT_NEAR(origin.z, pose.origin.z, 1e-3);
}

TEST(InspectorCamera, ADifferentShownCameraAsksForTheDrawListAgain)
{
	ShownCameraCuts cuts;
	const CameraPose picture {.origin = {2485.0f, 70.0f, 2528.0f}, .focus = {2485.0f, 52.0f, 2550.0f}};
	const CameraPose other {.origin = {100.0f, 70.0f, 100.0f}, .focus = picture.focus};
	// The game's own camera on each frame is not a change
	EXPECT_FALSE(cuts.Next(std::nullopt));
	EXPECT_FALSE(cuts.Next(std::nullopt));
	// A picture's camera that comes, stays for its frames, then goes
	EXPECT_TRUE(cuts.Next(picture));
	EXPECT_FALSE(cuts.Next(picture));
	EXPECT_TRUE(cuts.Next(std::nullopt));
	// The next picture after the game's camera, then a different pose without a frame between them
	EXPECT_TRUE(cuts.Next(picture));
	EXPECT_TRUE(cuts.Next(other));
	EXPECT_FALSE(cuts.Next(other));
}

namespace
{

class FakeGui final: public GuiTargetInterface
{
public:
	[[nodiscard]] std::vector<WindowInfo> Windows() const override
	{
		return {{.name = "Moon", .kind = "debug", .open = moonOpen, .page = {}, .buttons = {}},
		        {.name = "menu", .kind = "game", .open = false, .page = "main", .buttons = {"Continue"}}};
	}
	std::string Open(std::string_view window) override
	{
		if (window != "Moon")
		{
			return "no window";
		}
		moonOpen = true;
		return {};
	}
	std::string Close(std::string_view /*window*/) override
	{
		moonOpen = false;
		return {};
	}
	std::string Press(std::string_view window, const std::vector<ButtonPathStep>& path) override
	{
		pressed = {std::string(window), path};
		return moonOpen ? std::string {} : "not open";
	}
	[[nodiscard]] OverlayInfo Overlays() const override { return overlays; }
	std::string SetOverlays(std::optional<bool> names, std::optional<bool> details) override
	{
		overlays.names = names.value_or(overlays.names);
		overlays.details = details.value_or(overlays.details);
		return {};
	}

	bool moonOpen {false};
	OverlayInfo overlays {.hiddenBy = {"cinema bars"}};
	std::pair<std::string, std::vector<ButtonPathStep>> pressed;
};

} // namespace

TEST(InspectorGui, WindowsOpenCloseAndPressByName)
{
	FakeGui gui;
	Inspector inspector;
	inspector.Add(MakeGuiProvider(gui));
	EXPECT_EQ(Ask(inspector, R"({"query": "gui.windows"})")["total"], 2);
	EXPECT_EQ(Ask(inspector, R"({"query": "gui.open", "params": {"window": "Moon"}})")["open"], true);
	EXPECT_FALSE(Refused(inspector, R"({"query": "gui.open", "params": {"window": "Nope"}})").empty());

	Ask(inspector, R"({"query": "gui.press", "params": {"window": "Moon", "button": "Remove", "path": ["Creatures", 3]}})");
	EXPECT_EQ(gui.pressed.first, "Moon");
	const std::vector<ButtonPathStep> expected {std::string("Creatures"), 3, std::string("Remove")};
	EXPECT_EQ(gui.pressed.second, expected);

	EXPECT_EQ(Ask(inspector, R"({"query": "gui.close", "params": {"window": "Moon"}})")["open"], false);
	EXPECT_FALSE(Refused(inspector, R"({"query": "gui.press", "params": {"window": "Moon", "button": "Go"}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "gui.press", "params": {"window": "Moon"}})").empty());
}

TEST(InspectorGui, VillagerOverlaysAreReadAndSetDirectly)
{
	FakeGui gui;
	Inspector inspector;
	inspector.Add(MakeGuiProvider(gui));
	const auto read = Ask(inspector, R"({"query": "gui.overlays"})");
	EXPECT_EQ(read["names"], false);
	EXPECT_EQ(read["details"], false);
	EXPECT_EQ(read["hidden_by"], Json::array({"cinema bars"}));

	// Only what is given changes
	const auto named = Ask(inspector, R"({"query": "gui.set_overlays", "params": {"names": true}})");
	EXPECT_EQ(named["names"], true);
	EXPECT_EQ(named["details"], false);
	const auto detailed = Ask(inspector, R"({"query": "gui.set_overlays", "params": {"details": true, "names": false}})");
	EXPECT_EQ(detailed["names"], false);
	EXPECT_EQ(detailed["details"], true);
	EXPECT_FALSE(Refused(inspector, R"({"query": "gui.set_overlays", "params": {}})").empty());
}

namespace
{

/// A script machine with two globals, a script and two natives: one that adds its two floats, one not written
class FakeScripts final: public ScriptTargetInterface
{
public:
	[[nodiscard]] bool Loaded() const override { return true; }
	[[nodiscard]] std::vector<ScriptInfo> Scripts() const override
	{
		return {{.name = "Land1Intro", .file = "Land1.txt", .type = "script", .parameters = 0}};
	}
	std::variant<uint32_t, std::string> Run(std::string_view name, const std::vector<ScriptValue>& args) override
	{
		if (name != "Land1Intro")
		{
			return std::string("no script");
		}
		runArgs = args;
		return uint32_t {7};
	}
	std::vector<ScriptValue> runArgs;
	std::string StopTask(uint32_t task) override { return task == 7 ? std::string {} : "no task"; }
	[[nodiscard]] std::vector<ScriptGlobal> Globals() const override
	{
		return {{.name = "Land1Stage", .value = stage}, {.name = "HasCreature", .value = hasCreature}};
	}
	std::string SetGlobal(size_t index, const ScriptValue& value) override
	{
		(index == 0 ? stage : hasCreature) = value;
		return {};
	}
	[[nodiscard]] std::vector<ScriptNative> Natives() const override
	{
		return {{.id = 4, .name = "ADD", .in = 2, .out = 1, .implemented = true},
		        {.id = 5, .name = "UNWRITTEN", .in = 0, .out = 0, .implemented = false},
		        // Takes a text's number, a time and a truth, as a script gives them
		        {.id = 6,
		         .name = "SAY",
		         .in = 3,
		         .out = 0,
		         .implemented = true,
		         .slots = {ScriptValue::Type::Int, ScriptValue::Type::Float, ScriptValue::Type::Boolean}},
		        // Takes a file's name, as SET_CAMERA_ZONE does
		        {.id = 8, .name = "ZONES", .in = 1, .out = 0, .implemented = true, .slots = {ScriptValue::Type::String}}};
	}
	std::variant<std::vector<ScriptValue>, std::string> CallNative(uint32_t id, const std::vector<ScriptValue>& args) override
	{
		called = id;
		given = args;
		if (id != 4)
		{
			return std::vector<ScriptValue> {};
		}
		return std::vector<ScriptValue> {{.type = ScriptValue::Type::Float, .number = args[0].number + args[1].number}};
	}

	ScriptValue stage {.type = ScriptValue::Type::Float, .number = 2.0f};
	ScriptValue hasCreature {.type = ScriptValue::Type::Boolean, .boolean = false};
	uint32_t called {0};
	std::vector<ScriptValue> given;
};

} // namespace

TEST(InspectorScripts, GlobalIndexFindsAnElementOfAnArray)
{
	const auto value = ScriptValue {.type = ScriptValue::Type::Float};
	const std::vector<ScriptGlobal> globals {{.name = "Stage", .value = value},
	                                         {.name = "Plinths", .value = value},
	                                         {.name = "LHVMA", .value = value},
	                                         {.name = "LHVMA", .value = value},
	                                         {.name = "Next", .value = value}};
	EXPECT_EQ(GlobalIndex(globals, "Stage"), 0u);
	EXPECT_EQ(GlobalIndex(globals, "Plinths"), 1u);
	EXPECT_EQ(GlobalIndex(globals, "Plinths[0]"), 1u);
	EXPECT_EQ(GlobalIndex(globals, "Plinths[2]"), 3u);
	// An element past the end of the array, a global that is not an array and a bad number find nothing
	EXPECT_FALSE(GlobalIndex(globals, "Plinths[3]").has_value());
	EXPECT_FALSE(GlobalIndex(globals, "Stage[1]").has_value());
	EXPECT_FALSE(GlobalIndex(globals, "Plinths[x]").has_value());
	EXPECT_FALSE(GlobalIndex(globals, "Missing").has_value());
}

TEST(InspectorScripts, RunGlobalsAndNatives)
{
	FakeScripts scripts;
	auto provider = std::make_unique<FunctionProvider>("script");
	AddScriptControls(*provider, scripts);
	Inspector inspector;
	inspector.Add(std::move(provider));

	EXPECT_EQ(Ask(inspector, R"({"query": "script.scripts", "params": {"name": "land1.TXT"}})")["total"], 1);
	EXPECT_EQ(Ask(inspector, R"({"query": "script.run", "params": {"name": "Land1Intro"}})")["task"], 7);
	EXPECT_FALSE(Refused(inspector, R"({"query": "script.run", "params": {"name": "Nope"}})").empty());
	EXPECT_TRUE(scripts.runArgs.empty());
	// The parameters reach the script in order
	EXPECT_EQ(
	    Ask(inspector, R"({"query": "script.run", "params": {"name": "Land1Intro", "args": [3, {"object": 12}]}})")["task"], 7);
	ASSERT_EQ(scripts.runArgs.size(), 2u);
	EXPECT_FLOAT_EQ(scripts.runArgs[0].number, 3.0f);
	EXPECT_EQ(scripts.runArgs[1].type, ScriptValue::Type::Object);
	EXPECT_EQ(scripts.runArgs[1].object, 12u);
	EXPECT_EQ(Ask(inspector, R"({"query": "script.stop", "params": {"task": 7}})")["stopped"], 7);

	const auto globals = Ask(inspector, R"({"query": "script.globals", "params": {"name": "land1"}})");
	ASSERT_EQ(globals["total"], 1);
	EXPECT_EQ(globals["items"][0]["type"], "float");
	EXPECT_EQ(Ask(inspector, R"({"query": "script.set_global", "params": {"name": "Land1Stage", "value": 5}})")["value"], 5.0);
	EXPECT_FLOAT_EQ(scripts.stage.number, 5.0f);
	// A global keeps its type
	EXPECT_FALSE(
	    Refused(inspector, R"({"query": "script.set_global", "params": {"name": "HasCreature", "value": 1}})").empty());
	Ask(inspector, R"({"query": "script.set_global", "params": {"name": "HasCreature", "value": true}})");
	EXPECT_TRUE(scripts.hasCreature.boolean);
	// A number written as text, as some tools send one, is the number: no global is text
	Ask(inspector, R"({"query": "script.set_global", "params": {"name": "Land1Stage", "value": "7"}})");
	EXPECT_FLOAT_EQ(scripts.stage.number, 7.0f);
	EXPECT_FALSE(
	    Refused(inspector, R"({"query": "script.set_global", "params": {"name": "Land1Stage", "value": "seven"}})").empty());

	const auto added = Ask(inspector, R"({"query": "script.call", "params": {"native": "add", "args": [2, 3.5]}})");
	EXPECT_EQ(scripts.called, 4u);
	EXPECT_EQ(added["returned"][0]["value"], 5.5);
	EXPECT_FALSE(Refused(inspector, R"({"query": "script.call", "params": {"native": "ADD", "args": [1]}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "script.call", "params": {"native": 5}})").empty());
	EXPECT_EQ(Ask(inspector, R"({"query": "script.functions", "params": {"name": "ad"}})")["total"], 1);
}

// A number reaches a native as the type it takes, as a script's call puts it on the stack: an integer for an integer
// (a text's number read as a float's bits would be another number), a float for a float
TEST(InspectorScripts, ANativeIsGivenTheTypesItTakes)
{
	FakeScripts scripts;
	auto provider = std::make_unique<FunctionProvider>("script");
	AddScriptControls(*provider, scripts);
	Inspector inspector;
	inspector.Add(std::move(provider));

	Ask(inspector, R"({"query": "script.call", "params": {"native": "SAY", "args": [1203, 2, 1]}})");
	EXPECT_EQ(scripts.called, 6u);
	ASSERT_EQ(scripts.given.size(), 3u);
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::Int);
	EXPECT_EQ(scripts.given[0].integer, 1203);
	EXPECT_EQ(scripts.given[1].type, ScriptValue::Type::Float);
	EXPECT_FLOAT_EQ(scripts.given[1].number, 2.0f);
	EXPECT_EQ(scripts.given[2].type, ScriptValue::Type::Boolean);
	EXPECT_TRUE(scripts.given[2].boolean);

	// What can't be the slot's type is refused, naming the argument
	EXPECT_NE(Refused(inspector, R"({"query": "script.call", "params": {"native": "SAY", "args": [1.5, 2, true]}})")
	              .find("argument 1"),
	          std::string::npos);
	EXPECT_NE(
	    Refused(inspector, R"({"query": "script.call", "params": {"native": "SAY", "args": [3, 2, 5]}})").find("argument 3"),
	    std::string::npos);
	// {"int"} and {"float"} go as given, whatever the slot says: the explicit way past it
	Ask(inspector, R"({"query": "script.call", "params": {"native": "SAY", "args": [{"float": 1203}, {"int": 2}, true]}})");
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::Float);
	EXPECT_FLOAT_EQ(scripts.given[0].number, 1203.0f);
	EXPECT_EQ(scripts.given[1].type, ScriptValue::Type::Int);
	EXPECT_EQ(scripts.given[1].integer, 2);
	// A native whose types aren't known takes the values as given
	Ask(inspector, R"({"query": "script.call", "params": {"native": "ADD", "args": [2, 3]}})");
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::Float);
}

// raw pushes exactly the typed values given, past the count and types the table says: for a native that pops more
// than the language's table gives it (as the game's GET_ARENA does)
TEST(InspectorScripts, RawPushesExactlyTheValuesGiven)
{
	FakeScripts scripts;
	auto provider = std::make_unique<FunctionProvider>("script");
	AddScriptControls(*provider, scripts);
	Inspector inspector;
	inspector.Add(std::move(provider));

	// Four values for a native the table says takes three, in their own types
	Ask(inspector, R"({"query": "script.call", "params": {"native": "SAY", "raw": true,)"
	               R"( "args": [{"int": 1}, {"float": 2.5}, true, {"object": 9}]}})");
	EXPECT_EQ(scripts.called, 6u);
	ASSERT_EQ(scripts.given.size(), 4u);
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::Int);
	EXPECT_EQ(scripts.given[0].integer, 1);
	EXPECT_EQ(scripts.given[1].type, ScriptValue::Type::Float);
	EXPECT_FLOAT_EQ(scripts.given[1].number, 2.5f);
	EXPECT_EQ(scripts.given[2].type, ScriptValue::Type::Boolean);
	EXPECT_EQ(scripts.given[3].type, ScriptValue::Type::Object);
	EXPECT_EQ(scripts.given[3].object, 9u);
	// Its types aren't taken from the slots: the first slot's integer stays a float when given as one
	Ask(inspector, R"({"query": "script.call", "params": {"native": "SAY", "raw": true, "args": [{"float": 1203}]}})");
	ASSERT_EQ(scripts.given.size(), 1u);
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::Float);

	// A plain number has no type of its own to push with raw: it is refused, naming it
	EXPECT_NE(Refused(inspector, R"({"query": "script.call", "params": {"native": "SAY", "raw": true, "args": [true, 3]}})")
	              .find("argument 2"),
	          std::string::npos);
	EXPECT_FALSE(Refused(inspector, R"({"query": "script.call", "params": {"native": "SAY", "raw": 1, "args": []}})").empty());
	// Without raw the count is still checked
	EXPECT_FALSE(Refused(inspector, R"({"query": "script.call", "params": {"native": "SAY", "raw": false,)"
	                                R"( "args": [{"int": 1}, {"float": 2.5}, true, {"object": 9}]}})")
	                 .empty());
}

// The game's natives take the types the language's table gives them: RUN_TEXT a truth and two integers, a camera move
// a position's three slots and a float
TEST(InspectorScripts, TheNativesTypesComeFromTheLanguage)
{
	using Type = ScriptValue::Type;
	EXPECT_EQ(NativeSlots("RUN_TEXT", 3), (std::vector<std::optional<Type>> {Type::Boolean, Type::Int, Type::Int}));
	EXPECT_EQ(NativeSlots("MOVE_CAMERA_POSITION", 4),
	          (std::vector<std::optional<Type>> {Type::Vector, Type::Vector, Type::Vector, Type::Float}));
	// Unknown, or not adding up to what the native takes: no types
	EXPECT_TRUE(NativeSlots("NO_SUCH_NATIVE", 2).empty());
	EXPECT_TRUE(NativeSlots("RUN_TEXT", 2).empty());
	// A file's name is a text slot
	EXPECT_EQ(NativeSlots("SET_CAMERA_ZONE", 1), (std::vector<std::optional<Type>> {Type::String}));
}

TEST(InspectorScripts, ArgumentsReadAsTheScriptsGiveThem)
{
	std::string error;
	const auto args = ArgumentsFromJson(Json::parse(R"([1.5, true, [1, 2, 3], {"object": 9}, {"int": -4}])"), error);
	ASSERT_TRUE(args.has_value()) << error;
	ASSERT_EQ(args->size(), 7u);
	EXPECT_EQ((*args)[0].type, ScriptValue::Type::Float);
	EXPECT_EQ((*args)[1].type, ScriptValue::Type::Boolean);
	EXPECT_EQ((*args)[2].type, ScriptValue::Type::Vector);
	EXPECT_FLOAT_EQ((*args)[4].number, 3.0f);
	EXPECT_EQ((*args)[5].object, 9u);
	EXPECT_EQ((*args)[6].integer, -4);
	EXPECT_FALSE(ArgumentsFromJson(Json::parse(R"([{"text": 1}])"), error).has_value());
	// The refusal lists every form, texts among them
	EXPECT_NE(error.find("{\"string\": \"...\"}"), std::string::npos);
}

TEST(InspectorScripts, TextsAreArguments)
{
	std::string error;
	const auto args = ArgumentsFromJson(Json::parse(R"(["Land1Zone2.exc", {"string": "5"}])"), error);
	ASSERT_TRUE(args.has_value()) << error;
	ASSERT_EQ(args->size(), 2u);
	EXPECT_EQ((*args)[0].type, ScriptValue::Type::String);
	EXPECT_EQ((*args)[0].text, "Land1Zone2.exc");
	EXPECT_FALSE((*args)[0].typeGiven);
	EXPECT_EQ((*args)[1].type, ScriptValue::Type::String);
	EXPECT_EQ((*args)[1].text, "5");
	EXPECT_TRUE((*args)[1].typeGiven);
	EXPECT_FALSE(ArgumentsFromJson(Json::parse(R"([{"string": 5}])"), error).has_value());
}

// A native that takes a file's name is given the text; a number isn't a text, and a text isn't a number unless it
// reads as one
TEST(InspectorScripts, ANativeTakingATextIsGivenIt)
{
	FakeScripts scripts;
	auto provider = std::make_unique<FunctionProvider>("script");
	AddScriptControls(*provider, scripts);
	Inspector inspector;
	inspector.Add(std::move(provider));

	Ask(inspector, R"({"query": "script.call", "params": {"native": "ZONES", "args": ["Land1Zone2.exc"]}})");
	EXPECT_EQ(scripts.called, 8u);
	ASSERT_EQ(scripts.given.size(), 1u);
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::String);
	EXPECT_EQ(scripts.given[0].text, "Land1Zone2.exc");
	Ask(inspector, R"({"query": "script.call", "params": {"native": "ZONES", "args": [{"string": "Land2.exc"}]}})");
	EXPECT_EQ(scripts.given[0].text, "Land2.exc");
	EXPECT_NE(Refused(inspector, R"({"query": "script.call", "params": {"native": "ZONES", "args": [3]}})").find("argument 1"),
	          std::string::npos);

	// A number written as text, as some tools send one, is the number for a slot that isn't text
	Ask(inspector, R"({"query": "script.call", "params": {"native": "SAY", "args": ["1203", "2", "true"]}})");
	ASSERT_EQ(scripts.given.size(), 3u);
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::Int);
	EXPECT_EQ(scripts.given[0].integer, 1203);
	EXPECT_EQ(scripts.given[2].type, ScriptValue::Type::Boolean);
	EXPECT_TRUE(scripts.given[2].boolean);
	EXPECT_NE(Refused(inspector, R"({"query": "script.call", "params": {"native": "SAY", "args": ["hello", 2, true]}})")
	              .find("argument 1"),
	          std::string::npos);
	// raw pushes a text as a text
	Ask(inspector, R"({"query": "script.call", "params": {"native": "ZONES", "raw": true, "args": ["a.exc"]}})");
	EXPECT_EQ(scripts.given[0].type, ScriptValue::Type::String);
}

namespace
{

class FakeLevels final: public LevelTargetInterface
{
public:
	[[nodiscard]] std::vector<LevelInfo> Levels() const override
	{
		return {{.name = "Land 1", .kind = "story", .valid = true},
		        {.name = "Two Gods", .kind = "playground", .valid = true},
		        {.name = "Broken", .kind = "playground", .valid = false}};
	}
	std::string Load(std::string_view name, LoadHow how) override
	{
		current = std::string(name);
		lastHow = how;
		return {};
	}
	std::string LoadTestbed() override
	{
		current = "testbed";
		return {};
	}
	std::string NewGame(std::string_view start) override
	{
		current = "Land 1";
		newGames.emplace_back(start);
		return {};
	}
	[[nodiscard]] std::string Current() const override { return current; }
	[[nodiscard]] bool IsSkirmish() const override { return skirmish; }

	std::string current;
	bool skirmish {false};
	std::optional<LoadHow> lastHow;
	std::vector<std::string> newGames;
};

class FakeScreenshots final: public ScreenshotTargetInterface
{
public:
	std::string Capture(const std::filesystem::path& path, bool hideDebugGui) override
	{
		taken.push_back(path.generic_string());
		hidden.push_back(hideDebugGui);
		return {};
	}
	[[nodiscard]] std::optional<std::string> CaptureFailure(const std::filesystem::path& path) override
	{
		const auto found = gaveUp.find(path.generic_string());
		if (found == gaveUp.end())
		{
			return std::nullopt;
		}
		auto why = found->second;
		gaveUp.erase(found);
		return why;
	}
	void HideDebugGui() override { ++hiddenFrames; }
	[[nodiscard]] std::filesystem::path Directory() const override { return "shots"; }
	[[nodiscard]] std::optional<std::filesystem::path> Root() const override { return root; }
	[[nodiscard]] ShotSource Source() const override
	{
		return {.branch = "fix/moon", .commit = "abc123def", .backend = "d3d12", .date = "2026-10-10"};
	}
	[[nodiscard]] bool Exists(const std::filesystem::path& path) const override
	{
		return written.contains(path.generic_string());
	}
	std::string Remove(const std::filesystem::path& path) override
	{
		removed.push_back(path.generic_string());
		written.erase(path.generic_string());
		return {};
	}
	std::string AppendLine(const std::filesystem::path& file, std::string_view line) override
	{
		lines.emplace_back(file.generic_string(), std::string(line));
		return {};
	}

	std::vector<std::string> taken;
	std::vector<bool> hidden;
	/// Frames drawn without the debug windows, the picture's own aside
	int hiddenFrames {0};
	std::optional<std::filesystem::path> root {"E:/openblack/screenshots"};
	/// The files there, as the game writes them a few frames after it is asked
	std::set<std::string> written;
	/// Files from before removed for a picture to be written in their place
	std::vector<std::string> removed;
	std::vector<std::pair<std::string, std::string>> lines;
	/// The pictures the renderer gave up, with why, as it tells once
	std::map<std::string, std::string> gaveUp;
};

/// Where the ray from the camera through the middle of the view meets the land (at height 10): the hand carries what it
/// holds under the pointer, here kept in the middle of the screen
glm::vec3 UnderThePointer(const CameraPose& pose)
{
	const auto forward = glm::normalize(pose.focus - pose.origin);
	return pose.origin + forward * ((10.0f - pose.origin.y) / forward.y);
}

/// The game's frame in its own order, with the hand holding a thing (entity 7) under the pointer while the inspector
/// has the player's input locked out and drives the pointer itself
struct HeldThingFrames
{
	FakeCamera& camera;
	ScreenshotProvider& screenshots;
	uint64_t frame {100};
	/// Where the hand holds the thing this frame, and where the frame was drawn from
	glm::vec3 held {0.0f};
	/// What the interface picked under the pointer this frame
	glm::vec3 picked {0.0f};
	CameraPose drawnFrom;

	void Run()
	{
		// The inspector's service: the camera's own place back, the requests (asked between frames here), the pictures
		camera.Unpin();
		screenshots.Frame(++frame);
		// The player's camera eases along on its own
		camera.pose.origin.z += 0.5f;
		camera.pose.focus.z += 0.5f;
		// The hand carries what it holds to where the pointer meets the land, through the view seen: an override's while
		// one is shown, else the camera as the game has it (never a picture's)
		{
			const OverrideForPointer pointer(camera);
			held = UnderThePointer(camera.pose);
			camera.walker = held;
		}
		// Drawn from where the inspector shows the camera, then the camera's own given back
		ShowCameraForDrawing(camera, screenshots);
		drawnFrom = camera.pose;
		camera.Unpin();
		// The interface picks under the pointer as the frame is drawn, through the view seen too
		{
			const OverrideForPointer pointer(camera);
			picked = UnderThePointer(camera.pose);
		}
	}
};

} // namespace

// Kept pictures are named by feature, branch, what and renderer, never over another
TEST(InspectorScreenshot, KeptPicturesAreNamedByFeature)
{
	EXPECT_TRUE(ValidShotFeature("story/opening_cinematic"));
	EXPECT_TRUE(ValidShotFeature("sky/moon"));
	EXPECT_FALSE(ValidShotFeature("moon"));
	EXPECT_FALSE(ValidShotFeature("Sky/Moon"));
	EXPECT_FALSE(ValidShotFeature("sky/"));
	EXPECT_FALSE(ValidShotFeature("../sky"));
	EXPECT_TRUE(ValidShotWhat("yogi-face-whole-f30"));
	EXPECT_FALSE(ValidShotWhat("Yogi Face"));
	EXPECT_FALSE(ValidShotWhat("-start"));
	EXPECT_FALSE(ValidShotWhat("a--b"));
	EXPECT_FALSE(ValidShotWhat(""));

	const ShotSource source {.branch = "moon-2", .commit = "abc", .backend = "vulkan", .date = "2026-10-10"};
	const auto none = [](const std::filesystem::path&) { return false; };
	EXPECT_EQ(KeptShotPath("E:/shots", "sky/moon", "full-moon", source, none).generic_string(),
	          "E:/shots/sky/moon/2026-10-10_moon-2_full-moon_vulkan.png");
	// Taken already: a number after it
	std::set<std::string> taken {"E:/shots/sky/moon/2026-10-10_moon-2_full-moon_vulkan.png",
	                             "E:/shots/sky/moon/2026-10-10_moon-2_full-moon_vulkan_2.png"};
	EXPECT_EQ(KeptShotPath("E:/shots", "sky/moon", "full-moon", source,
	                       [&taken](const std::filesystem::path& path) { return taken.contains(path.generic_string()); })
	              .generic_string(),
	          "E:/shots/sky/moon/2026-10-10_moon-2_full-moon_vulkan_3.png");
	// A branch's slashes don't make folders; without a renderer, none is named
	EXPECT_EQ(KeptShotPath("E:/shots", "sky/moon", "x", {.branch = "fix/moon", .date = "2026-10-10"}, none).generic_string(),
	          "E:/shots/sky/moon/2026-10-10_fix-moon_x.png");

	EXPECT_EQ(DateOf(std::chrono::system_clock::time_point {}), "1970-01-01");
	EXPECT_EQ(DateOf(std::chrono::system_clock::time_point {std::chrono::seconds {1791590400}}), "2026-10-10");
	EXPECT_EQ(DateOf(std::chrono::system_clock::time_point {std::chrono::seconds {951782400}}), "2000-02-29");
}

// A picture's catalogue line records the camera it is drawn from: its own, else an override shown, else the game's
TEST(InspectorScreenshot, ThePicturesCameraIsTheOneDrawn)
{
	const CameraPose own {.origin = {1.0f, 2.0f, 3.0f}, .focus = {4.0f, 5.0f, 6.0f}};
	const CameraPose shown {.origin = {7.0f, 8.0f, 9.0f}, .focus = {0.0f, 1.0f, 0.0f}};
	const CameraState game {.origin = {10.0f, 11.0f, 12.0f}, .focus = {13.0f, 14.0f, 15.0f}};
	const auto origin = [](const std::optional<CameraPose>& pose) { return pose.value_or(CameraPose {}).origin; };
	EXPECT_EQ(origin(PictureCamera(own, shown, game)), own.origin);
	EXPECT_EQ(origin(PictureCamera(std::nullopt, shown, game)), shown.origin);
	EXPECT_EQ(PictureCamera(std::nullopt, shown, game)->focus, shown.focus);
	EXPECT_EQ(origin(PictureCamera(std::nullopt, std::nullopt, game)), game.origin);
	EXPECT_EQ(PictureCamera(std::nullopt, std::nullopt, game)->focus, game.focus);
	EXPECT_FALSE(PictureCamera(std::nullopt, std::nullopt, std::nullopt).has_value());

	// Through a kept picture taken while an override is shown
	FakeScreenshots screenshots;
	FakeCamera camera;
	camera.overridden = shown;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);
	const auto kept =
	    Ask(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "overridden"}})");
	screenshots.written.insert(kept["path"].get<std::string>());
	provider->Frame(11);
	ASSERT_EQ(screenshots.lines.size(), 1u);
	const auto line = Parse(screenshots.lines[0].second);
	ASSERT_TRUE(line.has_value());
	ExpectNear((*line)["camera"]["origin"], shown.origin);
	ExpectNear((*line)["camera"]["focus"], shown.focus);
}

// The folder: the one given, else the environment's, else E:'s when the drive is there (on Windows)
TEST(InspectorScreenshot, TheScreenshotFolder)
{
	const auto drive = [](const std::filesystem::path&) { return true; };
	const auto noDrive = [](const std::filesystem::path&) { return false; };
	EXPECT_EQ(ResolveShotRoot(std::filesystem::path("D:/given"), "D:/env", drive), std::filesystem::path("D:/given"));
	EXPECT_EQ(ResolveShotRoot(std::nullopt, "D:/env", drive), std::filesystem::path("D:/env"));
	EXPECT_EQ(ResolveShotRoot(std::nullopt, "", noDrive), std::nullopt);
	EXPECT_EQ(ResolveShotRoot(std::nullopt, nullptr, noDrive), std::nullopt);
#if defined(_WIN32)
	EXPECT_EQ(ResolveShotRoot(std::nullopt, nullptr, drive), std::filesystem::path("E:/openblack/screenshots"));
#endif
}

// A kept picture goes to its feature's folder, and its line goes in the catalogue once the file is whole, with its
// frame and camera; without a feature it is temporary, and the answer says so
TEST(InspectorScreenshot, KeptPicturesAreCataloguedOnceWritten)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);

	const auto kept = Ask(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "full-moon",
	                                    "note": "the moon at its fullest"}})");
	const auto path = kept["path"].get<std::string>();
	EXPECT_EQ(path, "E:/openblack/screenshots/sky/moon/2026-10-10_fix-moon_full-moon_d3d12.png");
	EXPECT_EQ(kept["kept"], true);
	EXPECT_EQ(kept["catalogue"], "E:/openblack/screenshots/catalogue.jsonl");
	EXPECT_FALSE(kept.contains("temporary"));
	ASSERT_EQ(screenshots.taken.size(), 1u);
	// A second one asked for before the first is written doesn't take its name
	const auto again =
	    Ask(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "full-moon"}})");
	EXPECT_EQ(again["path"], "E:/openblack/screenshots/sky/moon/2026-10-10_fix-moon_full-moon_d3d12_2.png");
	// And the answer says it was renamed, so runs aren't mixed up; a first one says nothing
	EXPECT_EQ(again["renamed_from"], path);
	ASSERT_TRUE(again.contains("warnings"));
	EXPECT_NE(again["warnings"][0].get<std::string>().find("full-moon_d3d12_2.png"), std::string::npos);
	EXPECT_FALSE(kept.contains("renamed_from"));
	EXPECT_FALSE(kept.contains("warnings"));

	// Not written yet: no line
	provider->Frame(11);
	EXPECT_TRUE(screenshots.lines.empty());
	screenshots.written.insert(path);
	provider->Frame(12);
	ASSERT_EQ(screenshots.lines.size(), 1u);
	EXPECT_EQ(screenshots.lines[0].first, "E:/openblack/screenshots/catalogue.jsonl");
	const auto line = Parse(screenshots.lines[0].second);
	ASSERT_TRUE(line.has_value());
	EXPECT_EQ((*line)["path"], path);
	EXPECT_EQ((*line)["feature"], "sky/moon");
	EXPECT_EQ((*line)["what"], "full-moon");
	EXPECT_EQ((*line)["branch"], "fix/moon");
	EXPECT_EQ((*line)["commit"], "abc123def");
	EXPECT_EQ((*line)["date"], "2026-10-10");
	EXPECT_EQ((*line)["backend"], "d3d12");
	EXPECT_EQ((*line)["frame"], 11);
	EXPECT_EQ((*line)["agent_note"], "the moon at its fullest");
	ASSERT_TRUE((*line)["camera"].contains("pitch"));
	ExpectNear((*line)["camera"]["origin"], camera.pose.origin);
	// The same file is never catalogued twice
	provider->Frame(13);
	EXPECT_EQ(screenshots.lines.size(), 1u);

	// Temporary without a feature
	const auto temporary = Ask(inspector, R"({"query": "screenshot.take"})");
	EXPECT_EQ(temporary["temporary"], true);
	EXPECT_EQ(temporary["path"].get<std::string>().rfind("shots/", 0), 0u);

	// What's missing or misnamed is refused, as is keeping one without a folder for it
	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon"}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"feature": "moon", "what": "x"}})").empty());
	EXPECT_FALSE(
	    Refused(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "Big Moon"}})").empty());
	screenshots.root.reset();
	EXPECT_NE(Refused(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "x"}})")
	              .find("--screenshot-root"),
	          std::string::npos);
	// Or kept in a folder given for it
	EXPECT_EQ(
	    Ask(inspector,
	        R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "x", "root": "D:/s"}})")["catalogue"],
	    "D:/s/catalogue.jsonl");
}

TEST(InspectorLevels, LoadByNameFreshOrAsTheStoryChangesLand)
{
	FakeLevels levels;
	Inspector inspector;
	inspector.Add(MakeLevelProvider(levels));
	EXPECT_EQ(Ask(inspector, R"({"query": "level.list"})")["total"], 3);
	EXPECT_EQ(Ask(inspector, R"({"query": "level.load", "params": {"name": "Land 1"}})")["land"], "Land 1");
	EXPECT_EQ(levels.lastHow, LoadHow::Fresh);
	Ask(inspector, R"({"query": "level.load", "params": {"name": "Two Gods", "how": "story"}})");
	EXPECT_EQ(levels.lastHow, LoadHow::Story);
	EXPECT_FALSE(Refused(inspector, R"({"query": "level.load", "params": {"name": "Broken"}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "level.load", "params": {"name": "Nope"}})").empty());
	EXPECT_EQ(Ask(inspector, R"({"query": "level.testbed"})")["land"], "testbed");
}

// The land loaded now says whether it is played as a skirmish, in which losing a temple doesn't end the game
TEST(InspectorLevels, CurrentSaysWhetherTheLandIsASkirmish)
{
	FakeLevels levels;
	Inspector inspector;
	inspector.Add(MakeLevelProvider(levels));
	EXPECT_EQ(Ask(inspector, R"({"query": "level.current"})")["skirmish"], false);
	levels.skirmish = true;
	EXPECT_EQ(Ask(inspector, R"({"query": "level.current"})")["skirmish"], true);
}

// A new game on the first land, the start-of-game question answered at once or left to the game
TEST(InspectorLevels, NewGameSkipsTheOpeningAsTheQuestionAnswers)
{
	FakeLevels levels;
	Inspector inspector;
	inspector.Add(MakeLevelProvider(levels));
	EXPECT_EQ(Ask(inspector, R"({"query": "level.new_game", "params": {"skip": "creature"}})")["land"], "Land 1");
	Ask(inspector, R"({"query": "level.new_game", "params": {"skip": "story"}})");
	Ask(inspector, R"({"query": "level.new_game"})");
	EXPECT_EQ(levels.newGames, (std::vector<std::string> {"creature", "story", ""}));
	EXPECT_FALSE(Refused(inspector, R"({"query": "level.new_game", "params": {"skip": "beach"}})").empty());
	EXPECT_EQ(levels.newGames.size(), 3);
}

// A picture at an exact frame; one with a camera is held there a few frames first
TEST(InspectorScreenshot, TakenAtTheFrameAskedWithTheCameraAsked)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);

	// This frame, as it is
	const auto now = Ask(inspector, R"({"query": "screenshot.take"})");
	EXPECT_EQ(now["frame"], 11);
	ASSERT_EQ(screenshots.taken.size(), 1u);
	EXPECT_EQ(screenshots.taken[0], "shots/frame_11.png");

	// Three frames on, from a camera looking at a point: the camera goes there at frame 14, and the picture is taken
	// once it has stayed there a few frames
	const auto later = Ask(inspector, R"({"query": "screenshot.take", "params": {"in_frames": 3, "path": "a/b.png",
	                                     "camera": {"focus": [5, 0, 5], "distance": 20}}})");
	EXPECT_EQ(later["held_from"], 14);
	EXPECT_EQ(later["frame"], 14 + ScreenshotProvider::k_SettleFrames);
	for (uint64_t frame = 11; frame <= 13; ++frame)
	{
		provider->Frame(frame);
		provider->PlaceCamera();
	}
	EXPECT_EQ(camera.sets, 0);
	for (uint64_t frame = 14; frame < 14 + ScreenshotProvider::k_SettleFrames; ++frame)
	{
		provider->Frame(frame);
		provider->PlaceCamera();
		EXPECT_EQ(screenshots.taken.size(), 1u) << frame;
	}
	EXPECT_EQ(camera.sets, static_cast<int>(ScreenshotProvider::k_SettleFrames));
	provider->Frame(14 + ScreenshotProvider::k_SettleFrames);
	ASSERT_EQ(screenshots.taken.size(), 2u);
	EXPECT_EQ(screenshots.taken[1], "a/b.png");
	EXPECT_FLOAT_EQ(camera.pose.focus.x, 5.0f);

	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"at_frame": 3}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"path": "x.bmp"}})").empty());
}

// A run that the tool holds plays the frames that a picture needs, but not the frames before a picture far ahead
TEST(InspectorScreenshot, APictureWaitsForTheFramesThatItNeeds)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);
	EXPECT_FALSE(provider->WaitsForFrames());

	Ask(inspector, R"({"query": "screenshot.take", "params": {"in_frames": 50}})");
	EXPECT_FALSE(provider->WaitsForFrames());

	Ask(inspector, R"({"query": "screenshot.take", "params": {"hide_gui": true, "path": "a/hidden.png"}})");
	EXPECT_TRUE(provider->WaitsForFrames());
	uint64_t frame = 11;
	for (; frame < 40 && std::ranges::find(screenshots.taken, "a/hidden.png") == screenshots.taken.end(); ++frame)
	{
		EXPECT_TRUE(provider->WaitsForFrames()) << frame;
		provider->Frame(frame);
		provider->PlaceCamera();
	}
	// The frames continue until the renderer writes the file and the held frames after the picture end
	EXPECT_TRUE(provider->WaitsForFrames());
	screenshots.written.insert("a/hidden.png");
	for (; provider->WaitsForFrames() && frame < 40; ++frame)
	{
		provider->Frame(frame);
	}
	EXPECT_LT(frame, 40u);
}

// The camera asked for is put in place after anything else moved it each frame, from the first frame held until a few
// frames after the picture, so that whichever of those frames the picture is read from shows it: never the view from
// before, nor the last picture's
TEST(InspectorScreenshot, TheCameraIsHeldAroundThePicture)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);
	const auto asked =
	    Ask(inspector, R"({"query": "screenshot.take", "params": {"camera": {"position": [1, 2, 3], "focus": [4, 5, 6]}}})");
	const auto shot = asked["frame"].get<uint64_t>();
	EXPECT_EQ(shot, 11 + ScreenshotProvider::k_SettleFrames);
	// Frame 11 is being made: the request was answered as it started
	uint64_t frame = 11;
	for (int each = 0; each < 3 * static_cast<int>(ScreenshotProvider::k_SettleFrames); ++each)
	{
		// The player's camera moves on each frame, before the picture's is put back
		camera.pose = {.origin = {9.0f, 9.0f, 9.0f}, .focus = {0.0f, 0.0f, 0.0f}};
		provider->PlaceCamera();
		if (frame <= shot + ScreenshotProvider::k_SettleFrames)
		{
			EXPECT_FLOAT_EQ(camera.pose.origin.x, 1.0f) << frame;
			EXPECT_FLOAT_EQ(camera.pose.focus.z, 6.0f) << frame;
		}
		else
		{
			// Let go of once the frames around the picture are drawn
			EXPECT_FLOAT_EQ(camera.pose.origin.x, 9.0f) << frame;
		}
		provider->Frame(++frame);
		EXPECT_EQ(screenshots.taken.size(), frame >= shot ? 1u : 0u) << frame;
	}

	// A second picture right after framing elsewhere is taken from its own camera
	Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "c.png", "camera": {"position": [7, 7, 7],
	                  "focus": [0, 0, 0]}}})");
	for (uint64_t each = 0; each <= ScreenshotProvider::k_SettleFrames; ++each)
	{
		camera.pose = {.origin = {1.0f, 2.0f, 3.0f}, .focus = {4.0f, 5.0f, 6.0f}};
		provider->PlaceCamera();
		provider->Frame(++frame);
	}
	ASSERT_EQ(screenshots.taken.size(), 2u);
	EXPECT_FLOAT_EQ(camera.pose.origin.x, 7.0f);

	// Held by a camera path or a script, a picture still has its camera (see below)
}

// As in the game, each frame the camera gets its own place back before the requests and the pictures due, and the
// picture's camera is put back after everything else moved it: paused or not, the picture is taken from a camera
// looking at a point above the land, whose focus reads back where the view meets the land
TEST(InspectorScreenshot, APictureWithItsCameraIsTakenAsTheGameDrawsIt)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	camera.focusOnLand = true;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	uint64_t frame = 165;
	provider->Frame(frame);
	const auto asked = Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "held.png", "hide_gui": true,
	                                     "camera": {"focus": [2560, 33, 2600], "yaw": 200, "pitch": 5, "distance": 20}}})");
	const auto shot = asked["frame"].get<uint64_t>();
	EXPECT_EQ(asked["held_from"], asked["now"]);
	while (frame < shot + 2 * ScreenshotProvider::k_SettleFrames)
	{
		camera.PlaceCameraLikeTheGame(*provider);
		camera.Unpin();
		provider->Frame(++frame);
	}
	ASSERT_EQ(screenshots.taken.size(), 1u);
	EXPECT_EQ(screenshots.taken[0], "held.png");
	EXPECT_EQ(Ask(inspector, R"({"query": "screenshot.pending"})")["failed"].size(), 0u);

	// A camera that never gets where it was put fails the picture, saying so, rather than dropping it unsaid
	camera.lowest = 500.0f;
	Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "never.png", "camera": {"position": [0, 20, 0],
	                  "focus": [5, 10, 5]}}})");
	for (uint64_t each = 0; each < 40 + (4 * ScreenshotProvider::k_SettleFrames); ++each)
	{
		camera.PlaceCameraLikeTheGame(*provider);
		camera.Unpin();
		provider->Frame(++frame);
	}
	EXPECT_EQ(screenshots.taken.size(), 1u);
	const auto failed = Ask(inspector, R"({"query": "screenshot.pending"})")["failed"];
	ASSERT_EQ(failed.size(), 1u);
	EXPECT_NE(failed[0].get<std::string>().find("never.png"), std::string::npos);
}

// A picture the renderer never gives back fails, saying so, once it has had long enough to be written; one written is
// let go of; meanwhile pending lists both as being written
TEST(InspectorScreenshot, APictureNeverWrittenFails)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	uint64_t frame = 10;
	provider->Frame(frame);
	Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "lost.png"}})");
	Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "kept.png"}})");
	screenshots.written.insert("kept.png");
	provider->Frame(++frame);
	const auto writing = Ask(inspector, R"({"query": "screenshot.pending"})");
	ASSERT_EQ(writing["writing"].size(), 1u);
	EXPECT_EQ(writing["writing"][0]["path"], "lost.png");
	while (frame < 11 + 600)
	{
		provider->Frame(++frame);
	}
	const auto failed = Ask(inspector, R"({"query": "screenshot.pending"})");
	ASSERT_EQ(failed["failed"].size(), 1u);
	EXPECT_NE(failed["failed"][0].get<std::string>().find("lost.png: never written"), std::string::npos);
	EXPECT_TRUE(failed["writing"].empty());
}

// A picture the renderer says it gave up (a minimised Vulkan window has no screen to read) fails the next frame with
// the renderer's reason, without waiting for it to be written; a kept one isn't catalogued
TEST(InspectorScreenshot, APictureTheRendererGivesUpFailsAtOnce)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	uint64_t frame = 10;
	provider->Frame(frame);
	Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "dropped.png"}})");
	Ask(inspector, R"({"query": "screenshot.take", "params": {"feature": "sky/moon", "what": "full-moon"}})");
	provider->Frame(++frame);
	ASSERT_EQ(screenshots.taken.size(), 2u);
	const auto writing = Ask(inspector, R"({"query": "screenshot.pending"})");
	ASSERT_EQ(writing["writing"].size(), 2u);
	EXPECT_TRUE(writing["failed"].empty());

	screenshots.gaveUp.emplace("dropped.png", "the renderer had no screen to read");
	screenshots.gaveUp.emplace(screenshots.taken[1], "the renderer had no screen to read");
	provider->Frame(++frame);
	const auto failed = Ask(inspector, R"({"query": "screenshot.pending"})");
	ASSERT_EQ(failed["failed"].size(), 2u);
	EXPECT_EQ(failed["failed"][0], "dropped.png: the renderer had no screen to read");
	EXPECT_EQ(failed["failed"][1], screenshots.taken[1] + ": the renderer had no screen to read, so not catalogued");
	EXPECT_TRUE(failed["writing"].empty());
	EXPECT_TRUE(screenshots.lines.empty());
	EXPECT_TRUE(screenshots.gaveUp.empty());
}

// While a testbed scenario asked for hasn't laid out its things, the game is loading it: a query for its things is told
// to wait, never that they aren't there
TEST(InspectorRunControl, AScenarioAskedForIsLoadingUntilItsThingsAreLaidOut)
{
	EXPECT_FALSE(ScenarioLoading(std::nullopt).has_value());
	const auto loading = ScenarioLoading("objects.village_totem");
	ASSERT_TRUE(loading.has_value());
	EXPECT_EQ(*loading, "scenario objects.village_totem");
	const Inspector inspector;
	const auto answer = Json::parse(
	    inspector.HandleWhileLoading(R"({"query": "ecs.entities", "params": {"component": "VillageTotem"}})", *loading));
	EXPECT_EQ(answer["ok"], false);
	EXPECT_EQ(answer["loading"], "scenario objects.village_totem");
	EXPECT_EQ(Json::parse(inspector.HandleWhileLoading(R"({"query": "game.state"})", *loading))["result"]["ready"], false);
}

// A thing that a tool makes or moves while the run holds shows in the next picture. A picture or a camera move does not
// make the things ready again for this reason.
TEST(InspectorRunControl, AnEditWhileTheRunHoldsChangesTheHeldView)
{
	EXPECT_TRUE(WriteChangesHeldView("edit.create"));
	EXPECT_TRUE(WriteChangesHeldView("edit.move"));
	EXPECT_TRUE(WriteChangesHeldView("edit.destroy"));
	EXPECT_TRUE(WriteChangesHeldView("editor.act"));
	EXPECT_TRUE(WriteChangesHeldView("creatures.move"));
	EXPECT_FALSE(WriteChangesHeldView("screenshot.take"));
	EXPECT_FALSE(WriteChangesHeldView("camera.set"));
	EXPECT_FALSE(WriteChangesHeldView("input.key"));
}

// Two held pictures asked for at once take turns: the second's camera goes in place once the first's frames are free,
// and each answer says the frame its picture is taken
TEST(InspectorScreenshot, HeldPicturesTakeTurns)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);
	const auto first = Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "1.png", "camera": {"position":
	                                     [1, 2, 3], "focus": [0, 0, 0]}}})");
	const auto second = Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "2.png", "camera": {"position":
	                                      [7, 8, 9], "focus": [0, 0, 0]}}})");
	const auto firstShot = first["frame"].get<uint64_t>();
	const auto secondShot = second["frame"].get<uint64_t>();
	EXPECT_EQ(second["held_from"], firstShot + ScreenshotProvider::k_SettleFrames + 1);
	EXPECT_TRUE(second.contains("note"));
	std::vector<glm::vec3> seenAt;
	for (uint64_t frame = 11; frame <= secondShot; ++frame)
	{
		if (frame != 11)
		{
			provider->Frame(frame);
		}
		provider->PlaceCamera();
		if (frame == firstShot || frame == secondShot)
		{
			seenAt.push_back(camera.pose.origin);
		}
	}
	ASSERT_EQ(screenshots.taken, (std::vector<std::string> {"1.png", "2.png"}));
	ASSERT_EQ(seenAt.size(), 2u);
	EXPECT_FLOAT_EQ(seenAt[0].x, 1.0f);
	EXPECT_FLOAT_EQ(seenAt[1].x, 7.0f);
}

// Without the debug windows, they (and the input lock's notice) are kept out of every frame held around the picture,
// not only the picture's own
TEST(InspectorScreenshot, TheDebugWindowsAreKeptOutAroundThePicture)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);
	const auto asked = Ask(inspector, R"({"query": "screenshot.take", "params": {"hide_gui": true}})");
	EXPECT_EQ(asked["frame"], 11 + ScreenshotProvider::k_SettleFrames);
	EXPECT_EQ(screenshots.hiddenFrames, 1);
	for (uint64_t frame = 12; frame <= 11 + 4 * ScreenshotProvider::k_SettleFrames; ++frame)
	{
		provider->Frame(frame);
	}
	ASSERT_EQ(screenshots.hidden.size(), 1u);
	EXPECT_TRUE(screenshots.hidden[0]);
	// Every frame from the first held to a few after the picture
	EXPECT_EQ(screenshots.hiddenFrames, static_cast<int>(2 * ScreenshotProvider::k_SettleFrames + 1));
}

// A moving entity is framed where it is at the picture's frame, not where it was when the picture was asked for
TEST(InspectorScreenshot, AFramedEntityIsFramedWhereItIsAtThePicturesFrame)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);

	const auto asked = Ask(inspector, R"({"query": "screenshot.take", "params": {"in_frames": 2, "hide_gui": true,
	                                     "frame": {"id": 7, "yaw": 90, "pitch": 0, "distance": 20}}})");
	EXPECT_EQ(asked["framing"], 7);
	EXPECT_EQ(asked["hide_gui"], true);
	camera.walker = {100.0f, 10.0f, 30.0f};
	const auto shot = asked["frame"].get<uint64_t>();
	EXPECT_EQ(shot, 13 + ScreenshotProvider::k_SettleFrames);
	for (uint64_t frame = 11; frame < shot; ++frame)
	{
		provider->Frame(frame);
		provider->PlaceCamera();
	}
	EXPECT_TRUE(screenshots.hidden.empty());
	provider->Frame(shot);
	provider->PlaceCamera();
	ASSERT_EQ(screenshots.hidden.size(), 1u);
	EXPECT_TRUE(screenshots.hidden[0]);
	ExpectNear(Json::array({camera.pose.focus.x, camera.pose.focus.y, camera.pose.focus.z}), {100.0f, 10.0f, 30.0f});
	// Looking along +x from 20 away, level
	ExpectNear(Json::array({camera.pose.origin.x, camera.pose.origin.y, camera.pose.origin.z}), {80.0f, 10.0f, 30.0f});

	// An id alone keeps the camera's angles and distance
	for (uint64_t frame = shot + 1; frame <= shot + 2 * ScreenshotProvider::k_SettleFrames; ++frame)
	{
		provider->Frame(frame);
	}
	Ask(inspector, R"({"query": "screenshot.take", "params": {"frame": 7}})");
	provider->PlaceCamera();
	EXPECT_NEAR(glm::distance(camera.pose.origin, camera.pose.focus), 20.0f, 1e-3f);

	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"frame": 8}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"frame": "x"}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"frame": 7, "camera": {"yaw": 3}}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "screenshot.take", "params": {"frame": {"id": 7, "pitch": 95}}})").empty());
}

// Held by a camera path or a script, a picture still has its camera: shown there over it, not set, and the camera's
// own comes back before it next moves
TEST(InspectorScreenshot, APictureIsShownOverAHeldCamera)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	camera.held = true;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	provider->Frame(10);
	const auto before = camera.pose;
	Ask(inspector, R"({"query": "screenshot.take", "params": {"camera": {"position": [3, 3, 3], "focus": [0, 0, 0]}}})");
	for (uint64_t frame = 11; frame <= 11 + ScreenshotProvider::k_SettleFrames; ++frame)
	{
		camera.Unpin();
		EXPECT_EQ(camera.pose.origin, before.origin) << frame;
		provider->PlaceCamera();
		EXPECT_FLOAT_EQ(camera.pose.origin.x, 3.0f) << frame;
		provider->Frame(frame + 1);
	}
	EXPECT_EQ(screenshots.taken.size(), 1u);
	EXPECT_EQ(camera.pins, static_cast<int>(ScreenshotProvider::k_SettleFrames) + 1);
}

// An override shows the camera somewhere every frame over whatever holds it, without changing that camera, until it is
// released
TEST(InspectorCamera, AnOverrideWinsOverAScriptsCameraUntilReleased)
{
	FakeCamera camera;
	camera.held = true;
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));

	// Held, a plain set is refused, saying how to override
	EXPECT_NE(Refused(inspector, R"({"query": "camera.set", "params": {"position": [1, 2, 3], "focus": [4, 5, 6]}})")
	              .find("override"),
	          std::string::npos);
	const auto set = Ask(inspector, R"({"query": "camera.set", "params": {"position": [1, 2, 3], "focus": [4, 5, 6],
	                                   "override": true}})");
	EXPECT_EQ(set["override"], true);
	ASSERT_TRUE(camera.overridden.has_value());
	EXPECT_EQ(camera.overridden->origin, glm::vec3(1.0f, 2.0f, 3.0f));
	// The camera itself isn't set: it is shown there as each frame is drawn
	EXPECT_EQ(camera.sets, 0);
	const auto state = Ask(inspector, R"({"query": "camera.state"})");
	ExpectNear(state["override"]["origin"], {1.0f, 2.0f, 3.0f});

	// Framing an entity can override too
	Ask(inspector, R"({"query": "camera.frame", "params": {"id": 7, "distance": 20, "override": true}})");
	ExpectNear(Json::array({camera.overridden->focus.x, camera.overridden->focus.y, camera.overridden->focus.z}),
	           camera.walker);

	EXPECT_EQ(Ask(inspector, R"({"query": "camera.release"})")["released"], true);
	EXPECT_FALSE(camera.overridden.has_value());
	EXPECT_EQ(Ask(inspector, R"({"query": "camera.release"})")["released"], false);
	EXPECT_TRUE(Ask(inspector, R"({"query": "camera.state"})")["override"].is_null());
}

TEST(InspectorCamera, FrameLooksAtAnEntity)
{
	FakeCamera camera;
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));
	const auto framed = Ask(inspector, R"({"query": "camera.frame", "params": {"id": 7, "distance": 30}})");
	EXPECT_EQ(framed["entity"], 7);
	ExpectNear(framed["set_to"]["focus"], {50.0f, 10.0f, 50.0f});
	EXPECT_NEAR(framed["set_to"]["distance"].get<double>(), 30.0, 1e-3);
	// The camera's own angles: yaw 0, 45 degrees down
	EXPECT_NEAR(framed["set_to"]["pitch"].get<double>(), 45.0, 1e-3);
	EXPECT_FALSE(Refused(inspector, R"({"query": "camera.frame", "params": {"id": 3}})").empty());
	EXPECT_FALSE(Refused(inspector, R"({"query": "camera.frame", "params": {}})").empty());
}

// With the hand holding a thing and the player's input locked, an override and held pictures are what each frame is drawn
// from for as long as they last, paused or running. The hand follows the pointer through the view seen: an override's,
// which stays put, so the thing stays under the pointer as seen; never a picture's, whose framing would chase the thing
// it frames. Released, the frames are drawn from the game's own camera, which carried on beneath.
TEST(InspectorCamera, AnOverrideAndHeldPicturesWinWhileTheHandHoldsAThing)
{
	FakeScreenshots screenshots;
	FakeCamera camera;
	camera.pose = {.origin = {0.0f, 20.0f, 0.0f}, .focus = {0.0f, 10.0f, 20.0f}};
	Inspector inspector;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto& provider = *owned;
	inspector.Add(std::move(owned));
	inspector.Add(MakeCameraProvider(camera));
	HeldThingFrames frames {.camera = camera, .screenshots = provider};
	frames.Run();

	// Shown from just in front of where the hand holds it, looking at it
	Ask(inspector, R"({"query": "camera.set", "params": {"position": [0, 16, 8], "focus": [0, 10, 20], "override": true}})");
	for (int each = 0; each < 20; ++each)
	{
		const auto own = camera.pose;
		frames.Run();
		EXPECT_EQ(frames.drawnFrom.origin, glm::vec3(0.0f, 16.0f, 8.0f)) << frames.frame;
		// The hand and the pick went by the override, the view seen, which stays put
		const auto expected = UnderThePointer({.origin = {0.0f, 16.0f, 8.0f}, .focus = {0.0f, 10.0f, 20.0f}});
		EXPECT_NEAR(glm::distance(frames.held, expected), 0.0f, 1e-3f) << frames.frame;
		EXPECT_NEAR(glm::distance(frames.picked, expected), 0.0f, 1e-3f) << frames.frame;
		// Between frames, as requests are answered, the camera is the game's own
		EXPECT_EQ(camera.pose.origin, own.origin + glm::vec3(0.0f, 0.0f, 0.5f));
	}

	// A picture framing the held thing over the override, and one with a camera of its own: each taken, from its own
	// camera, none failed
	const auto framed = Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "held.png",
	                                      "frame": {"id": 7, "yaw": 0, "pitch": 20, "distance": 15}}})");
	const auto cameraShot = Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "camera.png",
	                                          "camera": {"position": [5, 30, 0], "focus": [0, 10, 30]}}})");
	const auto last = cameraShot["frame"].get<uint64_t>();
	while (frames.frame <= last + ScreenshotProvider::k_SettleFrames)
	{
		frames.Run();
		if (frames.frame == framed["frame"].get<uint64_t>())
		{
			// Framed where the hand holds it this frame
			EXPECT_NEAR(glm::distance(frames.drawnFrom.focus, frames.held), 0.0f, 1e-3f);
		}
		if (frames.frame == last)
		{
			EXPECT_EQ(frames.drawnFrom.origin, glm::vec3(5.0f, 30.0f, 0.0f));
		}
	}
	ASSERT_EQ(screenshots.taken.size(), 2u);
	EXPECT_EQ(screenshots.taken[0], "held.png");
	EXPECT_EQ(screenshots.taken[1], "camera.png");
	EXPECT_TRUE(Ask(inspector, R"({"query": "screenshot.pending"})")["failed"].empty());
	// The override is back once the pictures are done
	frames.Run();
	EXPECT_EQ(frames.drawnFrom.origin, glm::vec3(0.0f, 16.0f, 8.0f));

	// Paused, the game's camera stands still: the override still wins every frame
	for (int each = 0; each < 5; ++each)
	{
		camera.Unpin();
		provider.Frame(++frames.frame);
		ShowCameraForDrawing(camera, provider);
		EXPECT_EQ(camera.pose.origin, glm::vec3(0.0f, 16.0f, 8.0f));
		camera.Unpin();
	}

	// Released: drawn from the game's own camera again, which carried on beneath, and the hand and the pick go by it
	Ask(inspector, R"({"query": "camera.release"})");
	const auto own = camera.pose;
	frames.Run();
	const CameraPose moved {.origin = own.origin + glm::vec3(0.0f, 0.0f, 0.5f),
	                        .focus = own.focus + glm::vec3(0.0f, 0.0f, 0.5f)};
	EXPECT_EQ(frames.drawnFrom.origin, moved.origin);
	EXPECT_NEAR(glm::distance(frames.held, UnderThePointer(moved)), 0.0f, 1e-3f);
	EXPECT_NEAR(glm::distance(frames.picked, UnderThePointer(moved)), 0.0f, 1e-3f);
}

// The pointer's work goes through the override while one is shown, and gives the camera its own state back after;
// without one, or with the camera already shown elsewhere (a held picture's), it moves nothing and gives nothing back
TEST(InspectorCamera, TheOverrideIsShownToThePointer)
{
	FakeCamera camera;
	const auto own = camera.pose;
	{
		const OverrideForPointer pointer(camera);
		EXPECT_FALSE(pointer.Shown());
		EXPECT_EQ(camera.pose.origin, own.origin);
	}
	EXPECT_EQ(camera.pins, 0);

	const CameraPose shown {.origin = {5.0f, 40.0f, 5.0f}, .focus = {5.0f, 10.0f, 30.0f}};
	camera.SetOverride(shown);
	{
		const OverrideForPointer pointer(camera);
		EXPECT_TRUE(pointer.Shown());
		EXPECT_EQ(camera.pose.origin, shown.origin);
		EXPECT_EQ(camera.pose.focus, shown.focus);
	}
	// Its own state back, untouched
	EXPECT_FALSE(camera.Pinned());
	EXPECT_EQ(camera.pose.origin, own.origin);
	EXPECT_EQ(camera.pose.focus, own.focus);

	// Already shown elsewhere for a picture: left as it is, and still shown there afterwards
	const CameraPose picture {.origin = {0.0f, 60.0f, 0.0f}, .focus = {0.0f, 10.0f, 10.0f}};
	static_cast<void>(camera.Pin(picture));
	{
		const OverrideForPointer pointer(camera);
		EXPECT_FALSE(pointer.Shown());
		EXPECT_EQ(camera.pose.origin, picture.origin);
	}
	EXPECT_TRUE(camera.Pinned());
	EXPECT_EQ(camera.pose.origin, picture.origin);
	camera.Unpin();
	EXPECT_EQ(camera.pose.origin, own.origin);

	// The game's own way: shown to the pointer, then given back
	EXPECT_TRUE(ShowOverrideToPointer(camera));
	EXPECT_EQ(camera.pose.origin, shown.origin);
	EXPECT_FALSE(ShowOverrideToPointer(camera));
	camera.Unpin();
	EXPECT_EQ(camera.pose.origin, own.origin);
}

namespace
{

/// A window of 800 by 600 seen through a camera, finding points of the world on the screen through the view seen as
/// the game does: the override's while one is shown
class CameraInput final: public InputTargetInterface
{
public:
	explicit CameraInput(FakeCamera& camera)
	    : _camera(camera)
	{
	}
	std::string Apply(const InputEvent& /*event*/) override { return {}; }
	[[nodiscard]] glm::ivec2 ScreenSize() const override { return {800, 600}; }
	[[nodiscard]] std::optional<glm::ivec2> WorldToScreen(glm::vec3 point) const override
	{
		const OverrideForPointer pointer(_camera);
		// Seeing 45 degrees about the middle each way, level from side to side
		const auto& pose = _camera.pose;
		const auto forward = glm::normalize(pose.focus - pose.origin);
		const auto right = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), forward));
		const auto up = glm::cross(forward, right);
		const auto to = point - pose.origin;
		const float ahead = glm::dot(to, forward);
		if (ahead <= 0.0f)
		{
			return std::nullopt;
		}
		const auto screen =
		    glm::vec2(400.0f + 400.0f * glm::dot(to, right) / ahead, 300.0f - 400.0f * glm::dot(to, up) / ahead);
		if (screen.x < 0.0f || screen.y < 0.0f || screen.x >= 800.0f || screen.y >= 600.0f)
		{
			return std::nullopt;
		}
		return glm::ivec2(glm::round(screen));
	}
	[[nodiscard]] float GroundHeight(glm::vec2 /*point*/) const override { return 10.0f; }
	[[nodiscard]] bool HasKey(std::string_view /*name*/) const override { return false; }
	[[nodiscard]] bool HasAction(std::string_view /*name*/) const override { return false; }
	[[nodiscard]] bool HasGesture(std::string_view /*name*/) const override { return false; }
	[[nodiscard]] std::vector<std::string> ActionNames() const override { return {}; }
	[[nodiscard]] std::vector<std::string> GestureNames() const override { return {}; }
	[[nodiscard]] Json State() const override { return Json::object(); }
	void SetLockMode(std::string_view /*mode*/) override {}
	[[nodiscard]] Json LockState() const override { return Json::object(); }

private:
	FakeCamera& _camera;
};

} // namespace

// While a script's camera holds the view and an override shows another, a point of the world is found on the screen
// where the override shows it, and the camera is the script's own again after; released, it is found through the
// script's camera again
TEST(InspectorCamera, APointerToTheWorldGoesThroughTheOverride)
{
	FakeCamera camera;
	camera.held = true;
	// The script's camera looks along +z from the start of the land; the thing is far behind it
	camera.pose = {.origin = {0.0f, 20.0f, 0.0f}, .focus = {0.0f, 10.0f, 20.0f}};
	CameraInput target(camera);
	Inspector inspector;
	inspector.Add(MakeCameraProvider(camera));
	inspector.Add(std::make_unique<InputProvider>(target));

	EXPECT_NE(
	    Refused(inspector, R"({"query": "input.pointer", "params": {"world": [500, 10, -400]}})").find("isn't on the screen"),
	    std::string::npos);

	Ask(inspector, R"({"query": "camera.set", "params": {"position": [500, 40, -440], "focus": [500, 10, -400],
	                  "override": true}})");
	const auto pointed = Ask(inspector, R"({"query": "input.pointer", "params": {"world": [500, 10, -400]}})");
	// In the middle of the view the override shows
	EXPECT_EQ(pointed["pointer"], Json({400, 300}));
	EXPECT_FALSE(camera.Pinned());
	EXPECT_EQ(camera.pose.origin, glm::vec3(0.0f, 20.0f, 0.0f));

	Ask(inspector, R"({"query": "camera.release"})");
	EXPECT_NE(
	    Refused(inspector, R"({"query": "input.pointer", "params": {"world": [500, 10, -400]}})").find("isn't on the screen"),
	    std::string::npos);
}

// A picture asked to be written over a file there from before isn't taken as written at once: the old file is removed
// as the picture is asked for, so the picture is watched until the new one comes, and fails, saying so, if it never does
TEST(InspectorScreenshot, APictureOverAnOldFileWaitsForTheNewOne)
{
	FakeScreenshots screenshots;
	screenshots.written.insert("again.png");
	FakeCamera camera;
	auto owned = std::make_unique<ScreenshotProvider>(screenshots, camera);
	auto* provider = owned.get();
	Inspector inspector;
	inspector.Add(std::move(owned));
	uint64_t frame = 10;
	provider->Frame(frame);
	Ask(inspector, R"({"query": "screenshot.take", "params": {"path": "again.png"}})");
	ASSERT_EQ(screenshots.removed.size(), 1u);
	EXPECT_EQ(screenshots.removed[0], "again.png");
	provider->Frame(++frame);
	const auto writing = Ask(inspector, R"({"query": "screenshot.pending"})");
	ASSERT_EQ(writing["writing"].size(), 1u);
	while (frame < 11 + 600)
	{
		provider->Frame(++frame);
	}
	const auto failed = Ask(inspector, R"({"query": "screenshot.pending"})")["failed"];
	ASSERT_EQ(failed.size(), 1u);
	EXPECT_NE(failed[0].get<std::string>().find("again.png: never written"), std::string::npos);
}
