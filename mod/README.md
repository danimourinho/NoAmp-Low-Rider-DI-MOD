# NoAmp Low Rider DI for MOD devices

This folder builds NoAmp Low Rider DI as an LV2 plugin for the MOD Duo, Duo X and Dwarf. The sound
is the desktop plugin's: the circuit model in `../src/dsp` is compiled unchanged, and the MOD plugin's
output nulls against the desktop renderer (`analysis/offline_render.cpp` in the original repository, or this fork's `desktop-original` branch) to about -145 dB, which is
float rounding, for all three revisions at 1x, 2x and 4x oversampling.

## Installing on your MOD

1. Connect the MOD to your computer over USB and open <https://builder.mod.audio/buildroot>.
2. Upload `mod-plugin-builder/noamp-lrdi/noamp-lrdi.mk`. Its `NOAMP_LRDI_VERSION` line names the
   commit to build; set it to the full 40-character hash of the commit you want.
3. The builder compiles the plugin for your unit and installs it. It shows up in the plugin list
   under the Simulator category as **Low Rider DI** by **NoAmp**.

## Controls

| Control | Range | What it does |
| --- | --- | --- |
| Revision | V1 Early, V1 Late, V2 | Which pedal circuit runs. Switching crossfades over 30 ms. |
| Drive, Presence, Blend, Level, Bass, Treble | 0 to 10 (5 = noon) | The pedal's knobs, same circuits as the desktop plugin. |
| Mid (V2) | 0 to 10 | V2's mid control. No effect on V1 Early and V1 Late. |
| Mid Shift (V2) | 500 Hz, 1000 Hz | V2's mid frequency switch. |
| Bass Shift (V2) | 40 Hz, 80 Hz | V2's bass frequency switch. |
| Input Trim, Output Trim | -18 to +18 dB | Gain before and after the circuit. |
| Oversampling | 1x, 2x, 4x | Quality against CPU. Default 2x, as on the desktop. |
| HQ | on, off | Accurate zener solver (on) or the cheaper one (off). V1 Late and V2 only. |

## Pedal face

The face in the MOD web interface uses the original plugin's art: the three faceplates, the knob,
footswitch, red ACTIVE LED and revision selector. Click V1 EARLY, V1 LATE or V2 on the selector to
switch circuits; the faceplate and layout follow, as on the desktop (V2 moves Presence and Bass and
adds the Mid knob and the two Shift buttons, with the selected frequency lit). Input/Output Trim,
Oversampling and HQ aren't on the face; they're in the plugin's settings on the unit and in the
web interface.

The bypass is built in and crossfades over 5 ms, so switching never clicks. The 36 factory presets of
the desktop plugin (Tech 21's own settings sheet, for V1 Early, V1 Late and V2) are included.

Differences from the desktop plugin, all deliberate: mono in and out; knobs read 0 to 10 instead of
0 to 1; no 8x oversampling or separate render factor; no trim lock or meters (MOD has its own).

## CPU

Not yet measured on a unit. On a desktop x86 core one instance at 48 kHz uses about 2% (1x),
3% (2x) and 5 to 6% (4x). The MOD's ARM cores are many times slower, so watch the CPU meter: on the
Dwarf and Duo X start at 2x; on the Duo, 1x may be needed. HQ off saves 5 to 10% on V1 Late and V2.

## Layout

| Path | What |
| --- | --- |
| `plugins/noamp-lrdi/` | The DPF wrapper (`NoAmpPlugin.cpp`), mirroring the desktop plugin's `processBlock` (`desktop-original` branch) |
| `bundle/noamp-lrdi.lv2/` | Hand-written TTL; `manifest.ttl` and `presets.ttl` come from `tools/gen_presets.py` |
| `bundle/noamp-lrdi.lv2/modgui*` | The pedal face. Images, template and CSS come from `tools/build_face.py`; `modgui.ttl` and `script-noamp.js` are hand-written |
| `shim/juce_dsp/` | Stand-in for the one JUCE class the circuit uses, `juce::dsp::Oversampling<double>`: a port of JUCE 8's FIR half-band stages with coefficients dumped from JUCE. `tests/os_shim_test.cpp` checks it bit-for-bit against real JUCE output (`tests/os_ref.bin`) |
| `dpf/`, `vendor/chowdsp_wdf/` | Vendored DPF (DSP-only parts, ISC) and chowdsp_wdf (BSD-3), so the builder needs no git submodules |
| `mod-plugin-builder/noamp-lrdi/noamp-lrdi.mk` | The package file for builder.mod.audio |
| `tests/test_noamp.py` | Plugin tests: desktop null, all revisions alive and bounded, bypass, revision switching |
| `tools/check.sh` | The gate: builds native, Duo and Duo X/Dwarf through the package file, checks the TTL against DPF, runs the desktop circuit tests on the MOD build (natively and as Duo binaries under qemu), then the plugin tests |

## Making changes

- Change the sound in `../src/dsp` as usual; the MOD build picks it up.
- After changing the factory presets in `../src/FactoryPresets.h`, run `python3 mod/tools/gen_presets.py`.
- Run `mod/tools/check.sh` before every upload (add `--ref <OfflineRender>` to null against the
  desktop renderer). Needs `g++ g++-arm-linux-gnueabihf g++-aarch64-linux-gnu qemu-user lilv-utils`
  and Python with numpy and scipy.
- Bump the version in `NoAmpPlugin.cpp` (`d_version`) and `noamp-lrdi.ttl` (`lv2:minorVersion` /
  `lv2:microVersion`) together on every release; MOD caches plugin data by version.
- Ports and the URI are frozen once shared: never reorder, rename or remove a control.

## Credits and licences

NoAmp Low Rider DI is by Leigh Pierce (tehguitarist),
[github.com/tehguitarist/NoAmp-Low-Rider-DI](https://github.com/tehguitarist/NoAmp-Low-Rider-DI),
AGPL-3.0; this port keeps that licence. **Ported to MOD Devices By HLG Audio Labs.**

The pedal face (`bundle/noamp-lrdi.lv2/modgui/`) is built by `tools/build_face.py` from the
original plugin's artwork in `../ui/` (faceplates, knob, footswitch, LED, selector, buttons), with the HLG Audio Labs logo and
credit (`art/hlg-logo.png`) and the selector labels set in Anton (SIL OFL 1.1, `../src/ui/fonts/OFL.txt`) as on the desktop.
The MOD build follows the [MOD plugin playbook](https://github.com/Kiwooky/MOD-plugin-playbook)
(MIT, `tools/LICENSE-mod-plugin-playbook.txt`; `tools/lv2test.py`, `lv2host.c`, `ttlcmp.py` and
`package_harness.mk` are from it). DPF is ISC (`dpf/LICENSE`), chowdsp_wdf is BSD-3-Clause
(`vendor/chowdsp_wdf/LICENSE`).
