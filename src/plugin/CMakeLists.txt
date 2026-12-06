# JUCE wrapper around the pure DSP core.
juce_add_plugin(additive_
  PRODUCT_NAME                "additive_"
  COMPANY_NAME                "Richardson Media Solutions"
  COMPANY_WEBSITE             "https://richardsonmediasolutions.com"
  BUNDLE_ID                   "com.richardsonmediasolutions.additive"
  PLUGIN_MANUFACTURER_CODE    Rmsl
  PLUGIN_CODE                 Adt1
  FORMATS                     VST3 AU Standalone
  IS_SYNTH                    TRUE
  NEEDS_MIDI_INPUT            TRUE
  NEEDS_MIDI_OUTPUT           FALSE
  IS_MIDI_EFFECT              FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD     TRUE
  AU_MAIN_TYPE                kAudioUnitType_MusicDevice
  VST3_CATEGORIES             Instrument Synth
  VST3_AUTO_MANIFEST          FALSE
  HARDENED_RUNTIME_ENABLED    TRUE
  MICROPHONE_PERMISSION_ENABLED TRUE
)

target_sources(additive_ PRIVATE
  PluginProcessor.cpp
  Parameters.cpp
  Presets.cpp
  ../ui/PluginEditor.cpp
  ../ui/Knob.cpp
  ../ui/ModAssign.cpp
  ../ui/VSlider.cpp
  ../ui/WavePreview.cpp
  ../ui/Scope.cpp
  ../ui/Panel.cpp
  ../ui/HarmonicDisplay.cpp
  ../ui/ModMatrixPanel.cpp
  ../ui/PresetBar.cpp
)

target_include_directories(additive_ PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

# Factory presets embedded as resources (presets/factory/*.json). Re-run cmake after adding a preset.
file(GLOB ADDITIVE_PRESET_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/presets/factory/*.json)
juce_add_binary_data(additive_presets_data SOURCES ${ADDITIVE_PRESET_FILES} NAMESPACE PresetData HEADER_NAME PresetData.h)
set_target_properties(additive_presets_data PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(additive_ PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0
  JUCE_STRICT_REFCOUNTEDPOINTER=1
)

target_link_libraries(additive_
  PUBLIC
    additive_presets_data
    additive_dsp
    console
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
