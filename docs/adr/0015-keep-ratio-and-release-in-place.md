# 0015. Keep Ratio and Release in place

This supersedes only the Full control order in [ADR 0014](0014-one-compressor-and-two-fixed-views.md).

Switching to Full used to put Release where the user expected Ratio, and vice versa. Keep the same three controls around the centre of both views so a user can open Full to adjust Attack or Colour without having to relearn the other controls.

| View | Left to right |
| --- | --- |
| Full | Attack · Ratio · Threshold · Release · Colour |
| Compact | Ratio · Threshold · Release |

Knee stays on Ratio. Hold and Auto Release stay on Release. Threshold keeps its gain reduction meter, Auto Threshold and Learn. The PlugKit row sets both placement and keyboard order. The host parameter order, automation and stored values stay unchanged.

Verify the positions relative to Threshold across a view switch, keyboard traversal in both directions, and alignment at minimum and default sizes.
