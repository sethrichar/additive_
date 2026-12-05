# additive_render — offline CLI: loads the processor, plays notes / a MIDI file, writes WAV + analysis JSON.
juce_add_console_app(additive_render PRODUCT_NAME "additive_render")
target_sources(additive_render PRIVATE Render.cpp)
target_link_libraries(additive_render PRIVATE
  additive_            # plugin shared code (processor + parameters)
  additive_analysis
  juce::juce_audio_formats
  juce::juce_recommended_config_flags
  juce::juce_recommended_warning_flags)
set_target_properties(additive_render PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
