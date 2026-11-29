cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

project(PluginCompare VERSION 1.0.0)

if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_gui_app(PluginCompare
    PRODUCT_NAME   "Plugin Compare"
    COMPANY_NAME   "Herigama Audio"
    BUNDLE_ID      "com.herigama.plugincompare"
    VERSION        1.0.0
    MICROPHONE_PERMISSION_ENABLED FALSE)

juce_add_binary_data(PluginCompareAssets SOURCES Assets/backdrop.jpg)

target_sources(PluginCompare PRIVATE Source/Main.cpp Source/UI/MainComponent.cpp Source/Core/Analysis.cpp)
target_compile_features(PluginCompare PRIVATE cxx_std_17)
target_compile_definitions(PluginCompare PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PluginCompare,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PluginCompare,JUCE_VERSION>"
    JUCE_PLUGINHOST_AU=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LADSPA=0 JUCE_PLUGINHOST_LV2=0
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
if(UNIX AND NOT APPLE)
    target_compile_definitions(PluginCompare PRIVATE JUCE_JACK=0 JUCE_ALSA=0 JUCE_USE_XINPUT=0 JUCE_USE_XINERAMA=0 JUCE_USE_XRANDR=0 JUCE_USE_XCURSOR=0 JUCE_USE_XRENDER=0)
endif()
target_link_libraries(PluginCompare PRIVATE
    PluginCompareAssets juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
