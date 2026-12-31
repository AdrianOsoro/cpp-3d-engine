# A 3D game engine in C++23

A 3D game engine, written from the ground up in C++23 and GLSL. It is to become a general engine for games of any kind, with an advanced
physics simulator and good graphics; physics and graphics carry equal weight. It is in development and not finished.

This repository holds the engine alone. Games made with it get repositories of their own.

![A city of blocks by a river, drawn by the engine](docs/melbourne.png)

*The largest test world: Melbourne, one block to the metre, drawn by the engine in real time. Map data © OpenStreetMap contributors (ODbL) and City of
Melbourne Open Data (CC BY 4.0).*

## What works today

- **Large worlds out of blocks**, loaded round the player while they move, with five levels of detail.
- **Drawing with the graphics card** through SDL3, or without one, for tests and pictures. Fewer pixels can be drawn and enlarged (AMD's FSR 1).
- **Light of a real day:** a sky with clouds, haze and a sun, whose soft shadows fall from buildings, trees and whatever moves; bright things glow.
- **Bodies that tumble, stack and roll** (rigid bodies), by a solver of our own. They are seen as outlines for now, in the lab.
- **Moving:** walking, jumping, climbing steps, swimming and flying, with boxes that fall and slide. The same input gives the same result on any number of threads.
- **Recording:** a game of any kind can be written down while it is played, and played again exactly.
- **Changing the world:** take blocks away, put them down, open doors. It is saved so that a crash or a power cut does not spoil it.
- **Many moving things**, creatures that walk by themselves, a menu, settings, and gamepads.
- **Finding faults:** a log, a profiler, a counter of memory requests, and tests with memory and race checks.

## What comes next

Models of any shape with real materials and textures, water that mirrors the sky, softer light in corners; then hinges, ropes and vehicles. The steps,
and when each counts as finished, are in [engine/ROADMAP.md](engine/ROADMAP.md), the technical goals in [engine/OBJECTIVES.md](engine/OBJECTIVES.md).

## Build and test

It is made on Fedora, with GCC 16 and CMake 3.28 or newer.

```bash
scripts/get-engine-packages.sh                             # SDL3 and the shader compiler, unpacked in build/packages; nothing is installed
cmake --preset release && cmake --build --preset release
ctest --preset release -L engine_alone --parallel 8        # needs neither a window nor a graphics card
```

`scripts/lab.sh` builds and starts the lab: small worlds that each show one thing the engine can do. It needs no map and no city.

`scripts/fly.sh` builds the engine and starts it in the test world. That needs the map data in `data/`, which is too large for this repository.

`scripts/readme-picture.sh` takes the picture above again, from the same place, whenever the graphics have changed.

## Where things are

| Folder | |
|---|---|
| [`engine/`](engine/README.md) | the engine: its parts, how a picture is made, measurements and known limits |
| [`src/`](src/README.md), `plugin/`, `config/`, `tests/` | the test world: the generator that made it, which can also build it in Minecraft |
| `scripts/` | everything that is started by hand |

What other people made, with versions and licences: [THIRD_PARTY.md](THIRD_PARTY.md).

## Where the people of the lab come from

Bodies, clothes and hair: MakeHuman, in the public domain (CC0). Their walk: *100STYLE* by Ian Mason, Sebastian Starke and Taku Komura, CC BY 4.0, changed.
[More](engine/tools/lab/people/CREDITS.md).

## Where the test world's data comes from

- Streets, railways, water, land use, buildings, names and places: © OpenStreetMap contributors, under the
  [Open Database License](https://www.openstreetmap.org/copyright).
- Building heights, trees, artworks, memorials and street furniture in the city: City of Melbourne Open Data, CC BY 4.0. Changed: joined with the map, turned to blocks.
- Heights of the land: SRTM, courtesy of NASA and the U.S. Geological Survey, from the Terrain Tiles on AWS. Changed: roofs and tree tops taken off, smoothed.
