# Keep host identity stable across releases.
plugkit_add_effect(comp1
    PRODUCT_NAME "comp1"
    COMPANY_NAME "comp1"
    BUNDLE_ID "com.pbourget.comp1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Cp01
    UI_MODULE dynamics
    VST3_CATEGORIES Dynamics
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    CLAP_FEATURES compressor
    LTO "${COMP1_LTO}"
    STRIP "${COMP1_STRIP}")
