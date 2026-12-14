cmake_minimum_required(VERSION 3.22)
project(OldSchoolBox VERSION 0.9.8)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link the MSVC runtime statically so the Windows binaries start on machines
# without the Visual C++ Redistributable (no MSVCP140/VCRUNTIME140 imports).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(OSB_COPY_PLUGIN "Copy built plugins to local user plugin folders" ON)
if(APPLE)
    set(OSB_PLUGIN_FORMATS VST3 AU Standalone)
else()
    set(OSB_PLUGIN_FORMATS VST3 Standalone)
endif()

add_subdirectory(JUCE)

juce_add_plugin(OldSchoolBox
    COMPANY_NAME "Fabrizio Salmi"
    BUNDLE_ID "com.fabriziosalmi.oldschoolbox"
    PLUGIN_MANUFACTURER_CODE Fblb
    PLUGIN_CODE Osb0
    FORMATS ${OSB_PLUGIN_FORMATS}
    PRODUCT_NAME "OldSchoolBox"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${OSB_COPY_PLUGIN}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon_512.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon_128.png"
)

target_sources(OldSchoolBox PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)

target_include_directories(OldSchoolBox PRIVATE src)

target_compile_definitions(OldSchoolBox PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
)

juce_generate_juce_header(OldSchoolBox)

juce_add_binary_data(OldSchoolBoxAssets
    SOURCES
        assets/space_invaders_logo.png
)

target_link_libraries(OldSchoolBox PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

add_executable(acid303_probe tests/acid303_probe.cpp)
target_include_directories(acid303_probe PRIVATE src)
target_compile_features(acid303_probe PRIVATE cxx_std_17)

add_executable(kick_probe tests/kick_probe.cpp)
target_include_directories(kick_probe PRIVATE src)
target_compile_features(kick_probe PRIVATE cxx_std_17)

add_executable(hats_probe tests/hats_probe.cpp)
target_include_directories(hats_probe PRIVATE src)
target_compile_features(hats_probe PRIVATE cxx_std_17)

add_executable(aa_probe tests/aa_probe.cpp)
target_include_directories(aa_probe PRIVATE src tests)
target_compile_features(aa_probe PRIVATE cxx_std_17)

# A/B fidelity probe vs real 303 reference WAVs (references/ is gitignored;
# the probe no-ops gracefully if the samples aren't present).
add_executable(ref303_probe tests/ref303_probe.cpp)
target_include_directories(ref303_probe PRIVATE src tests)
target_compile_features(ref303_probe PRIVATE cxx_std_17)

add_executable(master_output_probe tests/master_output_probe.cpp)
target_include_directories(master_output_probe PRIVATE src tests)
target_compile_features(master_output_probe PRIVATE cxx_std_17)

foreach(probe acid303_probe kick_probe hats_probe aa_probe ref303_probe master_output_probe)
    target_compile_definitions(${probe} PRIVATE _USE_MATH_DEFINES NOMINMAX)
endforeach()

add_executable(state_probe
    tests/state_probe.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(state_probe PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(state_probe PRIVATE cxx_std_17)
target_compile_definitions(state_probe PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(state_probe PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(state_probe OldSchoolBox)

add_executable(toggle_click_probe
    tests/toggle_click_probe.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(toggle_click_probe PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(toggle_click_probe PRIVATE cxx_std_17)
target_compile_definitions(toggle_click_probe PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(toggle_click_probe PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(toggle_click_probe OldSchoolBox)
add_executable(live_timing_probe
    tests/live_timing_probe.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(live_timing_probe PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(live_timing_probe PRIVATE cxx_std_17)
target_compile_definitions(live_timing_probe PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(live_timing_probe PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(live_timing_probe OldSchoolBox)

add_executable(perf_bench
    tests/perf_bench.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(perf_bench PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(perf_bench PRIVATE cxx_std_17)
target_compile_definitions(perf_bench PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(perf_bench PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(perf_bench OldSchoolBox)

add_executable(quality_audit_probe
    tests/quality_audit_probe.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(quality_audit_probe PRIVATE src tests ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(quality_audit_probe PRIVATE cxx_std_17)
target_compile_definitions(quality_audit_probe PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(quality_audit_probe PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(quality_audit_probe OldSchoolBox)

add_executable(p0_quality_probe
    tests/p0_quality_probe.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(p0_quality_probe PRIVATE src tests ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(p0_quality_probe PRIVATE cxx_std_17)
target_compile_definitions(p0_quality_probe PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(p0_quality_probe PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(p0_quality_probe OldSchoolBox)

# Offline render of the website demo (docs/audio) with the real engine
add_executable(render_demo
    tools/render_demo.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/StepGrid.cpp
    src/ui/ProHudOverlay.cpp
    src/core/ParamLayout.cpp
    src/core/VoiceBank.cpp
)
target_include_directories(render_demo PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/OldSchoolBox_artefacts/JuceLibraryCode)
target_compile_features(render_demo PRIVATE cxx_std_17)
target_compile_definitions(render_demo PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_OGGVORBIS=0
    _USE_MATH_DEFINES
    NOMINMAX
    JucePlugin_Name="OldSchoolBox"
)
target_link_libraries(render_demo PRIVATE
    OldSchoolBoxAssets
    juce::juce_audio_utils
    juce::juce_dsp
)
add_dependencies(render_demo OldSchoolBox)

if(APPLE)
    add_library(malloc_count SHARED tests/tools/malloc_count.c)
    set_target_properties(malloc_count PROPERTIES C_STANDARD 11)
endif()
