juce_add_plugin(SpatzelinoLevel
    COMPANY_NAME "spatzelino"
    PRODUCT_NAME "Spatzelino Level"
    BUNDLE_ID "com.spatzelino.level"
    PLUGIN_MANUFACTURER_CODE Sptz
    PLUGIN_CODE Lvl1              # never change, see docs/KENNUNGEN.md
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SpatzelinoLevel PRIVATE LevelProzessor.cpp LevelBedienfeld.cpp Zeitleiste.cpp Uebersicht.cpp Vorlagen.cpp Verbund.cpp)
target_link_libraries(SpatzelinoLevel PRIVATE spatzelino_basis
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
