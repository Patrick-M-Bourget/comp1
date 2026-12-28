# comp1

Comp1 is a JUCE 9 real-time compressor (VST3/AU/AAX/CLAP). Use the vocabulary in `GLOSSARY.md`. Start with ADR 0014 for the current design and consult PlugKit at the revision pinned in `plugkit.conf`.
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

- **Views and layout** — `MainPanel.*` uses PlugKit’s `compressor::populateRow` for Full (Attack, Ratio, Threshold, Release, Colour) and Compact (`CompactView.*`, Ratio, Threshold, Release). `Display.*` owns the graph tabs and Key Listen. Both views use the shared footer for Input, Key, Processing Mode, Character, Stereo Placement on stereo tracks, Output, View and Scale. See ADRs 0014 and 0015.
- **Parameters and IDs** — `plugin/Parameters.h` defines the IDs. `plugin/Parameters.cpp` builds the host layout and reads the engine settings. The docs check compares `LAB_RANGES` in `plugkit.conf` with the ranges in `engine/include/comp1/Settings.h` and `tools/dyn-lab/dynlab.py`. Older experiments in the lab do not define the current parameter set. Test changes against the version 3 factory presets, automation, session recall and the live Gallery.
- **PlugKit controls** — HeroControl, HeroRow, ParameterRing (Release/Hold and Ratio/Knee), PowerToggle, TransferCurveGraph, ThresholdLine, LevelHistory, OutputPopover, ViewSwitch and ParameterTable. The Gallery embeds the production editor and uses its processor. Keep the linked studies and guides in step with the plugin.
- **plugkit pin:** `PLUGKIT_TAG=` in `plugkit.conf`, a tag or a full 40-char sha on plugkit's `main`, never a branch. A bump is this repo's own PR; check plugkit's commits between the old and new pin for renamed APIs or saved-state changes.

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
- Call `plugkit_finish_plugin(comp1 STRIP "${COMP1_STRIP}")` after CLAP registration so PlugKit handles dead stripping, symbols and signing for every available format.
- Tests drive a ring by Alt-dragging its knob's face.

## Conventions

- pluginval picks a new random seed each run; replay one with `--random-seed 0x...` (not `--seed`, which is ignored). A one-off Windows "Fuzz parameters" death is usually a flake: rerun the seed.
- Values on screen come from plugkit's `ValueText`; host parameter text must read back as itself (`ParameterTable`'s `textRoundTripFailures`).
- `check.sh docs` fails on code citing a closed ticket or one the PR closes, and on a non-ASCII `TEST_CASE` title.
- GitHub rejects review requests to Pat (PRs are authored under Pat's account); set Pat as assignee instead.
- Use existing PlugKit controls, graph conventions and the shared header and footer. Keep Full and Compact on one row each. Obtain approval before adding a UI component or variant.
