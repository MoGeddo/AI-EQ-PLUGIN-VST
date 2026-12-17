# Full, unmasked TAKE/ACTIVE candidate — review only

**Candidate only. Do not promote or publish.** The stored reference was not changed.

- Candidate image: `ui-1.5.19-take-active-full.png` (1240 × 800)
- Windows CI run: [49709115289](https://github.com/MoGeddo/AI-EQ-PLUGIN-VST/actions/runs/49709115289)
- Source commit: `23a667b9541f268f3410028420154c1425c93f27`
- Produced by the Windows workflow's `aeq_shot report` stage and fetched from the CI `ci/ui` screenshot park.
- Full comparator command: `python3 analysis/scripts/check_ui_regression.py --reference design/preview/reference/ui-product.png --actual design/preview/candidates/ui-1.5.19-take-active-full.png --full-image`

Exact full-image result (no masks): **5,398 / 992,000 pixels differ (0.544%)**; mean channel delta over differing pixels **115.3/255**; worst delta **214**. The 0.35% changed-pixel limit is exceeded, so the comparison **fails**. This is an observed copy/layout delta, not a pass or a recommendation to accept it. The normal comparator has separate, narrow live-number masks; the full candidate result above disables them all.
