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

## Architecture

What large commercial engines rely on, what we have of it, and when the rest comes. The owner asked for this on 29 December 2026: the engine is to be
robust and comprehensive. Each part is built when its stage needs it, and measured before and after.

| Idea | Known from | Here | When |
|---|---|---|---|
| Strict layers: the core knows nothing of a game | nearly all | Yes, checked by a test (`tests/layers.cmake`) | done |
| Fixed simulation step, drawing in between | nearly all | Yes, `base/fixed_steps` | done |
| Work spread over all threads | Naughty Dog, Unity | `base/jobs`, `base/errands`. Missing: jobs that wait for other jobs, and priorities | 4, once the profiler shows waiting |
| World loaded in pieces, with levels of detail | Unreal (World Partition) | Yes, `view/world_loader`, within a fixed amount of memory | done |
| Many draws in few calls to the card | most | Yes, indirect draws from shared buffers | done |
| Things as plain data in tables (ECS) | Unity (DOTS), Unreal (Mass) | Written and tested on branch `engine-things` | 6 |
| Built-in profiler, always on | Unreal (Insights) | Only times of whole frames | 4 |
| Record and replay of what a player did | id Software (demos), fighting games | The step repeats exactly; no recording yet | 4 |
| Changes to the world as one list | games with multiplayer | In work, `change/` | 4 |
| Textures and models prepared beforehand, exchanged while running | Unreal, Unity | No | 5 |
| Render graph: each pass says what it reads and writes | Frostbite | No. A few passes in a fixed order suffice today | 5, by the owner |
| What is hidden is not drawn, decided on the card | Unreal, Ubisoft | Only what lies outside the view is left out | 5, if measuring shows a need |
| Data that describes itself, for an editor and scripts | Unreal, Unity | No | 9 |

Not planned: inheritance trees of game objects, and a system of plugins loaded at run time. Both cost more than they bring in an engine of this size.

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

## What Windows would need

A list only, nothing of it is built (stage 9). Looked up on 29 December 2026 in the code of this branch and of `engine-stage4`. Effort: S is a small change in one
or two files, M a part of its own with tests, L work that also needs several rounds on a real Windows computer.

| What | Why | Effort |
|---|---|---|
| A Windows computer to try it on, with cards of AMD, NVIDIA and Intel sooner or later | Nothing here can start a Windows program, and drivers differ most of all | the owner's |
| Decide the compiler: MSVC, clang-cl, or MinGW from Linux | `-O3`, `-march`, `-Wall`, `-ffp-contract=off`, `gnu::` attributes are GCC's words; MSVC says `/O2 /arch:AVX2 /fp:precise /W4`. MinGW keeps our flags and builds here, but is a new package | M |
| SDL3 and zlib for Windows, and glslc on the building computer | `get-engine-packages.sh` fetches Fedora's. SDL offers ready Windows files | S |
| Start without a black text window, errors in a message box | Today everything that goes wrong is a sentence in the terminal. `SDL_ShowSimpleMessageBox` does it, and would help on Linux too | S |
| The check of the processor | `.preinit_array` exists only on Linux. A small starter program that asks and then starts the game is the plain way | S |
| Where the program lies, and where saves and settings go | `/proc/self/exe`, `XDG_DATA_HOME` and `HOME` become `SDL_GetBasePath` and `SDL_GetPrefPath`, or `%APPDATA%` | S |
| Saving safely (`base/sealed_file`, `change/world_save`, on `engine-stage4`) | `open`, `fsync`, `flock` and renaming over a file that is open: Windows has `FlushFileBuffers`, `LockFileEx`, `ReplaceFile`, and refuses to rename or delete what is open. The tests that cut power in the middle have to be written anew | M to L |
| Paths and names with letters beyond ASCII | `path.string()` gives the system's old alphabet there; user folders are often called so | S |
| The graphics card | SDL_GPU with Vulkan and our SPIR-V runs on Windows where the driver has Vulkan, which those of the three makers do. Direct3D 12 would need every shader a second time, as DXIL: only if Vulkan turns out not to suffice | S to try, L with Direct3D 12 |
| Shell scripts: `fly.sh`, `package.sh`, `check-package.sh`, `play.sh` | A `.zip` with an `.exe` that finds its regions itself. `drive.cpp` reads its memory from `/proc`, tests use `fork` and `dlfcn.h` | M |
| The same walk, the same hashes | `sin`, `cos`, `exp` come from the system's library, and Windows rounds some of them otherwise in the last bit. Saves are not touched by that. Recordings, and multiplayer between systems, would need our own versions of the few functions in `physics/` | M |
| Windows warns of unknown programs | SmartScreen shows a warning until a program is signed; a signature costs money each year | the owner's |

In this order: compiler, SDL3, a window that opens, loading and walking, saving, the archive. The first four need no change to how the engine is built up.
