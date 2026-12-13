# The UI reference images

`ui-product.png` is the panel **as a person last looked at it**, and
`analysis/scripts/check_ui_regression.py` compares every Windows build against it.

Promoting a new reference is a reviewed act, not a rubber stamp. The rule:

1. the build fails the comparison;
2. a human opens the new render and the old reference **side by side** and names the change;
3. the change is the one that was intended, and the diff percentage is consistent with it;
4. only then is the reference replaced, in its own commit, with that sentence written in the
   message.

A reference that gets copied over whenever the build fails is a gate that always passes, which
is how four releases of overlapping text shipped with green ticks.

## History

- **1.4.2** - the reference. Drawn after the three collision fixes (banner on its own band, keys
  clear of the legend, dry sentence on the hero's first row).
- **1.5.6** - replaced by the 1.5.6 render. The diff was **3.426% / mean 53.3**, and the change
  is one sentence: the footer now reads "Hearing the whole take - 2 bands so far. It decides at
  the end." instead of "Hearing the whole take. It decides at the end." That is the 1.4.4 fix -
  the panel's largest sentence carrying the count instead of describing itself - and the diff
  size is consistent with re-wrapping two lines of the biggest text on the panel. Nothing else
  moved: the same 2 bands, the same curve, the same keys.
