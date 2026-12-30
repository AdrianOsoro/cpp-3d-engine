# Progress

> This belongs to the test world, not to the engine, which is what this repository is about: see [README.md](README.md).

Current stage: the endless world (in progress): roads that never end, then Melbourne. The owner asked for work to go on without stopping
between stages, and for each working part to be pushed to GitHub.
Pinned versions: Minecraft 26.3 / Paper 26.3 build 278 / Java 25. Plugins: config/plugins.txt.
Test seed: 1

## Done

- One block, batched sending, PNG renderer, land, roads, plots, houses in seven districts, market, city wall,
  bridges, cathedral, castle, harbour with three ships and a lighthouse, street furniture, trees.
- An endless world: modern cities, countryside, villages, farms, freeways, paved and dirt roads, footpaths.
  `city explore PLAYER` builds it round the player.
- Modern cities of planned blocks: schools, shopping centres, hospitals, stadiums, bus and fuel stations, a railway station,
  parks, towers and houses, with green outskirts. Every place in them can be walked to.
- Coasts with beaches, piers, marinas, lighthouses, resorts, islands, cliffs and canyons. Freeway interchanges with ramps,
  rest areas, railways, tunnels and bridges.
- Traffic, people, animals and ships move round every player (`city live`, started by `scripts/play.sh`): in a city street
  about 260 people, 165 of them within 48 blocks, and 50 vehicles, at 20 ticks a second (11 ms each; 47 ms while
  regions are being built at the same time, which leaves little room) on a busy laptop. How it looks in motion has only been judged from still pictures. How many people there are is set in `config/life.txt`.
- A crash of the server, the programs or the terminal leaves no half-built region that looks finished and no process behind.
- `scripts/play.sh PLAYER` opens the newest world in one step, and logging in leads to the newest build. Out-of-date regions
  are recognised by a fingerprint under their bedrock and built again (which removes players' changes there; `--keep` does not).
- `scripts/e2e.sh` builds on a real, throwaway server and reads every block back. `CITY=1` does the whole capital.
- `city check` runs the checks of SPEC.md section 9.

## Next

- Roads never end (the owner's wish after playing): no dead ends, turning circles or closed rings; every road goes on into
  another through a proper junction, joined neatly. Traffic on the left at the same time.
- The capital without faults, with its underground; farms, airports, seaports and leisure places.
- Melbourne in region -2,0 and a shopping centre beside it; suburbs, bush and its animals.
- Working people and open shops, pets, more vehicles, police and fire brigade, buses, trams and trains, driving and buying.

## Known problems

- `city check` fails: 404 floating pieces, 561 places out of reach (mostly tower floors), 3 ship cabin doors,
  9 flat walls. Some of the 561 may be attics or the check being too strict; not yet sorted.
- `city check` only knows the capital. Modern cities and countryside have no automatic checks yet.
- Roads: 68 of 88 dirt tracks near the start end in the open, some city streets stop at the city's edge, the outer streets
  of a city form a closed square, and the freeways end in a turning circle at the capital. Vehicles turn round there.
- Vehicles do not use the ramps and rest areas yet, and still drive on the right.
- No building has been scored against SPEC.md section 8 yet.

## Decisions (what and why)

- C++23, an endless world, no stops between stages: the owner asked for these after SPEC.md was written, so they win
  over its C++20, 500x500 and stop-after-each-stage lines.
- Leaves store their distance to a trunk, covered grass is dirt, copper is waxed and vines do not spread. Otherwise the
  live game changes them after the build.
- FastAsyncWorldEdit, CoreProtect and BlueMap are installed for editing, undo and a map. All generation stays in C++.

## Ideas for later

- `save_grid` writes the file a voxel engine can load.
