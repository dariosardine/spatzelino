juce_add_plugin(SpatzelinoTestplugin
    COMPANY_NAME "spatzelino"
    PRODUCT_NAME "Spatzelino Testplugin"
    BUNDLE_ID "com.spatzelino.testplugin"
    PLUGIN_MANUFACTURER_CODE Sptz
    PLUGIN_CODE Tst1              # never change, see docs/KENNUNGEN.md
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE         # chord and scale events only arrive with an event input
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Tools
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SpatzelinoTestplugin PRIVATE Prozessor.cpp Bedienfeld.cpp Bericht.cpp)
target_link_libraries(SpatzelinoTestplugin PRIVATE spatzelino_basis
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
