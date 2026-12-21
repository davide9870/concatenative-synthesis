# Font dell'interfaccia: Inter (SIL OFL 1.1) con cifre tabulari, vedi resources/fonts/Inter-LICENSE.txt.
juce_add_binary_data(cs_ui_fonts
    NAMESPACE BinaryData
    HEADER_NAME BinaryData.h
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/InterTab-Regular.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/InterTab-Bold.ttf)
set_target_properties(cs_ui_fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Codice condiviso fra plugin, CLI e test (compilato in ciascun target, come in Pamplejuce).
add_library(cs_plugin_shared INTERFACE)
target_sources(cs_plugin_shared INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ParameterLayout.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/PluginEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/UiTheme.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/UiFormat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/Widgets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/UiCommands.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/Views.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/CorpusViews.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/Sections.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/SpeakerSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/CorpusManager.cpp
)
target_include_directories(cs_plugin_shared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(cs_plugin_shared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)
target_link_libraries(cs_plugin_shared INTERFACE
    cs_core
    cs_ui_fonts
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

juce_add_plugin(ConcatenativeSynthesis
    PRODUCT_NAME "Concatenative Synthesis"
    COMPANY_NAME "davide9870"
    BUNDLE_ID "com.davide9870.concatenativesynthesis"
    PLUGIN_MANUFACTURER_CODE Dv98
    PLUGIN_CODE CnSy
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Spatial
    COPY_PLUGIN_AFTER_BUILD ${CS_COPY_PLUGIN_AFTER_BUILD}
)
target_link_libraries(ConcatenativeSynthesis PRIVATE cs_plugin_shared)
