# CI candidate — TAKE/VOICE counters and caption lane

**Candidate only: no reference promotion and no release.**

- Image: `ui-1.5.19-take-voice-lane.png` (1240×800)
- Windows CI run: [49461906632](https://github.com/MoGeddo/AI-EQ-PLUGIN-VST/actions/runs/49461906632)
- Source commit: `188edfe24d50901099708f768146d1ff5786fb4d`
- Parked screenshot commit on `ci/ui`: `7222ecb1a2b65c738befbfbe12573b98abc40055`
- UI tests in the run: register **37 passed, 0 failed**; controls **94 passed, 0 failed**; report **40 passed, 0 failed**.

The rendered row displays `25 s TAKE` and `VOICE 21 s`. The summary ends before OFF, with visible separation; its measured registered box also passed at design, minimum, and maximum sizes in both tested states. This is a Windows-rendered candidate, not a promotion recommendation.

Reference comparison: **177,083 / 992,000 pixels (17.851%)** differ; mean channel delta over differing pixels **44.9/255**, worst **234**. The render gate therefore failed its 0.35% pixel budget. The difference includes the current candidate/take rendering; it has not been accepted as an isolated-only UI change. The reference remains untouched.

The workflow's `Publish the release` step was **skipped** for this ordinary push (neither commit message contains `[release]`); the existing `v1.5.19` release remains the latest. Do not promote this image or publish a version without explicit approval.
