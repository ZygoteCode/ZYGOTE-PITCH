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
    )
    target_include_directories(zpitch_plugin_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(zpitch_plugin_tests PRIVATE zpitch_plugin_shared Catch2::Catch2WithMain)
    set_target_properties(zpitch_plugin_tests PROPERTIES FOLDER "ZYGOTE/Tests")
    catch_discover_tests(zpitch_plugin_tests DISCOVERY_MODE PRE_TEST)
endif()
