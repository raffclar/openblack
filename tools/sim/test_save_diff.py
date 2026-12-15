#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the comparison of two saved worlds: the blocks, the entities block and the systems block"""

import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import save_diff  # noqa: E402


def u32(value):
    return struct.pack("<I", value)


def name(text):
    data = text.encode()
    return u32(len(data)) + data


def entities_block(entities, components):
    """An entities block: components is [(name, [fields], [(entity, [field bytes])])]"""
    data = b"OBEW" + u32(1) + u32(len(entities)) + u32(len(entities)) + b"".join(u32(e) for e in entities)
    data += u32(len(components))
    for component, fields, rows in components:
        block = u32(len(fields)) + b"".join(name(f) for f in fields) + u32(len(rows))
        for entity, values in rows:
            block += u32(entity) + b"".join(u32(len(v)) + v for v in values)
        data += name(component) + u32(len(block)) + block
    return data


def sections_block(sections):
    return u32(len(sections)) + b"".join(name(n) + u32(len(b)) + b for n, b in sections)


def world(blocks, attempts=0):
    data = b"OBSV" + u32(4) + u32(attempts) + u32(len(blocks))
    for tag, block in blocks:
        data += tag.encode() + u32(len(block)) + block
    return data


def clock_block(synced_seed=7, draws=100, remainder=0, local_seed=3, streams=(), place=None):
    """A clock block (TIME) as the game writes it. place is (timer, frame sample, turns after the frame, input owed, input
    steps), or None as in a save of an older build."""
    data = struct.pack("<f", 1.0) + b"\x00" + struct.pack("<i", remainder) + u32(synced_seed) + u32(local_seed)
    data += b"\x00" + b"\x00" + u32(1) + u32(len(streams)) + b"".join(name(text) for text in streams)
    data += name("general") + struct.pack("<Q", draws)
    if place is not None:
        data += struct.pack("<iiIqQ", *place)
    return data


def state_map(sections, parts=(), turn=250, seed=7, draws=100):
    """The map of a world state: sections is [(name, size, [(first, last)])]"""
    return {
        "turn": turn,
        "syncedSeed": seed,
        "syncedDraws": draws,
        "waitingSounds": 0,
        "presentationParts": [{"component": c, "field": f, "marker": m} for c, f, m in parts],
        "sections": [
            {"name": n, "size": size, "presentation": [list(r) for r in ranges]} for n, size, ranges in sections
        ],
    }


# The presentation parts of these tests: a whole component, a field, and a field only of the entities with a marker
PARTS = [("Sprite", "", ""), ("Animal", "clipPlace", ""), ("Transform", "rotation", "Animal")]


class SyncedCompareTests(unittest.TestCase):
    def entities(self, clip=b"\x00", rotation=b"\x00", position=b"\x00", sprite=b"\x00"):
        return entities_block(
            [1, 2],
            [
                ("Animal", ["clipPlace", "speed"], [(1, [clip, b"\x05"])]),
                ("Transform", ["position", "rotation"], [(1, [b"\x00", rotation]), (2, [position, rotation])]),
                ("Sprite", ["frame"], [(2, [sprite])]),
            ],
        )

    def compare(self, blocks_a, blocks_b, map_a=None, map_b=None):
        map_a = map_a or state_map([], PARTS)
        map_b = map_b or state_map([], PARTS)
        return save_diff.compare_synced(world(blocks_a), map_a, world(blocks_b), map_b)

    def test_the_presentation_parts_of_the_entities_do_not_count(self):
        first = self.entities()
        second = self.entities(clip=b"\x01", sprite=b"\x09")
        self.assertEqual(self.compare([("ECSW", first)], [("ECSW", second)]), {})

    def test_a_marker_covers_only_the_entities_that_have_it(self):
        # Entity 1 is an animal, so its rotation only shows the world. Entity 2 is not, so its rotation is synced.
        first = self.entities()
        second = entities_block(
            [1, 2],
            [
                ("Animal", ["clipPlace", "speed"], [(1, [b"\x00", b"\x05"])]),
                ("Transform", ["position", "rotation"], [(1, [b"\x00", b"\x04"]), (2, [b"\x00", b"\x04"])]),
                ("Sprite", ["frame"], [(2, [b"\x00"])]),
            ],
        )
        result = self.compare([("ECSW", first)], [("ECSW", second)])
        values = result["ECSW"]["components"]["Transform"]["values"]
        self.assertEqual(list(values), ["rotation"])
        self.assertEqual(values["rotation"]["entities"], 1)
        self.assertEqual(values["rotation"]["examples"][0]["entity"], "2v0")

    def test_a_synced_field_that_differs_is_named(self):
        result = self.compare([("ECSW", self.entities())], [("ECSW", self.entities(position=b"\x03"))])
        self.assertEqual(list(result), ["ECSW"])
        self.assertEqual(list(result["ECSW"]["components"]["Transform"]["values"]), ["position"])

    def test_the_presentation_bytes_of_a_section_do_not_count(self):
        first = sections_block([("magic", b"\x01\x02\x03\x04")])
        second = sections_block([("magic", b"\x01\x09\x09\x04")])
        same = state_map([("magic", 4, [(1, 3)])])
        self.assertEqual(self.compare([("SYST", first)], [("SYST", second)], same, same), {})
        synced = state_map([("magic", 4, [(1, 2)])])
        result = self.compare([("SYST", first)], [("SYST", second)], synced, synced)
        self.assertEqual(list(result["SYST"]), ["magic"])

    def test_the_presentation_bytes_of_the_context_do_not_count(self):
        first, second = b"\x01\x02\x03", b"\x01\x09\x03"
        same = dict(state_map([]), contextPresentation=[[1, 2]])
        self.assertEqual(self.compare([("RCTX", first)], [("RCTX", second)], same, same), {})
        result = self.compare([("RCTX", first)], [("RCTX", second)])
        self.assertEqual(list(result), ["RCTX"])

    def test_the_local_help_bytes_of_the_scripts_do_not_count(self):
        # The client's help task makes its stack and its tasks longer than the server's; the global values are synced
        server = b"P" + b"S" + b"G" + b"T"
        client = b"P" + b"SSS" + b"G" + b"TTTT"
        server_map = dict(state_map([]), scriptPresentation=[[1, 2], [3, 4]])
        client_map = dict(state_map([]), scriptPresentation=[[1, 4], [5, 9]])
        self.assertEqual(self.compare([("LHVM", server)], [("LHVM", client)], server_map, client_map), {})
        changed = b"P" + b"SSS" + b"H" + b"TTTT"
        result = self.compare([("LHVM", server)], [("LHVM", changed)], server_map, client_map)
        self.assertEqual(list(result), ["LHVM"])
        # With no ranges (a game for one player) the whole block counts
        result = self.compare([("LHVM", server)], [("LHVM", client)])
        self.assertEqual(list(result), ["LHVM"])

    def test_a_section_of_presentation_only_that_the_server_does_not_write_is_the_same(self):
        server = sections_block([("magic", b"\x01")])
        client = sections_block([("magic", b"\x01"), ("localParticles", b"\x05\x06")])
        result = self.compare(
            [("SYST", server)],
            [("SYST", client)],
            state_map([("magic", 1, [])]),
            state_map([("magic", 1, []), ("localParticles", 2, [(0, 2)])]),
        )
        self.assertEqual(result, {})

    def test_a_synced_section_that_only_one_computer_writes_differs(self):
        server = sections_block([("magic", b"\x01")])
        client = sections_block([("magic", b"\x01"), ("fire", b"\x05")])
        result = self.compare(
            [("SYST", server)],
            [("SYST", client)],
            state_map([("magic", 1, [])]),
            state_map([("magic", 1, []), ("fire", 1, [])]),
        )
        self.assertEqual(list(result["SYST"]), ["fire"])

    def test_a_map_that_does_not_give_a_section_is_refused(self):
        block = sections_block([("magic", b"\x01\x02")])
        with self.assertRaises(ValueError):
            self.compare(
                [("SYST", block)], [("SYST", block)], state_map([("magic", 1, [])]), state_map([("magic", 2, [])])
            )

    def test_the_camera_and_the_local_values_of_the_clock_do_not_count(self):
        first = [("CAMR", b"\x01"), ("TIME", clock_block(remainder=5, local_seed=1, streams=["a"]))]
        second = [("CAMR", b"\x02"), ("TIME", clock_block(remainder=9, local_seed=2, streams=["b"]))]
        self.assertEqual(self.compare(first, second), {})

    def test_the_place_of_the_timer_is_local(self):
        first = [("TIME", clock_block(place=(20, 0, 0, 5, 9)))]
        second = [("TIME", clock_block(place=(40, 20, 1, 6, 10)))]
        self.assertEqual(self.compare(first, second), {})
        self.assertEqual(save_diff.read_clock(clock_block(place=(20, 0, 1, 5, 9)))["timerMs"], 20)
        self.assertNotIn("timerMs", save_diff.read_clock(clock_block()))

    def test_the_synced_seed_and_its_draws_count(self):
        result = self.compare(
            [("TIME", clock_block(draws=100))],
            [("TIME", clock_block(draws=101))],
            state_map([], PARTS, draws=100),
            state_map([], PARTS, draws=101),
        )
        self.assertEqual(result["TIME"], {"syncedDraws": [100, 101]})
        self.assertEqual(result["syncedDraws"], [100, 101])

    def test_other_blocks_count_whole(self):
        result = self.compare([("SOBJ", b"\x01\x02")], [("SOBJ", b"\x01\x03")])
        self.assertEqual(result["SOBJ"]["first"], 1)
        result = self.compare([("SOBJ", b"\x01")], [])
        self.assertEqual(result["SOBJ"], {"only_in": "a"})

    def test_world_states_of_other_turns_differ(self):
        result = self.compare([], [], state_map([], turn=250), state_map([], turn=251))
        self.assertEqual(result["turn"], [250, 251])


class SaveDiffTests(unittest.TestCase):
    def test_same_files_give_nothing(self):
        data = world([("TIME", b"\x01\x02"), ("SYST", sections_block([("fire", b"\x00")]))])
        self.assertEqual(save_diff.compare_files(data, data), {})

    def test_field_that_differs_is_named_with_its_entity(self):
        first = entities_block(
            [1, 2], [("Transform", ["position", "scale"], [(1, [b"\x00" * 4, b"\x01"]), (2, [b"\x00" * 4, b"\x01"])])]
        )
        second = entities_block(
            [1, 2], [("Transform", ["position", "scale"], [(1, [b"\x00" * 4, b"\x01"]), (2, [b"\x00" * 4, b"\x02"])])]
        )
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", second)]))
        values = result["ECSW"]["detail"]["components"]["Transform"]["values"]
        self.assertEqual(list(values), ["scale"])
        self.assertEqual(values["scale"]["entities"], 1)
        self.assertEqual(values["scale"]["examples"][0]["entity"], "2v0")

    def test_rows_in_another_order_are_told(self):
        rows = [(1, [b"\x00"]), (2, [b"\x00"])]
        first = entities_block([1, 2], [("Tag", ["value"], rows)])
        second = entities_block([1, 2], [("Tag", ["value"], list(reversed(rows)))])
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", second)]))
        self.assertTrue(result["ECSW"]["detail"]["components"]["Tag"]["rows"]["same_set_other_order"])

    def test_section_that_differs_is_named(self):
        first = sections_block([("fire", b"\x00\x00"), ("snow", b"\x01")])
        second = sections_block([("fire", b"\x00\x00\x05"), ("snow", b"\x01")])
        result = save_diff.compare_files(world([("SYST", first)]), world([("SYST", second)]))
        detail = result["SYST"]["detail"]
        self.assertEqual(list(detail), ["fire"])
        self.assertEqual(detail["fire"]["sizes"], [2, 3])

    def test_other_block_gives_the_first_place(self):
        result = save_diff.compare_files(
            world([("TIME", b"\x00\x00\x00\x00\x07")]), world([("TIME", b"\x00\x00\x00\x00\x08")])
        )
        self.assertEqual(result["TIME"]["bytes"]["first"], 4)

    def test_attempts_differ_in_the_head(self):
        result = save_diff.compare_files(world([], attempts=1), world([], attempts=0))
        self.assertIn("head", result)

    def test_parts_name_the_components_sections_and_blocks(self):
        first = entities_block([1], [("Tag", ["value"], [(1, [b"\x00"])])])
        second = entities_block([1], [("Tag", ["value"], [(1, [b"\x01"])])])
        result = save_diff.compare_files(
            world([("ECSW", first), ("SYST", sections_block([("fire", b"\x00")])), ("TIME", b"\x00")]),
            world([("ECSW", second), ("SYST", sections_block([("fire", b"\x01")])), ("TIME", b"\x01")]),
        )
        self.assertEqual(save_diff.differing_parts(result), ["ECSW:Tag", "SYST:fire", "TIME"])
        self.assertEqual(save_diff.differing_parts({}), [])

    def test_the_start_of_a_game_explains_the_alignment_and_the_towns_at_the_start(self):
        first = entities_block([1], [("Alignment", ["value"], [(1, [b"\x00\x00\x80\x3f"])])])
        second = entities_block([1], [("Alignment", ["value"], [(1, [b"\x00\x00\x00\x00"])])])
        context_a = b"\x07" * 8 + b"\x00\x00\x00\x00"
        context_b = b"\x07" * 8 + b"\x01\x00\x00\x00"
        result = save_diff.compare_files(
            world([("ECSW", first), ("RCTX", context_a)]), world([("ECSW", second), ("RCTX", context_b)])
        )
        self.assertEqual(save_diff.not_game_start(result), [])

    def test_the_towns_at_the_start_come_before_the_last_values_of_the_context(self):
        # The bonus creatures, then the villagers that the debug windows made: one list for each player number. The
        # second player number has one villager.
        lists = [u32(0)] * save_diff.PLAYER_NUMBERS
        lists[1] = u32(1) + u32(9)
        tail = b"\x00" + u32(save_diff.PLAYER_NUMBERS) + b"".join(lists)
        context_a = b"\x07" * 8 + u32(0) + tail
        context_b = b"\x07" * 8 + u32(6) + tail
        self.assertEqual(save_diff.towns_at_start_place(context_a), 8)
        result = save_diff.compare_files(world([("RCTX", context_a)]), world([("RCTX", context_b)]))
        self.assertTrue(result["RCTX"]["towns_at_start_only"])
        self.assertEqual(save_diff.not_game_start(result), [])

    def test_the_start_of_a_game_does_not_explain_the_values_after_the_towns(self):
        tail = b"\x00" + u32(save_diff.PLAYER_NUMBERS) + u32(0) * save_diff.PLAYER_NUMBERS
        context_a = b"\x07" * 8 + u32(0) + tail
        context_b = b"\x07" * 8 + u32(0) + b"\x01" + tail[1:]
        result = save_diff.compare_files(world([("RCTX", context_a)]), world([("RCTX", context_b)]))
        self.assertFalse(result["RCTX"]["towns_at_start_only"])
        self.assertEqual(save_diff.not_game_start(result), ["RCTX"])

    def test_the_start_of_a_game_does_not_explain_other_values(self):
        first = entities_block([1], [("Transform", ["position"], [(1, [b"\x00"])])])
        second = entities_block([1], [("Transform", ["position"], [(1, [b"\x01"])])])
        result = save_diff.compare_files(
            world([("ECSW", first), ("RCTX", b"\x00" * 12), ("TIME", b"\x00")]),
            world([("ECSW", second), ("RCTX", b"\x01" + b"\x00" * 11), ("TIME", b"\x01")]),
        )
        self.assertEqual(save_diff.not_game_start(result), ["ECSW:Transform", "RCTX", "TIME"])

    def test_the_sounds_that_go_at_a_load_are_the_start_of_a_game(self):
        tag = [(2, [b"\x05"])]
        first = entities_block([1, 2], [("SoundTag", ["sound"], tag), ("Tag", ["value"], [(1, [b"\x00"])])])
        second = entities_block([1, 3], [("Tag", ["value"], [(1, [b"\x00"])])])
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", second)]))
        self.assertEqual(save_diff.not_game_start(result), [])
        # A new entity of another kind is not a sound that went
        third = entities_block(
            [1, 3], [("SoundTag", ["sound"], tag), ("Tag", ["value"], [(1, [b"\x00"]), (3, [b"\x00"])])]
        )
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", third)]))
        self.assertIn("ECSW:Tag", save_diff.not_game_start(result))

    def test_the_start_of_a_game_explains_the_mind_of_a_computer_god(self):
        first = entities_block([1], [("ComputerPlayer", ["mind", "speed"], [(1, [b"\x01", b"\x00"])])])
        second = entities_block([1], [("ComputerPlayer", ["mind", "speed"], [(1, [b"\x02", b"\x00"])])])
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", second)]))
        self.assertEqual(save_diff.not_game_start(result), [])
        third = entities_block([1], [("ComputerPlayer", ["mind", "speed"], [(1, [b"\x01", b"\x01"])])])
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", third)]))
        self.assertEqual(save_diff.not_game_start(result), ["ECSW:ComputerPlayer"])

    def test_the_end_of_a_temple_visit_explains_only_the_temple_sections(self):
        first = sections_block([("temple", b"\x01"), ("helpText", b"\x01"), ("fire", b"\x00")])
        second = sections_block([("temple", b"\x00"), ("helpText", b"\x00"), ("fire", b"\x00")])
        result = save_diff.compare_files(world([("SYST", first)]), world([("SYST", second)]))
        self.assertEqual(save_diff.not_temple_visit(result), [])
        third = sections_block([("temple", b"\x00"), ("helpText", b"\x01"), ("fire", b"\x01")])
        result = save_diff.compare_files(world([("SYST", first)]), world([("SYST", third)]))
        self.assertEqual(save_diff.not_temple_visit(result), ["SYST:fire"])

    def test_the_count_of_the_changed_altitudes_comes_from_the_altitudes_block(self):
        self.assertEqual(save_diff.changed_altitudes(world([("LALT", u32(3) + b"\x00" * 15)])), 3)
        self.assertEqual(save_diff.changed_altitudes(world([("TIME", b"\x00")])), 0)

    def test_the_start_of_a_game_does_not_explain_the_creature_records(self):
        # A saved game keeps the changed altitudes, so the heights of the creatures stay the same after a load
        result = save_diff.compare_files(world([("OBJS", b"\x00")]), world([("OBJS", b"\x01")]))
        self.assertEqual(save_diff.not_game_start(result), ["OBJS"])


def creature_records(agenda_state=1, word08=0, health=b"\x00\x00\x80\x3f", in_temple=0):
    """A records block (OBJS) and its keys block (KEYS) with one creature that keeps a plan, and no leash. The plan's
    agenda has one step after its current step."""
    record = u32(save_diff.CREATURE_TYPE) + u32(0)
    record += u32(0) + u32(0) + b"\x00"  # thing: checksum, destroyed, flags
    record += b"\x00" * 12 + struct.pack("<H", 0)  # position and its flags: not in the physics
    record += u32(0) + b"\x00" * 12 + u32(0) + b"\x00" * 12  # info, coords, creation index, life, scale, heading
    record += u32(0)  # fire
    record += b"\x00" * 8 + b"\x00"  # move: four words, then the state
    record += u32(0) + b"\x00" * 12 + u32(0) + b"\x00" * 12  # footpath, goal, target, step
    record += u32(0) * 2 + b"\x00" * 6 + u32(0) + u32(0) * 2 + b"\x00" + u32(0) * 2 + b"\x00\x00"
    record += u32(0) * 3 + u32(0) + b"\x00" * 4 + b"\x00" + u32(0) + b"\x00" + u32(0)  # living to its reactions
    record += u32(33) + u32(in_temple) + b"\x00\x01"  # version, temple, index, owner
    record += (u32(0) * 5 + u32(0)) * save_diff.CREATURE_SPELLS + u32(0)  # spells, then no queued spell
    record += u32(1) + u32(0) * 2 + b"\x00\x00" + u32(0) * 5  # processing, sizes, vortex, fizzes, word
    record += u32(0) * 5 + b"\x00" * 12 + u32(0) * 2 + b"\x00" + u32(0) + b"\x00" * 12  # effects to home
    record += health + u32(0) + u32(0) + u32(0)  # fight health, auto fight, no partners, dance
    record += u32(0) * 7 + u32(1)  # canDie to autoScaleShare, then a kept plan
    record += u32(24) + u32(64) + u32(0) * 3  # desire, action, objects
    record += u32(word08) + u32(0) + u32(agenda_state) + u32(1) + u32(0) * 3
    record += u32(5) + u32(0) + u32(0) + b"\x00" * 12 + u32(0) * 3 + u32(0) + u32(0)  # the step
    record += u32(2) + u32(0)  # the agenda's creature (itself) and other
    record += u32(0) * 2 * save_diff.CREED_POWERS
    objects = u32(1) + u32(2) + record + u32(0) + u32(0) + struct.pack("<f", 1.5) + u32(0)
    keys = u32(1) + u32(2) + struct.pack("<Q", 77) + u32(0)
    return objects, keys


class CreatureReloadTests(unittest.TestCase):
    def test_a_save_in_the_temple_explains_only_its_word_of_the_records(self):
        objects_a, keys = creature_records(in_temple=1)
        objects_b, _ = creature_records(in_temple=0)
        result = save_diff.compare_files(
            world([("OBJS", objects_a), ("KEYS", keys)]), world([("OBJS", objects_b), ("KEYS", keys)])
        )
        self.assertEqual(save_diff.differing_parts(result), ["OBJS:2:creature.savedInTemple"])
        self.assertEqual(save_diff.not_saved_in_temple(result), [])
        self.assertEqual(save_diff.not_game_start(result), ["OBJS"])
        # Another field of the record that differs is not explained
        objects_c, _ = creature_records(in_temple=0, health=struct.pack("<f", 0.5))
        result = save_diff.compare_files(
            world([("OBJS", objects_a), ("KEYS", keys)]), world([("OBJS", objects_c), ("KEYS", keys)])
        )
        self.assertEqual(save_diff.not_saved_in_temple(result), ["OBJS"])

    def test_the_records_block_names_each_field(self):
        objects, keys = creature_records()
        names = [name for name, _ in save_diff.read_records(objects, keys)]
        self.assertIn("2:creature.plan.agenda.state", names)
        self.assertIn("2:creature.plan.agenda.steps.0.action", names)
        self.assertEqual(names[-1], "creatures.0.vanillaNumber")

    def test_the_clock_and_the_records_name_the_values_that_differ(self):
        objects_a, keys = creature_records(agenda_state=1, word08=0)
        objects_b, _ = creature_records(agenda_state=0, word08=1)
        result = save_diff.compare_files(
            world([("OBJS", objects_a), ("KEYS", keys), ("TIME", clock_block(synced_seed=1, draws=10))]),
            world([("OBJS", objects_b), ("KEYS", keys), ("TIME", clock_block(synced_seed=2, draws=20))]),
        )
        self.assertEqual(
            save_diff.differing_parts(result),
            [
                "OBJS:2:creature.plan.agenda.word08",
                "OBJS:2:creature.plan.agenda.state",
                "TIME:syncedSeed",
                "TIME:syncedDraws",
            ],
        )
        self.assertEqual(save_diff.not_creature_reload(result), [])
        self.assertEqual(save_diff.not_game_start_or_creature_reload(result), [])
        self.assertEqual(save_diff.not_game_start(result), ["OBJS", "TIME"])

    def test_the_new_creatures_explain_their_mind_their_looks_and_their_actions(self):
        mind = ["idle", "learnt", "planSerial", "agendaSeen", "ownPlanSinceStop"]
        first = entities_block(
            [1],
            [
                ("CreatureMindState", mind, [(1, [b"\x00"] * 5)]),
                ("CreatureMarks", ["marks", "revision"], [(1, [b"\x90", b"\x01"])]),
                ("CreatureObjectAction", ["object"], [(1, [b"\x00"])]),
            ],
        )
        second = entities_block(
            [1],
            [
                ("CreatureMindState", mind, [(1, [b"\x01"] * 5)]),
                ("CreatureMarks", ["marks", "revision"], [(1, [b"\x00", b"\x02"])]),
            ],
        )
        result = save_diff.compare_files(world([("ECSW", first)]), world([("ECSW", second)]))
        self.assertEqual(save_diff.not_creature_reload(result), [])
        # The start of a game alone does not explain them
        self.assertIn("ECSW:CreatureMindState", save_diff.not_game_start(result))

    def test_the_new_creatures_do_not_explain_other_differences(self):
        first = entities_block([1], [("CreatureMindState", ["idle", "drives"], [(1, [b"\x00", b"\x00"])])])
        second = entities_block([1], [("CreatureMindState", ["idle", "drives"], [(1, [b"\x01", b"\x01"])])])
        objects_a, keys = creature_records()
        objects_b, _ = creature_records(health=b"\x00\x00\x00\x3f")
        result = save_diff.compare_files(
            world(
                [
                    ("ECSW", first),
                    ("OBJS", objects_a),
                    ("KEYS", keys),
                    ("TIME", clock_block(local_seed=3)),
                    ("SYST", sections_block([("guidance", b"\x00")])),
                ]
            ),
            world(
                [
                    ("ECSW", second),
                    ("OBJS", objects_b),
                    ("KEYS", keys),
                    ("TIME", clock_block(local_seed=4)),
                    ("SYST", sections_block([("guidance", b"\x01")])),
                ]
            ),
        )
        self.assertEqual(save_diff.not_creature_reload(result), ["ECSW:CreatureMindState", "OBJS", "TIME", "SYST"])
        # A records block that the tool cannot read is not explained
        result = save_diff.compare_files(world([("OBJS", b"\x00")]), world([("OBJS", b"\x01")]))
        self.assertEqual(save_diff.not_creature_reload(result), ["OBJS"])


if __name__ == "__main__":
    unittest.main()
