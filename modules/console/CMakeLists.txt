# console — reusable preamp/EQ channel module. Plain C++20, no synth or JUCE dependencies.
add_library(console STATIC Console.cpp)
target_include_directories(console PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(console PUBLIC cxx_std_20)
