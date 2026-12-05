# console — reusable preamp/EQ channel module. Plain C++20, no synth or JUCE dependencies.
add_library(console STATIC Console.cpp)
target_include_directories(console PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(console PUBLIC cxx_std_20)
target_compile_options(console PRIVATE
  $<$<CXX_COMPILER_ID:AppleClang,Clang,GNU>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>
  $<$<CONFIG:Release>:-O3>
)

# Module tests: link only the module (+ the repo's analysis helpers for FFT/THD), never the synth.
if(ADDITIVE_BUILD_TESTS AND TARGET Catch2::Catch2WithMain)
  add_executable(console_tests tests/test_console.cpp)
  target_link_libraries(console_tests PRIVATE console additive_analysis Catch2::Catch2WithMain)
  catch_discover_tests(console_tests TEST_PREFIX "console.")
endif()
