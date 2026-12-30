juce_add_plugin(SpatzelinoDynamik
    COMPANY_NAME "spatzelino"
    PRODUCT_NAME "Spatzelino Dynamik"
    BUNDLE_ID "com.spatzelino.dynamik"
    PLUGIN_MANUFACTURER_CODE Sptz
    PLUGIN_CODE Dyn1              # never change, see docs/KENNUNGEN.md
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SpatzelinoDynamik PRIVATE ${SPATZELINO_DYNAMIK})
target_link_libraries(SpatzelinoDynamik PRIVATE spatzelino_basis
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
