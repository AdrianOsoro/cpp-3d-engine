# The renderer against the standard

Read on 31 December 2026 against `docs/RENDERING.md`: every file in `engine/card/shaders/` and what drives them. Paths are from `engine/`; `sh/` is
`card/shaders/`. Times come from `scripts/render-check.sh`, at 1920x1200 on a Radeon 780M
with all 12 of its compute units, at most 2700 MHz (the kernel's and the driver's own numbers), Mesa 26.2.8. Every estimate below comes from measurements there.

Corrected on 2 January 2027 where steps below had made a row untrue. Numbers of lines are those of the first reading and have moved a little since.

Never on the processor: `card/card.cpp` asks for a real card and refuses llvmpipe.

## The passes, in order

The API is Vulkan, through SDL's GPU library; shaders are GLSL, compiled to SPIR-V (`card/card.cpp:18`).

1. Shadow maps: of the land only when something changed, of what moves in every picture, of lamps when needed (`card/shadows.cpp:189`)
2. Surroundings: one side of a cube for what cars and other smooth shapes mirror (`card/draw_world.cpp:77`)
3. Depth of what lies under water (`card/draw_world.cpp:42`)
4. World: land, models and shapes, what moves, sky, water, glass (`card/draw_world.cpp:46-68`)
5. Smaller depths, occlusion at half size, occlusion applied (`card/occlusion.cpp`)
6. Smoke and sparks (`card/finish_picture.cpp:28`)
7. Smoothing over time, which is TAA (`sh/smooth_time.frag`)
8. Glow, and the eye that adapts (`card/glow.cpp`, `sh/eye.frag`)
9. Light to colours: glow mixed in, exposure, tone curve; dithering too, unless the picture is still to be enlarged (`sh/finish.frag`)
10. FSR 1, only where the scene is drawn smaller (`card/enlarger.cpp`), and then dithering (`sh/fsr1_sharpen.frag`)
11. Menu, letters, developers' tools (`card/finish_picture.cpp:59`)

## Core

| Rule | State | Where, and what is missing |
|---|---|---|
| Linear light, colour pictures as sRGB, the rest linear | met | `card/textures.cpp:23-24` |
| 16-bit float target | met | `card/painter_parts.hpp:28` |
| AgX | met | `sh/tone.glsl` and `view/tone.cpp`, with a steeper middle and a hue that stays. Switch: `draw_film()` |
| Order of the last steps | met | Glow comes before exposure, which gives the same sum. Then AgX, sRGB's own curve, and dithering last of all, after FSR 1 if that runs |
| Tone map once, UI after | met | `card/finish_picture.cpp:46-65` |
| One material model | partial | Shapes, blocks and models share `sh/surface.glsl`. Shapes take roughness, metal, glow, AO and normals point by point (`SurfaceMaterial::maps`), and the converter keeps them all; the lab still draws the mean. Boxes of models have no pictures |
| GGX, Smith, Schlick | met | `sh/surface.glsl:30-34`. Water has formulas of its own, `sh/water.glsl:23-58` |
| No more light than arrives, 4 % head-on | met | `sh/surface.glsl:33-35`; `tests/surface_test.cpp` measures it |
| No pure black or white | not checked | Nothing warns of it. The cars had blacks of 0.6 %, darker than soot; corrected |
| Maths never copied | met | The grain of a pixel stood in four files; now all take it from `sh/grain.glsl` |
| Mipmaps, anisotropic | met | `card/textures.cpp:51`, `:97-98` |
| Same pixel density | partial | The land keeps 4 metres to a picture, `sh/pattern.glsl:7`. Shapes have whatever their maker chose |
| Rougher where normals vary | met | For pictures of relief, `sh/relief.glsl:5`, and for curved shapes, `sh/shape_colour.glsl`. What is smaller than a pixel still shimmers |
| One sun | met | `sh/common.glsl:11-12`. The sky counts as much as it is beside the sun, `view/daylight.cpp` |
| Cascades, texel-snapped, PCF, bias | met in another way | 4 maps to 1536 m, `view/sun_view.cpp:20`; snapped, `view/sun_view.hpp:69`; 16 samples, `sh/shadow.glsl:40`. Instead of a bias it works out the face's own plane, see below, with small allowances for rounding, for edges of blocks and for hollows |
| All solids cast and receive | met | `card/shadow_programs.cpp`. Things of glass cast none |
| Half-size GTAO | met | `sh/occlusion.frag`. It darkens only light from around, `sh/darken.frag:39` |
| Baked AO for static models | missing | |
| Light from around comes from the sky | met | `sh/surface.glsl:49-68` |
| Probe grid for any geometry | partial | `view/bounced_light.cpp`, `card/probes.cpp`, `sh/probes.glsl`. All that is solid takes light from it, and shapes, boxes and cells that stand still throw some, as do lamps (`view/cells_in_light.cpp`). Walls between probes keep it apart (`view/probe_walls.cpp`), and a coarser grid lies round the first. Missing: the grid does not follow the eye, what moves throws none, round walls of narrow facets let light through. Games of blocks still have levels of their own, `sh/cell_light.glsl:15`. Switch and debug view: two knobs of the lab, `draw/probe_lines.cpp` |
| Hillaire's atmosphere | partial | His air and his repeated scattering, but one table made on the processor, `view/daylight.cpp:14`, `sh/sky.glsl:15` |
| Haze matches the sky | met | `sh/sky.glsl:35`. The same everywhere, not thinner higher up |
| Triangles with normals, tangents, UVs | met | `view/shape.hpp:17-22` |
| glTF by our own loader | broken | The converter uses cgltf and stb_image, `tools/convert/cgltf.cpp`. The owner approved both earlier |
| Levels of detail | partial | For the land, `view/world_loader.hpp:3`. For shapes only what a game does itself: the lab's cars have simpler models from 10 and 30 m on, `tools/lab/car_model.cpp` |
| Instancing, culling by view | partial | Instanced, `sh/shape_corner.glsl:15`. Land is culled, `view/world_loader_choose.cpp:36`; shapes and their shadows by the card's painter, `card/shapes.cpp` (`card_shapes_seen_test`) |
| Occlusion culling | missing | |
| Reversed depth, 32-bit, from the eye | met | `sh/on_picture.glsl:3`, `card/painter_parts.hpp:29`, `sh/common.glsl:8` |
| Clear things after solid, sorted | partial | Each kind is sorted by itself, but glass of the land, of models and of shapes follow one another, `card/draw_world.cpp:65-68` |
| TAA | met | `card/time_smoother.cpp:75-80`, `sh/smooth_time.frag:142-147` |
| All that moves says how | partial | Solids do. Water, glass and smoke do not, `card/pipelines.cpp:269` |
| FSR 1 after TAA, UI at full size | met | `card/finish_picture.cpp:52-65` |
| Photo mode | missing | |

## Blocks

| Rule | State | Where |
|---|---|---|
| Chunk meshes, hidden faces removed | met | `voxel/mesh.cpp:57`, `:178` |
| Texture arrays | met | `sh/pattern.glsl:4` |
| Corner AO | met | `sh/corners.glsl:33` |
| Light of sky and lamps spreads | partial | Both spread. All lamps share one colour, `sh/common.glsl:19` |
| No merging where light or AO differ | not needed here | Faces join by material, `voxel/rectangles.hpp:24`. Light and AO are worked out for each pixel, so nothing is lost |

## Done means

| Rule | State | Where |
|---|---|---|
| A switch for each technique | partial | Shadows, occlusion, mirrors, glow, TAA, eye and FSR have one, `card/card_painter.hpp`; there is no key for them |
| A debug view for each | missing | |
| GPU times | met by a tool | `tools/card_clock.cpp`, by one command, up to the hand-in, so with enlarging, menu and letters. Until 2 January 2027 it ended at "light to colours"; the baselines are from then. SDL gives a game no way to ask, so it cannot be shown live |

## Code that takes everything for a block

| Where | What it assumes | The smallest change |
|---|---|---|
| `platform/painter.hpp` `light_cells` | Light indoors comes from cells of one metre | Give it to the probe grid as one source among others |
| `sh/light.glsl:34` `reaches()` | The same in the shared light | Ask the probes; cells fill them for block worlds |
| `sh/light.glsl:62-73` `lit()` | A face looks along an axis, and each block is a little lighter or darker | Move both functions to a file for blocks |
| `sh/shadow.glsl:98-101` `steepness()` | Two rules, one for blocks and one for the rest | Keep: it is a fast path, and shapes have their own |
| `platform/draw_item.hpp` `DrawItem` | A mesh is a section with cells | Keep it as what the block module hands over |
| `card/shadows.cpp` `find_casters` | Done: shapes that stand still join the maps of the land if their group says so (`ShapeGroup::stays`). All others are drawn into the maps of what moves, which end at 96 m | |
| `view/level_cells.hpp` | Only cells have levels of detail | Levels for shapes, made by the converter |

## Where the standard could be better

- **Normal-offset and slope bias.** Ours compares with the plane of the face itself, so there is nothing to tune, and thin things stay on the ground. Suggest: "no acne and no gap at the foot, by plane or by bias".
- **No merging where light or AO differ.** Only right where these are kept in corners. Suggest adding "unless they are worked out for each pixel".
- **No third-party libraries.** cgltf, stb_image, Dear ImGui and AMD's FSR 1 are here, each approved. Suggest naming them as the exceptions. FSR 1 is asked for by the standard itself.
- **Planned modules.** Water, smoke, skinning and leaves with holes exist already. They stay as they are, and get nothing new until asked for.
- **AgX makes strong colours paler.** That suits the mood asked for, but brick and car paint lose some of their colour. A little more contrast after it brings that back.

## The steps

Each is one technique and one commit, with pictures and times before and after. `ms` is a guess until measured.

- [x] 1. One command for fixed pictures and GPU times: `scripts/render-check.sh`. 0 ms
- [ ] 2. The scene without blocks gets a curved model and thin things. `tools/lab/material_balls.cpp`. 0 ms. Risk: its approved picture changes
- [x] 3. AgX, the true sRGB curve, dithering last, and a switch: `draw_film()`. `sh/tone.glsl`, `view/tone.cpp`. Measured: at most +0.03 ms
- [x] 4. Sun and sky in their true proportion, and the warm low sun of the visual target. `view/daylight.cpp`. 0 ms. Risk: shade too dark until step 7. Measured: no change
- [x] 5. Rougher where a curve is tight: car edges stop sparkling. `sh/surface.glsl`, `sh/shape_colour.glsl`. +0.1 ms. A small ball now flickers by 15 % where it was 80 %, `card_curves_test`. Switch: `calm_curves()`. Still dotted from afar: gaps and tyre blocks smaller than a pixel, for step 8
- [ ] 6. A key and a debug view for each technique. `tools/lab/`, `sh/finish.frag`. 0 ms when off
- [x] 7. Probe grid: light thrown from ground to car door and from wall to street. `view/bounced_light.cpp` works it out on the processor, `card/probes.cpp` and `sh/probes.glsl` show it (`bounced_light_test`, `card_probes_test`). Cells and boxes take it and throw it too, lamps light what throws it, and walls between probes keep it apart (`cells_in_light_test`, `probe_walls_test`). Left: the grid stands still and does not follow the eye; what moves throws none. MEASURED The largest gain
- [ ] 8. Levels of detail and culling for shapes. `tools/convert/`, `card/shapes.cpp`. Saves time with many cars. Done: all shapes give their depth first and only what is seen is lit (the street after rain: 19.2 to 14.0 ms); shapes out of view are not drawn, nor into shadow maps that their shadow misses, and near cars leave their shadow to their simple model (`no_shadow`). The street of cars takes 13.0 ms, was 17.9; `card_shapes_seen_test`. Then a middle model from 10 m on (about 90 000 triangles, near about 500 000), and one for afar that has 35 000 in truth, was 82 000: 10.6 ms. Left: tyres and gaps still dot a little. What has holes is now drawn depth first and lit once, and varnish follows one look through the picture where there were two
- [ ] 9. Glass: all kinds sorted together, and what lies behind it bent a little. `card/draw_world.cpp`. +0.3 ms
- [ ] 10. Hillaire's tables on the card, haze thinner higher up. `view/daylight.cpp`, new shaders. +0.3 ms. Also: the horizon looks a little grey, and a low sun not orange enough. Done: `daylight_at()` opens the exposure in the evening (`daylight_test`). Tried and dropped: haze that scatters blue more than red, which changed the evening sun by only 5 %
- [ ] 11. Coloured light of lamps in the block module. `voxel/cell_light.hpp`, `sh/cell_light.glsl`. +0.1 ms, more memory
- [ ] 12. Baked AO for shapes, made by the converter. 0 ms
- [ ] 13. Shapes that stand still in the lasting shadow maps; occlusion culling. Saves time. Done: `ShapeGroup::stays` says that a group stands still, and its shadow is drawn once (`shadow_staying_test`). In the street after rain moving shadows take 0.8 ms, was 5.9. Left: occlusion culling
- [ ] 14. Our own glTF loader in place of cgltf. No change in the picture, so late
- [ ] 15. Photo mode: a path tracer without a hurry, as the measure for all the others. New `photo/`

The cars are redone beside these steps: materials as measured, then shapes against photographs, one car after another.
