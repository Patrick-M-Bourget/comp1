# Clean release and Oversampling • comp1 #390

The current comp1 VST3 follows its specified one-pole Release and oversamples the Colour residual alone (ADR 0014). Keep the detector, timing graph, automation and saved sounds in step. A fixed Pro-C conversion would miss the effect of burst length. The parameter help now explains what the controls do.

Measured on Apple silicon with comp1 f8b949b, PlugKit 9d1bef6 and FabFilter Pro-C 3.02. Rebuilt after the help change and repeated both captures. All four CSVs under [evidence](evidence) reproduced byte for byte. This tests Clean at fixed settings, without judging musical preference or inferring FabFilter's implementation.

## Recovery

After the level drops, how long until 63.2% and 90% of the initial gain reduction in dB have cleared? At 48 kHz with Release initially set to 100 ms:

| Mode | Loud burst | comp1 t63 / t90 (ms) | Pro-C t63 / t90 (ms) |
|---|---:|---:|---:|
| Manual | 50 ms | 100.15 / 230.40 | 36.37 / 86.47 |
| Manual | 1 s | 99.99 / 230.24 | 53.01 / 160.28 |
| Auto | 50 ms | 116.79 / 267.28 | 42.22 / 85.91 |
| Auto | 1 s | 310.12 / 671.77 | 61.11 / 155.61 |

After the long manual burst, comp1 started at 7.92 dB and retained 2.91 dB at 100 ms. Pro-C started at 7.32 dB and retained 1.39 dB. For a similar first recovery on that particular input, try about 53 ms in comp1. The later tail will differ.

Both rates use identical stereo channels, Clean, −18 dB threshold, 4:1, 6 dB knee, 10 ms attack, internal unfiltered detection (disable Pro-C's default low cut), no Hold, Lookahead, Auto Gain, Auto Threshold or added harmonics, 100% mix. Zero Latency or Pro-C Oversampling Off. Play a continuous 1 kHz sine at −36 dBFS peak for 200 ms, −6 for the burst, then −36 for 14 times the manual Release. Read gain reduction from input/output RMS in 1 ms periods. Use the last loud period as initial reduction. Interpolate between window centres for the crossings and remaining_db at the original manual time.

Set 25, 100 or 400 ms before enabling Auto. In release.csv, display stays in ms on comp1. Pro-C Auto shows 11.4%, 27.8% or 56.5% respectively. These are different controls. In Clean, sustained compression can lengthen the instantaneous comp1 time constant up to 5×, then it relaxes during recovery.

## Oversampling

At 48 kHz with 9.7 kHz input, the third harmonic folds to 18.9 kHz. Levels below are dBc relative to each output fundamental. Factor 1 means High Quality 1x or Pro-C Off.

| 4:1, third fold | 1x | 2x | 4x | 8x |
|---|---:|---:|---:|---:|
| comp1 Colour off | −84.4 | −84.4 | −84.4 | −84.4 |
| comp1 Colour 100% | −50.9 | −84.5 | −84.6 | −84.6 |
| Pro-C Character off | −78.3 | −152.5 | −150.8 | −150.0 |
| Pro-C Tube +24 dB | −78.1 | −148.8 | −150.2 | −151.3 |

With Colour off, comp1's compensated High Quality renders agree sample for sample across factors. Pro-C changes even with Character off. Its lower third fold does not describe all sidebands. At 4:1 with harmonics off, total nonharmonic residual at 2x was −80.25 dBc for comp1 and −66.82 for Pro-C. At 1:1, isolating full Colour, comp1's residual improved from −52.55 at 1x to −94.08 at 2x and −137.83 at 8x. The two driven settings stress different nonlinearities at different strengths. Compare improvements within each plugin. Very low bins are sensitive to numerical noise.

Use −6 dBFS peak for 3 seconds at 9.7 kHz (19.4 kHz at 96 kHz), manual 100 ms. Analyse the middle second with a rectangular coherent FFT. residual_dbc sums power excluding DC, carrier and legal harmonics. It includes modulation and noise. delta_peak is maximum absolute sample difference from 1x in that window, rounded to five decimals. Factor 0 is a separate Zero Latency control with 8x selected but inactive. Its delta is defined as zero. At 96 kHz comp1 caps requested 8x at 4x (384 kHz internal).

latency is host-reported samples. An isolated −40 dBFS impulse checks offset after Pedalboard compensation. All offsets were zero. High Quality reports 304 / 544 samples at 48 / 96 kHz across factors. Pro-C at 48 kHz reports 0 / 34 / 40 / 44 samples.

## Repeat from the repository root

Use a local licensed Pro-C VST3 with factory defaults. Close any custom startup preset. Each process loads one binary. No DAW, audio files or system-wide comp1 installation needed.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCOMP1_LTO=OFF
cmake --build build --target comp1_VST3 comp1_engine_tests
build/tests/comp1_engine_tests
python3.12 -m venv build/lab
. build/lab/bin/activate
python -m pip install numpy==2.6.0 pedalboard==0.9.26
lab=tools/dyn-lab/vst
python "$lab/capture.py" build/plugin/comp1_artefacts/Release/VST3/comp1.vst3 build/results/comp1
python "$lab/capture.py" "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-C 3.vst3" build/results/pro-c --pro-c
python "$lab/check.py" build/results
diff -ru "$lab/evidence" build/results
```

Adjust the local binary paths as needed. Capture uses 512-frame buffers and checks parameter readbacks, finite renders, unchanged Colour-off output and the rate cap. Run `python3 tools/dyn-lab/vst/check.py tools/dyn-lab/vst/evidence` without plugins to validate the saved tables. It checks case coverage, compensated alignment and plausible recovery for both. For comp1 it also requires manual crossings within 1 ms of Release and ln(10) × Release, slower Auto after sustained compression, fixed latency and at least 20 dB residual improvement over driven 1x at every higher factor. Review numerical diffs separately across platforms or versions. Never replace the baseline to silence a failure.
