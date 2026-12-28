#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Starts a simulation run of openblack and writes its summary report.

The game runs with a fixed frame time and a seed, so that the run goes the same way at any speed. In the fast mode it
plays its frames one after the other and draws none of them. It writes a run record (JSON lines) every some turns, and
the stability checks flag the problems that they find. The player style drives the hand through the inspector at
fixed turns, so that a style gives the same run each time:

    none      no input at all
    neglect   the hand stays far from the creature, and does nothing
    good      the hand strokes the creature each time some turns go by
    evil      the hand slaps the creature each time some turns go by
    training  the hand trains the creature to be good, as a player does: at each input turn it judges the last thing
              that the creature finished and can still learn from, a stroke when the thing moves the creature to good
              and a slap when it moves it to evil (see training_feedback)

With --stages, the run starts the creature at the first stage of growing up and moves it on one stage at a time, as
the story's lessons do, up to the last; the run then continues as the creature grows old.

    python tools/sim/sim_run.py run --turns 20000 --style good --out E:/runs/good1
    python tools/sim/sim_run.py run --testbed --scenario creature.young --turns 5000
    python tools/sim/sim_run.py match --turns 1500 --every 10      (the normal speed against the fast mode)
    python tools/sim/sim_run.py repeat --turns 3000 --every 1      (two fast runs with the same seed)
    python tools/sim/sim_run.py repeat --turns 2000 --every 1 --runs 20   (twenty runs, each against the first)
    python tools/sim/sim_run.py repeat --turns 2000 --every 1 --runs 5 --frames 10,17,20:1,33,10:1
                                                   (five runs at other frame rates, drawn and not: the synced worlds;
                                                   runs 2 to 5 do the commands that the first run wrote)
    python tools/sim/sim_run.py repeat --turns 2000 --every 1 --runs 5 --load-at 700
                                                   (runs 2 to 5 save at turn 700 and load that save at once; each
                                                   must go on as the first run, which does not load; they do the
                                                   commands that the first run wrote, so that their input is the same)
    python tools/sim/sim_run.py roundtrip --at 0,500,2000
                                                   (at each turn: save, load that save, save again at once; the two
                                                   saves must have the same bytes)
"""

import argparse
import glob
import json
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "inspector"))
sys.path.insert(0, HERE)

import openblack_inspector_mcp as inspector  # noqa: E402
import save_diff  # noqa: E402
import sim_paths  # noqa: E402
import sim_report  # noqa: E402

DEFAULT_GAME_PATH = sim_paths.DEFAULT_GAME_PATH
DEFAULT_BUILDS = sim_paths.DEFAULT_BUILDS
# The frame time of a run, in milliseconds: five frames a turn, near the screen's 60 a second
DEFAULT_FRAME_MS = 20
# How long the driver waits for the game to start, and for a step to end, in seconds
START_TIMEOUT = 300.0
STEP_TIMEOUT = 600.0
# The training style judges what the creature did as the game's alignment does: a plan for a desire that the game's
# table of desires (info.dat, the alignment change of each desire) says moves the creature to good is stroked, and one
# it says moves the creature to evil is slapped. In the game's data these are Compassion, Be friends and Educate friend
# (good), and Anger and Steal (evil). A hunger plan that eats a villager moves it to evil too (the alignment table).
# All other plans move nothing, so the style gives them no feedback.
TRAINING_EATS = "Hunger"
# The game's belief type of a villager
VILLAGER_BELIEF = 6
STYLES = ("none", "neglect", "good", "evil", "training")
# The script native that moves a creature to a stage of growing up, as the story's lessons do
STAGE_NATIVE = "SET_CREATURE_DEV_STAGE"
LAST_STAGE = 13


def worktree_root():
    return os.path.normpath(os.path.join(HERE, "..", ".."))


def default_exe(config):
    return sim_paths.program(sim_paths.default_bin(config), "openblack")


def game_arguments(options, record, log, until_turn, fast, driven):
    """The command line of the game for a run"""
    args = [
        "-g",
        options.game_path,
        "--skip-logos",
        "--seed",
        str(options.seed),
        "--inspect-port",
        "0",
        "--inspect-lock-input",
        "--sim-until-turn",
        str(until_turn),
        "--sim-record",
        record,
        "--sim-record-every",
        str(options.every),
        "-l",
        log,
        "-n",
        "4000000000",
        "--background",
    ]
    # The game of the run. The base game keeps its command line as it was.
    if getattr(options, "edition", "base") != "base":
        args += ["--edition", options.edition]
        if getattr(options, "creature_isle_path", None):
            args += ["--creature-isle-path", options.creature_isle_path]
    # Without a frame time, each frame takes the real time that it took, as in a player's game
    if options.frame_ms is not None:
        args += ["--sim-frame-ms", str(options.frame_ms)]
    if fast:
        args += ["--sim-fast", "--sim-draw-every", str(options.draw_every)]
    if getattr(options, "still_hand", False):
        args.append("--sim-still-hand")
    if options.limits:
        args += ["--sim-limits", options.limits]
    if getattr(options, "hash_fields", False):
        args.append("--sim-hash-fields")
    elif options.hash_parts:
        args.append("--sim-hash-parts")
    # A driven run starts paused, so that the driver gives its input at the same turns each time
    if driven:
        args.append("--sim-start-paused")
    if options.scenario:
        args += ["--scenario", options.scenario, "--scenario-hide-window"]
    elif options.testbed:
        args.append("--testbed")
    else:
        args += ["-s", options.land]
        if options.opening:
            args += ["--skip-opening", options.opening]
    if getattr(options, "network_game", False):
        args.append("--sim-network-game")
        # A land with no temple at the start (a story land, the testbed) would end the game at its first turn
        args += sim_report.gods_need_no_temple_args(
            False,
            land=getattr(options, "land", ""),
            testbed=getattr(options, "testbed", False),
            scenario=getattr(options, "scenario", None),
        )
    # The modes of the AI soak (developer builds): every god is a computer god, with the personality of an AI seed
    if getattr(options, "all_computer_gods", False):
        args.append("--sim-all-computer-gods")
    if getattr(options, "ai_seed", None) is not None:
        args += ["--sim-ai-seed", str(options.ai_seed)]
    # A story land starts its synced seed at 0, as the game does; the world seed starts it at another value
    if getattr(options, "world_seed", None) is not None:
        args += ["--sim-world-seed", str(options.world_seed)]
    if getattr(options, "throw_lead_latency_ms", None) is not None:
        args += ["--throw-lead-latency-ms", str(options.throw_lead_latency_ms)]
    args += options.extra
    return args


class Game:
    """One run of the game that the driver started, found among the running games by its pid"""

    def __init__(self, exe, args, cwd, errors=subprocess.DEVNULL):
        os.makedirs(cwd, exist_ok=True)
        environment = dict(os.environ)
        environment["OPENBLACK_WORKTREE"] = worktree_root()
        # The game never opens a console window of its own, which would come to the front
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        # No path in the command line may start a switch of the original game
        executable, arguments = sim_paths.switch_safe_command([exe] + args, cwd)
        self.process = subprocess.Popen(
            arguments,
            executable=executable,
            cwd=cwd,
            env=environment,
            stdout=subprocess.DEVNULL,
            stderr=errors,
            creationflags=flags,
        )
        self.connection = None

    def connect(self, timeout=START_TIMEOUT):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if self.process.poll() is not None:
                raise RuntimeError(f"the game stopped as it started (exit {self.process.returncode})")
            games = [
                game
                for game in inspector.read_games(inspector.discovery_folder())
                if game.get("pid") == self.process.pid
            ]
            if games:
                self.connection = inspector.InspectorConnection(games[0], timeout=30.0)
                return
            time.sleep(0.5)
        raise RuntimeError("the game's inspector did not start")

    def call(self, query, params=None):
        answer = self.connection.request({"query": query, "params": params or {}})
        if not answer.get("ok"):
            raise RuntimeError(f"{query}: {answer.get('error')}")
        return answer.get("result")

    def wait_ready(self, timeout=START_TIMEOUT):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                state = self.call("game.state")
                if state.get("ready"):
                    return state
            except (RuntimeError, OSError, inspector.GameError):
                pass
            time.sleep(0.5)
        raise RuntimeError("the game did not get ready")

    def step(self, params, poll):
        """Runs the game for some frames or turns, then holds it there: false once the game has ended"""
        try:
            self.call("game.step", params)
            deadline = time.monotonic() + STEP_TIMEOUT
            while time.monotonic() < deadline:
                if self.process.poll() is not None:
                    return False
                if self.call("game.state").get("stepping") is None:
                    return True
                time.sleep(poll)
        except (OSError, inspector.GameError):
            # The game ends itself at its last turn, also in the middle of a step
            if self.process.poll() is not None or self.process.wait(timeout=30) is not None:
                return False
            raise
        raise RuntimeError("a step did not end")

    def step_turns(self, turns):
        return self.step({"turns": turns}, 0.05)

    def step_frames(self, frames):
        return self.step({"frames": frames}, 0.02)

    def wait(self):
        return self.process.wait()

    def stop(self):
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=30)
            except subprocess.TimeoutExpired:
                self.process.kill()


# The hand's work: the inspector's sim.feedback has the player's hand take hold of the creature by a command and
# stroke or slap it, as the mouse button would, then let go. The creature learns from the sum as the hand lets go.
# The game refuses a stroke while the body is not more than four fifths through an action, and a slap while it is not
# more than about a third through, with no change to the sum. A player's hand tries again at each frame while it rubs
# or sweeps, so the driver tries again too, until the creature takes the touch or the driver stops.
STROKE_PARTS = (3, 0, 4)
# Frames after a stroke that played, for the stroke's clocks (1.25 s at 20 ms a frame)
STROKE_WAIT_FRAMES = 70
# Frames between two tries of a touch that the body refused (0.2 s), and the most frames to try one touch (10 s)
TOUCH_RETRY_FRAMES = 10
TOUCH_GIVE_UP_FRAMES = 500


def creature_of(game):
    sample = game.call("sim.sample")
    creature = sample.get("creature")
    return creature.get("id") if creature else None


def touch(game, creature, params, played):
    """Tries one stroke or slap until the creature takes it or the time is up: whether it played"""
    waited = 0
    while True:
        answer = game.call("sim.feedback", dict(params, id=creature))
        if answer.get("did") == played:
            return True
        if waited >= TOUCH_GIVE_UP_FRAMES:
            return False
        game.step_frames(TOUCH_RETRY_FRAMES)
        waited += TOUCH_RETRY_FRAMES


def stroke(game, creature):
    """Strokes the creature on three parts of its body, then lets go: the number of strokes that played"""
    strokes = 0
    for part in STROKE_PARTS:
        if touch(game, creature, {"kind": "stroke", "part": part}, "stroked"):
            strokes += 1
        game.step_frames(STROKE_WAIT_FRAMES)
    game.call("sim.feedback", {"kind": "release", "id": creature})
    game.step_frames(2)
    return strokes


def slap(game, creature):
    """Takes hold of the creature, slaps it once, then lets go: whether the slap played"""
    slapped = touch(game, creature, {"kind": "slap"}, "slapped")
    game.step_frames(5)
    game.call("sim.feedback", {"kind": "release", "id": creature})
    game.step_frames(2)
    return slapped


def park_hand(game):
    """Moves the pointer to a corner of the window, away from the creature"""
    game.call("input.pointer", {"screen": [8, 8]})
    game.step_frames(2)


def act(game, style, state):
    """The style's input after a step"""
    creature = creature_of(game)
    if creature is None:
        return None
    if style == "neglect":
        park_hand(game)
        return "parked"
    if style == "good":
        return "stroke" if stroke(game, creature) else None
    if style == "evil":
        return "slap" if slap(game, creature) else None
    if style == "training":
        record = game.call("sim.sample").get("creature") or {}
        context = record.get("last_finished")
        key = training_key(context)
        if key is None or key == state.get("last_context"):
            return None
        state["last_context"] = key
        feedback = training_feedback(context)
        if feedback == "stroke":
            return "stroke" if stroke(game, creature) else None
        if feedback == "slap":
            return "slap" if slap(game, creature) else None
    return None


def training_key(context):
    """What names a finished thing that the creature did, so that the training style judges each one once: None for no
    thing. The seconds since it ended change from sample to sample, so they are not part of the name."""
    if not context:
        return None
    return tuple(context.get(field) for field in ("action", "desire", "object", "object_kind"))


def training_feedback(context):
    """What the training style gives for the newest thing the creature did: "stroke", "slap" or None. Only a thing it can
    learn from, and that is over, gets feedback."""
    if not context or not context.get("learnable") or context.get("running"):
        return None
    if context.get("desire") == TRAINING_EATS and context.get("object_kind") == VILLAGER_BELIEF:
        return "slap"
    change = context.get("alignment_change") or 0.0
    if change > 0.0:
        return "stroke"
    if change < 0.0:
        return "slap"
    return None


def set_stage(game, stage):
    creature = creature_of(game)
    if creature is None:
        return False
    game.call("script.call", {"native": STAGE_NATIVE, "args": [{"object": creature}, {"int": stage}]})
    return True


def record_minds(game, recorded):
    """Starts the developer record of each creature mind that has no record yet. The record only reads the minds, so a
    run with it must give the same world as a run without it. A game with no mind log answers with an error: the run
    then goes on with no record."""
    try:
        answer = game.call("creature.list")
    except RuntimeError:
        return
    # A list query answers with its items, or with an object that holds them
    creatures = answer.get("items", []) if isinstance(answer, dict) else answer if isinstance(answer, list) else []
    for creature in creatures:
        number = creature.get("id")
        if number is None or number in recorded:
            continue
        recorded.add(number)
        try:
            game.call("creature.plan", {"id": number, "record": True})
        except RuntimeError:
            pass


def drive(game, options, until_turn):
    """Steps the game turn by turn group and gives the style's input; the log of what it did"""
    actions = []
    state = {}
    game.wait_ready()
    stage = 0 if options.stages else None
    next_stage_turn = 0
    turn = game.call("game.state").get("turn", 0)
    recorded = set()
    while turn < until_turn:
        if getattr(options, "record_minds", False):
            record_minds(game, recorded)
        if stage is not None and turn >= next_stage_turn and stage <= LAST_STAGE:
            if set_stage(game, stage):
                actions.append({"turn": turn, "did": f"stage {stage}"})
                stage += 1
                next_stage_turn = turn + options.stages
        try:
            if options.style != "none" and turn > 0:
                did = act(game, options.style, state)
                if did:
                    actions.append({"turn": turn, "did": did})
            step = min(options.act_every, until_turn - turn)
            if not game.step_turns(step):
                break
            turn = game.call("game.state").get("turn", turn)
        except (OSError, inspector.GameError):
            # The game ends itself at its last turn, also in the middle of an input or just after a step
            if game.process.poll() is not None or game.process.wait(timeout=30) is not None:
                break
            raise
    # The game ends itself at its last turn
    try:
        game.call("game.resume")
    except (RuntimeError, OSError, inspector.GameError):
        pass
    return actions


# The slots that the save and load checks use: the first save, and the save made at once after its load
FIRST_SLOT = 20
AGAIN_SLOT = 19


def run_folder(options):
    """The folder in which the game runs. The game keeps its Profiles folder there. A repeat gives each run a folder of
    its own; the other runs use the folder of the results."""
    return getattr(options, "run_folder", None) or options.out


def newest_save(options, slot):
    """The newest saved world of a slot in the run's profiles; None when there is none"""
    saves = glob.glob(os.path.join(run_folder(options), "Profiles", "**", f"{slot}.obsav"), recursive=True)
    return max(saves, key=os.path.getmtime) if saves else None


def read_save(options, slot):
    path = newest_save(options, slot)
    if path is None:
        raise RuntimeError(f"the game wrote no world file for slot {slot}")
    with open(path, "rb") as file:
        return file.read()


def load_partings(dialogue, computer_gods, audio=None, reactions=None):
    """The rules of the original game by which a run that loads at this turn parts from the run with no load. An empty
    list: the runs must agree.
    - help_text: a help text shows and is not read yet. The load shows the kept texts again, and the newest text reads
      again from the load. A script that waits until the text is read goes on later (vanilla-bugs, Kept).
    - computer_gods: a computer god plays. The load starts its mind again with only the parts that a saved game keeps.
    - script_music: a channel plays the music of the scripts. The save keeps the piece but not its channel, so after
      the load the piece gives no sound and never ends (vanilla-bugs 357, Kept). The checksum part "music" differs.
    - reaction_turn: the reaction that spreads next is not the newest. The save does not keep the reaction that spread
      last, so the load gives the next turn to the newest reaction (vanilla-bugs 3022, Kept)."""
    partings = []
    dialogue = dialogue or {}
    if dialogue.get("text") and dialogue.get("started") and not dialogue.get("text_read"):
        partings.append(
            {
                "rule": "help_text",
                "text": dialogue.get("text"),
                "owner": dialogue.get("owner"),
                "start_turn": dialogue.get("start_turn"),
                "end_turn": dialogue.get("end_turn"),
            }
        )
    if computer_gods:
        partings.append({"rule": "computer_gods", "gods": sorted(computer_gods)})
    audio = audio or {}
    if audio.get("script_music_ms") is not None:
        partings.append(
            {"rule": "script_music", "music": audio.get("script_music"), "channel_ms": audio.get("script_music_ms")}
        )
    reactions = reactions or []
    following = next((reaction for reaction in reactions if reaction.get("spreads_next")), None)
    if following is not None and following is not reactions[-1]:
        partings.append({"rule": "reaction_turn", "next": following.get("id"), "newest": reactions[-1].get("id")})
    return partings


def computer_gods_on(game):
    """The entities of the players whose computer god plays"""
    try:
        found = game.call("ecs.entities", {"component": "ComputerPlayer", "limit": 500})
    except RuntimeError as error:
        # A land where no player ever had a computer god has no such component at all
        if "no component" in str(error):
            return []
        raise
    entities = found
    if isinstance(found, dict):
        entities = next((value for value in found.values() if isinstance(value, list)), [])
    gods = []
    for entity in entities:
        answer = game.call("ecs.entity", {"id": entity["id"], "components": ["ComputerPlayer"]})
        if (answer.get("data", {}).get("ComputerPlayer") or {}).get("switchedOn"):
            gods.append(entity["id"])
    return gods


def script_music_at(game):
    """The audio state with the music of the scripts, none when the game has no sound"""
    try:
        answer = game.call("audio.state")
    except (RuntimeError, inspector.GameError):
        return None
    return answer if isinstance(answer, dict) else None


def partings_at(game):
    """The load partings of the game at its turn now (see load_partings)"""
    return load_partings(game.call("help.dialogue"), computer_gods_on(game), script_music_at(game), reactions_at(game))


def reactions_at(game):
    """The reactions going on, the oldest first"""
    try:
        found = game.call("magic.reactions")
    except RuntimeError:
        return []
    if isinstance(found, dict):
        found = next((value for value in found.values() if isinstance(value, list)), [])
    return found or []


def partings_of_run(options, name):
    """The load partings that the run's driver noted at its load, from its actions file"""
    try:
        with open(os.path.join(options.out, f"{name}.actions.json"), encoding="utf-8") as file:
            actions = json.load(file)
    except (OSError, ValueError):
        return []
    return [parting for action in actions for parting in action.get("partings", [])]


def save_and_load(game, options):
    """Saves the game, then loads that save and saves again in the same call: the two saved worlds as bytes"""
    # A scenario can load a land of its own; the save waits until the game is ready again
    game.wait_ready()
    if not game.call("saves.save", {"slot": FIRST_SLOT, "name": "check"}).get("saved"):
        raise RuntimeError("the first save did not happen")
    first = read_save(options, FIRST_SLOT)
    answer = game.call("saves.load_and_save", {"slot": FIRST_SLOT, "into": AGAIN_SLOT, "name": "check again"})
    if not answer.get("loaded") or not answer.get("saved"):
        raise RuntimeError(f"the load and the second save did not happen: {answer}")
    return first, read_save(options, AGAIN_SLOT)


# The frames that the player's way into the temple may take, and the frames after it for the room's own start
TEMPLE_ENTRY_FRAMES = 600
TEMPLE_SETTLE_FRAMES = 30


MAIN_ROOM = 3


def enter_temple(game, room):
    """Takes the player into the temple at the room and holds the game there once the player is in the room. The other
    rooms open on the first visit to the main room, so the player goes through the main room first."""
    for step in [MAIN_ROOM] if room == MAIN_ROOM else [MAIN_ROOM, room]:
        game.call("temple.enter", {"room": step})
        for _ in range(TEMPLE_ENTRY_FRAMES):
            if not game.step_frames(1):
                raise RuntimeError("the game ended on the way into the temple")
            interior = game.call("temple.interior")
            if interior.get("active") and interior.get("room") == step and interior.get("transition_room") is None:
                break
        else:
            raise RuntimeError(f"the player did not go into temple room {step}")
        game.step_frames(TEMPLE_SETTLE_FRAMES)


# The most frames to wait in the temple for its help to let go of the dialogue
TEMPLE_HELP_FRAMES = 6000


def wait_temple_help(game):
    """Steps the game in the temple until no script has the dialogue or the cinema bars. Then the temple's help scripts
    have said their texts, and a load and the way out of the temple have the same scripts: the way out stops the help
    scripts, and a load keeps the scripts that the save kept."""
    for _ in range(0, TEMPLE_HELP_FRAMES, 20):
        dialogue = game.call("help.dialogue")
        if not dialogue.get("owner") and not dialogue.get("bars_owner"):
            return
        if not game.step_frames(20):
            raise RuntimeError("the game ended in the temple")
    raise RuntimeError("the temple's help did not let go of the dialogue")


def leave_temple(game):
    """Takes the player out of the temple and holds the game once the player is outside"""
    game.call("temple.leave")
    for _ in range(TEMPLE_ENTRY_FRAMES):
        if not game.call("temple.interior").get("active"):
            return
        if not game.step_frames(1):
            raise RuntimeError("the game ended on the way out of the temple")
    raise RuntimeError("the player did not leave the temple")


def drive_to(game, until_turn, at_turns, action):
    """Steps the game to each turn of the list and calls the action there, then lets it run to its end"""
    game.wait_ready()
    turn = game.call("game.state").get("turn", 0)
    results = []
    for at in sorted(at_turns):
        if at > turn and not game.step_turns(at - turn):
            break
        turn = game.call("game.state").get("turn", turn)
        results.append(action(turn))
    try:
        game.call("game.resume")
    except (RuntimeError, OSError, inspector.GameError):
        pass
    return results


def needs_resume(state):
    """Whether a game that no step holds is paused: a scenario can pause it, as its menu does, and a run with no
    hand step has to let it go on"""
    return bool(state.get("ready")) and bool(state.get("paused")) and not state.get("stepping")


def keep_running(game, poll=0.5):
    """Lets a game that a scenario pauses go on, until the game ends itself at its last turn"""
    while game.process.poll() is None:
        try:
            if needs_resume(game.call("game.state")):
                game.call("game.resume")
        except (RuntimeError, OSError, inspector.GameError):
            # The game ends itself at its last turn, also in the middle of a question
            if game.process.poll() is not None:
                return
        time.sleep(poll)


def run_once(options, name, fast, until_turn, load_at=None, load=True):
    """One run of the game: its record, its log and its exit code. With load_at, the run is driven to that turn, and
    there (with load) it saves and loads the save at once, then goes on. Without load it only stops at that turn, so
    that it plays its turns as a run that loads does."""
    os.makedirs(options.out, exist_ok=True)
    record = os.path.join(options.out, f"{name}.jsonl")
    log = os.path.join(options.out, f"{name}.log")
    exe = options.exe or default_exe(options.config)
    driven = (
        options.style != "none"
        or bool(options.stages)
        or load_at is not None
        or getattr(options, "record_minds", False)
    )
    game = Game(exe, game_arguments(options, record, log, until_turn, fast, driven), run_folder(options))
    actions = []
    try:
        if load_at is not None:
            game.connect()

            def load_there(turn):
                in_temple = getattr(options, "in_temple", None)
                if in_temple is not None:
                    enter_temple(game, in_temple)
                    if getattr(options, "temple_quiet", False):
                        wait_temple_help(game)
                if not load:
                    # The run with no load leaves the temple, as a load does
                    if in_temple is not None:
                        leave_temple(game)
                    return {"turn": turn, "did": "stop"}
                partings = partings_at(game)
                first, again = save_and_load(game, options)
                return {
                    "turn": turn,
                    "did": "save and load",
                    "save_differs": save_diff.compare_files(first, again),
                    "partings": partings,
                }

            actions = drive_to(game, until_turn, [load_at], load_there)
        elif driven:
            game.connect()
            actions = drive(game, options, until_turn)
        elif options.scenario:
            # A scenario can pause the game by itself (the menu does), and no hand step is there to resume it
            game.connect()
            keep_running(game)
        code = game.wait()
    finally:
        game.stop()
    with open(os.path.join(options.out, f"{name}.actions.json"), "w", encoding="utf-8") as file:
        json.dump(actions, file, indent=1)
    return record, log, code


def report(options, name, record, log, code):
    start, records, end = sim_report.load(record)
    with open(log, encoding="utf-8", errors="replace") as file:
        log_lines = file.readlines()
    result = sim_report.summary(start, records, end, log_lines, code)
    result["style"] = options.style
    result["game"] = getattr(options, "edition", "base")
    result["land"] = options.scenario or ("testbed" if options.testbed else options.land)
    with open(os.path.join(options.out, f"{name}.summary.json"), "w", encoding="utf-8") as file:
        json.dump(result, file, indent=1)
    text = sim_report.markdown(result, f"Simulation run {name}: {result['land']}, style {options.style}")
    with open(os.path.join(options.out, f"{name}.report.md"), "w", encoding="utf-8") as file:
        file.write(text)
    return result, text


def command_run(options):
    name = options.name or f"{options.style}-seed{options.seed}"
    record, log, code = run_once(options, name, not options.normal, options.turns)
    result, text = report(options, name, record, log, code)
    sys.stdout.write(text)
    return 0 if result["verdict"] == "stable" else 1


def command_match(options):
    """The same run at the normal speed, drawn, and in the fast mode: their hashes must agree at every record"""
    normal = run_once(options, "match-normal", False, options.turns)
    fast = run_once(options, "match-fast", True, options.turns)
    _, records_normal, _ = sim_report.load(normal[0])
    _, records_fast, _ = sim_report.load(fast[0])
    result = sim_report.compare(records_normal, records_fast)
    result["normal_wall_s"] = (sim_report.load(normal[0])[2] or {}).get("wall_s")
    result["fast_wall_s"] = (sim_report.load(fast[0])[2] or {}).get("wall_s")
    result["exit_codes"] = [normal[2], fast[2]]
    unregistered = sim_report.unregistered_in_files(normal[0], normal[1], fast[0], fast[1])
    result["unregistered"] = sorted(unregistered)
    if unregistered:
        result["same"] = False
        print(sim_report.unregistered_line(unregistered), flush=True)
    with open(os.path.join(options.out, "match.json"), "w", encoding="utf-8") as file:
        json.dump(result, file, indent=1)
    print(json.dumps(result))
    return 0 if result["same"] else 1


def keep_exit_save(options, name):
    """A copy of the world that the run saved as it ended, beside its record; None when it saved none"""
    saves = glob.glob(os.path.join(run_folder(options), "Profiles", "**", "*.obsav"), recursive=True)
    if not saves:
        return None
    kept = os.path.join(options.out, f"{name}.obsav")
    shutil.copyfile(max(saves, key=os.path.getmtime), kept)
    return kept


def compare_exit_saves(first, other):
    """How the worlds that two runs saved as they ended differ, by block; None when a run saved none"""
    if first is None or other is None:
        return None
    with open(first, "rb") as file_a, open(other, "rb") as file_b:
        return sim_report.compare_saves(file_a.read(), file_b.read())


def parse_frames(text):
    """The frame settings of the runs of a frame-rate repeat, from "10,16.7,20:1": each item is the frame time in
    milliseconds, with a part of a millisecond if needed, and after a colon the draw every (0, no frame drawn, by
    default)"""
    frames = []
    for item in (text or "").split(","):
        item = item.strip()
        if not item:
            continue
        ms, _, draw = item.partition(":")
        value = float(ms)
        frames.append((int(value) if value.is_integer() else value, int(draw or 0)))
    return frames


def repeat_result(records_first, records_other, synced=False):
    """How a repeat run compares with the first: where it parts, the counts of its records and its last count of
    draws. With synced, only the synced part of the records counts (a frame-rate repeat)."""
    result = (sim_report.compare_synced if synced else sim_report.compare)(records_first, records_other)
    if synced:
        result["first_by_part"] = sim_report.synced_part_firsts(records_first, records_other)
    result["records"] = [len(records_first), len(records_other)]
    result["draws_last"] = [(records_first or [{}])[-1].get("draws"), (records_other or [{}])[-1].get("draws")]
    return result


def replay_arguments(index, commands):
    """The game arguments of run index of a load check or a frame-rate repeat: the first run writes the commands of each
    turn to the file, and each later run does the commands of the file and none of its own player"""
    return ["--sim-commands", commands] if index == 1 else ["--sim-play-commands", commands]


def repeat_extra(index, extra, commands, frame_rates, load_at):
    """The extra game arguments of run index of a repeat. A load check and a frame-rate repeat play the input of the
    first run again in the other runs: the first run writes the commands of each turn, and each later run does those
    commands and none of its own player (as a network client does).
    - A load check: the hand and the camera move in the frames that the load takes, and their reports are input, not
      the save.
    - A frame-rate repeat: the reports of the view and the hand carry the camera as a frame draws it. The camera moves
      in steps of a sixtieth of a second, and the turn falls between other frames at each frame rate. So each frame
      rate reports a camera of another step, and the commands are not the same. The check is that the same commands
      give the same synced world at each frame rate, drawn or not."""
    if frame_rates or load_at is not None:
        return list(extra) + replay_arguments(index, commands)
    return list(extra)


def own_run_folder(options, name):
    """A folder for one run of a repeat, with no profile in it. A game of Creature Isle keeps the creature of the player
    in the profile, and the next game with this profile brings that creature. So two runs that share a profile are not
    the same."""
    folder = os.path.join(options.out, f"{name}.run")
    # The tool makes this folder, so it can remove what an older repeat left in it
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    # The settings that a user put in the folder of the results are for each run
    settings = os.path.join(options.out, "settings.json")
    if os.path.isfile(settings):
        shutil.copyfile(settings, os.path.join(folder, "settings.json"))
    return folder


def command_repeat(options):
    """The same run several times in the fast mode, with the same seed: their hashes, seeds and counts of draws must
    agree at every record. Each run is compared with the first, and every run that parts from it is reported with its
    first record that differs."""
    runs = max(options.runs, 2)
    # A frame-rate repeat gives each run the next frame setting of the list, and compares only the synced worlds
    frames = parse_frames(options.frames)
    # A driven run (--load-at) waits paused between its steps, and the paused frames move the local draws and the
    # camera on: then only the synced worlds must agree
    synced = bool(frames) or options.load_at is not None

    commands = os.path.join(options.out, "repeat-1.commands.jsonl")

    folders = [own_run_folder(options, f"repeat-{index}") for index in range(1, runs + 1)]

    def run_options(index):
        own = {"run_folder": folders[index - 1]}
        extra = repeat_extra(index, options.extra, commands, bool(frames), options.load_at)
        if not frames:
            return argparse.Namespace(**{**vars(options), **own, "extra": extra})
        # The hand gives no input in a frame-rate repeat: a hand that follows the pointer eases to it by the frames
        ms, draw = frames[(index - 1) % len(frames)]
        return argparse.Namespace(
            **{**vars(options), **own, "frame_ms": ms, "draw_every": draw, "still_hand": True, "extra": extra}
        )

    # With --load-at the first run stops at the same turn as the others but does not load
    first = run_once(run_options(1), "repeat-1", True, options.turns, options.load_at, False)
    first_save = keep_exit_save(run_options(1), "repeat-1")
    _, records_first, _ = sim_report.load(first[0])
    results = []
    repeated_files = []
    for index in range(2, runs + 1):
        other = run_once(run_options(index), f"repeat-{index}", True, options.turns, options.load_at)
        repeated_files += [other[0], other[1]]
        _, records_other, _ = sim_report.load(other[0])
        result = repeat_result(records_first, records_other, synced)
        result["run"] = index
        if frames:
            result["frame_ms"] = [run_options(1).frame_ms, run_options(index).frame_ms]
            result["draw_every"] = [run_options(1).draw_every, run_options(index).draw_every]
        result["exit_codes"] = [first[2], other[2]]
        # Information only: some saved fields follow the graphics card's handles, not the game (see the handover)
        result["save_differs"] = compare_exit_saves(first_save, keep_exit_save(run_options(index), f"repeat-{index}"))
        # A load check: the rules of the original game by which this load parts the runs, if any
        if options.load_at is not None:
            result["partings"] = partings_of_run(options, f"repeat-{index}")
        results.append(result)
        shown = (
            "run",
            "same",
            "turn",
            "differs",
            "parts",
            "draws_last",
            "save_differs",
            "partings",
            "frame_ms",
            "draw_every",
        )
        print(json.dumps({key: result.get(key) for key in shown}), flush=True)
    divergences = [result for result in results if not result["same"]]
    unregistered = sim_report.unregistered_in_files(first[0], first[1], *repeated_files)
    if unregistered:
        print(sim_report.unregistered_line(unregistered), flush=True)
    exit_ok = all(code == 0 for result in results for code in result["exit_codes"])
    # With two runs the report keeps the form it had, the comparison of the second run with the first
    summary = dict(results[0]) if runs == 2 else {}
    summary.update(
        {
            "same": not divergences and exit_ok and not unregistered,
            "game": getattr(options, "edition", "base"),
            "unregistered": sorted(unregistered),
            "runs": runs,
            "frames": frames,
            "divergences": len(divergences),
            "diverged": [
                {
                    key: result.get(key)
                    for key in (
                        "run",
                        "turn",
                        "frame",
                        "differs",
                        "seeds",
                        "draws",
                        "hash",
                        "counts",
                        "parts",
                        "draws_last",
                        "first_by_part",
                        "partings",
                    )
                }
                for result in divergences
            ],
            "results": results,
        }
    )
    with open(os.path.join(options.out, "repeat.json"), "w", encoding="utf-8") as file:
        json.dump(summary, file, indent=1)
    print(
        json.dumps({key: summary[key] for key in ("game", "same", "runs", "divergences", "diverged", "unregistered")})
    )
    return 0 if summary["same"] else 1


def command_roundtrip(options):
    """At each turn of --at: saves, loads that save and saves again at once. The two saves must have the same bytes."""
    at_turns = [int(turn) for turn in options.at.split(",") if turn.strip()]
    os.makedirs(options.out, exist_ok=True)
    record = os.path.join(options.out, "roundtrip.jsonl")
    log = os.path.join(options.out, "roundtrip.log")
    exe = options.exe or default_exe(options.config)
    until_turn = max(at_turns) + 1
    game = Game(exe, game_arguments(options, record, log, until_turn, True, True), options.out)

    def check(turn):
        if options.in_temple is not None:
            enter_temple(game, options.in_temple)
            if options.temple_quiet:
                wait_temple_help(game)
        first, again = save_and_load(game, options)
        for slot, data in ((FIRST_SLOT, first), (AGAIN_SLOT, again)):
            with open(os.path.join(options.out, f"turn{turn}-slot{slot}.obsav"), "wb") as file:
                file.write(data)
        result = save_diff.compare_files(first, again)
        print(f"turn {turn}: " + save_diff.text_report(result), end="", flush=True)
        # A save in the temple keeps the word "saved in the temple" of the creature records, as the game does
        left = (
            save_diff.not_saved_in_temple(result)
            if options.in_temple is not None
            else save_diff.differing_parts(result)
        )
        if result and not left:
            print(f"turn {turn}: only the word 'saved in the temple' of the creature records differs", flush=True)
        return {"turn": turn, "same": not left, "bytes_same": not result, "unexplained": left, "differs": result}

    code = None
    results = []
    try:
        game.connect()
        results = drive_to(game, until_turn, at_turns, check)
        code = game.wait()
    finally:
        game.stop()
    summary = {
        "same": len(results) == len(at_turns) and all(r["same"] for r in results),
        "exit_code": code,
        "results": results,
    }
    with open(os.path.join(options.out, "roundtrip.json"), "w", encoding="utf-8") as file:
        json.dump(summary, file, indent=1)
    print(json.dumps({"same": summary["same"], "turns": [r["turn"] for r in results], "exit_code": code}))
    return 0 if summary["same"] else 1


def parse(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    for command in ("run", "match", "repeat", "roundtrip"):
        sub = commands.add_parser(command)
        sub.add_argument("--land", default="Land1.txt", help="the land's script (Land1.txt by default)")
        sub.add_argument(
            "--opening",
            default="cow",
            help="the start-of-game answer (--skip-opening) on a land: cow by default; '' for none",
        )
        sub.add_argument("--testbed", action="store_true", help="the creature testbed instead of a land")
        sub.add_argument("--scenario", help="a testbed scenario by its id")
        sub.add_argument(
            "--seed",
            type=int,
            default=1,
            help="the random seed; it changes only the testbed. A story land sets its synced random "
            "numbers to 0 as it starts, as the game does. On a story land, use other --act-every "
            "values and styles for other lives",
        )
        sub.add_argument("--style", choices=STYLES, default="none")
        sub.add_argument("--turns", type=int, default=3000, help="the turn to stop at")
        sub.add_argument("--every", type=int, default=100, help="a record each time this many turns go by")
        sub.add_argument("--act-every", type=int, default=200, help="the turns between two inputs of the style")
        sub.add_argument(
            "--stages",
            type=int,
            default=0,
            help="start the creature at stage 0 and move it on one stage each time this many turns go by",
        )
        sub.add_argument(
            "--frame-ms",
            type=float,
            default=DEFAULT_FRAME_MS,
            help="the game time of each frame in ms, with a part of a millisecond if needed (16.7)",
        )
        sub.add_argument("--draw-every", type=int, default=0, help="in the fast mode, draw one frame in this many")
        sub.add_argument("--normal", action="store_true", help="run at the normal speed, drawn, not in the fast mode")
        sub.add_argument("--hash-parts", action="store_true")
        sub.add_argument(
            "--record-minds",
            action="store_true",
            help="a driven run that starts the developer record of each creature mind (creature.plan with "
            "record) as the creature comes; the world must be the same as without it",
        )
        sub.add_argument(
            "--hash-fields",
            action="store_true",
            help="as --hash-parts, and the synced hash of each field of each component (large records)",
        )
        sub.add_argument("--limits", default=os.path.join(HERE, "stuck_limits.json"))
        sub.add_argument("--config", default="RelWithDebInfo")
        sub.add_argument("--exe")
        sub.add_argument("--game-path", default=DEFAULT_GAME_PATH)
        sub.add_argument(
            "--edition",
            choices=("base", "creature-isle"),
            default="base",
            help="the game of the run; the reports record it (base by default)",
        )
        sub.add_argument("--creature-isle-path", help="the folder of Creature Isle, for --edition creature-isle")
        sub.add_argument("--out", default=os.path.join(os.getcwd(), "sim-runs"))
        sub.add_argument("--name")
        sub.add_argument(
            "--runs",
            type=int,
            default=2,
            help="repeat: how many runs to make; each is compared with the first (2 by default)",
        )
        sub.add_argument(
            "--frames",
            help="repeat: a frame-rate repeat, with the frame setting of each run in turn, as "
            "'10,17,20:1' (the frame time in ms, and after a colon the draw every); only the synced "
            "worlds must agree",
        )
        sub.add_argument(
            "--load-at", type=int, help="repeat: runs 2 and on save at this turn and load that save at once, then go on"
        )
        sub.add_argument(
            "--at", default="0,500,2000", help="roundtrip: the turns to save, load and save again at, as '0,500,2000'"
        )
        sub.add_argument(
            "--in-temple",
            type=int,
            help="roundtrip and repeat --load-at: the player goes into the temple at this room (3 the "
            "main room, 6 the save game room) before each save; the repeat's run with no load "
            "leaves the temple there",
        )
        sub.add_argument(
            "--temple-quiet",
            action="store_true",
            help="with --in-temple: wait in the temple until no script has the dialogue or the cinema bars, then save",
        )
        sub.add_argument(
            "--all-computer-gods",
            action="store_true",
            help="every god with a citadel is a computer god, also the god of this computer (the AI soak)",
        )
        sub.add_argument("--ai-seed", type=int, help="the seed of the personalities of the computer gods (the AI soak)")
        sub.add_argument(
            "--world-seed",
            type=int,
            help="tools: each map starts its synced seed at this value, in place of the 0 of the game, "
            "so that a story land has another life for each value (--seed changes only the "
            "testbed; developer builds)",
        )
        sub.add_argument(
            "--network-game",
            action="store_true",
            help="play the world as a network game does: no pause, and the turns read no part of a frame",
        )
        sub.add_argument(
            "--throw-lead-latency-ms",
            type=int,
            help="a fixed latency in ms for the reports of the hand, so that the lead of each throw is the same in each run",
        )
        sub.add_argument("extra", nargs="*", help="more arguments for the game, after --")
    return parser.parse_args(argv)


def used_folder(out):
    """Why no run may start in the folder, None when it may. A game keeps the creature of the player in the Profiles
    folder of its working folder, and the next game there loads it. Its first turns then differ from a fresh run."""
    if not os.path.isdir(os.path.join(out, "Profiles")):
        return None
    return f"sim_run: {out} holds the profile of an earlier run. Give a new --out folder for each run."


def main(argv=None):
    options = parse(argv)
    options.out = os.path.abspath(options.out)
    used = used_folder(options.out)
    if used is not None:
        print(used, file=sys.stderr)
        return 2
    if options.limits:
        options.limits = os.path.abspath(options.limits)
    commands = {"run": command_run, "match": command_match, "repeat": command_repeat, "roundtrip": command_roundtrip}
    return commands[options.command](options)


if __name__ == "__main__":
    sim_paths.run_headless()
    sys.exit(main())
