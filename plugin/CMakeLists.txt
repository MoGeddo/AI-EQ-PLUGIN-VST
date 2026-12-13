cmake_minimum_required(VERSION 3.22)
project(GeddoAEQ VERSION 1.5.15 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

# JUCE 8 - fetched at configure time, no vendoring needed.  If -DJUCE_PATH=<dir>
# points at a JUCE checkout on disk it is used instead, which is what an offline
# or repeatable build needs (the first FetchContent run needs github access).
if(JUCE_PATH)
    message(STATUS "AEQ: using JUCE from ${JUCE_PATH}")
    add_subdirectory(${JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(GeddoAEQ
    COMPANY_NAME              "Geddo"
    PLUGIN_MANUFACTURER_CODE  "Aeqx"
    PLUGIN_CODE               "AeqR"
    FORMATS                   VST3 Standalone
    PRODUCT_NAME              "Geddo AEQ"
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          FALSE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    # his mark, on the window, the standalone .exe and the shortcut Windows makes for it.
    # PNG, not .ico: JUCE's juceaide winicon loads these with Drawable::createFromImageFile,
    # which reads PNG/JPEG/GIF - handing it an .ico fails the configure step on Windows
    # (found the first time it was tried, from CI's own error).
    ICON_BIG                  Source/assets/geddo-icon-256.png
    ICON_SMALL                Source/assets/geddo-icon-32.png
    COMPANY_WEBSITE           "https://mostafageddo.com"
    VST3_CATEGORIES           "Fx" "EQ")

# The UI font is shipped inside the binary.  Asking Windows for a typeface is what
# produced the tofu in 1.2.0: on a machine without the Arabic language pack the
# lookup returns a font with no Arabic glyphs.  Cairo is SIL OFL 1.1, so it can be
# redistributed; the licence travels with it in Source/assets.
#
# The logo is his, from his own site (mostafageddo.com): the calligraphic wordmark the site
# puts in its header.  It is embedded as the picture the site serves, cropped to its ink -
# not redrawn, not re-lettered, not traced with a font, because a lookalike would be a
# different mark and the point is that it is his.  docs/brand.json carries the source URL,
# the sha256 of every byte and the exact crop, and G93 fails if the embedded picture drifts
# from that record.
juce_add_binary_data(GeddoAEQFonts SOURCES
    Source/assets/Cairo-Regular.ttf
    Source/assets/Cairo-SemiBold.ttf
    Source/assets/geddo-mark.png)

target_sources(GeddoAEQ PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/ArabicText.cpp)

target_include_directories(GeddoAEQ PRIVATE Source)

# The interface is written in Arabic, so the source files contain non-ASCII
# literals.  MSVC guesses the source encoding from the machine's code page unless
# it is told otherwise, and this machine is not always in UTF-8 mode: the literals
# then arrive in the binary as something that is not Arabic, and the window fills
# with .notdef boxes while the Latin text in the same string renders fine.  That is
# exactly the failure the user photographed.  /utf-8 says: the file is UTF-8 and the
# narrow literals are UTF-8.  Belt and braces: the strings themselves are written as
# \uXXXX escapes in UiStrings.h, which no code page can change.
if (MSVC)
    target_compile_options(GeddoAEQ PRIVATE /utf-8)
else()
    target_compile_options(GeddoAEQ PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

target_compile_definitions(GeddoAEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(GeddoAEQ PRIVATE
    GeddoAEQFonts
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# ThreadSanitizer when the compiler supports it, a plain build otherwise.  Guarded
# so the Windows release build is untouched.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "-fsanitize=thread")
check_cxx_source_compiles("int main(){return 0;}" AEQ_HAVE_TSAN)
unset(CMAKE_REQUIRED_FLAGS)
add_library(aeq_tsan INTERFACE)
if(AEQ_HAVE_TSAN AND NOT MSVC)
    target_compile_options(aeq_tsan INTERFACE -fsanitize=thread -g -O1)
    target_link_options(aeq_tsan INTERFACE -fsanitize=thread)
    message(STATUS "AEQ: ThreadSanitizer enabled for aeq_threads")
endif()

# ---- a real screenshot, from the real editor ------------------------------------
# A console app that builds the plugin, feeds it a synthetic take until the
# analysis settles, constructs the editor and snapshots the component tree.  It is
# built on Windows in CI on purpose: the font stack that produced the tofu in 1.2.0
# is the Windows one, so a screenshot rendered anywhere else proves nothing.
juce_add_console_app(aeq_shot PRODUCT_NAME "aeq_shot")
target_sources(aeq_shot PRIVATE
    Tests/ui_shot.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/ArabicText.cpp)
target_include_directories(aeq_shot PRIVATE Source)
if (MSVC)
    target_compile_options(aeq_shot PRIVATE /utf-8)
endif()
target_compile_definitions(aeq_shot PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1 JUCE_STANDALONE_APPLICATION=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    # Direct2D stays ON, exactly as in the plugin.  Turning it off was a mistake
    # worth recording: the software renderer on Windows draws glyphs through GDI,
    # GDI cannot use a font that lives in memory, so it substitutes an installed
    # face - and the window came out as a wall of boxes even though the embedded
    # Cairo had loaded.  The screenshot has to use the same renderer as the
    # product or it is measuring the wrong thing.
    JUCE_DIRECT2D=1)
target_link_libraries(aeq_shot PRIVATE
    GeddoAEQFonts
    juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    juce::juce_gui_basics juce::juce_gui_extra
    juce::juce_recommended_config_flags)

# ---- the DSP core, without JUCE: same code the gates run ----
add_executable(aeq_cli cli/main.cpp)
target_include_directories(aeq_cli PRIVATE Source)
set_target_properties(aeq_cli PROPERTIES CXX_STANDARD 17)

enable_testing()
add_executable(aeq_tests Tests/test_core.cpp)
target_include_directories(aeq_tests PRIVATE Source)
set_target_properties(aeq_tests PROPERTIES CXX_STANDARD 17)
add_test(NAME acceptance_gates COMMAND aeq_tests)

# The audio thread and the editor thread run at the same time in every DAW; this
# proves they do not share anything unprotected.  Built with TSAN where the
# toolchain has it, because a plain run only catches races that happen to fire.
add_executable(aeq_threads Tests/test_threads.cpp)
target_include_directories(aeq_threads PRIVATE Source)
target_link_libraries(aeq_threads PRIVATE aeq_tsan)
set_target_properties(aeq_threads PROPERTIES CXX_STANDARD 17)
add_test(NAME thread_contract COMMAND aeq_threads)

# AddressSanitizer for the hostile-host test.  That test asserts on behaviour, but
# its real job is to turn an out-of-bounds write on the audio thread into a failure
# on this machine rather than a crash in somebody's DAW - which is exactly how the
# 1.2.2 FL Studio exit was found (heap-buffer-overflow WRITE of size 4,
# RestoreCore.h:108).  Detected rather than assumed, so a toolchain without it still
# builds the gate; it is only weaker, never absent.
# MSVC is deliberately left alone: cl accepts /fsanitize=address and CMake's
# try_compile reports success, but the target links through link.exe where the flag
# is rejected with LNK4044 and the resulting binary exits with no output - which is
# how the first 1.2.3 build failed its own gate.  A gate that cannot be trusted is
# worse than one that is merely weaker, so Windows gets the same test built plainly
# (it still catches a deadlock and a dropped block) and the sanitizer runs on the
# Linux gate, where it is the tool that actually found the overflow.
if (NOT MSVC)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=address,undefined")
    set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=address,undefined")
    check_cxx_source_compiles("int main(){return 0;}" AEQ_HAVE_ASAN)
    unset(CMAKE_REQUIRED_FLAGS)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
endif()
add_library(aeq_asan INTERFACE)
if (AEQ_HAVE_ASAN AND NOT MSVC)
    target_compile_options(aeq_asan INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1)
    target_link_options(aeq_asan INTERFACE -fsanitize=address,undefined)
    message(STATUS "AEQ: AddressSanitizer enabled for aeq_bounds")
else()
    message(STATUS "AEQ: aeq_bounds built without AddressSanitizer (behavioural checks only)")
endif()

# A host may hand over a block bigger than the one it prepared with, change the
# size on every callback, run mono, or call prepareToPlay() again mid-playback.
add_executable(aeq_bounds Tests/test_bounds.cpp)
target_include_directories(aeq_bounds PRIVATE Source)
target_link_libraries(aeq_bounds PRIVATE aeq_asan)
set_target_properties(aeq_bounds PROPERTIES CXX_STANDARD 17)
add_test(NAME hostile_host COMMAND aeq_bounds)

# Reference profiles: measured by this analyser, blended with weights, saved, and used as
# the target Match aims at (the idea Match EQ and smart:EQ both get right).
add_executable(aeq_profile Tests/test_profile.cpp)
target_include_directories(aeq_profile PRIVATE Source)
target_link_libraries(aeq_profile PRIVATE aeq_asan)
set_target_properties(aeq_profile PROPERTIES CXX_STANDARD 17)
add_test(NAME reference_profile COMMAND aeq_profile)

# The moving bank, on its own: a signal on the target passes, one above it is pulled
# back by the ratio, one below it is never lifted, and the ceiling is a ceiling.
add_executable(aeq_stabilizer Tests/test_stabilizer.cpp)
target_include_directories(aeq_stabilizer PRIVATE Source)
set_target_properties(aeq_stabilizer PROPERTIES CXX_STANDARD 17)
add_test(NAME stabilizer_bank COMMAND aeq_stabilizer)

# ... and inside the real chain: not in the path while learning, inaudible on the take's
# own level, a 12 dB ring cut while the note under it is not, and never a leveller.
add_executable(aeq_stabilizer_chain Tests/test_integration_stabilizer.cpp)
target_include_directories(aeq_stabilizer_chain PRIVATE Source)
set_target_properties(aeq_stabilizer_chain PROPERTIES CXX_STANDARD 17)
add_test(NAME stabilizer_in_chain COMMAND aeq_stabilizer_chain)

# Is the audio path smooth?  The analysis used to run inside processBlock (an
# FFT-8192, a cepstrum and a pitch tracker, once every 2048 samples) and it allocated
# there on the first frame; the EQ rebuilt its whole cascade 4 times a second, which
# both allocated and zeroed every filter's memory.  In FL that is heard as stutter and
# clicks.  This measures all three: heap traffic on the audio thread, the worst block
# time against the buffer budget, and the largest sample step in the output.
add_executable(aeq_smooth Tests/test_smooth.cpp)
target_include_directories(aeq_smooth PRIVATE Source)
set_target_properties(aeq_smooth PROPERTIES CXX_STANDARD 17)
add_test(NAME audio_smoothness COMMAND aeq_smooth)

# The product, not the maths: with no editor open and nobody touching anything, does
# the plugin listen, decide and apply?  This drives the core exactly as the
# processor's 4 Hz timer does and asserts the decision is there.
# The dial's radial budget (Source/ui/KnobSpec.h): the scale has to be inside the box the
# slider gives it and outside the value ring.  A picture cannot be asserted; this can, and
# the 1.2.53 tick ring that ran past its box and crossed the ring is exactly this relation.
# The control shapes taken from the reference (Source/ui/Controls.h): the rocker's paddle
# inside its plate, the lamp outside it, the chosen-side pill inset inside its key, and the
# card header rule clear of the type above and below.  Same reason as the dials: a shape that
# is only ever looked at in a 7-minute screenshot gets shipped broken.
add_executable(aeq_controls Tests/test_controls.cpp)
target_include_directories(aeq_controls PRIVATE Source)
set_target_properties(aeq_controls PROPERTIES CXX_STANDARD 17)
add_test(NAME control_shapes COMMAND aeq_controls)

# The band card and the footer dial group as arithmetic (Source/ui/Layout.h).  The user's
# 7-band screenshot is the specification: "+3.4 dB Q 2.20" overprinted in a 150 px cell, and
# "100.0 dB" printed through the strength dial.  A fixed offset in a variable-width row is a
# class of bug, so it is checked for 1..8 bands at five window widths.
add_executable(aeq_layout Tests/test_layout.cpp)
target_include_directories(aeq_layout PRIVATE Source)
set_target_properties(aeq_layout PROPERTIES CXX_STANDARD 17)
add_test(NAME layout_no_overlap COMMAND aeq_layout)

# G127: which base direction a string is shaped in.  The plot's caption read "Boom Hz 285"
# in the 1.2.86 render because the Arabic funnel prefixed a Latin caption with a
# RIGHT-TO-LEFT MARK.  Source/ui/BidiBase.h is that rule without JUCE, so it is walked here.
add_executable(aeq_arabic Tests/test_arabic.cpp)
target_include_directories(aeq_arabic PRIVATE Source)
set_target_properties(aeq_arabic PROPERTIES CXX_STANDARD 17)
add_test(NAME bidi_base_direction COMMAND aeq_arabic)

# G110: who ends the pass, and the rule stated before it fires.  A behaviour gate, not a
# sentence gate: the cap is measured on the pass clock, a sealed pass stops counting, and the
# dial stops on its own setting.
add_executable(aeq_when_it_stops Tests/test_when_it_stops.cpp)
target_include_directories(aeq_when_it_stops PRIVATE Source)
set_target_properties(aeq_when_it_stops PROPERTIES CXX_STANDARD 17)
add_test(NAME scan_stop_rule COMMAND aeq_when_it_stops)

add_executable(aeq_dials Tests/test_dials.cpp)
target_include_directories(aeq_dials PRIVATE Source)
set_target_properties(aeq_dials PROPERTIES CXX_STANDARD 17)
add_test(NAME dial_geometry COMMAND aeq_dials)

add_executable(aeq_auto Tests/test_auto.cpp)
target_include_directories(aeq_auto PRIVATE Source)
set_target_properties(aeq_auto PROPERTIES CXX_STANDARD 17)
add_test(NAME automatic_by_default COMMAND aeq_auto)

# ---------------------------------------------------------------------------------------
# The 64 KB stack probe, and the test that was not in this file.
#
# Two things this target pair fixes, both found by the rewritten stack gate:
#
#   1. `Tests/test_live.cpp` was **not built by CMake at all**.  It had grown a
#      `aeq::RestoreCore core;` local - 628 KB, on the stack - and no build in CI compiled
#      the file, so nothing could catch it and nothing ran it either.  A test that is in the
#      tree but not in the build is a comment.  It is a target now, and a ctest.
#
#   2. `Tests/test_stack_small.cpp` runs the real audio callback on a thread with a 64 KB
#      stack.  The static gate reads frames the compiler emitted; this asks whether the path
#      actually survives the stack a host is allowed to give it.
# ---------------------------------------------------------------------------------------
add_executable(aeq_live Tests/test_live.cpp)
target_include_directories(aeq_live PRIVATE Source)
set_target_properties(aeq_live PROPERTIES CXX_STANDARD 17)
add_test(NAME drawn_picture_moves COMMAND aeq_live)

add_executable(aeq_stack_small Tests/test_stack_small.cpp)
target_include_directories(aeq_stack_small PRIVATE Source)
set_target_properties(aeq_stack_small PROPERTIES CXX_STANDARD 17)
find_package(Threads REQUIRED)
target_link_libraries(aeq_stack_small PRIVATE Threads::Threads)
add_test(NAME audio_path_on_64kb_stack COMMAND aeq_stack_small)

# 1.4.0: listen mode cannot reach a render, a project, or an automation lane.
# The four rules the user stated as hard requirements are asserted one at a time: off is
# bit-identical, delta is exactly wet - dry, a solo is that band's own biquad and not the
# whole chain, and the mode is reset by the processor on project open and on every prepare
# (which includes an offline render).
add_executable(aeq_listen Tests/test_listen.cpp)
target_include_directories(aeq_listen PRIVATE Source)
set_target_properties(aeq_listen PROPERTIES CXX_STANDARD 17)
add_test(NAME listen_mode COMMAND aeq_listen)

# The offline-render harness: the real processor, a real armed listen mode, and a render that
# must not contain it.  Separate from aeq_listen because it needs JUCE and the processor,
# and aeq_listen deliberately does not: one gate for the DSP rule, one for the host path.
juce_add_console_app(aeq_render PRODUCT_NAME "aeq_render")
target_sources(aeq_render PRIVATE
    Tests/test_render.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/ArabicText.cpp)
target_include_directories(aeq_render PRIVATE Source)
if (MSVC)
    target_compile_options(aeq_render PRIVATE /utf-8)
endif()
target_compile_definitions(aeq_render PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1 JUCE_STANDALONE_APPLICATION=1
    JUCE_MODAL_LOOPS_PERMITTED=0)
target_link_libraries(aeq_render PRIVATE
    GeddoAEQFonts
    juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    juce::juce_gui_basics juce::juce_gui_extra
    juce::juce_recommended_config_flags)
add_test(NAME offline_render COMMAND aeq_render)
