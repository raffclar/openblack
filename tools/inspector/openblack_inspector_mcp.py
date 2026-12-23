#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""A stdio MCP server for openblack's debug inspector.

The game, built with OPENBLACK_INSPECTOR and started with --inspect-port PORT, answers one JSON request per line
on 127.0.0.1:PORT. This adapter exposes its queries to agents as MCP tools. It has no dependencies beyond Python 3.8,
and the game knows nothing of MCP.

Register it with Claude Code (once per machine or project):

    claude mcp add openblack-inspector -- python <repo>/tools/inspector/openblack_inspector_mcp.py --port 47800

then start the game with --inspect-port 47800. The port can also come from OPENBLACK_INSPECT_PORT. The game may be
started and restarted at any time: the adapter connects on each call.

Several games can run at once, each started with --inspect-port 0 (any free port). Each keeps a file
<pid>.json in openblack-inspector under the temporary directory while its inspector runs. inspector_games lists
them. One MCP session is shared by every agent using it, so every tool takes the game it is for (port, pid or
worktree); with several games running a call naming none is refused with the list, rather than sent to a game chosen
earlier by someone else. Every answer names the game it came from (pid, port, worktree), and the adapter checks with a
ping on each new connection that the game answering is the one meant. While a game loads, calls wait for it.
This works with games of older builds too, which don't name themselves: the adapter names them from the ping.

Run it with --call QUERY [JSON] to send a single request from a shell, without MCP (QUERY may also be one of the
tools' names, such as screenshot or game_entities, which take the tool's own arguments). The JSON is the query's
parameters, with any shaping options (near, radius, fields, where, limit...) beside them; a JSON with "params" is
the rest of the request as the game reads it:

    python openblack_inspector_mcp.py --port 47800 --call sky.moon
    python openblack_inspector_mcp.py --pid 1234 --call ecs.entities '{"component": "Temple", "limit": 5}'
    python openblack_inspector_mcp.py --call objects.find '{"component": "Tree", "near": [0, 0], "radius": 50}'
    python openblack_inspector_mcp.py --call objects.find '{"params": {"component": "Tree"}, "near": [0, 0], "radius": 50}'
    python openblack_inspector_mcp.py --games
    python openblack_inspector_mcp.py --worktree ob-wt-inspect --call sky.moon
"""

import argparse
import difflib
import json
import os
import re
import shutil
import socket
import sys
import tempfile
import time

PROTOCOL_VERSION = "2024-11-05"
DEFAULT_PORT = 47800

# A value of any JSON type: given as such, so that clients send it as it is (a number as a number), not as text
ANY_VALUE = {"type": ["number", "integer", "boolean", "string", "array", "object", "null"]}
# Shaping options every query takes, described once for the tools' schemas
SHAPING = {
    "fields": {
        "type": "array",
        "items": {"type": "string"},
        "description": "Only these dotted paths of each item (or of the object), e.g. [\"id\", \"label\"]",
    },
    "where": {
        "type": "array",
        "items": {"type": "object"},
        "description": "Filters: [{\"field\": \"life\", \"op\": \"<\", \"value\": 0.5}]; "
        "ops ==, !=, <, <=, >, >=, contains, exists",
    },
    "limit": {"type": "integer", "description": "Most items to return (20 by default, 500 at most)"},
    "cursor": {"type": "integer", "description": "Start from the next_cursor of the last page"},
    "count": {"type": "boolean", "description": "Only how many items match"},
    "summary": {"type": "string", "description": "count/min/max/mean of this numeric field instead of items"},
    "max_bytes": {
        "type": "integer",
        "description": "Cap on the result's size (16384 by default). Goes at the top level of the request, not in params. "
        "A larger object answer gives only truncated, keys and sizes (the bytes of each member down to a component's fields): "
        "choose fields from sizes, or raise max_bytes",
    },
}
NEAR = {
    "near": {
        "type": "array",
        "items": {"type": "number"},
        "description": "A point: [x, y, z], or [x, z] to measure across the ground",
    },
    "radius": {"type": "number", "description": "How far from the point to search"},
}
FIND = {
    "component": {"type": "string", "description": "Only entities with this component, e.g. Tree"},
    "kind": {"type": "string", "description": "Only this kind: Villager, Abode, Tree, Animal, Creature, Feature..."},
    "name": {"type": "string", "description": "Only entities whose label holds this text"},
}


def schema(properties=None, required=None):
    return {"type": "object", "properties": properties or {}, "required": required or []}


CAMERA_UNITS = {
    "yaw": {"type": "number", "description": "Degrees (not radians) about the up axis: 0 looks along +z, 90 along +x"},
    "pitch": {"type": "number", "description": "Degrees (not radians) below the horizon: 0 level, 90 straight down"},
    "distance": {"type": "number", "description": "Metres from the camera to its focus"},
}
CAMERA_POSE = {
    "position": {"type": "array", "items": {"type": "number"}, "description": "[x, y, z] where the camera stands"},
    "focus": {"type": "array", "items": {"type": "number"}, "description": "[x, z] on the land or [x, y, z]"},
    **CAMERA_UNITS,
}
# When the game sees the pointer's moves and buttons: as a real mouse's (the default) or set the same frame
TIMING_SCHEMA = {
    "type": "string",
    "enum": ["mouse", "immediate"],
    "description": "mouse (the default): a real mouse's timing. The move's or button's event reaches the "
    "game this frame, but the action map (and so the camera) reads the pointer there only "
    "from the next frame, and a drag's or path's steps go on from wherever the game put the "
    "cursor. immediate: the old timing, read the same frame (for recordings made before).",
}

POINT_SCHEMA = {"type": "object", "description": "{\"screen\": [x, y]} pixels, or {\"world\": [x, z] or [x, y, z]}"}

# Each tool: its name, description, input schema, and how its arguments become a request
TOOLS = [
    {
        "name": "inspector_describe",
        "description": "Lists the inspector's providers and queries; with provider or query, their parameters. "
        "Start here to discover what can be asked.",
        "inputSchema": schema({"provider": {"type": "string"}, "query": {"type": "string"}}),
        "query": "describe",
        "params": ["provider", "query"],
    },
    {
        "name": "inspector_query",
        "description": "Runs any inspector query by name (e.g. ecs.entities, sky.moon, land.weather_at, "
        "magic.fires, script.tasks) with its params and the shaping options. Every system the game "
        "has is covered by some provider: ask inspector_describe. Results are small by default: "
        "lists are paged at 20 items.",
        "inputSchema": schema(
            {"query": {"type": "string"}, "params": {"type": "object"}, **NEAR, **SHAPING}, ["query"]
        ),
    },
    {
        "name": "game_moon",
        "description": "The moon and its state only: position (null while down), phase, cycle_day, visible.",
        "inputSchema": schema(),
        "query": "sky.moon",
    },
    {
        "name": "game_find_objects",
        "description": "Objects within a radius of a point, nearest first: id, kind, label, position, distance.",
        "inputSchema": schema({**FIND, **NEAR, **SHAPING}, ["near", "radius"]),
        "query": "objects.find",
        "params": list(FIND),
    },
    {
        "name": "game_splash",
        "description": "Splashes within a radius of a point, nearest first, with their state: rings on the water "
        "(age, life, alpha) and splash particle effects (age, particles, closing).",
        "inputSchema": schema({**NEAR, **SHAPING}, ["near", "radius"]),
        "query": "particles.splash",
    },
    {
        "name": "game_entities",
        "description": "Entities by component, kind or label: ids, kinds, labels and positions (no components).",
        "inputSchema": schema({**FIND, **NEAR, **SHAPING}),
        "query": "ecs.entities",
        "params": list(FIND),
    },
    {
        "name": "game_entity",
        "description": "One entity: kind, label, position and component names; with components (names or "
        "\"all\"), their fields.",
        "inputSchema": schema(
            {"id": {"type": "integer"}, "components": {"description": "Component names, or \"all\""}, **SHAPING}, ["id"]
        ),
        "query": "ecs.entity",
        "params": ["id", "components"],
    },
    {
        "name": "game_state",
        "description": "Whether the game is paused, its turn, frame, speed and any stepping.",
        "inputSchema": schema(),
        "query": "game.state",
    },
    {
        "name": "game_pause",
        "description": "Pauses the game.",
        "inputSchema": schema(),
        "query": "game.pause",
    },
    {
        "name": "game_resume",
        "description": "Lets the game run.",
        "inputSchema": schema(),
        "query": "game.resume",
    },
    {
        "name": "game_step",
        "description": "Runs the game for some frames or turns (ten turns a second), then pauses it. Waits until "
        "the step is done unless wait is false. A land that loads during the step ends it there, paused at "
        "the start of the new land (last_step.ended_by_land_load). With fixed_ms each frame takes that long whatever the "
        "wall clock says (deterministic stepping for replays). After a step with fixed_ms the game stays held: no frame "
        "plays and the frame time stays fixed_ms until game_resume, game_frame_time or a step without fixed_ms, "
        "so a screenshot between steps shows the last stepped frame with no time added.",
        "inputSchema": schema(
            {
                "frames": {"type": "integer"},
                "turns": {"type": "integer"},
                "fixed_ms": {"type": "integer"},
                "wait": {"type": "boolean"},
            }
        ),
        "query": "game.step",
        "params": ["frames", "turns", "fixed_ms"],
    },
    {
        "name": "game_frame_time",
        "description": "Each frame takes a fixed time in ms from now on (0 for the wall clock again).",
        "inputSchema": schema({"ms": {"type": "integer"}}, ["ms"]),
        "query": "game.frame_time",
        "params": ["ms"],
    },
    {
        "name": "game_seed",
        "description": "The run's seed, pinned date and ticks. With seed: every random number the game draws starts "
        "again from it and the date is pinned (1 January 2001 unless date is given; wall_clock keeps "
        "the real date); each land or scenario loaded afterwards starts them again. Two identical runs: "
        "game_pause, game_frame_time, game_seed, load the land or scenario, game_step; compare ecs_hash.",
        "inputSchema": schema(
            {"seed": {"type": "integer"}, "date": {"type": "integer"}, "wall_clock": {"type": "boolean"}}
        ),
        "query": "game.seed",
        "params": ["seed", "date", "wall_clock"],
    },
    {
        "name": "ecs_hash",
        "description": "A hash of where every entity is (and of a component's fields when named), to compare runs. "
        "exclude leaves out entities with those components: [\"HandGrab\"] for the hand, which eases "
        "towards the pointer every frame drawn, paused or not. ids false leaves out the entities' "
        "ids, to compare two loads of a land.",
        "inputSchema": schema(
            {
                "component": {"type": "string"},
                "exclude": {"type": "array", "items": {"type": "string"}},
                "ids": {"type": "boolean"},
            }
        ),
        "query": "ecs.hash",
        "params": ["component", "exclude", "ids"],
    },
    {
        "name": "game_speed",
        "description": "Sets the game's speed: 1 is normal, 2 twice as fast.",
        "inputSchema": schema({"speed": {"type": "number"}}, ["speed"]),
        "query": "game.speed",
        "params": ["speed"],
    },
    {
        "name": "sim_state",
        "description": "The fast simulation mode, the fixed frame time, and the run record that the game writes.",
        "inputSchema": schema(),
        "query": "sim.state",
    },
    {
        "name": "sim_fast",
        "description": "Turns the fast simulation mode on or off: the game plays its frames one after the other and "
        "draws none (or one in draw_every). Each frame takes the fixed frame_ms (20 by default), so the "
        "turns are the same at any speed. until_turn stops the game there.",
        "inputSchema": schema(
            {
                "on": {"type": "boolean"},
                "draw_every": {"type": "integer"},
                "frame_ms": {"type": "integer"},
                "until_turn": {"type": "integer"},
            },
            ["on"],
        ),
        "query": "sim.fast",
        "params": ["on", "draw_every", "frame_ms", "until_turn"],
    },
    {
        "name": "sim_sample",
        "description": "The run record of the game now: the player's creature (desires, plan, action, beliefs, "
        "opinions, body, alignment, reaction, leash, friends), the counts, the hashes, and the problems "
        "in its values.",
        "inputSchema": schema(),
        "query": "sim.sample",
    },
    {
        "name": "sim_feedback",
        "description": "The player's hand strokes or slaps the player's creature as the button would, or lets go "
        "(kind release, or release true); the creature learns from the sum as the hand lets go.",
        "inputSchema": schema(
            {
                "kind": {"type": "string"},
                "id": {"type": "integer"},
                "part": {"type": "integer"},
                "height": {"type": "number"},
                "gentle": {"type": "boolean"},
                "release": {"type": "boolean"},
            },
            ["kind"],
        ),
        "query": "sim.feedback",
        "params": ["kind", "id", "part", "height", "gentle", "release"],
    },
    {
        "name": "game_scenarios",
        "description": "The testbed scenarios that can be loaded: id, name, facet, description.",
        "inputSchema": schema(SHAPING),
        "query": "game.scenarios",
    },
    {
        "name": "game_scenario_checks",
        "description": "The verdict of the checks that the last testbed scenario states about its own outcome (passed, "
        "failed or waiting) with a line for each check; null before it has one.",
        "inputSchema": schema(SHAPING),
        "query": "game.scenario_checks",
    },
    {
        "name": "game_load_scenario",
        "description": "Loads a testbed scenario on a fresh testbed by its id (see game_scenarios).",
        "inputSchema": schema({"id": {"type": "string"}}, ["id"]),
        "query": "game.scenario",
        "params": ["id"],
    },
    # Writes: each answers the small state that results, and is logged by the game and listed by inspector_writes
    {
        "name": "edit_kinds",
        "description": "The kinds of thing edit_create makes; with kind, that kind's types by number and name.",
        "inputSchema": schema({"kind": {"type": "string"}, **SHAPING}),
        "query": "edit.kinds",
        "params": ["kind"],
    },
    {
        "name": "edit_create",
        "description": "Makes a thing through the archetype the game makes it with (kinds: creature, villager, "
        "building, tree, feature, mobile_object, mobile_static, dispenser, miracle_bubble, animal). Answers "
        "its id, label, components and whether it is in its map cell and the physics.",
        "inputSchema": schema(
            {
                "kind": {"type": "string"},
                "type": {"description": "The type's number or name (edit_kinds)"},
                "position": {
                    "type": "array",
                    "items": {"type": "number"},
                    "description": "[x, z] on the land, or [x, y, z]",
                },
                "yaw": {"type": "number", "description": "Degrees about the up axis"},
            },
            ["kind", "type", "position"],
        ),
        "query": "edit.create",
        "params": ["kind", "type", "position", "yaw"],
    },
    {
        "name": "edit_move",
        "description": "Moves a thing as the game's tools do and refiles it in the map (a creature as the game moves one without a "
        "walk: on the land at the map position, its walk, look and pose reset); answers its place and cell.",
        "inputSchema": schema(
            {
                "id": {"type": "integer"},
                "position": {
                    "type": "array",
                    "items": {"type": "number"},
                    "description": "[x, z] on the land, or [x, y, z]",
                },
            },
            ["id", "position"],
        ),
        "query": "edit.move",
        "params": ["id", "position"],
    },
    {
        "name": "edit_turn",
        "description": "Turns a thing about the up axis by an angle in degrees.",
        "inputSchema": schema({"id": {"type": "integer"}, "yaw": {"type": "number"}}, ["id", "yaw"]),
        "query": "edit.turn",
        "params": ["id", "yaw"],
    },
    {
        "name": "edit_set",
        "description": "Sets one field of a component (a dotted path into nested values), its type checked; "
        "answers the field as it now is.",
        "inputSchema": schema(
            {
                "id": {"type": "integer"},
                "component": {"type": "string"},
                "field": {"type": "string"},
                "value": {
                    **ANY_VALUE,
                    "description": "Of the field's type, as JSON: a number, true or false, text, an array or an object",
                },
            },
            ["id", "component", "field", "value"],
        ),
        "query": "edit.set",
        "params": ["id", "component", "field", "value"],
    },
    {
        "name": "edit_add_component",
        "description": "Adds a component as it starts, then sets the given fields; answers the component.",
        "inputSchema": schema(
            {"id": {"type": "integer"}, "component": {"type": "string"}, "fields": {"type": "object"}},
            ["id", "component"],
        ),
        "query": "edit.add",
        "params": ["id", "component", "fields"],
    },
    {
        "name": "edit_remove_component",
        "description": "Takes a component off an entity; answers the components left.",
        "inputSchema": schema({"id": {"type": "integer"}, "component": {"type": "string"}}, ["id", "component"]),
        "query": "edit.remove_component",
        "params": ["id", "component"],
    },
    {
        "name": "edit_destroy",
        "description": "Takes a thing out through the game's own removal (its physics, sounds, map cells, home and "
        "town); a creature goes through the creature removal, which lets go of its leash, fight, the "
        "hand, its player's list (the next creature becomes the primary one), effects and what it "
        "carries. how=effect destroys it as an effect would (a villager dies, a building burns "
        "down; never a creature). Answers whether it still exists, is in its map cell or the physics.",
        "inputSchema": schema(
            {"id": {"type": "integer"}, "how": {"type": "string", "enum": ["remove", "effect"]}}, ["id"]
        ),
        "query": "edit.destroy",
        "params": ["id", "how"],
    },
    {
        "name": "ecs_references",
        "description": "Every component field that holds an entity id (gone or not): who holds it, the component and "
        "the field. Use after a destroy to check that nothing still points at it.",
        "inputSchema": schema({"id": {"type": "integer"}, **SHAPING}, ["id"]),
        "query": "ecs.references",
        "params": ["id"],
    },
    {
        "name": "creatures_fight",
        "description": "Starts a fight between two creatures as the scripts and the leash do; answers how it went.",
        "inputSchema": schema({"id": {"type": "integer"}, "opponent": {"type": "integer"}}, ["id", "opponent"]),
        "query": "creatures.fight",
        "params": ["id", "opponent"],
    },
    # The fight transcript and the fight autopilot
    {
        "name": "fights_transcripts",
        "description": "The creature fights the transcript recorded (number, the two creatures, start, end, record "
        "count), the record version and the folder for files. Kept only while the inspector runs.",
        "inputSchema": schema(),
        "query": "fights.transcripts",
    },
    {
        "name": "fights_transcript",
        "description": "One fight's records in order from an index (default the last fight): every press, move, "
        "action, blow (part, damage and its inputs), level change with its cause, miracle, stage, "
        "view change, script read, the end and what follows. Poll it with from=next while it runs.",
        "inputSchema": schema(
            {
                "fight": {"type": "integer"},
                "from": {"type": "integer"},
                "records": {"type": "integer"},
                "kinds": {"type": "string"},
            }
        ),
        "query": "fights.transcript",
    },
    {
        "name": "fights_clear_transcripts",
        "description": "Removes every recorded fight from the transcript.",
        "inputSchema": schema(),
        "query": "fights.clear_transcripts",
    },
    {
        "name": "fights_transcript_folder",
        "description": "Writes each fight from now on to fight-<number>.jsonl in a folder; an empty folder stops it.",
        "inputSchema": schema({"folder": {"type": "string"}}),
        "query": "fights.transcript_folder",
    },
    {
        "name": "autopilot_start",
        "description": "Starts the fight autopilot, which fights for the player with the real mouse every frame "
        "inside the game: policy lesson (the guide's lesson stages), aggressive, random (seed) or "
        "sequence (\"1:high,2.5:block,4:step_back\"). It double clicks into the arena to show the fight.",
        "inputSchema": schema(
            {
                "policy": {"type": "string", "enum": ["lesson", "aggressive", "random", "sequence"]},
                "seed": {"type": "integer"},
                "stage": {"type": "string"},
                "sequence": {"type": "string"},
                "enter_view": {"type": "boolean"},
            },
            ["policy"],
        ),
        "query": "autopilot.start",
    },
    {
        "name": "autopilot_stop",
        "description": "Stops the fight autopilot and gives the mouse back.",
        "inputSchema": schema(),
        "query": "autopilot.stop",
    },
    {
        "name": "autopilot_state",
        "description": "The fight autopilot's state: policy, lesson stage, phase, press and blow counts, its fight in "
        "the transcript and the lesson check.",
        "inputSchema": schema(),
        "query": "autopilot.state",
    },
    {
        "name": "autopilot_log",
        "description": "Each input the fight autopilot gave and each result it saw, from an index.",
        "inputSchema": schema({"from": {"type": "integer"}, "entries": {"type": "integer"}}),
        "query": "autopilot.log",
    },
    # Input made at the game's action layer, exactly as the player's mouse and keyboard reach it
    {
        "name": "input_state",
        "description": "The pointer, buttons held, the hand, what the cursor picks, the input lock and the input "
        "still to come.",
        "inputSchema": schema(),
        "query": "input.state",
    },
    {
        "name": "input_names",
        "description": "The action names (as the options screen names them) and the gesture names.",
        "inputSchema": schema(),
        "query": "input.names",
    },
    {
        "name": "input_pointer",
        "description": "Moves the pointer to a pixel, or to where a point of the world is on the screen, with a "
        "real mouse's timing: the motion event reaches the game this frame, the action map reads the "
        "pointer there from the next frame (timing=immediate for the old same-frame timing). Input "
        "reaches the game in the order asked for: asked while earlier input is still to come (a "
        "click's release, a drag), it starts the frame after it (answer: starts_frame).",
        "inputSchema": schema(
            {
                "screen": {"type": "array", "items": {"type": "number"}},
                "world": {"type": "array", "items": {"type": "number"}},
                "timing": TIMING_SCHEMA,
            }
        ),
        "query": "input.pointer",
        "params": ["screen", "world", "timing"],
    },
    {
        "name": "input_button",
        "description": "A mouse button (left, middle, right) where the pointer is: press, release, click or "
        "double_click (a click, then a second press and release counted as a double click). Waits "
        "behind input still to come, so a pointer move asked for next comes after the release.",
        "inputSchema": schema(
            {
                "button": {"type": "string", "enum": ["left", "middle", "right"]},
                "action": {"type": "string", "enum": ["press", "release", "click", "double_click"]},
                "timing": TIMING_SCHEMA,
            }
        ),
        "query": "input.button",
        "params": ["button", "action", "timing"],
    },
    {
        "name": "input_key",
        "description": "A key by SDL's name (\"L\", \"Space\", \"Left Shift\"): press, release or tap; or an action "
        "by name (input_names), pressed for a frame. Keys by name also reach the new player's name box "
        "while the game says it loads \"new player\".",
        "inputSchema": schema(
            {
                "key": {"type": "string"},
                "action": {"type": "string"},
                "how": {"type": "string", "enum": ["press", "release", "tap"]},
            }
        ),
        "query": "input.key",
        "params": ["key", "action", "how"],
    },
    {
        "name": "input_text",
        "description": "Types letters into the text box that has the focus (a name or a password), with no key "
        "pressed. The new player's name box of a game with a new profile folder takes them while the "
        "game says it loads \"new player\": type the name, then input_key Return.",
        "inputSchema": schema({"text": {"type": "string"}}, ["text"]),
        "query": "input.text",
        "params": ["text"],
    },
    {
        "name": "input_wheel",
        "description": "Turns the mouse wheel some notches (positive away from the player).",
        "inputSchema": schema({"notches": {"type": "integer"}}, ["notches"]),
        "query": "input.wheel",
        "params": ["notches"],
    },
    {
        "name": "input_drag",
        "description": "Holds a button and moves the pointer evenly to a point over some frames (30 by default), then "
        "lets go. With the mouse's timing (default) each step moves on from wherever the game put the "
        "cursor, as a hand on a real mouse would.",
        "inputSchema": schema(
            {
                "to": POINT_SCHEMA,
                "from": POINT_SCHEMA,
                "button": {"type": "string"},
                "frames": {"type": "integer"},
                "timing": TIMING_SCHEMA,
            },
            ["to"],
        ),
        "query": "input.drag",
        "params": ["to", "from", "button", "frames", "timing"],
    },
    {
        "name": "input_path",
        "description": "Moves the pointer through pixels, frames each, with a button held throughout or none. With "
        "the mouse's timing (default) each step moves on from wherever the game put the cursor.",
        "inputSchema": schema(
            {
                "points": {"type": "array", "items": {"type": "array"}},
                "button": {"type": "string"},
                "frames": {"type": "integer"},
                "timing": TIMING_SCHEMA,
            },
            ["points"],
        ),
        "query": "input.path",
        "params": ["points", "button", "frames", "timing"],
    },
    {
        "name": "input_gesture",
        "description": "Draws a gesture (input_names) through the recogniser as the hand would, in about a second. Its "
        "size on the screen is the same at each camera distance. The game forgets a path when the camera "
        "moves or the player's hand takes or lets go of a thing during the drawing: ask players.gestures "
        "(last_recognised, circle_seconds_left) afterwards, and draw again if nothing was recognised.",
        "inputSchema": schema({"name": {"type": "string"}, "hold_action": {"type": "boolean"}}, ["name"]),
        "query": "input.gesture",
        "params": ["name", "hold_action"],
    },
    {
        "name": "input_release",
        "description": "Lets go of every key and button and hands the pointer back; forgets input still to come.",
        "inputSchema": schema(),
        "query": "input.release",
    },
    {
        "name": "input_lock",
        "description": "Keeps the player's own mouse and keyboard out of the game: mode locked (always, the default) "
        "or auto (while an inspector client is connected, as the game starts). Ctrl+Alt+Shift+F12 "
        "on the keyboard always gives the game back to the human.",
        "inputSchema": schema({"mode": {"type": "string", "enum": ["locked", "auto"]}}),
        "query": "input.lock",
        "params": ["mode"],
    },
    {
        "name": "input_unlock",
        "description": "Lets the player's own mouse and keyboard into the game.",
        "inputSchema": schema(),
        "query": "input.unlock",
    },
    {
        "name": "input_record",
        "description": "start records the input made, by frame; stop answers the recording for input_replay.",
        "inputSchema": schema({"action": {"type": "string", "enum": ["start", "stop"]}}, ["action"]),
        "query": "input.record",
        "params": ["action"],
    },
    {
        "name": "input_replay",
        "description": "Makes a recording (input_record's events) again, frame for frame, from this frame on. Pass "
        "timing=immediate for recordings made before the mouse's timing (their events say no timing).",
        "inputSchema": schema(
            {"events": {"type": "array", "items": {"type": "object"}}, "timing": TIMING_SCHEMA}, ["events"]
        ),
        "query": "input.replay",
        "params": ["events", "timing"],
    },
    {
        "name": "inspector_writes",
        "description": "The last changes made through the inspector, newest first, and whether each was made.",
        "inputSchema": schema(SHAPING),
        "query": "writes",
    },
    # The main systems' named queries; every other system is reached through inspector_query (see describe)
    {
        "name": "physics_body",
        "description": "One object's body in the physics: place, velocity, mass, resting, who threw it.",
        "inputSchema": schema({"id": {"type": "integer"}, **SHAPING}, ["id"]),
        "query": "physics.body",
        "params": ["id"],
    },
    {
        "name": "physics_bodies",
        "description": "The physics' bodies within a radius of a point, nearest first.",
        "inputSchema": schema({**NEAR, **SHAPING}, ["near", "radius"]),
        "query": "physics.bodies",
    },
    {
        "name": "creature_desires",
        "description": "A creature's strongest desires (top 5 by default); id may be left out with one creature. "
        "Also the active desires with each source's value, threshold, part (drive this turn) and "
        "drive, the winner, and the change since the turn before while creature_plan records.",
        "inputSchema": schema({"id": {"type": "integer"}, "top": {"type": "integer"}, "sources": {"type": "boolean"}}),
        "query": "creature.desires",
        "params": ["id", "top", "sources"],
    },
    {
        "name": "creature_reactions",
        "description": "Whether a creature takes notice of reactions. A creature a script makes takes no notice: it "
        "reacts to nothing near it and catches nothing.",
        "inputSchema": schema({"id": {"type": "integer"}}),
        "query": "creature.reactions",
        "params": ["id"],
    },
    {
        "name": "creature_set_reactions",
        "description": "Debug tool: makes a creature take notice of reactions (notice true) or not (false).",
        "inputSchema": schema({"id": {"type": "integer"}, "notice": {"type": "boolean"}}, ["notice"]),
        "query": "creature.set_reactions",
        "params": ["id", "notice"],
    },
    # Orders to a creature, carried out by its own mind and body as the game's orders are (never a move of the thing)
    {
        "name": "creature_pick_up",
        "description": "The creature walks to a thing, picks it up and holds it (as a leash order on a thing it can "
        "lift), facing the player for 40 to 50 s. Refused when it cannot lift the thing or while a cut "
        "scene plays. Give it for a thing that is near: the creature gives up when it has not moved for "
        "50 turns on its way (a long route search can cause it), and the answer warns of a far thing.",
        "inputSchema": schema({"id": {"type": "integer"}, "object": {"type": "integer"}}, ["object"]),
        "query": "creature.pick_up",
        "params": ["id", "object"],
    },
    {
        "name": "creature_put_down",
        "description": "The creature lets go of what it carries: puts it down where it stands, or carries it to point "
        "[x, z] and puts it down there, or (throw true) throws it at the point.",
        "inputSchema": schema(
            {
                "id": {"type": "integer"},
                "point": {"type": "array", "items": {"type": "number"}},
                "throw": {"type": "boolean"},
            }
        ),
        "query": "creature.put_down",
        "params": ["id", "point", "throw"],
    },
    {
        "name": "creature_eat",
        "description": "The creature walks to a thing and eats from it: a storage pit (give the pit, not its food "
        "pile), a field, a tree or food itself; action names another eat action (e.g. EatAlive). The "
        "same limits as creature_pick_up hold: a near thing, and no cut scene.",
        "inputSchema": schema(
            {"id": {"type": "integer"}, "object": {"type": "integer"}, "action": {"type": "string"}}, ["object"]
        ),
        "query": "creature.eat",
        "params": ["id", "object", "action"],
    },
    {
        "name": "creature_plan",
        "description": "A creature's plan (desire, action, object, priority), activity and next agenda steps, the "
        "best plan of each desire, and the planner history (plan, outcome, the priority it had to "
        "beat). record true starts the read-only record of the mind each turn, false stops it.",
        "inputSchema": schema({"id": {"type": "integer"}, "record": {"type": "boolean"}, **SHAPING}),
        "query": "creature.plan",
        "params": ["id", "record"],
    },
    {
        "name": "creature_animation",
        "description": "The clips a creature's body plays now (developer log, starts with the inspector): per clip "
        "its layer (body, blend, face or gesture), spec-file index and name, time, speed (clip ms "
        "per turn ms), loop, weight and pair blend, and the cause (mind activity, plan action, agenda "
        "step, object action, fight stage).",
        "inputSchema": schema({"id": {"type": "integer"}}),
        "query": "creature.animation",
        "params": ["id"],
    },
    {
        "name": "creature_animation_history",
        "description": "The clips a creature's body played that stopped, newest last (up to 256): start and end turn, "
        "turns, speed and cause of each. last limits the count.",
        "inputSchema": schema({"id": {"type": "integer"}, "last": {"type": "integer"}, **SHAPING}),
        "query": "creature.animation_history",
        "params": ["id", "last"],
    },
    {
        "name": "creature_animation_problems",
        "description": "Clips asked of a creature's body that did not play: missing (the species lacks the clip: "
        "the body showed the stand, the action ended at once, or a face or gesture showed "
        "nothing) or refused (the body was playing "
        "another action), with turn, asker and repeats.",
        "inputSchema": schema({"id": {"type": "integer"}, **SHAPING}),
        "query": "creature.animation_problems",
        "params": ["id"],
    },
    {
        "name": "creature_animation_clear",
        "description": "Empties every creature's clip log; logging continues from the next turn.",
        "inputSchema": schema(),
        "query": "creature.animation_clear",
    },
    {
        "name": "map_cell",
        "description": "What stands in a map cell (10 by 10), as a search meets it: by a point in it or its cell.",
        "inputSchema": schema(
            {
                "position": {"type": "array", "items": {"type": "number"}},
                "cell": {"type": "array", "items": {"type": "integer"}},
                **SHAPING,
            }
        ),
        "query": "map.cell",
        "params": ["position", "cell"],
    },
    {
        "name": "map_shade",
        "description": "The land's shading of the last drawn frame: the clouds' shadows and the lights cast, the "
        "blocks they changed and those in view, and the shaded luminosity of the corners of a point's "
        "cell.",
        "inputSchema": schema({"position": {"type": "array", "items": {"type": "number"}}, **SHAPING}),
        "query": "map.shade",
        "params": ["position"],
    },
    {
        "name": "players_computer_nodes",
        "description": "Every node of one computer god's mind (its tree of needs): name, personality weight, suppression, "
        "how much it was wanted when last looked at, and the node above. player is a number (0 to 7) or a "
        "name such as PLAYER_TWO; name keeps only the nodes a script finds with it (ExpandInfluence). "
        "Pages with limit and cursor.",
        "inputSchema": schema(
            {"player": {"type": ["integer", "string"]}, "name": {"type": "string"}, **SHAPING}, ["player"]
        ),
        "query": "players.computer_nodes",
        "params": ["player", "name"],
    },
    {
        "name": "players_computer_attitudes",
        "description": "What one computer god's mind thinks of each player, as a script reads it and as the mind keeps "
        "it. player is a number (0 to 7) or a name such as PLAYER_TWO.",
        "inputSchema": schema({"player": {"type": ["integer", "string"]}}, ["player"]),
        "query": "players.computer_attitudes",
        "params": ["player"],
    },
    {
        "name": "town_homes",
        "description": "A town's buildings with who lives in each (town ids from town.list).",
        "inputSchema": schema({"id": {"type": "integer"}, **SHAPING}, ["id"]),
        "query": "town.homes",
        "params": ["id"],
    },
    {
        "name": "town_homeless",
        "description": "A town's people without a home.",
        "inputSchema": schema({"id": {"type": "integer"}, **SHAPING}, ["id"]),
        "query": "town.homeless",
        "params": ["id"],
    },
    {
        "name": "town_miracle",
        "description": "Debug only: gives a town a miracle or takes it away (magic type number or info name), "
        "as the land's scripts do. A town given one without a worship site gets its site going up "
        "(on the first land too unless any_land is false). Town ids from town.list.",
        "inputSchema": schema(
            {
                "id": {"type": "integer"},
                "magic": {"type": ["integer", "string"]},
                "enable": {"type": "boolean"},
                "with_plain": {"type": "boolean"},
                "all_levels": {"type": "boolean"},
                "open_site": {"type": "boolean"},
                "any_land": {"type": "boolean"},
            },
            ["id", "magic"],
        ),
        "query": "magic.town_miracle",
        "params": ["id", "magic", "enable", "with_plain", "all_levels", "open_site", "any_land"],
    },
    {
        "name": "magic_cast",
        "description": "Debug only: a player casts a miracle (magic type number or info name) at a position or on a "
        "thing (id), as the hand casts it. The hand's test comes first: can_cast is the whole test, meets_kind_rule "
        "the test of the miracle's kind with no influence. With test false, the miracle is cast all the same.",
        "inputSchema": schema(
            {
                "magic": {"type": ["integer", "string"]},
                "position": {"type": "array", "items": {"type": "number"}},
                "id": {"type": "integer"},
                "player": {"type": "integer"},
                "test": {"type": "boolean"},
            },
            ["magic"],
        ),
        "query": "magic.cast",
        "params": ["magic", "position", "id", "player", "test"],
    },
    {
        "name": "fire_light",
        "description": "Debug only: a thing (id) catches fire at its combustion temperature and a share (speed) of "
        "twice it more, or at an exact temperature. Under the combustion temperature the fire does not burn.",
        "inputSchema": schema(
            {"id": {"type": "integer"}, "speed": {"type": "number"}, "temperature": {"type": "number"}}, ["id"]
        ),
        "query": "magic.light_fire",
        "params": ["id", "speed", "temperature"],
    },
    {
        "name": "influence_hand",
        "description": "The hand's share of its player's influence: the influence where the hand is, at its own "
        "place and the player's own, and whether the hand is inside. With no player: the hand of "
        "the god of this computer.",
        "inputSchema": schema({"player": {"type": "integer"}}),
        "query": "influence.hand",
        "params": ["player"],
    },
    {
        "name": "particles_emitters",
        "description": "The running particle effects that follow an object (its entity id).",
        "inputSchema": schema({"owner": {"type": "integer"}, **SHAPING}, ["owner"]),
        "query": "particles.emitters",
        "params": ["owner"],
    },
    {
        "name": "particles_liquid",
        "description": "The pool of liquid particles (drops of blood and sick, dust, smoke, motes): the count of each "
        "kind and the drops that lie on the land.",
        "inputSchema": schema(SHAPING),
        "query": "particles.liquid",
    },
    {
        "name": "camera_state",
        "description": "Where the camera is (origin), what it looks at (focus), its yaw, pitch (degrees below the "
        "horizon) and distance, field of view, what moves it (world, creature, fight, temple, editor) "
        "and whether a camera path holds it.",
        "inputSchema": schema(SHAPING),
        "query": "camera.state",
    },
    {
        "name": "camera_set",
        "description": "Puts the camera somewhere at once. Give position and focus, or a focus ([x, z] on the land) "
        "with any of yaw/pitch/distance, or angles alone to turn about the focus; what isn't given is "
        "kept. Yaw 0 looks along +z, 90 along +x. Without override it moves the camera itself and is "
        "refused while a script or a camera path holds it; even when it succeeds, the answer's "
        "warnings say what will move it on at once (the camera fence or height limit the land's script "
        "set, or the creature's/temple's camera). Read warnings: if any, pass override: true to show "
        "the view there every frame until camera_release.",
        "inputSchema": schema(CAMERA_POSE),
        "query": "camera.set",
        "params": list(CAMERA_POSE),
    },
    {
        "name": "camera_frame",
        "description": "Puts the camera at once to look at an entity where it is now, from yaw/pitch/distance if "
        "given, the camera's own otherwise. For a picture of a moving entity use screenshot's frame. "
        "Like camera_set, answers warnings when something will move it on; override: true holds it.",
        "inputSchema": schema({"id": {"type": "integer"}, **CAMERA_UNITS}, ["id"]),
        "query": "camera.frame",
        "params": ["id", "yaw", "pitch", "distance"],
    },
    {
        "name": "camera_fly",
        "description": "Flies the camera somewhere as the bookmarks fly it (same parameters as camera_set).",
        "inputSchema": schema(CAMERA_POSE),
        "query": "camera.fly",
        "params": list(CAMERA_POSE),
    },
    {
        "name": "screenshot",
        "description": "A PNG of the screen at an exact frame (this one by default; in_frames or at_frame for later), "
        "the camera put for it if camera is given (as camera_set takes it), or looking at an entity "
        "where it is at that frame if frame is given (its id, or {id, yaw?, pitch?, distance?}): "
        "moving targets aren't missed. hide_gui leaves the debug windows out. Keep every picture: "
        "give feature (\"domain/feature\", as the progress tracker names them) and what (kebab-case), "
        "and it is saved by feature under the screenshot folder (E:/openblack/screenshots) and "
        "catalogued; without them it is temporary. Answers once the PNG is written whole "
        "(written: true), unless wait is false.",
        "inputSchema": schema(
            {
                "path": {"type": "string"},
                "in_frames": {"type": "integer"},
                "at_frame": {"type": "integer"},
                "camera": {"type": "object", "properties": CAMERA_POSE},
                "frame": {
                    "type": ["integer", "object"],
                    "description": "An entity to look at: its id, or {id, yaw?, pitch?, distance?}; not with camera",
                },
                "hide_gui": {"type": "boolean", "description": "Leave the debug windows out"},
                "feature": {
                    "type": "string",
                    "description": "Keep it by feature: \"domain/feature\", e.g. \"story/opening_cinematic\"",
                },
                "what": {"type": "string", "description": "With feature: a short kebab-case description"},
                "note": {"type": "string", "description": "With feature: a note for the catalogue"},
                "wait": {"type": "boolean", "description": "Wait for the file (true by default)"},
            }
        ),
        "query": "screenshot.take",
        "params": ["path", "in_frames", "at_frame", "camera", "frame", "hide_gui"],
    },
    {
        "name": "gui_windows",
        "description": "The debug windows and the game's own (menu with its page and buttons, skip_box: the "
        "start-of-game question with its OK, answers and the answer selected, tattoo_editor, cave): "
        "name, open.",
        "inputSchema": schema(SHAPING),
        "query": "gui.windows",
    },
    {
        "name": "gui_open",
        "description": "Opens a window by name (gui_windows); the menu opens with Escape as the player's does. When the "
        "game keeps the menu shut on Escape now (a cut scene, the start-of-game question, a video), "
        "no key is sent and the error gives the reason.",
        "inputSchema": schema({"window": {"type": "string"}}, ["window"]),
        "query": "gui.open",
        "params": ["window"],
    },
    {
        "name": "gui_close",
        "description": "Closes a window by name; the start-of-game question skip_box closes as the player closes "
        "it, its OK pressed (answering with the answer picked).",
        "inputSchema": schema({"window": {"type": "string"}}, ["window"]),
        "query": "gui.close",
        "params": ["window"],
    },
    {
        "name": "gui_press",
        "description": "Presses a button by its label: a debug window's (made at its next frame), or any control "
        "of the page the game's menu shows, or of its question (buttons, tabs, check boxes, sliders), "
        "of the start-of-game question skip_box (OK; an answer's radio by its text or normal, "
        "creature, story, old, cow) or of the tattoo_editor (OK, Cancel); the game's dialogs are clicked "
        "through the game's input, behind any input still to come; gui_windows lists them; path [n] "
        "for the n-th of a name. A "
        "debug button inside a table row or other scope needs path: the labels and numbers its window "
        "pushed before it. When another dialog takes the clicks, no click is sent and the error gives "
        "the reason.",
        "inputSchema": schema(
            {"window": {"type": "string"}, "button": {"type": "string"}, "path": {"type": "array"}},
            ["window", "button"],
        ),
        "query": "gui.press",
        "params": ["window", "button", "path"],
    },
    {
        "name": "level_list",
        "description": "The story lands and playgrounds the game can load, by name.",
        "inputSchema": schema(SHAPING),
        "query": "level.list",
    },
    {
        "name": "level_load",
        "description": "Loads a land by name: how=fresh (default) as the land menu does, scripts restarted; how=story "
        "through the story's own change of land, scripts going on. Answers once loaded.",
        "inputSchema": schema(
            {"name": {"type": "string"}, "how": {"type": "string", "enum": ["fresh", "story"]}}, ["name"]
        ),
        "query": "level.load",
        "params": ["name", "how"],
    },
    {
        "name": "level_testbed",
        "description": "Loads the empty creature testbed.",
        "inputSchema": schema(),
        "query": "level.testbed",
    },
    {
        "name": "script_scripts",
        "description": "The land's scripts whose names or files hold a text: name, file, type, parameters.",
        "inputSchema": schema({"name": {"type": "string"}, **SHAPING}),
        "query": "script.scripts",
        "params": ["name"],
    },
    {
        "name": "script_run",
        "description": "Starts a script or challenge by name; answers its task number (script.tasks lists tasks).",
        "inputSchema": schema({"name": {"type": "string"}}, ["name"]),
        "query": "script.run",
        "params": ["name"],
    },
    {
        "name": "script_globals",
        "description": "The scripts' global variables whose names hold a text: name, type, value.",
        "inputSchema": schema({"name": {"type": "string"}, **SHAPING}),
        "query": "script.globals",
        "params": ["name"],
    },
    {
        "name": "script_set_global",
        "description": "Sets a global variable by exact name, keeping its type.",
        "inputSchema": schema(
            {"name": {"type": "string"}, "value": {**ANY_VALUE, "description": "Of the global's type, as JSON"}},
            ["name", "value"],
        ),
        "query": "script.set_global",
        "params": ["name", "value"],
    },
    {
        "name": "script_call",
        "description": "Calls a script native by name or number as a script would, with args in order: numbers, "
        "true/false, texts such as a file name (\"Land1Zone2.exc\" or {\"string\": \"...\"}), "
        "[x, y, z], {\"object\": id}, {\"int\": n}, {\"float\": x}; checked against the "
        "count and types the language's table gives the native. raw=true pushes exactly the values given "
        "(every number typed with int/float) past that check, for a native that takes a different count. "
        "Answers what it gave back.",
        "inputSchema": schema({"native": {}, "args": {"type": "array"}, "raw": {"type": "boolean"}}, ["native"]),
        "query": "script.call",
        "params": ["native", "args", "raw"],
    },
    {
        "name": "audio_sounds",
        "description": "The sounds playing within a radius of a point, nearest first.",
        "inputSchema": schema({**NEAR, **SHAPING}, ["near", "radius"]),
        "query": "audio.sounds",
    },
]
# The tools choosing which running game this session talks to; they are answered by the adapter itself
GAME_TOOLS = [
    {
        "name": "inspector_games",
        "description": "The openblack games running on this machine with their inspector on: pid, port, worktree, "
        "build_type, land, started, whether each answers (responding), whether it is ready (not "
        "loading), and whether inspector_connect chose it. Games are found by the files they keep in "
        "the temporary directory (folders: every folder searched, the lane folders of "
        "E:/openblack/tmp among them); files of games that have gone are removed. outdated: this "
        "server runs older code than its file, so start it again. Looking doesn't lock any game's "
        "input.",
        "inputSchema": schema(),
    },
    {
        "name": "inspector_connect",
        "description": "Waits (up to 30 s) until the game named by worktree (its path, a path inside it, or its folder "
        "name), pid or port answers that it is ready, and answers it, or why not. It becomes the game "
        "for calls naming none only while it is the one game running: the session is shared by every "
        "agent, so with several games running every call must name its game (port, pid or worktree).",
        "inputSchema": schema(
            {"worktree": {"type": "string"}, "pid": {"type": "integer"}, "port": {"type": "integer"}}
        ),
    },
]
# The game's own descriptions of its queries (written by ctest's InspectorCoverage test from describe): every tool's
# parameters, their types and which are required come from them, so that they can't drift from the game
CATALOGUE_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "inspector_queries.json")
# How the game's parameter types are given to MCP
PARAMETER_TYPES = {
    "any": ANY_VALUE,
    "integer": {"type": "integer"},
    "number": {"type": "number"},
    "string": {"type": "string"},
    "boolean": {"type": "boolean"},
    "array": {"type": "array"},
    "object": {"type": "object"},
    "point": {"type": "array", "items": {"type": "number"}},
}


def read_catalogue(path=CATALOGUE_PATH):
    """The game's queries by name, as describe gives them; empty if the file isn't there"""
    try:
        with open(path, encoding="utf-8") as file:
            return {entry["query"]: entry for entry in json.load(file) if isinstance(entry, dict) and "query" in entry}
    except (OSError, ValueError):
        return {}


def parameter_schema(parameter):
    """A parameter of the game's description as a JSON schema"""
    # "integer|object", "string or array", 'array or "all"' (a quoted word is a string), "any"
    names = [name.strip() for part in str(parameter.get("type", "")).split("|") for name in part.split(" or ")]
    types = [{"type": "string"} if name.startswith('"') else PARAMETER_TYPES.get(name, {}) for name in names]
    if len(types) == 1:
        result = dict(types[0])
    else:
        listed = []
        for each in types:
            for name in each.get("type", []) if isinstance(each.get("type"), list) else [each.get("type")]:
                if name and name not in listed:
                    listed.append(name)
        result = {"type": listed}
    if parameter.get("description"):
        result["description"] = parameter["description"]
    return result


def schema_from_catalogue(tool, entry):
    """A tool's input schema from the game's description of its query: its parameters (a tool's own richer schema for
    one is kept), which are required, and near/radius when the query needs them; with the tool's options for the
    adapter itself (such as wait) kept"""
    own = tool["inputSchema"].get("properties", {})
    properties = {}
    required = []
    names = []
    for parameter in entry.get("parameters", []):
        name = parameter.get("name")
        if not name:
            continue
        names.append(name)
        generated = parameter_schema(parameter)
        properties[name] = {**generated, **own[name]} if name in own else generated
        if parameter.get("required"):
            required.append(name)
    if entry.get("needs_near"):
        properties.update({key: own.get(key, value) for key, value in NEAR.items()})
        required += [key for key in NEAR if key not in required]
    for key, value in own.items():
        properties.setdefault(key, value)
    tool["inputSchema"] = schema(properties, required)
    # Which arguments go to the game as the query's parameters: the game's, and any the tool named itself
    tool["params"] = names + [name for name in tool.get("params", []) if name not in names]


CATALOGUE = read_catalogue()
for _tool in TOOLS:
    if _tool.get("query") in CATALOGUE:
        schema_from_catalogue(_tool, CATALOGUE[_tool["query"]])

# Every game tool names the game it goes to: one MCP session is shared by every agent using it, so a game chosen
# once for the session (inspector_connect) could be another agent's by the time a call is made. With several games
# running, a call without one of these is refused.
SELECTOR = {
    "port": {"type": "integer", "description": "The game to ask, by its inspector's port"},
    "pid": {"type": "integer", "description": "The game to ask, by its process id"},
    "worktree": {
        "type": "string",
        "description": "The game to ask, by its worktree: path, a path inside it, or folder name",
    },
}
SELECTOR_KEYS = tuple(SELECTOR)
# How long a call waits while the game loads (its data, a land, a testbed scenario), unless it says otherwise: a Debug
# build takes a while
DEFAULT_LOAD_WAIT = 120.0
WAIT_MS = {
    "wait_ms": {
        "type": "integer",
        "description": "Milliseconds to wait while the game loads before giving up (120000 by "
        "default; 0 answers at once that it is loading)",
    }
}
for _tool in TOOLS:
    # A copy: several tools share their properties' dictionaries
    _tool["inputSchema"]["properties"] = {**_tool["inputSchema"]["properties"], **SELECTOR, **WAIT_MS}
TOOLS_BY_NAME = {tool["name"]: tool for tool in TOOLS}
SHAPING_KEYS = set(SHAPING) | set(NEAR)
# Parameters newer than some games still running: a game whose description of the query lacks one is an older build,
# and is told so rather than silently ignoring it
NEWER_PARAMETERS = {"screenshot.take": ["frame", "hide_gui", "feature", "what", "note", "root"]}
OLDER_BUILD = "merge master into its branch and rebuild it for this"
# How a PNG ends: its IEND chunk, empty, with its CRC
PNG_END = b"IEND\xaeB`\x82"
# A connection nothing has used for this long is closed, so that a game an agent has finished with lets its player's
# input in again
IDLE_SECONDS = 60.0


# Where lanes keep their temporary files (the project's rule), searched whatever temporary folder this adapter has
LANE_TEMP_FOLDER = "E:/openblack/tmp"
FOLDER_NAME = "openblack-inspector"


def lane_folders(lane_root=LANE_TEMP_FOLDER):
    """The discovery folders of games that a lane started with its own temporary folder under the lane root
    (TMP=E:/openblack/tmp/<lane>): openblack-inspector in each folder one level down, where there is one"""
    try:
        entries = list(os.scandir(lane_root))
    except OSError:
        return []
    folders = []
    for entry in entries:
        try:
            if not entry.is_dir():
                continue
        except OSError:
            continue
        folder = os.path.join(entry.path, FOLDER_NAME)
        if os.path.isdir(folder):
            folders.append(folder)
    return sorted(folders)


def unique_folders(folders):
    """The folders in their order, each once however it is written"""
    unique = []
    seen = set()
    for folder in folders:
        key = os.path.normcase(os.path.normpath(folder))
        if key not in seen:
            seen.add(key)
            unique.append(folder)
    return unique


def discovery_folders(environment=None, default_temp=None, lane_root=LANE_TEMP_FOLDER):
    """Every folder a running game can keep its file in, first the one this adapter's own temporary directory gives.
    A game keeps its file in openblack-inspector under its own temporary directory (TMP or TEMP), or in the folder
    named by OPENBLACK_INSPECTOR_FOLDER. Lanes start games with TMP on E:, either the lane root or a folder of the lane
    in it, so these folders are searched too. Lanes make new folders all the time: ask again for each search."""
    environment = os.environ if environment is None else environment
    roots = [default_temp if default_temp is not None else tempfile.gettempdir()]
    roots += [environment.get(name) for name in ("TMP", "TEMP", "TMPDIR")]
    roots.append(lane_root)
    folders = []
    explicit = environment.get("OPENBLACK_INSPECTOR_FOLDER")
    if explicit:
        folders.append(explicit)
    folders += [os.path.join(root, FOLDER_NAME) for root in roots if root]
    folders += lane_folders(lane_root)
    return unique_folders(folders)


# This adapter's file. An MCP server keeps the code that it loaded when it started, so a server that runs long misses
# later fixes of its file until its client starts it again.
ADAPTER_FILE = os.path.abspath(__file__)


def file_time(path):
    try:
        return os.path.getmtime(path)
    except OSError:
        return None


# When the file was last changed as this process loaded it
ADAPTER_LOADED_TIME = file_time(ADAPTER_FILE)


def outdated_note(path=ADAPTER_FILE, loaded=None):
    """Why the answers of this server can be wrong when its file changed after it started, else none"""
    loaded = ADAPTER_LOADED_TIME if loaded is None else loaded
    now = file_time(path)
    if loaded is None or now is None or now <= loaded:
        return None
    return (
        f"this inspector server runs older code than its file {path}, which changed after the server started: "
        f"start the MCP server again (/mcp, reconnect openblack-inspector) to use the new code"
    )


def discovery_folder():
    """The first folder games keep their files in, as the game has it"""
    return discovery_folders()[0]


def read_all_games(folders, alive=None):
    """The games of every folder, by pid; a game found in two folders counts once"""
    alive = pid_alive if alive is None else alive
    games = {}
    for folder in folders:
        for game in read_games(folder, alive):
            games.setdefault(game["pid"], game)
    return sorted(games.values(), key=lambda game: game["pid"])


def whole_number(value):
    """A pid or a port as a whole number, however it came (77120, 77120.0 or "77120"); anything else as it is"""
    if isinstance(value, bool):
        return value
    if isinstance(value, float) and value.is_integer():
        return int(value)
    if isinstance(value, str) and value.strip().isdigit():
        return int(value.strip())
    return value


def pid_alive(pid):
    """Whether a process of that id runs now. Only a process known to be gone counts as not running: a game's file is
    removed on this, so a process that merely can't be asked (another user's, or a failing call) counts as running"""
    if not isinstance(pid, int) or pid <= 0:
        return False
    if os.name == "nt":
        import ctypes
        from ctypes import wintypes

        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.OpenProcess.restype = wintypes.HANDLE
        kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        kernel32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
        kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
        process_query_limited_information = 0x1000
        still_active = 259
        error_invalid_parameter = 87
        handle = kernel32.OpenProcess(process_query_limited_information, False, pid)
        if not handle:
            # No such process is the one answer meaning it has gone; another user's can't be opened but is there
            return ctypes.get_last_error() != error_invalid_parameter
        try:
            code = wintypes.DWORD()
            if not kernel32.GetExitCodeProcess(handle, ctypes.byref(code)):
                return True
            return code.value == still_active
        finally:
            kernel32.CloseHandle(handle)
    try:
        os.kill(pid, 0)
    except PermissionError:
        return True
    except OSError:
        return False
    return True


def remove_stale_shots(folder, alive=pid_alive):
    """Removes the picture folders (shots/<pid>) of games whose processes have gone; anything else is left"""
    shots = os.path.join(folder, "shots")
    try:
        names = os.listdir(shots)
    except OSError:
        return
    for name in names:
        path = os.path.join(shots, name)
        if not name.isdigit() or int(name) == 0 or not os.path.isdir(path) or alive(int(name)):
            continue
        shutil.rmtree(path, ignore_errors=True)


def read_games(folder, alive=pid_alive):
    """The games whose files are in the folder and whose processes run, by pid. Files and picture folders of games
    that have gone are removed; files that aren't a game's, or can't be read, are left."""
    remove_stale_shots(folder, alive)
    games = []
    try:
        names = os.listdir(folder)
    except OSError:
        return games
    for name in names:
        stem, extension = os.path.splitext(name)
        if extension != ".json" or not stem.isdigit() or int(stem) == 0:
            continue
        pid = int(stem)
        path = os.path.join(folder, name)
        if not alive(pid):
            try:
                os.remove(path)
            except OSError:
                pass
            continue
        record = read_record(path)
        if record is None:
            continue
        record["pid"] = whole_number(record.get("pid"))
        record["port"] = whole_number(record.get("port"))
        if record["pid"] != pid or not isinstance(record["port"], int):
            continue
        games.append(record)
    games.sort(key=lambda game: game["pid"])
    return games


def read_record(path, attempts=10):
    """A game's file as a dict; none if it can't be read. A game rewrites its file (on a change of land) while another
    reader may hold it, so a read that fails is tried again a few times before the game is left out of the list"""
    for attempt in range(attempts):
        try:
            with open(path, encoding="utf-8") as file:
                record = json.load(file)
            return record if isinstance(record, dict) else None
        except FileNotFoundError:
            return None
        except (OSError, ValueError):
            if attempt + 1 < attempts:
                time.sleep(0.02)
    return None


def read_line(connection, buffer, wanted, timeout):
    """The answer of that id from a socket, and what is left of the buffer; None when the time is up"""
    deadline = time.monotonic() + timeout
    while True:
        end = buffer.find(b"\n")
        if end >= 0:
            line, buffer = buffer[:end], buffer[end + 1 :]
            try:
                answer = json.loads(line.decode("utf-8", errors="replace"))
            except ValueError:
                continue
            if isinstance(answer, dict) and answer.get("id") == wanted:
                return answer, buffer
            continue
        left = deadline - time.monotonic()
        if left <= 0:
            return None, buffer
        connection.settimeout(left)
        try:
            chunk = connection.recv(65536)
        except TimeoutError:
            return None, buffer
        if not chunk:
            raise OSError("the game closed the connection")
        buffer += chunk


def ping(port, timeout):
    """What the game on a port says of itself, None if nothing answers. A ping doesn't lock the game's input."""
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=timeout) as connection:
            connection.sendall(b'{"id": 0, "query": "ping"}\n')
            answer, _ = read_line(connection, b"", 0, timeout)
    except OSError:
        return None
    if answer is None or not answer.get("ok") or not isinstance(answer.get("result"), dict):
        return None
    return answer["result"]


def is_ready(identity):
    """Whether a ping's answer says the game serves its frames: older games don't say, and answer only when they do"""
    return identity is not None and identity.get("ready", True) is not False


def normalise_path(path):
    return os.path.normcase(os.path.normpath(path.replace("\\", "/")))


def worktree_matches(game_worktree, wanted):
    """A game's worktree is wanted by its path, a path inside it, or its folder's name"""
    if not game_worktree or not wanted:
        return False
    game_path = normalise_path(game_worktree)
    wanted_path = normalise_path(wanted)
    if wanted_path == game_path or wanted_path.startswith(game_path.rstrip(os.sep) + os.sep):
        return True
    return os.path.normcase(os.path.basename(game_path)) == os.path.normcase(wanted.strip("/\\"))


def game_matches_worktree(game, wanted):
    """A game is wanted by its worktree; a game that couldn't tell its worktree (an older build living apart from its
    worktree) by a folder of its executable's path named as wanted, as E:/openblack/builds/<worktree>/bin/Debug"""
    if worktree_matches(game.get("worktree") or "", wanted):
        return True
    if game.get("worktree") or not game.get("executable") or not wanted:
        return False
    name = os.path.normcase(wanted.strip("/\\"))
    if not name or os.sep in name or "/" in name:
        return False
    folders = normalise_path(game["executable"]).split(os.sep)
    return any(os.path.normcase(folder) == name for folder in folders[:-1])


def describe_game(game):
    return (
        f"pid {game.get('pid', '?')} port {game['port']} worktree {game.get('worktree') or '?'} "
        f"land {game.get('land') or '-'}"
    )


def gone_note(game):
    """What an error says of a game that ran and whose process has gone since"""
    return (
        f"the game {describe_game(game)} has ended: its process is gone. A game started with -n stops after that "
        f"number of frames, and with --background it can run hundreds of frames each second"
    )


def game_tag(game):
    """How an answer names the game it came from"""
    return {key: game[key] for key in ("pid", "port", "worktree") if game.get(key) is not None}


def select_game(games, port=None, pid=None, worktree=None):
    """The one game a selection names among those running, or why there is none"""
    candidates = games
    # A pid or a port may come as text or a float from a client: both sides compare as whole numbers
    port = whole_number(port)
    pid = whole_number(pid)
    if port is not None:
        candidates = [game for game in candidates if whole_number(game.get("port")) == port]
    if pid is not None:
        candidates = [game for game in candidates if whole_number(game.get("pid")) == pid]
    if worktree is not None:
        candidates = [game for game in candidates if game_matches_worktree(game, worktree)]
    wanted = ", ".join(
        f"{key} {value}" for key, value in (("port", port), ("pid", pid), ("worktree", worktree)) if value is not None
    )
    if not candidates:
        running = "; ".join(describe_game(game) for game in games) or "none"
        return None, f"no running game with {wanted}; running: {running}"
    if len(candidates) > 1:
        listed = "; ".join(describe_game(game) for game in candidates)
        return None, f"{len(candidates)} games match {wanted}, choose one by pid: {listed}"
    return candidates[0], None


class GameError(ConnectionError):
    """A call that couldn't be made to the game it names, or whose answer came from another"""


class InspectorConnection:
    """One line in, one line out, to one game. The socket is reopened whenever the game has gone; each time, a ping on
    it checks that the game answering is the one meant (a port can be reused by a game started later), so that no
    answer comes from another game. Answers name the game they came from, as newer games do themselves."""

    def __init__(self, game, timeout, alive=pid_alive, load_timeout=None, describe=None):
        # The game meant: its port, and its pid and worktree when known
        self.game = dict(game)
        self.port = game["port"]
        self.timeout = timeout
        self.load_timeout = load_timeout if load_timeout is not None else max(DEFAULT_LOAD_WAIT, timeout * 6)
        self.alive = alive
        self.describe = describe
        self.socket = None
        self.buffer = b""
        self.next_id = 1
        self.used = time.monotonic()
        # The game's own description of queries, by query: the names of their parameters (None if it has none)
        self.descriptions = {}

    def close(self):
        if self.socket is not None:
            self.socket.close()
        self.socket = None
        self.buffer = b""

    def tag(self):
        return game_tag(self.game)

    def _process_alive(self):
        return self.game.get("pid") is not None and self.alive(self.game["pid"])

    def _open(self):
        self.descriptions = {}
        try:
            self.socket = socket.create_connection(("127.0.0.1", self.port), timeout=self.timeout)
        except OSError as error:
            hint = self.describe() if self.describe is not None else ""
            raise GameError(
                f"no inspector on 127.0.0.1:{self.port} ({error}); start the game with --inspect-port 0 "
                f"in a build with OPENBLACK_INSPECTOR{hint}"
            ) from error
        # Which game this is: a ping takes no control of it. A game busy loading (an older one, which can't answer
        # meanwhile) is waited for while its process runs.
        self.socket.sendall(b'{"id": 0, "query": "ping"}\n')
        answer, self.buffer = self._wait(0)
        identity = answer.get("result") if answer.get("ok") else None
        pid = identity.get("pid") if isinstance(identity, dict) else None
        if self.game.get("pid") is not None and pid is not None and pid != self.game["pid"]:
            self.close()
            raise GameError(
                f"port {self.port} is now answered by another game (pid {pid}), not pid "
                f"{self.game['pid']}; inspector_games lists the running games"
            )
        if pid is not None:
            self.game["pid"] = pid
            if isinstance(identity.get("worktree"), str) and identity["worktree"]:
                self.game["worktree"] = identity["worktree"]

    def _wait(self, wanted):
        """The answer of that id: waits longer while the game's process runs, as it may be loading a land"""
        answer, self.buffer = read_line(self.socket, self.buffer, wanted, self.timeout)
        if answer is None and self._process_alive():
            answer, self.buffer = read_line(
                self.socket, self.buffer, wanted, max(0.0, self.load_timeout - self.timeout)
            )
        if answer is None:
            self.close()
            waited = self.load_timeout if self._process_alive() else self.timeout
            raise GameError(
                f"the game ({describe_game(self.game)}) didn't answer in {waited:.0f} s: busy loading, "
                f"or stuck (a dialog?)"
            )
        return answer, self.buffer

    def request(self, request):
        self.used = time.monotonic()
        request = dict(request)
        request["id"] = self.next_id
        self.next_id += 1
        line = (json.dumps(request) + "\n").encode("utf-8")
        for attempt in range(2):
            try:
                if self.socket is None:
                    self._open()
                self.socket.sendall(line)
                answer, self.buffer = self._wait(request["id"])
                break
            except GameError:
                raise
            except OSError as error:
                # A socket left from a game that has gone: open it again once
                self.close()
                if attempt == 1:
                    raise GameError(f"lost the game ({describe_game(self.game)}): {error}") from error
        answered_by = answer.get("game")
        if (
            isinstance(answered_by, dict)
            and self.game.get("pid") is not None
            and answered_by.get("pid") not in (None, self.game["pid"])
        ):
            raise GameError(
                f"an answer came from another game (pid {answered_by.get('pid')}) than the one asked "
                f"({describe_game(self.game)}); nothing was taken from it"
            )
        if not isinstance(answered_by, dict):
            # An older game doesn't name itself: the adapter does, from the ping it checked
            answer["game"] = self.tag()
        return answer


def parameters_of(connection, query):
    """The names of a query's parameters as the game describes it; None if it doesn't know the query"""
    if query not in connection.descriptions:
        answer = connection.request({"query": "describe", "params": {"query": query}})
        result = answer.get("result") if answer.get("ok") else None
        connection.descriptions[query] = (
            None
            if not isinstance(result, dict)
            else {parameter.get("name") for parameter in result.get("parameters", []) if isinstance(parameter, dict)}
        )
    return connection.descriptions[query]


def png_written(path, since):
    """Whether a PNG has been written whole at the path since then"""
    try:
        if os.path.getmtime(path) < since:
            return False
        with open(path, "rb") as file:
            file.seek(0, os.SEEK_END)
            if file.tell() < len(PNG_END):
                return False
            file.seek(-len(PNG_END), os.SEEK_END)
            return file.read() == PNG_END
    except OSError:
        return False


class Session:
    """The games this adapter talks to. Every call finds its game anew from what it names, so that agents sharing the
    session never get each other's game: with several games running, a call naming none is refused."""

    def __init__(
        self,
        default_port,
        timeout,
        folder=None,
        alive=pid_alive,
        ping_timeout=2.0,
        ready_timeout=30.0,
        load_timeout=None,
    ):
        self.default_port = default_port
        self.timeout = timeout
        # The one folder the caller named (tests), else every folder that discovery_folders finds at each search
        self.folder = folder
        # Folders that games told of in their pings, which no search covers: searched from then on
        self.learned_folders = []
        # Every game this session found, by pid, so that a call to a game that has ended says so
        self.seen = {}
        self.alive = alive
        self.ping_timeout = ping_timeout
        self.ready_timeout = ready_timeout
        self.load_timeout = load_timeout if load_timeout is not None else max(DEFAULT_LOAD_WAIT, timeout * 6)
        # What inspector_connect chose ({"port"|"pid"|"worktree": value}), used only while it can't be mistaken
        self.selection = None
        # Chosen by whoever started the adapter (its command line): it is that caller's own, so always followed
        self.pinned = None
        # Where kept pictures go, when the adapter was told (--screenshot-root): given to the game with each kept one
        self.screenshot_root = None
        # Open connections by game, kept so that a game driven call after call stays locked to its agent
        self.connections = {}

    def close(self):
        for connection in self.connections.values():
            connection.close()
        self.connections = {}

    def folders(self):
        """The folders searched now for the files of running games"""
        folders = [self.folder] if self.folder else discovery_folders()
        return unique_folders(folders + self.learned_folders)

    def _read_games(self):
        """The running games, each remembered by its pid"""
        games = read_all_games(self.folders(), self.alive)
        for game in games:
            self.seen[game["pid"]] = dict(game)
        return games

    def _learn(self, identity):
        """Searches the folder of the file that a game named in its ping from now on, when no search covers it"""
        named = identity.get("discovery_file") if isinstance(identity, dict) else None
        if not isinstance(named, str) or not named:
            return
        folder = os.path.dirname(named)
        if folder and not any(
            os.path.normcase(os.path.normpath(folder)) == os.path.normcase(os.path.normpath(known))
            for known in self.folders()
        ):
            self.learned_folders.append(folder)

    def _ended(self, selection):
        """The games this session found that the selection names and whose processes have gone since"""
        return [
            game
            for game in self.seen.values()
            if select_game([game], **selection)[0] is not None and not self.alive(game["pid"])
        ]

    def _explain(self, selection, error):
        """The error of a selection that found no game, with why: a game it named has ended, or this server is old"""
        ended = self._ended(selection)
        if ended:
            error = gone_note(max(ended, key=lambda game: game.get("started") or 0)) + "; " + error
        note = outdated_note()
        if note is not None:
            error += "; " + note
        return error

    def _running_hint(self):
        games = self._read_games()
        if not games:
            return ""
        return "; running games: " + "; ".join(describe_game(game) for game in games)

    def _connection(self, game):
        """The open connection to a game, made if there is none; a game restarted on another port gets a new one"""
        key = game.get("pid") or ("port", game["port"])
        connection = self.connections.get(key)
        if connection is not None and connection.port != game["port"]:
            connection.close()
            connection = None
        if connection is None:
            connection = InspectorConnection(
                game, self.timeout, alive=self.alive, load_timeout=self.load_timeout, describe=self._running_hint
            )
            self.connections[key] = connection
        return connection

    def _close_idle(self):
        now = time.monotonic()
        for key, connection in list(self.connections.items()):
            if now - connection.used > IDLE_SECONDS:
                connection.close()
                del self.connections[key]

    def find(self, selection):
        """The game a selection names, or why there is none. A port that no file names is still a game when something
        answers a ping on it (a game too old to keep a file)."""
        games = self._read_games()
        game, error = select_game(games, **selection)
        if game is None and set(selection) == {"port"}:
            identity = ping(selection["port"], self.ping_timeout)
            if identity is None:
                return None, self._explain(selection, error)
            self._learn(identity)
            game = {"port": selection["port"], "pid": identity.get("pid"), "worktree": identity.get("worktree")}
            if isinstance(game["pid"], int):
                self.seen.setdefault(game["pid"], dict(game))
        elif game is None:
            error = self._explain(selection, error)
        return game, error

    def target(self, arguments):
        """The game a call goes to: the one it names; else the one the adapter was started for; else the only one
        running; else the connected or default port when no game keeps a file. Several running and none named: why
        it was refused."""
        selection = {key: arguments[key] for key in SELECTOR_KEYS if arguments.get(key) is not None}
        if not selection and self.pinned is not None:
            selection = self.pinned
        if selection:
            return self.find(selection)
        games = self._read_games()
        if len(games) > 1:
            listed = "; ".join(describe_game(game) for game in games)
            return None, (
                f"{len(games)} games are running: name the one meant with port, pid or worktree in every "
                f"call (the session is shared by every agent, so inspector_connect doesn't choose for "
                f"you). Running: {listed}"
            )
        if len(games) == 1:
            return games[0], None
        if self.selection is not None:
            return self.find(self.selection)
        return {"port": self.default_port}, None

    def games(self):
        """The running games, each with whether it answers, whether it is ready, and whether it is the connected one"""
        games = self._read_games()
        connected = self.selection or {}
        for game in games:
            identity = ping(game["port"], self.ping_timeout)
            self._learn(identity)
            # A port answering for another process is a reused port, not this game
            game["responding"] = identity is not None and identity.get("pid", game["pid"]) == game["pid"]
            game["ready"] = game["responding"] and is_ready(identity)
            if identity is not None and identity.get("loading"):
                game["loading"] = identity["loading"]
            game["connected"] = bool(connected) and select_game([game], **connected)[0] is not None
        return games

    def wait_until_ready(self, selection):
        """The game a selection names once it answers that it is ready, or why not: a game just started may have no
        file yet, not listen yet, or be loading"""
        deadline = time.monotonic() + self.ready_timeout
        while True:
            game, error = self.find(selection)
            if game is None and self._ended(selection):
                # A game that has ended does not come back: say so now, not after the wait
                return None, error
            identity = ping(game["port"], self.ping_timeout) if game is not None else None
            if identity is not None and game.get("pid") is not None and identity.get("pid") not in (None, game["pid"]):
                error = f"port {game['port']} is answered by pid {identity.get('pid')}, not {game['pid']}"
            elif is_ready(identity):
                return game, None
            elif game is not None:
                error = f"the game ({describe_game(game)}) " + (
                    f"is loading {identity['loading']}"
                    if identity is not None and identity.get("loading")
                    else "isn't answering yet"
                )
            if time.monotonic() > deadline:
                return None, f"{error}; waited {self.ready_timeout:.0f} s, try again"
            time.sleep(0.25)

    def connect(self, port=None, pid=None, worktree=None):
        """Chooses the game calls go to while it is the only one running, once it is ready; answers what was chosen,
        or why not"""
        selection = {
            key: value for key, value in (("port", port), ("pid", pid), ("worktree", worktree)) if value is not None
        }
        if not selection:
            self.selection = None
            return {"ok": True, "result": {"connected": {"port": self.default_port}, "default": True}}
        game, error = self.wait_until_ready(selection)
        if game is None:
            return {"ok": False, "error": error}
        self.selection = selection
        result = {"connected": game}
        running = self._read_games()
        if len(running) > 1:
            result["note"] = (
                f"{len(running)} games are running: every call must still name its game (port, pid or "
                f"worktree), because this session is shared by every agent"
            )
        return {"ok": True, "result": result, "game": game_tag(game)}

    def call(self, name, arguments):
        if name == "inspector_games":
            result = {"games": self.games(), "selection": self.selection, "folders": self.folders()}
            note = outdated_note()
            if note is not None:
                result["outdated"] = note
            return {"ok": True, "result": result}
        if name == "inspector_connect":
            return self.connect(arguments.get("port"), arguments.get("pid"), arguments.get("worktree"))
        tool = TOOLS_BY_NAME.get(name)
        if tool is None:
            return {"ok": False, "error": f"no tool {name}"}
        try:
            request = build_request(tool, arguments)
        except ValueError as error:
            return {"ok": False, "error": str(error)}
        return self.send(
            request,
            wait_step=name == "game_step" and arguments.get("wait", True),
            target=arguments,
            wait_file=name == "screenshot" and arguments.get("wait", True),
            load_wait=load_wait_of(arguments),
        )

    def send(self, request, wait_step=False, target=None, wait_file=False, load_wait=None):
        """A request to the game a call names, waiting while the game loads (load_wait seconds, the session's by
        default); the answer names the game"""
        load_wait = self.load_timeout if load_wait is None else load_wait
        self._close_idle()
        game, error = self.target(target or {})
        if game is None:
            return {"ok": False, "error": error}
        connection = self._connection(game)
        # A kept picture goes to the adapter's screenshot folder when it was given one and the call names none
        if (
            self.screenshot_root
            and request.get("query") == "screenshot.take"
            and "feature" in request.get("params", {})
            and "root" not in request["params"]
        ):
            request = {**request, "params": {**request["params"], "root": self.screenshot_root}}
        # A game too old for a parameter is told so, rather than leaving it out of what it does
        newer = [name for name in NEWER_PARAMETERS.get(request["query"], []) if name in request.get("params", {})]
        if newer:
            known = parameters_of(connection, request["query"])
            missing = [name for name in newer if known is not None and name not in known]
            if missing:
                return {
                    "ok": False,
                    "game": connection.tag(),
                    "error": f"this game is an older build: {request['query']} doesn't take "
                    f"{', '.join(missing)}; {OLDER_BUILD}",
                }
        asked_at = time.time()
        answer = request_until_loaded(connection, request, load_wait)
        if not answer.get("ok") and str(answer.get("error", "")).startswith(("no query ", "no provider ")):
            if request["query"] in CATALOGUE:
                # The adapter knows the query: the game is older than it
                answer["error"] += f" (this game is an older build than the adapter: {OLDER_BUILD})"
            else:
                answer["error"] += suggestions(request["query"])
        # A picture is answered once its file is whole, which the game writes a few frames on
        if wait_file and answer.get("ok") and isinstance(answer.get("result"), dict) and answer["result"].get("path"):
            path = answer["result"]["path"]
            deadline = time.monotonic() + self.timeout * 3
            failure = None
            next_check = time.monotonic() + 0.25
            while not png_written(path, asked_at - 1.0) and time.monotonic() < deadline:
                # A picture the game gives up (its camera never stayed put, the renderer never gave it back) is said at
                # once, with why, rather than waited for
                if time.monotonic() >= next_check:
                    failure = picture_failure(connection, path)
                    if failure is not None:
                        break
                    next_check = time.monotonic() + 0.25
                time.sleep(0.05)
            answer["result"]["written"] = png_written(path, asked_at - 1.0)
            if not answer["result"]["written"]:
                failure = failure if failure is not None else picture_failure(connection, path)
                if failure is not None:
                    answer["result"]["failed"] = failure
                    answer["result"]["note"] = f"the game gave the picture up: {failure}"
                else:
                    answer["result"]["note"] = (
                        "the file isn't written yet: the game draws it at that frame; check "
                        "screenshot.pending, or step the game to it"
                    )
        # A step waits for the game to have run it, polling the state as the game serves a request each frame
        if wait_step and answer.get("ok"):
            deadline = time.monotonic() + self.timeout * 4
            while (
                answer.get("ok")
                and isinstance(answer.get("result"), dict)
                and answer["result"].get("stepping") is not None
                and time.monotonic() < deadline
            ):
                time.sleep(0.02)
                answer = request_until_loaded(connection, {"query": "game.state"}, load_wait)
        return answer


def load_wait_of(arguments):
    """How long a call waits while the game loads, from its wait_ms: None for the session's own"""
    wait_ms = whole_number(arguments.get("wait_ms"))
    if not isinstance(wait_ms, (int, float)) or isinstance(wait_ms, bool) or wait_ms < 0:
        return None
    return wait_ms / 1000.0


def picture_failure(connection, path):
    """Why the game gave up a picture at the path, as screenshot.pending lists it; none if it hasn't"""
    answer = connection.request({"query": "screenshot.pending"})
    if not answer.get("ok") or not isinstance(answer.get("result"), dict):
        return None
    wanted = os.path.normcase(os.path.normpath(path))
    for failed in answer["result"].get("failed", []):
        named, _, why = str(failed).partition(": ")
        if why and os.path.normcase(os.path.normpath(named)) == wanted:
            return why
    return None


def request_until_loaded(connection, request, load_timeout):
    """A request asked again while the game answers that it is loading, until it is done or the time is up"""
    deadline = time.monotonic() + load_timeout
    while True:
        answer = connection.request(request)
        if answer.get("ok") or not answer.get("loading"):
            return answer
        if time.monotonic() > deadline:
            if load_timeout <= 0:
                answer["error"] = f"the game is loading {answer['loading']}; ask again once game.state says ready"
            else:
                answer["error"] = (
                    f"the game is still loading {answer['loading']} after {load_timeout:.0f} s; "
                    f"ask again later, or give a longer wait_ms"
                )
            return answer
        time.sleep(0.25)


def build_request(tool, arguments):
    """The request a tool's arguments make. An argument the tool doesn't know is refused (ValueError), never dropped:
    the query would otherwise run as if it hadn't been given. inspector_query takes its query's parameters in params,
    or beside it as further arguments."""
    known = set(tool["inputSchema"].get("properties", {})) | SHAPING_KEYS | set(SELECTOR_KEYS) | set(WAIT_MS)
    if tool["name"] == "inspector_query":
        request = {"query": arguments.get("query", "")}
        params = arguments.get("params")
        if params is not None and not isinstance(params, dict):
            raise ValueError("params must be an object of the query's parameters")
        params = dict(params or {})
        loose = {key: value for key, value in arguments.items() if key not in known and key not in WAIT_MS}
        both = sorted(set(loose) & set(params))
        if both:
            raise ValueError(f"{', '.join(both)} given both in params and beside it")
        params.update(loose)
        if params:
            request["params"] = params
    else:
        unknown = sorted(key for key in arguments if key not in known)
        if unknown:
            raise ValueError(
                f"{tool['name']} doesn't take {', '.join(unknown)}; it takes "
                f"{', '.join(sorted(tool['inputSchema'].get('properties', {})))}"
            )
        request = {"query": tool["query"]}
        params = {key: arguments[key] for key in tool.get("params", []) if key in arguments}
        if params:
            request["params"] = params
    # A tool parameter named as a shaping option (edit_add_component's fields) is the parameter, not the option
    own = set(tool.get("params", []))
    for key in SHAPING_KEYS:
        if key in arguments and key not in own:
            request[key] = arguments[key]
    return request


def suggestions(name, catalogue=None):
    """The queries and tools whose names are closest to one that isn't either, to say what was meant"""
    catalogue = CATALOGUE if catalogue is None else catalogue
    names = list(catalogue) + [tool["name"] for tool in GAME_TOOLS + TOOLS]
    # A tool name's words match a query's: screenshot is screenshot.take, game_entities ecs.entities
    words = set(re.split(r"[._]", name))
    close = difflib.get_close_matches(name, names, n=4, cutoff=0.5)
    close += [each for each in names if each not in close and words & set(re.split(r"[._]", each))][:4]
    if not close:
        return "; ask describe for the queries there are"
    # A tool says the query it sends
    shown = [
        f"{each} ({TOOLS_BY_NAME[each]['query']})" if each in TOOLS_BY_NAME and "query" in TOOLS_BY_NAME[each] else each
        for each in close[:6]
    ]
    return "; did you mean " + ", ".join(shown) + "? (--call takes a query or a tool's name)"


def call_tool_name(name):
    """Whether --call names one of the adapter's tools rather than a raw query (screenshot, game_entities)"""
    return (
        name not in CATALOGUE
        and name not in ("ping", "describe", "writes")
        and (name in TOOLS_BY_NAME or name in ("inspector_games", "inspector_connect"))
    )


def call_request(query, text, catalogue=None):
    """The request --call QUERY [JSON] sends. The JSON is the query's parameters, as in {"component": "Temple"}, with
    any shaping options (near, radius, fields, where, limit and the like) beside them; a key that is one of the
    query's parameters is always taken as one. A text that starts with "@" names a file that holds the JSON. A JSON with "params" is instead the rest of the request as the game
    reads it, as before: {"params": {"component": "Tree"}, "near": [0, 0], "radius": 50}."""
    catalogue = CATALOGUE if catalogue is None else catalogue
    if text.startswith("@"):
        # A long request, such as the events of a recorded input, does not fit on a command line: "@path" names a file
        with open(text[1:], encoding="utf-8") as file:
            text = file.read()
    given = json.loads(text) if text.strip() else {}
    if not isinstance(given, dict):
        raise ValueError("the request must be a JSON object")
    if "params" in given:
        request = dict(given)
    else:
        if query == "describe":
            parameters = {"provider", "query"}
        else:
            parameters = {entry.get("name") for entry in catalogue.get(query, {}).get("parameters", [])}
        params = {key: value for key, value in given.items() if key in parameters or key not in SHAPING_KEYS}
        request = {key: value for key, value in given.items() if key not in params}
        if params:
            request["params"] = params
    request["query"] = query
    return request


def tool_result(answer):
    """The MCP content of an answer: the result, or the error, with the game it came from"""
    game = answer.get("game")
    if answer.get("ok"):
        content = {"game": game, "result": answer["result"]} if game else answer["result"]
        return {"content": [{"type": "text", "text": json.dumps(content, separators=(",", ":"))}]}
    error = answer.get("error", "failed")
    if game:
        error += f" (game: {json.dumps(game, separators=(',', ':'))})"
    return {"content": [{"type": "text", "text": error}], "isError": True}


def serve(session):
    """The MCP side: JSON-RPC 2.0 messages, one per line on stdin and stdout"""
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            message = json.loads(line)
        except json.JSONDecodeError:
            continue
        method = message.get("method")
        message_id = message.get("id")
        if message_id is None:
            # Notifications, such as notifications/initialized, are not answered
            continue
        try:
            if method == "initialize":
                version = message.get("params", {}).get("protocolVersion", PROTOCOL_VERSION)
                result = {
                    "protocolVersion": version,
                    "capabilities": {"tools": {}},
                    "serverInfo": {"name": "openblack-inspector", "version": "1.2.0"},
                }
            elif method == "tools/list":
                result = {
                    "tools": [
                        {key: tool[key] for key in ("name", "description", "inputSchema")}
                        for tool in GAME_TOOLS + TOOLS
                    ]
                }
            elif method == "tools/call":
                params = message.get("params", {})
                try:
                    answer = session.call(params.get("name", ""), params.get("arguments") or {})
                except ConnectionError as error:
                    answer = {"ok": False, "error": str(error)}
                result = tool_result(answer)
            elif method == "ping":
                result = {}
            else:
                reply = {
                    "jsonrpc": "2.0",
                    "id": message_id,
                    "error": {"code": -32601, "message": f"no method {method}"},
                }
                print(json.dumps(reply), flush=True)
                continue
            print(json.dumps({"jsonrpc": "2.0", "id": message_id, "result": result}), flush=True)
        except Exception as error:  # noqa: BLE001 - the server must answer whatever went wrong
            reply = {"jsonrpc": "2.0", "id": message_id, "error": {"code": -32603, "message": str(error)}}
            print(json.dumps(reply), flush=True)


def main():
    parser = argparse.ArgumentParser(description="MCP server for openblack's debug inspector")
    parser.add_argument(
        "--port",
        type=int,
        default=None,
        help="The game talked to when no game keeps a discovery file (47800 by default, or "
        "OPENBLACK_INSPECT_PORT); with --call, the game asked",
    )
    parser.add_argument("--worktree", help="Talk to the game running from this worktree (path or folder name)")
    parser.add_argument("--pid", type=int, help="Talk to the game of this process")
    parser.add_argument("--timeout", type=float, default=10.0, help="Seconds to wait for the game to answer")
    parser.add_argument(
        "--wait-ms",
        type=int,
        default=None,
        help="With --call: milliseconds to wait while the game loads (120000 by default; 0 for none)",
    )
    parser.add_argument("--games", action="store_true", help="List the running games and exit")
    parser.add_argument(
        "--screenshot-root",
        help="Where kept pictures go (screenshot.take with feature and what); the game's own folder by default",
    )
    parser.add_argument("--call", metavar="QUERY", help="Send one query and print the answer, without MCP")
    parser.add_argument("request", nargs="?", default="{}", help="With --call: the rest of the request as JSON")
    args = parser.parse_args()

    default_port = args.port if args.port is not None else int(os.environ.get("OPENBLACK_INSPECT_PORT", DEFAULT_PORT))
    session = Session(default_port, args.timeout)
    session.screenshot_root = args.screenshot_root or os.environ.get("OPENBLACK_SCREENSHOT_ROOT") or None
    # Chosen on the command line, the game is this caller's own: every call goes to it. As an MCP server shared by
    # agents, --port only names the game of builds too old to keep a discovery file.
    pinned = {key: value for key, value in (("worktree", args.worktree), ("pid", args.pid)) if value is not None}
    if args.call and args.port is not None:
        pinned["port"] = args.port
    if pinned:
        session.pinned = pinned
    if args.games:
        print(json.dumps(session.games(), indent=1))
        return 0
    if args.call and call_tool_name(args.call):
        # A tool's name: called as the MCP client calls it, with the tool's own arguments
        try:
            arguments = json.loads(args.request) if args.request.strip() else {}
        except ValueError as error:
            print(error, file=sys.stderr)
            return 2
        if not isinstance(arguments, dict):
            print("the arguments must be a JSON object", file=sys.stderr)
            return 2
        try:
            answer = session.call(args.call, arguments)
        except ConnectionError as error:
            print(error, file=sys.stderr)
            return 1
        print(json.dumps(answer, indent=1))
        return 0 if answer.get("ok") else 1
    if args.call:
        try:
            request = call_request(args.call, args.request)
        except ValueError as error:
            print(error, file=sys.stderr)
            return 2
        try:
            answer = session.send(request, load_wait=None if args.wait_ms is None else args.wait_ms / 1000.0)
        except ConnectionError as error:
            print(error, file=sys.stderr)
            return 1
        print(json.dumps(answer, indent=1))
        return 0 if answer.get("ok") else 1
    try:
        serve(session)
    finally:
        session.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
