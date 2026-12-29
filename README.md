# mc-world

**The main project here is now the game engine, in C++23 and GLSL: see [engine/README.md](engine/README.md).**

A C++23 program that generates a fantasy capital and builds it in Minecraft Java Edition through a small Paper
plugin. The full specification is in [SPEC.md](SPEC.md), the byte format in [PROTOCOL.md](PROTOCOL.md), and the
current state in [PROGRESS.md](PROGRESS.md).

## Pinned versions

| Part | Version |
|------|---------|
| Minecraft client and server | 26.3 |
| Paper | 26.3 build 278 (stable), SHA-256 checked by `scripts/setup-server.sh` |
| Paper API | `io.papermc.paper:paper-api:26.3.build.278-stable` |
| Java | 25 |
| Gradle | 9.9.4, through the wrapper |
| C++ | C++23 (the owner's choice; SPEC.md says C++20), GCC 16, CMake 3.28 or newer |

## Use

    scripts/setup-server.sh                               # download Paper, install the plugin and settings
    cmake --preset release && cmake --build build         # fast build
    cmake --preset debug && cmake --build build-debug     # with sanitizers
    ctest --test-dir build                                # C++ tests
    scripts/e2e.sh                                        # checks everything on a throwaway server
    scripts/run-server.sh                                 # play: join localhost with a 26.3 client

You must accept the Minecraft EULA yourself in `server/eula.txt` before the server will start, and add yourself in
the server console with `whitelist add NAME` and `op NAME`. The world in `server/city` is disposable.

## Placing speed

Measured with `scripts/e2e.sh` on a Ryzen 7 PRO 250 (100x50x100 shape, 802,816 cells). A tick over 50 ms is lag.

| At most this many blocks per tick | Time | Slowest tick |
|-----------------------------------|------|--------------|
| 5,000 | 8.0 s | 4.7 ms |
| 40,000 | 1.0 s | 11.6 ms |
| no limit but 30 ms | 0.15 to 0.5 s | 56.8 ms |

There is no limit on the number of blocks any more: building may take 25 ms of a tick, and less when the server has much
else to do.

## The real Victoria

`scripts/play.sh PLAYER` opens a life-size replica of Melbourne, one block to the metre, which grows outwards from
Flinders Street. `scripts/play.sh PLAYER --invented` opens the invented world described below instead. Heights are true:
y is the height above the sea in metres.

The map data is not in this repository. It lies in `data/`, and `import_map` turns it into tiles.

### Where the map comes from

- Streets, railways, water, land use and buildings: © OpenStreetMap contributors, under the
  [Open Database License](https://www.openstreetmap.org/copyright).
- Building heights, trees, artworks, memorials and street furniture in the city: City of Melbourne Open Data, CC BY.
- Heights of the land: SRTM, courtesy of NASA and the U.S. Geological Survey, from the Terrain Tiles on AWS.

## The invented endless world

```bash
scripts/play.sh PLAYER --invented   # opens the newest world: updates everything, starts the server, keeps building round you
```

Logging in leads straight to the newest build. After the generator changes, regions near you that would now look different
are built again, **which also removes what players changed there**; `--keep` leaves them alone.

It also brings the world to life: cars, buses, lorries, people and animals round every player. They are never saved in the
world, and are gone when the program stops. By hand: `build/city live`.

To build with a server that is running already:

```bash
build/city explore PLAYER     # keeps building new regions round this player; Ctrl+C stops, run it again to go on
```

A region is 512x512 blocks. The old capital is region 0,0. Every second region each way holds a modern city (unless it is
open sea), joined by freeways; the regions between are countryside with villages, farms and smaller roads. Finished
regions that are up to date are recognised in the world itself and skipped. To look at one without the game:
`REGION=2,0 build/city render FOLDER map corner:0`.

## The real Victoria: where the data comes from

The replica is built from open data. These credits belong with every copy of the world and on a sign in it.

- Streets, buildings, names and places: © OpenStreetMap contributors, under the Open Database License (ODbL), openstreetmap.org/copyright. The extract of Australia is from Geofabrik, an earlier one of Melbourne from BBBike.
- Buildings with heights, trees, street furniture, works of art and memorials in the city: City of Melbourne Open Data, under CC BY 4.0. Changed: joined with the map, turned to blocks.
- Houses that the map does not have: Microsoft, GlobalMLBuildingFootprints, 12 November 2026, under CDLA-Permissive-2.0, cdla.dev/permissive-2-0; the text lies beside the data in data/footprints. Changed: walls made straight and square, and only those kept that touch nothing on the map.
- Heights of the land: SRTM, 1 arc second, by NASA and the USGS (public domain), with sea depths, from the Terrain Tiles on AWS. Changed: roofs and tree tops taken off, smoothed.

`build/import_map` turns the files in `data/` into tiles (`VICTORIA=1` for the whole state), `build/draw_map` draws them.

`build/check_tiles data/tiles report.csv` judges an import: unreadable or missing tiles, borders that do not agree, and land that
is far from the radar's heights. `config/towns.csv` lists the 100 largest cities and towns by the population that the map gives,
with the block at their centre; suburbs of Melbourne are not counted.
