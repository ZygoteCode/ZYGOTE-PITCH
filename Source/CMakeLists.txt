# ------------------------------------------------------------------------------
#  Shared plugin code
#  An INTERFACE library holding the processor, editor, parameter and preset sources, so that the
#  plugin target, the integration tests and the UI snapshot tool compile exactly the same code.
# ------------------------------------------------------------------------------
add_library(zpitch_plugin_shared INTERFACE)

# Factory presets are embedded in the binary so the plugin never depends on installed files.
file(GLOB_RECURSE ZPITCH_FACTORY_PRESET_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/Presets/Factory/*.json")
if (ZPITCH_FACTORY_PRESET_FILES)
    juce_add_binary_data(zpitch_factory_presets
        HEADER_NAME ZPitchFactoryPresets.h
        NAMESPACE ZPitchFactoryPresets
        SOURCES ${ZPITCH_FACTORY_PRESET_FILES})
    set_target_properties(zpitch_factory_presets PROPERTIES FOLDER "ZYGOTE")
    target_link_libraries(zpitch_plugin_shared INTERFACE zpitch_factory_presets)
endif()

target_sources(zpitch_plugin_shared INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/PluginProcessor/PluginProcessor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PluginEditor/PluginEditor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assistant/VoiceAssistant.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assistant/VoiceProfile.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Parameters/ParameterLayout.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Presets/PresetManager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/PresetBar.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/ZygoteLookAndFeel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Meters.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Controls.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Displays.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/AssistantPanel.cpp"
)

target_include_directories(zpitch_plugin_shared INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")

target_compile_definitions(zpitch_plugin_shared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    ZYGOTE_VERSION_STRING="${PROJECT_VERSION}"
)

target_link_libraries(zpitch_plugin_shared INTERFACE
    zpitch_dsp
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ------------------------------------------------------------------------------
#  Plugin target
# ------------------------------------------------------------------------------
juce_add_plugin(ZygotePitch
    COMPANY_NAME                "ZygoteCode"
    COMPANY_WEBSITE             "https://github.com/ZygoteCode/ZYGOTE-PITCH"
    BUNDLE_ID                   "com.zygotecode.zygotepitch"
    PLUGIN_MANUFACTURER_CODE    Zygt
    PLUGIN_CODE                 ZgPh
    PRODUCT_NAME                "ZYGOTE PITCH"
    PLUGIN_NAME                 "ZYGOTE PITCH"
    DESCRIPTION                 "Pitch and formant processor"
    VERSION                     "${PROJECT_VERSION}"
    FORMATS                     VST3 Standalone
    VST3_CATEGORIES             Fx "Pitch Shift"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${ZYGOTE_COPY_PLUGIN}
    VST3_AUTO_MANIFEST          TRUE
)

target_link_libraries(ZygotePitch PRIVATE zpitch_plugin_shared)
set_target_properties(ZygotePitch PROPERTIES FOLDER "ZYGOTE")
