# build_windows.ps1 - builds Geddo AEQ as a VST3 (and a standalone) on Windows.
#
#   .\build_windows.ps1              build + run the acceptance gates
#   .\build_windows.ps1 -Install     ... and copy the plugin into the VST3 folder
#   .\build_windows.ps1 -Clean       wipe the build folder first
#
# Needs: Visual Studio 2022 (Desktop development with C++), CMake 3.22+, Git.
# The first run downloads JUCE 8.0.4 (~250 MB) from github.com - that is the only
# step that needs the network.  Pass -JucePath <dir> to use a JUCE checkout
# instead and build offline.
param(
    [switch]$Install,
    [switch]$Clean,
    [string]$JucePath = ""
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

function Fail($msg) { Write-Host ""; Write-Host "FAILED: $msg" -ForegroundColor Red; exit 1 }

# Guard the tracked 15-ID calibration manifest before configure or -Clean can do work.
# All current cleanup targets are plugin/build only; this preflight makes accidental
# future resets/rebuilds of analysis/out fail closed instead of silently losing the source.
$py = $null
foreach ($cand in @("python", "python3", "py")) {
    if (Get-Command $cand -ErrorAction SilentlyContinue) { $py = $cand; break }
}
if (-not $py) { Fail "no Python available to validate analysis/out/amir15/drive_ids.json" }
& $py analysis/scripts/check_drive_manifest.py 2>&1 | Tee-Object -Variable manifestOut | Write-Host
if ($LASTEXITCODE -ne 0) {
    $last = ($manifestOut | Select-Object -Last 12) -join "`n"
    Fail "the tracked Drive manifest is missing or invalid; refusing to build.`n$last"
}

# ---------------------------------------------------------------- prerequisites
Write-Host "== checking prerequisites ==" -ForegroundColor Cyan

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) { Fail "cmake not found. Install CMake 3.22+ (winget install Kitware.CMake) and reopen the terminal." }
$cmakeVersion = (& cmake --version | Select-Object -First 1)
if ($cmakeVersion -notmatch "(\d+)\.(\d+)") { Fail "cannot read the cmake version" }
if ([int]$Matches[1] -lt 3 -or ([int]$Matches[1] -eq 3 -and [int]$Matches[2] -lt 22)) {
    Fail "cmake 3.22+ required, found $cmakeVersion"
}
Write-Host "   $cmakeVersion"

if (-not $JucePath) {
    if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
        Fail "git not found - JUCE is fetched with git. Install Git, or pass -JucePath <a JUCE 8 checkout>."
    }
    Write-Host "   git ok (JUCE will be fetched on the first configure)"
} else {
    if (-not (Test-Path (Join-Path $JucePath "CMakeLists.txt"))) { Fail "-JucePath does not point at a JUCE checkout" }
    Write-Host "   using JUCE at $JucePath"
}

# vswhere ships with every Visual Studio installer / Build Tools.  The generator
# name has to match the installed Visual Studio, and "17 2022" is not a safe
# assumption any more: a machine with 2026 installed refuses to configure.
$vsGenerator = $null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property displayName
    if (-not $vs) { Fail "Visual Studio found but not the C++ workload. Re-run the installer and tick 'Desktop development with C++'." }
    $vsVersion = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion
    Write-Host "   $vs ($vsVersion)"
    $major = 0
    if ($vsVersion -match '^(\d+)\.') { $major = [int]$Matches[1] }
    switch ($major) {
        16 { $vsGenerator = "Visual Studio 16 2019" }
        17 { $vsGenerator = "Visual Studio 17 2022" }
        18 { $vsGenerator = "Visual Studio 18 2026" }
    }
    if (-not $vsGenerator) {
        Write-Host "   unknown Visual Studio major version - leaving the generator to CMake" -ForegroundColor Yellow
    }
} else {
    Write-Host "   vswhere not found - letting CMake pick the default generator" -ForegroundColor Yellow
}

# --------------------------------------------------------------------- configure
$buildDir = Join-Path $root "build"
if ($Clean -and (Test-Path $buildDir)) {
    Write-Host "== cleaning $buildDir ==" -ForegroundColor Cyan
    Remove-Item -Recurse -Force $buildDir
}

Write-Host "== configure ==" -ForegroundColor Cyan
if ($vsGenerator) {
    $cfgArgs = @("-B", $buildDir, "-S", $root, "-G", $vsGenerator, "-A", "x64")
} else {
    $cfgArgs = @("-B", $buildDir, "-S", $root)
}
if ($JucePath) { $cfgArgs += "-DJUCE_PATH=$JucePath" }
& cmake @cfgArgs
if ($LASTEXITCODE -ne 0) {
    Fail ("configure failed (scroll up: the usual causes are no network for the JUCE fetch, " +
          "a missing C++ workload, or a build folder made by a different generator - " +
          "in that last case re-run with -Clean)")
}

# ------------------------------------------------------------------------- build
Write-Host "== build (Release) ==" -ForegroundColor Cyan
& cmake --build $buildDir --config Release --parallel
if ($LASTEXITCODE -ne 0) { Fail "build failed" }

# ------------------------------------------------------------------- gates first
Write-Host "== acceptance gates ==" -ForegroundColor Cyan
$tests = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_tests.exe" | Select-Object -First 1
if (-not $tests) { Fail "aeq_tests.exe was not built" }
# Tee, not a plain call: if the gate binary ever dies mid-run the buffered output is
# still shown, instead of "the gates did not pass" with no evidence (that happened).
& $tests.FullName 2>&1 | Tee-Object -Variable gateOut | Write-Host
$code = $LASTEXITCODE
if ($code -ne 0) {
    $last = ($gateOut | Select-Object -Last 12) -join "`n"
    Fail "the DSP gates did not pass (exit $code) - do not load this build in a DAW.`nLast lines:`n$last"
}

# G149: every problem marker has a Latin name and a SeenNotCorrected caption stays LTR.
# This is a separate JUCE-free test binary; building it is not enough - run it here.
Write-Host "== Arabic marker direction ==" -ForegroundColor Cyan
$arabic = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_arabic.exe" | Select-Object -First 1
if (-not $arabic) { Fail "aeq_arabic.exe was not built - the marker-direction gate did not run" }
& $arabic.FullName 2>&1 | Tee-Object -Variable arabicOut | Write-Host
if ($LASTEXITCODE -ne 0) {
    $last = ($arabicOut | Select-Object -Last 12) -join "`n"
    Fail "the Arabic marker-direction gate failed.`nLast lines:`n$last"
}

# --------------------------------------------------------------- UI screenshot
# The claim "the interface renders" has to come from the interface, not from a
# drawing of it.  aeq_shot builds the real editor, feeds it a synthetic take and
# snapshots it, using the same Windows font stack that broke in 1.2.0.
#
# Each stage runs as its own process: an access violation takes the process with
# it, and one crash must not be able to hide the stages after it.
Write-Host "== UI screenshot ==" -ForegroundColor Cyan
$shot = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_shot.exe" | Select-Object -First 1
if (-not $shot) { Fail "aeq_shot.exe was not built - the interface has not been seen to render" }

$shotDir = Join-Path (Split-Path $root -Parent) "dist\ui"
New-Item -ItemType Directory -Force -Path $shotDir | Out-Null

# "controls" presses every control on the real editor and asserts the plugin changed:
# a screenshot cannot answer "do the keys work", and two of them did not.
# "report" replaced "cards" in 1.3.3: the cards stage rendered ui/ProblemList.h, a component
# the product never builds, so its picture proved the test's surface and not the panel's.
# The report stage reads the five strings the editor actually draws and asserts they fit.
# "register" is the all-pairs box test: every rectangle the editor owns, compared against
# every other one, at three window sizes and in both reachable states.  It is the stage that
# answers the question four releases shipped past - not "does this box fit" but "do these two
# boxes share a pixel".
$stages = @("window", "components", "report", "controls", "register")
$failed = @()
foreach ($st in $stages) {
    Write-Host "   -- $st --"
    & $shot.FullName $shotDir $st *>&1 |
        Tee-Object -FilePath (Join-Path $shotDir "shot-$st.log") | Write-Host
    if ($LASTEXITCODE -ne 0) {
        Write-Host "   aeq_shot $st exited $LASTEXITCODE" -ForegroundColor Yellow
        $failed += "$st ($LASTEXITCODE)"
        # `controls` proves a control changes the plugin; `register` proves two boxes are not
        # printed on top of each other.  Both are hard failures.  Before this line, ANY stage
        # except `controls` could fail and CI stayed green with a yellow note - which is how
        # five releases of overlapping text reached a release while the gate that would have
        # caught it reported "NOTE: stages that died".
        if ($st -eq "controls") { Fail "a control on the panel does not change the plugin" }
        if ($st -eq "register") { Fail "two boxes on the panel share more than an edge - do not ship this" }
        if ($st -eq "report") { Fail "the report/counter text failed its measured fit or collision gate" }
    }
}

$shots = Get-ChildItem -Path $shotDir -Filter "ui-*.png" -ErrorAction SilentlyContinue
if (-not $shots) {
    foreach ($f in (Get-ChildItem -Path $shotDir -Filter "shot-*.log" -ErrorAction SilentlyContinue)) {
        Write-Host "--- $($f.Name) ---"
        Get-Content $f.FullName -Tail 20 | Write-Host
    }
    $why = "no window and no component was rendered - the interface has not been seen. Failed stages: " + ($failed -join ", ")
    Fail $why
}
Write-Host "   rendered: $($shots.Name -join ', ')" -ForegroundColor Green
if ($failed.Count -gt 0) {
    Write-Host "   NOTE: stages that died: $($failed -join ', ').  See shot-*.log in the artifact." -ForegroundColor Yellow
}

# ----------------------------------------------------------- thread contract
Write-Host "== thread contract ==" -ForegroundColor Cyan
$thr = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_threads.exe" | Select-Object -First 1
if ($thr) {
    & $thr.FullName 2>&1 | Write-Host
    if ($LASTEXITCODE -ne 0) { Fail "the audio/editor thread contract failed" }
} else {
    Write-Host "   aeq_threads.exe was not built" -ForegroundColor Yellow
}

# --------------------------------------------------------------- hostile host
# FL Studio closed within two seconds of playback in 1.2.2 because the audio thread
# wrote past a buffer sized from prepareToPlay's block size - a host may legitimately
# send a bigger block.  This gate does what hosts do and is built with
# AddressSanitizer when the toolchain has it.
Write-Host "== hostile host ==" -ForegroundColor Cyan
$bnd = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_bounds.exe" | Select-Object -First 1
if (-not $bnd) { Fail "aeq_bounds.exe was not built" }
& $bnd.FullName 2>&1 | Tee-Object -Variable boundsOut | Write-Host
Write-Host "   aeq_bounds exit: $LASTEXITCODE"
if ($LASTEXITCODE -ne 0) {
    $last = ($boundsOut | Select-Object -Last 14) -join "`n"
    Fail "a host was allowed to break the plugin - do not load this build in a DAW.`nLast lines:`n$last"
}

# ------------------------------------------------------------ audio smoothness
# "مش سلس بيقطع": the analysis ran inside processBlock and the cascade was rebuilt
# from scratch four times a second.  This gate counts heap traffic on the audio
# thread, times the worst callback against the buffer budget, and looks for clicks.
Write-Host "== audio smoothness ==" -ForegroundColor Cyan
$sm = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_smooth.exe" | Select-Object -First 1
if (-not $sm) { Fail "aeq_smooth.exe was not built" }
& $sm.FullName 2>&1 | Tee-Object -Variable smoothOut | Write-Host
Write-Host "   aeq_smooth exit: $LASTEXITCODE"
if ($LASTEXITCODE -ne 0) {
    $last = ($smoothOut | Select-Object -Last 14) -join "`n"
    Fail "the audio path is not smooth - do not ship this.`nLast lines:`n$last"
}

# ----------------------------------------------------------- automatic by default
# The product is an automatic vocal EQ: load it, press play, it does the job.  This
# gate runs the core the way the processor's timer does, with no editor at all.
Write-Host "== automatic by default ==" -ForegroundColor Cyan
$auto = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_auto.exe" | Select-Object -First 1
if (-not $auto) { Fail "aeq_auto.exe was not built" }
& $auto.FullName 2>&1 | Tee-Object -Variable autoOut | Write-Host
Write-Host "   aeq_auto exit: $LASTEXITCODE"
if ($LASTEXITCODE -ne 0) {
    $last = ($autoOut | Select-Object -Last 16) -join "`n"
    Fail "the plugin does not do the job on its own - do not ship this.`nLast lines:`n$last"
}

# ------------------------------------------------------------------- the listen gate
# A listen mode is the one control that can silently ruin a session: it is audible, it is
# supposed to sound wrong, and every mistake with it ends with a take rendered through a
# monitoring aid.  The four rules the user stated are asserted one at a time.
Write-Host "== listen mode ==" -ForegroundColor Cyan
$lis = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_listen.exe" | Select-Object -First 1
if (-not $lis) { Fail "aeq_listen.exe was not built - the listen rules were not checked" }
& $lis.FullName 2>&1 | Tee-Object -Variable lisOut | Write-Host
Write-Host "   aeq_listen exit: $LASTEXITCODE"
if ($LASTEXITCODE -ne 0) {
    $last = ($lisOut | Select-Object -Last 16) -join "`n"
    Fail "a listen rule is broken - do not load this build in a DAW.`nLast lines:`n$last"
}

# ------------------------------------------------------- the offline render harness
# The gate the DSP test could not be: it drives the REAL processor, arms DELTA, tells the
# host "this is a bounce" via setNonRealtime(true), and processes a block WITHOUT a
# re-prepare.  The output must be bit-identical to the same take rendered with listen never
# armed.  If a build gets this wrong, an export is a monitoring aid.
Write-Host "== offline render with listen armed ==" -ForegroundColor Cyan
$rnd = Get-ChildItem -Path $buildDir -Recurse -Filter "aeq_render.exe" | Select-Object -First 1
if (-not $rnd) { Fail "aeq_render.exe was not built - the export path was not tested" }
& $rnd.FullName 2>&1 | Tee-Object -Variable rndOut | Write-Host
Write-Host "   aeq_render exit: $LASTEXITCODE"
if ($LASTEXITCODE -ne 0) {
    $last = ($rndOut | Select-Object -Last 16) -join "`n"
    Fail "an offline render can contain a listen mode - DO NOT SHIP.`nLast lines:`n$last"
}

# --------------------------------------------------- the gates that read the source
#
# These were written, reviewed and FALSIFIED, and then never ran in CI - because the
# PowerShell script did not call them and no workflow called them either.  A gate that is
# green because nobody runs it is the failure mode this whole ledger exists to prevent, so
# they run here, in the same script CI runs, and a missing Python is a failure rather than
# a skip: the machine that builds the installer is not allowed to be less strict than a
# laptop.
Write-Host "== source gates ==" -ForegroundColor Cyan
if (-not $py) { Fail "no Python on this machine, so the source gates (stack, a11y, user-sees, dead-ui) were not run" }

# The stack gate must measure the PRODUCT, and the product is JUCE.  CMake fetched it to
# plugin/build/_deps/juce-src; passing it explicitly means the gate compiles the panel and
# the processor rather than only the test files.  If the tree is not there the gate says so
# and exits non-zero - which is the correct outcome, not a reason to skip it.
$juceSrc = Join-Path $buildDir "_deps/juce-src"
# On Windows the half that can actually run is /analyze C6262 - there is no g++, so the
# -fstack-usage half cannot.  Asking for the wrong half is how this gate ended up green on
# the platform it protects nothing on.  --msvc exits non-zero if cl.exe is absent, so this
# line cannot silently become a no-op.
$stackArgs = if ($IsWindows) { @("--msvc") } else { @("--juce", $juceSrc) }
$env:JUCE_PATH = $juceSrc
$sourceGates = @(
    @{ name = "JUCE API compile (G55/G65/G67/G70)"; script = "design/preview/check_juce_api.py";
       args = @("--msvc"); why = "the UI headers/editor/screenshot test failed against pinned JUCE with MSVC" },
    @{ name = "knob geometry (G60)"; script = "design/preview/check_knobs.py";
       args = @(); why = "the knob ring/scale/seat measurement failed" },
    @{ name = "stack usage";  script = "analysis/scripts/check_stack_usage.py";
       args = $stackArgs; why = "a large object landed on the stack" },
    @{ name = "a11y funnel";  script = "analysis/scripts/check_a11y_funnel.py";
       args = @(); why = "Arabic reached the screen without passing through ui::u8" },
    @{ name = "user sees it"; script = "analysis/scripts/check_user_sees.py";
       args = @(); why = "a string on screen is not reachable from the shipped editor" },
    @{ name = "dead UI";      script = "analysis/scripts/check_dead_ui.py";
       args = @(); why = "a UI file looks like the product and is not the product" }
)
foreach ($g in $sourceGates) {
    Write-Host "-> $($g.name)" -ForegroundColor Cyan
    & $py $g.script @($g.args) 2>&1 | Tee-Object -Variable gOut | Write-Host
    Write-Host "   $($g.name) exit: $LASTEXITCODE"
    if ($LASTEXITCODE -ne 0) {
        $last = ($gOut | Select-Object -Last 20) -join "`n"
        Fail "$($g.name): $($g.why).`nLast lines:`n$last"
    }
}

# ------------------------------------------------- the render against its reference
#
# The register stage proves two boxes are not on top of each other.  It cannot prove the panel
# still LOOKS like the panel - a weight, a lamp that stopped lighting, a band that stopped being
# drawn all pass a rectangle test.  This compares the render to a stored reference with a
# stated tolerance, and a missing reference is a FAILURE rather than a skip.
Write-Host "-> render vs reference" -ForegroundColor Cyan
# $root is the PLUGIN directory (this script's home); the reference lives in the repository.
# The first version used $root and the gate reported "is missing - a comparison that cannot run
# is not a pass" - which is the gate behaving correctly on my path, not on the render.
$repoRoot = Split-Path $root -Parent
$refPng = Join-Path $repoRoot "design/preview/reference/ui-product.png"
$actPng = Get-ChildItem -Path $shotDir -Filter "ui-product.png" -ErrorAction SilentlyContinue |
          Select-Object -First 1
if (-not $actPng) {
    Write-Host "   no ui-product.png was rendered, so there is nothing to compare" -ForegroundColor Yellow
} else {
    & $py "analysis/scripts/check_ui_regression.py" `
        --reference $refPng --actual $actPng.FullName 2>&1 |
        Tee-Object -Variable regOut | Write-Host
    Write-Host "   render-vs-reference exit: $LASTEXITCODE"
    if ($LASTEXITCODE -ne 0) {
        $last = ($regOut | Select-Object -Last 12) -join "`n"
        Fail "the rendered panel no longer matches its reference.`nLast lines:`n$last"
    }
}

# ----------------------------------------------------------------------- output
$vst3 = Get-ChildItem -Path $buildDir -Recurse -Filter "Geddo AEQ.vst3" | Select-Object -First 1
$exe  = Get-ChildItem -Path $buildDir -Recurse -Filter "Geddo AEQ.exe" | Select-Object -First 1

Write-Host ""
if ($vst3) {
    Write-Host "VST3      : $($vst3.FullName)" -ForegroundColor Green
} else {
    Fail "no .vst3 was produced - check the build log for the VST3 target"
}
if ($exe) { Write-Host "Standalone: $($exe.FullName)" -ForegroundColor Green }

if ($Install) {
    $dest = Join-Path $env:ProgramFiles "Common Files\VST3"
    if (-not (Test-Path $dest)) { Fail "VST3 folder not found: $dest" }
    Write-Host "== installing to $dest ==" -ForegroundColor Cyan
    Copy-Item -Recurse -Force $vst3.FullName $dest
    Write-Host "installed: $(Join-Path $dest 'Geddo AEQ.vst3')" -ForegroundColor Green
} else {
    Write-Host ""
    Write-Host "To install, either re-run with -Install, or copy that .vst3 folder to:" -ForegroundColor Yellow
    Write-Host "  C:\Program Files\Common Files\VST3"
}

Write-Host ""
Write-Host "Next: validate it with pluginval (strictness 5, then 10) before mixing:" -ForegroundColor Yellow
Write-Host '  pluginval.exe --strictness-level 5 --validate "C:\Program Files\Common Files\VST3\Geddo AEQ.vst3"'
