# additive_uishot — opens the editor headlessly and saves PNG screenshots at 100 % and 200 % (M12 acceptance).
juce_add_console_app(additive_uishot PRODUCT_NAME "additive_uishot")
target_sources(additive_uishot PRIVATE UiShot.cpp)
target_link_libraries(additive_uishot PRIVATE additive_ juce::juce_gui_basics juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
set_target_properties(additive_uishot PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
