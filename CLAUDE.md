# comp1

Real-time compressor plugin (VST3/AU/AAX/CLAP), the sibling of eq1, modeled on FabFilter Pro-C 3 with compact and expanded views, built with JUCE 9. The spec is issue #1. Use the vocabulary in `GLOSSARY.md`; respect the decisions in `docs/adr/`, and plugkit's own `docs/adr/` at the `PLUGKIT_TAG` that `plugkit.conf` pins.
Follow `CODING_STANDARDS.md`: plugkit's shared standards, then comp1's own rules.
Checks run through plugkit's `scripts/check.sh` at the `PLUGKIT_TAG` that `plugkit.conf` pins, from comp1's root: comp1 has no copy. CI runs the same stages (`.github/workflows/ci.yml`).

GitHub account: `Patrick-M-Bourget`. Run `gh auth status` before any `git push`.

## Agent skills

### Issue tracker

Issues and specs live in GitHub Issues for Patrick-M-Bourget/comp1, via the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

Default vocabulary: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.

## Map (keep current)

**Keep this section current:** a PR that changes what it describes (views, parameters, plugkit pieces used, build steps) updates it in the same PR. A weekly check opens a small PR for any drift. README.md's "Layout" has the folder-by-folder detail.

- **Views and layout:** Expanded View (`MainPanel.*`, `Display.*`: Spectrum display with Detection EQ handles, Transfer Curve inset with Knee marks, Timing Response inset; heroes in `HeroComp.*`; the Compressor slide-out in `CompressorPanel.*`; advanced sections in `Section*.*`) and Compact View (`CompactView.*`, the suite's compact row, 960x520, ADR 0011/0012). Footer popovers: Output, Processing Mode, Saturation, Stereo.
- **Parameters and IDs:** IDs in `plugin/Parameters.h` (`inline const juce::String <name>Id`), declared through plugkit's `ParameterTable` in `plugin/Parameters.cpp`; Engine ranges in `engine/include/comp1/Settings.h`, which `check.sh docs` matches against `tools/dyn-lab/dynlab.py` (`LAB_RANGES` in `plugkit.conf`). Comp Follow is a host parameter (ADR 0004). Never change an ID, range or default unless the issue says so: sessions, presets and automation depend on them.
- **plugkit pieces used:** TapRing and MeanTap (the level history and Spectrum taps, `engine/src/LevelTaps.h`), PresetLibrary::bundledFactoryPresets, HeroControl, HeroRow, ParameterRing (Release+Hold, Drive+Colour, Gate Threshold+Range, Ratio+Knee via `SlideOutPanel::Knobs::oneWithRing`), SlideOutPanel, ControlSlab, LabelledKnob, SegmentedSwitch, TransferCurveGraph, ThresholdLine, LevelHistory, OutputPopover, ViewSwitch, ParameterTable, dynamics kit, OversampledSection, DryWet. Look a piece up in plugkit's `docs/COMPONENTS.md` (UI, with opt-in flags and snippets) or README.md "Every header" at the pinned commit (`.deps/plugkit-src/`).
- **plugkit pin:** `PLUGKIT_TAG=` in `plugkit.conf`, a tag or a full 40-char sha on plugkit's `main`, never a branch. A bump is this repo's own PR; check plugkit's commits between the old and new pin for renamed APIs or saved-state changes.
- **Tracking issue:** none open (comp1#302 done). Search open issues for "tracking"; the rest are `needs-triage` or release items. Pat wants more compressor UI design later. Workflow (take the first unticked item, comment when starting, tick after merge): plugkit's `docs/HANDOFF.md`.

## Building on Linux (the container)

`check.sh` refuses Linux; CI on macOS and Windows is the gate. To build, test and take screenshots here:

```
sudo apt-get install -y libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxcomposite-dev libasound2-dev \
  libfontconfig1-dev libgl1-mesa-dev libcurl4-openssl-dev libgtk-3-dev libwebkit2gtk-4.1-dev ninja-build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target comp1_engine_tests comp1_plugin_tests
env -u DISPLAY ./build/tests/comp1_plugin_tests "<test name>"
env -u DISPLAY COMP1_SCREENS=/tmp/comp1-shots ./build/tests/comp1_plugin_tests "[.screens]"
```

- Run headless with `env -u DISPLAY` (xvfb crashes). Focus and accessibility cases fail headless; only macOS CI decides those. First build is about 8 to 15 minutes.
- Screenshots for a PR go in project files under `comp1/screenshots/<branch>/`, listed in the PR body. Pat wants them for every UI change.
- Fetch clap-juce-extensions through `plugkit_fetch_clap_juce_extensions()` (its UTF-8 patch); comp1's own fetch broke typed "−30".
- Tests drive a ring by Alt-dragging its knob's face.

## Conventions

- pluginval picks a new random seed each run; replay one with `--random-seed 0x...` (not `--seed`, which is ignored). A one-off Windows "Fuzz parameters" death is usually a flake: rerun the seed.
- Values on screen come from plugkit's `ValueText`; host parameter text must read back as itself (`ParameterTable`'s `textRoundTripFailures`).
- `check.sh docs` fails on code citing a closed ticket or one the PR closes, and on a non-ASCII `TEST_CASE` title.
- GitHub rejects review requests to Pat (PRs are authored under Pat's account); set Pat as assignee instead.
- UI rules (Pat): eq1 is the reference look; pair a centre value with a ring value where it fits; toggles like Sync or Auto are icons above their knob; main panel shows the most impactful controls, rarely changed ones go in the footer or Advanced; extend plugkit components with opt-in setters rather than change what works.
