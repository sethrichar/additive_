# additive_presetlevel — measures every factory preset's loudness (C2/C3/C4/chord) and, with --write, levels output_gain.
juce_add_console_app(additive_presetlevel PRODUCT_NAME "additive_presetlevel")
target_sources(additive_presetlevel PRIVATE PresetLevel.cpp)
target_link_libraries(additive_presetlevel PRIVATE additive_ juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
set_target_properties(additive_presetlevel PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
