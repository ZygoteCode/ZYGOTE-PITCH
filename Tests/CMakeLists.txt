include(Catch)

# ------------------------------------------------------------------------------
#  DSP tests: unit, accuracy, stability and real-time tests of the JUCE-independent library
# ------------------------------------------------------------------------------
add_executable(zpitch_tests
    Support/AllocationCounter.cpp
    Unit/CoreTests.cpp
    Unit/AnalysisTests.cpp
    Unit/EngineTests.cpp
    Unit/ZiptaTests.cpp
    Unit/VoiceTests.cpp
)
target_include_directories(zpitch_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zpitch_tests PRIVATE zpitch_dsp Catch2::Catch2WithMain)
zygote_apply_compiler_options(zpitch_tests)
set_target_properties(zpitch_tests PROPERTIES FOLDER "ZYGOTE/Tests")
catch_discover_tests(zpitch_tests DISCOVERY_MODE PRE_TEST)

if (ZYGOTE_BUILD_PLUGIN AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Integration/PluginTests.cpp")
    add_executable(zpitch_plugin_tests
        Integration/PluginTests.cpp
        Integration/PresetTests.cpp
        Integration/AssistantTests.cpp
    )
    target_include_directories(zpitch_plugin_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(zpitch_plugin_tests PRIVATE zpitch_plugin_shared Catch2::Catch2WithMain)
    set_target_properties(zpitch_plugin_tests PROPERTIES FOLDER "ZYGOTE/Tests")
    catch_discover_tests(zpitch_plugin_tests DISCOVERY_MODE PRE_TEST)

    # Real VST3 hosting of the built bundle (JUCE's VST3 host implementation).
    add_executable(zpitch_vst3_host_tests Integration/Vst3HostTests.cpp)
    target_compile_definitions(zpitch_vst3_host_tests PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0
        ZYGOTE_VST3_PATH="${CMAKE_BINARY_DIR}/Source/ZygotePitch_artefacts/$<CONFIG>/VST3/ZYGOTE PITCH.vst3"
        ZYGOTE_EXPECTED_VERSION="${PROJECT_VERSION}")
    target_link_libraries(zpitch_vst3_host_tests PRIVATE
        juce::juce_audio_processors juce::juce_recommended_config_flags Catch2::Catch2WithMain)
    add_dependencies(zpitch_vst3_host_tests ZygotePitch_VST3)
    set_target_properties(zpitch_vst3_host_tests PROPERTIES FOLDER "ZYGOTE/Tests")
    catch_discover_tests(zpitch_vst3_host_tests DISCOVERY_MODE PRE_TEST)
endif()
