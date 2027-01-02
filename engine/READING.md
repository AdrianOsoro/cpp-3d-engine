# How to read the engine

A short guide for going through the code. You do not need to read all of it, nor in one go. Paths are inside `engine/`, only `scripts/` lies beside it.

## Three things to know first

- **A `.hpp` file says what a part can do, the `.cpp` file beside it says how.** Read the `.hpp` first; often that is enough. The comment at
  its top says what the part is for.
- **Folders are layers.** Each may use only certain others, and a test (`tests/layers.cmake`) fails if one breaks that rule. So you can
  read a lower folder without knowing the upper ones.
- **One big class, several files.** Where one `.cpp` would be too long it is split: `world_loader.cpp` and `world_loader_*.cpp` are one class, and
  `view/world_loader_parts.hpp` says what each file does. In `card/`, `painter_parts.hpp` does the same for the painter and for
  `card_renderer.hpp`, and `view_state.hpp` beside it holds what belongs to a single view of the world.

## Our words, and the usual ones

The code says things in plain words. Whoever knows other engines will look for these:

| Here | Usually called | What it is |
|---|---|---|
| card | GPU | The graphics card. The folder `card/` is the rendering backend |
| painter | renderer, immediate interface | Draws what it is given for one picture: `platform/painter.hpp` is the interface, `card/card_painter.hpp` the one on the card |
| snapshot | render scene, extracted frame data | All that one moment shows, copied out of the game (`render/snapshot.hpp`); `CardRenderer` draws it |
| view | view, render view | One look at the world, with a camera, a size and pictures of its own (`render/view.hpp`, `card/view_state.hpp`) |
| picture | frame, render target, texture | What the player sees, or any image on the card |
| thing | entity | A number with data of any kinds in tables, as in every ECS (`things/things.hpp`). The kinds of data are the components |
| prefab, system, event | the same | `things/prefab.hpp`, `things/systems.hpp`, `things/events.hpp` |
| cell | voxel, block | One cube of a world made of cubes |
| section | chunk | 32 x 32 x 32 cells, packed and drawn as one (`voxel/section.hpp`) |
| region | region, streaming tile | 512 x 512 m of sections in one file |
| level | level of detail, LOD | The same land with cells of 1, 2, 4, 8 or 16 m (`view/levels.hpp`) |
| shape | triangle mesh | `view/shape.hpp`. A `Mesh` (`voxel/mesh.hpp`) is that of a section |
| model | box model | Boxes with joints (`view/model.hpp`), not a file from Blender: that becomes a shape |
| relief | normal map, height map | Which way a surface seems to lean at each point (`view/relief.hpp`) |
| pattern | detail texture | A fine picture that makes the colour of a material lighter and darker |
| covering | tiling material | A picture of a surface that repeats (`view/coverings.hpp`) |
| puffs | particles, soft billboards | Smoke, fire and sparks (`view/puff.hpp`, `card/puffs.hpp`) |
| probes | irradiance probes, probe grid | Points that know the light from all sides, for light that surfaces throw on each other (`view/bounced_light.hpp`) |
| surroundings | reflection probe, cube map | What smooth things mirror (`card/surroundings.hpp`) |
| mirrors | screen-space reflections, SSR | What wet ground and glass mirror of the picture itself |
| occlusion, soft shade | ambient occlusion, GTAO | Darker where things stand close together (`card/occlusion.hpp`) |
| casters, `stays` | shadow casters, static casters | What throws shadows, and what stands still, so that its shadow is kept |
| eye | auto exposure | Gets used to bright and dark (`view/eye.hpp`) |
| glow | bloom | Light round what is very bright (`card/glow.hpp`) |
| film | tone mapping | From light to screen colours, here AgX (`view/tone.hpp`) |
| smoothing over time | TAA | Calm edges with the help of earlier pictures (`card/time_smoother.hpp`) |
| share | render scale | How many of the pixels each way the scene is drawn with, before it is enlarged |
| hand in | submit | Giving the card its list of work |
| step | fixed tick, simulation step | 1/60 s of the world (`base/fixed_steps.hpp`) |
| job, errand | task, background task | The frame waits for a job (`base/jobs.hpp`), nobody for an errand (`base/errands.hpp`) |
| doll | ragdoll | A person who falls (`rigid/people/doll.hpp`) |
| zone | trigger volume | A place that notices who comes and goes (`rigid/effects/zones.hpp`) |
| knocks | contact events | What struck what and how hard, for sounds (`rigid/effects/knocks.hpp`) |
| deed | transaction | Changes to the cells that are all done or not at all (`change/changes.hpp`) |
| hands | block interaction | What a player does to the cell they look at (`hands/hands.hpp`) |
| lab | sandbox, test bed | Small scenes that each show and check one thing (`tools/lab/`) |

## Where to start

1. `tests/foreign/main.cpp`: a whole small game. This is what the engine looks like from outside.
2. `app/game.hpp`: the few functions that a game has, and what it may ask of the engine.
3. `app/loop.cpp`: `Loop::make_frame()` is the heart. One frame, from top to bottom.
4. `scripts/lab.sh`: small worlds that each show one thing. Choose one you like and read its file in `tools/lab/`.

## The folders, in a good order

| | Folder | Why now |
|---|---|---|
| 1 | `base/` | Small tools that all others use. Look at `maths.hpp` and `ints.hpp`, and come back for the rest when you meet it |
| 2 | `rigid/` | The physics; see the table below. `world.cpp`: begin at the bottom with `World::step()`, which names the steps in order |
| 3 | `platform/`, `app/` | What a window is, what a player can want, and the main loop |
| 4 | `voxel/` | Worlds made of cells: how they are packed (`section.hpp`) and become triangles (`mesh.hpp`) |
| 5 | `physics/`, `ways/`, `hands/`, `change/` | Walking in such a world, finding a way through it, changing it, and saving it |
| 6 | `minds/`, `things/`, `creatures/` | What creatures notice and choose (begin with `senses.hpp`). Everything that is not a cell, what happens to it, things made as a text says (`prefab.hpp`), and those who walk by themselves |
| 7 | `animation/` | Bones and their movements. Begin with `skeleton.hpp`; it says how the others follow. `tools/lab/people.cpp` uses all of it |
| 8 | `view/` | What is to be drawn: camera, light, models, and the land that loads round the player |
| 9 | `card/` | How it is drawn. The hardest folder, so it comes last. `shaders/` holds the programs that run on the graphics card |

`draw/`, `menu/` and `sound/` are easy and can be read at any time. `adapter/` and `tools/play/` belong to the test city.

## Inside `rigid/`, the physics

Three floors, and each knows only those below it: shapes, the world of bodies, and what is made with it. Whoever knows the first two can read each of
the others by itself. `engine_layers` checks that.

| Folder | Files | What for |
|---|---|---|
| `shapes/` | `touch`, `capsule`, `ground`, `ground_touch`, `outline` | Where two solids touch, or one touches the land |
| | `weight`, `ray`, `on_way` | How heavy something is; what a line or something fast meets |
| `world/` | `world.hpp` | All that a game can ask of it. Its `.cpp` is split: `world` (one step), `world_contacts` (who touches whom), `world_joints`, `world_carry` (pushes), `world_walls` (nothing fast flies through), `world_whole` (several solids as one body), `world_awake` (who sleeps), `world_ask` (questions such as "what is here?") |
| | `joint` | Hinges, sliders, welds and ropes |
| | `box_tree`, `box_row` | Who is near whom: a tree for all that stands or sleeps, a sorted row for all that is awake. Good to read for how the layout of memory makes a program fast |
| `people/` | `walker`, `walker_moves`, `way_map`, `doll` | Someone who walks, climbs and swims; how they find their way; people who fall |
| `vehicles/` | `car`, `tyre`, `gearbox` | Anything on wheels |
| `soft/` | `soft_body`, `soft_plans` | Cloth and jelly |
| `breaking/` | `breakable`, `break_plans`, `stress`, `block_solver` | What breaks where it bears too much |
| `effects/` | `pool`, `explosion`, `zones`, `knocks` | Water that carries, blasts that push, places that notice who comes, and what is to be heard when things hit |

`tools/lab/pendulum_on_a_cart.cpp` is a good first scene to read beside it: one slider, one hinge and one motor.

## One frame, from the key to the picture

The steps in their order, with the city in `tools/play/` as the game.

| | What happens | Where |
|---|---|---|
| 1 | Wait, if the player has set a limit; then measure how long the last frame took | `Loop::wait_for_limit()`, `Loop::begin_frame()` in `app/loop.cpp` |
| 2 | Read keys, mouse and gamepad | `SdlWindow::read_actions()` in `card/sdl_input.cpp` |
| 3 | The game turns the head, opens menus, and loads land | `CityGame::frame()` in `tools/play/game.cpp`, `WorldLoader::update()` in `view/world_loader.cpp` |
| 4 | The world moves on in steps of 1/60 s: none, one or several | `Loop::make_steps()` in `app/loop.cpp`, `CityGame::step()` in `tools/play/game.cpp` |
| 5 | The game says what is to be seen | `CityGame::draw()` in `tools/play/game.cpp`, `WorldLoader::choose()` in `view/world_loader_choose.cpp` |
| 6 | All of that is handed to the painter | `CardStage::show()` in `app/run.cpp` |
| 7 | The painter does the steps 8 to 11 | `CardPainter::draw()` in `card/card_painter.cpp` |
| 8 | Make lists of what to draw and send them to the card | `list_commands()`, `send_lists()` in `card/draw_lists.cpp` |
| 9 | Draw the world as the sun sees it, for the shadows | `Shadows::draw()` in `card/shadows.cpp` |
| 10 | Draw land, models, things, sky, water, glass | `draw_world()` in `card/draw_world.cpp` |
| 11 | Smooth the edges, add glow, turn light into colours, put menu and letters on top | `finish_picture()` in `card/finish_picture.cpp` |
| 12 | Show it | `SdlWindow::show()` in `card/sdl_window.cpp` |

Reading files and making meshes takes too long for a frame. That is done beside the frames, on other threads: `base/errands.hpp`.

## The tests of a part

All tests lie in `tests/`, named after what they test: `log_test.cpp` for `base/log`, `world_save_test.cpp` for `change/world_save`, `rigid_test.cpp` for
`rigid/`. `loading_test.cpp` and `land_changes_test.cpp` test the world loader, `window_test.cpp` the keys, and `card_*_test.cpp` the painter.
A test is also a good example of how a part is used. To find those of a part, search for its header, and run one by its name:

```bash
grep -l "view/world_loader.hpp" engine/tests/*.cpp
ctest --preset release -R engine_log_test --output-on-failure
```

[README.md](README.md) says why things are as they are, [ROADMAP.md](ROADMAP.md) what comes next.
