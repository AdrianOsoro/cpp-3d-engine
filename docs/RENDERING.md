# Rendering standard

## Goal
Realistic light and materials for any 3D scene: block worlds, terrain,
buildings, characters, vehicles, vegetation and water.
60 fps at 1920x1200 on an integrated AMD GPU, all GPU passes under 14 ms.
C++23, GLSL and SDL. No third-party libraries but those already allowed:
cgltf and stb_image for reading models, Dear ImGui for developers' tools, and
AMD's FSR 1 for enlarging. Papers and open-source code are
references only: ask before adapting code, and name its licence.

## Visual target
- References: images in docs/references/, if there are any.
- Mood: clear Melbourne afternoon, warm low sun, long soft shadows, light haze.
- Most important: believable sunlight, realistic glass, stone and asphalt,
  and a sharp, stable image.
- Avoid: oversaturated colour, heavy bloom, blur, film grain, crushed blacks.

## Structure
CORE rules apply to everything. CONTENT MODULES add rules for one kind of
content. The core never depends on blocks. Modules may add to the core but
not break it.

# CORE

## Colour
- Light in linear space. Sample colour textures as sRGB. Normal, roughness,
  metalness and AO maps are linear data.
- Render the scene to a 16-bit float HDR target.
- Order: lighting, exposure, bloom, AgX tone mapping, sRGB output, dithering.
- Tone map exactly once. Draw UI afterwards.

## Materials
- One shared model: base colour, normal, roughness, metalness, AO, emission.
- GGX distribution, height-correlated Smith visibility, Schlick Fresnel.
- Never reflect more light than arrives. Non-metals reflect about 4% head-on.
- No pure black or pure white base colours.
- Material and lighting maths live in shared GLSL files. Never copy them.

## Textures
- Full mipmaps and anisotropic filtering. Consistent pixel density.
- Raise roughness where normals vary, to reduce specular shimmer.

## Light and shadow
- One sun direction, colour and strength shared by every shader and the sky.
- 3-4 shadow cascades, texel-snapped, with PCF, normal-offset and slope bias.
- Everything solid casts and receives shadows, including moving objects.
- Half-resolution GTAO on everything, plus baked AO for static models.
  AO darkens ambient light only.
- Ambient light and reflections come from the sky, never a flat constant.
- Indirect light comes from a probe grid that works for any geometry.

## Sky and air
- Hillaire 2020 atmosphere with lookup tables. Haze matches the sky colour.

## Geometry
- Standard triangle meshes with normals, tangents and UVs. glTF 2.0 import
  with our own converter; cgltf reads the file.
- Levels of detail, instancing, frustum and occlusion culling.
- Reversed-Z, 32-bit float depth, camera-relative positions on the GPU.
- Transparent surfaces draw after opaque ones, sorted back to front.

## Image stability
- TAA with jitter, motion vectors and history clamping.
- Every moving object writes motion vectors.
- FSR 1 runs after TAA and tone mapping. UI draws at native resolution.

## Photo mode
- A separate offline path tracer using a BVH over triangles, with the same
  materials, sun and sky. It is the reference for the real-time image.
- No real-time ray tracing, path tracing or mesh shaders for now. Keep the
  design open so they can be added for stronger GPUs.

# CONTENT MODULES
- Blocks (active): chunk meshing, hidden faces removed, texture arrays,
  corner AO, sky light and coloured block light feeding the shared lighting.
  Never merge faces whose material, light or AO differ. Photo mode may use a
  faster grid path.
- Water (begun): waves, refraction, depth colour, reflections, foam.
- Terrain (planned): height-based levels of detail, blended materials.
- Vegetation (begun: leaves): alpha-tested leaves, light through leaves, wind.
- Particles (begun): soft edges, lit by the scene, sorted.
- Characters (begun: skinning): GPU skinning, subsurface scattering, hair, eyes.
Do not build planned modules until I ask.

# TEST SCENES
- Flinders Street, fixed cameras: noon, sunset, dark alley, long skyline,
  glass close up.
- A scene without blocks: smooth spheres from rough to shiny and non-metal to
  metal, a curved model, and thin objects.
Every core change must pass in both.

# DONE MEANS
- Each technique has an on/off toggle and a debug view.
- GPU time is measured before and after. Over 2 ms needs my approval.
- Zero graphics validation errors, and all tests pass.
- Before and after screenshots have been inspected for shimmer, acne, light
  leaks, banding, ghosting and crushed blacks, then compared with the visual
  target and any reference images.
- Remaining faults are reported honestly, not hidden.
- This file changes only with my approval.
