# NoAmp Low Rider DI for MOD Devices

**A circuit-level model of the three revisions of the Tech 21 SansAmp Bass Driver DI, for the MOD
Dwarf, MOD Duo X and MOD Duo.**

Original plugin by **Leigh Pierce ([tehguitarist](https://github.com/tehguitarist))**:
[NoAmp Low Rider DI](https://github.com/tehguitarist/NoAmp-Low-Rider-DI).
**Ported to MOD Devices By HLG Audio Labs.**

<p align="center">
  <img src="docs/images/face-v1-early.png" width="32%" alt="V1 Early">
  <img src="docs/images/face-v1-late.png" width="32%" alt="V1 Late">
  <img src="docs/images/face-v2.png" width="32%" alt="V2">
</p>
<p align="center"><sub>The pedal face on V1 Early, V1 Late and V2. Click the selector to switch circuits; the faceplate and controls follow.</sub></p>

## What it is

Leigh Pierce's NoAmp Low Rider DI models the BDDI component by component (wave digital filters and
nodal circuit analysis built from traced schematics), not as a generic amp-sim curve. It includes
all three hardware revisions, which differ in more than component values:

| Revision | Clipping | Tone stack | Extras |
| --- | --- | --- | --- |
| **V1 Early** | Op-amp rail saturation only, no diodes | Baxandall shelving bass/treble | |
| **V1 Late** | 3.3 V zener-pair clipping module | Peaking bass/treble | |
| **V2** | Zener clipping module (different zener) | Peaking bass/treble | **Mid** knob, **Mid Shift** (500/1000 Hz), **Bass Shift** (40/80 Hz) |

This port compiles the original circuit code unchanged. Its output matches the desktop plugin to
about -145 dB (float rounding) on all three revisions at 1x, 2x and 4x oversampling.

## Installing

1. Connect your MOD to the computer over USB and open <https://builder.mod.audio/buildroot>.
2. Upload [`mod/mod-plugin-builder/noamp-lrdi/noamp-lrdi.mk`](mod/mod-plugin-builder/noamp-lrdi/noamp-lrdi.mk).
3. The builder compiles the plugin for your unit and installs it. It appears under **Simulator** as
   **Low Rider DI** by **NoAmp**.

After an update, remove the plugin from your pedalboard and add it again so the new face loads.

## Controls

| Control | Range | What it does |
| --- | --- | --- |
| Revision | V1 Early, V1 Late, V2 | Which pedal circuit runs (the selector on the face). Switching crossfades over 30 ms. |
| Level, Blend, Treble, Bass, Drive, Presence | 0 to 10 (5 = noon) | The pedal's knobs. |
| Mid | 0 to 10 | V2 only. |
| Mid Shift / Bass Shift | 500/1000 Hz, 40/80 Hz | V2 only: the two buttons under Mid and Bass. |
| Input Trim, Output Trim | -18 to +18 dB | Gain before and after the circuit (in the plugin settings). |
| Oversampling | 1x, 2x, 4x | Quality against CPU. Default 2x (in the plugin settings). |
| HQ | on, off | Accurate zener solver or a cheaper one; V1 Late and V2 (in the plugin settings). |

Bypass is built in and crossfades over 5 ms. The original's 36 factory presets (Tech 21's settings
sheet for each revision) are included.

**CPU:** on the Dwarf and Duo X start at 2x oversampling; on the Duo, 1x may be needed. HQ off saves
5 to 10% on V1 Late and V2.

## Repository

| Path | What |
| --- | --- |
| `src/dsp/`, `src/utils/` | The circuit model, from the original plugin, unchanged |
| `src/FactoryPresets.h` | The original's factory presets (source for the LV2 presets) |
| `ui/`, `src/ui/fonts/` | The original plugin's pedal art and Anton font, used to build the MOD face |
| `tests/` | The original's circuit tests that run without JUCE; the check script runs them on the MOD build |
| `mod/` | The MOD port: DPF wrapper, LV2 bundle and face, package file, tools and tests. Details in [`mod/README.md`](mod/README.md) |

The desktop (VST3/AU) plugin, its analysis tools and documentation stay in the
[original repository](https://github.com/tehguitarist/NoAmp-Low-Rider-DI); the last desktop state of
this fork is kept on the `desktop-original` branch.

## Credits and licence

- **NoAmp Low Rider DI** by Leigh Pierce ([tehguitarist](https://github.com/tehguitarist)), the
  circuit model, presets and pedal artwork: <https://github.com/tehguitarist/NoAmp-Low-Rider-DI>.
- **Ported to MOD Devices By HLG Audio Labs.**
- Schematic research the original builds on: kanengomibako's reverse-engineered BDDI traces.
- [DPF](https://github.com/DISTRHO/DPF) (ISC), [chowdsp_wdf](https://github.com/Chowdhury-DSP/chowdsp_wdf)
  (BSD-3-Clause), the [MOD plugin playbook](https://github.com/Kiwooky/MOD-plugin-playbook) (MIT),
  the oversampling filters ported from [JUCE](https://juce.com) 8, Anton font (SIL OFL 1.1).

Licensed **AGPL-3.0-or-later**, like the original (see [`LICENSE`](LICENSE)). SansAmp and Bass
Driver DI are trademarks of Tech 21; this project is not affiliated with or endorsed by Tech 21.
