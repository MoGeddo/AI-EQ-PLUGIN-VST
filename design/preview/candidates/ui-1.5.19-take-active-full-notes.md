# Full, unmasked TAKE/ACTIVE candidate — review only

**Candidate only. Do not promote or publish.** The stored reference was not changed.

- Candidate image: `ui-1.5.19-take-active-full.png` (1240 × 800, RGBA)
- Latest Windows render: [CI run 49956845874](https://github.com/MoGeddo/AI-EQ-PLUGIN-VST/actions/runs/49956845874)
- Source commit: `154d460e906719a9b6163f41add666c106d2ed17`
- Produced by the Windows workflow's real `aeq_shot report` stage and fetched from the CI `ci/ui` screenshot park. The report stage passed. SHA-256: `f9bce83d94c21d0fd52dbb9615241ac5de4a750c700ffcc5ee0cb0e24bb9fe23`.
- Full comparator command: `.venv/bin/python analysis/scripts/check_ui_regression.py --reference design/preview/reference/ui-product.png --actual design/preview/candidates/ui-1.5.19-take-active-full.png --full-image`

Exact full-image result (no masks): **5,398 / 992,000 pixels differ (0.544%)**; mean channel delta over differing pixels **115.3/255**; worst delta **214**. The 0.35% changed-pixel limit is exceeded, so the comparison **fails**. This is an observed copy/layout delta, not a pass or a recommendation to accept it. The normal comparator has separate, narrow live-number masks; the full candidate result above disables them all.
