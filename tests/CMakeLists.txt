CPMAddPackage("gh:catchorg/Catch2@3.16.1")

# include(Catch) lives in Catch2's extras directory, which FetchContent/CPM
# does not put on the module path for us.
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")
include(Catch)

add_executable(sdeq_tests smoke_test.cpp layout_rules_test.cpp monitor_mix_test.cpp
               svf_oracle_test.cpp svf_design_test.cpp svf_response_test.cpp
               svf_eq_response_test.cpp svf_robust_test.cpp svf_modulation_test.cpp
               dyn_band_test.cpp dyn_gain_computer_test.cpp dyn_ballistics_test.cpp
               dyn_detector_test.cpp dyn_band_dynamics_test.cpp dyn_engine_test.cpp
               dyn_engine_invariance_test.cpp dyn_engine_robust_test.cpp
               dyn_band_fade_test.cpp dyn_engine_keypresence_test.cpp
               param_map_test.cpp smoothing_test.cpp curve_model_test.cpp value_format_test.cpp knob_scale_test.cpp)
target_include_directories(sdeq_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sdeq_tests PRIVATE sdeq_dsp Catch2::Catch2WithMain)

# PRE_TEST discovers tests when ctest runs, not at build time, so it also
# works for unsigned binaries on Apple Silicon.
catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)

# Processor tests: JUCE-facing, so a separate executable (sdeq_tests stays framework-free).
# Builds the plugin's own sources directly (test-linkage option B). Linking the SidechainEQ
# shared-code target instead (option A) does not work: JUCE links its modules PRIVATE to that
# target, so a consumer gets no JUCE include paths.
add_executable(sdeq_plugin_tests ${SDEQ_PLUGIN_SOURCES} plugin_tracer_test.cpp plugin_host_props_test.cpp
               plugin_params_golden_test.cpp plugin_state_test.cpp
               plugin_smoothing_test.cpp plugin_bypass_gain_test.cpp
               plugin_layout_matrix_test.cpp plugin_nokey_test.cpp plugin_keyprobe_test.cpp plugin_editor_test.cpp)
# The allocation-counting executable replaces global operator new, so it is separate and shares
# only the plugin sources (same linkage option B).
add_executable(sdeq_rt_tests ${SDEQ_PLUGIN_SOURCES} alloc_counter.cpp plugin_rt_safety_test.cpp)

foreach(plugin_test_target sdeq_plugin_tests sdeq_rt_tests)
    target_include_directories(${plugin_test_target} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_definitions(${plugin_test_target} PRIVATE
        SDEQ_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/tests/golden"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=0
        "JucePlugin_Name=\"Sidechain Dynamic EQ\""
        "JucePlugin_VersionString=\"test\""  # fixed, so a version bump does not rebuild JUCE for the tests
        SDEQ_SIDECHAIN_DEFAULT_ON=$<BOOL:${SDEQ_SIDECHAIN_DEFAULT_ON}>)
    target_link_libraries(${plugin_test_target} PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        sdeq_dsp
        Catch2::Catch2WithMain)
endforeach()
catch_discover_tests(sdeq_plugin_tests DISCOVERY_MODE PRE_TEST)
catch_discover_tests(sdeq_rt_tests DISCOVERY_MODE PRE_TEST)

# Shell test for the version bump script (runs on temp fixtures, not VERSION).
add_test(NAME bump_version COMMAND bash "${PROJECT_SOURCE_DIR}/tests/scripts/bump_version_test.sh")
