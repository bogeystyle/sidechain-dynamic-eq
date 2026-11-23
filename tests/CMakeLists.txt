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
               dyn_engine_invariance_test.cpp dyn_engine_robust_test.cpp)
target_include_directories(sdeq_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sdeq_tests PRIVATE sdeq_dsp Catch2::Catch2WithMain)

# PRE_TEST discovers tests when ctest runs, not at build time, so it also
# works for unsigned binaries on Apple Silicon.
catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)

# Shell test for the version bump script (runs on temp fixtures, not VERSION).
add_test(NAME bump_version COMMAND bash "${PROJECT_SOURCE_DIR}/tests/scripts/bump_version_test.sh")
