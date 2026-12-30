# Procedural Fantasy Capital: Build Specification

> This belongs to the test world, not to the engine, which is what this repository is about: see [README.md](README.md).

A C++20 program that generates a highly detailed 500x500 city and builds it inside Minecraft Java Edition.

Read this whole file before writing code. Work through the stages in section 10 in order, and stop for review after each one.

## 1. Goals

- The city looks hand-built by an experienced builder, both from the air and at street level.
- The same seed always produces the same city, block for block.
- All generation is in C++. The Java plugin only places blocks.
- Every building can be entered. No empty shells.

Out of scope: custom mobs, items or textures, infinite terrain, gameplay.

## 2. Architecture

    seed + config
         |
    C++ generator -> in-memory voxel grid -> validators -> PNG renders
                                                 |
                                            TCP client
                                                 |
                                  Paper plugin -> Minecraft world

### 2.1 C++ generator

- C++20, CMake, warnings enabled (-Wall -Wextra), sanitizers on in debug builds.
- Raw POSIX sockets. No networking library.
- Write to the voxel grid first. Never send blocks straight from generation code.
- The grid stores a small integer per cell that indexes a palette of full block states, such as `minecraft:oak_stairs[facing=north,half=bottom,shape=straight]`.
- Give each system its own random stream derived from the main seed, so changing the trees does not change the houses.

### 2.2 Paper plugin (Java)

- Listen on 127.0.0.1 only.
- Do socket work on a separate thread. Make all world changes on the server's main thread.
- Queue blocks and apply a configurable number per tick. Start at 5,000 and tune by measuring.
- Keep the affected chunks loaded while building.
- Place blocks with physics updates off, so sand does not fall and torches do not pop off halfway through.

### 2.3 Important: connected blocks

With physics off, Minecraft will not work out how neighbouring blocks connect. The generator needs a final pass that sets these states itself:

- stair corner shapes (inner and outer)
- fence, wall, glass pane and iron bar connections
- both halves of doors, beds and tall plants
- vine and ladder facing
- leaves set to persistent, so they do not decay

### 2.4 Protocol

- Length-prefixed binary messages with a version number in the handshake.
- Messages: HELLO, GET_PLAYER_POS, DEFINE_PALETTE, SET_BLOCKS, FILL_REGION, PROGRESS, DONE, ERROR.
- Handle partial reads and writes. Reject oversized messages and unknown block states with a clear error.
- Limit how many batches can be waiting, so the client cannot flood the server.

### 2.5 Suggested layout

    /plugin            Java Paper plugin
    /src/core          grid, palette, random streams, noise
    /src/terrain       heightmap, river, cliffs, water
    /src/city          districts, roads, plots
    /src/building      shape grammar, facades, roofs, interiors
    /src/landmarks     cathedral, castle, harbour, bridges
    /src/detail        weathering, props, plants, lighting
    /src/render        PNG output
    /src/net           protocol and client
    /config            seed, sizes, district palettes
    /tests             unit tests and validators

## 3. Terrain

- 500x500 area. The sea is to the south and a mountain rises to the north.
- About 120 blocks of height between sea level and the summit. Stay inside the world height limit.
- Combine several layers of noise: large shapes, ridges, then small surface variation.
- A river starts near the summit, drops over at least two waterfalls, passes through the city and reaches the harbour.
- Cut the slope into terraces with retaining walls, stairs and ramps. Buildings sit on terraces and never float or sink into hillsides.
- Mix cliff materials in bands and patches: stone, andesite, tuff, deepslate, cobblestone, moss.

## 4. City plan

Generate in this order: terrain, walls and gates, main roads, districts, side streets, plots, buildings.

- Main roads are 7 to 9 wide, streets 4 to 5, alleys 2 to 3.
- Roads follow the slope and curve. Avoid a square grid, except near the harbour warehouses.
- Every plot touches a road. Every building's front door faces one.
- Place landmarks first, so long streets end in a view of the cathedral, castle or sea.

| District | Location | Character | Main materials |
|---|---|---|---|
| Castle | Summit | Severe, defensive, tall | Stone bricks, deepslate, dark oak |
| Cathedral | Upper terrace | Pale, vertical, ornate | Calcite, diorite, quartz, stained glass |
| Nobles | Upper slopes | Symmetrical mansions, gardens | Smooth stone, brick, birch, copper |
| Market | Centre | Dense, colourful, busy | Timber frames, white terracotta, wool awnings |
| Crafts | By the river | Workshops, chimneys, waterwheels | Cobblestone, spruce, brick |
| Slums | Against the walls | Crooked, patched, crowded | Mixed planks, mud bricks, cobblestone |
| Docks | Waterfront | Warehouses, cranes, ships | Spruce, stripped logs, barrels, chains |

## 5. Building system

### 5.1 Shape grammar

Build each structure by splitting it into smaller parts:

    plot -> footprint -> wings -> floors -> bays -> features

- Footprints: rectangle, L, T, U, courtyard, or with a corner tower.
- Floors: ground floor 4 to 5 high, upper floors 3 to 4.
- Bays: each is 3 to 5 wide and holds a window, door, balcony, bay window or blank panel.
- In timber-framed buildings, upper floors stick out 1 block over the street.

### 5.2 Styles (at least 8)

Timber-framed townhouse, narrow merchant house, stone mansion, workshop with forge, warehouse, tavern, slum shack, watchtower. Add more if the city looks repetitive.

### 5.3 Facade depth

Use at least three layers of depth on every main wall:

1. Outer: pillars, beams, buttresses, window sills, balconies
2. Middle: the main wall surface
3. Inner: recessed windows and doorways

Hard rules:

- No flat, undecorated wall area larger than 5x5.
- Every building has a visible base, middle and top.
- Every window has a frame, plus a sill, shutters or a flower box.
- Every corner is marked by a pillar, beam or contrasting block.

### 5.4 Roofs

- Types: gable, hip, cross-gable, mansard, conical, spire.
- Overhang walls by at least 1 block, with contrasting trim along the edge.
- Vary the pitch using stairs, slabs and full blocks. Steep roofs suit this theme.
- Add dormers, chimneys with smoke, ridge details and patches of repair.

### 5.5 Interiors

- Every floor can be reached by working stairs with at least 2 blocks of headroom.
- Give rooms a purpose: kitchen, bedroom, shop, storage, study, workshop.
- Furnish each room to suit its purpose, with lighting.
- Rooms line up with the windows outside.

## 6. Landmarks

Write each one as its own module. Do not use the general house generator.

### Cathedral (about 90 long, 45 wide, 80 tall)
- Cross-shaped plan with a nave, side aisles, transept and rounded apse.
- Two front towers and a taller central spire.
- Flying buttresses that visibly meet the upper walls.
- Rose window about 13 blocks across, with a clear circular pattern.
- Ribbed vaulted ceiling, columns, pews, altar, organ and a crypt below.

### Castle (about 110x110)
- Outer and inner curtain walls that follow the terrain, with walkable tops, battlements and arrow slits.
- Gatehouse with portcullis and drawbridge.
- Keep with great hall, throne room, bedrooms, library, kitchen, armoury and dungeon.
- Towers of different heights and roof shapes. Avoid perfect symmetry.

### Harbour
- Stone quay, wooden piers, cranes, warehouses and a lighthouse.
- Three ships of different sizes with curved hulls, masts, rigging, sails and cabins.

### Bridges
- At least three: a grand stone bridge with arches, a covered bridge with shops, and a small wooden footbridge.

### Underground
- Sewers that follow the main roads, with entrances in alleys.
- A dwarven hall inside the mountain: huge columns, carved faces, lava light, a forge and a hidden route to the castle dungeon.

## 7. Detail and atmosphere

- **Weathering:** mix similar blocks using noise. Put moss and cracks low down and near water, and cleaner stone higher up.
- **Colour:** each palette has a main material (about 60%), a secondary (about 30%) and an accent (about 10%). Mix only blocks close in tone.
- **Streets:** mixed paving, gutters, steps, lamp posts, wells, carts, crates, signs, benches.
- **Market:** at least 20 stalls with different goods and awning colours, around a fountain.
- **Plants:** custom trees rather than the default shapes, plus ivy, hedges, window boxes, vegetable plots, noble gardens.
- **Lighting:** warm light on streets and in windows. Hide some light sources under carpets, slabs or leaves.
- **Small stories:** a half-repaired roof, a burnt house, washing across an alley, a hidden shrine. Include at least 10.

## 8. Rendering and self-review

The program must render the voxel grid to PNG without opening Minecraft:

- top-down map of the whole city
- isometric views from four directions
- front view of any chosen building
- horizontal and vertical slices for checking interiors

After generating anything visual, render it, look at the image and score it from 1 to 10 on:

1. Silhouette: is the outline interesting?
2. Depth: are there shadows and layers, or is it flat?
3. Palette: do the blocks work together?
4. Proportion: do doors, windows and floors fit a player's size?
5. Variety: does it look different from its neighbours?

List the three worst problems, fix them and render again. Do at least three rounds per building style. Do not move on if any score is below 7.

## 9. Automatic checks

Fail the build and print coordinates if any of these occur:

- floating blocks or buildings not supported by terrain
- buildings overlapping each other or a road
- a front door that cannot be reached on foot from the city gate
- a room or floor that cannot be reached
- a flat wall area larger than 5x5
- invalid block states or unconnected stairs, fences or panes
- different output from two runs with the same seed

## 10. Stages

Stop after each stage. Show the renders, say what is weak, and wait for approval.

| # | Stage | Done when |
|---|---|---|
| 1 | One block from C++ appears in game | Works after restarting both programs |
| 2 | Batched sending | A 100x50x100 test shape builds without the server freezing |
| 3 | Grid and PNG renderer | A render matches what appears in game |
| 4 | One perfect house | Scores 7+ on everything, with a full interior |
| 5 | All building styles | A row of 16 houses with no two alike |
| 6 | Terrain | Mountain, river, waterfalls and terraces look natural |
| 7 | Roads and plots | Every plot is reachable, shown on the map |
| 8 | One full district (Market) | Looks good at street level |
| 9 | Remaining districts | Each is recognisable without labels |
| 10 | Cathedral | Exterior and interior complete |
| 11 | Castle | Exterior and interior complete |
| 12 | Harbour, bridges, underground | All connected to the city |
| 13 | Detail pass | Weathering, props, plants, lighting, stories |
| 14 | Final checks | All checks pass and the full city builds from one command |

## 11. Working rules

- Pin compatible versions of Minecraft, Paper and Java, and record them in the README.
- Commit to git after every working stage.
- Explain major design choices before coding them.
- Do not leave placeholders or simplify a requirement silently. If something is too hard, say so and offer options.
- Prefer fewer, excellent things over many average ones.
- Only build in a new, disposable test world.
- Keep a PROGRESS.md with what is done, what is next and known problems, so a new session can continue.
