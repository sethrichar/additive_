# additive_bench — framework-free CPU benchmark of the pure Synth (SPEC §17 target).
add_executable(additive_bench Bench.cpp)
target_link_libraries(additive_bench PRIVATE additive_dsp)
target_compile_features(additive_bench PRIVATE cxx_std_20)
set_target_properties(additive_bench PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
