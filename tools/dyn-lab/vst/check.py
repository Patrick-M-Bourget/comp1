"""Validate both CSV matrices with the Python standard library."""

import csv
import math
import sys
from itertools import product
from pathlib import Path


def require(condition, context):
    if not condition:
        raise ValueError(context)


def matrix(path, keys, axes):
    rows = {}
    with path.open() as f:
        for row in csv.DictReader(f):
            values = {k: float(v) for k, v in row.items()}
            key = tuple(values[k] for k in keys.split())
            require(key not in rows and all(map(math.isfinite, values.values())), row)
            rows[key] = values
    require(
        set(rows) == set(product(*axes)), f"Incomplete or unexpected cases in {path}"
    )
    return rows


def check(root):
    rates = (48000, 96000)
    flags = (0, 1)
    for name in ("comp1", "pro-c"):
        path = root / name
        steps = matrix(
            path / "release.csv",
            "hz release_ms auto burst_ms",
            (rates, (25, 100, 400), flags, (50, 1000)),
        )
        for (rate, ms, auto, burst), row in steps.items():
            require(row["initial_db"] > 3 and 0 < row["t63_ms"] < row["t90_ms"], row)
            if name == "comp1":
                t = row["t63_ms"]
                if auto:
                    require(ms < t <= 5 * ms, row)
                    if burst == 1000:
                        require(t > steps[rate, ms, 1, 50]["t63_ms"], row)
                else:
                    require(
                        abs(t - ms) < 1 and abs(row["t90_ms"] - ms * math.log(10)) < 1,
                        row,
                    )
        factors = (1, 2, 4, 8) if name == "pro-c" else (0, 1, 2, 4, 8)
        spectra = matrix(
            path / "spectrum.csv",
            "hz ratio driven factor",
            (rates, (1, 4), flags, factors),
        )
        for (rate, ratio, driven, factor), row in spectra.items():
            require(row["offset"] == 0, row)
            if name == "comp1":
                require(row["latency"] == (64 + rate // 200 if factor else 0), row)
                if not driven:
                    require(row["delta_peak"] == 0, row)
                elif factor >= 2:
                    baseline = spectra[rate, ratio, 1, 1]
                    require(
                        baseline["residual_dbc"] > -60
                        and row["residual_dbc"] < baseline["residual_dbc"] - 20,
                        row,
                    )
        print(name, len(steps), "release and", len(spectra), "spectrum cases passed")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
