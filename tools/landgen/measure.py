#!/usr/bin/env python3
"""Measures a land with the same numbers for the lands of the story and for lands of the generator.

Read only: it reads the game data and the JSON dumps of the generator, and it never writes a landscape file.

  measure.py vanilla [--out FILE]     measure the eight vanilla lands (needs the game data) and write the targets
  measure.py generated DUMP...        measure each dump of the generator and print its numbers
  measure.py compare DUMP...          print each number of each dump next to the vanilla range

The dumps come from the test program: see README.md.
"""

import argparse
import json
import math
import os
import sys

import numpy as np
from scipy import ndimage
from scipy.spatial import ConvexHull, cKDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cliffs as cliff_numbers  # noqa: E402

TARGETS = os.path.join(HERE, "vanilla_targets.json")
HEIGHT_UNIT = 0.67
CELL = 10.0
# The heights of a generated land can go higher than the lands of the story: the user allowed it on 2026-11-17 ("For
# custom lands via land gen, allow a much greater height"; "Allow for true mountains (snowdonia for example)", deviation
# 233). Such a land has a height field (the "units" of the dump, 0.67 m each) and a curve that gives the metres of each
# altitude. All its heights come from the field. Its height numbers use the heights of the story put through that curve: the targets of height_max_m,
# height_median_m and stream_source_median_m, and the thresholds of above_100m_pct and peaks_60m, are the vanilla altitudes in the metres of
# the curve. The slope, cliff, flat and summit-count numbers keep the vanilla ranges, as the shape of the land.
# The rise of a cliff band (cliff_rise_median_m and cliff_rise_p90_m) is a height: the tool finds the bands on the drawn
# heights, and measures the rise on the heights put back into the metres of the story through the curve (the user's
# decision CLIFF-METRES, 2026-12-10).
HEIGHT_TARGETS = ("height_max_m", "height_median_m", "stream_source_median_m")
# The taller mountains of a generated land make longer cliff walls: the largest band, the mountain share of the cliff
# corners and the share of the largest band above 50 m go over the story ranges, and no rule of the story brings them
# back. The user accepted them as part of the look of the taller mountains on 2026-12-10 (CLIFF-METRES and CLIFF-50M,
# deviation 233), so they do not bind a generated land.
CLIFF_FREE = ("cliff_largest_band_pct", "cliff_mountain_pct", "cliff_largest_band_above_50m_pct")
# The rise of the cliff bands (90th percentile) of a generated land larger than the lands of the story is low: the large
# land makes many low bands (coast, terraces) and only a few tall walls. The user accepted this on 2026-12-14 (CLIFF-LOW
# option a, deviation 233), so the number is free for a land over the largest land of the story.
CLIFF_RISE_FREE = "cliff_rise_p90_m"
STORY_LAND_KM2_MAX = 3.9
# The bands for each km2 are low where the walls of the massifs join into one wall (the walls that CLIFF-METRES
# accepted). The number is free for a land whose largest cliff band is over the story range.
CLIFF_BANDS_KEY = "cliff_bands_per_km2"
CLIFF_JOINED_KEY = "cliff_largest_band_pct"
# A generated land can also be larger than the lands of the story (1.1 to 3.9 km2): the user allowed it on 2026-11-17
# ("LGX-1: allow lands over 4 km2", deviation 233). The area and the totals that grow with the area do not bind a
# generated land. The numbers for each km2 and the shape numbers stay the targets. The land stays one island.
AREA_TOTALS = (
    "land_km2",
    "coast_km",
    "trees",
    "rocks",
    "rock_clumps",
    "big_forests",
    "towns_per_km2",
    "pillars",
    "lone_pillars",
    "magic_mushrooms",
    "fairy_rings",
    "streams",
    "mushroom_clumps",
    "toadstools",
    "aztec_statues",
    "sun_temples",
    "summit_pillars",
)
# The paths of a generated land join the towns and the temple, and are longer and wind more than the footpaths of the
# story (the user allowed it on 2026-11-18: "LGX-4 yes", deviation 233). Their lengths and winding do not bind a
# generated land. The lanterns keep the vanilla count and spacing.
PATH_FREE = ("path_length_median_m", "path_length_max_m", "path_winding_median", "path_winding_p90")
# The towns of a generated land keep the vanilla count and the vanilla distances between towns, so the towns for each km2
# of a land larger than the lands of the story are fewer: towns_per_km2 is free for a generated land.
# A town with fewer buildings than this is a hamlet of the story (1 to 3 buildings). The size of a town (houses, people,
# fields) is measured over the larger towns only.
TOWN_FEWEST_BUILDINGS = 5

# The names of the kinds of tree, in the order of the game's numbers
TREES = (
    "Beech Birch Cedar Conifer ConiferA Oak OakA Olive Palm PalmA PalmB PalmC Pine Bush BushA BushB Cypress "
    "CypressA Copse CopseA Hedge HedgeA Burnt"
).split()
# A generated feature of kind 0 is a tree, one of kind 1 is a static and one of kind 2 is a big forest. Static number 3
# is the dead tree.
DEAD_TREE_STATIC = 3
BIG_FOREST_FEATURE = 2
# A generated feature of kind 3 is a feature of the scenery. The game's numbers 23 to 26 and 29 to 44 are the pillars.
FEATURE_FEATURE = 3
PILLAR_FEATURES = set(range(23, 27)) | set(range(29, 45))
# The fat pillars, the pillars and the second and third pillars (23 to 26 and 29 to 40) are the lone pillars. The spiky
# pillars (41 to 44) are the sea stacks.
LONE_PILLAR_FEATURES = set(range(23, 27)) | set(range(29, 41))
# A generated feature of kind 4 is a loose object. Loose objects 17, 18 and 19 are the Champi mushroom, the magic
# mushroom and the toadstool.
MOBILE_FEATURE = 4
# A generated feature of kind 5 is a standing dead tree, as CREATE_DEAD_TREE makes it. Its type is the kind of tree.
DEAD_TREE_FEATURE = 5
# The pines and conifers: a dead tree of the story stands among them
CONIFERS = ("Pine", "Conifer", "ConiferA")
CHAMPI_OBJECT = 17
MAGIC_MUSHROOM_OBJECT = 18
TOADSTOOL_OBJECT = 19
SMALL_MUSHROOMS = {CHAMPI_OBJECT: "Champi", MAGIC_MUSHROOM_OBJECT: "MagicMushroom", TOADSTOOL_OBJECT: "Toadstool"}
# The mushrooms and toadstools of one clump are 25 m or less apart
CLUMP_LINK = 25.0
# The magic mushrooms of one group are 10 m or less apart. The groups of lone pillars are 50 m or less apart.
MUSHROOM_LINK = 10.0
PILLAR_GROUP_LINK = 50.0
# The game's number of the crater feature, the burnt tree and the link of the things of one cursed place in metres. A
# dark mist has no colour channel above DARK_CHANNEL: the near black, dark and grey smoke mists of the story.
CRATER_FEATURE = 74
# The features of the shrines: the Aztec statue, the sun temple and the large Tibetan pillar
SHRINE_FEATURES = {1: "aztec_statues", 2: "sun_temples", 8: "summit_pillars"}
BURNT = "Burnt"
CURSED_LINK = 150.0
DARK_CHANNEL = 0x50
SURFACE_SAND = (0, 1, 2)  # wet sand, sand and desert sand of the generator
GROUND_SAND = (7, 8)  # sand and wet sand of the land files
# The wet grounds: river mud and wet grass of the generator, and river mud, wet earth, wet gravel, wet solid rock, wet
# grass and rushes of the land files
SURFACE_WET = (7, 8)
GROUND_WET = (3, 4, 10, 16, 19, 21)
# The colour of the green mist of the swamps, without its alpha. The puffs of one sheet are 70 m or less apart.
GREEN_MIST = 0x50632F
SHEET_LINK = 70.0
# A stream reaches the water when its low end is this near the sea, a lake or another stream, in metres. The bank of a
# stream is the ground this near the stream.
STREAM_REACH = 20.0
STREAM_BANK = 10.0
# The near ground of a stream is the ring from the bank out to this distance, in metres. The woods of the story come
# to the banks, so this ring has more trees than the land.
STREAM_NEAR = 20.0
# The numbers that the tool prints but that are not vanilla targets. On the lands of the story, some streams end on dry
# ground. Each stream of a generated land reaches the sea, a lake or another stream (the user, 2026-11-19).
NOT_TARGETS = (
    "stream_reach_pct",
    "wet_trees_per_km2",
    "wet_tree_density_ratio",
    "wet_tree_count",
    "wet_corner_count",
    "land_tree_count",
    "land_corner_count",
    "flat_tops_shape",
)
# The flat tops: the discs of FLAT_TOP_RADIUS corners (30 m) where the slope of each corner is FLAT_TOP_SLOPE or less,
# with the middle at or above the height of FLAT_TOP_SHARE percent of the land. FLAT_TOP_SLOPE is the steepest ground
# under the things of the summit shrine of the third land. The middles of the discs that touch make one group. A group
# that has a temple or a building FLAT_TOP_BUILT metres or nearer is a built top: the designers levelled such ground.
FLAT_TOP_SLOPE = 0.2843
FLAT_TOP_RADIUS = 3
FLAT_TOP_SHARE = 97.0
FLAT_TOP_BUILT = 60.0
# The temples of the players. A land of the story has one player temple: the temple of player one. A skirmish land has
# one temple for each player. The numbers of a temple are the share of the dry land lower than it, its distance from the
# sea, and the distance and the rise from it to the nearest town of its player. Each number has the least and the most
# value over the temples of a land. The targets of a land for one player are the lands of the story, and the targets of
# a land for more than one player are the five skirmish lands.
# The top of a temple is the ground that joins the temple corner along the axes and is TEMPLE_TOP_STEP metres or less
# above or below it, in corners. The edge of the top is the median height of the ground TEMPLE_EDGE_REACH corners out
# of the top, less the height of the temple. Each vanilla top ends at a step: the edge is lower round a raised top, and
# higher round a top cut into a hill.
TEMPLE_NUMBERS = (
    "temple_share_least",
    "temple_share_most",
    "temple_sea_least_m",
    "temple_sea_most_m",
    "temple_town_least_m",
    "temple_town_most_m",
    "temple_town_rise_least_m",
    "temple_town_rise_most_m",
    "temple_top_least",
    "temple_top_most",
    "temple_edge_least_m",
    "temple_edge_most_m",
)
TEMPLE_TOP_STEP = 2.0
TEMPLE_EDGE_REACH = 3
STORY_LANDS = ("Land1", "Land2", "Land3", "Land4", "Land5")
# The skirmish lands that have a temple for each player. The first three are lands of the full targets. The other two
# give only the temple numbers.
SKIRMISH_LANDS = ("TwoGods", "ThreeGods", "FourGods", "Firestorm", "IslandWars")
TEMPLE_ONLY_LANDS = (
    ("Firestorm", "Data/Landscape/mpm_3p_2.lnd", "Scripts/Playgrounds/Firestorm.txt"),
    ("IslandWars", "Data/Landscape/mpm_4p_2.lnd", "Scripts/Playgrounds/Island Wars.txt"),
)


def percentile(values, p):
    return float(np.percentile(values, p)) if len(values) else float("nan")


def slope_degrees(heights):
    """The slope of each corner in degrees, from the height gradient with cells of 10 m."""
    gx, gz = np.gradient(heights, CELL)
    return np.degrees(np.arctan(np.hypot(gx, gz)))


def groups_of(points, link):
    """The group of each point. A point is in the group of each point within link metres of it."""
    count = len(points)
    if count == 0:
        return np.zeros(0, dtype=int)
    parent = list(range(count))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for i, j in cKDTree(points).query_pairs(link):
        a, b = find(i), find(j)
        if a != b:
            parent[a] = b
    return np.array([find(i) for i in range(count)])


def curve_metres(curve, metres):
    """The height on a land with the curve (the metres of each altitude 0 to 255) of a height of the lands of the story"""
    if curve is None:
        return metres
    return float(np.interp(metres / HEIGHT_UNIT, np.arange(len(curve)), curve))


def story_metres(curve, heights):
    """The heights of a land with the curve put back into the metres of the lands of the story. This is the reverse of
    curve_metres. Without a curve, the heights do not change."""
    if curve is None:
        return heights
    return np.interp(heights, curve, np.arange(len(curve))) * HEIGHT_UNIT


def sea_cliff_back_measures(heights, land, slope, sea):
    """The ground behind the top of the sea cliffs. A sea cliff corner is a corner of land with a slope of 40 degrees
    or more, 60 m or nearer to the sea. Its top is the highest land within 2 corners. The ground behind is the land
    below 50 m that is 2 to 6 corners from its nearest sea cliff corner and farther from the sea than that corner.
    sea is the distance from the sea in metres."""
    out = {}
    sea_cliff = land & (slope >= 40) & (sea <= 60)
    if not sea_cliff.any():
        return out
    top = ndimage.maximum_filter(np.where(land, heights, -1e9), size=5)
    distance, (rows, cols) = ndimage.distance_transform_edt(~sea_cliff, return_indices=True)
    steps = np.rint(distance)
    back = land & ~sea_cliff & (heights < 50.0) & (sea > sea[rows, cols]) & (steps >= 2) & (steps <= 6)
    if not back.any():
        return out
    drop = top[rows, cols][back] - heights[back]
    # The share of the ground that stays within 2 m of the top: the level top of the cliff
    out["sea_cliff_back_level_pct"] = float((np.abs(drop) <= 2.0).mean() * 100)
    out["sea_cliff_back_drop_m"] = percentile(drop, 50)
    out["sea_cliff_back_flat_pct"] = float((slope[back] < 5).mean() * 100)
    # The water inland 1 to 8 corners behind a sea cliff: the share of the ground there that is water which does not
    # touch the edge of the map. Here a sea cliff is 60 m or nearer to that open sea, not to a pond. On the lands of
    # the story, the low ground behind a sea cliff holds almost no water.
    wet, _ = ndimage.label(~land)
    edge = np.unique(np.concatenate([wet[0], wet[-1], wet[:, 0], wet[:, -1]]))
    open_sea = np.isin(wet, edge[edge != 0])
    from_open_sea = ndimage.distance_transform_edt(~open_sea)
    open_cliff = land & (slope >= 40) & (from_open_sea <= 6)
    if open_cliff.any():
        reach, (near_rows, near_cols) = ndimage.distance_transform_edt(~open_cliff, return_indices=True)
        near = (
            ~open_sea
            & ~open_cliff
            & (from_open_sea > from_open_sea[near_rows, near_cols])
            & (reach >= 0.5)
            & (reach <= 8)
        )
        if near.any():
            out["sea_cliff_back_water_pct"] = float((~land[near]).mean() * 100)
    return out


def terrain_measures(heights, land, sand, curve=None, lake_water=None):
    """The numbers of the ground. heights is in metres, land and sand are masks of the same shape. curve is the metres
    of each altitude of a land that can be higher than the lands of the story, or None. lake_water is the mask of the
    water of the lakes of a generated land, or None: the sand numbers of the sea then leave out the lake sand."""
    n = int(land.sum())
    out = {}
    if n == 0:
        return out
    slope = slope_degrees(heights)
    # The distance from the sea: the water at altitude 1 or lower. A lake above the sea on a generated land is not
    # the sea.
    open_sea = ~land & (heights <= 1.5 * HEIGHT_UNIT)
    sea = ndimage.distance_transform_edt(~open_sea) * CELL
    h = heights[land]
    s = slope[land]
    out["land_km2"] = n * CELL * CELL / 1e6
    rows = np.where(land.any(axis=1))[0]
    cols = np.where(land.any(axis=0))[0]
    box = (rows[-1] - rows[0] + 1) * (cols[-1] - cols[0] + 1)
    out["bbox_fill_pct"] = n * 100.0 / box
    labels, _count = ndimage.label(land)
    sizes = np.bincount(labels.ravel())[1:]
    out["islands"] = int((sizes >= 5).sum())
    out["main_island_pct"] = float(sizes.max() * 100.0 / n)
    out["height_max_m"] = float(h.max())
    out["height_median_m"] = percentile(h, 50)
    out["above_100m_pct"] = float((h >= curve_metres(curve, 100)).mean() * 100)
    # The land between the 50 m and 75 m lines, and the part of the land at 50 m or higher that is at 75 m or higher. On
    # the lands of the story, the plateaus rise steeply from the 50 m line, so little land stays between the two lines.
    line50, line75 = curve_metres(curve, 50), curve_metres(curve, 75)
    out["land_50_75m_pct"] = float(((h >= line50) & (h < line75)).mean() * 100)
    if (h >= line50).any():
        out["above_75m_of_50m_pct"] = float((h >= line75).sum() * 100.0 / (h >= line50).sum())
    peaks = np.argwhere(
        (heights == ndimage.maximum_filter(heights, size=31)) & land & (heights >= curve_metres(curve, 60))
    )
    out["peaks_60m"] = int(len(peaks))
    out["flat_pct"] = float((s < 5).mean() * 100)
    out["cliff_pct"] = float((s >= 40).mean() * 100)
    # The cliff share of the land at 50 m or higher, and of the lower land. The knee of the height curve of a generated
    # land is near 50 m, so the curve does not change this height.
    high = h >= 50.0
    if high.any():
        out["cliff_above_50m_pct"] = float((s[high] >= 40).mean() * 100)
    if (~high).any():
        out["cliff_below_50m_pct"] = float((s[~high] >= 40).mean() * 100)
    out["slope_p50"] = percentile(s, 50)
    out["slope_p75"] = percentile(s, 75)
    out["slope_p90"] = percentile(s, 90)
    # The terraces: the flat land above 3 m, in bins of 4 m
    flat = land & (slope < 5) & (heights > 3)
    if flat.any():
        hist, _ = np.histogram(heights[flat], bins=np.arange(0, 175, 4))
        share = hist * 100.0 / hist.sum()
        out["terrace_levels"] = int((share >= 5).sum())
        window = np.convolve(hist, np.ones(2, dtype=int), mode="valid")
        out["terrace_top_share_pct"] = float(window.max() * 100.0 / hist.sum())
    # The rise of each band is in the metres of the story
    story = story_metres(curve, heights)
    cliffs, cliff_count = ndimage.label(land & (slope >= 40))
    rises = []
    for i in range(1, cliff_count + 1):
        mask = cliffs == i
        if mask.sum() < 20:
            continue
        ring = ndimage.binary_dilation(mask, iterations=2) & land
        rises.append(story[ring].max() - story[ring].min())
    out["cliff_rise_median_m"] = float(np.median(rises)) if rises else float("nan")
    # The coast: a strip 10 to 40 m from the sea, and the bank 40 to 60 m from it
    coast = land & (sea <= CELL)
    out["coast_km"] = float(coast.sum() * CELL / 1000)
    # The length of the coast for each square kilometre does not grow with the area: it shows the bays and the points
    out["coast_km_per_km2"] = out["coast_km"] / out["land_km2"]
    strip = land & (sea > 9.9) & (sea <= 40)
    bank = land & (sea > 39.9) & (sea <= 60)
    out["shore_strip_height_m"] = percentile(heights[strip], 50)
    out["shore_strip_slope"] = percentile(slope[strip], 50)
    out["shore_bank_height_m"] = percentile(heights[bank], 50)
    out["shore_bank_slope"] = percentile(slope[bank], 50)
    flat_low = land & (slope < 5) & (heights <= 5)
    out["flat_under_5m_pct"] = float(flat_low.sum() * 100.0 / n)
    # The flat low land for each metre of coast. On the lands of the story, 90% or more of the flat land under 5 m is
    # 50 m or nearer to the sea, so this width does not change with the size of the land.
    out["flat_under_5m_per_coast_m"] = float(flat_low.sum() * CELL / coast.sum()) if coast.any() else float("nan")
    footprint = np.hypot(*np.mgrid[-5:6, -5:6]) <= 5
    highest = ndimage.maximum_filter(np.where(land, heights, 0), footprint=footprint)
    near = highest[coast]
    if len(near):
        out["coast_beach_pct"] = float((near < 6).mean() * 100)
        out["coast_cliff_pct"] = float((near >= 20).mean() * 100)
    cliff_all = land & (slope >= 40)
    out["cliff_near_sea_pct"] = float((cliff_all & (sea <= 60)).sum() * 100.0 / max(int(cliff_all.sum()), 1))
    # The cliff share of the land within 60 m of the sea, divided by the cliff share of all the land. Unlike
    # cliff_near_sea_pct, it does not change with the length of the coast for each square kilometre.
    near_sea = land & (sea <= 60)
    if near_sea.any() and cliff_all.any():
        out["cliff_near_sea_ratio"] = float(cliff_all[near_sea].mean() / cliff_all[land].mean())
    # The cliff share of the land below 50 m that is 60 to 200 m from the sea, behind the bank of the shore. On the
    # lands of the story the ground continues to rise in steps there. This share does not change with the length of
    # the coast.
    behind = land & (heights < 50.0) & (sea > 59.9) & (sea < 199.9)
    if behind.any():
        out["cliff_behind_shore_pct"] = float(cliff_all[behind].mean() * 100)
        # The flat share of the same band (slope under 5 degrees)
        out["flat_behind_shore_pct"] = float((slope[behind] < 5).mean() * 100)
    out.update(sea_cliff_back_measures(heights, land, slope, sea))
    beach = land & sand
    out["sand_pct"] = float(beach.sum() * 100.0 / n)
    if lake_water is not None and lake_water.any():
        out.update(lake_sand_measures(land, sand, open_sea, lake_water, n))
    else:
        out["sand_sea_median_m"] = percentile(sea[beach], 50)
        out["sand_sea_p90_m"] = percentile(sea[beach], 90)
    out.update(cliff_numbers.cliff_measures(heights, land, slope, sea, curve_metres(curve, 100), story))
    out.update(plateau_measures(heights, land, curve))
    return out


# A plateau is a group of 1 ha or more of land at 50 m or higher, with the corners that touch at a side or a corner
PLATEAU_HEIGHT = 50.0
SMALLEST_PLATEAU = 100


def plateau_measures(heights, land, curve=None):
    """The plateaus of the high ground: how many for each square kilometre of land, the share of the high ground in the
    largest plateau and the median area. On the lands of the story the high ground is separate plateaus.
    plateau_rim_m is the median distance from the 75 m line to the 50 m line on the plateaus: on the lands of the story,
    one cliff ring at the edge of a plateau goes up through the two lines. plateau_ha_per_summit is the area of the
    plateaus for each summit of 60 m or more on them (the summits of peaks_60m, a group of touching corners is one
    summit): on the lands of the story a large plateau has more than one summit."""
    eight = np.ones((3, 3), dtype=bool)
    high = land & (heights >= curve_metres(curve, PLATEAU_HEIGHT))
    if not high.any():
        return {"plateaus_per_km2": 0.0}
    labels, _count = ndimage.label(high, structure=eight)
    sizes = np.bincount(labels.ravel())[1:]
    plateaus = sizes[sizes >= SMALLEST_PLATEAU]
    km2 = land.sum() * CELL * CELL / 1e6
    out = {
        "plateaus_per_km2": float(len(plateaus) / km2),
        "plateau_largest_pct": float(sizes.max() * 100.0 / high.sum()),
    }
    if not len(plateaus):
        return out
    out["plateau_area_median_ha"] = float(np.median(plateaus) * CELL * CELL / 1e4)
    on_plateau = np.isin(labels, np.flatnonzero(sizes >= SMALLEST_PLATEAU) + 1)
    top = on_plateau & (heights >= curve_metres(curve, 75))
    rim = top & ~ndimage.binary_erosion(top, structure=eight)
    if rim.any():
        out["plateau_rim_m"] = percentile(ndimage.distance_transform_edt(on_plateau)[rim] * CELL, 50)
    peaks = (heights == ndimage.maximum_filter(heights, size=31)) & land & (heights >= curve_metres(curve, 60))
    summit_labels, summit_count = ndimage.label(peaks, structure=eight)
    if summit_count:
        firsts = ndimage.minimum_position(summit_labels, summit_labels, range(1, summit_count + 1))
        summits = sum(1 for row, col in firsts if on_plateau[row, col])
        if summits:
            out["plateau_ha_per_summit"] = float(plateaus.sum() * CELL * CELL / 1e4 / summits)
    return out


def lake_sand_measures(land, sand, open_sea, lake_water, n):
    """The sand numbers of the sea and of the lakes of a generated land. The sea numbers measure only the sand that the
    sea is nearer to than a lake. The lake numbers measure the other sand, with its distance from the lake water. n is
    the count of the land corners."""
    out = {}
    to_sea = ndimage.distance_transform_edt(~(open_sea & ~lake_water)) * CELL
    to_lake = ndimage.distance_transform_edt(~lake_water) * CELL
    beach = land & sand
    by_sea = beach & (to_sea <= to_lake)
    by_lake = beach & ~by_sea
    out["sand_sea_median_m"] = percentile(to_sea[by_sea], 50)
    out["sand_sea_p90_m"] = percentile(to_sea[by_sea], 90)
    out["sand_lake_pct"] = float(by_lake.sum() * 100.0 / n)
    out["sand_lake_median_m"] = percentile(to_lake[by_lake], 50)
    out["sand_lake_p90_m"] = percentile(to_lake[by_lake], 90)
    return out


def tree_measures(points, kinds, in_forest, area_km2):
    """The numbers of the trees. points is a list of (x, z) in metres, kinds a list of names, in_forest a list of flags."""
    n = len(points)
    out = {"trees": n, "trees_per_km2": n / area_km2 if area_km2 else float("nan")}
    if n == 0:
        return out
    counts = {}
    for k in kinds:
        counts[k] = counts.get(k, 0) + 1
    out["tree_kinds_used"] = sum(1 for c in counts.values() if c * 100 >= n)
    out["tree_main_kind_pct"] = max(counts.values()) * 100.0 / n
    out["trees_in_forest_pct"] = sum(1 for f in in_forest if f) * 100.0 / n
    pts = np.asarray(points, dtype=float)
    group = groups_of(pts, 15)
    ids, inverse, size = np.unique(group, return_inverse=True, return_counts=True)
    own = size[inverse]
    out["tree_lone_pct"] = float((own == 1).mean() * 100)
    out["tree_in_groups_21_pct"] = float((own >= 21).mean() * 100)
    out["tree_largest_group"] = int(size.max())
    densities = []
    for g in np.where(size >= 21)[0]:
        member = pts[inverse == g]
        try:
            area = ConvexHull(member).volume / 1e4
        except Exception:  # a line of points has no area
            continue
        densities.append(len(member) / max(area, 0.01))
    out["tree_dense_per_ha_median"] = float(np.median(densities)) if densities else float("nan")
    # The woods: the groups that are 40 m or less apart. The gap from a group to the nearest other group is the distance
    # between their two nearest trees.
    wood = groups_of(pts, 40)
    woods = len(np.unique(wood))
    out["woods_per_km2"] = woods / area_km2 if area_km2 else float("nan")
    out["groups_per_wood"] = len(ids) / woods
    if len(ids) > 1:
        gaps = [cKDTree(pts[inverse != g]).query(pts[inverse == g])[0].min() for g in range(len(ids))]
        out["group_gap_median_m"] = float(np.median(gaps))
    tree = cKDTree(pts)
    neighbours = np.array([len(x) - 1 for x in tree.query_ball_point(pts, 10)])
    out["tree_edge_pct"] = float((neighbours < 3).mean() * 100)
    pairs = list(tree.query_pairs(15))
    if pairs:
        out["tree_mixing_pct"] = sum(1 for i, j in pairs if kinds[i] != kinds[j]) * 100.0 / len(pairs)
    return out


def rock_measures(points, area_km2, poses=None, trees=None):
    """The numbers of the rocks and boulders. points is a list of (x, z) in metres, poses a list of (lean in radians,
    height above the land in metres) for each rock, and trees a list of (x, z)."""
    n = len(points)
    out = {"rocks": n, "rocks_per_km2": n / area_km2 if area_km2 else float("nan"), "rock_clumps": 0}
    if n == 0:
        return out
    pts = np.asarray(points, dtype=float)
    group = groups_of(pts, 20)
    _, size = np.unique(group, return_counts=True)
    out["rock_clumps"] = int((size >= 3).sum())
    out["rock_clumps_per_km2"] = float(len(size) / area_km2) if area_km2 else float("nan")
    out["rock_lone_pct"] = float((size == 1).sum() * 100.0 / n)
    if n >= 2:
        dist, _ = cKDTree(pts).query(pts, 2)
        out["rock_nn_median_m"] = float(np.median(dist[:, 1]))
    if poses:
        lean = np.degrees([p[0] for p in poses])
        out["rock_lean_median_deg"] = float(np.median(lean))
        out["rock_lean_p90_deg"] = float(np.percentile(lean, 90))
        out["rock_altitude_median_m"] = float(np.median([p[1] for p in poses]))
        out["rock_altitude_p90_m"] = float(np.percentile([p[1] for p in poses], 90))
    if trees:
        dist, _ = cKDTree(np.asarray(trees, dtype=float)).query(pts)
        out["rock_tree_median_m"] = float(np.median(dist))
    return out


def is_ring(points):
    """Whether a group of points (an array (n, 2) in metres) is a ring: 6 points or more, all at nearly the same distance
    from their middle, which is more than 3 m, with no gap round the middle of 126 degrees or more."""
    if len(points) < 6:
        return False
    middle = points.mean(0)
    radius = np.hypot(*(points - middle).T)
    angles = np.sort(np.arctan2(points[:, 1] - middle[1], points[:, 0] - middle[0]))
    gaps = np.diff(np.concatenate([angles, [angles[0] + 2 * np.pi]]))
    return bool(radius.mean() > 3.0 and radius.std() / radius.mean() < 0.25 and gaps.max() < 2.2)


def formation_measures(mushrooms, lone_pillars, area_km2):
    """The numbers of the magic mushrooms, the fairy rings and the lone pillars. Each is a list of (x, z) in metres."""
    per_km2 = (lambda n: n / area_km2) if area_km2 else (lambda n: float("nan"))
    out = {
        "magic_mushrooms": len(mushrooms),
        "lone_pillars": len(lone_pillars),
        "lone_pillars_per_km2": per_km2(len(lone_pillars)),
    }
    rings = 0
    if mushrooms:
        pts = np.asarray(mushrooms, dtype=float)
        group = groups_of(pts, MUSHROOM_LINK)
        rings = sum(1 for g in set(group.tolist()) if is_ring(pts[group == g]))
    out["fairy_rings"] = rings
    out["fairy_rings_per_km2"] = per_km2(rings)
    if lone_pillars:
        pts = np.asarray(lone_pillars, dtype=float)
        group = groups_of(pts, PILLAR_GROUP_LINK)
        ids = sorted(set(group.tolist()))
        out["lone_pillar_groups_per_km2"] = per_km2(len(ids))
        if len(ids) >= 2:
            middles = np.array([pts[group == g].mean(0) for g in ids])
            dist, _ = cKDTree(middles).query(middles, 2)
            out["lone_pillar_group_gap_median_m"] = float(np.median(dist[:, 1]))
    else:
        out["lone_pillar_groups_per_km2"] = 0.0
    return out


def clump_measures(things, area_km2):
    """The numbers of the clumps of small mushrooms. things is a list of (x, z, kind) in metres, with the kind Champi,
    MagicMushroom or Toadstool. A clump is a group of things that are CLUMP_LINK metres or less apart and that is not a
    fairy ring."""
    per_km2 = (lambda n: n / area_km2) if area_km2 else (lambda n: float("nan"))
    toadstools = sum(1 for t in things if t[2] == "Toadstool")
    out = {
        "toadstools": toadstools,
        "toadstools_per_km2": per_km2(toadstools),
        "mushroom_clumps": 0,
        "mushroom_clumps_per_km2": 0.0,
    }
    if not things:
        return out
    pts = np.asarray([(t[0], t[1]) for t in things], dtype=float)
    group = groups_of(pts, CLUMP_LINK)
    sizes = []
    for g in set(group.tolist()):
        member = pts[group == g]
        if not is_ring(member):
            sizes.append(len(member))
    out["mushroom_clumps"] = len(sizes)
    out["mushroom_clumps_per_km2"] = per_km2(len(sizes))
    if sizes:
        out["mushroom_clump_size_max"] = max(sizes)
    return out


def shrine_measures(shrines, area_km2):
    """The numbers of the features of the shrines. shrines maps each name of SHRINE_FEATURES to a list of (x, z) in
    metres."""
    out = {}
    for name in SHRINE_FEATURES.values():
        count = len(shrines.get(name, []))
        out[name] = count
        out[f"{name}_per_km2"] = count / area_km2 if area_km2 else float("nan")
    return out


def flat_top_groups(heights, land):
    """The label grid of the flat-top groups and their count. heights is in metres."""
    gx, gz = np.gradient(heights, CELL)
    flat = (np.hypot(gx, gz) <= FLAT_TOP_SLOPE) & land
    r = FLAT_TOP_RADIUS
    disc = np.hypot(*np.mgrid[-r : r + 1, -r : r + 1]) <= r
    middles = ndimage.binary_erosion(flat, structure=disc)
    lowest = np.percentile(heights[land], FLAT_TOP_SHARE)
    return ndimage.label(middles & (heights >= lowest))


def flat_top_measures(heights, land, buildings, shape=None):
    """The flat tops of the highest ground. buildings is a list of (x, z) in metres: the temples and the buildings of the
    towns. shape is the heights in metres of the altitudes of a land with a height curve, before the curve: its flat
    tops are flat_tops_shape, which is not a target."""
    out = {}
    if not land.any():
        return out
    labels, count = flat_top_groups(heights, land)
    built = 0
    if count and len(buildings):
        tree = cKDTree(np.asarray(buildings, dtype=float))
        for group in range(1, count + 1):
            xs, zs = np.nonzero(labels == group)
            distances, _ = tree.query(np.column_stack((xs * CELL, zs * CELL)))
            built += int(distances.min() <= FLAT_TOP_BUILT)
    out["flat_tops"] = count
    out["flat_tops_unbuilt"] = count - built
    if shape is not None:
        out["flat_tops_shape"] = flat_top_groups(shape, land)[1]
    return out


def temple_top(heights, land, corner):
    """The top of the temple at corner: the dry ground that joins it along the axes and is TEMPLE_TOP_STEP metres or less
    above or below it"""
    near = land & (np.abs(heights - heights[corner]) <= TEMPLE_TOP_STEP)
    near[corner] = True
    parts, _ = ndimage.label(near)
    return parts == parts[corner]


def temple_measures(temples, heights, land):
    """The numbers of the player temples. temples is a list of (x, z, town x, town z) in metres: each temple and the
    nearest town of its player, or None for the town when the player has no town. heights is in metres."""
    out = {}
    if not temples or not land.any():
        return out
    side = heights.shape[0]

    def corner(x, z):
        return min(max(int(round(x / CELL)), 0), side - 1), min(max(int(round(z / CELL)), 0), side - 1)

    # The distance from the sea, as in terrain_measures: a lake above the sea is not the sea
    open_sea = ~land & (heights <= 1.5 * HEIGHT_UNIT)
    sea = ndimage.distance_transform_edt(~open_sea) * CELL
    dry = heights[land]
    shares, seas, towns, rises, tops, edges = [], [], [], [], [], []
    for x, z, town_x, town_z in temples:
        i, j = corner(x, z)
        shares.append(float((dry < heights[i, j]).mean() * 100))
        seas.append(float(sea[i, j]))
        top = temple_top(heights, land, (i, j))
        tops.append(int(top.sum()))
        out_of_top = ndimage.distance_transform_edt(~top)
        edge = land & (out_of_top > TEMPLE_EDGE_REACH - 0.5) & (out_of_top <= TEMPLE_EDGE_REACH + 0.5)
        if edge.any():
            edges.append(float(np.median(heights[edge]) - heights[i, j]))
        if town_x is not None:
            ti, tj = corner(town_x, town_z)
            towns.append(float(math.hypot(town_x - x, town_z - z)))
            rises.append(float(heights[ti, tj] - heights[i, j]))
    for name, values in (
        ("temple_share", shares),
        ("temple_sea", seas),
        ("temple_town", towns),
        ("temple_town_rise", rises),
        ("temple_top", tops),
        ("temple_edge", edges),
    ):
        if values:
            unit = "" if name in ("temple_share", "temple_top") else "_m"
            out[f"{name}_least{unit}"] = min(values)
            out[f"{name}_most{unit}"] = max(values)
    out["temple_count"] = len(temples)
    return out


def ground_measures(heights, points, prefix):
    """The ground under a list of things, (x, z) in metres: the median, the 90th percentile and the highest height in
    metres of the corner nearest each thing, and the 90th percentile of the slope there in degrees. heights is in metres
    as the game draws the land."""
    if len(points) == 0:
        return {}
    slope = slope_degrees(heights)
    side_x, side_z = heights.shape
    pts = np.asarray([(p[0], p[1]) for p in points], dtype=float)
    i = np.clip(np.rint(pts[:, 0] / CELL).astype(int), 0, side_x - 1)
    j = np.clip(np.rint(pts[:, 1] / CELL).astype(int), 0, side_z - 1)
    h = heights[i, j]
    s = slope[i, j]
    return {
        f"{prefix}_height_median_m": percentile(h, 50),
        f"{prefix}_height_p90_m": percentile(h, 90),
        f"{prefix}_height_max_m": float(h.max()),
        f"{prefix}_slope_p90_deg": percentile(s, 90),
    }


def big_forest_measures(points, trees, area_km2):
    """The numbers of the big forests. points is a list of (x, z) in metres, trees the list of the trees."""
    n = len(points)
    out = {"big_forests": n, "big_forests_per_km2": n / area_km2 if area_km2 else float("nan")}
    if n >= 2:
        pts = np.array(points, dtype=float)
        dist, _ = cKDTree(pts).query(pts, 2)
        out["big_forest_gap_median_m"] = float(np.median(dist[:, 1]))
    if n and trees:
        dist, _ = cKDTree(np.array([(t[0], t[1]) for t in trees], dtype=float)).query(np.array(points, dtype=float))
        out["big_forest_tree_median_m"] = float(np.median(dist))
    return out


def is_dark(colour):
    """Whether a mist colour, 0xAARRGGBB, is a dark mist of a cursed place."""
    return max((colour >> 16) & 0xFF, (colour >> 8) & 0xFF, colour & 0xFF) <= DARK_CHANNEL


def cursed_measures(things, dark_mists):
    """The cursed places: the groups of burnt trees, craters and dark mists that are CURSED_LINK metres or less apart."""
    groups = groups_of(np.array(things, dtype=float).reshape(-1, 2), CURSED_LINK)
    return {"cursed_patches": len(set(groups.tolist())), "dark_mists": dark_mists}


def dead_tree_measures(dead_trees, trees):
    """The numbers of the standing dead trees. dead_trees is a list of (x, z, kind) and trees a list of (x, z, kind, ...)
    of the living trees, in metres. The share is of the pines and conifers, dead and living. A dead tree is among
    conifers when its nearest living tree that is not burnt is a pine or a conifer."""
    living = [t for t in trees if t[2] != BURNT]
    conifers = sum(1 for t in living if t[2] in CONIFERS)
    out = {"dead_trees": len(dead_trees)}
    if conifers + len(dead_trees):
        out["dead_conifer_share_pct"] = len(dead_trees) * 100.0 / (conifers + len(dead_trees))
    if dead_trees and living:
        pts = np.array([(t[0], t[1]) for t in living], dtype=float)
        _, nearest = cKDTree(pts).query(np.array([(d[0], d[1]) for d in dead_trees], dtype=float))
        among = sum(1 for i in np.atleast_1d(nearest) if living[int(i)][2] in CONIFERS)
        out["dead_trees_among_conifers_pct"] = among * 100.0 / len(dead_trees)
    return out


def swamp_measures(wet, land_mask, trees, mists):
    """The numbers of the wet ground and the green mist. wet and land_mask are masks of the corners, trees a list of
    (x, z) in metres and mists a list of (x, z, colour)."""
    n = int(land_mask.sum())
    out = {}
    wet = wet & land_mask
    count = int(wet.sum())
    if n:
        out["wet_pct"] = count * 100.0 / n
    if count:
        side = wet.shape[0]
        on = 0
        on_land = 0
        for x, z in trees:
            i = min(max(int(round(x / CELL)), 0), side - 1)
            j = min(max(int(round(z / CELL)), 0), wet.shape[1] - 1)
            on += bool(wet[i, j])
            on_land += bool(land_mask[i, j])
        wet_density = on / (count * CELL * CELL / 1e6)
        # The numbers of one land are only for the record. A land with no tree on its wet ground gives 0, one swamp
        # stand gives a very high value, and the wet ground of a land is a few corners. The score is the ratio of the
        # lands taken together (pooled_wet_ratio).
        out["wet_trees_per_km2"] = wet_density
        out.update(wet_tree_count=on, wet_corner_count=count, land_tree_count=on_land, land_corner_count=n)
        if on_land:
            out["wet_tree_density_ratio"] = wet_density / (on_land / (n * CELL * CELL / 1e6))
    # The green mist for each square kilometre of land, so that a large land compares with the lands of the story
    green = [(m[0], m[1]) for m in mists if (int(m[2]) & 0xFFFFFF) == GREEN_MIST]
    sheets = len(set(groups_of(np.array(green, dtype=float).reshape(-1, 2), SHEET_LINK).tolist()))
    if n:
        area = n * CELL * CELL / 1e6
        out["green_mists_per_km2"] = len(green) / area
        out["green_mist_sheets_per_km2"] = sheets / area
    return out


def stream_measures(streams, heights, land_mask, trees, area_km2):
    """The numbers of the streams. streams is a list of streams, each a list of (x, z) points in metres; heights are the
    metres of each corner and trees a list of (x, z) in metres. A land with no streams has no stream numbers."""
    streams = [s for s in streams if len(s) >= 2]
    if not streams:
        return {}
    side = heights.shape[0]

    def corner(p):
        return (
            min(max(int(round(p[0] / CELL)), 0), side - 1),
            min(max(int(round(p[1] / CELL)), 0), heights.shape[1] - 1),
        )

    def height(p):
        return float(heights[corner(p)])

    lengths, spacings, sources, drops, slopes, windings, reach = [], [], [], [], [], [], 0
    # The water: the corners that are not land, and the points of the streams 5 m apart
    sea = ndimage.distance_transform_edt(land_mask) * CELL
    dense = []
    for k, s in enumerate(streams):
        for (x0, z0), (x1, z1) in zip(s, s[1:]):
            n = max(1, int(np.hypot(x1 - x0, z1 - z0) / 5.0))
            dense += [(k, x0 + (x1 - x0) * t / n, z0 + (z1 - z0) * t / n) for t in range(n)]
        dense.append((k, s[-1][0], s[-1][1]))
    dense = np.array(dense)
    for k, s in enumerate(streams):
        steps = [float(np.hypot(b[0] - a[0], b[1] - a[1])) for a, b in zip(s, s[1:])]
        length = sum(steps)
        lengths.append(length)
        spacings += steps
        # The source is the higher end: the lands of the story give some streams from the mouth up
        top, low = (s[0], s[-1]) if height(s[0]) >= height(s[-1]) else (s[-1], s[0])
        sources.append(height(top))
        drop = height(top) - height(low)
        drops.append(drop)
        slopes.append(drop / length * 100.0 if length else 0.0)
        straight = float(np.hypot(s[-1][0] - s[0][0], s[-1][1] - s[0][1]))
        windings.append(length / straight if straight else 1.0)
        others = dense[dense[:, 0] != k][:, 1:]
        # The low end, or the last point of a stream that the generator gives from its source down
        ends = (low, s[-1])
        joins = len(others) and min(cKDTree(others).query(end)[0] for end in ends) <= STREAM_REACH
        reach += bool(min(sea[corner(end)] for end in ends) <= STREAM_REACH or joins)
    out = {
        "streams": len(streams),
        "streams_per_km2": len(streams) / area_km2 if area_km2 else float("nan"),
        "stream_length_median_m": float(np.median(lengths)),
        "stream_length_max_m": float(max(lengths)),
        "stream_spacing_median_m": float(np.median(spacings)),
        "stream_source_median_m": float(np.median(sources)),
        "stream_drop_median_m": float(np.median(drops)),
        "stream_slope_median_pct": float(np.median(slopes)),
        "stream_winding_median": float(np.median(windings)),
        "stream_reach_pct": reach * 100.0 / len(streams),
    }
    # The trees on the banks for each hectare, against the trees for each hectare of all the land
    if trees:
        tree = cKDTree(dense[:, 1:])
        ii, jj = np.nonzero(land_mask)
        cells = tree.query(np.stack([ii, jj], 1) * CELL)[0]
        gaps = tree.query(np.array(trees, dtype=float).reshape(-1, 2))[0]
        land_ha = land_mask.sum() * CELL * CELL / 1e4
        bank_ha = (cells <= STREAM_BANK).sum() * CELL * CELL / 1e4
        near_ha = ((cells > STREAM_BANK) & (cells <= STREAM_NEAR)).sum() * CELL * CELL / 1e4
        if bank_ha and land_ha:
            out["stream_bank_tree_ratio"] = ((gaps <= STREAM_BANK).sum() / bank_ha) / (len(trees) / land_ha)
        if near_ha and land_ha:
            near = ((gaps > STREAM_BANK) & (gaps <= STREAM_NEAR)).sum()
            out["stream_near_tree_ratio"] = (near / near_ha) / (len(trees) / land_ha)
    return out


def town_measures(towns, heights, land_mask, area_km2):
    """The numbers of the towns. towns is a list of dicts with x, z (metres), tribe, neutral, buildings, houses, fields
    and villagers."""
    out = {}
    n = len(towns)
    if n == 0:
        return out
    out["towns_per_km2"] = n / area_km2 if area_km2 else float("nan")
    out["town_tribes"] = len({t["tribe"] for t in towns})
    out["neutral_towns"] = sum(1 for t in towns if t["neutral"])
    points = np.array([(t["x"], t["z"]) for t in towns])
    if n > 1:
        nearest = cKDTree(points).query(points, k=2)[0][:, 1]
        out["town_nn_median_m"] = float(np.median(nearest))
        out["town_nn_min_m"] = float(nearest.min())
    sea = ndimage.distance_transform_edt(land_mask) * CELL
    side = heights.shape[0]
    corner = [
        (min(max(int(round(t["x"] / CELL)), 0), side - 1), min(max(int(round(t["z"] / CELL)), 0), side - 1))
        for t in towns
    ]
    out["town_height_median_m"] = float(np.median([heights[i, j] for i, j in corner]))
    out["town_sea_median_m"] = float(np.median([sea[i, j] for i, j in corner]))
    large = [t for t in towns if t["buildings"] >= TOWN_FEWEST_BUILDINGS]
    if large:
        out["town_houses_median"] = float(np.median([t["houses"] for t in large]))
        out["town_villagers_median"] = float(np.median([t["villagers"] for t in large]))
        out["town_fields_median"] = float(np.median([t["fields"] for t in large]))
        # The share of the towns that have each kind of building, built or planned, and the kinds of house of a town
        for key, name in (
            ("fish_farms", "town_fish_farm_pct"),
            ("wonder", "town_wonder_pct"),
            ("creche", "town_creche_pct"),
            ("storage_pit", "town_storage_pit_pct"),
        ):
            if all(key in t for t in large):
                out[name] = 100.0 * sum(1 for t in large if t[key] > 0) / len(large)
        if all("house_kinds" in t for t in large):
            out["town_house_kinds_median"] = float(np.median([t["house_kinds"] for t in large]))
    return out


def path_measures(paths, lanterns):
    """The numbers of the paths and the lanterns. paths is a list of lists of (x, z) in metres. lanterns is a list of
    (x, z) in metres."""
    lengths, winding = [], []
    for p in paths:
        if len(p) < 2:
            continue
        length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(p, p[1:]))
        straight = math.hypot(p[-1][0] - p[0][0], p[-1][1] - p[0][1])
        lengths.append(length)
        if straight > 1.0:
            winding.append(length / straight)
    out = {"lanterns": len(lanterns)}
    if lengths:
        out["path_length_median_m"] = float(np.median(lengths))
        out["path_length_max_m"] = float(max(lengths))
    if winding:
        out["path_winding_median"] = float(np.median(winding))
        out["path_winding_p90"] = percentile(winding, 90)
    if len(lanterns) > 1:
        points = np.array(lanterns, dtype=float)
        nearest = cKDTree(points).query(points, k=2)[0][:, 1]
        out["lantern_spacing_median_m"] = float(np.median(nearest))
    return out


def lake_shore_measures(heights, water, lake_water, lake_level_m, sand):
    """The numbers of the sand edge of the lakes, next to the same numbers of the sea shore. water is the mask of the
    cells with water, lake_water the mask of the water of the lakes (a part of water), lake_level_m the level of the
    lake in metres at each cell of lake_water, sand the mask of the sand. Heights and levels are in metres."""
    out = {}
    sea_water = water & ~lake_water
    land = ~water
    ring = np.ones((3, 3), dtype=bool)
    to_lake, nearest = ndimage.distance_transform_edt(~lake_water, return_indices=True)
    to_lake = to_lake * CELL
    to_sea = ndimage.distance_transform_edt(~sea_water) * CELL
    level = lake_level_m[nearest[0], nearest[1]]
    for name, own, distance, other in (("lake", lake_water, to_lake, to_sea), ("sea", sea_water, to_sea, to_lake)):
        if not own.any():
            continue
        edge = land & ndimage.binary_dilation(own, structure=ring)
        out[f"{name}_edge_cells"] = int(edge.sum())
        out[f"{name}_edge_sand_pct"] = float(sand[edge].mean() * 100) if edge.any() else float("nan")
        # The sand that this water is the nearest water to, within 200 m
        near = land & sand & (distance <= other) & (distance <= 200)
        out[f"{name}_sand_width_median_m"] = percentile(distance[near], 50)
        out[f"{name}_sand_width_p90_m"] = percentile(distance[near], 90)
        # The strip from 10 to 40 m, as the shore strip of the sea, over the level of its water
        strip = land & (distance > 9.9) & (distance <= 40) & (distance <= other)
        above = heights[strip] - (level[strip] if name == "lake" else 0.0)
        out[f"{name}_strip_height_m"] = percentile(above, 50)
    return out


def measure_land(land):
    """All numbers of a land. land is a dict with heights, land, sand, trees (a list of (x, z, kind, in_forest)), rocks
    (a list of (x, z)), forests, footpaths, mists and towns."""
    out = terrain_measures(land["heights"], land["land"], land["sand"], land.get("curve"), land.get("lake_water"))
    area = out.get("land_km2", 0.0)
    trees = land["trees"]
    out.update(tree_measures([(t[0], t[1]) for t in trees], [t[2] for t in trees], [t[3] for t in trees], area))
    out.update(rock_measures(land["rocks"], area, land.get("rock_poses"), [(t[0], t[1]) for t in trees]))
    out["pillars"] = len(land.get("pillars", []))
    out.update(formation_measures(land.get("mushrooms", []), land.get("lone_pillars", []), area))
    out.update(clump_measures(land.get("small_mushrooms", []), area))
    out.update(shrine_measures(land.get("shrines", {}), area))
    out.update(flat_top_measures(land["heights"], land["land"], land.get("buildings", []), land.get("shape")))
    out.update(temple_measures(land.get("temples", []), land["heights"], land["land"]))
    out.update(ground_measures(land["heights"], [(t[0], t[1]) for t in trees if t[2] != BURNT], "tree"))
    out.update(ground_measures(land["heights"], land["rocks"], "rock"))
    out.update(ground_measures(land["heights"], land.get("cursed_things", []), "cursed"))
    for key in ("forests", "footpaths", "mists", "towns"):
        out[key] = land[key]
    out.update(town_measures(land.get("town_list", []), land["heights"], land["land"], area))
    out.update(big_forest_measures(land.get("big_forests", []), land.get("trees", []), area))
    out.update(cursed_measures(land.get("cursed_things", []), land.get("dark_mists", 0)))
    out.update(dead_tree_measures(land.get("dead_trees", []), trees))
    out.update(path_measures(land.get("path_list", []), land.get("lantern_list", [])))
    out.update(
        stream_measures(land.get("streams", []), land["heights"], land["land"], [(t[0], t[1]) for t in trees], area)
    )
    if "lake_water" in land:
        out.update(
            lake_shore_measures(land["heights"], land["water"], land["lake_water"], land["lake_level_m"], land["sand"])
        )
    if "wet" in land:
        out.update(swamp_measures(land["wet"], land["land"], [(t[0], t[1]) for t in trees], land.get("mist_list", [])))
    kinds = {}
    for t in trees:
        kinds[t[2]] = kinds.get(t[2], 0) + 1
    out["tree_kind_counts"] = kinds
    return out


def sand_mask(country, altitude, tables, surface_of_material, sand_surfaces):
    """The corners whose main material is sand. tables[c] is an array (256, 3): two materials and a coefficient."""
    sand = np.zeros(country.shape, dtype=bool)
    for c, table in enumerate(tables):
        sel = country == c
        if not sel.any():
            continue
        a = altitude[sel]
        idx = np.where(table[a, 2] >= 128, table[a, 0], table[a, 1])
        sand[sel] = np.isin([surface_of_material(int(i)) for i in idx], sand_surfaces)
    return sand


def load_dump(path):
    """The land model of a JSON dump of the generator."""
    with open(path, encoding="utf-8") as handle:
        d = json.load(handle)
    side = d["side"]
    alt = np.array(d["altitude"], dtype=int).reshape(side, side)
    # A newer dump gives the metres of each altitude, and the height of each corner in units of 0.67 m
    curve = np.array(d["metres"], dtype=float) if "metres" in d else None
    plain = curve is None or np.allclose(curve, np.arange(256) * HEIGHT_UNIT)
    units = np.array(d["units"], dtype=float).reshape(side, side) if "units" in d else alt
    water = np.array(d["water"], dtype=int).reshape(side, side)
    country = np.array(d["country"], dtype=int).reshape(side, side)
    tables = [np.array(c, dtype=int).reshape(256, 3) for c in d["countries"]]
    surfaces = d["surfaces"]
    land = (alt > 0) & (water == 0)
    surface_of = lambda i: surfaces[i] if i < len(surfaces) else -1  # noqa: E731
    sand = sand_mask(country, alt, tables, surface_of, SURFACE_SAND)
    wet = sand_mask(country, alt, tables, surface_of, SURFACE_WET)
    trees, rocks, rock_poses, pillars, big_forests, cursed = [], [], [], [], [], []
    mushrooms, lone_pillars, small_mushrooms, dead_trees = [], [], [], []
    shrines = {name: [] for name in SHRINE_FEATURES.values()}
    for feature in d["features"]:
        kind, typ, x, z, _angle, _size, _max, forest = feature[:8]
        # Newer dumps add the two angles of the lean and the height above the land of each static
        x_angle, z_angle, altitude = feature[8:11] if len(feature) >= 11 else (0.0, 0.0, 0.0)
        if kind == 0:
            trees.append((x, z, TREES[typ] if typ < len(TREES) else f"#{typ}", forest != 0))
            if trees[-1][2] == BURNT:
                cursed.append((x, z))
        elif kind == BIG_FOREST_FEATURE:
            big_forests.append((x, z))
        elif kind == FEATURE_FEATURE:
            if typ in PILLAR_FEATURES:
                pillars.append((x, z))
                if typ in LONE_PILLAR_FEATURES:
                    lone_pillars.append((x, z))
            elif typ == CRATER_FEATURE:
                cursed.append((x, z))
            elif typ in SHRINE_FEATURES:
                shrines[SHRINE_FEATURES[typ]].append((x, z))
        elif kind == DEAD_TREE_FEATURE:
            dead_trees.append((x, z, TREES[typ] if typ < len(TREES) else f"#{typ}"))
        elif kind == MOBILE_FEATURE:
            if typ == MAGIC_MUSHROOM_OBJECT:
                mushrooms.append((x, z))
            if typ in SMALL_MUSHROOMS:
                small_mushrooms.append((x, z, SMALL_MUSHROOMS[typ]))
        elif typ != DEAD_TREE_STATIC:
            rocks.append((x, z))
            rock_poses.append((max(abs(x_angle), abs(z_angle)), altitude))
    # A mist of a newer dump is x, z, height, colour, size and edge shrink
    dark = [(m[0], m[1]) for m in d["mists"] if len(m) >= 4 and is_dark(int(m[3]))]
    cursed += dark
    # A newer dump marks the water of the lakes: the still fresh water at the sea level, and the high lakes at their
    # own levels. The level of a high lake is in height units (0.67 m each), not an altitude: above the knee of the
    # curve, one altitude is many units.
    lake_water = np.zeros_like(land)
    lake_level_m = np.zeros(alt.shape, dtype=float)
    if "fresh" in d and "lake_level" in d:
        fresh = np.array(d["fresh"], dtype=int).reshape(side, side) != 0
        level = np.array(d["lake_level"], dtype=float).reshape(side, side)
        high = level >= 0
        lake_level_m = np.where(high, level * HEIGHT_UNIT, 0.0)
        lake_water = (water != 0) & (fresh | high)
    extra = {"water": water != 0, "lake_water": lake_water, "lake_level_m": lake_level_m} if lake_water.any() else {}
    # The temples (the first two values of each start) and the buildings of the towns (x and z are the third and fourth
    # values of each building)
    buildings = [(s[0], s[1]) for s in d.get("starts", [])]
    # The temple of each start and the centre of its town, which is the nearest town of the player
    temples = [(s[0], s[1], s[2], s[3]) if len(s) >= 4 else (s[0], s[1], None, None) for s in d.get("starts", [])]
    buildings += [(b[2], b[3]) for town in d.get("town_buildings", []) for b in town]
    if not plain:
        extra["shape"] = alt * HEIGHT_UNIT
    return {
        **extra,
        "name": os.path.splitext(os.path.basename(path))[0],
        "buildings": buildings,
        "temples": temples,
        "heights": units * HEIGHT_UNIT,
        "curve": None if plain else curve,
        "land": land,
        "sand": sand,
        "trees": trees,
        "rocks": rocks,
        "rock_poses": rock_poses,
        "pillars": pillars,
        "lone_pillars": lone_pillars,
        "mushrooms": mushrooms,
        "small_mushrooms": small_mushrooms,
        "shrines": shrines,
        "big_forests": big_forests,
        "forests": len(d["forests"]),
        "dead_trees": dead_trees,
        "footpaths": d["footpaths"],
        "path_list": [list(zip(p[1::2], p[2::2])) for p in d.get("path_list", [])],
        "lantern_list": [(m[1], m[2]) for m in d.get("lanterns", [])],
        "mists": len(d["mists"]),
        "towns": d["towns"],
        "cursed_things": cursed,
        "dark_mists": len(dark),
        "town_list": [generated_town(t) for t in d.get("town_list", [])],
        "wet": wet,
        "mist_list": [(m[0], m[1], m[3]) for m in d["mists"] if len(m) >= 4],
        # A newer dump gives the points of each stream in metres
        "streams": d["streams"] if isinstance(d.get("streams"), list) else [],
    }


def generated_town(t):
    """A town of the dump. An older dump has only the first 8 values."""
    town = {
        "x": t[0],
        "z": t[1],
        "tribe": t[2],
        "neutral": t[3] != 0,
        "buildings": t[4],
        "houses": t[5],
        "fields": t[6],
        "villagers": t[7],
    }
    if len(t) >= 13:
        town.update({"fish_farms": t[8], "wonder": t[9], "creche": t[10], "storage_pit": t[11], "house_kinds": t[12]})
    return town


def vanilla_towns(script, objs, towns):
    """The towns of a land of the story, as town_measures takes them. Each person of the script goes to the nearest
    town."""
    from lndread import parse_pos, read_script

    ids = sorted(towns)
    if not ids:
        return []
    tree = cKDTree(np.array([towns[t]["pos"] for t in ids]))
    people = {t: 0 for t in ids}
    for cmd, args in read_script(script):
        place = None
        if cmd == "CREATE_VILLAGER_POS":
            place = parse_pos(args[0])
        elif cmd == "CREATE_TOWN_VILLAGER":
            place = parse_pos(args[1])
        if place:
            people[ids[tree.query(place)[1]]] += 1
    out = []
    for t in ids:
        built = [o for o in objs if o["cls"] in ("abode", "planned") and o.get("town") == t]
        houses = sum(1 for o in built if len(o["kind"].split("_ABODE_")[-1]) == 1)
        fields = sum(1 for o in objs if o["cls"] == "field" and o.get("town") == t)
        farms = sum(1 for o in objs if o["cls"] == "fishfarm" and o.get("town") == t)
        kinds = [o["kind"].split("_ABODE_")[-1] for o in built]
        x, z = towns[t]["pos"]
        out.append(
            {
                "x": x,
                "z": z,
                "tribe": towns[t]["tribe"],
                "neutral": towns[t]["player"] == "NEUTRAL",
                "buildings": len(built),
                "houses": houses,
                "fields": fields,
                "villagers": people[t],
                "fish_farms": farms,
                "wonder": kinds.count("WONDER"),
                "creche": kinds.count("CRECHE"),
                "storage_pit": kinds.count("STORAGE_PIT"),
                "house_kinds": len({k for k in kinds if len(k) == 1}),
            }
        )
    return out


def vanilla_temples(script, story):
    """The player temples of a land script, as temple_measures takes them. On a land of the story (story is True), only
    the temple of player one counts: the other temples are the temples of the computer gods."""
    from lndread import parse_pos, read_script

    towns, temples = [], []
    for cmd, args in read_script(script):
        if cmd == "CREATE_TOWN":
            towns.append((parse_pos(args[1]), args[2].strip('"')))
        elif cmd in ("CREATE_CITADEL", "CREATE_PLANNED_CITADEL"):
            # A planned temple has the number of its town first
            first = 1 if cmd == "CREATE_PLANNED_CITADEL" else 0
            temples.append((parse_pos(args[first]), args[first + 2].strip('"')))
    out = []
    for (x, z), player in temples:
        if story and player != "PLAYER_ONE":
            continue
        own = [p for p, owner in towns if owner == player]
        town = min(own, key=lambda p: math.hypot(p[0] - x, p[1] - z)) if own else (None, None)
        out.append((x, z, town[0], town[1]))
    return out


def vanilla_temple_models():
    """The land models of the skirmish lands that give only the temple numbers. Needs the game data."""
    import analyze

    for name, lnd, script in TEMPLE_ONLY_LANDS:
        land = analyze.Land(f"{analyze.BLACK}/{lnd}")
        yield {
            "name": name,
            "heights": land.H,
            "land": land.land,
            "temples": vanilla_temples(f"{analyze.BLACK}/{script}", story=False),
        }


def temple_ranges(measures):
    """The least and the most value of each temple number over the lands of the story, and over the skirmish lands"""
    out = {}
    for group, names in (("story", STORY_LANDS), ("skirmish", SKIRMISH_LANDS)):
        chosen = [m for m in measures if m["name"] in names]
        out[group] = {}
        for key in TEMPLE_NUMBERS:
            values = [m[key] for m in chosen if key in m]
            if values:
                out[group][key] = [min(values), max(values)]
    return out


def vanilla_models():
    """The land models of the lands of the story and the skirmish. Needs the game data."""
    sys.path.insert(0, HERE)
    import analyze

    for name, lnd, script, fot in analyze.LANDS:
        land, objs, towns, streams, forests, (_links, paths) = analyze.measure(name, lnd, script, fot)
        trees = [(o["pos"][0], o["pos"][1], o["kind"], o["forest"] not in (-1, 0)) for o in objs if o["cls"] == "tree"]
        rock_objs = [
            o for o in objs if o["cls"] == "static" and ("rock" in o["kind"].lower() or o["kind"].startswith("Boulder"))
        ]
        rocks = [o["pos"] for o in rock_objs]
        rock_poses = [(o["tilt"], o["voff"]) for o in rock_objs]
        pillars = [o["pos"] for o in objs if o["cls"] == "feature" and "pilar" in o["kind"].lower()]
        lone_pillars = [
            o["pos"]
            for o in objs
            if o["cls"] == "feature" and "pilar" in o["kind"].lower() and "spikey" not in o["kind"].lower()
        ]
        mushrooms = [o["pos"] for o in objs if o["cls"] == "mobile" and o["kind"] == "MagicMushroom"]
        small_mushrooms = [
            (o["pos"][0], o["pos"][1], o["kind"])
            for o in objs
            if o["cls"] == "mobile" and o["kind"] in SMALL_MUSHROOMS.values()
        ]
        mists = sum(1 for o in objs if o["cls"] == "mist")
        dark = [o["pos"] for o in objs if o["cls"] == "mist" and is_dark(o.get("colour", 0xFFFFFFFF))]
        cursed = [
            o["pos"]
            for o in objs
            if (o["cls"] == "tree" and o["kind"] == BURNT) or (o["cls"] == "feature" and o["kind"] == "Crater")
        ] + dark
        big_forests = [o["pos"] for o in objs if o["cls"] == "bigforest"]
        # A dead tree of a land script has the kind DeadTree and the game's number of its kind of tree
        dead_trees = [
            (o["pos"][0], o["pos"][1], TREES[int(o["kind"][len("DeadTree") :])]) for o in objs if o["cls"] == "deadtree"
        ]
        shrine_names = {
            "Aztec Statue Feature": "aztec_statues",
            "Aztec Suntemple Feature": "sun_temples",
            "Tibetan Large Pillar Feature": "summit_pillars",
        }
        shrines = {
            name: [o["pos"] for o in objs if o["cls"] == "feature" and shrine_names.get(o["kind"]) == name]
            for name in shrine_names.values()
        }
        sand = land.land & np.isin(land.mtype, GROUND_SAND)
        wet = land.land & np.isin(land.mtype, GROUND_WET)
        mist_list = [(o["pos"][0], o["pos"][1], o.get("colour", 0)) for o in objs if o["cls"] == "mist"]
        town_list = vanilla_towns(f"{analyze.BLACK}/{script}", objs, towns)
        path_list = [[(c[0], c[1]) for _, c, _f in nodes] for _, nodes, _walk, _slot in paths]
        lantern_list = [o["pos"] for o in objs if o["cls"] == "misc" and o["kind"] == "STREET_LANTERN"]
        buildings = [o["pos"] for o in objs if o["cls"] in ("citadel", "abode", "planned")]
        temples = vanilla_temples(f"{analyze.BLACK}/{script}", story=name in STORY_LANDS)
        yield {
            "temples": temples,
            "town_list": town_list,
            "name": name,
            "buildings": buildings,
            "heights": land.H,
            "land": land.land,
            "sand": sand,
            "trees": trees,
            "rocks": rocks,
            "rock_poses": rock_poses,
            "pillars": pillars,
            "lone_pillars": lone_pillars,
            "mushrooms": mushrooms,
            "small_mushrooms": small_mushrooms,
            "shrines": shrines,
            "big_forests": big_forests,
            "dead_trees": dead_trees,
            "forests": len(forests),
            "footpaths": len(paths),
            "mists": mists,
            "towns": len(towns),
            "cursed_things": cursed,
            "dark_mists": len(dark),
            "wet": wet,
            "mist_list": mist_list,
            "path_list": path_list,
            "lantern_list": lantern_list,
            "streams": [s for s in streams.values()],
        }


def ranges_of(measures):
    """The lowest and highest value of each number over a list of measure dictionaries."""
    out = {}
    keys = {
        k
        for m in measures
        for k, v in m.items()
        if isinstance(v, (int, float)) and k not in NOT_TARGETS and k not in TEMPLE_NUMBERS and k != "temple_count"
    }
    for key in keys:
        values = [m[key] for m in measures if isinstance(m.get(key), (int, float)) and m[key] == m[key]]
        if values:
            out[key] = [min(values), max(values)]
    return out


def pooled_wet_ratio(measures):
    """The tree density of the wet ground divided by the tree density of the land, for the lands taken together. The
    lands with no wet ground do not count. Gives None when no land has wet ground."""
    wet_trees = sum(m.get("wet_tree_count", 0) for m in measures)
    wet_corners = sum(m.get("wet_corner_count", 0) for m in measures)
    land_trees = sum(m.get("land_tree_count", 0) for m in measures if m.get("wet_corner_count"))
    land_corners = sum(m.get("land_corner_count", 0) for m in measures if m.get("wet_corner_count"))
    if not (wet_corners and land_trees):
        return None
    return (wet_trees / wet_corners) / (land_trees / land_corners)


def tree_kind_ranges(measures):
    """The lowest and highest count of each kind of tree per square kilometre over the lands."""
    kinds = {k for m in measures for k in m["tree_kind_counts"]}
    out = {}
    for k in kinds:
        values = [m["tree_kind_counts"].get(k, 0) / m["land_km2"] for m in measures]
        out[k] = [min(values), max(values)]
    return out


def status_of(value, bounds, slack=0.1):
    """ok inside the range, near within slack of the width of the range (at least 2% of the top), else OUT."""
    if value != value:
        return "n/a"
    low, high = bounds
    margin = max((high - low) * slack, abs(high) * 0.02)
    if low <= value <= high:
        return "ok"
    if low - margin <= value <= high + margin:
        return "near"
    return "OUT"


def compare_lines(measures, targets, curve=None, generated=False):
    """The table that puts each number next to the vanilla range. Gives the lines and the numbers that are out. On a
    land with a height curve, the height targets are the vanilla heights put through the curve. On a generated land, the
    area totals, the paths and the cliff numbers of CLIFF_FREE have the status "free" and are never out. So are the cliff
    rise of a land over STORY_LAND_KM2_MAX and the cliff bands for each km2 of a land with joined cliff walls."""
    lines = [f"| number | {measures['name']} | vanilla min | vanilla max | status |", "|---|---|---|---|---|"]
    bad = []
    for key in sorted(targets["ranges"]):
        value = measures.get(key)
        if value is None:
            continue
        low, high = targets["ranges"][key]
        if key in HEIGHT_TARGETS:
            low, high = curve_metres(curve, low), curve_metres(curve, high)
        free = key in AREA_TOTALS or key in PATH_FREE or key in CLIFF_FREE
        if key == CLIFF_RISE_FREE:
            free = measures.get("land_km2", 0.0) > STORY_LAND_KM2_MAX
        elif key == CLIFF_BANDS_KEY:
            joined_high = targets["ranges"].get(CLIFF_JOINED_KEY, [0.0, float("inf")])[1]
            free = measures.get(CLIFF_JOINED_KEY, 0.0) > joined_high
        status = "free" if generated and free else status_of(value, (low, high))
        if status == "OUT":
            bad.append(key)
        lines.append(f"| {key} | {value:.1f} | {low:.1f} | {high:.1f} | {status} |")
    kinds = measures["tree_kind_counts"]
    area = measures["land_km2"]
    lines += ["", "| tree kind | per km2 | vanilla min | vanilla max | status |", "|---|---|---|---|---|"]
    for k in sorted(set(kinds) | set(targets["tree_kinds"])):
        value = kinds.get(k, 0) / area
        low, high = targets["tree_kinds"].get(k, [0.0, 0.0])
        status = status_of(value, (low, high))
        if status == "OUT":
            bad.append("tree:" + k)
        lines.append(f"| {k} | {value:.1f} | {low:.1f} | {high:.1f} | {status} |")
    # The temples: a land for one player against the lands of the story, a land for more players against the skirmish
    # lands
    group = "story" if measures.get("temple_count", 1) == 1 else "skirmish"
    temple_targets = targets.get("temples", {}).get(group, {})
    if any(key in measures for key in temple_targets):
        lines += [
            "",
            f"| temple number | value | vanilla {group} min | vanilla {group} max | status |",
            "|---|---|---|---|---|",
        ]
        for key in TEMPLE_NUMBERS:
            if key not in measures or key not in temple_targets:
                continue
            status = status_of(measures[key], temple_targets[key])
            if status == "OUT":
                bad.append(key)
            low, high = temple_targets[key]
            lines.append(f"| {key} | {measures[key]:.1f} | {low:.1f} | {high:.1f} | {status} |")
    return lines, bad


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", choices=["vanilla", "generated", "compare"])
    parser.add_argument("files", nargs="*")
    parser.add_argument("--out", default=TARGETS)
    args = parser.parse_args(argv)
    if args.mode == "vanilla":
        measures = []
        for model in vanilla_models():
            m = measure_land(model)
            m["name"] = model["name"]
            measures.append(m)
            print(f"measured {model['name']}", file=sys.stderr)
        targets = {
            "lands": [m["name"] for m in measures],
            "ranges": ranges_of(measures),
            "tree_kinds": tree_kind_ranges(measures),
        }
        temple_lands = list(measures)
        for model in vanilla_temple_models():
            m = temple_measures(model["temples"], model["heights"], model["land"])
            m["name"] = model["name"]
            temple_lands.append(m)
            print(f"measured the temples of {model['name']}", file=sys.stderr)
        targets["temples"] = temple_ranges(temple_lands)
        ratios = [pooled_wet_ratio([m]) for m in measures]
        ratios = [r for r in ratios if r is not None]
        if ratios:
            targets["pooled"] = {"wet_tree_density_ratio": [min(ratios), max(ratios)]}
        with open(args.out, "w", encoding="utf-8") as handle:
            json.dump(targets, handle, indent=1, sort_keys=True)
            handle.write("\n")
        return 0
    if not args.files:
        parser.error("name at least one dump")
    with open(TARGETS, encoding="utf-8") as handle:
        targets = json.load(handle)
    done = []
    for path in args.files:
        land = load_dump(path)
        m = measure_land(land)
        m["name"] = os.path.basename(path)
        done.append(m)
        if args.mode == "generated":
            print(json.dumps({k: v for k, v in m.items()}, indent=1, sort_keys=True))
            continue
        lines, bad = compare_lines(m, targets, land.get("curve"), generated=True)
        print(f"\n## {m['name']}\n")
        print("\n".join(lines))
        print(f"\nOut of the vanilla range: {len(bad)}" + (": " + ", ".join(bad) if bad else ""))
    if args.mode == "compare":
        ratio = pooled_wet_ratio(done)
        bounds = targets.get("pooled", {}).get("wet_tree_density_ratio")
        if ratio is not None and bounds:
            print(
                f"\nPooled over the {len(done)} dumps: wet_tree_density_ratio {ratio:.2f}, vanilla {bounds[0]:.2f} to "
                f"{bounds[1]:.2f}, {status_of(ratio, bounds)}"
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())
