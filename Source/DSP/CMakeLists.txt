# zpitch_dsp: every piece of signal processing lives here, independent of JUCE and of any GUI.
# The plugin, the offline tools and the tests all link this one library.

add_library(zpitch_dsp STATIC
    Core/Fft.cpp
    Core/DspInfo.cpp
    Analysis/PitchTracker.cpp
    Analysis/SpectralEnvelope.cpp
    Analysis/SourceTracker.cpp
    Engines/PsolaShifter.cpp
    Engines/SpectralShifter.cpp
    Assist/TasteTest.cpp
    Voice/VoiceModel.cpp
    ZIPTA/FormantProcessor.cpp
    ZIPTA/ZiptaParameters.cpp
    ZIPTA/ZiptaProcessor.cpp
    ZIPTA/VoiceTake.cpp
)

target_include_directories(zpitch_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(zpitch_dsp PUBLIC cxx_std_20)
zygote_apply_compiler_options(zpitch_dsp)
# The DSP version is the project version (CMakeLists.txt), so the two can never drift apart.
set_source_files_properties(Core/DspInfo.cpp PROPERTIES COMPILE_DEFINITIONS "ZPITCH_DSP_VERSION=\"${PROJECT_VERSION}\"")
set_target_properties(zpitch_dsp PROPERTIES FOLDER "ZYGOTE")
