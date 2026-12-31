# Our 3D engine

**The engine in `engine/` is the main project:** a general 3D engine with an advanced physics simulator and good graphics, in C++23 and GLSL, for games of any kind. Physics and graphics carry equal weight. The Melbourne world and the Minecraft generator are its largest test scene. This repository is for the engine alone: games get repositories of their own, so nothing that only one game needs belongs here. No new city, traffic or Minecraft features unless the owner asks; fix bugs there only when they lose data or block the engine.

- Work on the engine: read `engine/README.md`, `engine/ROADMAP.md` (the steps A to H, one after another) and `engine/OBJECTIVES.md` (its wording is the owner's; only tick boxes that a test has shown).
- Work on the generator: the sections "Start of every session", "Minecraft pitfalls" and "End of every stage" below, and `SPEC.md`.
- The other sections hold for both.

## Commands for the engine

```bash
scripts/get-engine-packages.sh --checks   # SDL3, glslc and Vulkan's checks, unpacked in build/packages; nothing is installed
cmake --preset release && cmake --build --preset release
ctest --preset release -R '^engine' --output-on-failure    # with window and graphics card
ctest --preset release -L engine_alone --parallel 8        # without either, as on GitHub
scripts/fly.sh                                             # walk and fly through the city
```

The same with `debug` (sanitizers and Vulkan's checks) and `threads` (races).

## Rules for the engine

- Strict layers, checked by `engine/tests/layers.cmake`. Only `card/` knows SDL; only `adapter/` knows the city.
- One step at a time, in small pull requests that each leave a version that runs. The owner merges.
- Measure before and after; the budgets are in `engine/OBJECTIVES.md`.
- For everything visible: make the picture, look at it, name its three worst faults, fix them, compare again.
- Explain decisions to the owner in plain words, with a picture or something to run.
- Before planning, writing or reviewing any rendering, shader, material, texture
  or lighting code, read docs/RENDERING.md and follow it. If a request conflicts
  with it, tell me before writing code.

# The generator

C++23 generator that builds cities in Minecraft Java through a small Paper plugin.

## Start of every session

1. Read `PROGRESS.md` to find the current stage. If it does not exist, this is Stage 1: create it.
2. Read SPEC.md sections 1, 2, 10 and 11, plus the sections for the current stage. In Stage 1, read all of it.
3. Run `git status` and the tests. If something is already broken, report it before adding anything.
4. State the goal for this session in one or two sentences, then begin.

`SPEC.md` says what to build. This file says how to work. If they conflict, or the spec looks wrong, stop and ask.

## Commands

Set these up in Stage 1 and keep this section accurate if anything changes.

```bash
# C++ generator (run from the repo root)
cmake --preset debug             # configure, with sanitizers
cmake --build --preset debug
ctest --preset debug --output-on-failure

cmake --preset release           # use for full city builds
cmake --build --preset release

# Paper plugin
cd plugin && ./gradlew build
```

- Both presets set `CMAKE_EXPORT_COMPILE_COMMANDS=ON` for clangd.
- The machine runs Fedora. Install packages with `dnf`, and ask before using `sudo`.

## Architecture rules

- **The generator is a standalone library.** Nothing in `core`, `terrain`, `city`, `building`, `landmarks` or `detail` may include code from `net` or `render`, or depend on Minecraft running.
- **Everything goes through the voxel grid.** Generation code never sends blocks directly.
- **The grid can be saved to a file and loaded back.** The future engine will read that file.
- **The Java plugin stays small.** It receives, checks, queues and places blocks. No generation logic in Java.
- **World changes happen on the server's main thread only.** Socket work happens on a separate thread.
- **The server listens on 127.0.0.1 only.** Never bind to 0.0.0.0.

## Determinism

The same seed and config must give an identical grid every time.

- Use the project's own seeded random streams. Never use `rand()`, `std::random_device` or the current time in generation code.
- Do not use `std::uniform_int_distribution` or similar: results differ between standard libraries. Use the helpers in `core`.
- Never let the iteration order of an `unordered_map` or `unordered_set` affect output.
- If generation becomes multithreaded, results must not depend on thread timing.

## C++ style

- C++23. No warnings with `-Wall -Wextra -Wpedantic`.
- RAII for memory, files and sockets. No raw owning pointers and no manual `new` or `delete`.
- Prefer plain structs and free functions. Add inheritance or templates only when there is a clear need.
- `PascalCase` types, `snake_case` functions and variables, `kPascalCase` constants, trailing `_` on private members.
- Use fixed-width integers for grid data and the protocol. Write out byte order explicitly.
- Bounds-check grid access in debug builds.
- Check every system call. Handle partial `send` and `recv`, `EINTR` and disconnects.
- Comments explain why, not what.
- Name important numbers or put them in `config/`. No unexplained constants.
- Ask before adding any dependency. Say what it does and what the alternative would be.

## Minecraft pitfalls

- Coordinates: Y is up, north is -Z, south is +Z, east is +X, west is -X.
- Check the world height limits at runtime. Do not assume them.
- Blocks are placed with physics off, so the generator must set all connection states itself (SPEC.md 2.3). Check this first if stairs, fences or panes look wrong.
- Use full block states, not just block names.
- Do not guess block names, block states or Paper API methods. Check them against the pinned version.
- Players are about 1.8 blocks tall and need 2 blocks of headroom.

## Visual work

Code that compiles is not finished. For anything visible:

1. Generate it and render it to PNG.
2. Open the image and look at it. Never judge a building from its code.
3. Score it using SPEC.md section 8 and name the three worst problems.
4. Fix them, render again and compare.

Do at least three rounds per building style. Give honest scores: 7 means a skilled builder would keep it. Save renders in `renders/stage-NN/` so progress can be compared.

Common failures to look for: flat walls, identical neighbours, roofs at one height, noisy block mixes, windows with no depth, and doors or floors at the wrong scale.

## Testing

- Unit test: random streams, noise, grid, save and load, protocol encoding, connection states.
- Run the validators in SPEC.md section 9 on every full generation.
- When fixing a bug, first write a test that fails because of it.
- Never delete, skip or weaken a test or validator to make it pass. If one is wrong, explain why and ask.
- Report results exactly. If something was not run or not checked in game, say so.

## Debugging

- Reproduce the problem with a fixed seed and the smallest possible area.
- Find the cause before changing code. Do not stack up guesses.
- After two failed fixes, stop and explain what is known, what was tried and what to check next.
- For visual bugs, first find out whether the grid is wrong (check the render) or the placement is wrong (compare with the game).

## Performance

- Measure before optimising, and give before and after numbers.
- Release builds should generate the full grid in under 60 seconds.
- The server should stay close to 20 ticks per second while blocks are being placed.

## Safety

- Only build in the disposable test world. Never touch another world or save folder.
- Ask before deleting files outside build folders, rewriting git history or force pushing.
- Commit and push working branches often.
- Do not commit the server folder, worlds, build output or secrets. Keep `.gitignore` up to date.

## Scope

- Work on the current stage only. Put ideas for later in `PROGRESS.md`.
- Make the smallest change that does the job properly. Do not refactor unrelated code.
- No placeholders, stubs or silent simplifications. If a requirement is too hard, say so and offer options.

## End of every stage

1. All tests and validators pass, with no warnings.
2. Commit with a clear message, such as `stage 4: add recessed windows and dormers`.
3. Update `PROGRESS.md` using the format below.
4. Show the renders, say what is still weak, explain the main design choices and give exact steps to view it in game.
5. **Stop and wait for approval before the next stage.**

```markdown
# Progress
Current stage: N - name (in progress | waiting for approval)
Pinned versions: Minecraft / Paper / Java
Test seed:

## Done
## Next
## Known problems
## Decisions (what and why)
## Ideas for later
```

## Keeping this file useful

When the user corrects the same mistake twice, suggest a short rule to add here. Keep this file under 200 lines, and put detail in `SPEC.md`.
