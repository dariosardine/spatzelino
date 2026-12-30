juce_add_console_app(SpatzelinoTests PRODUCT_NAME "SpatzelinoTests")
target_sources(SpatzelinoTests PRIVATE Tests.cpp
    ../plugins/testplugin/Prozessor.cpp ../plugins/testplugin/Bedienfeld.cpp ../plugins/testplugin/Bericht.cpp)
target_include_directories(SpatzelinoTests PRIVATE ../plugins/testplugin)
target_compile_definitions(SpatzelinoTests PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="Spatzelino Testplugin" JucePlugin_VersionString="0.1.0")
target_link_libraries(SpatzelinoTests PRIVATE spatzelino_basis juce::juce_recommended_config_flags)

juce_add_console_app(LevelTests PRODUCT_NAME "LevelTests")
target_sources(LevelTests PRIVATE LevelTests.cpp ../plugins/level/LevelProzessor.cpp ../plugins/level/LevelBedienfeld.cpp ../plugins/level/Zeitleiste.cpp ../plugins/level/Uebersicht.cpp ../plugins/level/Vorlagen.cpp ../plugins/level/Verbund.cpp)
target_include_directories(LevelTests PRIVATE ../plugins/level)
target_compile_definitions(LevelTests PRIVATE SPATZELINO_TEST=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(LevelTests PRIVATE spatzelino_basis juce::juce_recommended_config_flags)

juce_add_console_app(Labor PRODUCT_NAME "Labor")
target_sources(Labor PRIVATE ../werkzeuge/Labor.cpp ../plugins/level/LevelProzessor.cpp ../plugins/level/LevelBedienfeld.cpp ../plugins/level/Zeitleiste.cpp ../plugins/level/Uebersicht.cpp ../plugins/level/Vorlagen.cpp ../plugins/level/Verbund.cpp)
target_include_directories(Labor PRIVATE ../plugins/level)
target_compile_definitions(Labor PRIVATE SPATZELINO_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(Labor PRIVATE spatzelino_basis juce::juce_audio_formats juce::juce_recommended_config_flags)
set_target_properties(Labor PROPERTIES EXCLUDE_FROM_ALL ON EXCLUDE_FROM_DEFAULT_BUILD ON)     # only for measuring by hand

juce_add_console_app(MessTests PRODUCT_NAME "MessTests")
target_sources(MessTests PRIVATE MessTests.cpp ${SPATZELINO_MESSEN})
target_include_directories(MessTests PRIVATE ../plugins/messen)
target_compile_definitions(MessTests PRIVATE SPATZELINO_TEST=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(MessTests PRIVATE spatzelino_basis juce::juce_audio_formats juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Stage: own tests, screenshots, comparison with the version of 10.11.2026
juce_add_console_app(StageTests PRODUCT_NAME "StageTests")
target_sources(StageTests PRIVATE stage/Haupt.cpp stage/DspTests.cpp stage/Snapshot.cpp stage/Referenz.cpp ${SPATZELINO_STAGE})
target_include_directories(StageTests PRIVATE ../plugins/stage stage)
target_compile_definitions(StageTests PRIVATE SPATZELINO_TEST=1 REFERENZ_MAIN=stageReferenz JUCE_PLUGINHOST_VST3=1 JucePlugin_Name="Spatzelino Stage" JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(StageTests PRIVATE spatzelino_basis juce::juce_audio_formats juce::juce_osc juce::juce_recommended_config_flags)

# parts without JUCE
find_package(Threads REQUIRED)
foreach(n Faltung Raumklang)
    add_executable(${n}Tests ${n}Tests.cpp ../libs/klangkern/${n}.cpp)
    target_include_directories(${n}Tests PRIVATE ../libs/klangkern ../libs)
    target_link_libraries(${n}Tests PRIVATE Threads::Threads)
endforeach()

# test bench for the dynamics plugin
add_executable(PruefstandTests PruefstandTests.cpp ../libs/messkern/Pruefstand.cpp)
target_include_directories(PruefstandTests PRIVATE ../libs)

add_executable(DynamikKernTests DynamikKernTests.cpp ../libs/messkern/Pruefstand.cpp ../libs/dynamikkern/Werte.cpp ../libs/dynamikkern/Kompressor.cpp ../libs/dynamikkern/Stimme.cpp ../libs/dynamikkern/Faerbung.cpp ../libs/dynamikkern/Kette.cpp ../libs/dynamikkern/Karte.cpp ../libs/messkern/Rechnen.cpp)
target_include_directories(DynamikKernTests PRIVATE ../libs)

juce_add_console_app(DynamikTests PRODUCT_NAME "DynamikTests")
target_sources(DynamikTests PRIVATE DynamikTests.cpp ${SPATZELINO_DYNAMIK})
target_include_directories(DynamikTests PRIVATE ../plugins/dynamik)
target_compile_definitions(DynamikTests PRIVATE SPATZELINO_TEST=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 SPATZELINO_LISTE="${CMAKE_SOURCE_DIR}/docs/dynamik-regler.txt")
target_link_libraries(DynamikTests PRIVATE spatzelino_basis juce::juce_audio_formats juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

juce_add_console_app(DynLabor PRODUCT_NAME "DynLabor")
target_sources(DynLabor PRIVATE ../werkzeuge/DynLabor.cpp ${SPATZELINO_DYNAMIK})
target_include_directories(DynLabor PRIVATE ../plugins/dynamik)
target_compile_definitions(DynLabor PRIVATE SPATZELINO_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(DynLabor PRIVATE spatzelino_basis juce::juce_audio_formats juce::juce_recommended_config_flags)
set_target_properties(DynLabor PROPERTIES EXCLUDE_FROM_ALL ON EXCLUDE_FROM_DEFAULT_BUILD ON)     # only for measuring by hand
if (MSVC)
    target_link_options(DynamikTests PRIVATE /STACK:67108864)      # the tests keep whole processors on the stack
    target_link_options(DynamikKernTests PRIVATE /STACK:67108864)
endif()
