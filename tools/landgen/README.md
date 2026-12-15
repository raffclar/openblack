# Land measuring tool

Read only tools that measure lands with the same numbers: the lands of the story, and the lands of the generator in
`components/landgen`. They read the game data and never write a landscape file.

Python 3 with numpy and scipy is needed.

The lands and the target values are of the base game. The Creature Isle land is not in them.

## Files

- `lndread.py`: reads a `.lnd`, a land script and a `.fot` file.
- `analyze.py`: the full report of the vanilla lands (`measurements.md`, `objects.json`, `summary.json`). Run it in an
  empty folder: `uv run --project /path/to/openblack python -I /path/to/openblack/tools/landgen/analyze.py`. `coast.py`, `terraces.py`, `density.py` and
  `formations.py` print more tables from its output.
- `measure.py`: the numbers of one land, as a table next to the vanilla range.
- `streams.py`: the fall of the streams along their length (the slope of each quarter) and the ground at their
  sources, for the lands of the story (`streams.py vanilla`) and for dumps (`streams.py generated <dump.json> ...`).
- `vanilla_targets.json`: the lowest and highest value of each number over the eight vanilla lands.
- `test_measure.py`: tests of the pure measures (ctest name `test_landgen_measure`).

The game data folder is `C:/projects/black`. Set `OPENBLACK_GAME_DATA` to use another folder.

## Measure a generated land

1. Write the dump of the seeds. The test program writes one JSON file for each seed and does nothing without the
   folder:

   ```
   OPENBLACK_LANDGEN_DUMP_DIR=<folder> OPENBLACK_LANDGEN_SEEDS=1,7,42 \
     openblack_tests --openblack-test-source=landgen/test_landgen_dump.cpp
   ```

   Add `OPENBLACK_LANDGEN_ROADS=0` for the same land with no bed under the paths (the land before the cut and the
   fill), and `OPENBLACK_LANDGEN_PLAYERS=<count>` for a land for more than one player.
   Add `OPENBLACK_LANDGEN_ROAD_VALUES="halfWidth=2;cutSlope=0.6"` to try other values of the bed under the paths
   (`roads::Settings`: halfWidth, cutSlope, fillSlope, taper, steepestFace, farthestChange, fixedTaper, ringTaper,
   narrowSide, narrowEdge, deepest, deepestBank, deepestCorner, thinWall, deepestWallCut, ringGrade, fixedGrade; and of
   the way finder of the paths, `paths::Settings`: pathSideWeight, pathSteepestSide). The same variable also takes values
   of the shape of the land: the massifs (massifProfile, massifGullyDepth, massifBandLow, massifBandHigh,
   massifFaceWidth, massifFaceRise, massifSeaClearance, massifRadiusLow, massifRadiusHigh, massifSummitLow,
   massifSummitHigh, massifSideRadius, massifSideSummit, massifSideDistanceLow, massifSideDistanceHigh, massifBandNoise,
   massifOutline, massifSpurWaves, and the whole numbers massifCountLow, massifCountHigh, massifSidePeaksLow,
   massifSidePeaksHigh and massifTries), the top height in metres (topHeight), the limit of the faces
   (faceSteepestLow, faceSteepestHigh), the knee of the height curve (heightKnee), the outline (outlineNoise, coastLow,
   coastHigh, deepestCove, coveReach, coveFrequency, strayLand), the shore (cliffStart, cliffFull, bankLow, bankHigh), the roll of the ground (rollCalmAmount,
   rollRoughAmount, rollSeaStart, rollSeaFull, rollHighStart, rollHighEnd, rollStepRise, rollStepFace,
   rollStepFaceRise) and the terraces (terraceFirstLow, terraceFirstHigh, terraceSpacingLow, terraceSpacingHigh,
   terraceLowKnee, terraceKeepLow).
   Add `OPENBLACK_LANDGEN_FORMATIONS=0` for the same land with no fairy rings and no lone pillars (the land before
   them). Add `OPENBLACK_LANDGEN_TREES=<hundredths>` for a land with more stands of trees, as `--landgen "7;trees=2600"`
   gives in the game (the tree benchmarks).

2. Compare: `uv run python -I tools/landgen/measure.py compare <folder>/seed1.json <folder>/seed7.json`.
   `generated` prints the numbers only.

The status of a number is `ok` inside the vanilla range, `near` within a tenth of the range width outside it, and `OUT`
beyond that.

## Make the targets again

`uv run python -I tools/landgen/measure.py vanilla` measures the eight vanilla lands again and writes `vanilla_targets.json`.

## What the numbers are

The distance from the sea starts at the water of altitude 1 or lower, so that a lake above the sea on a generated land does not count as the sea for the coast numbers. Heights are in metres (the altitude times 0.67), slopes in degrees from the corner gradient with cells of 10 m, and
distances in metres. A generated land can be higher than the lands of the story (the user allowed it on 2026-11-17,
deviation 233): its dump has the height of each corner in units of 0.67 m ("units") and the metres of each altitude
("metres"). For such a land, the height targets and the thresholds of `above_100m_pct` and `peaks_60m` are the vanilla
altitudes put through the curve. The slope, cliff, flat and summit-count numbers keep the vanilla ranges. The rise of
a cliff band (`cliff_rise_median_m`, `cliff_rise_p90_m`) is a height: the bands come from the drawn heights, and the
rise comes from the heights put back into the metres of the story through the curve (the user's decision CLIFF-METRES,
2026-12-10). `cliff_largest_band_pct`, `cliff_mountain_pct` and `cliff_largest_band_above_50m_pct` show as `free` for a
generated land: the user accepted the longer cliff walls of the taller mountains on 2026-12-10 (CLIFF-METRES and
CLIFF-50M, deviation 233). The area and
the totals that grow with the area (`land_km2`, `coast_km`, `trees`, `rocks`, `rock_clumps`, `big_forests`, `mushroom_clumps`, `toadstools`) show as
`free` for a generated land: the user allowed lands over 4 km2 on 2026-11-17. A group of trees links trees that are 15 m or less apart. A clump of rocks links rocks that are
20 m or less apart. The rock numbers also give the clumps on each square kilometre, the median distance to the
nearest rock and to the nearest tree, the lean of the rocks (the larger of the two horizontal angles, in degrees) and
their height above the land (median and 90th percentile). `pillars` counts the pillar features. A dump feature has
11 values: kind, type, x, z, angle, size, largest size, forest, the two lean angles and the height above the land
(older dumps have the first 8). The big forest numbers count the big forests, the median distance to the nearest big forest and
the median distance from a big forest to the nearest tree. A dump mist has 6 values: x, z, the height above the land, the
colour (0xAARRGGBB), the size and the edge shrink.

The flat low land: `flat_under_5m_pct` is the share of the land with a slope under 5 degrees and a height of 5 m or
less. On the lands of the story, 90% or more of this land is 50 m or nearer to the sea, so the share changes with the
length of the coast for each km2. `flat_under_5m_per_coast_m` divides the area of this land by the length of the coast
(vanilla 32.5 to 40.2 m). It does not change with the size of the land.

The cliffs behind the shore: `cliff_behind_shore_pct` is the cliff share of the land below 50 m that is 60 to 200 m
from the sea (vanilla 17.6 to 34.7%). On the lands of the story the ground continues to rise in steps behind the bank
of the shore. Unlike `cliff_below_50m_pct`, it does not change with the length of the coast.

The ground behind the sea cliffs: a sea cliff corner has a slope of 40 degrees or more and is 60 m or nearer to the sea.
Its top is the highest land within 2 corners. The numbers look at the land below 50 m that is 2 to 6 corners behind
its nearest sea cliff corner (farther from the sea). `sea_cliff_back_level_pct` is the share that stays within 2 m of
the top (vanilla 10.6 to 49.5%; 10.6 to 17.5% on all lands but ThreeGods), `sea_cliff_back_drop_m` is the median fall
from the top (vanilla 0.7 to 18.1 m; 7.4 to 18.1 m but ThreeGods) and `sea_cliff_back_flat_pct` is the share with a
slope under 5 degrees (vanilla 10.4 to 35.2%). On the lands of the story the top of a sea cliff is a ridge: the ground
behind it falls again. Only ThreeGods has a wide level top. `sea_cliff_back_water_pct` is the share of the ground 1 to 8
corners behind a sea cliff that is water which does not touch the edge of the map (vanilla 0 to 0.51%). For this
number a sea cliff is 60 m or nearer to the open sea, not to a pond. The low ground behind a sea cliff of the story holds
almost no water.

The flat tops: `flat_tops` counts the groups of flat discs on the highest ground. A flat disc has a radius of 30 m, and
each corner in it has a slope of 0.2843 or less (the steepest ground under the summit shrine of the third land). The
middle of the disc is at or above the height of 97% of the land. The middles that touch make one group.
`flat_tops_unbuilt` leaves out each group with a temple or a building 60 m or nearer: the designers levelled the ground
of those temples and towns. A dump gives the temples in `starts` and the buildings in `town_buildings`. For a land with a
height curve, `flat_tops_shape` counts the flat tops on the altitudes before the curve. It is not a target: the curve
makes each slope above its knee steeper.

The temple numbers: `temple_top_least` and `temple_top_most` count the corners of the top of each player temple: the
dry ground that joins the temple corner along the axes and is 2 m or less above or below it. `temple_edge_least_m` and
`temple_edge_most_m` give the median height of the ground 3 corners out of the top, less the height of the temple. Each
vanilla top ends at a step: the edge is lower round a raised top, and higher round a top cut into a hill.

The path numbers: `footpaths` counts the footpaths of a land of the story, and the paths between the towns and the
temple of a generated land. `path_length_median_m`, `path_length_max_m`, `path_winding_median` and `path_winding_p90`
give their length and their winding (the length over the straight distance between the ends). They are `free` for a
generated land: its paths join the towns, and are longer and wind more than the footpaths of the story (deviation 233,
"LGX-4 yes"). `lanterns` counts the street and country lanterns, and `lantern_spacing_median_m` is the median distance
from a lantern to the nearest lantern. A dump path is 1 when it has lanterns (else 0), then x and z in metres of each
point. A dump `town_buildings` has, for each town in the order of `town_list`, the kind, 1 for a planned building, x and z in metres and the turn in thousandths of a radian of each building; the last value of a `town_list` entry is 1 for a ring village. A dump `town_clear` has, for each town in the order of `town_list`, x, z and the radius in metres of the circle
round each building (15 m) and each field (12 m), where no path is drawn. A dump lantern is 0 for a street lantern or 1 for a country lantern, then x and z in metres.

The ground numbers of the trees, the rocks and the cursed places (`tree_height_median_m`,
`_p90_m`, `_max_m` and `_slope_p90_deg`, the same for `rock_` and `cursed_`) are the height in metres and the slope
of the corner nearest each thing, as the game draws the land. The burnt trees count as cursed things, not as trees.
A clump of mushrooms links the magic mushrooms, Champi mushrooms and toadstools that are 25 m or less apart, and is
not a fairy ring: `mushroom_clumps(_per_km2)`, `mushroom_clump_size_max` and `toadstools(_per_km2)`.

The formation numbers: `magic_mushrooms` counts the magic mushrooms (loose object 18; a dump feature of kind 4 is a
loose object) and `fairy_rings` the groups of six or more magic mushrooms 10 m or less apart that make a ring round their
middle (`fairy_rings_per_km2` for each km2). `lone_pillars` counts the fat pillars, the pillars and the second and third
pillars (not the spiky sea stacks), `lone_pillars_per_km2` and `lone_pillar_groups_per_km2` (pillars 50 m or less apart
are one group) give them for each km2, and `lone_pillar_group_gap_median_m` is the median distance from a group to the
nearest other group. Only three of the eight lands of the story have lone pillars and two have a fairy ring, so the
lowest value of each of these numbers is 0. The four pillars on the summit of the third land count as one group.

The cliff numbers come from `cliffs.py`. A cliff corner has a slope of 40 degrees or more, and a cliff band is a group of
20 or more cliff corners that touch. `cliff_face_median_deg`, `cliff_face_p90_deg` and `cliff_over_60_pct` give the
slope of the faces. `cliff_gorge_pct` is the share of the cliff corners that face another cliff across a valley of 80 m
or less. `cliff_bands_per_km2`, `cliff_length_median_m`, `cliff_length_p90_m` and `cliff_width_median_m` give the size of
the bands (the length along the main axis of a band), and `cliff_rise_p90_m` the rise of the high bands. Each band is on
the coast (30% of it or more within 60 m of the sea), on a mountain side (its top at 100 m of the story or higher) or on
a low terrace: `cliff_coast_pct`, `cliff_mountain_pct` and `cliff_terrace_pct` give the share of the cliff corners.
`cliff_terrace_above_50m_pct` is the part of `cliff_terrace_pct` at 50 m or higher (story lands 0.1-6.0% of the
cliff corners): on the lands of the story a cliff at this height is almost always part of a mountain wall.
`cliff_largest_band_pct` is the share of the cliff corners in the largest band. On the lands of the story it is 11-36%:
no band joins all the cliffs.

`cliff_above_50m_pct` and `cliff_below_50m_pct` give the cliff share of the land at 50 m or higher and of the lower land.
`cliff_near_sea_ratio` is the cliff share of the land within 60 m of the sea, divided by the cliff share of all the land.
`cliff_near_sea_pct` changes with the length of the coast for each square kilometre (`coast_km_per_km2`); this ratio does
not.

The plateau numbers: a plateau is a group of 1 ha or more of land at 50 m or higher, with the corners that touch at a
side or a corner. `plateaus_per_km2` counts them for each square kilometre of land, `plateau_largest_pct` is the share
of the land at 50 m or higher in the largest group, and `plateau_area_median_ha` is the median area of the plateaus. On
the lands of the story the high ground is separate plateaus (0.51 to 4.65 for each km2), each with its own ring of
cliffs. The plateaus join at 11 to 49 m (median 36 m), and their summits rise above the 50 m line about in proportion to
the radius of the plateau (rise over radius 0.33 to 0.81, median 0.48). `land_50_75m_pct` is the share of the land
between the 50 m and 75 m lines (4.1% to 19.6% on the eight lands), and `above_75m_of_50m_pct` is the part of the land
at 50 m or higher that is at 75 m or higher (45.9% to 70.4%): the plateaus rise steeply from the 50 m line.

`cursed_patches` counts the cursed places: the groups of burnt trees, craters and dark mists that are 150 m or less
apart. A dark mist has no colour channel above 0x50 (the near black mist of Land 1, the dark mist of Land 4 and the grey
smoke of the Land 5 craters). `dark_mists` counts the dark mists.

The swamp numbers: `wet_pct` is the share of the land whose main ground is wet (river mud, wet earth, wet gravel, wet
solid rock, wet grass or rushes on a land file; mud and wet grass on a generated land). `wet_trees_per_km2` counts the
trees on that wet ground for each square kilometre of it. It has no vanilla range, because one land cannot fit it.
`wet_tree_density_ratio` is the tree density of the wet ground divided by the tree density of the land (vanilla 0.54
on Land 1 and on Four Gods). The score uses the ratio of the lands taken together (`pooled` in `vanilla_targets.json`), because the wet ground of one land is a few corners. `green_mists_per_km2` and `green_mist_sheets_per_km2` count
the puffs of the dark green mist of Land 4 (colour 50632F) and their sheets (puffs 70 m or less apart) for each square
kilometre of land. The cover of whole-swamp mist on generated lands (deviation 279) puts `green_mists_per_km2` far
above the vanilla range on purpose.

The town numbers: `towns` counts the towns with the player's towns, `neutral_towns` the towns of no player and
`town_tribes` the tribes. `town_nn_median_m` and `town_nn_min_m` are the median and the least distance from a town to
the nearest other town. `town_height_median_m` and `town_sea_median_m` are the medians of the height of the town
centres and of their distance from the sea. `town_houses_median`, `town_villagers_median` and `town_fields_median` are
the medians over the towns of five buildings or more (the lands of the story also have hamlets of one to three
buildings). A dump town has 8 values: x, z, the tribe, 1 for a neutral town, the buildings, the houses, the fields and
the people. `towns_per_km2` is free for a generated land: its towns keep the vanilla count and the vanilla distances,
so a land larger than the lands of the story has fewer towns for each km2.

The lake shore numbers (generated lands only, from the `fresh` and `lake_level` lists of a newer dump): the lake water
is the still fresh water at the sea level and the water of the high lakes at their own levels. `lake_edge_sand_pct`
is the share of the dry cells next to the lake water whose main ground is sand (also wet sand), and
`sea_edge_sand_pct` the same next to the sea. `lake_sand_width_median_m` and `lake_sand_width_p90_m` are the median
and the 90th percentile of the distance from the water of the sand within 200 m that the lakes are nearer to than the
sea (`sea_...` for the sea). `lake_strip_height_m` is the median height over the level of the nearest lake of the
ground 10 to 40 m from the lake water, as `shore_strip_height_m` measures the sea shore. The lands of the story have
no targets for these numbers: compare the lake numbers with the sea numbers of the same land.

On a generated land with lakes, `sand_sea_median_m` and `sand_sea_p90_m` measure only the sand that the sea is nearer
to than the lake water, with the distance from the sea. The other sand is lake sand: `sand_lake_pct` is its share of
the land, and `sand_lake_median_m` and `sand_lake_p90_m` give its distance from the lake water. The lands of the story
have no lakes in the dump, so their sea numbers do not change.

## Compare the land of two platforms

The program `landgen_hash` (source `components/landgen/tools/LandHashTool.cpp`) prints the hashes of the parts of
generated lands: the heights, the cells, the water, the features, the cursed places, the towns and the paths. Its
first values make seeds 1 to 20 for 2 to 4 players on the full map, as the game makes them for the first choices of
the editor. `components/landgen/tools/LandHashes.txt` holds these lines. The MSVC desktop build, the GCC 13 server
build and the Emscripten web build each print the same lines:

```
landgen_hash | diff - components/landgen/tools/LandHashes.txt
```

A different line shows the land and the part to examine. The test `LandgenHash.TheSmallLandsAreTheSameOnEveryPlatform`
pins some small lands, which the tool makes with `landgen_hash 1 20 1 4 small`.

The word `times` after the numbers writes the time of each land and the sum of the time of each stage to the error
stream, for example `landgen_hash 1 8 2 4 times`. A change that makes the generator faster must keep every line the
same: compare the lines of the tool before and after the change, for the full map and for the small lands.
