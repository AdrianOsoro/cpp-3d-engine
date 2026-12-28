# Progress

Current stage: 12 - harbour, bridges, underground (in progress). The owner asked for work to go on without stopping
between stages, and for each working part to be pushed to GitHub.
Pinned versions: Minecraft 26.3 / Paper 26.3 build 278 / Java 25. Plugins: config/plugins.txt.
Test seed: 1

## Done

- One block, batched sending, PNG renderer, land, roads, plots, houses in seven districts, market, city wall,
  bridges, cathedral, castle, harbour with three ships and a lighthouse, street furniture, trees.
- An endless world: modern cities, countryside, villages, farms, freeways, paved and dirt roads, footpaths.
  `city explore PLAYER` builds it round the player.
- Traffic, people, animals and ships move round every player (`city live`, started by `scripts/play.sh`): in a city street
  about 50 vehicles and 75 people, at 20 ticks a second unless regions are being built at the same time. How it looks in
  motion has only been judged from still pictures.
- `scripts/play.sh PLAYER` opens the newest world in one step, and logging in leads to the newest build. Out-of-date regions
  are recognised by a fingerprint under their bedrock and built again (which removes players' changes there; `--keep` does not).
- `scripts/e2e.sh` builds on a real, throwaway server and reads every block back. `CITY=1` does the whole capital.
- `city check` runs the checks of SPEC.md section 9.

## Next

- Fix what `city check` reports (below).
- Richer cities (schools, shopping centres, hospitals), beaches, freeway junctions and service areas.
- Moving vehicles, people and animals, steered by a C++ program.
- Underground: sewers, dwarven hall, hidden route.

## Known problems

- `city check` fails: 404 floating pieces, 561 places out of reach (mostly tower floors), 3 ship cabin doors,
  9 flat walls. Some of the 561 may be attics or the check being too strict; not yet sorted.
- `city check` only knows the capital. Modern cities and countryside have no automatic checks yet.
- Freeways have no ramps yet.
- No building has been scored against SPEC.md section 8 yet.

## Decisions (what and why)

- C++23, an endless world, no stops between stages: the owner asked for these after SPEC.md was written, so they win
  over its C++20, 500x500 and stop-after-each-stage lines.
- Leaves store their distance to a trunk, covered grass is dirt, copper is waxed and vines do not spread. Otherwise the
  live game changes them after the build.
- FastAsyncWorldEdit, CoreProtect and BlueMap are installed for editing, undo and a map. All generation stays in C++.

## Ideas for later

- `save_grid` writes the file a voxel engine can load.
