# The Compact View is the suite's Compact row

> [ADR 0013](0013-shared-level-display.md) supersedes the window, layout and meter placement described below.

comp1's Compact View lays out its row (Compact Slot A, Comp, Compact Slot B) with plugkit's `staple::compactRow`, on the suite's floating bell slab (`staple::ControlSlab`), with the Gain Reduction meter at the body's right, as limiter1's Compact view does: the same arrangement in every plugin's Compact view. Its window opens at the suite's Compact size, 960×520, limiter1's, which is also its minimum; it still grows to 1600×1000.

At 780×420 (ADR 0011) the body was too short for the slab under its bell, and plugkit's Full | Compact switch in the footer left the Stereo and Saturation readouts only "ST" and "SAT". At 960×520 the slab and the row fit and every readout reads in full.

## Consequences

- What the Compact Slots show, the Comp core and the crossfade stay as ADR 0011 decides; only the window size and where the row sits change.
- Comp's section is a few px wider than the row's 160 px column and runs into the gaps either side of it; nothing overlaps.
