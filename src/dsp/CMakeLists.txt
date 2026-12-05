# additive_dsp — framework-independent DSP core. Zero JUCE includes allowed here.
add_library(additive_dsp STATIC
  Synth.cpp
  Voice.cpp
  Wavetable.cpp
  Oversampler.cpp
  Shapers.cpp
  Matrix.cpp
  Filters.cpp
  Modulation.cpp
  Master.cpp
  Effects.cpp
)
target_include_directories(additive_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(additive_dsp PUBLIC console)   # Console distortion type uses the console preamp
target_compile_features(additive_dsp PUBLIC cxx_std_20)
target_compile_options(additive_dsp PRIVATE
  $<$<CXX_COMPILER_ID:AppleClang,Clang,GNU>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>
  $<$<CONFIG:Release>:-O3 -ffast-math -fno-finite-math-only>
)
