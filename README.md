# Comp1

Comp1 is a JUCE 9 real-time compressor for macOS and Windows.

## Getting started

Load comp1 on a track, choose Clean via Style, lower Threshold and watch gain reduction, then adjust Ratio independently. Full and Compact are two fixed views of the same compressor and share settings.

## Build targets

- macOS Universal: VST3, CLAP, AAX, AU and Standalone
- Windows x64: VST3, CLAP, AAX and Standalone

AU is available on macOS only.

## Prerequisites

- Git
- CMake 3.28+
- Ninja
- Bash: required on macOS (with Xcode); on Windows, use Git Bash launched from an x64 MSVC developer environment. WSL is unsupported because the harness rejects Linux.
- C++20: available via Xcode on macOS and via MSVC on Windows.

The first configure fetches JUCE 9.0.3 and other dependencies.

## Build and test

From the repository root, use Bash and an unused sibling directory named comp1-check-kit for the pinned PlugKit harness.

```bash
pin=$(sed -n 's/^PLUGKIT_TAG=//p' plugkit.conf)
git init -q ../comp1-check-kit
git -C ../comp1-check-kit fetch --depth 1 https://github.com/Patrick-M-Bourget/plugkit.git "$pin"
git -C ../comp1-check-kit checkout -q FETCH_HEAD
../comp1-check-kit/scripts/check.sh build
../comp1-check-kit/scripts/check.sh test
```

## Layout

- `engine/` — C++ compressor DSP
- `plugin/` — JUCE processor, parameters and editor
- `tests/` — engine and plugin tests

## More

- [Controls](GLOSSARY.md)
- [Design decision](docs/adr/0014-one-compressor-and-two-fixed-views.md)
- [CI workflow](.github/workflows/ci.yml)
- [Agent-assisted development](CLAUDE.md)
