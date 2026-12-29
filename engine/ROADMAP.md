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
- **Packages:** SDL3 and glslc, nothing else without the owner's yes.
- **Multiplayer:** not built yet, but kept possible: a fixed simulation step, input as plain actions, and a world whose changes are listed one by one.
- **Open until stage 7:** what the second game is.
