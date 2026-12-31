# Rendering standard
Applies to all rendering: blocks, glass, water, creatures, particles, sky, UI
and anything added later.

## Goal
Realistic light and materials on a block world. 60 fps at 1920x1200 on an
integrated AMD GPU. All GPU passes together stay under 14 ms.
C++23, GLSL and SDL. No third-party libraries. Papers and open-source code are
references only: ask before adapting code, and name its licence.

## Colour
- Do all lighting in linear space. Sample colour textures as sRGB.
  Normal, roughness, metalness and AO maps are linear data, never sRGB.
- Render the scene to a 16-bit float HDR target.
- Order: lighting, exposure, bloom, AgX tone mapping, sRGB output, dithering.
- Draw UI after tone mapping. Tone map exactly once.

## Materials
- One shared material model: base colour, normal, roughness, metalness,
  AO and emission.
- GGX distribution, height-correlated Smith visibility, Schlick Fresnel.
- Diffuse plus specular never reflects more light than arrives.
- Real-world values: non-metals reflect about 4% head-on. No pure black or
  pure white base colours.
- Lighting and material maths live in shared GLSL files. Never copy them.

## Textures
- Texture arrays, full mipmaps and anisotropic filtering.
- Keep all block textures at one consistent pixel density.
- Reduce specular shimmer by raising roughness where normals vary.

## Light and shadow
- One sun direction, colour and strength shared by every shader and the sky.
- 3-4 shadow cascades, texel-snapped, with PCF, normal-offset and slope bias.
- Everything solid casts and receives shadows, including moving objects.
- Baked corner AO plus half-resolution GTAO. AO darkens ambient light only.
- Ambient light and reflections come from the sky, never a flat constant.
- Sky light and coloured block light spread through the block grid.

## Sky and air
- Hillaire 2020 atmosphere with lookup tables. Haze matches the sky colour.

## Geometry and depth
- Reversed-Z with a 32-bit float depth buffer.
- Camera-relative positions on the GPU, so distant areas do not jitter.
- Frustum culling, hidden faces removed, and no merging of faces whose
  material, light or AO differ.
- Draw transparent surfaces after opaque ones, sorted back to front.

## Image stability
- TAA with jitter, motion vectors and history clamping.
- Every moving object writes motion vectors.
- FSR 1 runs after TAA and tone mapping. UI is drawn at native resolution.

## Photo mode
- A separate offline path tracer steps rays through the block grid, using the
  same materials, sun and sky. It is the reference for the real-time image.
- No real-time ray tracing, path tracing or mesh shaders for now. Keep the
  design open so they can be added for stronger GPUs.

## Done means
- An on/off toggle and a debug view exist for each technique.
- GPU time is measured before and after. Over 2 ms needs my approval.
- Zero graphics validation errors, and all tests pass.
- Before and after screenshots from the fixed cameras have been inspected for
  shimmer, acne, light leaks, banding, ghosting and crushed blacks.
- Remaining faults are reported honestly, not hidden.
- docs/RENDERING.md changes only with my approval.
