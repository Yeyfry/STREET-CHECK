cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")   # antes de project()
project(StreetCheck VERSION 1.0.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # sin depender de VC++ Redistributable
option(STREET_BUILD_TESTS "Compila las pruebas de audio" ON)

# JUCE se descarga solo durante la configuración e incluye los SDK de VST3 y AAX: no hay que instalar nada a mano.
# Para usar una copia local: -DFETCHCONTENT_SOURCE_DIR_JUCE=/ruta/a/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.12
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(StreetAssets SOURCES
    Resources/bg_a.jpg Resources/bg_b.jpg
    Resources/dev0.jpg Resources/dev1.jpg Resources/dev2.jpg Resources/dev3.jpg Resources/dev4.jpg Resources/dev5.jpg Resources/dev6.jpg
    Resources/StreetPanel-Regular.ttf Resources/StreetPanel-Medium.ttf Resources/StreetPanel-Bold.ttf)

if(APPLE)
    set(STREET_FORMATS VST3 AU AAX)
elseif(WIN32)
    set(STREET_FORMATS VST3 AAX)
else()
    set(STREET_FORMATS VST3)
endif()

juce_add_plugin(StreetCheck
    PRODUCT_NAME                "STREET CHECK"
    COMPANY_NAME                "The Headquarters"
    BUNDLE_ID                   com.theheadquarters.streetcheck
    PLUGIN_MANUFACTURER_CODE    Thhq
    PLUGIN_CODE                 Stck
    DESCRIPTION                 "Simulador de equipos de escucha y analizador de traduccion"
    FORMATS                     ${STREET_FORMATS}
    VST3_CATEGORIES             Fx Analyzer Mastering
    AU_MAIN_TYPE                kAudioUnitType_Effect
    AAX_IDENTIFIER              com.theheadquarters.streetcheck
    AAX_CATEGORY                AAX_ePlugInCategory_SoundField
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE)

set(STREET_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Presets.cpp
    Source/dsp/Tone.cpp
    Source/dsp/Devices.cpp
    Source/dsp/Engine.cpp
    Source/dsp/Analyzer.cpp
    Source/gui/Skin.cpp
    Source/gui/Controls.cpp
    Source/gui/Screens.cpp)

target_sources(StreetCheck PRIVATE ${STREET_SOURCES})
target_include_directories(StreetCheck PRIVATE Source)
target_compile_definitions(StreetCheck PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(StreetCheck
    PRIVATE
        StreetAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(STREET_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(StreetCheckTests PRODUCT_NAME "StreetCheckTests")
    target_sources(StreetCheckTests PRIVATE Tests/Tests.cpp ${STREET_SOURCES})
    target_include_directories(StreetCheckTests PRIVATE Source)
    target_compile_definitions(StreetCheckTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="STREET CHECK" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(StreetCheckTests PRIVATE
        StreetAssets juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
    add_test(NAME dsp COMMAND StreetCheckTests)
endif()
