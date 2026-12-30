# Answers the open questions of the Dynamik plan inside Cubase. Not a product, removed after stage 0.
juce_add_plugin(SpatzelinoPrototyp
    COMPANY_NAME "spatzelino"
    PRODUCT_NAME "Spatzelino Prototyp"
    BUNDLE_ID "com.spatzelino.prototyp"
    PLUGIN_MANUFACTURER_CODE Sptz
    PLUGIN_CODE Tst2
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Fx Tools
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SpatzelinoPrototyp PRIVATE Prototyp.cpp)
target_link_libraries(SpatzelinoPrototyp PRIVATE spatzelino_basis
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
