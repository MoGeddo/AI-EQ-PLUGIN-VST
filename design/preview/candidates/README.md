# Candidate renders - the human-review stop before a reference changes

Every Windows build that runs the `report` stage renders the panel into
`dist/ui/ui-product.png` and parks it on the `ci/ui` branch. The gate compares that render
against `design/preview/reference/ui-product.png`. When the gate fails, the question is NOT
"copy the new render over the reference" - it is "is the change intended?"

This folder is where a render sits while that question is open. **Nothing here is a reference**
- the gate never reads it, and CI never touches it.

## The procedure

1. Pull the run's render (it is on the `ci/ui` branch):
   `git show origin/ci-ui:ci-ui/ui-product.png > design/preview/candidates/ui-<version>.png`
2. Run the comparison as a *report*, not a verdict:
   `python3 analysis/scripts/check_ui_regression.py --reference design/preview/reference/ui-product.png --actual design/preview/candidates/ui-<version>.png`
   Print the differing-pixel count, the mean channel delta, and CLUSTER the diff - which
   bands of y, which columns of x. "Few pixels" is not a review; "one strip at x..y" is.
3. **Open both images side by side and look.** Copy the render into
   `reference/ui-product.png` only after a person has done that.
4. The promotion commit names the change in one sentence and records the cluster numbers
   in `reference/README.md`'s history.

## Why this file exists

1.5.12 promoted a render whose magnified crop plainly showed the pitch readout printed through
"+30". The diff was inside tolerance and clustered, and it was still wrong - because the
picture being compared had already been accepted once. The gate can tell you the panel
changed. It cannot tell you the panel is right. Only a person looking at it can, and this
folder is where that happens before `reference/ui-product.png` moves.

## What the gate proves, and what it does not

It proves: the panel no longer matches the stored reference image, by a measured amount
(pixel count + mean colour delta).

It does NOT prove: that the panel is correct, that a newly drawn element is readable, that
text which collides is legible, or that new text fits. Every overlap this project shipped
was caught by a person reading a render, not by the gate.


## Files here

- `ui-1.5.19-fixture-only.png` - corrected take, old (garbled) caption logic, for the take-only
  comparison. Diagnostic only; see `1.5.19-notes.md`.
- `ui-1.5.19.png` - corrected take plus bidi caption fix, CI run 49435113296. **Awaiting explicit
  approval; not promoted.** The pairwise diff isolates the caption change; see the notes.
- `ui-1.5.19-take-voice-lane.png` - Windows CI run 49461906632 from `188edfe`; refreshed strip labels and
  summary lane. **Candidate only; not promoted.** Its UI register and controls stages passed; the full render diff
  remains outside reference tolerance. See `ui-1.5.19-take-voice-lane-notes.md`.
- `ui-1.5.19-take-active-full.png` - fresh Windows CI run 49709115289, source `23a667b`. Full unmasked
  comparison: 5,398/992,000 (0.544%), mean 115.3/255, worst 214; it fails the 0.35% budget. **Candidate only;
  no reference promotion.** See `ui-1.5.19-take-active-full-notes.md`.
