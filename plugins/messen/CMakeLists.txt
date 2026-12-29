juce_add_plugin(SpatzelinoMessen
    COMPANY_NAME "spatzelino"
    PRODUCT_NAME "Spatzelino Messen"
    BUNDLE_ID "com.spatzelino.messen"
    PLUGIN_MANUFACTURER_CODE Sptz
    PLUGIN_CODE Mss1              # never change, see docs/KENNUNGEN.md
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Analyzer
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SpatzelinoMessen PRIVATE ${SPATZELINO_MESSEN})
target_link_libraries(SpatzelinoMessen PRIVATE spatzelino_basis juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
