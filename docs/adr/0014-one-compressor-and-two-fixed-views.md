# 0014. One compressor with two fixed views

Accepted for the pre-release redesign. This supersedes ADRs 0002, 0003, 0004, 0011 and 0012 where they specify styles, the linked amount control or the old layouts. It also replaces the signal-stage lists in 0001 and 0009. The latency contract and residual-only oversampling remain in force.

## Decision

Keep one threshold in dB. Drag down to compress more. Learn sets a fixed value and Auto Threshold tracks the key. The editor captures the live threshold when the user takes over. Ratio is independent in either mode. A change of Character selects Clean, VCA, FET or Opto without loading settings. The factory browser supplies starting points by source and task.

The compressor has no adjustable reduction cap. Colour uses one optional harmonic stage after gain reduction and before Auto Gain. Its amount starts at zero, its power preserves that amount, and the detector never hears the added harmonics. Mix blends this path with the time-aligned input. The shared output controls follow the blend. Use Gate1 or Limiter1 when a separate gate or limiter is needed.

## Layout and state

Full places Attack, Release, Threshold, Ratio and Colour around a central threshold wheel. Compact keeps Ratio, Threshold and Release in fixed positions. Both views use the same parameters and keep separate window dimensions. Full remembers the last display tab. The Threshold ring only meters gain reduction.

Session and preset format 3 starts a new parameter set before release. There is no migration of the old style, linked amount, gate, range, limiter, separate saturation or independent blend gains. Presets preserve routing trims and recall Mix. User settings, A/B, undo and automation remain supported for the current parameters.

## Validation

Test host automation, session and preset recall, detector routing and the two views with the production editor. Check that changing Character leaves other controls alone, Colour bypass preserves the amount, and Colour never affects gain reduction. Run the factory library through the plugin tests and check the live Gallery studies and guides whenever the parameter model changes.
