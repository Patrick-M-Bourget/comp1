"""Render one locally installed or built compressor per invocation."""

import argparse
import csv
import re
from pathlib import Path

import numpy as np
from pedalboard import load_plugin


def number(text):
    return float(re.match(r"[+-]?[0-9.]+", text).group())


def set_number(p, key, target):
    # Find the centre of the displayed value's interval on either scale.
    v = p.parameters[key]
    edges = []
    for upper in (False, True):
        lo, hi = 0.0, 1.0
        for _ in range(22):
            mid = (lo + hi) / 2
            value = number(v.get_text_for_raw_value(mid))
            if value < target or (upper and value == target):
                lo = mid
            else:
                hi = mid
        edges.append(hi)
    v.raw_value = sum(edges) / 2 if key != "ratio" or target != 1 else 0
    if number(v.string_value) != target:
        raise ValueError((key, target, v.string_value))


def configure(p, ref, factor, driven=False, ratio=4, release=100, auto=False):
    p.auto_gain = False
    p.auto_release = False
    if ref:
        p.style = "Clean"
        p.side_chain_eq_band_1_used = "Unused"
        p.character = "Tube" if driven else "Off"
        p.parameters["character_drive"].raw_value = 1 if driven else 0.5
        p.oversampling = f"{factor}x" if factor > 1 else "Off"
    else:
        p.character = "Clean"
        p.processing_mode = "High Quality" if factor else "Zero Latency"
        p.oversampling = f"{factor or 8}x"
        p.colour_enabled = driven
        p.parameters["colour"].raw_value = float(driven)
    for key, value in {
        "threshold": -18,
        "ratio": ratio,
        "knee": 6,
        "attack": 10,
        "release": release,
    }.items():
        set_number(
            p,
            key
            if ref or key == "ratio"
            else key + ("_db" if key in ("threshold", "knee") else "_ms"),
            value,
        )
    p.auto_release = auto
    expected = {"oversampling": "Off" if ref and factor == 1 else f"{factor or 8}x"}
    if ref:
        expected.update(
            style="Clean",
            character="Tube" if driven else "Off",
            side_chain_eq_band_1_used="Unused",
            character_drive="+24.00 dB" if driven else "0.00 dB",
        )
    else:
        expected.update(
            character="Clean",
            processing_mode="High Quality" if factor else "Zero Latency",
            colour_enabled="On" if driven else "Off",
            colour="100.0" if driven else "0.0",
        )
    for key, label in expected.items():
        if p.parameters[key].string_value != label:
            raise ValueError((key, label, p.parameters[key].string_value))
    if (
        number(p.parameters["mix"].string_value) != 100
        or p.auto_threshold
        or p.auto_gain
        or p.auto_release != auto
        or number(p.parameters["hold" if ref else "hold_ms"].string_value)
        or number(p.parameters["lookahead" if ref else "lookahead_ms"].string_value)
    ):
        raise ValueError("Unexpected gain or timing controls")


def render(p, rate, x):
    stereo = np.tile(x.astype(np.float32), (2, 1))
    y = p.process(stereo, rate, buffer_size=512)
    if y.shape != stereo.shape or not np.isfinite(y).all():
        raise ValueError("Invalid render")
    return y[0].astype(float)


def tone(rate, hz, ms, level):
    return 10 ** (level / 20) * np.sin(
        2 * np.pi * hz * np.arange(rate * ms // 1000) / rate
    )


def recovery(x, y, rate, edge, release):
    # Fit gain over each complete carrier period, centred at i + 0.5 ms.
    def rms(a):
        return np.sqrt(np.mean(a.reshape(-1, rate // 1000) ** 2, axis=1))

    gr = 20 * np.log10(rms(x) / rms(y))
    start = gr[edge - 1]
    tail = gr[edge:]

    def crossing(fraction):
        idx = np.flatnonzero(tail <= start * fraction)
        if not len(idx) or not idx[0]:
            raise ValueError("Unresolved recovery")
        i = idx[0]
        return i - 0.5 + (tail[i - 1] - start * fraction) / (tail[i - 1] - tail[i])

    return (
        start,
        (tail[release - 1] + tail[release]) / 2,
        crossing(1 / np.e),
        crossing(0.1),
    )


def spectrum(y, rate, hz):
    # One second gives integer Hz bins. Exclude DC and legal harmonics.
    bins = abs(np.fft.rfft(y[-rate:]))
    fundamental = bins[hz]
    bins[::hz] = 0
    if fundamental < 1:
        raise ValueError("Missing carrier")
    return 20 * np.log10(
        np.maximum([bins[rate - 3 * hz], np.linalg.norm(bins)], 1e-15) / fundamental
    )


def capture(path, ref, output):
    p = load_plugin(str(path.resolve()))
    output.mkdir(parents=True, exist_ok=True)

    def write(name, header, rows):
        with (output / (name + ".csv")).open("w", newline="") as f:
            writer = csv.writer(f, lineterminator="\n")
            writer.writerow(header.split())
            for row in rows:
                writer.writerow([round(a, 5) for a in row])

    steps, spectra = [], []
    for rate in (48000, 96000):
        for release in (25, 100, 400):
            for auto in (0, 1):
                for burst in (50, 1000):
                    configure(p, ref, 1 if ref else 0, release=release, auto=bool(auto))
                    x = np.concatenate(
                        [
                            tone(rate, 1000, n, db)
                            for n, db in [(200, -36), (burst, -6), (release * 14, -36)]
                        ]
                    )
                    y = render(p, rate, x)
                    steps.append(
                        (
                            rate,
                            release,
                            number(
                                p.parameters[
                                    "release" if ref else "release_ms"
                                ].string_value
                            ),
                            auto,
                            burst,
                            *recovery(x, y, rate, 200 + burst, release),
                        )
                    )
        for ratio in (1, 4):
            for driven in (0, 1):
                hz = 9700 * rate // 48000
                x = tone(rate, hz, 3000, -6)
                previous = None
                for factor in (1, 2, 4, 8) if ref else (0, 1, 2, 4, 8):
                    configure(p, ref, factor, bool(driven), ratio)
                    impulse = np.zeros(rate // 4)
                    impulse[rate // 8] = 0.01
                    offset = np.argmax(abs(render(p, rate, impulse))) - rate // 8
                    latency = p.reported_latency_samples
                    y = render(p, rate, x)[: 2 * rate]
                    if (
                        not ref
                        and (not driven or (rate == 96000 and factor == 8))
                        and factor > 1
                        and not np.array_equal(y, previous)
                    ):
                        raise ValueError(
                            ("Unexpected change", rate, ratio, driven, factor)
                        )
                    previous = y
                    if factor <= 1:
                        base = y
                    delta = max(abs(y[-rate:] - base[-rate:]))
                    spectra.append(
                        (
                            rate,
                            ratio,
                            driven,
                            factor,
                            latency,
                            offset,
                            *spectrum(y, rate, hz),
                            delta,
                        )
                    )
    write(
        "release",
        "hz release_ms display auto burst_ms initial_db remaining_db t63_ms t90_ms",
        steps,
    )
    write(
        "spectrum",
        "hz ratio driven factor latency offset fold_dbc residual_dbc delta_peak",
        spectra,
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--pro-c", action="store_true")
    args = parser.parse_args()
    capture(args.plugin, args.pro_c, args.output)
