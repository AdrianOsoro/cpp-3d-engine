# Game engine technical objectives

29 Dec 2026 · @Adrian

## The bar

An engine is commercial grade when a paying player can run a finished game on it for hours, on hardware you have never seen, and you can diagnose what goes wrong. There is no certificate for this. The numbers below are proposed targets; set the final ones on your chosen minimum PC.

One person will not match the breadth of Unreal or Unity, which are the work of large teams over many years. One person can reach commercial quality for one kind of game, here a block world. Each section therefore separates what is required to ship from what adds breadth.

| Quality | Target |
|---|---|
| Frame rate | 60 fps at 1080p on the minimum PC |
| Slow frames | 99th percentile under 16.67 ms; no frame over 33 ms in normal play |
| Stability | 8-hour soak test with no crash and no steady memory growth |
| Start-up | Main menu within 5 s from an SSD |
| World loading | Playable within 10 s; no visible hitch while streaming |
| Saves | No corrupted save after 1,000 forced kills during saving |
| Diagnosis | Every crash gives a readable call stack, log and build number |
| Repeatable builds | One command goes from clean checkout to packaged game |

## Frame budget

The CPU and GPU work in parallel, so each gets its own 16.67 ms.

| CPU work | ms | GPU work | ms |
|---|---|---|---|
| Input and game logic | 2.0 | Shadows | 2.5 |
| Entities and AI | 2.0 | Solid geometry and lighting | 5.0 |
| Physics | 2.0 | Ambient occlusion | 1.5 |
| Animation | 1.0 | Water, glass, particles | 1.5 |
| Culling and draw list | 2.0 | Post-processing | 1.5 |
| Graphics API submission | 2.0 | UI | 0.5 |
| Streaming and audio | 1.0 |  |  |
| Reserve | 4.67 | Reserve | 4.17 |

## Foundations

The loop, platform layer, file loading and jobs already work. What remains is measurement, memory control and job dependencies.

### Main loop

- [x] After the 8-step catch-up limit is hit, discard the leftover time
- [x] Interpolate every moving object and the camera between the last two simulation states
- [x] Skip interpolation after a teleport, so objects do not streak across the screen
- [x] Handle minimise, focus loss, resize, monitor change and sleep without a crash or time jump
- [x] Support vsync on, vsync off and a frame limiter

### Profiling and logging

- [x] Scoped CPU timers with nesting and thread names, costing under 1% of the frame
- [ ] GPU timestamp queries per pass, read back a few frames later so the CPU never waits
- [x] On-screen graph with average, 99th percentile and maximum
- [x] Capture export to a timeline viewer such as Tracy or the Chrome trace format
- [x] Log levels, categories, timestamps and thread ids, with the last 5 log files kept
- [x] Log written by a background thread and flushed on a crash
- [x] Asserts that print the expression, file, line and call stack

### Memory

- [ ] Every allocation tagged by system, with live totals on screen
- [ ] A hard budget per system, with a warning at 90%
- [x] Zero general heap allocations in a steady-state frame, checked by a counter in debug builds
- [ ] Per-thread frame arenas, added where the counter shows a need
- [ ] Pool allocators for fixed-size objects such as chunks
- [ ] Leak report at shutdown

### Jobs

- [x] Dependencies through atomic counters: a job starts when its counter reaches zero
- [x] A thread waiting on a counter runs other jobs, so the pool cannot deadlock
- [x] At least two priorities: needed this frame, and background
- [ ] A queue per worker with work stealing, once the profiler shows contention
- [x] Blocking file reads kept off the job workers
- [x] Cancellation, so chunks the player has left behind are not built
- [x] ThreadSanitizer passes on the job tests

```cpp
JobCounter generated, lit;
jobs.run(generate_chunk, &generated);
jobs.run_after(generated, light_chunk, &lit);
jobs.run_after(lit, build_mesh, &meshed);
```

### Input

- [x] Game code reads named actions (“jump”), never keys
- [x] Rebinding for keyboard, mouse and gamepad, saved per player
- [x] Dead zones, response curves and hot-plugging for gamepads
- [x] Input recording and playback, which also powers the automated tests

## Resources and asset pipeline

The game should never load a PNG or a model source file. An offline tool converts sources into files the engine can read almost directly into memory.

### Runtime resources

- [ ] One handle type per resource (mesh, texture, material, sound, animation), each with index and generation
- [x] Handles are distinct C++ types, so a mesh handle cannot be passed as a texture
- [ ] Load states: queued, loading, ready, failed
- [ ] A visible placeholder for anything missing or still loading
- [ ] Deferred destruction: GPU memory is freed only after the GPU finishes every frame that used it
- [ ] Asynchronous loading with priorities and a per-frame upload limit in bytes
- [ ] Least-recently-used eviction when a budget is reached

### Asset converter

- [ ] Command-line tool that turns sources into packed runtime files
- [ ] Stable asset ids, so moving a file does not break references
- [ ] Content hash and dependency graph, so only changed assets are rebuilt
- [ ] Same input always produces byte-identical output
- [ ] glTF 2.0 import for models, skeletons and animations
- [x] Mipmaps generated in linear space for colour textures
- [ ] Block compression: BC7 for colour, BC5 for normals, BC4 for single channel, BC6H for HDR
- [ ] Mesh optimisation for vertex cache and overdraw
- [ ] Shaders compiled offline, with reflection used to check bindings at build time
- [ ] Version number in every runtime file; old versions are rebuilt, never guessed at

### Packaging and hot reload

- [ ] Archive format with a table of contents, alignment and per-block compression (LZ4 or Zstandard)
- [x] Loader validates every size and offset, so a damaged file cannot crash the game
- [ ] Shaders, textures and tuning data reload in under 1 s while the game runs
- [ ] A failed reload keeps the old version and shows the error

## Renderer

The draw list and sorted passes exist. The path from here is debug lines, then correct lighting, then a frame graph, then GPU-driven drawing. Work through the stages in order.

### Stage 1: See what is happening

- [x] Debug lines, boxes, spheres and text, with and without depth testing
- [ ] Views for wireframe, normals, overdraw, chunk borders and mip level
- [x] Graphics API validation layer on in debug builds, with zero messages
- [x] Names on every GPU resource and pass, visible in RenderDoc

### Stage 2: Correct image

- [x] Lighting computed in linear space; colour textures sampled as sRGB
- [x] HDR colour target (16-bit float), exposure, then tone mapping
- [x] Reversed depth with a 32-bit float buffer, which greatly reduces distant flicker
- [x] Mipmaps and anisotropic filtering on block textures, without bleeding between tiles (use a texture array)
- [x] Physically based materials: GGX distribution, Smith visibility, Schlick Fresnel
- [x] Image-based ambient light from the sky
- [x] Cascaded shadow maps for the sun, 3 to 4 cascades, snapped to texels so edges do not shimmer
- [x] Ambient occlusion: baked per block corner first, screen-space after
- [ ] Glass and water sorted within a chunk, or order-independent transparency

### Stage 3: Frame graph

Each pass declares what it reads and writes. The graph works out pass order, resource barriers and which temporary textures can share memory.

```cpp
graph.add_pass("shadows", [&](PassBuilder& pass) {
    shadow_map = pass.create_depth({2048, 2048, 4});
    return [=](CommandList& commands) { draw_shadow_casters(commands); };
});
graph.add_pass("solid", [&](PassBuilder& pass) {
    pass.read(shadow_map);
    hdr = pass.write(hdr);
    return [=](CommandList& commands) { draw_solid(commands); };
});
```

- [ ] All passes go through the graph; no hand-written barriers elsewhere
- [ ] Unused passes are removed automatically
- [ ] Temporary textures share memory where lifetimes do not overlap
- [ ] GPU time per pass appears in the profiler without extra code

### Stage 4: Many lights and effects

- [x] Clustered lighting: split the view into a 3D grid and store a light list per cell
- [x] 1,000 small lights in view within the lighting budget
- [ ] GPU particles updated in a compute shader
- [ ] Sky, fog, volumetric light, water, bloom
- [ ] Motion vectors for everything that moves
- [ ] Temporal anti-aliasing, then an upscaler (FSR, DLSS or XeSS), which needs those motion vectors

### Stage 5: Scale

- [ ] Frustum culling, then occlusion culling against a depth pyramid
- [ ] Indirect drawing: a compute shader culls and writes the draw arguments
- [x] Level of detail for distant chunks, with no cracks at the borders
- [x] Large shared vertex buffer with sub-allocation, instead of one buffer per chunk
- [ ] Command recording on several threads, if the API allows it and the profiler shows a need
- [ ] Pipelines compiled before play, so a new material never causes a stutter
- [ ] Dynamic resolution that holds the GPU inside its budget

### Robustness

- [x] Lost graphics device: recover, or exit with a clear message and the save intact
- [ ] Out of GPU memory: drop texture quality instead of crashing
- [ ] Quality presets, with a sensible one picked on first run
- [ ] Tested on NVIDIA, AMD and Intel GPUs

### Breadth, not required

Ray-traced shadows and reflections, dynamic global illumination, virtual geometry and virtual texturing.

## World, entities, physics and saving

The ECS is written but not in main, so it is the largest unproven part of the design. Put one walking creature through it before extending it.

### Block world

- [x] Palette compression: each chunk stores a short list of block types and small indices into it
- [x] Greedy meshing, merging equal neighbouring faces
- [x] Sun and block light by flood fill, with a correct removal pass when a light goes out
- [x] A block edit appears on screen within 2 frames, borders included
- [x] Chunks load nearest first, weighted towards the view direction
- [x] Separate load and unload distances, so chunks do not flicker at the edge
- [ ] Same seed gives the same world on every machine and thread count
- [x] Camera-relative rendering: 32-bit floats step by about 2 mm at 16 km and 6 cm at 1,000 km from the origin

### Entities (ECS)

- [x] Entity ids with generation counters, used in the running game
- [x] Structural changes (create, destroy, add, remove) queued during iteration and applied at a fixed point
- [x] Each system declares what it reads and writes; systems that do not conflict run in parallel
- [x] Parent and child transforms, updated in depth order
- [ ] Component reflection: one description drives saving, the editor and networking
- [x] Prefabs with per-instance overrides
- [x] Events with a defined lifetime and order
- [x] 10,000 moving entities within the 2 ms entity budget

### Physics

- [x] Swept character collision against blocks, with no tunnelling at maximum speed
- [x] Step-up, slopes, ladders, swimming, crouching and moving platforms
- [x] Ray, box and sphere queries with layer filters
- [x] Trigger volumes with enter and leave events
- [x] Broad phase for entities: a spatial hash grid or dynamic bounding-volume tree
- [x] Rigid bodies: contact manifolds, sequential impulses, warm starting, friction, sleeping
- [x] Continuous collision for fast objects
- [x] A stack of 10 boxes stays still and goes to sleep

For full rigid bodies, integrate Jolt Physics unless writing a solver is a learning goal. A stable solver is a project of its own.

### Saving

- [ ] Format version in every file, with a tested upgrade path from each released version
- [x] Atomic write: write a temporary file, flush it to disk, then rename it over the old one
- [x] Checksum on each region, with a backup used when it fails
- [ ] Region files grouping many chunks; only changed chunks rewritten
- [ ] Saving runs in the background from a consistent snapshot, adding under 1 ms to the frame
- [x] Clear handling of a full disk and a read-only folder

## Animation, audio, AI, UI and networking

Sound and basic animation are required to ship. Networking is optional, but decide on it early because it changes how game state is stored.

### Animation

- [ ] Skeletons and clips imported from glTF
- [ ] GPU skinning with 4 bone weights per vertex
- [ ] Rotation blending with normalised quaternions, always along the shorter path
- [ ] State machine with timed cross-fades
- [ ] Blend spaces, for example idle to walk to run by speed
- [ ] Layers and masks, so the upper body can act while the legs walk
- [ ] Animation events for footsteps and hits
- [ ] Two-bone inverse kinematics for feet and hands
- [ ] Clip compression with a measured maximum error
- [ ] Lower update rates for distant characters

### Audio

- [ ] Audio callback never locks, allocates or reads files
- [ ] Commands reach it through a lock-free single-producer, single-consumer ring buffer
- [ ] 48 kHz output with 256-frame buffers (5.3 ms each) and no dropouts under full load
- [ ] Mixer buses for master, music, effects and voice
- [ ] 3D position, distance falloff and panning
- [ ] Voice limit with priorities; quiet sounds become virtual
- [ ] Music streamed from disk
- [ ] Short volume ramps on start and stop, so there are no clicks
- [ ] Reverb zones and muffling behind walls
- [ ] Output device changes handled during play

miniaudio is a sound choice for device output while you write the mixer.

### AI

- [ ] A* on the block grid, with jump and fall costs
- [ ] Hierarchical paths across chunks for long distances
- [ ] Path requests run as jobs with a per-frame limit
- [ ] Paths repaired when blocks change
- [ ] Local avoidance between creatures
- [ ] Behaviour trees or utility scoring, defined in data
- [ ] Sight and hearing with staggered updates
- [ ] Debug view of each creature’s path, target and current decision

### Game UI

- [ ] Layout that works from 1280×720 to 3840×2160 and at ultrawide ratios
- [ ] Full control by keyboard, mouse or gamepad
- [ ] UTF-8 text with font fallback, plus proper shaping (HarfBuzz) for languages that need it
- [ ] All text in string tables, never in code
- [ ] Accessibility: text scaling, subtitles, colour-independent cues, reduced motion, hold-or-toggle options

### Networking, if you want multiplayer

- [ ] Dedicated server that runs without a window or graphics card
- [ ] Server decides all results; clients send inputs, not outcomes
- [ ] Client prediction and correction for the local player
- [ ] Interpolation of remote players from buffered snapshots
- [ ] Delta compression and area-of-interest filtering
- [ ] UDP packets under about 1,200 bytes, with optional reliability per message
- [ ] Every received value range-checked, and the packet parser fuzzed
- [ ] Playable at 150 ms round trip with 5% packet loss
- [ ] Protocol version check when joining

## Tools and scripting

Tools decide how fast content gets made. Start with in-game panels and grow them into an editor only when content creation becomes the bottleneck.

### Developer tools

- [ ] Console with commands and typed variables that can be changed while running
- [x] Entity inspector generated from component reflection
- [x] Free camera, pause, single step and slow motion
- [x] Live panels for memory, jobs, chunks, draw calls and streaming
- [ ] Developer tools removed or locked in the release build

Dear ImGui suits these panels well and keeps your own UI work for the player.

### Editor

- [ ] Runs on the same engine code as the game
- [ ] Move, rotate and scale handles with snapping
- [ ] Undo and redo for every operation, built on commands
- [ ] Play in the editor, then return to the exact earlier state
- [ ] Scene and prefab files as text that merges cleanly in Git
- [ ] Asset browser with previews
- [ ] Autosave and recovery after a crash

### Scripting

- [ ] One embedded language, with Lua the usual small choice
- [ ] Scripts access entities through handles, never raw pointers
- [ ] A script error shows file and line, disables that script and leaves the game running
- [ ] Hot reload that keeps game state
- [ ] Time and memory limits per script
- [ ] For player mods: no file, network or process access by default

## Quality and shipping

This section separates a commercial engine from an impressive demo more than any graphics feature does.

### Automated tests

- [ ] Unit tests for maths, containers, handles, allocators, jobs and file formats
- [x] Replay test: recorded input gives the same world hash on every run of the same build
- [x] Image tests: fixed scenes compared with approved pictures, with a small tolerance
- [ ] Performance test: a fixed fly-through of the big city that fails on a 5% regression
- [ ] Fuzzing for every loader: saves, assets, configuration and packets
- [ ] Old save files from every release kept and loaded in tests
- [ ] Overnight soak test with a bot that walks, builds and saves

### Continuous integration

- [ ] Every push builds debug and release on each supported platform and compiler
- [x] Warnings treated as errors in your own code
- [ ] AddressSanitizer with UndefinedBehaviorSanitizer in one build, ThreadSanitizer in a separate one
- [ ] Static analysis with clang-tidy
- [ ] Dependencies pinned to exact versions, with licences recorded
- [x] A check that lower layers never include headers from higher ones

### Crash handling

- [ ] Crash handler writes a minidump, or the platform’s equivalent, from outside the damaged process where possible
- [ ] Debug symbols archived for every released build
- [ ] Report includes build number, GPU, driver, settings and the end of the log
- [ ] Reports sent only with the player’s consent
- [ ] Safe-mode start with default settings after repeated crashes

### Release

- [ ] Installs and runs on a clean machine with no developer tools
- [x] Settings and saves stored in the correct per-user folders
- [x] Works from paths with spaces and non-English characters
- [ ] Signed builds where the platform expects them
- [ ] Store integration behind an interface, so the game also runs without it
- [ ] Patches that download only what changed

Consoles need an approved developer account, special hardware and certification. Their detailed requirements are confidential, so a clean platform layer is the only preparation you can do now.

### Documentation

- [ ] One page per system: purpose, threading rules, ownership and limits
- [ ] A short record of each major design decision and its reason
- [x] A sample game that uses only the public engine interface

## Milestones

Finish each milestone by passing its test, not by completing every box in a section. Milestones 1 to 7 make a shippable single-player engine; 8 is breadth.

| # | Milestone | Main work | Passes when |
|---|---|---|---|
| 1 | Visible | Save versioning, profiler, log, debug lines, basic CI | A slow frame in the big city can be traced to one named function or pass |
| 2 | Alive | ECS in main, one creature, entity collision, interpolation | 1,000 creatures walk the city at 60 fps |
| 3 | Fed | Handles, deferred destruction, asset converter, textures, glTF, hot reload | An edited texture appears in the running game in under 1 s |
| 4 | Lit | Linear HDR, materials, sun shadows, frame graph | Image tests pass on three GPU makers |
| 5 | Expressive | Animation, audio, pathfinding, game UI | A stranger plays for 15 minutes without help |
| 6 | Large | Occlusion culling, indirect drawing, level of detail, job dependencies | Double the view distance inside the same frame budget |
| 7 | Shippable | Crash reports, soak test, save upgrades, packaging, accessibility | Ten outside testers play 2 hours each with no lost saves and every crash diagnosed |
| 8 | Broad | Editor, scripting, networking, advanced lighting | A second, different game ships on the engine |

## Start here

1. Discard leftover time after the 8-step limit.
2. Add a version number to the save file, and make the write atomic.
3. Write the debug line renderer.
4. Finish the CPU profiler, then add GPU timestamps.
5. Put one creature in main through the ECS.
