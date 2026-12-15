#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""The fall of the streams along their length and the ground at their sources, for the lands of the story and for the
dumps of generated lands. Read only.

    python -I tools/landgen/streams.py vanilla
    python -I tools/landgen/streams.py generated <dump.json> ...

Each stream goes from its higher end (the source) to its lower end (the mouth). The numbers of a land are medians over
its streams:
- slope_pct: the drop from the source to the mouth over the length, in percent (the stream_slope_median_pct of
  measure.py);
- q1..q4_pct: the slope of each quarter of the length, from the source down;
- source_m: the height of the source; mouth_m: the height of the mouth;
- source_ground_deg: the slope of the ground at the source;
- source_sea_m: the distance from the source to the sea;
- source_rank: the part of the land that is lower than the source (0 to 1);
- source_below_top_m: the height of the highest ground 100 m or less from the source, less the source;
- fall_per_100m_pct: the slope of the steepest way down from the source over the first 100 m of ground;
- ground_pct: the median slope of the ground along the stream, from the corner gradient, in percent.
"""

import os
import sys

import numpy as np
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import measure  # noqa: E402

CELL = measure.CELL
TOP_RADIUS = 100.0
KEYS = (
    "streams",
    "slope_pct",
    "q1_pct",
    "q2_pct",
    "q3_pct",
    "q4_pct",
    "source_m",
    "mouth_m",
    "drop_m",
    "length_m",
    "source_ground_deg",
    "source_sea_m",
    "source_rank",
    "source_below_top_m",
    "ground_pct",
)


def dense_points(stream, step=2.0):
    """The points of a stream 2 m apart, each with its distance along the stream from the first point"""
    out = [(stream[0][0], stream[0][1], 0.0)]
    along = 0.0
    for (x0, z0), (x1, z1) in zip(stream, stream[1:]):
        length = float(np.hypot(x1 - x0, z1 - z0))
        n = max(1, int(length / step))
        for t in range(1, n + 1):
            out.append((x0 + (x1 - x0) * t / n, z0 + (z1 - z0) * t / n, along + length * t / n))
        along += length
    return out


def stream_profile(stream, heights, land_mask, sea, ground_pct, sorted_heights, peak):
    """The numbers of one stream, or None for a stream of no length"""
    side = heights.shape

    def corner(x, z):
        return (min(max(int(round(x / CELL)), 0), side[0] - 1), min(max(int(round(z / CELL)), 0), side[1] - 1))

    def height(x, z):
        return float(heights[corner(x, z)])

    if height(*stream[0]) < height(*stream[-1]):
        stream = list(reversed(stream))
    points = dense_points(stream)
    length = points[-1][2]
    if length <= 0.0:
        return None
    out = {}
    source, mouth = height(*stream[0]), height(*stream[-1])
    out["source_m"], out["mouth_m"], out["drop_m"], out["length_m"] = source, mouth, source - mouth, length
    out["slope_pct"] = (source - mouth) / length * 100.0
    for q in range(4):
        a, b = length * q / 4.0, length * (q + 1) / 4.0
        ha = np.interp(a, [p[2] for p in points], [height(p[0], p[1]) for p in points])
        hb = np.interp(b, [p[2] for p in points], [height(p[0], p[1]) for p in points])
        out[f"q{q + 1}_pct"] = (ha - hb) / (b - a) * 100.0
    c = corner(*stream[0])
    out["source_ground_deg"] = float(np.degrees(np.arctan(ground_pct[c] / 100.0)))
    out["source_sea_m"] = float(sea[c])
    out["source_rank"] = float(np.searchsorted(sorted_heights, source)) / max(len(sorted_heights), 1)
    out["source_below_top_m"] = float(peak[c]) - source
    out["ground_pct"] = float(np.median([ground_pct[corner(p[0], p[1])] for p in points]))
    return out


def land_profile(heights, land_mask, streams):
    """The medians of the numbers of the streams of one land"""
    streams = [s for s in streams if len(s) >= 2]
    if not streams:
        return {"streams": 0}
    sea = ndimage.distance_transform_edt(land_mask) * CELL
    gx, gz = np.gradient(heights, CELL)
    ground_pct = np.hypot(gx, gz) * 100.0
    sorted_heights = np.sort(heights[land_mask])
    radius = int(TOP_RADIUS / CELL)
    yy, xx = np.mgrid[-radius : radius + 1, -radius : radius + 1]
    peak = ndimage.maximum_filter(heights, footprint=(xx * xx + yy * yy) <= radius * radius)
    rows = [
        r
        for r in (stream_profile(s, heights, land_mask, sea, ground_pct, sorted_heights, peak) for s in streams)
        if r is not None
    ]
    out = {"streams": len(rows)}
    for key in KEYS[1:]:
        out[key] = float(np.median([r[key] for r in rows]))
    out["rows"] = rows
    return out


def print_table(results):
    print("land".ljust(14) + "".join(k[:10].rjust(11) for k in KEYS))
    for name, out in results:
        line = name.ljust(14)
        for key in KEYS:
            v = out.get(key, float("nan"))
            line += f"{v:11.0f}" if key == "streams" else f"{v:11.2f}"
        print(line)


def main(argv):
    if len(argv) < 2 or argv[1] not in ("vanilla", "generated"):
        print(__doc__)
        return 2
    results = []
    if argv[1] == "vanilla":
        for land in measure.vanilla_models():
            if land["streams"]:
                results.append((land["name"], land_profile(land["heights"], land["land"], land["streams"])))
    else:
        for path in argv[2:]:
            land = measure.load_dump(path)
            results.append((land["name"], land_profile(land["heights"], land["land"], land["streams"])))
    print_table(results)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
