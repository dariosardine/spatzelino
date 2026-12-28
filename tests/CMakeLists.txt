juce_add_console_app(SpatzelinoTests PRODUCT_NAME "SpatzelinoTests")
target_sources(SpatzelinoTests PRIVATE Tests.cpp
    ../plugins/testplugin/Prozessor.cpp ../plugins/testplugin/Bedienfeld.cpp ../plugins/testplugin/Bericht.cpp)
target_include_directories(SpatzelinoTests PRIVATE ../plugins/testplugin)
target_compile_definitions(SpatzelinoTests PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="Spatzelino Testplugin" JucePlugin_VersionString="0.1.0")
target_link_libraries(SpatzelinoTests PRIVATE spatzelino_basis juce::juce_recommended_config_flags)
