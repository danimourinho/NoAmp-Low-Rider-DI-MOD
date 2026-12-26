#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

// NoAmp Low Rider DI for MOD devices (Duo, Duo X, Dwarf).
// The URI, name and port order must match bundle/noamp-lrdi.lv2/*.ttl.
#define DISTRHO_PLUGIN_BRAND       "NoAmp"
#define DISTRHO_PLUGIN_NAME        "Low Rider DI"
#define DISTRHO_PLUGIN_URI         "https://github.com/danimourinho/NoAmp-Low-Rider-DI-MOD"

#define DISTRHO_PLUGIN_HAS_UI       0
#define DISTRHO_PLUGIN_IS_RT_SAFE   1
#define DISTRHO_PLUGIN_NUM_INPUTS   1
#define DISTRHO_PLUGIN_NUM_OUTPUTS  1

// Control ports, in TTL order (indices start after the two audio ports).
// Frozen once shared: never reorder, rename or remove. The bypass port is always last.
enum Parameters {
    kRevision = 0,  // 0 = V1 Early, 1 = V1 Late, 2 = V2
    kDrive,
    kPresence,
    kBlend,
    kLevel,
    kBass,
    kTreble,
    kMid,           // V2 only
    kMidShift,      // V2 only: 0 = 500 Hz, 1 = 1000 Hz
    kBassShift,     // V2 only: 0 = 40 Hz, 1 = 80 Hz
    kInputTrim,     // dB
    kOutputTrim,    // dB
    kOversampling,  // 0 = 1x, 1 = 2x, 2 = 4x
    kHQ,            // zener solver quality (V1 Late / V2)
    kBypass,
    kParameterCount
};

#endif
