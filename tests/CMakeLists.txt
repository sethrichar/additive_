# Engine tests: pure C++ (dsp + analysis + console). No JUCE.
add_executable(additive_engine_tests
  test_analysis.cpp
  test_oscillators.cpp
  test_voices.cpp
  test_envelope.cpp
  test_oversampler.cpp
  test_matrix.cpp
  test_types.cpp
  test_filters.cpp
  test_feedback.cpp
  test_modulation.cpp
  test_master.cpp
  test_fx.cpp
  test_robustness.cpp
)
target_link_libraries(additive_engine_tests PRIVATE additive_dsp additive_analysis console Catch2::Catch2WithMain)
catch_discover_tests(additive_engine_tests TEST_PREFIX "engine.")

# Plugin tests: link the JUCE shared code so the processor itself can be exercised headlessly.
if(ADDITIVE_BUILD_PLUGIN)
  add_executable(additive_plugin_tests test_plugin.cpp)
  target_link_libraries(additive_plugin_tests PRIVATE additive_ additive_analysis Catch2::Catch2WithMain)
  catch_discover_tests(additive_plugin_tests TEST_PREFIX "plugin.")
endif()
