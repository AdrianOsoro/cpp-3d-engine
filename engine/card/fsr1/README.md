# FSR 1, by AMD

FidelityFX Super Resolution 1 makes a picture larger and keeps its edges sharp. These files are not ours and are unchanged, which `tests/third_party.cmake` checks:

- `ffx_a.h`, `ffx_fsr1.h`: from the folder `ffx-fsr` of https://github.com/GPUOpen-Effects/FidelityFX-FSR
- `license.txt`: the MIT licence they come under, from the same place

Commit a21ffb8f6c13233ba336352bdff293894c706575 of 20 August 2021, fetched on 29 December 2026. Only our shaders
`../shaders/fsr1_enlarge.frag` and `fsr1_sharpen.frag` include them. They run on the graphics card alone.
