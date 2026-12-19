# The UI reference images

`ui-product.png` is the panel **as a person last looked at it**, and
`analysis/scripts/check_ui_regression.py` compares every Windows build against it.

A new render is staged in `design/preview/candidates/` first (see that folder's README);
`reference/` holds only what a person has looked at and approved. Promoting a new reference
is a reviewed act, not a rubber stamp. The rule:

1. the build fails the comparison;
2. a human opens the new render and the old reference **side by side** and names the change;
3. the change is the one that was intended, and the diff percentage is consistent with it;
4. only then is the reference replaced, in its own commit, with that sentence written in the
   message.

A reference that gets copied over whenever the build fails is a gate that always passes, which
is how four releases of overlapping text shipped with green ticks.

## The tolerance, and what it is for

Two numbers, both must hold: at most 0.35% of pixels differing, and mean channel delta at most
48/255 over those. The first catches a box that MOVED; the second catches the same layout in a
different COLOUR.

The second one has a known blind spot, and 1.5.11 hit it: **a small additive change scores a high
mean delta because texture is being added where there was only flat plate.** The mean is taken
over the differing pixels only, so it does not care how few of them there are. So the pixel-count rule passed 0.046% and the colour rule
failed at 54. Checked by cluster before promoting, per the rule below: 456 pixels, bounding box
x 35..134 / y 108..119, one 12 px strip - the new pitch readout, in one place, as intended.

If a future change produces a similar reading, cluster it the same way. "It is only a few
hundred pixels" is not a review; "it is one strip where the new line is" is.

## History

- **1.4.2** - the reference. Drawn after the three collision fixes (banner on its own band, keys
  clear of the legend, dry sentence on the hero's first row).
- **1.5.6** - replaced by the 1.5.6 render. The diff was **3.426% / mean 53.3**, and the change
  is one sentence: the footer now reads "Hearing the whole take - 2 bands so far. It decides at
  the end." instead of "Hearing the whole take. It decides at the end." That is the 1.4.4 fix -
  the panel's largest sentence carrying the count instead of describing itself - and the diff
  size is consistent with re-wrapping two lines of the biggest text on the panel. Nothing else
  moved: the same 2 bands, the same curve, the same keys.
- **1.5.11** - replaced by the 1.5.11 render. Diff **0.046% / mean 53.8**, clustered to a single
  456-pixel strip at x 35..134, y 108..119: the measured-pitch readout from 1.5.8, in the place
  1.5.9 and 1.5.10 moved it to (right of the dB-label gutter, below the dry sentence). Nothing
  else on the panel moved - not the curve, not the cards, not the legend.
- **1.5.14** - reference REVERTED to the 1.5.7 image on purpose. The 1.5.12 promotion promoted
  a render that still had the bug: the pitch line overlapping "+30". The diff was clustered and
  named, the pixel count and mean were both inside tolerance *on the next run*, and it was still
  wrong, because the thing being compared had already been accepted once. A reference is
  evidence; promoting a render from a failing build makes it a record of the failure.

  The 1.5.14 render is checked against 1.5.7 - the last image where the curve area is right -
  so the diff is the readout's arrival and nothing else. If it does not cluster to one strip
  clear of x 51, the fix did not work.
- **1.5.17** - replaced by the 1.5.17 render. Diff **0.236% / mean 43.8**, two strips:
  y 72..95 (the dry sentence, moved right off the dB-label column) and y 96..119 (the measured
  pitch line, in its correct place). Checked with a magnified crop of x 0..230, y 88..130 before
  promoting: "+30" and "190 Hz  ·  100%" are separate, with 10 px between them. That check is now
  part of promoting - 1.5.12 promoted a render whose crop clearly showed the overlap, and the
  numbers were green.
- **Approved TAKE/ACTIVE candidate for 1.5.20** - replaced the old reference with the real Windows
  render from CI run 49956845874 (SHA-256 `f9bce83d94c21d0fd52dbb9615241ac5de4a750c700ffcc5ee0cb0e24bb9fe23`).
  Compared to the prior reference, the full unmasked diff was **5,398/992,000 (0.544%)**, mean
  115.3/255, worst 214. Pixel-level 8-connected analysis found 61 components, all in two semantic
  text lanes: 23 components / 2,327 pixels in the header line (`…23 S HEARD` → `…23 S TAKE`, with
  the centered sentence reflow), and 38 / 3,071 pixels in the strip (`HEARD 21 S · TO THE END` →
  `ACTIVE 21 S`; the unchanged `2 BANDS · 13-TAKE CONSENSUS` moves left into the freed space).
  There are no changed pixels on the graph, curves, ticks, buttons, cards, or footer. Every one of
  the 61 components has a 7× paired old/new/diff crop in
  `reports/ui-reference-promotion-review/all-clusters.pdf` and the linked individual PNGs in its
  `crops/` directory. The candidate image itself was not modified. Post-promotion Windows run
  50430915924 passed the complete build/gate workflow. Release run 50433842568 produced a
  byte-identical screenshot; with only the two current timer-number slots masked, it compared
  0/991,406 changed pixels against this reference.
