# zpitch_render: offline renderer driven by the Python validation suite (Analysis/Python).
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/RenderTool/Main.cpp")
    add_executable(zpitch_render RenderTool/Main.cpp RenderTool/WavFile.cpp)
    target_link_libraries(zpitch_render PRIVATE zpitch_dsp)
    zygote_apply_compiler_options(zpitch_render)
    set_target_properties(zpitch_render PROPERTIES FOLDER "ZYGOTE")
endif()

# zpitch_analyze: per-hop pitch-tracker output of a WAV file as CSV (detector analysis on recordings).
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/AnalyzeTool/Main.cpp")
    add_executable(zpitch_analyze AnalyzeTool/Main.cpp RenderTool/WavFile.cpp)
    target_include_directories(zpitch_analyze PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/RenderTool")
    target_link_libraries(zpitch_analyze PRIVATE zpitch_dsp)
    zygote_apply_compiler_options(zpitch_analyze)
    set_target_properties(zpitch_analyze PROPERTIES FOLDER "ZYGOTE")
endif()

# zpitch_trackbench: tracker estimates for many recordings at once (comparison with reference pitch).
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/TrackBench/Main.cpp")
    add_executable(zpitch_trackbench TrackBench/Main.cpp RenderTool/WavFile.cpp)
    target_include_directories(zpitch_trackbench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/RenderTool")
    target_link_libraries(zpitch_trackbench PRIVATE zpitch_dsp)
    zygote_apply_compiler_options(zpitch_trackbench)
    set_target_properties(zpitch_trackbench PROPERTIES FOLDER "ZYGOTE")
endif()

# zpitch_harmonics: levels of the harmonics the engine reads in many recordings (data of the voice model).
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/HarmonicsTool/Main.cpp")
    add_executable(zpitch_harmonics HarmonicsTool/Main.cpp RenderTool/WavFile.cpp)
    target_include_directories(zpitch_harmonics PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/RenderTool")
    target_link_libraries(zpitch_harmonics PRIVATE zpitch_dsp)
    zygote_apply_compiler_options(zpitch_harmonics)
    set_target_properties(zpitch_harmonics PROPERTIES FOLDER "ZYGOTE")
endif()

# zpitch_perf: CPU cost of the DSP engine per quality mode and sample rate.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/PerfTool/Main.cpp")
    add_executable(zpitch_perf PerfTool/Main.cpp)
    target_link_libraries(zpitch_perf PRIVATE zpitch_dsp)
    zygote_apply_compiler_options(zpitch_perf)
    set_target_properties(zpitch_perf PROPERTIES FOLDER "ZYGOTE")
endif()

# zpitch_ui_snapshot: renders the editor off-screen to a PNG (UI review without a host).
if (ZYGOTE_BUILD_PLUGIN AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/UISnapshot/Main.cpp")
    add_executable(zpitch_ui_snapshot UISnapshot/Main.cpp)
    target_link_libraries(zpitch_ui_snapshot PRIVATE zpitch_plugin_shared)
    set_target_properties(zpitch_ui_snapshot PROPERTIES FOLDER "ZYGOTE")
endif()
