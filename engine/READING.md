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
