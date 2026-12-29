# Roadmap of the engine

Agreed with the owner on 29 December 2026. Every stage ends with something to see or to play.

| Stage | What is built | Finished when |
|---|---|---|
| 0. Foundation | World storage, region files, meshes, detail levels, loading, software drawing | All engine tests pass, in release and in debug with sanitizers |
| 1. Window | Window, keyboard, mouse, steady frame loop | You fly through a scene in a live window |
| 2. Graphics card | Drawing through SDL_GPU (Vulkan underneath) | The city runs at 60 frames a second and matches the software pictures |
| 3. Walking | Gravity, collisions, steps and stairs | You walk from a street up into a building |
| 4. First small game | Placing and removing blocks, simple text and menu, saving | A friend can play it without help |
| 5. Good looks | Textures, shadows of the sun, lamps, sky, water | Streets look right by day and at night |
| 6. Life and sound | Traffic and people of the replica in the engine, then sound | A city street moves and sounds alive, without Minecraft |
| 7. Any 3D game | Triangle models, animation, materials, better physics | A model made in Blender walks around |
| 8. Second game | Something small without blocks | It works without code for one game inside the engine |
| 9. Comprehensive engine | Editor, scripting, Windows version, multiplayer if wanted | Someone else makes a game with it |

## Rules

- Stages 1 to 3 may overlap. From stage 4 on, one stage is finished before the next begins.
- From stage 1 on there is always a version that can be played.
- A feature is added only when a game needs it.
- Every part is tested, and speed is measured before anyone tries to improve it.

## Decisions

- **Language:** C++23 everywhere. C only where another library or program must talk to us: SDL3 is a C library, and scripting (stage 9) may get a small
  interface of C functions. Shaders are GLSL, compiled by glslc.
- **Packages:** SDL3 and glslc, and for upscaling AMD's FSR 1 (see below), nothing else without the owner's yes.
- **Upscaling** (drawing fewer pixels and working out the rest), wanted by the owner on 29 December 2026. Behind an interface of our own, so that methods
  can be exchanged and no game depends on one. In this order:
  1. Now: the scene is drawn at a chosen share of the window's size (50 to 100 %), then made larger by FSR 1. That needs only the finished picture, runs on
     every graphics card, and is two header files under the MIT licence, which are kept in the project with their licence. Text and menus are drawn
     afterwards at full size. A setting "automatic" chooses the share by the time a frame takes.
  2. When things move (stage 6): a method that also uses the frames before, for a calmer picture. It needs depth, the movement of every pixel and a small
     shift of the camera in each frame. Candidate: FSR 2, whose shaders are open source as well. Measure first whether it is worth it.
  3. Not planned: FSR 4 (its present licence forbids changes to parts of it, and SDL_GPU offers no documented way to hand it our Vulkan device) and
     DLSS (NVIDIA cards only).
- **Multiplayer:** not built yet, but kept possible: a fixed simulation step, input as plain actions, and a world whose changes are listed one by one.
- **Open until stage 7:** what the second game is.
- **The owner writes the rendering code** from stage 5 on, step by step with explanations, beginning with ambient occlusion on block faces. Nobody builds
  that ahead of them. What draws today (`card/`, `draw/`) stays as the ground they build on.
