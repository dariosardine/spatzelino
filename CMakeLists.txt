cmake_minimum_required(VERSION 3.25)
project(Spatzelino VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if (MSVC)
    add_compile_options(/utf-8 /MP)
    # debug data for every release build, so that a crash can be read later
    add_compile_options($<$<CONFIG:Release>:/Z7>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()

# Fixed version (newest release on 28.12.2026). Change it only on purpose, see docs/ENTSCHEIDUNGEN.md
set(SPATZELINO_JUCE_COMMIT ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a) # 9.0.7
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${SPATZELINO_JUCE_COMMIT}
    PATCH_COMMAND ${CMAKE_COMMAND} -DJUCE_DIR=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchJuce.cmake)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(SpatzelinoResources SOURCES
    resources/Fonts/Inter-Regular.ttf resources/Fonts/Inter-SemiBold.ttf resources/Fonts/Inter-Bold.ttf)

# shared settings of every Spatzelino target
add_library(spatzelino_basis INTERFACE)
target_compile_definitions(spatzelino_basis INTERFACE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_include_directories(spatzelino_basis INTERFACE libs)
target_sources(spatzelino_basis INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/fundament/Verzeichnis.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/fundament/HostDaten.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/fundament/Spurdaten.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/klangkern/Pegelmessung.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/klangkern/Fahrt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/oberflaeche/Look.cpp)
set(SPATZELINO_MESSEN)
foreach(q libs/messkern/Rechnen libs/messkern/Messwerk libs/messkern/Auswertung libs/messkern/Mischung plugins/messen/MessProzessor plugins/messen/MessFenster plugins/messen/Anzeigen plugins/messen/AnzeigenMehr plugins/messen/Bericht plugins/messen/Analyse plugins/messen/Gesamtbild plugins/messen/AacProbe)
    list(APPEND SPATZELINO_MESSEN ${CMAKE_CURRENT_SOURCE_DIR}/${q}.cpp)
endforeach()
set(SPATZELINO_STAGE)
foreach(q libs/klangkern/Faltung plugins/stage/PluginProcessor plugins/stage/PluginEditor plugins/stage/StageTemplates plugins/stage/SharedStage plugins/stage/CrossProcess plugins/stage/RoomModel plugins/stage/SetupAssistant plugins/stage/InstrumentDb plugins/stage/AutoSetup plugins/stage/StageVerbund plugins/stage/VerbundSeite libs/klangkern/Raumklang libs/messkern/Rechnen)
    list(APPEND SPATZELINO_STAGE ${CMAKE_CURRENT_SOURCE_DIR}/${q}.cpp)
endforeach()
set(SPATZELINO_DYNAMIK)
foreach(q libs/dynamikkern/Werte libs/dynamikkern/Kompressor libs/dynamikkern/Stimme libs/dynamikkern/Faerbung libs/dynamikkern/Kette libs/dynamikkern/Karte libs/messkern/Rechnen plugins/dynamik/DynProzessor plugins/dynamik/DynLernen plugins/dynamik/DynLernseite plugins/dynamik/DynBedienfeld plugins/dynamik/DynTeile plugins/dynamik/Vorlagen)
    list(APPEND SPATZELINO_DYNAMIK ${CMAKE_CURRENT_SOURCE_DIR}/${q}.cpp)
endforeach()
if (WIN32)
    target_link_libraries(spatzelino_basis INTERFACE mfuuid ole32)      # AAC test in Messen
endif()
target_link_libraries(spatzelino_basis INTERFACE SpatzelinoResources juce::juce_audio_utils juce::juce_dsp)

add_subdirectory(plugins/testplugin)
option(SPATZELINO_PROTOTYP "Build the stage 0 test plugin of Dynamik" OFF)
if (SPATZELINO_PROTOTYP)
    add_subdirectory(plugins/prototyp)
endif()
add_subdirectory(plugins/level)
add_subdirectory(plugins/dynamik)
add_subdirectory(plugins/messen)
add_subdirectory(plugins/stage)

option(SPATZELINO_TESTS "Build the offline tests" OFF)
if (SPATZELINO_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
