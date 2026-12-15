#!/usr/bin/env python3
"""Tests of the pure measures of measure.py, on small made-up lands. They need no game data."""

import json
import os
import sys
import tempfile
import unittest

missing = []
for name in ("numpy", "scipy"):
    try:
        __import__(name)
    except ImportError:
        missing.append(name)
if missing:
    # ctest reads 77 as a skipped test. Run it with "uv run python", which has the packages.
    print("Python %s lacks %s: skipped" % (sys.executable, " and ".join(missing)))
    sys.exit(77)
import numpy as np  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import measure  # noqa: E402


def square_island(side=60, edge=10, height=20.0):
    """A flat square island of the given height, with the sea round it."""
    heights = np.zeros((side, side))
    land = np.zeros((side, side), dtype=bool)
    heights[edge : side - edge, edge : side - edge] = height
    land[edge : side - edge, edge : side - edge] = True
    return heights, land


class TerrainMeasures(unittest.TestCase):
    def test_a_flat_square_island(self):
        heights, land = square_island()
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["land_km2"], 40 * 40 * 100 / 1e6)
        self.assertEqual(out["islands"], 1)
        self.assertAlmostEqual(out["main_island_pct"], 100.0)
        self.assertAlmostEqual(out["bbox_fill_pct"], 100.0)
        self.assertEqual(out["peaks_60m"], 0)
        self.assertAlmostEqual(out["height_max_m"], 20.0)

    def test_the_edge_of_a_plateau_is_a_cliff(self):
        heights, land = square_island(height=100.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertGreater(out["cliff_pct"], 5.0)
        self.assertGreater(out["flat_pct"], 50.0)
        self.assertEqual(out["above_100m_pct"], 100.0)
        self.assertEqual(out["terrace_levels"], 1)

    def test_the_coast_for_each_square_kilometre_and_the_cliffs_near_the_sea(self):
        heights, land = square_island(height=100.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["coast_km_per_km2"], out["coast_km"] / out["land_km2"])
        # All the cliffs of a plateau are at its edge, next to the sea
        self.assertAlmostEqual(out["cliff_near_sea_pct"], 100.0)
        self.assertGreater(out["cliff_near_sea_ratio"], 1.0)
        # The edge of the plateau is one band that holds all the cliffs. All the land is above 50 m.
        self.assertAlmostEqual(out["cliff_largest_band_pct"], 100.0)
        self.assertGreater(out["cliff_above_50m_pct"], 0.0)
        self.assertNotIn("cliff_below_50m_pct", out)
        self.assertNotIn("cliff_behind_shore_pct", out)

    def test_the_cliffs_behind_the_bank_of_the_shore(self):
        # A low island of 60 x 60 corners at 20 m, with a hill of 45 m at its middle, 290 m from the sea. The hill is
        # too far from the sea for the band behind the bank.
        heights, land = square_island(side=80, height=20.0)
        heights[38:42, 38:42] = 45.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertGreater(out["cliff_below_50m_pct"], 0.0)
        self.assertAlmostEqual(out["cliff_behind_shore_pct"], 0.0)
        self.assertAlmostEqual(out["flat_behind_shore_pct"], 100.0)
        # A step to 45 m that starts 110 m from the sea is in the band
        heights[20:60, 20:60] = 45.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertGreater(out["cliff_behind_shore_pct"], 0.0)
        self.assertLess(out["flat_behind_shore_pct"], 100.0)

    def test_the_ground_behind_the_top_of_a_sea_cliff(self):
        # A square island at 40 m: its edge is a sea cliff, and the ground behind the top stays level
        heights, land = square_island(side=80, height=40.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["sea_cliff_back_level_pct"], 100.0)
        self.assertAlmostEqual(out["sea_cliff_back_drop_m"], 0.0)
        self.assertAlmostEqual(out["sea_cliff_back_flat_pct"], 100.0)
        # The ground falls to 25 m from the third corner behind the edge: the top is a ridge
        heights[13:67, 13:67] = 25.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertLess(out["sea_cliff_back_level_pct"], 50.0)
        self.assertAlmostEqual(out["sea_cliff_back_drop_m"], 15.0)

    def test_the_water_behind_a_sea_cliff(self):
        # A square island at 40 m: its edge is a sea cliff, and no water is behind it
        heights, land = square_island(side=80, height=40.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["sea_cliff_back_water_pct"], 0.0)
        # A pond 3 to 6 corners behind the edge, which does not touch the sea
        heights[13:17, 30:50] = 30.0
        land[13:17, 30:50] = False
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertGreater(out["sea_cliff_back_water_pct"], 0.0)

    def test_a_low_shore_has_no_sea_cliff_numbers(self):
        heights, land = square_island(height=2.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertNotIn("sea_cliff_back_level_pct", out)

    def test_the_land_between_the_50_m_and_75_m_lines_is_counted(self):
        # An island of 60 x 60 corners at 20 m with a plateau of 20 x 20 corners at 60 m and a top of 10 x 10 corners at
        # 80 m in it
        heights, land = square_island(side=80, height=20.0)
        heights[20:40, 20:40] = 60.0
        heights[25:35, 25:35] = 80.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["land_50_75m_pct"], 300 * 100.0 / land.sum())
        self.assertAlmostEqual(out["above_75m_of_50m_pct"], 25.0)
        # Land with no ground at 50 m or higher has no share above the 75 m line
        heights, land = square_island(height=20.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertEqual(out["land_50_75m_pct"], 0.0)
        self.assertNotIn("above_75m_of_50m_pct", out)

    def test_the_high_ground_is_counted_in_plateaus(self):
        # A low island of 60 x 60 corners (36 ha) with two plateaus of 12 x 12 corners (1.44 ha) at 80 m and one hill of
        # 5 x 5 corners at 60 m, which is less than 1 ha
        heights, land = square_island(side=80, height=20.0)
        heights[15:27, 15:27] = 80.0
        heights[40:52, 40:52] = 80.0
        heights[60:65, 20:25] = 60.0
        out = measure.plateau_measures(heights, land)
        self.assertAlmostEqual(out["plateaus_per_km2"], 2 / 0.36)
        self.assertAlmostEqual(out["plateau_area_median_ha"], 1.44)
        self.assertAlmostEqual(out["plateau_largest_pct"], 144 * 100.0 / (144 + 144 + 25))
        # Land with no high ground has no plateaus
        heights, land = square_island(height=20.0)
        self.assertEqual(measure.plateau_measures(heights, land), {"plateaus_per_km2": 0.0})

    def test_the_rim_and_the_summits_of_the_plateaus_are_measured(self):
        # A low island with a plateau of 20 x 20 corners (4 ha) at 60 m. A top of 10 x 10 corners at 80 m stands 5
        # corners in from the edge of the plateau, so the 75 m line is 6 corners from the 50 m line.
        heights, land = square_island(side=80, height=20.0)
        heights[20:40, 20:40] = 60.0
        heights[25:35, 25:35] = 80.0
        out = measure.plateau_measures(heights, land)
        self.assertAlmostEqual(out["plateau_rim_m"], 60.0)
        # The window of 31 corners round the highest corner holds all of the plateau, so the plateau has one summit
        heights[30, 30] = 90.0
        heights[27, 27] = 85.0
        self.assertAlmostEqual(measure.plateau_measures(heights, land)["plateau_ha_per_summit"], 4.0)
        # A plateau of 40 x 20 corners (8 ha) with two summits 20 corners apart: two summits
        heights, land = square_island(side=80, height=20.0)
        heights[20:60, 20:40] = 60.0
        heights[30, 30] = 90.0
        heights[50, 30] = 85.0
        self.assertAlmostEqual(measure.plateau_measures(heights, land)["plateau_ha_per_summit"], 4.0)
        # A plateau with no ground at 60 m or more has no summit and no 75 m line
        heights, land = square_island(side=80, height=20.0)
        heights[20:40, 20:40] = 55.0
        out = measure.plateau_measures(heights, land)
        self.assertNotIn("plateau_ha_per_summit", out)
        self.assertNotIn("plateau_rim_m", out)

    def test_two_islands_are_counted(self):
        heights, land = square_island(side=80, edge=10)
        heights[30:50, 30:50] = 0.0
        land[30:50, 30:50] = False
        heights[38:42, 38:42] = 5.0
        land[38:42, 38:42] = True
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertEqual(out["islands"], 2)
        self.assertLess(out["main_island_pct"], 100.0)

    def test_the_flat_low_land_for_each_metre_of_coast(self):
        # A flat island 3 m high. The coast is the ring of corners next to the sea. The slope of that ring is too steep,
        # so the flat low land is the 38 x 38 corners inside it.
        heights, land = square_island(height=3.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["flat_under_5m_per_coast_m"], 38 * 38 * 10.0 / (40 * 4 - 4))
        # A high island has no flat low land
        heights, land = square_island(height=20.0)
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertEqual(out["flat_under_5m_per_coast_m"], 0.0)

    def test_the_sand_share_comes_from_the_mask(self):
        heights, land = square_island()
        sand = np.zeros_like(land)
        sand[10:20, 10:50] = True
        out = measure.terrain_measures(heights, land, sand)
        self.assertAlmostEqual(out["sand_pct"], 10 * 40 * 100.0 / (40 * 40))

    def test_the_slope_of_a_ramp(self):
        heights = np.fromfunction(lambda x, z: x * 10.0, (20, 20))
        self.assertTrue(np.allclose(measure.slope_degrees(heights), 45.0))


class GroupMeasures(unittest.TestCase):
    def test_points_within_the_link_share_a_group(self):
        points = np.array([[0, 0], [10, 0], [20, 0], [500, 500]], dtype=float)
        group = measure.groups_of(points, 15)
        self.assertEqual(group[0], group[1])
        self.assertEqual(group[1], group[2])
        self.assertNotEqual(group[0], group[3])

    def test_a_dense_clump_and_a_lone_tree(self):
        rng = np.random.default_rng(3)
        clump = rng.uniform(0, 40, size=(60, 2)).tolist()
        points = clump + [[1000.0, 1000.0]]
        kinds = ["Palm"] * 30 + ["PalmB"] * 30 + ["Oak"]
        out = measure.tree_measures(points, kinds, [True] * 60 + [False], 1.0)
        self.assertEqual(out["trees"], 61)
        self.assertEqual(out["tree_largest_group"], 60)
        self.assertAlmostEqual(out["tree_lone_pct"], 100.0 / 61)
        self.assertAlmostEqual(out["trees_in_forest_pct"], 60 * 100.0 / 61)
        self.assertGreater(out["tree_dense_per_ha_median"], 100.0)
        self.assertEqual(out["tree_kinds_used"], 3)

    def test_the_groups_gather_in_woods(self):
        # Two groups 20 m apart make one wood; a third group 100 m away makes a second wood
        points = [(0, 0), (5, 0), (25, 0), (125, 0)]
        m = measure.tree_measures(points, ["Oak"] * 4, [False] * 4, 1.0)
        self.assertEqual(m["woods_per_km2"], 2.0)
        self.assertAlmostEqual(m["groups_per_wood"], 1.5)
        # The gaps of the groups are 20, 20 and 100 m
        self.assertAlmostEqual(m["group_gap_median_m"], 20.0)

    def test_no_trees(self):
        out = measure.tree_measures([], [], [], 2.0)
        self.assertEqual(out["trees"], 0)
        self.assertEqual(out["trees_per_km2"], 0)

    def test_rock_clumps(self):
        points = [[0, 0], [5, 5], [10, 0], [900, 900]]
        out = measure.rock_measures(points, 1.0)
        self.assertEqual(out["rock_clumps"], 1)
        self.assertAlmostEqual(out["rock_lone_pct"], 25.0)

    def test_rock_lean_height_and_trees(self):
        points = [[0, 0], [3, 4], [100, 0]]
        poses = [(0.1, 0.0), (0.5, 0.2), (0.9, 1.0)]
        out = measure.rock_measures(points, 1.0, poses, [[0, 10], [100, 2]])
        self.assertAlmostEqual(out["rock_nn_median_m"], 5.0)
        self.assertAlmostEqual(out["rock_lean_median_deg"], 28.6478897, places=4)
        self.assertAlmostEqual(out["rock_altitude_median_m"], 0.2)
        self.assertAlmostEqual(out["rock_tree_median_m"], 6.708203932, places=6)
        self.assertAlmostEqual(out["rock_clumps_per_km2"], 2.0)


class CursedMeasures(unittest.TestCase):
    def test_things_within_the_link_are_one_place(self):
        things = [[0, 0], [100, 0], [200, 0], [2000, 0]]
        out = measure.cursed_measures(things, 2)
        self.assertEqual(out["cursed_patches"], 2)
        self.assertEqual(out["dark_mists"], 2)
        self.assertEqual(measure.cursed_measures([], 0)["cursed_patches"], 0)

    def test_only_dark_mists_are_cursed(self):
        self.assertTrue(measure.is_dark(0xC90A0400))
        self.assertTrue(measure.is_dark(0xAC212B29))
        self.assertTrue(measure.is_dark(0x6D505050))
        self.assertFalse(measure.is_dark(0x80808080))
        self.assertFalse(measure.is_dark(0x7E50632F))


class DeadTreeMeasures(unittest.TestCase):
    def test_the_share_of_dead_conifers_and_their_neighbours(self):
        trees = [(0, 0, "Pine", False), (100, 0, "Conifer", False), (200, 0, "Oak", False), (300, 0, "Burnt", False)]
        dead = [(3, 0, "Pine"), (198, 0, "ConiferA"), (302, 0, "ConiferA")]
        out = measure.dead_tree_measures(dead, trees)
        self.assertEqual(out["dead_trees"], 3)
        self.assertAlmostEqual(out["dead_conifer_share_pct"], 60.0)
        # The second and the third dead tree stand nearest the oak. The burnt tree is not a living tree.
        self.assertAlmostEqual(out["dead_trees_among_conifers_pct"], 100.0 / 3.0)

    def test_no_dead_trees(self):
        out = measure.dead_tree_measures([], [(0, 0, "Pine", False)])
        self.assertEqual(out["dead_trees"], 0)
        self.assertEqual(out["dead_conifer_share_pct"], 0.0)
        self.assertNotIn("dead_trees_among_conifers_pct", out)


class FormationMeasures(unittest.TestCase):
    def test_a_ring_of_mushrooms_is_a_fairy_ring(self):
        ring = [(100 + 7 * np.cos(a), 200 + 7 * np.sin(a)) for a in np.linspace(0, 2 * np.pi, 10, endpoint=False)]
        clump = [(900 + 0.5 * k, 900 + 0.3 * k) for k in range(8)]
        out = measure.formation_measures(ring + clump, [], 2.0)
        self.assertEqual(out["magic_mushrooms"], 18)
        self.assertEqual(out["fairy_rings"], 1)
        self.assertAlmostEqual(out["fairy_rings_per_km2"], 0.5)
        # Half a ring has a gap of 180 degrees
        half = [p for p in ring if p[1] >= 200]
        self.assertEqual(measure.formation_measures(half * 2, [], 2.0)["fairy_rings"], 0)

    def test_the_groups_of_lone_pillars(self):
        pillars = [(0, 0), (0, 11), (500, 0), (500, 300)]
        out = measure.formation_measures([], pillars, 4.0)
        self.assertEqual(out["lone_pillars"], 4)
        self.assertAlmostEqual(out["lone_pillars_per_km2"], 1.0)
        self.assertAlmostEqual(out["lone_pillar_groups_per_km2"], 0.75)
        self.assertAlmostEqual(out["lone_pillar_group_gap_median_m"], 300.0)
        self.assertEqual(measure.formation_measures([], [], 4.0)["lone_pillar_groups_per_km2"], 0.0)

    def test_the_clumps_of_mushrooms_and_the_toadstools(self):
        ring = [
            (100 + 7 * np.cos(a), 200 + 7 * np.sin(a), "MagicMushroom")
            for a in np.linspace(0, 2 * np.pi, 10, endpoint=False)
        ]
        clump = [(900 + 0.5 * k, 900, "MagicMushroom") for k in range(4)] + [(905, 900, "Toadstool")]
        pair = [(1500, 100, "Toadstool"), (1501, 100, "Toadstool")]
        out = measure.clump_measures(ring + clump + pair, 2.0)
        self.assertEqual(out["mushroom_clumps"], 2)
        self.assertAlmostEqual(out["mushroom_clumps_per_km2"], 1.0)
        self.assertEqual(out["mushroom_clump_size_max"], 5)
        self.assertEqual(out["toadstools"], 3)
        self.assertEqual(measure.clump_measures([], 2.0)["mushroom_clumps"], 0)

    def test_the_ground_under_the_things(self):
        # A ramp that rises 1 m for each 10 m along x
        heights = np.tile(np.arange(50, dtype=float)[:, None], (1, 50))
        out = measure.ground_measures(heights, [(100, 100), (200, 100), (300, 250)], "tree")
        self.assertAlmostEqual(out["tree_height_median_m"], 20.0)
        self.assertAlmostEqual(out["tree_height_max_m"], 30.0)
        self.assertAlmostEqual(out["tree_slope_p90_deg"], np.degrees(np.arctan(0.1)), places=3)
        self.assertEqual(measure.ground_measures(heights, [], "rock"), {})


class SwampMeasures(unittest.TestCase):
    def test_the_wet_ground_and_its_trees(self):
        land = np.zeros((10, 10), dtype=bool)
        land[0:10, 0:5] = True
        wet = np.zeros_like(land)
        wet[0:2, 0:5] = True
        # Two trees on the wet ground, one on the dry ground and one in the sea
        trees = [(0.0, 0.0), (10.0, 40.0), (50.0, 20.0), (50.0, 90.0)]
        mists = [(0.0, 0.0, 0x8650632F), (40.0, 30.0, 0xFF50632F), (900.0, 0.0, 0x8650632F), (5.0, 5.0, 0x80808080)]
        out = measure.swamp_measures(wet, land, trees, mists)
        self.assertAlmostEqual(out["wet_pct"], 20.0)
        self.assertAlmostEqual(out["wet_trees_per_km2"], 2 / (10 * 100 / 1e6))
        # The land has 3 trees on its 50 corners, the wet ground has 2 trees on its 10 corners
        self.assertAlmostEqual(out["wet_tree_density_ratio"], (2 / 10) / (3 / 50))
        # 50 corners of land are 0.005 square kilometres
        self.assertAlmostEqual(out["green_mists_per_km2"], 3 / 0.005)
        self.assertAlmostEqual(out["green_mist_sheets_per_km2"], 2 / 0.005)

    def test_the_ratio_of_the_lands_taken_together(self):
        a = {"wet_tree_count": 2, "wet_corner_count": 10, "land_tree_count": 3, "land_corner_count": 50}
        b = {"wet_tree_count": 0, "wet_corner_count": 10, "land_tree_count": 6, "land_corner_count": 50}
        # A land with no wet ground does not count
        c = {"land_tree_count": 100, "land_corner_count": 50}
        self.assertAlmostEqual(measure.pooled_wet_ratio([a, b, c]), (2 / 20) / (9 / 100))
        self.assertIsNone(measure.pooled_wet_ratio([c]))

    def test_no_wet_ground_and_no_mist(self):
        land = np.ones((4, 4), dtype=bool)
        out = measure.swamp_measures(np.zeros_like(land), land, [(0.0, 0.0)], [])
        self.assertEqual(out["wet_pct"], 0.0)
        self.assertNotIn("wet_trees_per_km2", out)
        self.assertNotIn("wet_tree_density_ratio", out)
        self.assertEqual(out["green_mists_per_km2"], 0.0)
        self.assertEqual(out["green_mist_sheets_per_km2"], 0.0)


class Comparison(unittest.TestCase):
    def test_the_status_of_a_number(self):
        self.assertEqual(measure.status_of(5, (1, 10)), "ok")
        self.assertEqual(measure.status_of(10.5, (1, 10)), "near")
        self.assertEqual(measure.status_of(40, (1, 10)), "OUT")
        self.assertEqual(measure.status_of(float("nan"), (1, 10)), "n/a")

    def test_the_ranges_over_lands(self):
        ranges = measure.ranges_of([{"a": 3, "b": 1.0}, {"a": 7, "b": float("nan")}])
        self.assertEqual(ranges["a"], [3, 7])
        self.assertEqual(ranges["b"], [1.0, 1.0])


class CliffMeasures(unittest.TestCase):
    def test_a_gorge_between_two_terraces(self):
        """Two plateaus at 60 m with a gorge of four corners between them: two cliff walls face each other."""
        side = 80
        heights = np.zeros((side, side))
        land = np.zeros((side, side), dtype=bool)
        land[10:70, 10:70] = True
        heights[10:70, 10:70] = 60.0
        # The gorge runs along the rows, at the columns 38 to 41, down to 2 m
        heights[10:70, 38:42] = 2.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertGreater(out["cliff_gorge_pct"], 50.0)
        self.assertGreater(out["cliff_face_median_deg"], 60.0)
        # Each wall is about 600 m long
        self.assertGreater(out["cliff_length_median_m"], 500.0)
        self.assertAlmostEqual(out["cliff_terrace_pct"] + out["cliff_coast_pct"] + out["cliff_mountain_pct"], 100.0)

    def test_low_cliffs_that_join_two_plateaus(self):
        """Two plateaus at 100 m on a low island at 20 m, and a ridge at 40 m between them. The cliffs of the ridge
        join the cliff rings of the plateaus into one band, but above 50 m the plateaus are two bands of the same size."""
        side = 100
        heights = np.zeros((side, side))
        land = np.zeros((side, side), dtype=bool)
        land[10:90, 10:90] = True
        heights[10:90, 10:90] = 20.0
        heights[35:65, 25:40] = 100.0
        heights[35:65, 60:75] = 100.0
        heights[45:55, 40:60] = 40.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["cliff_largest_band_above_50m_pct"], 50.0)
        self.assertGreater(out["cliff_largest_band_pct"], out["cliff_largest_band_above_50m_pct"])

    def test_a_single_wall_is_no_gorge(self):
        """A step from 2 m to 60 m across the island: one cliff with no wall that faces it."""
        side = 80
        heights = np.zeros((side, side))
        land = np.zeros((side, side), dtype=bool)
        land[10:70, 10:70] = True
        heights[10:70, 10:40] = 2.0
        heights[10:70, 40:70] = 60.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertEqual(out["cliff_gorge_pct"], 0.0)
        self.assertEqual(out["cliff_mountain_pct"], 0.0)

    def test_the_terrace_cliffs_at_50_m_or_higher(self):
        """A low island at 2 m with a block at 40 m and a smaller block at 90 m on it: two rings of terrace cliffs far
        from the sea. Only the corners of the high ring can be at 50 m or higher."""
        side = 80
        heights = np.zeros((side, side))
        land = np.zeros((side, side), dtype=bool)
        land[5:75, 5:75] = True
        heights[5:75, 5:75] = 2.0
        heights[20:60, 20:60] = 40.0
        heights[30:50, 30:50] = 90.0
        out = measure.terrain_measures(heights, land, np.zeros_like(land))
        self.assertAlmostEqual(out["cliff_terrace_pct"], 100.0)
        self.assertGreater(out["cliff_terrace_above_50m_pct"], 0.0)
        self.assertLess(out["cliff_terrace_above_50m_pct"], 50.0)


class GeneratedTargets(unittest.TestCase):
    def test_the_height_curve_moves_the_height_targets(self):
        curve = np.arange(256) * measure.HEIGHT_UNIT
        curve[200:] += np.arange(56) * 2.0
        self.assertEqual(measure.curve_metres(None, 100.0), 100.0)
        self.assertAlmostEqual(measure.curve_metres(curve, 100.0), 100.0)
        self.assertAlmostEqual(
            measure.curve_metres(curve, 255 * measure.HEIGHT_UNIT), 255 * measure.HEIGHT_UNIT + 110.0
        )
        targets = {"ranges": {"height_max_m": [128.0, 170.85], "slope_p50": [13.0, 23.0]}, "tree_kinds": {}}
        m = {"name": "x", "height_max_m": 250.0, "slope_p50": 15.0, "tree_kind_counts": {}, "land_km2": 1.0}
        _lines, bad = measure.compare_lines(m, targets, curve)
        self.assertEqual(bad, [])
        _lines, bad = measure.compare_lines(m, targets)
        self.assertEqual(bad, ["height_max_m"])

    def test_the_area_totals_do_not_bind_a_generated_land(self):
        targets = {"ranges": {"land_km2": [1.1, 3.9], "trees_per_km2": [200.0, 800.0]}, "tree_kinds": {}}
        m = {"name": "x", "land_km2": 12.0, "trees_per_km2": 100.0, "tree_kind_counts": {}}
        lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, ["trees_per_km2"])
        self.assertTrue(any("free" in line for line in lines))
        _lines, bad = measure.compare_lines(m, targets)
        self.assertEqual(bad, ["land_km2", "trees_per_km2"])

    def test_the_story_metres_reverse_the_curve(self):
        curve = np.arange(256) * measure.HEIGHT_UNIT
        curve[100:] = curve[100] + np.arange(156) * 3.0
        self.assertIs(measure.story_metres(None, 7.0), 7.0)
        for metres in (10.0, 67.0, 100.0, 150.0):
            self.assertAlmostEqual(float(measure.story_metres(curve, measure.curve_metres(curve, metres))), metres)

    def test_the_cliff_rise_is_in_the_metres_of_the_story(self):
        """A block at 120 m of the story on a low island at 2 m. A curve makes the block four times higher above
        67 m. The drawn rise of the band is larger, but the measured rise is the rise of the story."""
        curve = np.arange(256) * measure.HEIGHT_UNIT
        curve[100:] = curve[100] + np.arange(156) * 4.0 * measure.HEIGHT_UNIT
        side = 80
        story = np.zeros((side, side))
        land = np.zeros((side, side), dtype=bool)
        land[5:75, 5:75] = True
        story[5:75, 5:75] = 2.0
        story[25:55, 25:55] = 120.0
        drawn = np.interp(story / measure.HEIGHT_UNIT, np.arange(256), curve)
        without = measure.terrain_measures(story, land, np.zeros_like(land))
        out = measure.terrain_measures(drawn, land, np.zeros_like(land), curve)
        self.assertAlmostEqual(out["cliff_rise_p90_m"], without["cliff_rise_p90_m"])
        self.assertAlmostEqual(out["cliff_rise_median_m"], without["cliff_rise_median_m"])
        self.assertGreater(drawn.max() - 2.0, 2.0 * without["cliff_rise_p90_m"])

    def test_the_largest_band_share_above_50m_does_not_bind_a_generated_land(self):
        targets = {
            "ranges": {"cliff_largest_band_above_50m_pct": [10.2, 34.5], "cliff_rise_p90_m": [61.2, 159.5]},
            "tree_kinds": {},
        }
        m = {
            "name": "x",
            "cliff_largest_band_above_50m_pct": 60.0,
            "cliff_rise_p90_m": 200.0,
            "tree_kind_counts": {},
            "land_km2": 1.0,
        }
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, ["cliff_rise_p90_m"])
        _lines, bad = measure.compare_lines(m, targets)
        self.assertEqual(bad, ["cliff_largest_band_above_50m_pct", "cliff_rise_p90_m"])

    def test_the_largest_cliff_band_and_the_mountain_share_do_not_bind_a_generated_land(self):
        targets = {
            "ranges": {
                "cliff_largest_band_pct": [11.2, 36.5],
                "cliff_mountain_pct": [16.1, 72.9],
                "cliff_rise_p90_m": [61.2, 159.5],
            },
            "tree_kinds": {},
        }
        m = {
            "name": "x",
            "cliff_largest_band_pct": 60.0,
            "cliff_mountain_pct": 90.0,
            "cliff_rise_p90_m": 200.0,
            "tree_kind_counts": {},
            "land_km2": 1.0,
        }
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, ["cliff_rise_p90_m"])
        _lines, bad = measure.compare_lines(m, targets)
        self.assertEqual(bad, ["cliff_largest_band_pct", "cliff_mountain_pct", "cliff_rise_p90_m"])

    def test_the_cliff_rise_binds_only_a_land_of_the_story_size(self):
        targets = {"ranges": {"cliff_rise_p90_m": [61.2, 159.5]}, "tree_kinds": {}}
        m = {"name": "x", "cliff_rise_p90_m": 51.0, "tree_kind_counts": {}, "land_km2": 10.0}
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, [])
        m["land_km2"] = 3.9
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, ["cliff_rise_p90_m"])

    def test_the_cliff_bands_are_free_under_joined_walls(self):
        targets = {
            "ranges": {"cliff_bands_per_km2": [6.0, 20.0], "cliff_largest_band_pct": [11.2, 36.5]},
            "tree_kinds": {},
        }
        m = {
            "name": "x",
            "cliff_bands_per_km2": 2.0,
            "cliff_largest_band_pct": 64.8,
            "tree_kind_counts": {},
            "land_km2": 2.0,
        }
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, [])
        m["cliff_largest_band_pct"] = 20.0
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, ["cliff_bands_per_km2"])


class PathMeasures(unittest.TestCase):
    def test_the_length_and_winding_of_paths_and_the_lantern_spacing(self):
        paths = [[(0.0, 0.0), (30.0, 40.0), (60.0, 0.0)], [(0.0, 0.0), (100.0, 0.0)]]
        lanterns = [(0.0, 0.0), (50.0, 0.0), (130.0, 0.0)]
        m = measure.path_measures(paths, lanterns)
        self.assertAlmostEqual(m["path_length_median_m"], 100.0)
        self.assertAlmostEqual(m["path_length_max_m"], 100.0)
        self.assertAlmostEqual(m["path_winding_median"], (100.0 / 60.0 + 1.0) / 2.0)
        self.assertEqual(m["lanterns"], 3)
        self.assertAlmostEqual(m["lantern_spacing_median_m"], 50.0)

    def test_no_paths_and_no_lanterns(self):
        self.assertEqual(measure.path_measures([], []), {"lanterns": 0})

    def test_the_paths_do_not_bind_a_generated_land(self):
        targets = {"ranges": {"path_winding_median": [1.04, 1.11], "lanterns": [0.0, 48.0]}, "tree_kinds": {}}
        m = {"name": "x", "land_km2": 2.0, "path_winding_median": 1.3, "lanterns": 60, "tree_kind_counts": {}}
        _lines, bad = measure.compare_lines(m, targets, generated=True)
        self.assertEqual(bad, ["lanterns"])


class TownMeasures(unittest.TestCase):
    def test_the_towns_of_an_island(self):
        heights, land = square_island(side=100, edge=10, height=30.0)
        towns = [
            {
                "x": 300.0,
                "z": 300.0,
                "tribe": "NORSE",
                "neutral": False,
                "buildings": 10,
                "houses": 6,
                "fields": 6,
                "villagers": 18,
            },
            {
                "x": 600.0,
                "z": 300.0,
                "tribe": "CELTIC",
                "neutral": True,
                "buildings": 9,
                "houses": 5,
                "fields": 4,
                "villagers": 12,
            },
            {
                "x": 600.0,
                "z": 700.0,
                "tribe": "CELTIC",
                "neutral": True,
                "buildings": 2,
                "houses": 2,
                "fields": 0,
                "villagers": 0,
            },
        ]
        out = measure.town_measures(towns, heights, land, 0.64)
        self.assertAlmostEqual(out["towns_per_km2"], 3 / 0.64)
        self.assertEqual(out["town_tribes"], 2)
        self.assertEqual(out["neutral_towns"], 2)
        self.assertAlmostEqual(out["town_nn_min_m"], 300.0)
        self.assertAlmostEqual(out["town_nn_median_m"], 300.0)
        self.assertAlmostEqual(out["town_height_median_m"], 30.0)
        # The first two towns are 21 corners from the sea and the third 20
        self.assertAlmostEqual(out["town_sea_median_m"], 210.0)
        # The hamlet of two buildings does not count for the size of a town
        self.assertAlmostEqual(out["town_houses_median"], 5.5)
        self.assertAlmostEqual(out["town_villagers_median"], 15.0)
        self.assertAlmostEqual(out["town_fields_median"], 5.0)

    def test_the_shares_of_the_buildings_of_the_towns(self):
        heights, land = square_island(side=100, edge=10, height=30.0)
        base = {"tribe": "NORSE", "neutral": True, "buildings": 9, "houses": 6, "fields": 6, "villagers": 12}
        towns = [
            dict(base, x=300.0, z=300.0, fish_farms=3, wonder=1, creche=1, storage_pit=1, house_kinds=5),
            dict(base, x=600.0, z=300.0, fish_farms=0, wonder=0, creche=1, storage_pit=0, house_kinds=3),
        ]
        out = measure.town_measures(towns, heights, land, 0.64)
        self.assertAlmostEqual(out["town_fish_farm_pct"], 50.0)
        self.assertAlmostEqual(out["town_wonder_pct"], 50.0)
        self.assertAlmostEqual(out["town_creche_pct"], 100.0)
        self.assertAlmostEqual(out["town_storage_pit_pct"], 50.0)
        self.assertAlmostEqual(out["town_house_kinds_median"], 4.0)
        # An older dump without these values gives no shares
        self.assertNotIn("town_fish_farm_pct", measure.town_measures([dict(base, x=0.0, z=0.0)], heights, land, 0.64))

    def test_a_generated_town_reads_the_new_values(self):
        town = measure.generated_town([1.0, 2.0, 3, 1, 9, 6, 6, 12, 2, 0, 1, 1, 4])
        self.assertEqual(town["fish_farms"], 2)
        self.assertEqual(town["house_kinds"], 4)
        self.assertNotIn("fish_farms", measure.generated_town([1.0, 2.0, 3, 1, 9, 6, 6, 12]))

    def test_a_land_without_towns_has_no_town_numbers(self):
        heights, land = square_island()
        self.assertEqual(measure.town_measures([], heights, land, 1.0), {})


class FlatTopMeasures(unittest.TestCase):
    @staticmethod
    def hill(side=80, top=600.0, flat_radius=6, fall=1.0):
        """A round hill that fills the map: a flat top of flat_radius corners, then a slope of fall metres for each
        metre."""
        x, z = np.mgrid[0:side, 0:side]
        distance = np.hypot(x - side // 2, z - side // 2)
        heights = np.maximum(top - np.maximum(distance - flat_radius, 0.0) * 10.0 * fall, 1.0)
        return heights, np.ones((side, side), dtype=bool)

    def test_a_round_top_is_one_group(self):
        heights, land = self.hill()
        out = measure.flat_top_measures(heights, land, [])
        self.assertEqual(out["flat_tops"], 1)
        self.assertEqual(out["flat_tops_unbuilt"], 1)
        self.assertNotIn("flat_tops_shape", out)

    def test_a_sharp_top_is_no_group(self):
        heights, land = self.hill(flat_radius=0)
        self.assertEqual(measure.flat_top_measures(heights, land, [])["flat_tops"], 0)

    def test_a_top_with_a_building_is_built(self):
        heights, land = self.hill()
        out = measure.flat_top_measures(heights, land, [(400.0, 450.0)])
        self.assertEqual(out["flat_tops"], 1)
        self.assertEqual(out["flat_tops_unbuilt"], 0)
        far = measure.flat_top_measures(heights, land, [(0.0, 0.0)])
        self.assertEqual(far["flat_tops_unbuilt"], 1)

    def test_the_shape_counts_the_tops_before_the_curve(self):
        # A top that is flat in the shape is steep when a curve makes it five times higher
        shape, land = self.hill()
        distance = np.hypot(*(np.mgrid[0:80, 0:80] - 40))
        shape = np.where(distance <= 6, 600.0 - distance * 2.0, shape)
        steep = shape * 5.0
        out = measure.flat_top_measures(steep, land, [], shape)
        self.assertEqual(out["flat_tops"], 0)
        self.assertEqual(out["flat_tops_shape"], 1)

    def test_the_shape_is_not_a_target(self):
        self.assertIn("flat_tops_shape", measure.NOT_TARGETS)
        self.assertNotIn("flat_tops_shape", measure.ranges_of([{"flat_tops_shape": 3, "flat_tops": 1}]))


class TempleMeasures(unittest.TestCase):
    @staticmethod
    def slope(side=60, edge=10):
        """An island that rises 1 m for each corner from west to east, with the sea round it"""
        heights, land = square_island(side=side, edge=edge)
        heights[land] = np.broadcast_to(np.arange(side, dtype=float)[None, :], heights.shape)[land]
        return heights, land

    def test_the_share_the_sea_and_the_town_of_each_temple(self):
        heights, land = self.slope()
        # The low temple is at the column 20 and the high temple at the column 40. The first town is 100 m to the
        # west and 10 m lower. The second temple has no town.
        temples = [(200.0, 200.0, 200.0, 100.0), (300.0, 400.0, None, None)]
        out = measure.temple_measures(temples, heights, land)
        self.assertEqual(out["temple_count"], 2)
        # Ten of the forty columns of the island are lower than the column 20, and thirty are lower than the column 40
        self.assertAlmostEqual(out["temple_share_least"], 25.0)
        self.assertAlmostEqual(out["temple_share_most"], 75.0)
        # The sea starts at the row 9, the column 9 and the column 50
        self.assertAlmostEqual(out["temple_sea_least_m"], 100.0)
        self.assertAlmostEqual(out["temple_sea_most_m"], 110.0)
        self.assertAlmostEqual(out["temple_town_least_m"], 100.0)
        self.assertAlmostEqual(out["temple_town_most_m"], 100.0)
        self.assertAlmostEqual(out["temple_town_rise_least_m"], -10.0)
        self.assertAlmostEqual(out["temple_town_rise_most_m"], -10.0)

    def test_the_top_and_the_edge_of_each_temple(self):
        heights, land = square_island(side=60, edge=10)
        heights[land] = 30.0
        # A raised top: a square of 11 by 11 corners, 15 m above the level ground round it
        heights[25:36, 25:36] = 45.0
        out = measure.temple_measures([(300.0, 300.0, None, None)], heights, land)
        self.assertEqual(out["temple_top_least"], 121)
        self.assertAlmostEqual(out["temple_edge_least_m"], -15.0)
        # A top cut into a hill: the ground round it is 15 m higher
        heights[land] = 60.0
        heights[25:36, 25:36] = 45.0
        out = measure.temple_measures([(300.0, 300.0, None, None)], heights, land)
        self.assertEqual(out["temple_top_most"], 121)
        self.assertAlmostEqual(out["temple_edge_most_m"], 15.0)

    def test_no_temples_give_no_numbers(self):
        heights, land = self.slope()
        self.assertEqual(measure.temple_measures([], heights, land), {})

    def test_the_temple_numbers_are_not_in_the_land_ranges(self):
        ranges = measure.ranges_of([{"temple_share_least": 50.0, "temple_count": 1, "flat_tops": 1}])
        self.assertEqual(ranges, {"flat_tops": [1, 1]})

    def test_the_story_and_the_skirmish_lands_have_their_own_ranges(self):
        lands = [
            {"name": "Land1", "temple_share_least": 40.0},
            {"name": "Land2", "temple_share_least": 80.0},
            {"name": "TwoGods", "temple_share_least": 90.0},
            {"name": "Firestorm", "temple_share_least": 60.0},
        ]
        ranges = measure.temple_ranges(lands)
        self.assertEqual(ranges["story"], {"temple_share_least": [40.0, 80.0]})
        self.assertEqual(ranges["skirmish"], {"temple_share_least": [60.0, 90.0]})

    def test_a_land_for_one_player_compares_with_the_story(self):
        targets = {
            "ranges": {},
            "tree_kinds": {},
            "temples": {
                "story": {"temple_sea_least_m": [100.0, 130.0]},
                "skirmish": {"temple_sea_least_m": [120.0, 320.0]},
            },
        }
        one = {"name": "one", "tree_kind_counts": {}, "land_km2": 1.0, "temple_count": 1, "temple_sea_least_m": 300.0}
        lines, bad = measure.compare_lines(one, targets)
        self.assertEqual(bad, ["temple_sea_least_m"])
        self.assertTrue(any("vanilla story" in line for line in lines))
        many = dict(one, temple_count=3)
        self.assertEqual(measure.compare_lines(many, targets)[1], [])

    def test_a_script_gives_the_player_temples_and_their_towns(self):
        script = "\n".join(
            [
                'CREATE_TOWN(0, "100.0,100.0", "PLAYER_ONE", 0, "CELTIC")',
                'CREATE_TOWN(1, "500.0,500.0", "PLAYER_ONE", 0, "CELTIC")',
                'CREATE_TOWN(2, "900.0,900.0", "PLAYER_TWO", 0, "NORSE")',
                'CREATE_PLANNED_CITADEL(0, "150.0,100.0", 0, "PLAYER_ONE", 36000, 1000)',
                'CREATE_CITADEL("800.0,900.0", 0, "PLAYER_TWO", 2552, 1000)',
            ]
        )
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "land.txt")
            with open(path, "w", encoding="latin-1") as handle:
                handle.write(script)
            story = measure.vanilla_temples(path, story=True)
            skirmish = measure.vanilla_temples(path, story=False)
        self.assertEqual(story, [(150.0, 100.0, 100.0, 100.0)])
        self.assertEqual(skirmish, [(150.0, 100.0, 100.0, 100.0), (800.0, 900.0, 900.0, 900.0)])


class Dump(unittest.TestCase):
    def test_a_dump_gives_a_land(self):
        side = 4
        altitude = [0] * 16
        altitude[5] = altitude[6] = altitude[9] = altitude[10] = 50
        country = [0] * 16
        table = [[0, 1, 255]] * 256
        dump = {
            "side": side,
            "altitude": altitude,
            "water": [0] * 16,
            "country": country,
            "countries": [table],
            "surfaces": [0, 3],
            "features": [
                [0, 8, 5.0, 5.0, 0.0, 1.0, 1.0, 1],
                [1, 3, 6.0, 6.0, 0.0, 1.0, 1.0, 0],
                [1, 36, 7.0, 7.0, 0.0, 1.0, 1.0, 0, 0.2, -0.4, 0.3],
                [3, 42, 8.0, 8.0, 0.0, 1.0, 1.0, 0, 0.0, 0.0, 0.0],
                [0, 22, 900.0, 900.0, 0.0, 1.0, 1.0, 0],
                [3, 74, 1000.0, 900.0, 0.0, 4.0, 4.0, 0, 0.0, 0.0, 0.0],
                [3, 30, 9.0, 9.0, 0.0, 0.5, 0.5, 0, 0.0, 0.0, 0.0],
                [4, 18, 10.0, 10.0, 0.0, 1.2, 1.2, 0, 0.0, 0.0, 0.0],
                [4, 17, 11.0, 11.0, 0.0, 1.0, 1.0, 0, 0.0, 0.0, 0.0],
            ],
            "forests": [[1, 5.0, 5.0]],
            "footpaths": 1,
            "towns": 1,
            "path_list": [[1, 0.0, 0.0, 30.0, 40.0]],
            "lanterns": [[0, 3.0, 4.0]],
            "town_list": [[10.0, 20.0, 5, 0, 9, 6, 6, 17]],
            "mists": [[1000.0, 900.0, 0.0, 0x6D505050, 0.58, 2.64], [5.0, 5.0, 0.0, 0x80808080, 1.0, 1.0]],
        }
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "seed1.json")
            with open(path, "w", encoding="utf-8") as handle:
                json.dump(dump, handle)
            model = measure.load_dump(path)
        self.assertEqual(int(model["land"].sum()), 4)
        self.assertEqual(model["trees"], [(5.0, 5.0, "Palm", True), (900.0, 900.0, "Burnt", False)])
        self.assertEqual(model["rocks"], [(7.0, 7.0)])
        self.assertEqual(model["rock_poses"], [(0.4, 0.3)])
        self.assertEqual(model["pillars"], [(8.0, 8.0), (9.0, 9.0)])
        self.assertEqual(model["lone_pillars"], [(9.0, 9.0)])
        # A loose object is not a rock. Only the magic mushroom counts as a mushroom.
        self.assertEqual(model["mushrooms"], [(10.0, 10.0)])
        self.assertTrue(model["sand"][1, 1])
        self.assertEqual(model["mists"], 2)
        self.assertEqual(model["dark_mists"], 1)
        self.assertEqual(len(model["cursed_things"]), 3)
        # The surfaces 0 and 3 are wet sand and grass, which are not wet ground
        self.assertFalse(model["wet"].any())
        self.assertEqual(len(model["mist_list"]), 2)
        self.assertEqual(
            model["town_list"],
            [
                {
                    "x": 10.0,
                    "z": 20.0,
                    "tribe": 5,
                    "neutral": False,
                    "buildings": 9,
                    "houses": 6,
                    "fields": 6,
                    "villagers": 17,
                }
            ],
        )
        self.assertEqual(model["path_list"], [[(0.0, 0.0), (30.0, 40.0)]])
        self.assertEqual(model["lantern_list"], [(3.0, 4.0)])
        self.assertEqual(model["buildings"], [])
        self.assertNotIn("shape", model)

    def test_a_dump_gives_the_temples_and_the_buildings(self):
        side = 4
        dump = {
            "side": side,
            "altitude": [50] * 16,
            "water": [0] * 16,
            "country": [0] * 16,
            "countries": [[[0, 1, 255]] * 256],
            "surfaces": [0, 3],
            "features": [],
            "forests": [],
            "footpaths": 0,
            "towns": 1,
            "mists": [],
            "starts": [[100.0, 200.0, 150.0, 250.0]],
            "town_buildings": [[[3, 0, 140.0, 260.0], [5, 1, 160.0, 240.0]]],
            "metres": [a * 0.67 * (3.0 if a > 40 else 1.0) for a in range(256)],
            "units": [150] * 16,
        }
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "seed2.json")
            with open(path, "w", encoding="utf-8") as handle:
                json.dump(dump, handle)
            model = measure.load_dump(path)
        self.assertEqual(model["buildings"], [(100.0, 200.0), (140.0, 260.0), (160.0, 240.0)])
        self.assertEqual(model["temples"], [(100.0, 200.0, 150.0, 250.0)])
        self.assertAlmostEqual(float(model["shape"][0, 0]), 50 * 0.67)


class StreamMeasures(unittest.TestCase):
    def test_a_stream_down_a_slope_to_the_sea(self):
        # A land that rises 1 m for each 10 m from the sea at the west edge
        heights = np.tile(np.arange(60, dtype=float)[:, None], (1, 60)) - 10.0
        land = heights > 0
        heights = np.maximum(heights, 0.0)
        stream = [(x * 10.0, 300.0) for x in range(40, 9, -1)]
        out = measure.stream_measures([stream], heights, land, [], 1.0)
        self.assertEqual(out["streams"], 1)
        self.assertAlmostEqual(out["stream_length_median_m"], 300.0)
        self.assertAlmostEqual(out["stream_spacing_median_m"], 10.0)
        self.assertAlmostEqual(out["stream_source_median_m"], 30.0)
        self.assertAlmostEqual(out["stream_drop_median_m"], 30.0)
        self.assertAlmostEqual(out["stream_slope_median_pct"], 10.0)
        self.assertAlmostEqual(out["stream_reach_pct"], 100.0)

    def test_a_stream_that_ends_on_dry_ground_does_not_reach(self):
        heights, land = square_island()
        out = measure.stream_measures([[(300.0, 300.0), (310.0, 300.0)]], heights, land, [], 1.0)
        self.assertAlmostEqual(out["stream_reach_pct"], 0.0)

    def test_the_trees_on_the_banks(self):
        heights, land = square_island()
        stream = [(x * 10.0, 300.0) for x in range(15, 46)]
        # Ten trees by the stream and ten far away
        trees = [(200.0 + i * 20.0, 305.0) for i in range(10)] + [(150.0 + i * 20.0, 150.0) for i in range(10)]
        out = measure.stream_measures([stream], heights, land, trees, 0.16)
        self.assertGreater(out["stream_bank_tree_ratio"], 5.0)

    def test_the_trees_near_the_banks(self):
        heights, land = square_island()
        stream = [(x * 10.0, 300.0) for x in range(15, 46)]
        # Ten trees 15 m from the stream, ten on the bank and ten far away
        trees = (
            [(200.0 + i * 20.0, 315.0) for i in range(10)]
            + [(200.0 + i * 20.0, 305.0) for i in range(10)]
            + [(150.0 + i * 20.0, 150.0) for i in range(10)]
        )
        out = measure.stream_measures([stream], heights, land, trees, 0.16)
        self.assertGreater(out["stream_near_tree_ratio"], 3.0)
        # The trees on the bank are not in the ring near the bank
        out = measure.stream_measures([stream], heights, land, trees[10:], 0.16)
        self.assertEqual(out["stream_near_tree_ratio"], 0.0)

    def test_no_streams_give_no_numbers(self):
        heights, land = square_island()
        self.assertEqual(measure.stream_measures([], heights, land, [], 1.0), {})

    def test_the_reach_is_not_a_target(self):
        ranges = measure.ranges_of([{"stream_reach_pct": 50.0, "streams": 2}])
        self.assertNotIn("stream_reach_pct", ranges)
        self.assertIn("streams", ranges)


class LakeShoreMeasures(unittest.TestCase):
    def test_the_sand_edge_of_a_lake_and_of_the_sea(self):
        heights, land = square_island(side=80, edge=10, height=40.0)
        water = ~land
        # A lake at 38 m in the middle, with a ring of sand two cells wide round it
        lake = np.zeros_like(land)
        lake[35:45, 35:45] = True
        water |= lake
        heights[lake] = 37.0
        level = np.where(lake, 38.0, 0.0)
        sand = np.zeros_like(land)
        sand[33:47, 33:47] = True
        sand &= ~lake
        out = measure.lake_shore_measures(heights, water, lake, level, sand)
        self.assertAlmostEqual(out["lake_edge_sand_pct"], 100.0)
        self.assertAlmostEqual(out["sea_edge_sand_pct"], 0.0)
        self.assertLessEqual(out["lake_sand_width_p90_m"], 2 * 10.0 * 1.5)
        self.assertAlmostEqual(out["lake_strip_height_m"], 2.0)
        self.assertAlmostEqual(out["sea_strip_height_m"], 40.0)

    def test_the_sand_of_the_sea_leaves_out_the_sand_of_the_lakes(self):
        heights, land = square_island(side=80, edge=10, height=40.0)
        # A beach one cell wide along the sea, and a ring of sand two cells wide round a lake in the middle
        lake = np.zeros_like(land)
        lake[35:45, 35:45] = True
        land &= ~lake
        heights[lake] = 37.0
        sand = np.zeros_like(land)
        sand[10:70, 10] = True
        sand[33:47, 33:47] = True
        sand &= ~lake
        without = measure.terrain_measures(heights, land, sand)
        out = measure.terrain_measures(heights, land, sand, lake_water=lake)
        # Without the lake mask, the sand of the lake is sand far from the sea
        self.assertGreater(without["sand_sea_p90_m"], 200.0)
        self.assertAlmostEqual(out["sand_sea_median_m"], 10.0)
        self.assertAlmostEqual(out["sand_sea_p90_m"], 10.0)
        self.assertGreater(out["sand_lake_pct"], 0.0)
        self.assertLessEqual(out["sand_lake_p90_m"], 2 * 10.0 * 1.5)


if __name__ == "__main__":
    unittest.main()
