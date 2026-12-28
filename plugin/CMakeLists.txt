# The Plugin Shell: the JUCE layer around the DSP Engine. JUCE is fetched in the root CMakeLists.txt, before plugkit.

# CLAP comes from clap-juce-extensions until JUCE ships native CLAP, fetched and patched by plugkit (its README.md,
# "Building a plugin"): one patch asks the host to rescan parameter values after a state load, the other reads a
# host's typed text as UTF-8, so Threshold's "−" and Ratio's "∞" read back.
plugkit_fetch_clap_juce_extensions()
add_compile_options(${comp1_compile_options})

# The codes and IDs are permanent once released: hosts find the plugin and its sessions by them.
juce_add_plugin(comp1
    PRODUCT_NAME "comp1"
    COMPANY_NAME "comp1"
    BUNDLE_ID "com.pbourget.comp1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Cp01
    FORMATS VST3 AU AAX Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)

include(Sources.cmake)
target_sources(comp1 PRIVATE ${plugin_sources})

# The Factory Presets, bundled into the plugin: every file in presets/factory, found again at each build
# (CONFIGURE_DEPENDS), so adding or removing one needs no edit here.
file(GLOB comp1_factory_preset_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/presets/factory/*.comp1preset")
juce_add_binary_data(comp1_factory_presets
    NAMESPACE FactoryPresets
    HEADER_NAME FactoryPresets.h
    SOURCES ${comp1_factory_preset_files})

# comp1 reads and writes no audio or image file, and opens no web page: every codec and browser JUCE would
# otherwise compile in is off.
target_compile_definitions(comp1 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0
    JUCE_USE_WEBP=0)

target_link_libraries(comp1
    PRIVATE
        comp1::engine
        comp1_factory_presets
        juce::juce_audio_utils
        # From the plugin target only, which compiles its sources (plugkit's README.md, "Linking plugkit-ui").
        $<IF:$<TARGET_EXISTS:plugkit::ui_dynamics>,plugkit::ui_dynamics,plugkit::ui>
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(COMP1_LTO)
    target_link_libraries(comp1 PUBLIC juce::juce_recommended_lto_flags)
endif()

clap_juce_extensions_plugin(TARGET comp1
    CLAP_ID "com.pbourget.comp1"
    CLAP_FEATURES audio-effect compressor mono stereo)

plugkit_finish_plugin(comp1 STRIP "${COMP1_STRIP}")
