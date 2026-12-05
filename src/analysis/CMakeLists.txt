# additive_analysis — offline measurement helpers (FFT, THD, peak/RMS/DC). No JUCE.
add_library(additive_analysis STATIC Analysis.cpp)
target_include_directories(additive_analysis PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(additive_analysis PUBLIC cxx_std_20)
target_compile_options(additive_analysis PRIVATE
  $<$<CXX_COMPILER_ID:AppleClang,Clang,GNU>:-Wall -Wextra -Wshadow>)
