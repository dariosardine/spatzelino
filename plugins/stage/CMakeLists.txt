juce_add_plugin(SpatzelinoStage
    COMPANY_NAME "spatzelino"
    PRODUCT_NAME "Spatzelino Stage"
    BUNDLE_ID "com.spatzelino.stage"
    PLUGIN_MANUFACTURER_CODE Sptz
    PLUGIN_CODE Stg1              # never change, see docs/KENNUNGEN.md
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Spatial
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SpatzelinoStage PRIVATE ${SPATZELINO_STAGE})
target_link_libraries(SpatzelinoStage PRIVATE spatzelino_basis juce::juce_audio_formats juce::juce_osc
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
